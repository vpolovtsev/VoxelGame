#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <iomanip>
#include <iostream>
#include <vector>

using Microsoft::WRL::ComPtr;
namespace {
struct Monitors {
    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    Monitors() {
        UINT32 p=0,m=0; constexpr UINT32 flags=QDC_ONLY_ACTIVE_PATHS;
        if(GetDisplayConfigBufferSizes(flags,&p,&m)!=ERROR_SUCCESS)return;
        paths.resize(p);std::vector<DISPLAYCONFIG_MODE_INFO> modes(m);
        if(QueryDisplayConfig(flags,&p,paths.data(),&m,modes.data(),nullptr)!=ERROR_SUCCESS){paths.clear();return;}
        paths.resize(p);
    }
    void print(const DXGI_OUTPUT_DESC& out) const {
        DEVMODEW dm{};dm.dmSize=sizeof(dm);
        if(!out.AttachedToDesktop||!EnumDisplaySettingsW(out.DeviceName,ENUM_CURRENT_SETTINGS,&dm))return;
        auto hz=double(dm.dmDisplayFrequency);std::wstring label;
        for(const auto& p:paths) {
            DISPLAYCONFIG_SOURCE_DEVICE_NAME src{};src.header={DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME,sizeof(src),p.sourceInfo.adapterId,p.sourceInfo.id};
            if(DisplayConfigGetDeviceInfo(&src.header)!=ERROR_SUCCESS||wcscmp(src.viewGdiDeviceName,out.DeviceName)!=0)continue;
            DISPLAYCONFIG_TARGET_DEVICE_NAME target{};target.header={DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME,sizeof(target),p.targetInfo.adapterId,p.targetInfo.id};
            if(DisplayConfigGetDeviceInfo(&target.header)==ERROR_SUCCESS)label=target.monitorFriendlyDeviceName;
            auto rate=p.targetInfo.refreshRate;if(rate.Numerator&&rate.Denominator)hz=double(rate.Numerator)/rate.Denominator;
            break;
        }
        MONITORINFO mon{sizeof(mon)};GetMonitorInfoW(out.Monitor,&mon);
        std::wcout<<L"  "<<out.DeviceName<<L"  "<<label<<L"  "<<dm.dmPelsWidth<<L'x'<<dm.dmPelsHeight<<L" @ "<<std::fixed<<std::setprecision(2)<<hz<<L" Hz"
                  <<L"  desktop origin ("<<out.DesktopCoordinates.left<<L','<<out.DesktopCoordinates.top<<L')'<<((mon.dwFlags&MONITORINFOF_PRIMARY)?L"  primary":L"")<<L'\n';
    }
};
}
int wmain(){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    ComPtr<IDXGIFactory1> factory;if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))return 1;
    Monitors monitors;
    for(UINT i=0;;++i){
        ComPtr<IDXGIAdapter1> a;HRESULT hr=factory->EnumAdapters1(i,&a);if(hr==DXGI_ERROR_NOT_FOUND)break;if(FAILED(hr))return 1;
        DXGI_ADAPTER_DESC1 desc{};if(FAILED(a->GetDesc1(&desc)))return 1;if(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)continue;
        bool desktop=false;
        for(UINT j=0;;++j){ComPtr<IDXGIOutput> output;hr=a->EnumOutputs(j,&output);if(hr==DXGI_ERROR_NOT_FOUND)break;if(FAILED(hr))return 1;
            DXGI_OUTPUT_DESC out{};if(SUCCEEDED(output->GetDesc(&out))&&out.AttachedToDesktop){
                if(!desktop){std::wcout<<desc.Description<<L'\n';desktop=true;}monitors.print(out);
            }}
        if(!desktop)continue;
        ComPtr<ID3D12Device> dev;if(FAILED(D3D12CreateDevice(a.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev)))){std::wcout<<L"  D3D12 device unavailable\n";continue;}
        D3D12_FEATURE_DATA_D3D12_OPTIONS5 rt{};D3D12_FEATURE_DATA_D3D12_OPTIONS6 vrs{};
        auto ray=SUCCEEDED(dev->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5,&rt,sizeof(rt)))?rt.RaytracingTier:D3D12_RAYTRACING_TIER_NOT_SUPPORTED;
        auto shading=SUCCEEDED(dev->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS6,&vrs,sizeof(vrs)))?int(vrs.VariableShadingRateTier):0;
        std::wcout<<L"  D3D12 capability (not the active game renderer): DXR "<<(ray>=D3D12_RAYTRACING_TIER_1_1?L"1.1":ray>=D3D12_RAYTRACING_TIER_1_0?L"1.0":L"unsupported")<<L"; variable-rate shading tier "<<shading<<L'\n';
    }
    return 0;
}
