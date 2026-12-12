#include "app.hpp"
#include "freight_pose.hpp"
#include "unit_display.hpp"
#include <windowsx.h>
#include <cwchar>
#include <exception>
#include <fstream>
#include <stdexcept>
#include <thread>

namespace fs = std::filesystem;
namespace vf {
namespace {
constexpr wchar_t WindowClass[] = L"FieldglassOperationsWindow";
constexpr wchar_t WindowTitle[] = L"FIELDGLASS  |  Skirmish Command";
constexpr float BriefingYaw = 1.2f, TacticalSpan = 39.f, Overhead = 1.565f;

void paintPreparation(HWND window, HDC dc, const wchar_t* operation,
                      const wchar_t* region, const wchar_t* lobby) {
    RECT area{};
    GetClientRect(window, &area);
    SetDCBrushColor(dc, RGB(7, 17, 31));
    FillRect(dc, &area, reinterpret_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    // Reserve the full four-row plate plus the rules on compact high-DPI clients.
    const int dpi = std::min({int(GetDpiForWindow(window)), MulDiv(area.right, 96, 520),
                              MulDiv(area.bottom, 96, 200)});
    auto px = [dpi](int n) { return MulDiv(n, dpi, 96); };
    const int x = std::min(px(48), int(area.right) / 12);
    int y = std::max(px(8), (int(area.bottom) - px(152)) / 2);
    auto rule = [&](int left, int right, int top, int height, COLORREF color) {
        RECT rect{left, top, right, top + px(height)};
        SetDCBrushColor(dc, color);
        FillRect(dc, &rect, reinterpret_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    };
    const COLORREF cyan = RGB(104, 225, 255);
    rule(x, area.right - x, y - px(12), 1, RGB(46, 74, 95));
    rule(x, x + px(88), y - px(13), 3, cyan);
    SetBkMode(dc, TRANSPARENT);
    auto line = [&](const wchar_t* s, const wchar_t* face, int size, int weight, COLORREF color, int height) {
        HFONT font = CreateFontW(-px(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
        auto old = SelectObject(dc, font ? reinterpret_cast<HGDIOBJ>(font) : GetStockObject(DEFAULT_GUI_FONT));
        SetTextColor(dc, color);
        RECT row{x, y, area.right - x, y + px(height)};
        DrawTextW(dc, s, -1, &row, DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        SelectObject(dc, old);
        if (font) DeleteObject(font);
        y = row.bottom;
    };
    line(L"FIELDGLASS  /  FIELD OPERATIONS", L"Consolas", 16, FW_BOLD, cyan, 27);
    line(region, L"Bahnschrift", 34, FW_SEMIBOLD, RGB(238, 247, 255), 51);
    line(lobby, L"Bahnschrift", 18, FW_NORMAL, RGB(172, 199, 217), 31);
    line(operation, L"Bahnschrift", 20, FW_SEMIBOLD, RGB(255, 191, 97), 43);
}
bool sameTerrain(const Config& a, const Config& b) {
    return a.biome == b.biome && a.mode == b.mode && a.side == b.side && a.seed == b.seed;
}
V2 plane(Ray r, float y) {
    return xz(r.origin + r.dir * ((y - r.origin.y) / r.dir.y));
}
bool includes(const std::vector<Id>& ids, Id id) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}
bool screened(const Game& g, V3 back, V3 point) {
    // Orthographic ray through this part of the displayed body. Use the same
    // live/survey split as a mouse pick, including through a damaged roof.
    const float depth = (CameraRayRoof - point.y) / back.y;
    const auto h = pickField(g, {point + back * depth, back * -1.f});
    return h.hit && h.distance + .02f < depth;
}
} // namespace
float overviewSpan(const View& v, int edge) {
    const V3 right = v.camera.right(), up = v.camera.up();
    // Project the X/Z square into each view axis. The camera may focus at
    // ground level rather than halfway up the terrain slab, so allow its
    // full relief above or below focus. Leave a narrow border for the rim.
    const float horizontal = edge * (std::abs(right.x) + std::abs(right.z)) * v.height / v.width;
    const float vertical = edge * (std::abs(up.x) + std::abs(up.z)) + 2.f * WorldHeight * std::abs(up.y);
    return 1.06f * std::max(horizontal, vertical);
}
fs::path App::executableDir() {
    std::wstring name(32768, L'\0');
    auto n = GetModuleFileNameW(nullptr, name.data(), DWORD(name.size()));
    if (!n || n == name.size())
        throw std::runtime_error("Cannot locate executable directory");
    name.resize(n);
    return fs::path(name).parent_path();
}
App::~App() {
    ready = false;
    if (hwnd)
        DestroyWindow(hwnd);
}
bool App::open(HINSTANCE instance, int w, int h, int show, std::string& error, bool outputSound) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    fs::current_path(executableDir());
    assets = fs::current_path() / L"assets";
    WNDCLASSEXW cls{sizeof(cls)};
    cls.style = CS_DBLCLKS | CS_OWNDC;
    cls.lpfnWndProc = procedure;
    cls.hInstance = instance;
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.lpszClassName = WindowClass;
    if (!RegisterClassExW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        error = "Cannot register native window class";
        return false;
    }
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    RECT r{0, 0, w, h};
    constexpr DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    AdjustWindowRectExForDpi(&r, style, FALSE, 0, GetDpiForSystem());
    int outerW = std::min<int>(r.right - r.left, work.right - work.left),
        outerH = std::min<int>(r.bottom - r.top, work.bottom - work.top);
    hwnd = CreateWindowExW(0, WindowClass, WindowTitle, style,
                           work.left + (work.right - work.left - outerW) / 2,
                           work.top + (work.bottom - work.top - outerH) / 2, outerW, outerH, nullptr, nullptr,
                           instance, this);
    if (!hwnd) {
        error = "Cannot open Fieldglass window";
        return false;
    }
    RECT client{};
    GetClientRect(hwnd, &client);
    v.width = client.right;
    v.height = client.bottom;
    requestField(FieldLoad::Preview);
    if (show != SW_HIDE) { // Honor the caller once, never activate on completion.
        ShowWindow(hwnd, show);
        UpdateWindow(hwnd);
    }
    if (!graphicsFile.empty())
        loadGraphics();
    prepareField();
    if (quitting)
        return true; // The window closed during preparation; run() will exit normally.
    // A resize during preparation wins. A minimized window retains its last
    // real client extent; a zero-sized swap chain is not a minimized preview.
    if (pendingW > 0 && pendingH > 0) {
        v.width = pendingW;
        v.height = pendingH;
    }
    // A flip-model HWND cannot subsequently be painted with GDI. Give the swap
    // chain its own child; the parent receives input and owns the native loading surface.
    fieldWindow = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_DISABLED,
                                  0, 0, v.width, v.height, hwnd, nullptr, instance, nullptr);
    if (!fieldWindow) {
        error = "Cannot open battlefield presentation surface";
        return false;
    }
    pendingW = pendingH = 0;
    if (!renderer.init(fieldWindow, v.width, v.height, error))
        return false;
    v.nativeOnly = !renderer.maxSampling();
    if (v.nativeOnly) v.sampling = 0;
    if (outputSound) {
        soundReady = audio.init(assets.wstring(), soundIssue);
        if (soundReady)
            audio.mode(v.audio);
        else
            notify("Audio unavailable: " + soundIssue);
    }
    ready = true;
    return true;
}
void App::center(V2 p) {
    key[VK_SPACE] = false;
    float h = v.screen == Screen::Battle && !game.visibleTo(0, p) ? game.world.surveyedGround(p)
                                                                  : game.world.ground(p);
    v.camera.center = {p.x, h + .6f, p.z};
    clampCamera();
}
void App::clampCamera() {
    float hi = std::max(1.f, float(game.world.size) - .5f);
    v.camera.center.x = std::clamp(v.camera.center.x, .5f, hi);
    v.camera.center.z = std::clamp(v.camera.center.z, .5f, hi);
}
void App::refitZoomLimit() {
    const float next = overviewSpan(v, game.world.size);
    // Stay at full-field scale through orbit/tilt/resize, without changing
    // tactical or portrait zoom unless the old span exceeds the new cap.
    v.camera.span = v.camera.span >= zoomLimit ? next : std::min(v.camera.span, next);
    zoomLimit = next;
}
void App::resetCamera(bool preview) {
    float size = float(game.world.size);
    V2 mid{size * .5f, size * .5f}, startPos = game.map.starts.empty() ? mid : game.map.starts[0];
    v.camera.yaw = preview ? BriefingYaw : .68f;
    v.camera.elevation = .87f;
    zoomLimit = overviewSpan(v, game.world.size);
    const V2 yard = startPos + norm(mid - startPos) * 4.f;
    // Preview the player's actual starting street and roster, not an
    // arbitrary empty strip halfway to the center of a large theater.
    v.camera.span = preview ? 15.f : TacticalSpan;
    center(preview ? yard - xz(v.camera.right()) * (v.camera.span * .16f) : yard);
}
void App::pan(float right, float up) {
    key[VK_SPACE] = false;
    V2 d = xz(v.camera.right()) * right + norm(xz(v.camera.up())) * up;
    v.camera.center.x += d.x;
    v.camera.center.z += d.z;
    clampCamera();
}
void App::toggleFullscreen() {
    MONITORINFO monitor{sizeof(MONITORINFO)};
    if (!v.fullscreen) {
        if (!GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&monitor) ||
            !GetWindowPlacement(hwnd,&windowedPlacement)) return;
        windowedStyle=GetWindowLongPtrW(hwnd,GWL_STYLE);
        SetWindowLongPtrW(hwnd,GWL_STYLE,(windowedStyle&~WS_OVERLAPPEDWINDOW)|WS_POPUP);
        const auto& r=monitor.rcMonitor;
        SetWindowPos(hwnd,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_FRAMECHANGED);
    } else {
        SetWindowLongPtrW(hwnd,GWL_STYLE,windowedStyle);
        SetWindowPlacement(hwnd,&windowedPlacement);
        SetWindowPos(hwnd,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_FRAMECHANGED);
    }
    v.fullscreen=!v.fullscreen;
    hudReady=false;
}
void App::applyGraphics(GraphicsSettings settings) {
    if (settings.fullscreen != v.fullscreen)
        toggleFullscreen();
    settings.fullscreen = v.fullscreen;
    static_cast<GraphicsSettings&>(v) = settings;
}
void App::loadGraphics() {
    std::ifstream file(graphicsFile);
    if (!file) return;
    int version;
    GraphicsSettings s;
    auto tier = [](int value) { return value >= 0 && value <= 2; };
    if (!(file >> version >> s.sampling >> s.nativeLighting >> s.vegetation >> s.precipitation
               >> s.shadows >> s.contactShadows >> s.verticalSync >> s.fullscreen >> s.showFps >> s.frameLimit)
        || version != 1 || s.sampling < -3 || s.sampling > 2 || !tier(s.nativeLighting)
        || !tier(s.vegetation) || !tier(s.precipitation)
        || std::find(FrameLimits.begin(), FrameLimits.end(), s.frameLimit) == FrameLimits.end()) {
        notify("Graphics file unreadable. Using default settings.");
        return;
    }
    applyGraphics(s);
}
bool App::saveGraphics() const {
    // Replace only after a complete write. Two game windows must not share a staging file.
    auto temporary = graphicsFile;
    temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream file(temporary);
    if (!file) return false;
    file << "1\n" << v.sampling << ' ' << v.nativeLighting << ' ' << v.vegetation << ' ' << v.precipitation
         << '\n' << v.shadows << ' ' << v.contactShadows << ' ' << v.verticalSync << ' ' << v.fullscreen
         << ' ' << v.showFps << ' ' << v.frameLimit << '\n';
    file.close();
    if (file && MoveFileExW(temporary.c_str(), graphicsFile.c_str(), MOVEFILE_REPLACE_EXISTING))
        return true;
    DeleteFileW(temporary.c_str());
    return false;
}
bool App::changeGraphics(Intent i) {
    switch (i.cmd) {
    case UiCmd::GraphicsDefaults: applyGraphics(PlayerGraphics); break;
    case UiCmd::PixelMode: v.sampling = i.value; break;
    case UiCmd::NativeLighting:
        if (v.sampling != 0) return true;
        v.nativeLighting = i.value;
        break;
    case UiCmd::Vegetation: v.vegetation = i.value; break;
    case UiCmd::Precipitation: v.precipitation = i.value; break;
    case UiCmd::Shadows: v.shadows = !v.shadows; break;
    case UiCmd::ContactShadows: v.contactShadows = !v.contactShadows; break;
    case UiCmd::ShowFps: v.showFps = !v.showFps; break;
    case UiCmd::FrameLimit: v.frameLimit = i.value; break;
    case UiCmd::Fullscreen: toggleFullscreen(); break;
    case UiCmd::SyncDisplay:
        v.verticalSync = !v.verticalSync;
        if (!v.graphics)
            notify(v.verticalSync ? "Sync to display refresh" : v.frameLimit ? "VSync off / frame limit active" : "Unlocked frame submission");
        break;
    case UiCmd::Sampling: {
        if (v.nativeOnly) {
            if (!v.graphics) notify("Native world sampling / software adapter");
            return true;
        }
        constexpr int modes[] = {-2,-1,-3,0,1,2};
        auto it = std::find(std::begin(modes), std::end(modes), v.sampling);
        v.sampling = it >= std::end(modes)-1 ? modes[0] : *(it+1);
        if (!v.graphics) notify(std::string("World sampling: ") + samplingLabel(v.sampling));
        break;
    }
    default: return false;
    }
    // Never store a mode before its allocations, resize and first Present
    // have succeeded. A failed mode should not trap the next launch.
    graphicsPending = !graphicsFile.empty();
    measuringPlay = false;
    return true;
}
void App::notify(std::string text) {
    v.toast = std::move(text);
    v.toastUntil = v.realTime + 3.2f;
}
void App::play(Cue c, V2 pos) {
    if (soundReady)
        audio.play({c, pos, 1.f}, v.camera);
}
void App::requestField(FieldLoad next) {
    fieldLoad = next;
    showFieldOnPresent = true;
    hudReady = false;
    cancel();
    std::fill(std::begin(key), std::end(key), false);
    if (soundReady)
        audio.ambience(game, v.camera, 0);

    // The atlas descriptor uses the generator's names and edge lengths without
    // materializing terrain. These labels are the only map data WM_PAINT sees.
    const auto& cfg = v.draft;
    int edge = 0;
    const auto info = describeMap(cfg, edge);
    std::swprintf(loadingRegion, std::size(loadingRegion), L"%hs  /  %hs", label(cfg.biome), info.title.c_str());
    wchar_t roster[48];
    if (cfg.mode == Mode::Teams)
        std::swprintf(roster, std::size(roster), L"%d vs %d", cfg.side, cfg.side);
    else
        std::swprintf(roster, std::size(roster), L"%d commanders, free-for-all", cfg.side * 2);
    std::swprintf(loadingLobby, std::size(loadingLobby), L"%ls    |    %d × %d    |    Seed %u",
                  roster, edge, edge, unsigned(cfg.seed));

    if (fieldWindow) ShowWindow(fieldWindow, SW_HIDE);
    SetWindowTextW(hwnd, next == FieldLoad::Preview ? L"FIELDGLASS  |  Preparing field preview"
                                                    : L"FIELDGLASS  |  Preparing deployment");
    InvalidateRect(hwnd, nullptr, FALSE);
    if (IsWindowVisible(hwnd)) UpdateWindow(hwnd);
}
void App::prepareField() {
    // open/advance/frame remain barriers, including for a hidden native driver.
    // No copies of the world and no worker lifetime extending beyond this call.
    // While this thread pumps, event() admits native window management only.
    if (quitting) return;
    std::exception_ptr failed;
    std::thread worker([this, cfg = v.draft, &failed] {
        try { game.start(cfg); }
        catch (...) { failed = std::current_exception(); }
    });
    HANDLE done = worker.native_handle();
    DWORD wake = WAIT_OBJECT_0;
    while (!quitting) {
        wake = MsgWaitForMultipleObjectsEx(1, &done, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (wake != WAIT_OBJECT_0 + 1) break;
        MSG msg;
        while (!quitting && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                quitting = true;
                PostQuitMessage(int(msg.wParam));
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    worker.join(); // Also after Close: HWND is already gone, Game remains alive until start finishes.
    if (quitting) return;
    if (wake == WAIT_FAILED) throw std::runtime_error("Cannot wait for battlefield preparation");
    if (failed) std::rethrow_exception(failed);

    const bool deploy = fieldLoad == FieldLoad::Deployment;
    fieldLoad = FieldLoad::None;
    if (deploy) {
        start();
    } else {
        previewTime = 0;
        v.screen = Screen::Setup;
        resetCamera(true);
    }
    SetWindowTextW(hwnd, deploy ? L"FIELDGLASS  |  Opening battlefield" : L"FIELDGLASS  |  Opening briefing");
    InvalidateRect(hwnd, nullptr, FALSE);
    if (IsWindowVisible(hwnd)) UpdateWindow(hwnd);
}
void App::start() {
    // Deployment adopts the pristine, prepared Game, including its terrain and roster.
    for (auto& g : groups)
        g.clear();
    groupBuildings.fill(0);
    cancel();
    v.help = false;
    v.orbitalDesk = false;
    v.cleanView = false;
    v.pace = 0;
    v.screen = Screen::Battle;
    resetCamera();
    notify(soundIssue.empty() ? "Secure sectors to fund your force. F1: field manual."
                              : "Audio unavailable: " + soundIssue);
}
void App::cancel() {
    v.aiming = Action::None;
    releaseDrag();
}
void App::releaseDrag() {
    // WM_SIZE can run inside the window manager's own capture loop.
    if (!leftDown && !middleDown && !chartDrag)
        return;
    v.dragging = false;
    leftDown = chartDrag = false;
    middleDown = orbitDrag = false;
    if (hwnd && GetCapture() == hwnd)
        ReleaseCapture();
}
void App::syncSelection() {
    v.selected.erase(
        std::remove_if(v.selected.begin(), v.selected.end(), [&](Id id) { return !game.unit(id); }),
        v.selected.end());
    if (v.building && !game.building(v.building))
        v.building = 0;
    if (v.selected.empty())
        key[VK_SPACE] = false;
    bool unitAim =
        v.aiming == Action::AttackMove || v.aiming == Action::FireGround || v.aiming == Action::DeployMines;
    if ((unitAim && v.selected.empty()) || (v.aiming == Action::Rally && !v.building))
        v.aiming = Action::None;
}
Hit pickField(const Game& game, Ray ray) {
    // Each sight interval sees either current physical voxels or the immutable civilian survey.
    constexpr double infinity = 1.e30;
    double t = 0, limit = CameraDepthRange;
    auto clip = [&](double o, double d, double hi) {
        if (std::abs(d) < 1.e-10)
            return o >= 0 && o < hi;
        double a = -o / d, b = (hi - o) / d;
        if (a > b)
            std::swap(a, b);
        t = std::max(t, a);
        limit = std::min(limit, b);
        return t < limit;
    };
    int size = game.world.size, n = (size + 2) / 3;
    if (!size || !clip(ray.origin.x, ray.dir.x, size) || !clip(ray.origin.y, ray.dir.y, WorldHeight) ||
        !clip(ray.origin.z, ray.dir.z, size))
        return {};
    int sx = ray.dir.x >= 0 ? 1 : -1, sz = ray.dir.z >= 0 ? 1 : -1;
    auto first = [&](double o, double d) {
        double p = o + t * d;
        return std::clamp(int(std::floor(std::nextafter(p, d >= 0 ? infinity : -infinity) / 3.)), 0, n - 1);
    };
    int x = first(ray.origin.x, ray.dir.x), z = first(ray.origin.z, ray.dir.z);
    const auto& mask = game.visionMask();
    const int bit = 1 << game.players.front().team;
    while (unsigned(x) < unsigned(n) && unsigned(z) < unsigned(n) && t < limit) {
        double tx =
            std::abs(ray.dir.x) > 1.e-10 ? ((x + (sx > 0)) * 3. - ray.origin.x) / ray.dir.x : infinity;
        double tz =
            std::abs(ray.dir.z) > 1.e-10 ? ((z + (sz > 0)) * 3. - ray.origin.z) / ray.dir.z : infinity;
        double next = std::min({tx, tz, limit});
        if (next > t) {
            Ray segment{ray.origin + ray.dir * float(t), ray.dir};
            float extent = float(next - t);
            auto h=game.world.castView(segment,extent,(mask[x+n*z]&bit)==0,game.air,game.config.biome,game.presentationTime(),mask.data(),uint16_t(bit));
            if (h.hit && h.distance < extent) {
                const auto& p=h.point;
                const bool domainSide=(std::abs(h.normal.x)>.99f && std::min(std::abs(p.x),std::abs(size-p.x))<.0003f)
                                   || (std::abs(h.normal.z)>.99f && std::min(std::abs(p.z),std::abs(size-p.z))<.0003f);
                if(domainSide && p.y<=game.world.surveyedGround(xz(h.cellCenter))+.065f)return {};
                h.distance += float(t);
                return h;
            }
        }
        if (next >= limit)
            break;
        if (tx <= tz)
            x += sx;
        if (tz <= tx)
            z += sz;
        t = next;
    }
    return {};
}
void App::pickPoint() {
    v.pointValid = false;
    if (!v.playing() || v.cursor.x < 0 || v.cursor.y < 0 ||
        v.cursor.x >= v.width || v.cursor.y >= v.height ||
        (hudReady && ui.hit(v.cursor.x, v.cursor.y).cmd != UiCmd::None))
        return;
    Ray ray = v.camera.ray(v.cursor.x, v.cursor.y, v.width, v.height);
    auto hit = pickField(game, ray);
    if (!hit.hit)
        return;
    v.point = xz(hit.point + ray.dir * (Pitch * .03f));
    v.pointValid =
        v.point.x >= 0 && v.point.z >= 0 && v.point.x < game.world.size && v.point.z < game.world.size;
}
FieldPick pickObject(const Game& game,const View& v,Pixel p,PickScope scope) {
    FieldPick result{};
    if (game.players.empty())
        return result;
    const Ray ray=v.camera.ray(p.x,p.y,v.width,v.height);
    const Hit ground=pickField(game,ray);
    const float limit=ground.hit?dot(ground.point-ray.origin,ray.dir):CameraDepthRange;
    float best=1.f,nearest=CameraDepthRange;bool solid=false;
    auto consider=[&](Id id,const freight::Volume& shape,float score) {
        float axis=dot(shape.center-ray.origin,ray.dir),reach=std::min(CameraDepthRange,axis+len(shape.half)+1.f);
        if(reach<=0.f)return;
        float entry=shape.intersect(ray.origin,ray.dir*reach);
        bool exact=entry<=1.f;float distance=entry*reach;
        if(!exact){
            if(!id||score>=1.f||solid)return;
            // An eight-pixel accessibility margin is not permission to click through a wall.
            Ray centerRay{shape.center-ray.dir*axis,ray.dir};
            distance=shape.intersect(centerRay.origin,centerRay.dir*reach)*reach;
            auto cover=pickField(game,centerRay);
            if(cover.hit&&distance>dot(cover.point-centerRay.origin,centerRay.dir)+.01f)return;
        }
        if(distance>limit+.01f)return;
        if((exact&&(!solid||distance<nearest))||(!exact&&(score<best||(score==best&&distance<nearest)))){
            solid=exact;nearest=distance;best=score;result.unit=id;
        }
    };
    const int team = game.players[0].team;
    auto wanted=[&](int owner) {
        return owner>=0&&owner<int(game.players.size())&&(scope==PickScope::Inspect||
               (scope==PickScope::Player?owner==0:game.players[owner].team!=team));
    };
    const display::PickLens lens(v.camera,v.height);
    for (const auto& u : game.units) {
        const Id selectable=wanted(u.owner)?u.id:Id{}; // bodies() tests the actual member against fog
        display::bodies(game,u,game.pose(u),[&](const display::Body& b) {
            const float score=lens.score(b,v.camera.project(b.center,v.width,v.height),p);
            if(score<=1.f)consider(selectable,{b.center,{1,0,0},{0,1,0},{0,0,1},b.half},score);
        });
    }
    if (cargoExposed(game.orbit)) {
        auto s=freight::sample(game,game.presentationTime());
        if(freight::visible(game,0,s)) {
            auto body=freight::volume(game,s.cargo,s.progress);
            Pixel px=v.camera.project(body.center,v.width,v.height);
            float dx=p.x-px.x,dy=p.y-px.y;
            consider(scope!=PickScope::Player&&wanted(game.orbit.owner)?PayloadId:Id{},body,(dx*dx+dy*dy)/64.f);
        }
    }
    if (solid || result.unit)
        return result;
    const Hit& h=ground;
    if (!h.hit || h.material == Mat::Air)
        return result;
    V3 w = h.cellCenter;
    for (auto& b : game.buildings) {
        if (!wanted(b.owner)||(game.players[b.owner].team!=team&&!game.visibleTo(0,b.pos)))
            continue;
        if (game.world.belongs(b.stamp, w)) {
            result.building = b.id;
            break;
        }
    }
    return result;
}
void App::select(Pixel p, bool add) {
    auto h = pickObject(game,v,p,PickScope::Player);
    if (!add) {
        v.selected.clear();
        v.building = 0;
    }
    if (h.unit) {
        v.building = 0;
        if (!includes(v.selected, h.unit))
            v.selected.push_back(h.unit);
        else if (add)
            v.selected.erase(std::remove(v.selected.begin(), v.selected.end(), h.unit), v.selected.end());
    } else if (h.building) {
        v.selected.clear();
        v.building = h.building;
    }
    else if(!add && v.pointValid && (len(v.point-game.map.satelliteWorks)<4.f || len(v.point-game.map.launchPad)<3.8f)) {
        v.orbitalDesk=true;
        hudReady=false;
    }
    if (h.unit || h.building)
        play(Cue::Select, xz(v.camera.center));
}
void App::send(Action a, Id target) {
    Order o;
    o.action = a;
    o.units = v.selected;
    o.building = v.building;
    o.target = target;
    o.point = v.point;
    o.build = v.blueprint;
    o.yaw = v.buildYaw;
    Reply reply = game.issue(0, o);
    notify(reply.message);
    if (reply.ok && !(key[VK_SHIFT] && a == Action::Build))
        v.aiming = Action::None;
}
void App::train(Kind k) {
    Order o;
    o.action = Action::Train;
    o.building = v.building;
    o.kind = k;
    if (!o.building) {
        for (auto& b : game.buildings)
            if (b.owner == 0 && b.progress >= 1 && b.kind == spec(k).producer) {
                o.building = b.id;
                break;
            }
    }
    notify(game.issue(0, o).message);
}
void App::upgrade(Upgrade u) {
    Order o;
    o.action = Action::Upgrade;
    o.units = v.selected;
    o.upgrade = u;
    notify(game.issue(0, o).message);
}
void App::command(Intent i) {
    if (changeGraphics(i)) return;
    if (v.graphics && i.cmd != UiCmd::Graphics) return;
    const Screen oldScreen = v.screen;
    const bool oldHelp = v.help;
    switch (i.cmd) {
    case UiCmd::Start:
        if (sameTerrain(v.draft, game.config))
            start();
        else
            requestField(FieldLoad::Deployment);
        break;
    case UiCmd::Side:
        v.draft.side = std::clamp(i.value, 1, 5);
        break;
    case UiCmd::Faction:
        if (v.screen == Screen::Setup) {
            v.draft.faction = Faction(i.value);
            game.applyBriefing(v.draft);
        }
        break;
    case UiCmd::Biome:
        v.draft.biome = Biome(i.value);
        break;
    case UiCmd::Mode:
        v.draft.mode = Mode(i.value);
        break;
    case UiCmd::Climate:
        if (v.screen == Screen::Setup) {
            v.draft.climate = Climate(i.value);
            game.applyBriefing(v.draft);
        } else
            game.setClimate(Climate(i.value));
        break;
    case UiCmd::StartHour:
        if (v.screen == Screen::Setup) {
            v.draft.startHour = float(i.value);
            game.applyBriefing(v.draft);
        }
        break;
    case UiCmd::Seed: {
        auto n = v.draft.seed;
        n ^= n << 13;
        n ^= n >> 17;
        n ^= n << 5;
        v.draft.seed = n ? n : 17091u;
        break;
    }
    case UiCmd::Audio:
        v.audio = v.audio == AudioMode::Generated ? AudioMode::Library : AudioMode::Generated;
        if (soundReady) {
            audio.mode(v.audio);
            play(Cue::Select, xz(v.camera.center));
        } else if (!soundIssue.empty())
            notify(soundIssue);
        break;
    case UiCmd::Graphics:
        releaseDrag();
        v.pointValid = false;
        v.graphics = !v.graphics;
        break;
    case UiCmd::Help:
        v.help = !v.help;
        cancel();
        break;
    case UiCmd::Pause:
        cancel();
        v.screen = Screen::Pause;
        break;
    case UiCmd::Resume:
        v.help = false;
        v.screen = Screen::Battle;
        break;
    case UiCmd::Setup:
        cancel();
        v.orbitalDesk=false;
        v.help = false;
        v.selected.clear();
        v.building = 0;
        v.toast.clear();
        requestField(FieldLoad::Preview);
        break;
    case UiCmd::Quit:
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
        break;
    case UiCmd::Speed:
        v.pace = i.value;
        break;
    case UiCmd::MapJump:
        center({sat(i.point.x) * game.world.size, sat(i.point.z) * game.world.size});
        break;
    case UiCmd::RotateCamera:
        v.camera.yaw=std::remainder(v.camera.yaw+float(i.value)*Pi/12.f,2*Pi);
        refitZoomLimit();
        break;
    case UiCmd::Spaceport:
        v.orbitalDesk=!v.orbitalDesk;
        if(v.orbitalDesk){cancel();v.camera.span=std::clamp(v.camera.span,29.f,38.f);center((game.map.launchPad+game.map.satelliteWorks)*.5f);}
        hudReady=false;
        break;
    case UiCmd::OrbitOrder: {
        auto reply=orderOrbit(game,0,OrbitOrder(i.value));
        notify(reply.message);
        hudReady=false;
        break;
    }
    case UiCmd::Train:
        train(Kind(i.value));
        break;
    case UiCmd::Build:
        v.blueprint = Build(i.value);
        v.buildYaw = 0;
        v.aiming = Action::Build;
        notify(std::string("Place ") + spec(v.blueprint).name + "  |  R rotate  |  RMB cancel");
        break;
    case UiCmd::Upgrade:
        upgrade(Upgrade(i.value));
        break;
    case UiCmd::Stop:
        send(Action::Stop);
        break;
    case UiCmd::AttackMove:
        v.aiming = Action::AttackMove;
        notify("Select an attack-move destination");
        break;
    case UiCmd::FireGround:
        v.aiming = Action::FireGround;
        notify("Select a ground target");
        break;
    case UiCmd::DeployMines:
        v.aiming = Action::DeployMines;
        notify("Designate a mine drop zone");
        break;
    case UiCmd::Rally:
        v.aiming = Action::Rally;
        notify("Select a production rally point");
        break;
    default:
        break;
    }
    if (oldScreen != v.screen || oldHelp != v.help || i.cmd == UiCmd::Graphics) {
        std::fill(std::begin(key), std::end(key), false);
        hudReady = false;
    }
}
void App::focusSelection(float dt) {
    V3 focus{};
    unsigned count = 0;
    const auto& camera = v.camera;
    const V3 right = camera.right(), up = camera.up();
    const V3 absRight{std::abs(right.x), 0, std::abs(right.z)};
    const V3 absUp{std::abs(up.x), std::abs(up.y), std::abs(up.z)};
    float left = CameraDepthRange, rightEdge = -left, bottom = left, top = -left;

    // A tap frames without changing the angle. While following a single
    // formation at inspection scale, ease up over foreground scenery. Never
    // steer against an explicit orbit or tilt, and never move the actors.
    const bool inspect = dt > 0 && v.selected.size() == 1 && camera.span < 12.f &&
                         camera.elevation < Overhead && !orbitDrag && !key['E'] && !key['Q'] &&
                         !key[VK_PRIOR] && !key[VK_NEXT];
    const V3 back = inspect ? camera.back() : V3{};
    int blocked = 0, bodies = 0;
    for (Id id : v.selected) {
        const Unit* u = game.unit(id);
        if (!u)
            continue;
        V3 sum{};
        const int seen = display::bodies(game, *u, game.pose(*u), [&](const display::Body& b) {
            sum = sum + b.center;
            const float x = dot(b.center, right), y = dot(b.center, up);
            const float w = dot(b.half, absRight), h = dot(b.half, absUp);
            left = std::min(left, x - w);
            rightEdge = std::max(rightEdge, x + w);
            bottom = std::min(bottom, y - h);
            top = std::max(top, y + h);
            if (inspect && screened(game, back, b.foot + V3{0, Pitch * .5f, 0}))
                ++blocked;
        });
        if (seen) {
            focus = focus + sum * (1.f / seen);
            ++count;
            bodies += seen;
        }
    }
    if (!count) {
        key[VK_SPACE] = false;
        return;
    }
    v.camera.center = focus * (1.f / count);
    clampCamera();
    const float x = dot(camera.center, right), y = dot(camera.center, up);
    // Preserve the chosen magnification unless a split group would spill
    // outside the central 80% of the frame.
    const float fit = 2.5f * std::max(std::max(x-left, rightEdge-x) * v.height / v.width,
                                      std::max(y-bottom, top-y));
    v.camera.span = std::clamp(fit, camera.span, zoomLimit);
    if (blocked * 2 > bodies) {
        v.camera.elevation = std::min(Overhead, camera.elevation + 1.2f * dt);
        refitZoomLimit();
    }
}
void App::keydown(unsigned k, bool repeat) {
    // Auto-repeat can outlive a focus change, a menu transition or a
    // canceled follow. Only a fresh physical press can start a gesture.
    if (k > 255 || repeat)
        return;
    key[k] = v.playing();
    if(k==VK_F11){command({UiCmd::Fullscreen});return;}
    if(k==VK_F4){command({UiCmd::Sampling});return;}
    if(k==VK_F6){command({UiCmd::SyncDisplay});return;}
    if ((k == VK_F5 && !v.help && v.screen != Screen::Result) || (k == VK_ESCAPE && v.graphics)) {
        command({UiCmd::Graphics});
        return;
    }
    if (v.graphics) return;
    if (k == VK_F1) {
        command({UiCmd::Help});
        return;
    }
    if (k == VK_F2) {
        command({UiCmd::Audio});
        return;
    }
    if (k == VK_ESCAPE) {
        if (v.help)
            command({UiCmd::Help});
        else if (v.aiming != Action::None || leftDown || middleDown || chartDrag)
            cancel();
        else if (v.screen==Screen::Battle && v.orbitalDesk)
            command({UiCmd::Spaceport});
        else if (v.screen == Screen::Battle)
            command({UiCmd::Pause});
        else if (v.screen == Screen::Pause)
            command({UiCmd::Resume});
        else if (v.screen == Screen::Result)
            command({UiCmd::Setup});
        return;
    }
    if (v.help)
        return;
    if (k == VK_RETURN && v.screen == Screen::Setup) {
        command({UiCmd::Start});
        return;
    }
    if (k == 'P' && (v.screen == Screen::Pause || v.screen == Screen::Battle)) {
        command({v.screen == Screen::Pause ? UiCmd::Resume : UiCmd::Pause});
        return;
    }
    if (v.screen != Screen::Battle)
        return;
    if (k == 'L') {command({UiCmd::Spaceport});return;}
    if (k == VK_F3) {
        v.cleanView = !v.cleanView;
        hudReady = false;
        cancel();
        return;
    }
    if (k >= '1' && k <= '9') {
        unsigned g = k - '1';
        if (key[VK_CONTROL]) {
            groups[g] = v.selected;
            groupBuildings[g] = v.building;
            notify("Group " + std::to_string(g + 1) + " assigned");
        } else {
            cancel();
            key[VK_SPACE] = false;
            v.selected = groups[g];
            v.building = groupBuildings[g];
            syncSelection();
        }
        return;
    }
    if (k == 'A' && !v.selected.empty())
        command({UiCmd::AttackMove});
    else if (k == 'F' && !v.selected.empty())
        command({UiCmd::FireGround});
    else if (k == 'X' && !v.selected.empty())
        send(Action::Stop);
    else if (k == 'R' && v.aiming == Action::Build)
        v.buildYaw = std::fmod(v.buildYaw + Pi * .5f, Pi * 2);
    else if (k=='T'||k=='B') command({UiCmd::Build,int(k=='T'?Build::Trench:Build::Bunker)});
    else if (k == VK_SPACE || k == 'H') {
        if (k == VK_SPACE && !v.selected.empty()) {
            if (v.camera.span == zoomLimit)
                v.camera.span = TacticalSpan;
            focusSelection(0);
        } else if (k == VK_SPACE && game.building(v.building))
            center(game.building(v.building)->pos);
        else
            for (auto& b : game.buildings)
                if (b.owner == 0 && b.kind == Build::HQ) {
                    cancel();
                    v.orbitalDesk = false;
                    v.selected.clear();
                    v.building = b.id;
                    v.camera.span = TacticalSpan;
                    center(b.pos);
                    break;
                }
    }
}
LRESULT CALLBACK App::procedure(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_NCCREATE) {
        auto self = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(b)->lpCreateParams);
        self->hwnd = w;
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto self = reinterpret_cast<App*>(GetWindowLongPtrW(w, GWLP_USERDATA));
    return self ? self->event(m, a, b) : DefWindowProcW(w, m, a, b);
}
LRESULT App::event(UINT m, WPARAM a, LPARAM b) {
    auto mouse = [&] {
        POINT p{GET_X_LPARAM(b), GET_Y_LPARAM(b)};
        v.cursor = {float(p.x), float(p.y)};
        if (leftDown && !PtInRect(&dragBounds, p))
            v.dragging = true;
    };
    switch (m) {
    case WM_NCDESTROY: {
        auto old = hwnd;
        hwnd = nullptr;
        SetWindowLongPtrW(old, GWLP_USERDATA, 0);
        return DefWindowProcW(old, m, a, b);
    }
    case WM_CLOSE:
        quitting = true;
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(b);
        RECT r{0, 0, 960, 600};
        AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(hwnd));
        info->ptMinTrackSize = {r.right - r.left, r.bottom - r.top};
        return 0;
    }
    case WM_SIZE:
        hudReady = false;
        releaseDrag();
        if (a != SIZE_MINIMIZED) {
            pendingW = LOWORD(b);
            pendingH = HIWORD(b);
            if (fieldWindow)
                SetWindowPos(fieldWindow, nullptr, 0, 0, pendingW, pendingH,
                             SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);
            if (showFieldOnPresent)
                InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_DPICHANGED: {
        auto r = reinterpret_cast<RECT*>(b);
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_SETFOCUS:
        focused = true;
        return 0;
    case WM_KILLFOCUS:
        focused = false;
        std::fill(std::begin(key), std::end(key), false);
        cancel();
        if (soundReady && fieldLoad == FieldLoad::None)
            audio.ambience(game, v.camera, 0);
        return 0;
    case WM_INPUTLANGCHANGE:
    case WM_CANCELMODE:
        std::fill(std::begin(key), std::end(key), false);
        releaseDrag();
        return DefWindowProcW(hwnd, m, a, b);
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(hwnd, &paint);
        if (showFieldOnPresent) {
            const wchar_t* status = fieldLoad == FieldLoad::Preview ? L"Preparing field preview"
                                  : fieldLoad == FieldLoad::Deployment ? L"Preparing deployment"
                                  : v.screen == Screen::Battle ? L"Opening battlefield" : L"Opening briefing";
            paintPreparation(hwnd, dc, status, loadingRegion, loadingLobby);
        }
        EndPaint(hwnd, &paint);
        return 0;
    }
    default:
        break;
    }
    if (!ready || quitting || fieldLoad != FieldLoad::None)
        return DefWindowProcW(hwnd, m, a, b);
    switch (m) {
    case WM_KEYDOWN:
        keydown(unsigned(a), (b & (1ll << 30)) != 0);
        return 0;
    case WM_KEYUP:
    case WM_SYSKEYUP: // e.g. a key released while Alt is held
        if (a < 256)
            key[a] = false;
        return m == WM_SYSKEYUP ? DefWindowProcW(hwnd, m, a, b) : 0;
    case WM_CAPTURECHANGED:
        if (reinterpret_cast<HWND>(b) != hwnd)
            releaseDrag();
        return 0;
    case WM_MOUSEMOVE: {
        mouse();
        if (chartDrag) {
            auto i = ui.hit(v.cursor.x, v.cursor.y);
            if (i.cmd == UiCmd::MapJump)
                command(i);
            return 0;
        }
        if (middleDown) {
            if (orbitDrag) {
                v.camera.yaw=std::remainder(v.camera.yaw+(v.cursor.x-lastPan.x)*.0075f,2*Pi);
                v.camera.elevation=std::clamp(v.camera.elevation+(lastPan.y-v.cursor.y)*.005f,.48f,Overhead);
                refitZoomLimit();
            } else {
                float scale = v.camera.span / v.height;
                pan((lastPan.x-v.cursor.x)*scale,(v.cursor.y-lastPan.y)*scale/std::sin(v.camera.elevation));
            }
            lastPan = v.cursor;
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        if (!v.playing() || !hudReady)
            return 0;
        POINT c{GET_X_LPARAM(b), GET_Y_LPARAM(b)};
        ScreenToClient(hwnd, &c);
        v.cursor = {float(c.x), float(c.y)};
        const float span = std::clamp(v.camera.span * std::pow(.84f, GET_WHEEL_DELTA_WPARAM(a) / float(WHEEL_DELTA)),
                                      2.7f, zoomLimit);
        if (span == zoomLimit) {
            // The last outward detent is a whole-field overview even when
            // starting at a remote HQ or aiming the wheel near a client edge.
            v.camera.span = span;
            center({game.world.size * .5f, game.world.size * .5f});
            return 0;
        }
        if (key[VK_SPACE]) {
            v.camera.span = span;
            return 0;
        }
        V2 before = plane(v.camera.ray(float(c.x), float(c.y), v.width, v.height), v.camera.center.y);
        v.camera.span = span;
        V2 d = before - plane(v.camera.ray(float(c.x), float(c.y), v.width, v.height), v.camera.center.y);
        v.camera.center.x += d.x;
        v.camera.center.z += d.z;
        clampCamera();
        return 0;
    }
    case WM_MBUTTONDOWN:
    case WM_MBUTTONDBLCLK:
        mouse();
        if (v.playing() && hudReady && !chartDrag && !leftDown) {
            middleDown = true;
            orbitDrag = (a & MK_CONTROL) != 0 || key[VK_CONTROL];
            lastPan = v.cursor;
            SetCapture(hwnd);
        }
        return 0;
    case WM_MBUTTONUP:
        if (middleDown)
            releaseDrag();
        return 0;
    case WM_LBUTTONDOWN: {
        mouse();
        graphicsClick = v.graphics;
        if (!hudReady || middleDown)
            return 0;
        Intent intent = ui.hit(v.cursor.x, v.cursor.y);
        if (intent.cmd == UiCmd::Graphics) graphicsClick = true;
        if (intent.cmd != UiCmd::None) {
            if (intent.cmd == UiCmd::MapJump) {
                chartDrag = true;
                SetCapture(hwnd);
            }
            command(intent);
            return 0;
        }
        if (!v.playing())
            return 0;
        if (v.aiming != Action::None) {
            pickPoint();
            if (v.pointValid)
                send(v.aiming);
            else
                notify(v.aiming == Action::Build ? "Cannot place here: check clearance, control and funds"
                                                 : "Select a point inside the map");
            return 0;
        }
        key[VK_SPACE] = false;
        leftDown = true;
        v.dragging = false;
        v.dragStart = v.cursor;
        const UINT dpi = GetDpiForWindow(hwnd);
        const int dx = GetSystemMetricsForDpi(SM_CXDRAG, dpi), dy = GetSystemMetricsForDpi(SM_CYDRAG, dpi);
        const int x = int(v.cursor.x), y = int(v.cursor.y);
        dragBounds = {x - dx, y - dy, x + dx + 1, y + dy + 1};
        SetCapture(hwnd);
        return 0;
    }
    case WM_LBUTTONDBLCLK: {
        mouse();
        // The second half of a double-click can arrive over the field after dismissal.
        if (graphicsClick || !hudReady || middleDown)
            return 0;
        if (ui.hit(v.cursor.x, v.cursor.y).cmd != UiCmd::None || v.aiming != Action::None)
            return event(WM_LBUTTONDOWN, a, b);
        if (!v.playing())
            return 0;
        auto h = pickObject(game,v,v.cursor,PickScope::Player);
        if (const Unit* u = game.unit(h.unit)) {
            key[VK_SPACE] = false;
            const bool add = (a & MK_SHIFT) || key[VK_SHIFT];
            if (!add)
                v.selected.clear();
            v.building = 0;
            const V3 back = v.camera.back();
            for (auto& q : game.units) {
                if(q.owner!=0 || q.kind!=u->kind)continue;
                bool onscreen = q.id == h.unit; // the original hit may be on an exposed edge
                if (!onscreen) display::bodies(game,q,game.pose(q),[&](const display::Body& b) {
                    if (onscreen) return;
                    const auto p=v.camera.project(b.center,v.width,v.height);
                    onscreen = p.x >= 0 && p.y >= 0 && p.x < v.width && p.y < v.height &&
                               ui.hit(p.x,p.y).cmd == UiCmd::None && !screened(game,back,b.center);
                });
                if (onscreen && (!add || !includes(v.selected, q.id)))
                    v.selected.push_back(q.id);
            }
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        mouse();
        if (chartDrag) {
            auto i = ui.hit(v.cursor.x, v.cursor.y);
            if (i.cmd == UiCmd::MapJump)
                command(i);
            releaseDrag();
            return 0;
        }
        if (!leftDown)
            return 0;
        bool add = (a & MK_SHIFT) || key[VK_SHIFT];
        if (v.dragging) {
            if (!add)
                v.selected.clear();
            v.building = 0;
            const float x0 = std::max(0.f, std::min(v.cursor.x, v.dragStart.x));
            const float x1 = std::min(float(v.width), std::max(v.cursor.x, v.dragStart.x));
            const float y0 = std::max(0.f, std::min(v.cursor.y, v.dragStart.y));
            const float y1 = std::min(float(v.height), std::max(v.cursor.y, v.dragStart.y));
            for (auto& u : game.units) {
                if (u.owner != 0)
                    continue;
                bool inside=false;
                display::bodies(game,u,game.pose(u),[&](const display::Body& b) {
                    const auto p=v.camera.project(b.center,v.width,v.height);
                    inside|=p.x>=x0 && p.x<=x1 && p.y>=y0 && p.y<=y1;
                });
                if(inside && !includes(v.selected,u.id))v.selected.push_back(u.id);
            }
            if (!v.selected.empty())
                play(Cue::Select, xz(v.camera.center));
        } else if (ui.hit(v.cursor.x, v.cursor.y).cmd == UiCmd::None) {
            pickPoint();
            select(v.cursor, add);
        }
        releaseDrag();
        return 0;
    }
    case WM_RBUTTONDOWN:
    case WM_RBUTTONDBLCLK: {
        mouse();
        if (!v.playing() || !hudReady || chartDrag || leftDown || middleDown)
            return 0;
        if (v.aiming != Action::None) {
            cancel();
            return 0;
        }
        if (ui.hit(v.cursor.x, v.cursor.y).cmd != UiCmd::None)
            return 0;
        if (!v.selected.empty()) {
            auto t = pickObject(game,v,v.cursor,PickScope::Hostile);
            if (t.unit || t.building) {
                send(Action::Attack, t.unit ? t.unit : t.building);
                return 0;
            }
        }
        pickPoint();
        if (v.pointValid) {
            if (!v.selected.empty())
                send(Action::Move);
            else if (v.building)
                send(Action::Rally);
        }
        return 0;
    }
    default:
        return DefWindowProcW(hwnd, m, a, b);
    }
}
void App::advance(float dt) {
    if (!ready || quitting)
        return;
    // Coalesce atlas choices before drawing. A Setup request always replaces
    // the retired match, even when the atlas is reopening on the same seed.
    if (fieldLoad == FieldLoad::None && v.screen == Screen::Setup && !sameTerrain(v.draft, game.config))
        requestField(FieldLoad::Preview);
    if (fieldLoad != FieldLoad::None) {
        prepareField();
        if (quitting) return;
    }
    if (pendingW > 0 && pendingH > 0) {
        if (pendingW != v.width || pendingH != v.height) {
            std::string e;
            ui.releaseTarget();
            if (!renderer.resize(pendingW, pendingH, e))
                throw std::runtime_error("Resize: " + e);
            v.width = pendingW;
            v.height = pendingH;
            refitZoomLimit();
        }
        pendingW = pendingH = 0;
    }
    dt = std::max(dt, 0.f);
    v.realTime += dt;
    const bool measure = v.showFps && v.playing() && focused;
    if (!measure || !measuringPlay) {
        v.fps = fpsDuration = 0;
        fpsFrames = 0;
    } else if (dt > 0) {
        fpsDuration += dt;
        ++fpsFrames;
        if (fpsDuration >= .65f) {
            v.fps = fpsFrames / fpsDuration;
            fpsDuration = 0;
            fpsFrames = 0;
        }
    }
    measuringPlay = measure;
    dt = std::min(dt, .18f);
    if (v.screen == Screen::Setup) {
        game.world.stepPaperPreview(dt,game.air);
        previewTime += dt;
        v.camera.yaw = BriefingYaw + .1f * std::sin(previewTime * .075f);
    }
    if (v.playing()) {
        if (dt > 0) {
            float speed = v.camera.span * dt * .75f;
            int horizontal = (key[VK_RIGHT] || key['D']) - (key[VK_LEFT] || (key['A'] && v.selected.empty())),
                vertical = (key[VK_UP] || key['W']) - (key[VK_DOWN] || key['S']);
            if (horizontal || vertical)
                pan(float(horizontal) * speed, float(vertical) * speed);
            const int turn = key['E'] - key['Q'], tilt = key[VK_PRIOR] - key[VK_NEXT];
            if (turn || tilt) {
                v.camera.yaw = std::remainder(v.camera.yaw + turn * dt * 1.22f, 2 * Pi);
                v.camera.elevation = std::clamp(v.camera.elevation + tilt * dt * .9f, .48f, Overhead);
                refitZoomLimit();
            }
        }
        const auto phaseBefore=game.orbit.phase;
        const int sponsor=game.orbit.owner;
        const auto payload=game.orbit.payload;
        game.step(dt * BattlePaces[v.pace].rate);
        if(sponsor>=0 && game.players[sponsor].team==game.players[0].team && phaseBefore!=game.orbit.phase){
            if(game.orbit.phase==LaunchPhase::AwaitingTransfer)
                notify("Satellite ready at the works. Open Spaceport [L] to dispatch.");
            else if(phaseBefore==LaunchPhase::Ascent && game.orbit.phase==LaunchPhase::Idle)
                notify(payload==SatKind::Recon?"Recon online: full-map vision for your team.":"Relay online: full-map communications for your team.");
            else if(game.orbit.phase==LaunchPhase::Idle)
                notify("Orbital shipment lost before launch. No coverage deployed.");
        }
        if (game.status != Status::Running) {
            v.screen = Screen::Result;
            cancel();
        }
        syncSelection();
        if (v.screen == Screen::Battle && key[VK_SPACE] && dt > 0)
            focusSelection(dt);
        pickPoint();
    }
    if (soundReady) {
        for (auto& s : game.sounds)
            if (v.screen != Screen::Setup)
                audio.play(s, v.camera);
        audio.ambience(game, v.camera, v.playing() && focused ? dt : 0);
    }
    game.sounds.clear();
}
void App::frame(float dt,bool vsync,const fs::path& capture) {
    if (!ready || quitting) return;
    advance(dt);
    if (quitting) return;
    renderer.draw(game,v,std::clamp(dt,0.f,.18f));
    ui.draw(renderer.overlay(), game, v);
    hudReady = !ui.targetLost();
    if (!hudReady)
        renderer.restoreOverlay();
    captureOk = false;
    if (!capture.empty() && hudReady)
        captureOk = renderer.capture(capture.wstring());
    if (showFieldOnPresent)
        ShowWindow(fieldWindow, SW_SHOWNA);
    if (renderer.present(vsync) && graphicsPending && hudReady) {
        graphicsPending = false;
        v.graphicsSaveFailed = !saveGraphics();
        if (v.graphicsSaveFailed && !v.graphics)
            notify("Cannot save graphics beside the game. Changes apply this session only.");
    }
    if (showFieldOnPresent) {
        showFieldOnPresent = false;
        SetWindowTextW(hwnd, WindowTitle);
    }
    game.world.acknowledge();
    game.world.effects.clear();
}
int App::run() {
    using Clock = std::chrono::steady_clock;
    auto prev = Clock::now();
    while (!quitting) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT)
                return int(m.wParam);
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        if (quitting)
            break;
        if (IsIconic(hwnd)) {
            WaitMessage();
            prev = Clock::now();
            continue;
        }
        auto now = Clock::now();
        const bool active = v.playing() && focused;
        frame(std::chrono::duration<float>(now-prev).count(), v.verticalSync || !active);
        if (active && v.frameLimit) {
            // Present (including VSync) spends part of the budget. Wait only the balance,
            // without changing timer resolution system-wide or spinning on the game thread.
            using Tick = std::chrono::duration<LONGLONG, std::ratio<1, 10000000>>;
            const auto end = now + Tick(10000000 / v.frameLimit);
            static const std::unique_ptr<void, decltype(&CloseHandle)> timer(
                CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                       TIMER_MODIFY_STATE | SYNCHRONIZE), CloseHandle);
            LARGE_INTEGER due{};
            due.QuadPart = std::chrono::duration_cast<Tick>(Clock::now() - end).count();
            if (due.QuadPart < 0) {
                if (timer && SetWaitableTimer(timer.get(), &due, 0, nullptr, nullptr, FALSE))
                    WaitForSingleObject(timer.get(), INFINITE);
                else
                    std::this_thread::sleep_until(end);
            }
        }
        prev = now;
    }
    return 0;
}
} // namespace vf
