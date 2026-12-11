#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WINVER
#define WINVER _WIN32_WINNT
#endif
#include <windows.h>
#include <d3d11_4.h>
#include <dwmapi.h>
#include <Windows.Graphics.Capture.Interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.Graphics.DirectX.h>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
namespace capture = winrt::Windows::Graphics::Capture;
namespace directx = winrt::Windows::Graphics::DirectX;
using ::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess;

std::uint64_t decimal(const wchar_t* text, std::uint64_t maximum) {
    wchar_t* end = nullptr;
    errno = 0;
    const auto n = std::wcstoull(text, &end, 10);
    if (*text < L'0' || *text > L'9' || *end || errno == ERANGE || !n || n > maximum)
        throw std::invalid_argument("HWND and PID must be nonzero decimal integers in range.");
    return n;
}

std::wstring image_path(HANDLE process) {
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        DWORD length = static_cast<DWORD>(path.size());
        if (QueryFullProcessImageNameW(process, 0, path.data(), &length)) {
            path.resize(length);
            return path;
        }
        if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) winrt::throw_last_error();
        path.resize(path.size() * 2);
    }
}

winrt::handle game_process(DWORD pid) {
    winrt::handle process(winrt::check_pointer(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)));
    const auto sibling = std::filesystem::path(image_path(GetCurrentProcess())).replace_filename(L"Fieldglass.exe");
    const auto actual = image_path(process.get());
    if (CompareStringOrdinal(actual.c_str(), -1, sibling.c_str(), -1, TRUE) != CSTR_EQUAL ||
        !std::filesystem::equivalent(actual, sibling))
        throw std::runtime_error("Refusing capture: the PID must run the Fieldglass.exe beside this helper.");
    return process; // Keep the process identity alive through capture.
}

void require_window(HWND hwnd, DWORD pid) {
    DWORD owner = 0;
    if (!IsWindow(hwnd) || !GetWindowThreadProcessId(hwnd, &owner) || owner != pid || GetAncestor(hwnd, GA_ROOT) != hwnd)
        throw std::runtime_error("Refusing capture: the HWND must be a live top-level window owned by the supplied PID.");
    wchar_t name[256];
    winrt::check_bool(GetClassNameW(hwnd, name, ARRAYSIZE(name)));
    if (std::wcscmp(name, L"FieldglassOperationsWindow") != 0)
        throw std::runtime_error("Refusing capture: the HWND is not a FieldglassOperationsWindow.");
    DWORD cloaked = 0;
    winrt::check_hresult(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked)));
    if (cloaked || !IsWindowVisible(hwnd) || IsIconic(hwnd))
        throw std::runtime_error("Show and restore the Fieldglass window on the interactive desktop before capturing.");
}

// WGC window frames start at DWM's visible frame, not GetWindowRect's invisible resize borders.
// The calling thread is per-monitor DPI aware, so both APIs describe physical pixels.
RECT client_in_frame(HWND hwnd) {
    RECT client{}, bounds{};
    winrt::check_bool(GetClientRect(hwnd, &client));
    POINT tl{client.left, client.top}, br{client.right, client.bottom};
    winrt::check_bool(ClientToScreen(hwnd, &tl));
    winrt::check_bool(ClientToScreen(hwnd, &br));
    winrt::check_hresult(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof(bounds)));
    if (tl.x < bounds.left || tl.y < bounds.top || br.x > bounds.right || br.y > bounds.bottom ||
        br.x <= tl.x || br.y <= tl.y)
        throw std::runtime_error("The full client does not fit inside the DWM window frame; restore the window and keep it still.");
    return {tl.x - bounds.left, tl.y - bounds.top, br.x - bounds.left, br.y - bounds.top};
}

capture::Direct3D11CaptureFrame first_frame(const capture::Direct3D11CaptureFramePool& pool, HANDLE arrived) {
    const auto deadline = GetTickCount64() + 2000;
    for (;;) {
        const auto now = GetTickCount64();
        if (now >= deadline) break;
        const DWORD result = WaitForSingleObject(arrived, static_cast<DWORD>(deadline - now));
        if (result == WAIT_FAILED) winrt::throw_last_error();
        if (result == WAIT_TIMEOUT) break;
        if (auto frame = pool.TryGetNextFrame()) return frame;
    }
    throw std::runtime_error("No Windows.Graphics.Capture frame in 2 seconds. Keep Fieldglass visible on an unlocked interactive desktop.");
}

