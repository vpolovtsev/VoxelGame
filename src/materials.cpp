#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <ostream>
#include "materials.hpp"

namespace vf {
namespace {
using Microsoft::WRL::ComPtr;
using View = ID3D11ShaderResourceView;
constexpr UINT width = 1024, levels = 11, layers = 25, count = levels * layers;
constexpr const char* names[layers] = {"turf", "earth", "sand", "rock", "asphalt", "concrete", "brick",
                                      "boards", "bark", "metal", "snow", "roof", "meadow", "forest duff",
                                      "dry grass", "river gravel", "plaster", "corrugated iron", "broken sward",
                                      "worked earth", "stony ground", "alluvial sand", "weathered pavement",
                                      "drift snow", "pasture mosaic"};
constexpr const wchar_t* paths[] = {L"assets/materials/albedo.dds", L"assets/materials/detail.dds"};
constexpr const char* labels[] = {"albedo.dds", "detail.dds"};
constexpr DXGI_FORMAT formats[] = {DXGI_FORMAT_BC7_UNORM_SRGB, DXGI_FORMAT_BC7_UNORM};
constexpr UINT blocks(UINT mip) { return ((width >> mip) + 3) / 4; }
constexpr UINT sliceBytes() {
    UINT size = 0;
    for (UINT mip = 0; mip < levels; ++mip) size += blocks(mip) * blocks(mip) * 16;
    return size;
}
using Header = std::array<uint32_t, 37>; // DDS magic + 124-byte DDS_HEADER + 20-byte DDS_HEADER_DXT10
// One unpaired slice for wreck pigment / plumes, then the four prints and
// 4x4 window atlas in albedo only. No unused normal maps or extra binding.
constexpr UINT printLayers = 4, artLayers = printLayers + 1, uploadCount = count + (1 + artLayers) * levels;
constexpr UINT cloudProbes = 8 * 5, printBase = count + cloudProbes + levels;
constexpr UINT probeCount = printBase + artLayers * levels;

bool succeeded(HRESULT hr, const char* operation, std::string& why) {
    if (SUCCEEDED(hr)) return true;
    char message[128];
    std::snprintf(message, sizeof(message), "%s (0x%08lX)", operation, static_cast<unsigned long>(hr));
    why = message;
    return false;
}

// Files contain complete mip chains in D3D order. Keep their pages mapped
// through the immutable upload; appending the atlas does not copy either file.
struct Mapping {
    const uint8_t* data = nullptr;
    ~Mapping() { if (data) UnmapViewOfFile(data); }
    bool open(const wchar_t* path, UINT slices, DXGI_FORMAT format, std::string& why) {
        HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return succeeded(HRESULT_FROM_WIN32(GetLastError()), "open material array", why);
        LARGE_INTEGER size{};
        if (!GetFileSizeEx(file, &size) || size.QuadPart != LONGLONG(sizeof(Header)) + LONGLONG(slices) * sliceBytes()) {
            CloseHandle(file); why = "wrong length for a complete 1K BC7 array"; return false;
        }
        HANDLE section = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
        const DWORD mappingError = section ? ERROR_SUCCESS : GetLastError();
        CloseHandle(file);
        if (!section) return succeeded(HRESULT_FROM_WIN32(mappingError), "map material file", why);
        data = static_cast<const uint8_t*>(MapViewOfFile(section, FILE_MAP_READ, 0, 0, 0));
        const DWORD viewError = data ? ERROR_SUCCESS : GetLastError();
        CloseHandle(section);
        if (!succeeded(HRESULT_FROM_WIN32(viewError), "read material mapping", why)) return false;
        Header h;
        std::memcpy(h.data(), data, sizeof(h));
        if (h[0] != 0x20534444 || h[1] != 124 || h[2] != 0xa1007 || h[3] != width || h[4] != width ||
            h[5] != width * width || h[6] || h[7] != levels || h[19] != 32 || h[20] != 4 || h[21] != 0x30315844 ||
            h[27] != 0x401008 || h[28] || h[32] != uint32_t(format) || h[33] != 3 || h[34] ||
            h[35] != slices || h[36] != (format == formats[0] ? 3u : 4u)) {
            why = "invalid typed BC7 descriptor, array size or mip chain"; return false;
        }
        return true;
    }
};

// The headless test compares each complete subresource to the locked pack and
// independently probes what D3D actually returns (including sRGB decoding).
struct Reference { uint32_t crc[2]; uint8_t mean[8]; };
static_assert(sizeof(Reference) == 16);
constexpr auto crcTable() {
    std::array<uint32_t, 256> t{};
    for (unsigned i = 0; i < t.size(); ++i) {
        uint32_t x = i;
        for (int b = 0; b < 8; ++b) x = (x >> 1) ^ (x & 1 ? 0xedb88320u : 0u);
        t[i] = x;
    }
    return t;
}
uint32_t checksum(const uint8_t* p, UINT bytes) {
    static constexpr auto table = crcTable();
    uint32_t crc = ~0u;
    for (UINT i = 0; i < bytes; ++i) crc = (crc >> 8) ^ table[(crc ^ p[i]) & 255];
    return ~crc;
}

bool readArray(ID3D11Device* dev, unsigned kind, const Reference* reference, ComPtr<View>& srv, std::string& why) {
    Mapping photos, supplement, prints, rooms;
    if (!photos.open(paths[kind], layers, formats[kind], why)) return false;
    if (!supplement.open(kind ? L"assets/materials/plumes.dds" : L"assets/materials/wreck-metal.dds", 1, formats[kind], why)) {
        why = std::string(kind ? "plumes.dds: " : "wreck-metal.dds: ") + why; return false;
    }
    if (!kind && !prints.open(L"assets/materials/civic-prints.dds", printLayers, formats[0], why)) {
        why = "civic-prints.dds: " + why; return false;
    }
    if (!kind && !rooms.open(L"assets/materials/window-rooms.dds", 1, formats[0], why)) {
        why = "window-rooms.dds: " + why; return false;
    }
    const UINT slices = layers + 1 + (kind ? 0 : artLayers);
    std::array<D3D11_SUBRESOURCE_DATA, uploadCount> init;
    const uint8_t* src = photos.data + sizeof(Header);
    for (UINT layer = 0; layer < slices; ++layer) {
        if (layer == layers) src = supplement.data + sizeof(Header);
        if (layer == layers + 1) src = prints.data + sizeof(Header);
        if (layer == layers + 1 + printLayers) src = rooms.data + sizeof(Header);
        for (UINT mip = 0; mip < levels; ++mip) {
            const UINT row = D3D11CalcSubresource(mip, layer, levels);
            const UINT pitch = blocks(mip) * 16, bytes = pitch * blocks(mip);
            if (reference && layer < layers && checksum(src, bytes) != reference[row].crc[kind]) {
                why = std::string(names[layer]) + ", mip " + std::to_string(mip) + ": BC7 payload checksum mismatch";
                return false;
            }
            init[row] = {src, pitch, bytes};
            src += bytes;
        }
    }
    D3D11_TEXTURE2D_DESC d{};
    d.Width = d.Height = width; d.ArraySize = slices; d.MipLevels = levels; d.Format = formats[kind];
    d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_IMMUTABLE; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> tex;
    return succeeded(dev->CreateTexture2D(&d, init.data(), &tex), "upload immutable material array", why) &&
           succeeded(dev->CreateShaderResourceView(tex.Get(), nullptr, &srv), "create material array view", why);
}

bool readPair(ID3D11Device* dev, const Reference* reference, ComPtr<View> (&views)[2], std::string& why) {
    for (unsigned i = 0; i < 2; ++i) if (!readArray(dev, i, reference, views[i], why)) {
        why = std::string(labels[i]) + ": " + why; return false;
    }
    return true;
}

// One platform decoder, shared by the game and test. Do not introduce a second
// subtly different BC7 decoder just for validation. No window or hardware GPU needed.
bool probeLibrary(std::string& why) {
    std::ifstream in("assets/materials/probes.bin", std::ios::binary);
    std::array<uint32_t, 4> header{};
    std::array<Reference, count> reference;
    if (!in.read(reinterpret_cast<char*>(header.data()), sizeof(header)) ||
        header != std::array<uint32_t, 4>{0x3152504d, width, layers, levels} ||
        !in.read(reinterpret_cast<char*>(reference.data()), sizeof(reference)) || in.peek() != EOF) {
        why = "missing or invalid source-domain probe table"; return false;
    }
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    const D3D_FEATURE_LEVEL requested = D3D_FEATURE_LEVEL_11_0;
    if (!succeeded(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &requested, 1,
                                     D3D11_SDK_VERSION, &dev, nullptr, &ctx), "open WARP probe device", why)) return false;
    ComPtr<View> views[2];
    if (!readPair(dev.Get(), reference.data(), views, why)) return false;
    static constexpr char probe[] = R"(
Texture2DArray<float4> baseMap : register(t0);
Texture2DArray<float4> detailMap : register(t1);
struct Result { float4 color; float4 detail; };
RWStructuredBuffer<Result> outputData : register(u0);
// Probe the same frame packing and optical channels as particle playback.
float4 cloudProbe(uint variant, uint key, uint layer) {
    uint frame=key&7u,mip=key>>3,tile=256u>>mip;
    uint a = 8 * variant + frame, b = 8 * variant + (frame == 7 ? 6 : frame + 1);
    uint2 base = uint2(a & 3, a >> 2) * tile, other = uint2(b & 3, b >> 2) * tile;
    float4 prop = 0;
    [loop] for (uint y=0; y<16; ++y) [loop] for (uint x=0; x<16; ++x) {
        uint2 p = (2*uint2(x,y)+1)*tile/32;
        float4 s = detailMap.Load(int4(base+p,layer,mip));
        prop.x += s.a / 256;
        prop.z += abs(s.a - detailMap.Load(int4(other+p,layer,mip)).a) / 256;
        float3 light=saturate(s.rgb/max(s.a,1./255.));
        prop.w=max(prop.w,s.a*length(2*light.rg-1)*(1-light.b));
    }
    // Every rim texel, not a coarse grid that could miss one leaking block.
    [loop] for(uint k=0;k<tile;++k){
        uint2 p=base+uint2(k,0),q=base+uint2(0,k);
        prop.y=max(prop.y,max(detailMap.Load(int4(p,layer,mip)).a,detailMap.Load(int4(q,layer,mip)).a));
        prop.y=max(prop.y,max(detailMap.Load(int4(p+uint2(0,tile-1),layer,mip)).a,
                              detailMap.Load(int4(q+uint2(tile-1,0),layer,mip)).a));
    }
    return prop;
}
[numthreads(1,1,1)] void main(uint3 id : SV_DispatchThreadID) {
    uint w,h,total,mips; baseMap.GetDimensions(id.x,w,h,total,mips);
    uint dw,dh,slices,dm; detailMap.GetDimensions(0,dw,dh,slices,dm);
    uint layers=slices-1;
    Result r; r.color = 0; r.detail = 0;
    const uint printRow=layers+(40+mips-1)/mips;
    if(id.y>=printRow){
        uint edition=id.y-printRow;
        float low=1,high=0;
        for(uint y=0;y<16;++y)for(uint x=0;x<16;++x){
            uint2 p=(2*uint2(x,y)+1)*uint2(w,h)/32;
            float4 s=baseMap.Load(int4(p,layers+1+edition,id.x));
            r.color+=s/256.;float value=dot(s.rgb,float3(.2126,.7152,.0722));
            low=min(low,value);high=max(high,value);
        }
        // Source-art landmarks: market tomato, ferry sky, cycle-service
        // vermilion panel and the coffee shop's plum enamel (top-left UVs).
        static const float2 landmark[5]={float2(.22,.57),float2(.75,.07),float2(.86,.175),float2(.93,.667),float2(.5,.5)};
        float4 mark=baseMap.Load(int4(uint2(landmark[edition]*uint2(w,h)),layers+1+edition,id.x));
        r.detail=float4(low,high,mark.r,mark.b);
        outputData[layers*mips+40+mips+edition*mips+id.x]=r;return;
    }
    if(id.y>=layers) {
        uint key=(id.y-layers)*mips+id.x;
        if(key<40){
            r.color=cloudProbe(0,key,layers);r.detail=cloudProbe(1,key,layers);
            outputData[layers*mips+key]=r;
        }
        if(id.y==layers){
            float4 mean=0;float low=1,high=0;
            for(uint y=0;y<8;++y) for(uint x=0;x<8;++x){
                uint2 p=(2*uint2(x,y)+1)*uint2(w,h)/16;
                float4 s=baseMap.Load(int4(p,layers,id.x));mean+=s/64.;
                float grey=dot(s.rgb,float3(.2126,.7152,.0722));
                low=min(low,grey);high=max(high,grey);
            }
            r.color=mean;r.detail=float4(low,high,0,0);outputData[layers*mips+40+id.x]=r;
        }
        return;
    }
    for (uint y=0; y<8; ++y) for (uint x=0; x<8; ++x) {
        uint2 p = ((2 * uint2(x,y) + 1) * uint2(w,h)) / 16;
        int4 address = int4(p,id.y,id.x);
        r.color += baseMap.Load(address); r.detail += detailMap.Load(address);
    }
    r.color *= 1.0/64; r.detail *= 1.0/64; outputData[id.y*mips+id.x] = r;
})";
    ComPtr<ID3DBlob> compiled, log;
    if (!succeeded(D3DCompile(probe, sizeof(probe) - 1, "material probes", nullptr, nullptr, "main", "cs_5_0",
                              D3DCOMPILE_ENABLE_STRICTNESS, 0, &compiled, &log), "compile material probe", why)) {
        if (log) why += ": " + std::string(static_cast<const char*>(log->GetBufferPointer()), log->GetBufferSize());
        return false;
    }
    ComPtr<ID3D11ComputeShader> shader;
    if (!succeeded(dev->CreateComputeShader(compiled->GetBufferPointer(), compiled->GetBufferSize(), nullptr, &shader),
                   "create material probe", why)) return false;
    D3D11_BUFFER_DESC d{};
    d.ByteWidth = probeCount * 8 * sizeof(float); d.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
    d.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED; d.StructureByteStride = 8 * sizeof(float);
    ComPtr<ID3D11Buffer> results, readback;
    ComPtr<ID3D11UnorderedAccessView> uav;
    D3D11_UNORDERED_ACCESS_VIEW_DESC uv{};
    uv.ViewDimension = D3D11_UAV_DIMENSION_BUFFER; uv.Buffer.NumElements = probeCount;
    if (!succeeded(dev->CreateBuffer(&d, nullptr, &results), "create probe results", why) ||
        !succeeded(dev->CreateUnorderedAccessView(results.Get(), &uv, &uav), "create probe result view", why)) return false;
    d.Usage = D3D11_USAGE_STAGING; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    d.BindFlags = d.MiscFlags = d.StructureByteStride = 0;
    if (!succeeded(dev->CreateBuffer(&d, nullptr, &readback), "create probe readback", why)) return false;
    View* inputs[] = {views[0].Get(), views[1].Get()};
    ctx->CSSetShaderResources(0, 2, inputs); ctx->CSSetShader(shader.Get(), nullptr, 0);
    ctx->CSSetUnorderedAccessViews(0, 1, uav.GetAddressOf(), nullptr);
    ctx->Dispatch(levels, layers + (cloudProbes + levels - 1) / levels + artLayers, 1);
    ID3D11UnorderedAccessView* unbind = nullptr;
    ctx->CSSetUnorderedAccessViews(0, 1, &unbind, nullptr); ctx->CopyResource(readback.Get(), results.Get());
    D3D11_MAPPED_SUBRESOURCE data{};
    if (!succeeded(ctx->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &data), "read sampled material properties", why)) return false;
    const float* values = static_cast<const float*>(data.pData);
    bool valid = true;
    for (UINT sub = 0; sub < count && valid; ++sub) for (UINT c = 0; c < 8; ++c) {
        const float expected = reference[sub].mean[c] / 255.f;
        // The reference comes from the uncompressed maps, not a second BC7 decode.
        if (!(std::abs(values[sub * 8 + c] - expected) <= .035f)) {
            why = std::string(names[sub / levels]) + ", mip " + std::to_string(sub % levels) + ", channel " +
                  std::to_string(c) + ": sampled " + std::to_string(values[sub * 8 + c]) +
                  ", expected source mean " + std::to_string(expected);
            valid = false; break;
        }
    }
    for (UINT key = 0; key < cloudProbes && valid; ++key) for (UINT variant = 0; variant < 2 && valid; ++variant) {
        const float* p = values + (count + key) * 8 + variant * 4;
        // Enough optical mass and shaded relief to read, transparent apron even at distance,
        // and successive frames that evolve without popping or looping a static image.
        valid = p[0] > .035f && p[0] < .50f && p[1] < .05f &&
                p[2] > .001f && p[2] < .14f && p[3] > .008f;
        if (!valid) why = "optical atlas cloud " + std::to_string(variant) + ", frame " +
            std::to_string(key % 8) + ", mip " + std::to_string(key / 8) + ": mass " + std::to_string(p[0]) +
            ", apron " + std::to_string(p[1]) + ", motion " + std::to_string(p[2]) + ", relief " + std::to_string(p[3]);
    }
    const float* metal = values + (count + cloudProbes) * 8;
    const float* tail = metal + (levels-1) * 8;
    for (UINT mip = 0; mip < levels && valid; ++mip) {
        const float* v = metal + mip * 8;
        // An opaque photographed finish with variation up close must converge
        // to its area-weighted linear color, not to black or to encoded sRGB.
        valid = v[3] > .99f && tail[0] > .012f && tail[0] < .72f &&
                (mip != 0 || v[5]-v[4] > .025f);
        for (int c=0;c<3;++c) valid &= std::abs(v[c]-tail[c]) < .085f;
        if (!valid) why = "burned-metal photograph: invalid sampled color or mip chain at mip " + std::to_string(mip);
    }
    constexpr float paintMarks[4][2]={{.6172f,.0395f},{.0307f,.1500f},{.5776f,.0666f},{.0865f,.0452f}};
    constexpr float paintMeans[4][3]={{.63745f,.46831f,.26482f},{.36597f,.38113f,.31774f},
                                      {.53260f,.37813f,.27265f},{.19903f,.12891f,.09939f}};
    for (UINT edition=0; edition<printLayers && valid; ++edition) {
        const float* ink = values + (printBase + edition*levels)*8;
        const float* mean = ink + (levels-1)*8;
        valid = std::abs(ink[6]-paintMarks[edition][0])<.025f && std::abs(ink[7]-paintMarks[edition][1])<.025f;
        for(int c=0;c<3;++c)valid &= std::abs(mean[c]-paintMeans[edition][c])<.018f;
        if(!valid)why="civic print "+std::to_string(edition+1)+": art edition, UV orientation or linear color does not match the source";
        for (UINT mip=0; mip<levels && valid; ++mip) {
            const float* v = ink + mip*8;
            valid = v[3]>.99f && (mip!=0 || v[5]-v[4]>.20f);
            for (int c=0;c<3;++c) valid &= std::abs(v[c]-mean[c]) < .105f;
            if (!valid) why="civic print "+std::to_string(edition+1)+": missing ink, transparent stock or lost linear pigment at mip "+std::to_string(mip);
        }
    }
    const float* rooms = values + (printBase + printLayers*levels)*8;
    constexpr float interiorMean[3]={.11057f,.10166f,.08018f};
    for (UINT mip=0; mip<levels && valid; ++mip) {
        const float* v=rooms+mip*8;
        valid = v[3]>.99f && (mip || v[5]-v[4]>.16f);
        for (int c=0;c<3;++c)valid &= std::abs(v[c]-interiorMean[c])<(mip<5?.04f:.015f);
        if (!valid) why="Window interiors: missing contrast, alpha or linear color at mip "+std::to_string(mip);
    }
    ctx->Unmap(readback.Get(), 0);
    return valid;
}
} // namespace

bool loadMaterialLibrary(ID3D11Device* dev, ID3D11DeviceContext*, View** albedo, View** detail, std::string& error) {
    *albedo = *detail = nullptr;
    ComPtr<View> views[2];
    if (!readPair(dev, nullptr, views, error)) return false;
    *albedo = views[0].Detach(); *detail = views[1].Detach();
    return true;
}

bool testMaterials(std::ostream& out) {
    std::string error;
    if (!probeLibrary(error)) { out << "Material library: " << error << '\n'; return false; }
    out << "Material library: " << layers << " paired photographic stocks, " << count * 2 << " BC7 slice/mips checked; "
        << "WARP sampled burned steel, four civic prints, 16 window interiors at all " << levels << " mips and both animated optical-depth clouds.\n";
    return true;
}
} // namespace vf