struct ReadMap {
    ID3D11DeviceContext* context;
    ID3D11Texture2D* texture;
    D3D11_MAPPED_SUBRESOURCE pixels{};
    ReadMap(ID3D11DeviceContext* c, ID3D11Texture2D* t) : context(c), texture(t) {
        winrt::check_hresult(context->Map(texture, 0, D3D11_MAP_READ, 0, &pixels));
    }
    ~ReadMap() { context->Unmap(texture, 0); }
    ReadMap(const ReadMap&) = delete;
    ReadMap& operator=(const ReadMap&) = delete;
};

void write_bytes(HANDLE file, const void* data, DWORD count) {
    DWORD written = 0;
    winrt::check_bool(WriteFile(file, data, count, &written, nullptr));
    if (written != count) throw std::runtime_error("Incomplete BMP write; check free space at the destination.");
}

void save_bmp(const wchar_t* destination, LONG width, LONG height, const D3D11_MAPPED_SUBRESOURCE& pixels) {
    BITMAPFILEHEADER fileHeader{};
    BITMAPINFOHEADER info{};
    const DWORD offset = sizeof(fileHeader) + sizeof(info);
    const auto bytes = std::uint64_t(width) * height * 4;
    if (bytes > MAXDWORD - offset) throw std::runtime_error("Client image exceeds the BMP file-size limit.");
    fileHeader.bfType = 0x4d42;
    fileHeader.bfOffBits = offset;
    fileHeader.bfSize = offset + static_cast<DWORD>(bytes);
    info.biSize = sizeof(info);
    info.biWidth = width;
    info.biHeight = -height; // Top-down DIB, like the D3D rows.
    info.biPlanes = 1;
    info.biBitCount = 32;
    info.biCompression = BI_RGB;
    info.biSizeImage = static_cast<DWORD>(bytes);

    // Publish only a flushed, closed bitmap. An unsuccessful snapshot cannot truncate a previous one.
    const auto part = std::wstring(destination) + L"." + std::to_wstring(GetCurrentProcessId()) + L".part";
    winrt::file_handle file(CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file) winrt::throw_last_error();
    try {
        write_bytes(file.get(), &fileHeader, sizeof(fileHeader));
        write_bytes(file.get(), &info, sizeof(info));
        const DWORD stride = static_cast<DWORD>(width) * 4;
        if (pixels.RowPitch == stride) {
            write_bytes(file.get(), pixels.pData, info.biSizeImage);
        } else {
            const auto* data = static_cast<const BYTE*>(pixels.pData);
            for (LONG y = 0; y < height; ++y)
                write_bytes(file.get(), data + std::size_t(y) * pixels.RowPitch, stride);
        }
        winrt::check_bool(FlushFileBuffers(file.get()));
        winrt::check_bool(CloseHandle(file.detach()));
        winrt::check_bool(MoveFileExW(part.c_str(), destination, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH));
    } catch (...) {
        file.close();
        DeleteFileW(part.c_str());
        throw;
    }
}

void snapshot(HWND hwnd, DWORD pid, const wchar_t* destination, const wchar_t*& step) {
    step = L"validating the target process and window";
    const auto process = game_process(pid);
    require_window(hwnd, pid);
    winrt::check_pointer(SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2));

    step = L"checking Windows.Graphics.Capture availability (an interactive Windows 10 2004+ desktop is required)";
    if (!capture::GraphicsCaptureSession::IsSupported())
        throw std::runtime_error("Window capture is unsupported or disabled on this desktop; there is no screen-capture fallback.");
    auto interop = winrt::get_activation_factory<capture::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
    capture::GraphicsCaptureItem item{nullptr};
    step = L"binding Windows.Graphics.Capture to the owned Fieldglass HWND";
    require_window(hwnd, pid);
    winrt::check_hresult(interop->CreateForWindow(hwnd, winrt::guid_of<capture::IGraphicsCaptureItem>(), winrt::put_abi(item)));
    require_window(hwnd, pid); // Do not start a session if the HWND was destroyed or recycled during binding.

    step = L"creating a hardware D3D11 capture device";
    winrt::com_ptr<ID3D11Device> device;
    winrt::com_ptr<ID3D11DeviceContext> context;
    winrt::check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                           nullptr, 0, D3D11_SDK_VERSION, device.put(), nullptr, context.put()));
    context.as<ID3D11Multithread>()->SetMultithreadProtected(TRUE);
    winrt::com_ptr<::IInspectable> wrapper;
    winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(device.as<IDXGIDevice>().get(), wrapper.put()));
    const auto graphicsDevice = wrapper.as<directx::Direct3D11::IDirect3DDevice>();

    step = L"starting a cursor-free window capture (check the Windows graphics capture policy)";
    const RECT original = client_in_frame(hwnd);
    const auto size = item.Size();
    auto pool = capture::Direct3D11CaptureFramePool::CreateFreeThreaded(graphicsDevice,
        directx::DirectXPixelFormat::B8G8R8A8UIntNormalized, 1, size);
    auto session = pool.CreateCaptureSession(item);
    session.IsCursorCaptureEnabled(false);
    // Only signal from WGC's worker. Even an in-flight callback after revocation owns its event handle.
    const auto arrived = std::make_shared<winrt::handle>(winrt::handle(winrt::check_pointer(CreateEventW(nullptr, FALSE, FALSE, nullptr))));
    auto revoker = pool.FrameArrived(winrt::auto_revoke, [arrived](auto const&, auto const&) noexcept { SetEvent(arrived->get()); });
    session.StartCapture();
    auto frame = first_frame(pool, arrived->get());
    revoker.revoke();

    step = L"reading the complete Fieldglass client from the captured window texture";
    require_window(hwnd, pid);
    const RECT crop = client_in_frame(hwnd);
    const auto content = frame.ContentSize();
    if (!EqualRect(&original, &crop) || content.Width != size.Width || content.Height != size.Height ||
        crop.right > content.Width || crop.bottom > content.Height)
        throw std::runtime_error("Window geometry changed or the capture clipped the client. Keep the window at a stable size and retry.");
    const LONG width = crop.right - crop.left, height = crop.bottom - crop.top;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    winrt::com_ptr<ID3D11Texture2D> staging;
    winrt::check_hresult(device->CreateTexture2D(&desc, nullptr, staging.put()));
    {
        auto access = frame.Surface().as<IDirect3DDxgiInterfaceAccess>();
        winrt::com_ptr<ID3D11Texture2D> source;
        winrt::check_hresult(access->GetInterface(__uuidof(ID3D11Texture2D), source.put_void()));
        const D3D11_BOX box{static_cast<UINT>(crop.left), static_cast<UINT>(crop.top), 0,
                            static_cast<UINT>(crop.right), static_cast<UINT>(crop.bottom), 1};
        context->CopySubresourceRegion(staging.get(), 0, 0, 0, 0, source.get(), 0, &box);
    }
    const ReadMap map(context.get(), staging.get()); // GPU copy complete before checking the source frame back in.
    frame.Close();
    session.Close();
    pool.Close();
    step = L"writing and publishing the BMP (check destination directory, permissions and free space)";
    save_bmp(destination, width, height, map.pixels);
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 4 || !*argv[3]) {
        std::fwprintf(stderr, L"Usage: FieldglassWindowCapture.exe <hwnd-decimal> <expected-pid> <destination.bmp>\n");
        return 2;
    }
    const wchar_t* step = L"parsing HWND and PID";
    try {
        const auto hwnd = reinterpret_cast<HWND>(static_cast<std::uintptr_t>(decimal(argv[1], UINTPTR_MAX)));
        const auto pid = static_cast<DWORD>(decimal(argv[2], MAXDWORD));
        step = L"initializing Windows Runtime for window capture";
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        struct ApartmentExit { ~ApartmentExit() { winrt::uninit_apartment(); } } apartment;
        snapshot(hwnd, pid, argv[3], step);
        return 0;
    } catch (const winrt::hresult_error& e) {
        std::fwprintf(stderr, L"FieldglassWindowCapture: %ls: %ls (HRESULT 0x%08X).\n", step, e.message().c_str(), static_cast<unsigned>(e.code().value));
    } catch (const std::exception& e) {
        std::fwprintf(stderr, L"FieldglassWindowCapture: %ls: %hs\n", step, e.what());
    }
    return 1;
}
