#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d2d1_1.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_5.h>
#include <wrl/client.h>
#include "front.hpp"
#include "unit_display.hpp"
#include "materials.hpp"
#include "sky.hpp"
#include "solar.hpp"
#include "siteworks.hpp"
#include "aftermath_render.hpp"
#include "activity_light.hpp"
#include "solar_history.hpp"
#include "weather_strips.hpp"
#include <iterator>
#include <cstdio>
#include <cstring>
#include <cstddef>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <stdexcept>

namespace vf {
namespace {
using Microsoft::WRL::ComPtr;
using Device=ID3D11Device;
using Context=ID3D11DeviceContext;
using Buffer=ID3D11Buffer;
using SRV=ID3D11ShaderResourceView;
void check(HRESULT hr,const char* operation){
 if(FAILED(hr)){char code[20];std::snprintf(code,sizeof(code)," (0x%08lX)",static_cast<unsigned long>(hr));throw std::runtime_error(std::string(operation)+code);}
}
std::string utf8(const wchar_t* text){
 const int n=static_cast<int>(std::wcslen(text));if(!n)return {};
 std::string s(WideCharToMultiByte(CP_UTF8,0,text,n,nullptr,0,nullptr,nullptr),'\0');
 WideCharToMultiByte(CP_UTF8,0,text,n,s.data(),static_cast<int>(s.size()),nullptr,nullptr);return s;
}
ComPtr<ID3DBlob> shaderCode(const char* entry){
 auto path=std::filesystem::path(L"assets/shaders/compiled")/entry;path+=L".cso";
 ComPtr<ID3DBlob> blob;HRESULT hr=D3DReadFileToBlob(path.c_str(),&blob);
 if(FAILED(hr))check(hr,("Read compiled shader "+path.string()).c_str());
 return blob;
}
struct F4 {float x,y,z,w;};
F4 pack(V3 v,float w){return {v.x,v.y,v.z,w};}
struct VisionCB {uint32_t width,viewerBit;float invRasterWidth,roadMask;};
struct FieldOptics {F4 dome[5],air;};
FieldOptics fieldOptics(const SolarLight& solar,float cloud,float day){
 // Cosine-convolved RGB moments of the two shipped weather.fgs probes.
 // Basis: 1, up, sun azimuth, P2(up), up * sun azimuth. Mix and expose
 // once per view, not once per pixel or per indirect-light sender.
 const float clear=(.64f-.26f*day)*(1-cloud),overcast=.84f*cloud;
 auto spectral=[&](V3 v,float w){return F4{v.x*solar.sky.x,v.y*solar.sky.y,v.z*solar.sky.z,w};};
 auto moment=[&](V3 a,V3 b){return spectral(a*clear+b*overcast,0);};
 return {{moment({.5057f,.5829f,.8191f},{.5095f,.4973f,.4832f}),
          moment({.3473f,.4321f,.6972f},{.4324f,.4333f,.4481f}),
          moment({.1898f,.2432f,.3562f},{.0366f,.0288f,.0213f}),
          moment({.0053f,.0012f,.0004f},{.0633f,.0649f,.0680f}),
          moment({.1394f,.1806f,.2794f},{.0287f,.0260f,.0236f})},
         spectral(V3{.43f,.51f,.62f}*(1-cloud)+V3{.51f,.53f,.55f}*cloud,.00021f+.00053f*cloud)};
}
struct FrameCB {F4 cameraCenter,right,up,back,solarKey,solarSky,sun,wind,bounds,lRight,lUp,lCenter;VisionCB fog;ActivityLights activity{};FieldOptics optics;};
struct HistoryCB {F4 lattice,center,right,up,back;HistoryTiles rejected{};F4 lamps[8]{};}; // prior parity projection and local provenance changes
struct GridCB {int x,z;UINT columns;float spacing;UINT level;float transition,pad[2];};
struct CoverGrid {int32_t x,z;uint32_t columns,rows,stride;float pitch,pad[2];};
static_assert(sizeof(CoverGrid)==32);
struct Instance {F4 a,b,c;V3 invScale2;UINT color,finish;};
struct MeshBatch {UINT first=0,count=0,cursor=0;};
struct SelectionRing {F4 foot;float relief;};
struct PaperInstance {F4 centerYaw,shape,weather;V2 slope;UINT seed;};
struct Emitter {F4 originAge,velocityStrength;UINT kind,mat,seed;float support;};
struct CachedEmitter:Emitter { FxSource source; CachedEmitter(Emitter e,FxSource s={}):Emitter(e),source(s){} };
constexpr UINT ShotFx=UINT(FxKind::Tracer),FireFx=11,LeafFx=12;
static_assert(offsetof(FrameCB,solarKey)==64&&offsetof(FrameCB,activity)==208&&offsetof(FrameCB,optics)==336&&sizeof(FrameCB)==432);
static_assert(sizeof(GridCB)==32&&sizeof(Instance)==68&&sizeof(Emitter)==48);
static_assert(sizeof(MeshVertex)==36&&offsetof(MeshVertex,u)==24&&offsetof(MeshVertex,ao)==32);
static_assert(BrickEdge==8&&sizeof(Brick)==512&&sizeof(Surface)==32&&offsetof(Surface,track)==16);
static_assert(sizeof(RoadMark)==32&&offsetof(RoadMark,ochre)==24&&offsetof(RoadMark,age)==28);
static_assert(int(Mat::Succulent)==23&&int(Mat::Plaster)==24&&int(Mat::RoofSheet)==25&&int(Mat::TileRoof)==26&&int(Mat::Aggregate)==27&&int(Mat::Count)==28);
static_assert(int(FxKind::Flash)==9&&ShotFx==10&&int(Weather::Snow)==2);
UINT bytes(size_t n,size_t stride){
 if(n>std::numeric_limits<UINT>::max()/stride)throw std::runtime_error("Scene exceeds D3D11 buffer addressing");
 return static_cast<UINT>(n*stride);
}
ComPtr<Buffer> constants(Device* dev,UINT size){D3D11_BUFFER_DESC d{};d.ByteWidth=size;d.BindFlags=D3D11_BIND_CONSTANT_BUFFER;ComPtr<Buffer> b;check(dev->CreateBuffer(&d,nullptr,&b),"Create frame constants");return b;}
struct Stream {
 ComPtr<Buffer> buf;size_t capacity=0;
 void* open(Device* dev,Context* ctx,size_t count,size_t stride){
  if(count>capacity){size_t n=std::max(count,std::max<size_t>(64,capacity+capacity/2));D3D11_BUFFER_DESC d{};d.ByteWidth=bytes(n,stride);d.Usage=D3D11_USAGE_DYNAMIC;d.BindFlags=D3D11_BIND_VERTEX_BUFFER;d.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
   check(dev->CreateBuffer(&d,nullptr,buf.ReleaseAndGetAddressOf()),"Allocate instance stream");capacity=n;}
  D3D11_MAPPED_SUBRESOURCE m{};check(ctx->Map(buf.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m),"Map instance stream");return m.pData;
 }
 void upload(Device* d,Context* c,const std::vector<Emitter>& data){if(!data.empty()){std::memcpy(open(d,c,data.size(),sizeof(Emitter)),data.data(),data.size()*sizeof(Emitter));c->Unmap(buf.Get(),0);}}
 void bind(Context* ctx,UINT stride)const{UINT offset=0;Buffer* b=buf.Get();ctx->IASetVertexBuffers(0,1,&b,&stride,&offset);}
};
enum class Layout {Words,Floats,Structured,Vision};
enum class ArrayUse {Scene,Frozen,Transient};
// Per submission thread, snapshotted by the drawing renderer. Counts actual
// CPU source bytes (initial data and boxed updates), not GPU-side copies.
thread_local uint64_t sceneBytes=0;
struct Array {
 ComPtr<Buffer> buffer;ComPtr<SRV> view;size_t capacity=0,logical=0;
 void put(Context* ctx,const uint8_t* data,size_t stride,size_t begin,size_t end){
  sceneBytes+=(end-begin)*stride;
  // Keep individual driver staging requests modest even at first residency.
  const size_t step=(4u<<20)/stride;
  while(begin<end){size_t next=std::min(end,begin+step);UINT l=bytes(begin,stride),r=bytes(next,stride);
   D3D11_BOX box{l,0,0,r,1,1};ctx->UpdateSubresource(buffer.Get(),0,&box,data+l,0,0);begin=next;}
 }
 void sync(Device* dev,Context* ctx,Layout type,const void* src,size_t count,size_t stride,bool full,const std::vector<uint32_t>* dirty,std::vector<uint32_t>& scratch,
           ArrayUse use=ArrayUse::Scene,ComPtr<ID3D11UnorderedAccessView>* writable=nullptr){
  if(use==ArrayUse::Frozen){view.Reset();buffer.Reset();capacity=logical=0;if(!count)return;}
  size_t need=std::max<size_t>(1,count);
  if(need>capacity||(full && use!=ArrayUse::Transient && capacity/2>need)){
   size_t cap=need;
   if(use==ArrayUse::Transient){
    // Visible mark windows are replaced in full; retain staging headroom
    // across pans without uploading capacity padding or copying stale data.
    const size_t maxRows=std::min((size_t(1)<<D3D11_REQ_BUFFER_RESOURCE_TEXEL_COUNT_2_TO_EXP),size_t(UINT_MAX)/stride);
    if(need>maxRows)throw std::runtime_error("Transient scene exceeds FL11 buffer addressing");
    cap=std::min(maxRows,need+std::max<size_t>(32,need/2));
   }else if(dirty&&type==Layout::Structured&&!writable){
    // The first live crater or construction job appends geometry. Keep modest
    // growth room on initial upload instead of reallocating the entire packed
    // world in the frame of that edit. Do not reserve space on immutable arrays.
    if(full&&count)cap+=std::min(std::max<size_t>(32,need/32),std::max<size_t>(1,(256*1024)/stride));
    else if(!full)cap=std::max(need,capacity+std::max<size_t>(capacity/3,32));
   }
   if(cap>(size_t(1)<<D3D11_REQ_BUFFER_RESOURCE_TEXEL_COUNT_2_TO_EXP))throw std::runtime_error("Scene exceeds FL11 buffer element limit");
   D3D11_BUFFER_DESC d{};d.ByteWidth=bytes(cap,stride);d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
   if(writable){d.BindFlags|=D3D11_BIND_UNORDERED_ACCESS;writable->Reset();}
   if(use==ArrayUse::Frozen)d.Usage=D3D11_USAGE_IMMUTABLE;
   D3D11_SHADER_RESOURCE_VIEW_DESC s{};s.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;s.Format=DXGI_FORMAT_R32_UINT;s.Buffer.NumElements=static_cast<UINT>(cap);
   if(type==Layout::Vision)s.Format=DXGI_FORMAT_R16_UINT;
   if(type==Layout::Floats)s.Format=DXGI_FORMAT_R32_FLOAT;
   if(type==Layout::Structured){d.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;d.StructureByteStride=static_cast<UINT>(stride);s.Format=DXGI_FORMAT_UNKNOWN;}
   view.Reset();ComPtr<Buffer> prior;if(!full)prior=std::move(buffer);else buffer.Reset();
   const bool seed=count==cap&&!prior;D3D11_SUBRESOURCE_DATA initial{src,0,0};
   check(dev->CreateBuffer(&d,seed?&initial:nullptr,&buffer),"Allocate terrain buffer");check(dev->CreateShaderResourceView(buffer.Get(),&s,&view),"Create voxel buffer view");capacity=cap;
   if(writable){
    D3D11_UNORDERED_ACCESS_VIEW_DESC u{};u.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;u.Format=s.Format;u.Buffer.NumElements=s.Buffer.NumElements;
    check(dev->CreateUnorderedAccessView(buffer.Get(),&u,writable->GetAddressOf()),"Create writable scene view");
   }
   if(seed){sceneBytes+=d.ByteWidth;logical=count;return;}
   if(prior&&logical){D3D11_BOX box{0,0,0,bytes(std::min(logical,count),stride),1,1};ctx->CopySubresourceRegion(buffer.Get(),0,0,0,0,prior.Get(),0,&box);}
   else full=true;
  }
  auto data=static_cast<const uint8_t*>(src);size_t old=logical;logical=count;
  if(full){put(ctx,data,stride,0,count);return;}
  if(count>old)put(ctx,data,stride,old,count);
  if(!dirty||dirty->empty())return;
  const std::vector<uint32_t>* order=dirty;
  if(!std::is_sorted(dirty->begin(),dirty->end())){scratch=*dirty;std::sort(scratch.begin(),scratch.end());order=&scratch;}
  const size_t limit=std::min(old,count),gap=type==Layout::Words?12:1;
  size_t i=0;while(i<order->size()&&(*order)[i]<limit){size_t lo=(*order)[i++],end=lo+1;
   while(i<order->size()&&(*order)[i]<limit&&(*order)[i]<=end+gap){end=size_t((*order)[i++])+1;}put(ctx,data,stride,lo,end);
  }
 }
};
#include "renderer_voxels.inl"
Instance instance(const Part& p,const MeshRange& range){
 float cy=std::cos(p.yaw),sy=std::sin(p.yaw),cx=std::cos(p.pitch),sx=std::sin(p.pitch),cz=std::cos(p.roll),sz=std::sin(p.roll);
 // Column vectors of Ry * Rx * Rz; positive yaw takes +Z toward +X.
 V3 a{cy*cz+sy*sx*sz,cx*sz,-sy*cz+cy*sx*sz},b{-cy*sz+sy*sx*cz,cx*cz,sy*sz+cy*sx*cz},c{sy*cx,-sx,cy*cx};
 V3 inv{1/(p.half.x*p.half.x),1/(p.half.y*p.half.y),1/(p.half.z*p.half.z)};
 const UINT tile=range.importTile?(0x8000u|(range.rosterPaint?0x4000u:0u)|range.importTile):p.tile;
 return {pack(a*p.half.x,p.center.x),pack(b*p.half.y,p.center.y),pack(c*p.half.z,p.center.z),inv,p.color,UINT(p.finish)|(tile<<16)};
}
float duration(UINT kind){switch(kind){case 0:case 2:return 2.8f;case 1:return 2.45f;case 3:return .65f;case 4:return .94f;case 5:return 3.8f;case 6:return 1.12f;case 7:case 8:return .88f;case 9:return .14f;case ShotFx:return .10f;case LeafFx:return 2.7f;default:return afx::duration(FxKind(kind));}}
V3 position(const Emitter& e){return {e.originAge.x,e.originAge.y,e.originAge.z};}
struct Footprint {
 V3 center,right,up;float halfW,halfH;
 Footprint(const Camera& c,float aspect):center(c.center),right(c.right()),up(c.up()),halfW(c.span*aspect*.5f),halfH(c.span*.5f){}
 bool covers(V3 p,float margin)const{V3 d=p-center;return std::abs(dot(d,right))<=halfW+margin&&std::abs(dot(d,up))<=halfH+margin;}
 bool crosses(V3 a,V3 b,float margin=.15f)const{
  V3 d=(a+b)*.5f-center,extent=(b-a)*.5f;
  return std::abs(dot(d,right))<=halfW+std::abs(dot(extent,right))+margin&&std::abs(dot(d,up))<=halfH+std::abs(dot(extent,up))+margin;
 }
 bool fieldPrism(float size,float top,V2& lo,V2& hi)const{
  // Project the camera rectangle onto two horizontal planes. The extent
  // in XZ is identical on both, only its centre shifts with height.
  const V3 back=cross(right,up);
  const V2 along=xz(back)*(1.f/back.y),bottom=xz(center)-along*center.y,roof=bottom+along*top;
  const V2 h=xz(right)*halfW,v=(xz(up)-along*up.y)*halfH;
  const V2 pad{std::abs(h.x)+std::abs(v.x)+1,std::abs(h.z)+std::abs(v.z)+1};
  lo={std::max(0.f,std::min(bottom.x,roof.x)-pad.x),std::max(0.f,std::min(bottom.z,roof.z)-pad.z)};
  hi={std::min(size,std::max(bottom.x,roof.x)+pad.x),std::min(size,std::max(bottom.z,roof.z)+pad.z)};
  return hi.x>lo.x&&hi.z>lo.z;
 }
};
D3D11_VIEWPORT viewport(int w,int h){return {0,0,float(w),float(h),0,1};}
D3D11_INPUT_ELEMENT_DESC field(const char* name,DXGI_FORMAT format,UINT offset,UINT slot=0){return {name,0,format,slot,offset,D3D11_INPUT_PER_INSTANCE_DATA,1};}
D3D11_INPUT_ELEMENT_DESC vertex(const char* name,DXGI_FORMAT format,UINT offset){return {name,0,format,0,offset,D3D11_INPUT_PER_VERTEX_DATA,0};}
template<class T> ComPtr<Buffer> immutable(Device* dev,const std::vector<T>& data,UINT flags){
 D3D11_BUFFER_DESC d{};d.ByteWidth=bytes(data.size(),sizeof(T));d.BindFlags=flags;d.Usage=D3D11_USAGE_IMMUTABLE;
 D3D11_SUBRESOURCE_DATA src{data.data(),0,0};ComPtr<Buffer> b;check(dev->CreateBuffer(&d,&src,&b),"Upload shared unit mesh atlas");return b;
}
}
struct Renderer::Impl {
 ComPtr<Device> dev;ComPtr<Context> ctx;ComPtr<IDXGISwapChain> chain;ComPtr<ID2D1Device> d2d;ComPtr<ID2D1DeviceContext> overlay;
 struct Layer {
  ComPtr<ID3D11RenderTargetView> colorTarget,linearTarget;ComPtr<SRV> color,depth;
  ComPtr<ID3D11DepthStencilView> depthTarget,particleDepth;
  ComPtr<ID3D11UnorderedAccessView> fieldColor;
 };
 Layer terrain,actors;ComPtr<ID3D11RenderTargetView> contactTarget;ComPtr<SRV> contactMask;UINT swapFlags=0;
 std::array<Layer,2> samples;HistoryCB history{};FrameCB previous{};ComPtr<Buffer> historyCB;ComPtr<ID3D11PixelShader> prepareTerrainPS;
 int phase=0,occupiedHeight=WorldHeight;bool historyReady=false;std::vector<uint8_t> observed;
 ActivityLights parityLights[2]{};
 ComPtr<ID3D11Texture2D> backBuffer,readback;ComPtr<ID3D11RenderTargetView> backRTV;ComPtr<ID3D11DepthStencilView> sunDepth;ComPtr<SRV> sunView,photoBase,photoDetail,skylight,livery,importPaint,importDetail;
 ComPtr<ID3D11SamplerState> sunSampler,photoSampler,resolveSampler;ComPtr<ID3D11RasterizerState> twoSided,oneSided;ComPtr<ID3D11DepthStencilState> writeDepth,readDepth,noDepth;
 ComPtr<ID3D11DepthStencilState> replaceDepth;
 ComPtr<ID3D11BlendState> blend;ComPtr<Buffer> cb,weatherCB,resolveCB,vertices,indices;
 ComPtr<IDXGIDevice2> completionQueue;HANDLE completed=nullptr;
 ComPtr<ID3D11VertexShader> fullscreen,modelVS,modelDepthVS,castVS,fragmentVS,effectVS,shotVS,weatherVS;ComPtr<ID3D11PixelShader> terrainPS,terrainLocalPS,modelPS,modelLocalPS,fragmentPS,softPS,shotPS,resolvePS,contactPS;
 ComPtr<ID3D11PixelShader> terrainResolvePS,compositePS;
 ComPtr<ID3D11VertexShader> selectionVS;ComPtr<ID3D11PixelShader> selectionPS;
 ComPtr<ID3D11InputLayout> selectionLayout;Stream selectionStream;std::vector<SelectionRing> rings;
 ComPtr<ID3D11VertexShader> paperVS,paperCastVS;ComPtr<ID3D11PixelShader> paperPS;
 ComPtr<ID3D11InputLayout> paperLayout;Stream paperStream;UINT paperCount=0;
 ComPtr<ID3D11Query> frequency;std::array<ComPtr<ID3D11Query>,8> stamps;bool profiling=false;
 ComPtr<ID3D11ComputeShader> coverCS;ComPtr<ID3D11VertexShader> coverVS;ComPtr<ID3D11PixelShader> coverPS;
 ComPtr<Buffer> coverCB,coverArgs;ComPtr<SRV> coverRead;ComPtr<ID3D11UnorderedAccessView> coverAppend;UINT coverCapacity=0;
 ComPtr<ID3D11InputLayout> modelLayout,effectLayout;Array directory,surface,vision,surveyDirectory,liveLand,surveyLand,surveySnow;Stream modelsStream,shards,soft,streaks;
 RawPool payload,shellLoss;ComPtr<Buffer> bankCB;ComPtr<IDXGIAdapter3> budgetAdapter;
 Array roadBins,roadRefs,roadMarks;
 Array shellShapes,shellHeads,shellLinks,shellLossHeads,surveyLossHeads;
 Array shellBlocks;std::vector<uint32_t> blockMasks,blockDirty;uint64_t lastSceneBytes=0;
 UINT lastWeatherInstances=0;
 std::vector<MeshRange> ranges;std::vector<MeshBatch> batches;
 std::vector<Part> parts;std::vector<uint32_t> scratch;std::vector<CachedEmitter> active;std::vector<Emitter> opaque,translucent,shots;
 const World* source=nullptr;uint64_t generation=0,surfaceVersion=0,visionRevision=0;float lastTime=0,leafCredit=0;uint32_t leafRng=1;int width=0,height=0,shadowSize=0;std::string adapterName;
 bool warpDevice=false;int sceneWidth=0,sceneHeight=0,activeSampling=-1;
#include "renderer_mirror.inl"
 ~Impl(){if(completed)CloseHandle(completed);}
 void create(HWND window,int w,int h){
  ComPtr<IDXGIFactory1> factory;check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)),"Create DXGI factory");
  struct Candidate {SIZE_T ram;ComPtr<IDXGIAdapter1> gpu;};std::vector<Candidate> choices;
  wchar_t force[8]{};bool warp=GetEnvironmentVariableW(L"FIELDGLASS_WARP",force,8)==1&&force[0]==L'1';
  if(!warp){for(UINT i=0;;++i){ComPtr<IDXGIAdapter1> gpu;HRESULT hr=factory->EnumAdapters1(i,&gpu);if(hr==DXGI_ERROR_NOT_FOUND)break;check(hr,"Enumerate graphics adapters");DXGI_ADAPTER_DESC1 desc{};check(gpu->GetDesc1(&desc),"Read adapter information");if(!(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE))choices.push_back({desc.DedicatedVideoMemory,std::move(gpu)});}}
  std::stable_sort(choices.begin(),choices.end(),[](const Candidate& a,const Candidate& b){return a.ram>b.ram;});
  const D3D_FEATURE_LEVEL fl=D3D_FEATURE_LEVEL_11_0;
  auto device=[&](IDXGIAdapter* gpu,D3D_DRIVER_TYPE driver){return D3D11CreateDevice(gpu,driver,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,&fl,1,D3D11_SDK_VERSION,dev.ReleaseAndGetAddressOf(),nullptr,ctx.ReleaseAndGetAddressOf());};
  for(auto& choice:choices)if(SUCCEEDED(device(choice.gpu.Get(),D3D_DRIVER_TYPE_UNKNOWN)))break;
  if(!dev){check(device(nullptr,D3D_DRIVER_TYPE_WARP),"Create D3D11 hardware or WARP device");warp=true;}
  warpDevice=warp;
  ComPtr<IDXGIDevice> dx;check(dev.As(&dx),"Get DXGI device");ComPtr<IDXGIAdapter> adapter;check(dx->GetAdapter(&adapter),"Get selected adapter");DXGI_ADAPTER_DESC desc{};check(adapter->GetDesc(&desc),"Read selected adapter");
  adapter.As(&budgetAdapter); // DXGI 1.4 process-local residency/budget telemetry if available
  adapterName=utf8(desc.Description)+(warp?" | WARP":" | hardware")+" | D3D11 FL 11.0";
  if(!warp)adapterName+=" | "+std::to_string(desc.DedicatedVideoMemory/(1024*1024))+" MiB";
  check(adapter->GetParent(IID_PPV_ARGS(factory.ReleaseAndGetAddressOf())),"Get presentation factory");
  ComPtr<IDXGIFactory5> modern;BOOL tearing=FALSE;
  if(SUCCEEDED(factory.As(&modern)) && SUCCEEDED(modern->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING,&tearing,sizeof(tearing))) && tearing)
   swapFlags=DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
  adapterName+=swapFlags?" | flip/tearing":" | flip/no tearing support";
  DXGI_SWAP_CHAIN_DESC swap{};swap.BufferDesc.Width=w;swap.BufferDesc.Height=h;swap.BufferDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;swap.SampleDesc.Count=1;swap.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;swap.BufferCount=2;swap.OutputWindow=window;swap.Windowed=TRUE;swap.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;swap.Flags=swapFlags;
  check(factory->CreateSwapChain(dev.Get(),&swap,&chain),"Create BGRA swap chain");check(factory->MakeWindowAssociation(window,DXGI_MWA_NO_ALT_ENTER),"Configure window presentation");
  ComPtr<ID2D1Factory1> painter;check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,painter.GetAddressOf()),"Create Direct2D factory");
  check(painter->CreateDevice(dx.Get(),&d2d),"Share the D3D11 device with the native HUD");
  resources();makeSunMap(warp?1024:2048);targets(w,h,false);
 }
 #include "renderer_native.inl"
 void resources(){
  auto vs=[&](const char* name,ComPtr<ID3D11VertexShader>& shader){auto b=shaderCode(name);check(dev->CreateVertexShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,&shader),name);return b;};
  auto ps=[&](const char* name,ComPtr<ID3D11PixelShader>& shader){auto b=shaderCode(name);check(dev->CreatePixelShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,&shader),name);};
  vs("screenVS",fullscreen);ps("terrainPS",terrainPS);ps("terrainLocalPS",terrainLocalPS);ps("resolvePS",resolvePS);ps("contactPS",contactPS);
  auto cs=[&](const char* entry,ComPtr<ID3D11ComputeShader>& result){
   auto b=shaderCode(entry);check(dev->CreateComputeShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,&result),entry);
  };
  cs("nativeLocalHitCS",hitLocal);cs("nativeHitCS",hitAll);
  cs("nativeLocalSurfaceCS",coatLocal);cs("nativeSurfaceCS",coatAll);
  cs("nativeQuickHitCS",hitFast);cs("nativeQuickAllCS",hitFastAll);cs("nativeQuickSurfaceCS",coatFast);
  ps("nativeDepthPS",nativeDepth);
  cs("nativeFieldCS",fieldCS);
  graphicsCB=constants(dev.Get(),16);
  ps("terrainResolvePS",terrainResolvePS);ps("compositePS",compositePS);
  auto selection=vs("selectionVS",selectionVS);ps("selectionPS",selectionPS);
  D3D11_INPUT_ELEMENT_DESC ringFields[]={field("FOOT",DXGI_FORMAT_R32G32B32A32_FLOAT,0),field("RELIEF",DXGI_FORMAT_R32_FLOAT,offsetof(SelectionRing,relief))};
  check(dev->CreateInputLayout(ringFields,UINT(std::size(ringFields)),selection->GetBufferPointer(),selection->GetBufferSize(),&selectionLayout),"Create selection ring layout");
  auto newspaper=vs("paperVS",paperVS);vs("paperCastVS",paperCastVS);ps("paperPS",paperPS);
  D3D11_INPUT_ELEMENT_DESC leafFields[]={field("CENTER",DXGI_FORMAT_R32G32B32A32_FLOAT,0),field("SHAPE",DXGI_FORMAT_R32G32B32A32_FLOAT,offsetof(PaperInstance,shape)),
   field("WEATHER",DXGI_FORMAT_R32G32B32A32_FLOAT,offsetof(PaperInstance,weather)),field("GRADE",DXGI_FORMAT_R32G32_FLOAT,offsetof(PaperInstance,slope)),field("SEED",DXGI_FORMAT_R32_UINT,offsetof(PaperInstance,seed))};
  check(dev->CreateInputLayout(leafFields,UINT(std::size(leafFields)),newspaper->GetBufferPointer(),newspaper->GetBufferSize(),&paperLayout),"Create loose paper layout");
  ps("prepareTerrainPS",prepareTerrainPS);historyCB=constants(dev.Get(),sizeof(HistoryCB));
  vs("coverVS",coverVS);ps("coverPS",coverPS);
  cs("coverCS",coverCS);
  createSurfaceFill();
  auto model=vs("modelVS",modelVS);vs("modelDepthVS",modelDepthVS);vs("castVS",castVS);
  ps("modelPS",modelPS);ps("modelLocalPS",modelLocalPS);
  vs("mirrorVS",mirrorVS);ps("mirrorPS",mirrorPS);mirrorCB=constants(dev.Get(),sizeof(F4));
  D3D11_INPUT_ELEMENT_DESC modelFields[]={
   vertex("POSITION",DXGI_FORMAT_R32G32B32_FLOAT,0),vertex("NORMAL",DXGI_FORMAT_R32G32B32_FLOAT,12),vertex("TEXCOORD",DXGI_FORMAT_R32G32_FLOAT,24),vertex("OCCLUSION",DXGI_FORMAT_R32_FLOAT,32),
   field("AX",DXGI_FORMAT_R32G32B32A32_FLOAT,0,1),field("AY",DXGI_FORMAT_R32G32B32A32_FLOAT,16,1),field("AZ",DXGI_FORMAT_R32G32B32A32_FLOAT,32,1),
   field("INVSCALE",DXGI_FORMAT_R32G32B32_FLOAT,48,1),field("TINT",DXGI_FORMAT_R32_UINT,60,1),field("FINISH",DXGI_FORMAT_R32_UINT,64,1)};
  check(dev->CreateInputLayout(modelFields,UINT(std::size(modelFields)),model->GetBufferPointer(),model->GetBufferSize(),&modelLayout),"Create triangle atlas layout");
  auto fx=vs("effectVS",effectVS);vs("shotVS",shotVS);vs("fragmentVS",fragmentVS);vs("weatherVS",weatherVS);
  ps("fragmentPS",fragmentPS);ps("softPS",softPS);ps("shotPS",shotPS);
  D3D11_INPUT_ELEMENT_DESC fxFields[]={field("ORIGIN",DXGI_FORMAT_R32G32B32A32_FLOAT,0),field("IMPULSE",DXGI_FORMAT_R32G32B32A32_FLOAT,16),field("KIND",DXGI_FORMAT_R32_UINT,32),field("MAT",DXGI_FORMAT_R32_UINT,36),field("SEED",DXGI_FORMAT_R32_UINT,40),field("SUPPORT",DXGI_FORMAT_R32_FLOAT,44)};
  check(dev->CreateInputLayout(fxFields,6,fx->GetBufferPointer(),fx->GetBufferSize(),&effectLayout),"Create effect instance layout");
  {std::vector<MeshVertex> v;std::vector<uint32_t> i;unitMeshAtlas(v,i,ranges);
   vertices=immutable(dev.Get(),v,D3D11_BIND_VERTEX_BUFFER);indices=immutable(dev.Get(),i,D3D11_BIND_INDEX_BUFFER);batches.resize(ranges.size());}
  std::string materialError;
  if(!loadMaterialLibrary(dev.Get(),ctx.Get(),photoBase.GetAddressOf(),photoDetail.GetAddressOf(),materialError))throw std::runtime_error("Material library: "+materialError);
  loadFieldSky(dev.Get(),skylight.GetAddressOf());
  loadUnitTiles();
  coverCB=constants(dev.Get(),sizeof(CoverGrid));
  {const UINT args[]={72,0,0,0};D3D11_BUFFER_DESC d{};d.ByteWidth=sizeof(args);d.MiscFlags=D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS;
   D3D11_SUBRESOURCE_DATA initial{args,0,0};check(dev->CreateBuffer(&d,&initial,&coverArgs),"Create ground-cover indirect arguments");}
  cb=constants(dev.Get(),sizeof(FrameCB));weatherCB=constants(dev.Get(),sizeof(GridCB));resolveCB=constants(dev.Get(),sizeof(F4));
  bankCB=constants(dev.Get(),16);
  D3D11_RASTERIZER_DESC rs{};rs.FillMode=D3D11_FILL_SOLID;rs.CullMode=D3D11_CULL_NONE;rs.DepthClipEnable=TRUE;rs.FrontCounterClockwise=TRUE;
  check(dev->CreateRasterizerState(&rs,&twoSided),"Create screen rasterizer");rs.CullMode=D3D11_CULL_BACK;check(dev->CreateRasterizerState(&rs,&oneSided),"Create model rasterizer");
  D3D11_DEPTH_STENCIL_DESC ds{};ds.DepthEnable=TRUE;ds.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;ds.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;check(dev->CreateDepthStencilState(&ds,&writeDepth),"Create opaque depth state");ds.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;check(dev->CreateDepthStencilState(&ds,&readDepth),"Create translucent depth state");
  {D3D11_DEPTH_STENCIL_DESC replace{};replace.DepthEnable=TRUE;replace.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;replace.DepthFunc=D3D11_COMPARISON_ALWAYS;
   check(dev->CreateDepthStencilState(&replace,&replaceDepth),"Create full-surface depth replacement state");}
  ds.DepthEnable=FALSE;check(dev->CreateDepthStencilState(&ds,&noDepth),"Create resolve depth state");
  D3D11_BLEND_DESC bd{};auto& b=bd.RenderTarget[0];b.BlendEnable=TRUE;b.SrcBlend=D3D11_BLEND_SRC_ALPHA;b.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;b.BlendOp=D3D11_BLEND_OP_ADD;b.SrcBlendAlpha=D3D11_BLEND_ONE;b.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;b.BlendOpAlpha=D3D11_BLEND_OP_ADD;b.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;check(dev->CreateBlendState(&bd,&blend),"Create particle blending");
  D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_BORDER;for(float& f:sd.BorderColor)f=1;sd.ComparisonFunc=D3D11_COMPARISON_LESS_EQUAL;sd.MaxLOD=D3D11_FLOAT32_MAX;check(dev->CreateSamplerState(&sd,&sunSampler),"Create shadow comparison sampler");
  D3D11_SAMPLER_DESC photo{};photo.Filter=D3D11_FILTER_ANISOTROPIC;photo.MaxAnisotropy=8;photo.AddressU=photo.AddressV=photo.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;
  photo.ComparisonFunc=D3D11_COMPARISON_NEVER;photo.MaxLOD=D3D11_FLOAT32_MAX;check(dev->CreateSamplerState(&photo,&photoSampler),"Create photographic material sampler");
  photo.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;photo.MaxAnisotropy=1;photo.AddressU=photo.AddressV=photo.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
  check(dev->CreateSamplerState(&photo,&resolveSampler),"Create clamped chart and resolve sampler");
 }
 void loadPaintArray(UINT edge,const std::vector<uint8_t>& rgba,UINT grid,DXGI_FORMAT format,ComPtr<SRV>& view){
  const size_t slice=size_t(edge)*edge*4;
  if(!slice||edge%grid||rgba.empty()||rgba.size()%slice)throw std::runtime_error("Invalid unit paint array");
  const UINT side=edge/grid;
  D3D11_TEXTURE2D_DESC d{};d.Width=d.Height=side;
  d.ArraySize=UINT(rgba.size()/slice)*grid*grid;d.SampleDesc.Count=1;
  d.Format=format;d.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;d.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
  ComPtr<ID3D11Texture2D> tex;check(dev->CreateTexture2D(&d,nullptr,&tex),"Allocate mipmapped unit material array");tex->GetDesc(&d);
  // Legacy sheets are split into four independently mipmapped charts;
  // imported artwork occupies an entire layer in its authored UV space.
  for(UINT i=0;i<d.ArraySize;++i){
   const size_t first=size_t(i/(grid*grid))*slice+4*size_t(side)*(i%grid+size_t((i/grid)%grid)*edge);
   ctx->UpdateSubresource(tex.Get(),D3D11CalcSubresource(0,i,d.MipLevels),nullptr,rgba.data()+first,edge*4,0);
  }
  check(dev->CreateShaderResourceView(tex.Get(),nullptr,&view),"Create unit material array view");ctx->GenerateMips(view.Get());
 }
 void loadUnitTiles(){
  uint32_t edge=0;std::vector<uint8_t> rgba;
  unitMaterialTiles(edge,rgba);loadPaintArray(edge,rgba,2,DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,livery);
  rgba.clear();unitMeshMaterials(edge,rgba);loadPaintArray(edge,rgba,1,DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,importPaint);
  rgba.clear();unitMeshDetails(edge,rgba);loadPaintArray(edge,rgba,1,DXGI_FORMAT_R8G8B8A8_UNORM,importDetail);
 }
 void makeSunMap(int size){
  shadowSize=size;D3D11_TEXTURE2D_DESC d{};d.Width=d.Height=size;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;d.Format=DXGI_FORMAT_R16_TYPELESS;d.BindFlags=D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE;ComPtr<ID3D11Texture2D> t;check(dev->CreateTexture2D(&d,nullptr,&t),"Allocate unit shadow map");
  D3D11_DEPTH_STENCIL_VIEW_DESC ds{};ds.Format=DXGI_FORMAT_D16_UNORM;ds.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;check(dev->CreateDepthStencilView(t.Get(),&ds,&sunDepth),"Create unit shadow target");
  D3D11_SHADER_RESOURCE_VIEW_DESC s{};s.Format=DXGI_FORMAT_R16_UNORM;s.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;s.Texture2D.MipLevels=1;check(dev->CreateShaderResourceView(t.Get(),&s,&sunView),"Create unit shadow sampler view");
 }
 void targets(int w,int h,bool resize){
  if(w<=0||h<=0)throw std::runtime_error("Backbuffer must have a positive extent");
  if(resize){
   if(w==width&&h==height)return;
   ctx->ClearState();overlay->SetTarget(nullptr);overlay.Reset();backRTV.Reset();backBuffer.Reset();readback.Reset();
   terrain={};actors={};samples={};contactTarget.Reset();contactMask.Reset();sceneWidth=sceneHeight=0;historyReady=false;
   ctx->Flush();check(chain->ResizeBuffers(0,w,h,DXGI_FORMAT_UNKNOWN,swapFlags),"Resize shared backbuffer");
  }
  check(chain->GetBuffer(0,IID_PPV_ARGS(&backBuffer)),"Get presentation surface");
  D3D11_RENDER_TARGET_VIEW_DESC rt{};rt.Format=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;rt.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D;
  check(dev->CreateRenderTargetView(backBuffer.Get(),&rt,&backRTV),"Create linear-to-sRGB presentation target");
  restoreOverlay();width=w;height=h;
  const F4 dims{float(w),float(h),1.f/w,1.f/h};ctx->UpdateSubresource(resolveCB.Get(),0,nullptr,&dims,0,0);
 }
 Layer makeLayer(int w,int h,bool linearView,bool particles=false,bool nativeColor=false){
  Layer layer;D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
  d.Format=DXGI_FORMAT_R8G8B8A8_TYPELESS;d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
  if(nativeColor)d.BindFlags|=D3D11_BIND_UNORDERED_ACCESS;
  ComPtr<ID3D11Texture2D> color,z;check(dev->CreateTexture2D(&d,nullptr,&color),"Allocate world color");
  D3D11_RENDER_TARGET_VIEW_DESC rt{};rt.Format=DXGI_FORMAT_R8G8B8A8_UNORM;rt.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D;
  if(nativeColor){
   D3D11_UNORDERED_ACCESS_VIEW_DESC u{};u.ViewDimension=D3D11_UAV_DIMENSION_TEXTURE2D;u.Format=rt.Format;
   check(dev->CreateUnorderedAccessView(color.Get(),&u,&layer.fieldColor),"Create native color writer");
  }
  check(dev->CreateRenderTargetView(color.Get(),&rt,&layer.colorTarget),"Create display-encoded world target");
  D3D11_SHADER_RESOURCE_VIEW_DESC sr{};sr.Format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;sr.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;sr.Texture2D.MipLevels=1;
  check(dev->CreateShaderResourceView(color.Get(),&sr,&layer.color),"Create linear-light world source");
  if(linearView||particles){rt.Format=sr.Format;check(dev->CreateRenderTargetView(color.Get(),&rt,&layer.linearTarget),"Create sRGB world target");}
  d.Format=DXGI_FORMAT_R32_TYPELESS;d.BindFlags=D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE;check(dev->CreateTexture2D(&d,nullptr,&z),"Allocate world depth");
  D3D11_DEPTH_STENCIL_VIEW_DESC ds{};ds.Format=DXGI_FORMAT_D32_FLOAT;ds.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;
  check(dev->CreateDepthStencilView(z.Get(),&ds,&layer.depthTarget),"Create world depth target");
  if(particles){
   ds.Flags=D3D11_DSV_READ_ONLY_DEPTH;
   check(dev->CreateDepthStencilView(z.Get(),&ds,&layer.particleDepth),"Create read-only depth for airborne effects");
  }
  sr.Format=DXGI_FORMAT_R32_FLOAT;check(dev->CreateShaderResourceView(z.Get(),&sr,&layer.depth),"Create world depth source");return layer;
 }
 void worldTargets(int sampling){
  const int mode=warpDevice?0:std::clamp(sampling,-3,2);
  if(mode==activeSampling && sceneWidth)return;
  constexpr int limit=D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION;
  // Fixed for the life of a viewport/preset: no oscillation with frame times or camera motion.
  // At ordinary window sizes retain detail; larger clients get explicit ray
  // budgets. 4K/1440p/1080p Balanced terrain grids are 810/720/600 lines.
  double scale=mode==-3?std::min(.75,1080./height):
               mode==-2?std::min({.60,576./height,std::max(.39,432./height)}):
               mode==-1?std::min({.75,810./height,std::max(.50,600./height)}):1.+.5*mode;
  scale=std::min(scale,double(limit)/std::max(width,height));
  int w=std::clamp(int(std::lround(width*scale)),1,limit),h=std::clamp(int(std::lround(height*scale)),1,limit);
  const bool checker=(mode==-1||mode==-2)&&w>=2&&(w<width||h<height);if(checker)w&=~1;
  if(w!=sceneWidth||h!=sceneHeight||checker!=bool(samples[0].color)){
   native={};samples={};historyReady=false;phase=0;
   const bool reconstruct=w<width||h<height;
   terrain=makeLayer(w,h,checker,!reconstruct,w==width&&h==height);contactTarget.Reset();contactMask.Reset();
   if(checker)for(auto& s:samples)s=makeLayer(w/2,h,false);
   if(reconstruct){
    if(!actors.color)actors=makeLayer(width,height,true,true);
    D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
    d.Format=DXGI_FORMAT_R16G16_UNORM;d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> mask;check(dev->CreateTexture2D(&d,nullptr,&mask),"Allocate contact/depth mask");
    check(dev->CreateRenderTargetView(mask.Get(),nullptr,&contactTarget),"Create contact-light target");
    check(dev->CreateShaderResourceView(mask.Get(),nullptr,&contactMask),"Create contact-light sampler");
   }else actors={};
   sceneWidth=w;sceneHeight=h;
  }
  activeSampling=mode;
 }
 void restoreOverlay(){
  overlay.Reset();check(d2d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,&overlay),"Create native HUD context");
  ComPtr<IDXGISurface> surface;check(backBuffer.As(&surface),"Get shared Direct2D surface");
  D2D1_BITMAP_PROPERTIES1 props{};props.pixelFormat={DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE};props.dpiX=props.dpiY=96;
  props.bitmapOptions=D2D1_BITMAP_OPTIONS_TARGET|D2D1_BITMAP_OPTIONS_CANNOT_DRAW;ComPtr<ID2D1Bitmap1> bitmap;
  check(overlay->CreateBitmapFromDxgiSurface(surface.Get(),&props,&bitmap),"Attach native-resolution HUD");overlay->SetTarget(bitmap.Get());
 }
 void updateLandTiles(const World& w){
  // Eight short row uploads per run, NOT a linear span crossing seven
  // theater-wide rows for every one-tile edit (280 KiB instead of 256 B).
  const std::vector<uint32_t>* tiles=&w.dirtySkinTiles;
  if(!std::is_sorted(tiles->begin(),tiles->end())){scratch=*tiles;std::sort(scratch.begin(),scratch.end());tiles=&scratch;}
  const size_t row=size_t(w.size)*BrickEdge;
  const auto data=reinterpret_cast<const uint8_t*>(w.landSkin.data());
  for(size_t i=0;i<tiles->size();){
   const uint32_t first=(*tiles)[i++],z=first/w.size;uint32_t last=first;
   while(i<tiles->size()&&(*tiles)[i]/w.size==z&&(*tiles)[i]<=last+2)last=(*tiles)[i++];
   const size_t col=size_t(first%w.size)*BrickEdge,span=size_t(last-first+1)*BrickEdge;
   size_t start=size_t(z)*BrickEdge*row+col;
   if(span==row)liveLand.put(ctx.Get(),data,sizeof(uint32_t),start,start+BrickEdge*row);
   else for(int j=0;j<BrickEdge;++j,start+=row)liveLand.put(ctx.Get(),data,sizeof(uint32_t),start,start+span);
  }
 }
#include "renderer_marks.inl"
#include "renderer_relief.inl"
 void updateShellBlocks(const World& w,bool full){
  // Conservative 4x4x4 broad phase for the exact oriented-surface walker. Removed
  // links may leave a set bit; the fine list remains authoritative for every hit.
  if(!full && w.dirtyShellHeads.empty())return;
  const int n=(w.size+3)/4;
  if(full)blockMasks.assign(size_t(n)*n,0);
  bool changed=full;
  auto include=[&](size_t i){
   if(!w.shellHeads[i])return;
   size_t col=i/w.size;auto& mask=blockMasks[(i%w.size)/4+((col%w.size)/4)*n];
   uint32_t bit=1u<<((col/w.size)/4);if(!(mask&bit)){mask|=bit;changed=true;if(!full)blockDirty.push_back(uint32_t(&mask-blockMasks.data()));}
  };
  blockDirty.clear();
  if(full){const size_t used=size_t(w.size)*w.size*occupiedHeight;for(size_t i=0;i<used;++i)include(i);}
  else for(auto i:w.dirtyShellHeads)include(i);
  if(changed)shellBlocks.sync(dev.Get(),ctx.Get(),Layout::Words,blockMasks.data(),blockMasks.size(),sizeof(uint32_t),full,&blockDirty,scratch);
 }
#include "renderer_surface.inl"
 bool sync(const Game& g){
  const World& w=g.world;bool full=&w!=source||generation!=w.generation;
  // Both surveys and live geometry contribute: never clip a roof because the
  // other side of an intel boundary has already demolished it. A removal can
  // keep a conservative high bound; a newly occupied layer expands immediately.
  const size_t plane=size_t(w.size)*w.size;
  if(full){occupiedHeight=1;for(size_t i=w.directory.size();i-->0;){
    if(w.directory[i]||(i<w.surveyDirectory.size()&&w.surveyDirectory[i])||(i<w.shellHeads.size()&&w.shellHeads[i])){
     occupiedHeight=int(i/plane)+1;break;}}}
  else{
   for(auto i:w.dirtyDir)if(w.directory[i])occupiedHeight=std::max(occupiedHeight,int(i/plane)+1);
   for(auto i:w.dirtyShellHeads)if(w.shellHeads[i])occupiedHeight=std::max(occupiedHeight,int(i/plane)+1);
  }
  if(full||visionRevision!=g.visionRevision){
   const auto& masks=g.visionMask();vision.sync(dev.Get(),ctx.Get(),Layout::Vision,masks.data(),masks.size(),sizeof(uint16_t),true,nullptr,scratch);visionRevision=g.visionRevision;
  }
  // Survey words reference immutable/COW payloads in the same packed brick pool.
  const size_t used=plane*occupiedHeight;
  directory.sync(dev.Get(),ctx.Get(),Layout::Words,w.directory.data(),used,sizeof(uint32_t),full,&w.dirtyDir,scratch);
  // Construction appends shape frames and links or recycles retired slots;
  // loss epochs are sparse, with a 32-bit cutoff per affected fine cell.
  static_assert(sizeof(w.shellShapes[0])==64&&sizeof(w.shellLinks[0])==8&&sizeof(w.shellLoss[0])==512*4);
  shellShapes.sync(dev.Get(),ctx.Get(),Layout::Structured,w.shellShapes.data(),w.shellShapes.size(),sizeof(w.shellShapes[0]),full,&w.dirtyShellShapes,scratch);
  updateShellBlocks(w,full);
  shellHeads.sync(dev.Get(),ctx.Get(),Layout::Words,w.shellHeads.data(),used,sizeof(uint32_t),full,&w.dirtyShellHeads,scratch);
  shellLinks.sync(dev.Get(),ctx.Get(),Layout::Structured,w.shellLinks.data(),w.shellLinks.size(),sizeof(w.shellLinks[0]),full,&w.dirtyShellLinks,scratch);
  if(w.shellLoss.empty())shellLossHeads={};
  else shellLossHeads.sync(dev.Get(),ctx.Get(),Layout::Words,w.shellLossHeads.data(),used,sizeof(uint32_t),full,&w.dirtyLossHeads,scratch);
  shellLoss.sync(dev.Get(),ctx.Get(),w.shellLoss,full,w.dirtyLoss,scratch);
  if(full){
   surveyDirectory.sync(dev.Get(),ctx.Get(),Layout::Words,w.surveyDirectory.data(),std::min(used,w.surveyDirectory.size()),sizeof(uint32_t),true,nullptr,scratch,ArrayUse::Frozen);
   // Before freeze there is no historical damage. A null D3D11 SRV reads
   // zero at every brick address, without allocating a second all-zero map.
   if(w.surveyLossHeads.empty())surveyLossHeads={};
   else surveyLossHeads.sync(dev.Get(),ctx.Get(),Layout::Words,w.surveyLossHeads.data(),used,sizeof(uint32_t),true,nullptr,scratch,ArrayUse::Frozen);
   surveyLand.sync(dev.Get(),ctx.Get(),Layout::Words,w.surveySkin.data(),w.surveySkin.size(),sizeof(uint32_t),true,nullptr,scratch,ArrayUse::Frozen);
   uniformField.Reset();
   if(w.surveySnow.empty())surveySnow={};
   else surveySnow.sync(dev.Get(),ctx.Get(),Layout::Floats,w.surveySnow.data(),w.surveySnow.size(),sizeof(float),true,nullptr,scratch,ArrayUse::Frozen);
   if(w.roadRefs.empty()){roadBins={};roadRefs={};roadMarks={};}
   else{
    roadBins.sync(dev.Get(),ctx.Get(),Layout::Words,w.roadBins.data(),w.roadBins.size(),sizeof(uint32_t),true,nullptr,scratch,ArrayUse::Frozen);
    roadRefs.sync(dev.Get(),ctx.Get(),Layout::Words,w.roadRefs.data(),w.roadRefs.size(),sizeof(uint32_t),true,nullptr,scratch,ArrayUse::Frozen);
    roadMarks.sync(dev.Get(),ctx.Get(),Layout::Structured,w.roadMarks.data(),w.roadMarks.size(),sizeof(RoadMark),true,nullptr,scratch,ArrayUse::Frozen);
   }
  }
  liveLand.sync(dev.Get(),ctx.Get(),Layout::Words,w.landSkin.data(),w.landSkin.size(),sizeof(uint32_t),full,nullptr,scratch);
  if(!full&&!w.dirtySkinTiles.empty())updateLandTiles(w);
  syncRelief(w,full);
  payload.sync(dev.Get(),ctx.Get(),w.bricks,full,w.dirtyBrick,scratch);
  if(full){const UINT limits[]={payload.prefix,shellLoss.prefix,0,0};ctx->UpdateSubresource(bankCB.Get(),0,nullptr,limits,0,0);}
  syncSurface(w,full);
  if(full){generation=w.generation;source=&w;active.clear();leafCredit=0;leafRng=0xb147UL;}
  return full;
 }
 FrameCB frame(const Game& g,const View& v,float t,const SolarLight& solar){
  const Camera& c=v.camera;float ar=float(width)/height;V3 light=solar.direction,right=norm(cross(V3{0,1,0},light)),up=cross(light,right);
  float el=std::max(.2f,c.back().y),extent=.55f*c.span*std::sqrt(ar*ar+1/(el*el))+15;
  float texel=2*extent/shadowSize;V3 center=c.center;float u=dot(center,right),b=dot(center,up);center=center+right*(std::round(u/texel)*texel-u)+up*(std::round(b/texel)*texel-b);
  // XY tracks the receiver view, but light Z encloses the complete theater:
  // any column can be an offscreen caster. 96 vertical units also enclose
  // the courier's 48-unit ascent above the highest possible launch grade.
  float side=float(g.world.size),minZ=side*(std::min(0.f,light.x)+std::min(0.f,light.z))-5;
  float maxZ=side*(std::max(0.f,light.x)+std::max(0.f,light.z))+96*light.y+5;
  center=center+light*(.5f*(maxZ+minZ)-dot(center,light));
  const float cloud=sat(g.air.intensity);
  // At full daylight put more of the incident light in the solar disc
  // and less in the diffuse hemisphere. Keep the overcast and moon keys.
  const float day=sat((solar.sky.y-.29f)/.71f);
  return {pack(c.center,c.span),pack(c.right(),ar),pack(c.up(),float(sceneHeight)),pack(c.back(),t),
          pack(solar.key*(1.f+.35f*day*(1-cloud)),solar.intensifier),pack(solar.sky,activeSampling==-2?2.f:3.f),
          pack(light,v.shadows?1.f:0.f),{g.air.wind.x,g.air.wind.z,cloud,float(g.air.weather)},
          {side,float(occupiedHeight),float(g.config.biome),g.air.temperature},pack(right,extent),pack(up,parts.empty()&&!paperCount?0.f:1.f/(maxZ-minZ)),pack(center,c.span/height),
          {uint32_t(g.world.size+2)/3,v.screen==Screen::Setup?0u:1u<<g.players[0].team,1.f/sceneWidth,roadRefs.logical?1.f:0.f},{},fieldOptics(solar,cloud,day)};
 }
 void models(const Game& g,const View& v,float t,const Footprint& visible,V3 light,bool reflected){
  parts.clear();int myTeam=g.players.empty()?0:g.players[0].team;
  // A low moving light can put a flyer's shadow on screen while the flyer is
  // off camera. Test its swept projection down to the lowest possible ground.
  const V3 back=v.camera.back(),reflection={-back.x,back.y,-back.z};
  auto inFrame=[&](V3 p,float radius=4.f){
   return visible.covers(p,radius)||(v.shadows&&visible.crosses(p,p-light*((p.y+radius)/light.y),radius))
          ||(reflected&&visible.crosses(p,p-reflection*10.f,radius));
  };
  const bool preview=v.screen==Screen::Setup;
  for(const Unit& u:g.units){
   if(u.hp<=0)continue;
   const auto pose=g.pose(u);
   if(!preview&&!g.presentVisible(0,u,pose))continue;
   const auto& player=g.players[u.owner];const auto mark=teamColor(u.owner,player.team,myTeam);
   if(afx::infantry(u.kind)){
    // A member may still be on screen (or cast a visible shadow) when the
    // command point has turned a corner. Only expand the common cull on a miss.
    bool nearby=inFrame({pose.pos.x,pose.y,pose.pos.z});
    for(int i=0;i<u.members&&!nearby;++i){const auto p=g.memberPose(u,i);nearby=inFrame({p.pos.x,p.y,p.pos.z},1.f);}
    if(nearby)squadParts(g,u,player.faction,mark,t,parts,preview);
    continue;
   }
   if(!inFrame({pose.pos.x,pose.y,pose.pos.z}))continue;
   vehicleParts(g.world,u,pose,player.faction,mark,t,parts);
  }
  appendSiteWorksParts(g,v,t,parts,inFrame);
  appendAftermathParts(g,t,parts,inFrame,v.camera.span/height);
  appendOrbitalParts(g,v,t,parts);
  if(parts.empty())return;
  for(auto& batch:batches)batch.count=0;
  for(const Part& p:parts)++batches[p.mesh].count;
  UINT start=0;for(auto& b:batches){b.first=b.cursor=start;start+=b.count;}
  auto* gpu=static_cast<Instance*>(modelsStream.open(dev.Get(),ctx.Get(),parts.size(),sizeof(Instance)));
  for(const Part& p:parts)gpu[batches[p.mesh].cursor++]=instance(p,ranges[p.mesh]);
  ctx->Unmap(modelsStream.buf.Get(),0);
 }
 void preparePaper(const Game& g,const View& v,const Footprint& visible,V3 sunDir){
  paperCount=0;const bool preview=v.screen==Screen::Setup;const auto& sheets=g.world.papers(preview);
  if(sheets.empty())return;
  const float a=preview?g.world.paperPreviewAlpha():sat(1.f+(g.presentationTime()-g.time)/SimulationStep);
  const uint16_t bit=preview?0:uint16_t(1u<<g.players[0].team);const auto* intel=g.visionMask().data();
  PaperInstance* gpu=nullptr;
  for(const auto& sheet:sheets){
   const auto p=World::paperPose(sheet,a);
   if(!visible.covers(p.pos,.24f)&&(!v.shadows||!visible.crosses(p.pos,p.pos-sunDir*((p.pos.y+.24f)/sunDir.y),.24f)))continue;
   if(!g.world.paperVisible(sheet,intel,bit))continue;
   if(!gpu)gpu=static_cast<PaperInstance*>(paperStream.open(dev.Get(),ctx.Get(),sheets.size(),sizeof(PaperInstance)));
   gpu[paperCount++]={pack(p.pos,p.yaw),{sheet.half.x,sheet.half.z,p.roll,(sheet.seed&4)?.022f:.014f},
                      {p.wetness,p.burn,p.snow,sheet.burning?1.f:0.f},p.slope,sheet.seed};
  }
  if(gpu)ctx->Unmap(paperStream.buf.Get(),0);
 }
 void drawPaper(bool casting){
  if(!paperCount)return;
  ctx->RSSetState(twoSided.Get());ctx->IASetInputLayout(paperLayout.Get());paperStream.bind(ctx.Get(),sizeof(PaperInstance));
  ctx->VSSetShader(casting?paperCastVS.Get():paperVS.Get(),nullptr,0);ctx->PSSetShader(casting?nullptr:paperPS.Get(),nullptr,0);
  ctx->DrawInstanced(96,paperCount,0,0); // 4x4 folded panels; same geometry in both passes
 }
 float leafRand(){leafRng=leafRng*1664525+1013904223;return float(leafRng>>8)*(1.f/16777216.f);}
 void effects(const Game& g,const View& v,float t,float dt,const Footprint& visible){
  const auto& w=g.world;bool preview=v.screen==Screen::Setup;
  auto seen=[&](V2 p){return preview||g.visibleTo(0,p);};
  auto support=[&](V3 p){return std::min(p.y,w.ground(xz(p))+.018f);};
  for(auto& e:active)e.originAge.w+=dt;
  active.erase(std::remove_if(active.begin(),active.end(),[](const Emitter& e){return e.originAge.w>=duration(e.kind);}),active.end());
  for(const auto& e:w.effects){
   const auto age=e.liveAge(t,duration(UINT(e.kind)));if(!age)continue;
   if(e.kind==FxKind::Tracer){
    V3 from=e.pos+e.velocity;
    if(visible.crosses(from,e.pos))active.emplace_back(Emitter{pack(e.pos,*age),pack(from,e.strength),ShotFx,0,e.seed,0});
   }else if((!e.source.actor||e.source.witnessed)&&seen(xz(e.pos)))active.emplace_back(Emitter{pack(e.pos,*age),pack(e.velocity,e.strength),UINT(e.kind),UINT(e.material),e.seed,support(e.pos)},e.source);
  }
  // A few samples of the *actual* visible crown surface seed free leaves. No
  // foliage mesh or per-voxel host iteration; attached facets are raytraced.
  leafCredit+=dt*23*std::min(1.f,len(g.air.wind));while(leafCredit>=1){--leafCredit;float x=leafRand()*width,y=leafRand()*height;Ray ray=v.camera.ray(x,y,width,height);V3 p=ray.origin+ray.dir*((v.camera.center.y-ray.origin.y)/ray.dir.y);
   if(p.x<0||p.z<0||p.x>=w.size||p.z>=w.size)continue;p.y=w.height(xz(p));if(w.get(int(p.x*8),int(std::floor(p.y*8)) -1,int(p.z*8))!=Mat::Leaf||!seen(xz(p)))continue;
   active.emplace_back(Emitter{pack(p,0),{},LeafFx,UINT(Mat::Leaf),leafRng,p.y-2.7f});}
  if(active.size()>4096)active.erase(active.begin(),active.end()-4096);
  opaque.clear();translucent.clear();shots.clear();
  for(const auto& e:active){
   if(e.originAge.w<0)continue;
   V3 p=position(e);
   if(e.kind==ShotFx){
    V3 from{e.velocityStrength.x,e.velocityStrength.y,e.velocityStrength.z};
    if(visible.crosses(from,p))shots.push_back(e); // shotPS clips every path sample against intel.
   }else if(visible.covers(p,15)&&seen(xz(p))&&(preview||afx::sourceVisible(g,e.source)))(e.kind==UINT(FxKind::Chips)||e.kind==UINT(FxKind::Splinters)?opaque:translucent).push_back(e);
  }
  for(uint32_t idx:w.activeFlames()){if(w.surface[idx].fire<=.022f)continue;V2 pos{float(idx%w.size)+.5f,float(idx/w.size)+.5f};V3 p{pos.x,w.height(pos)-.08f,pos.z};if(!visible.covers(p,9)||!seen(pos))continue;
   translucent.push_back({pack(p,t),{0,0,0,w.surface[idx].fire},FireFx,UINT(Mat::Char),idx*2654435761u,p.y});}
  for(const auto& s:g.shots){if(afx::drone(s.source)||!visible.crosses(s.prev,s.pos))continue;float size=shotStrength(s);
   shots.push_back({pack(s.pos,0),pack(s.prev,size),ShotFx,0,0,0});}
  visitLaunchExhaust(g,v,t,&translucent,[](void* sink,const Fx& fx,float age,float floor){
   static_cast<std::vector<Emitter>*>(sink)->push_back({pack(fx.pos,age),pack(fx.velocity,fx.strength),UINT(fx.kind),UINT(fx.material),fx.seed,floor});
  });
  V3 back=v.camera.back();std::sort(translucent.begin(),translucent.end(),[&](const Emitter& a,const Emitter& b){return dot(position(a),back)<dot(position(b),back);});
  shards.upload(dev.Get(),ctx.Get(),opaque);soft.upload(dev.Get(),ctx.Get(),translucent);streaks.upload(dev.Get(),ctx.Get(),shots);
 }
 void drawParts(ID3D11VertexShader* vs,ID3D11PixelShader* ps){
  if(parts.empty())return;
  ctx->RSSetState(oneSided.Get());ctx->IASetInputLayout(modelLayout.Get());ctx->IASetIndexBuffer(indices.Get(),DXGI_FORMAT_R32_UINT,0);
  Buffer* vb[]={vertices.Get(),modelsStream.buf.Get()};UINT stride[]={sizeof(MeshVertex),sizeof(Instance)},offset[]={0,0};
  ctx->IASetVertexBuffers(0,2,vb,stride,offset);ctx->VSSetShader(vs,nullptr,0);ctx->PSSetShader(ps,nullptr,0);
  for(size_t i=0;i<ranges.size();++i){const MeshBatch& b=batches[i];if(b.count)ctx->DrawIndexedInstanced(ranges[i].count,b.count,ranges[i].first,0,b.first);}
 }
 template<size_t Slots>
 void groundCover(const Footprint& visible,const Game& g,const View& v,SRV* const (&scene)[Slots],ID3D11SamplerState* const* samplers){
  if(v.vegetation==0 || v.camera.span/height>.15f)return;
  V2 lo,hi;if(!visible.fieldPrism(float(g.world.size),float(WorldHeight),lo,hi))return;
  // A nested set of roots: 1 per patch at command scale, up to 16 at
  // inspection scale. Only dispatch the fine grid while the view is small.
  const float pixel=v.camera.span/height;
  const UINT stride=v.camera.span<12 && pixel<.009f?1:v.camera.span<30 && pixel<.024f?2:4;
  const float pitch=v.vegetation==1?.69f:.46f;
  const UINT side=4/stride;
  const int x=int(std::floor(lo.x/pitch)),z=int(std::floor(lo.z/pitch));
  CoverGrid grid{x,z,side*UINT(int(std::ceil(hi.x/pitch))-x),side*UINT(int(std::ceil(hi.z/pitch))-z),stride,pitch,{}};
  const UINT need=grid.columns*grid.rows;
  if(need>coverCapacity){
   const UINT edge=side*UINT(std::ceil(g.world.size/pitch));
   const UINT capacity=std::min(edge*edge,std::max(need,coverCapacity+coverCapacity/2));
   coverRead.Reset();coverAppend.Reset();D3D11_BUFFER_DESC d{};d.StructureByteStride=3*sizeof(F4);d.ByteWidth=bytes(capacity,d.StructureByteStride);
   d.BindFlags=D3D11_BIND_UNORDERED_ACCESS|D3D11_BIND_SHADER_RESOURCE;d.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
   ComPtr<Buffer> stream;check(dev->CreateBuffer(&d,nullptr,&stream),"Allocate ground-cover append stream");
   D3D11_UNORDERED_ACCESS_VIEW_DESC u{};u.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;u.Buffer.NumElements=capacity;u.Buffer.Flags=D3D11_BUFFER_UAV_FLAG_APPEND;
   check(dev->CreateUnorderedAccessView(stream.Get(),&u,&coverAppend),"Create ground-cover append view");
   D3D11_SHADER_RESOURCE_VIEW_DESC s{};s.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;s.Buffer.NumElements=capacity;
   check(dev->CreateShaderResourceView(stream.Get(),&s,&coverRead),"Create ground-cover instance view");coverCapacity=capacity;
  }
  ctx->UpdateSubresource(coverCB.Get(),0,nullptr,&grid,0,0);Buffer* params[]={cb.Get(),nullptr,coverCB.Get()};
  ctx->CSSetConstantBuffers(0,3,params);ctx->CSSetShaderResources(0,UINT(Slots),scene);ctx->CSSetSamplers(0,2,samplers);ctx->CSSetShader(coverCS.Get(),nullptr,0);
  UINT zero=0;auto* append=coverAppend.Get();ctx->CSSetUnorderedAccessViews(0,1,&append,&zero);
  ctx->Dispatch((grid.columns+7)/8,(grid.rows+7)/8,1);
  append=nullptr;ctx->CSSetUnorderedAccessViews(0,1,&append,nullptr);SRV* empty[Slots]{};ctx->CSSetShaderResources(0,UINT(Slots),empty);ctx->CSSetShader(nullptr,nullptr,0);
  ctx->CopyStructureCount(coverArgs.Get(),sizeof(UINT),coverAppend.Get());
  auto* growth=coverRead.Get();ctx->VSSetShaderResources(11,1,&growth);ctx->IASetInputLayout(nullptr);ctx->RSSetState(twoSided.Get());
  ctx->VSSetShader(coverVS.Get(),nullptr,0);ctx->PSSetShader(coverPS.Get(),nullptr,0);ctx->DrawInstancedIndirect(coverArgs.Get(),0);
  ctx->VSSetShaderResources(11,1,empty);
 }
 void drawEmitters(const Stream& stream,size_t count,UINT vertices,ID3D11VertexShader* vs,ID3D11PixelShader* ps){if(!count)return;ctx->IASetInputLayout(effectLayout.Get());stream.bind(ctx.Get(),sizeof(Emitter));ctx->VSSetShader(vs,nullptr,0);ctx->PSSetShader(ps,nullptr,0);ctx->DrawInstanced(vertices,static_cast<UINT>(count),0,0);}
 void precipitation(const Game& g,const Footprint& visible,float t,int density){
  lastWeatherInstances=0;if(!density)return;
  float spacing=g.air.weather==Weather::Clear?4.4f:g.air.weather==Weather::Rain?1.32f:1.69f;
  if(g.air.weather!=Weather::Clear)spacing/=std::sqrt(std::max(.14f,g.air.intensity));
  V2 lo,hi;if(!visible.fieldPrism(float(g.world.size),25,lo,hi))return;
  // Bound both particles per projected pixel and the submitted cloud prism.
  // At each octave keep one real drop from each 2x2 group. Fade the other
  // three before switching grids; the survivor's position/phase never jump.
  constexpr float MaxSide=192;
  const float pixel=2*visible.halfH/height,projected=spacing*std::sqrt(cross(visible.right,visible.up).y);
  const float desired=std::max({density==1?2.f:1.f,4*pixel/projected,2*std::max(hi.x-lo.x,hi.z-lo.z)/(spacing*(MaxSide-2))});
  const UINT level=UINT(std::ilogb(desired)),stride=1u<<level;
  const float step=spacing*stride;V2 offset=g.air.wind*(t*.62f);
  int x0=int(std::floor((lo.x-offset.x)/step)),z0=int(std::floor((lo.z-offset.z)/step));
  UINT cols=UINT(int(std::floor((hi.x-offset.x)/step))-x0+1),rows=UINT(int(std::floor((hi.z-offset.z)/step))-z0+1);
  GridCB grid{x0,z0,cols,spacing,level,desired/stride-1,{}};ctx->UpdateSubresource(weatherCB.Get(),0,nullptr,&grid,0,0);Buffer* cb1=weatherCB.Get();ctx->VSSetConstantBuffers(1,1,&cb1);
  ctx->IASetInputLayout(nullptr);ctx->VSSetShader(weatherVS.Get(),nullptr,0);ctx->PSSetShader(softPS.Get(),nullptr,0);
  lastWeatherInstances=cols*rows;ctx->DrawInstanced(6,lastWeatherInstances,0,0);
 }
 void selectionRings(const Game& g,const View& v,const Footprint& visible){
  if(!v.playing()||v.cleanView||v.camera.span>=12.f||v.selected.empty())return;
  rings.clear();
  const float pixel=v.camera.span/height,radius=std::max(.17f,3.f*pixel);
  for(Id id:v.selected){
   const Unit* u=g.unit(id);if(!u||!afx::infantry(u->kind))continue;
   display::bodies(g,*u,g.pose(*u),[&](const display::Body& body){
    V3 p=body.foot;const float pad=2*pixel;
    // A gentle land patch changes by <.222 per 1/8-unit edge on both axes.
    // Enclose the rim's possible relief; only the pixel's real support draws.
    constexpr float maxGrade=2.52f; // sqrt(2)*.222/Pitch, rounded up
    const float groundSpan=radius*len(xz(visible.up)),relief=radius*maxGrade;
    const V3 delta=p-visible.center;
    if(std::abs(dot(delta,visible.right))>visible.halfW+radius+pad ||
       std::abs(dot(delta,visible.up))>visible.halfH+groundSpan+relief*visible.up.y+pad)return;
    const float step=g.world.stepHeight(xz(p));const bool raised=step>g.world.ground(xz(p));
    if(raised){
     p.y=step;if(std::abs(dot(p-visible.center,visible.up))>visible.halfH+groundSpan+pad)return;
    }
    rings.push_back({pack(p,u->linked?radius:-radius),raised?0.f:relief});
   });
  }
  if(rings.empty())return;
  std::memcpy(selectionStream.open(dev.Get(),ctx.Get(),rings.size(),sizeof(SelectionRing)),rings.data(),rings.size()*sizeof(SelectionRing));
  ctx->Unmap(selectionStream.buf.Get(),0);selectionStream.bind(ctx.Get(),sizeof(SelectionRing));
  ctx->IASetInputLayout(selectionLayout.Get());ctx->VSSetShader(selectionVS.Get(),nullptr,0);ctx->PSSetShader(selectionPS.Get(),nullptr,0);
  ctx->OMSetBlendState(blend.Get(),nullptr,~0u);ctx->DrawInstanced(6,static_cast<UINT>(rings.size()),0,0);ctx->OMSetBlendState(nullptr,nullptr,~0u);
 }
 void startProfile(){
  if(!frequency){
   D3D11_QUERY_DESC q{D3D11_QUERY_TIMESTAMP_DISJOINT,0};check(dev->CreateQuery(&q,&frequency),"Create GPU clock query");
   q.Query=D3D11_QUERY_TIMESTAMP;for(auto& stamp:stamps)check(dev->CreateQuery(&q,&stamp),"Create GPU pass timestamp");
  }
  profiling=true;
 }
 void mark(size_t pass){if(profiling)ctx->End(stamps[pass].Get());}
 std::array<double,5> endProfile(){
  profiling=false;D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};
  auto collect=[&](ID3D11Query* q,void* dst,UINT size){
   HRESULT hr;while((hr=ctx->GetData(q,dst,size,0))==S_FALSE)SwitchToThread();check(hr,"Read GPU timestamp");
  };
  collect(frequency.Get(),&clock,sizeof(clock));std::array<double,5> ms{};
  if(clock.Disjoint || !clock.Frequency){ms.fill(std::numeric_limits<double>::quiet_NaN());nativeTimes.fill(ms[0]);return ms;}
  std::array<UINT64,8> t{};for(size_t i=0;i<t.size();++i)collect(stamps[i].Get(),&t[i],sizeof(t[i]));
  const double unit=1000./clock.Frequency;
  nativeTimes={(t[7]-t[2])*unit,(t[3]-t[7])*unit};
  ms={(t[1]-t[0])*unit,(t[2]-t[1])*unit,(t[3]-t[2])*unit,(t[5]-t[4])*unit,((t[4]-t[3])+(t[6]-t[5]))*unit};
  return ms;
 }
 void historyChanges(const Game& g,const View& v,const FrameCB& f,V3 light,bool intelRevision,bool initialize){
  const auto& w=g.world;const uint32_t bit=f.fog.viewerBit;
  HistoryProjection projection(v.camera,f.right.w,sceneWidth,sceneHeight,light,v.shadows);
  if(bit&&(initialize||intelRevision)){
   const auto& masks=g.visionMask();observed.resize(masks.size());
   for(size_t i=0;i<masks.size();++i){
    uint8_t now=(masks[i]&bit)!=0;
    if(!initialize&&observed[i]!=now){
     // Losing sight invalidates a former live hit as well as its shadow.
     // Include hovering actors, the launch stack and the feathered intel rim.
     projection.mark(history.rejected,{3.f*(i%f.fog.width)+1.5f,48,3.f*(i/f.fog.width)+1.5f},{3,48,3});
    }
    observed[i]=now;
   }
  }
  if(history.lattice.y!=0){
   auto known=[&](unsigned x,unsigned z){return !bit||observed[x/3+f.fog.width*(z/3)]!=0;};
   for(auto d:w.dirtyGeometry){
    unsigned col=d/w.size,x=d%w.size,z=col%w.size;
    if(known(x,z))projection.mark(history.rejected,{x+.5f,float(col/w.size)+.5f,z+.5f},{.5f,.5f,.5f});
   }
   for(auto d:w.dirtySkinTiles){
    unsigned x=d%w.size,z=d/w.size;
    if(known(x,z))projection.mark(history.rejected,{x+.5f,occupiedHeight*.5f,z+.5f},{.5f,occupiedHeight*.5f,.5f});
   }
  }
  // Compare with the actual opposite-parity exposure, not merely the previous
  // callback: a held frame can render the same parity multiple times.
  const auto& old=parityLights[1-phase];int n=0;
  auto differences=[&](const ActivityLights& from,const ActivityLights& to){
   for(size_t i=0;i<from.position.size()&&from.position[i].strength>0;++i){
    bool same=false;for(size_t j=0;j<to.position.size()&&to.position[j].strength>0;++j)
     if(!std::memcmp(&from.position[i],&to.position[j],sizeof(ActivityLamp))&&!std::memcmp(&from.color[i],&to.color[j],sizeof(ActivityLamp))){same=true;break;}
    if(!same)history.lamps[n++]=pack(from.position[i].value,from.position[i].strength);
   }
  };
  if(history.lattice.y!=0){differences(old,f.activity);differences(f.activity,old);}
  if(n<8)history.lamps[n]={};parityLights[phase]=f.activity;
 }
 void render(const Game& g,const View& v,float dt){
  if(profiling){ctx->Begin(frequency.Get());mark(0);}
  worldTargets(v.sampling);configureGraphics(v);
  const bool changedIntel=g.visionRevision!=visionRevision;
  bool fresh=sync(g);const float simulationTime=g.presentationTime();float t=v.screen==Screen::Setup?v.realTime:simulationTime;float elapsed=fresh?0:v.screen==Screen::Setup?dt:std::max(0.f,t-lastTime);lastTime=t;
  const SolarLight solar=solarAt(simulationTime,g.config.startHour);
  Footprint visible(v.camera,float(width)/height);
  const F4 mirrorView=nativeDraw && v.nativeLighting==0?F4{}:mirrorSettings(v.camera);
  models(g,v,t,visible,solar.direction,mirrorView.z>0);effects(g,v,t,elapsed,visible);
  preparePaper(g,v,visible,solar.direction);
  FrameCB f=frame(g,v,t,solar);f.activity=collectActivityLights(g,v,translucent);
  ctx->UpdateSubresource(cb.Get(),0,nullptr,&f,0,0);Buffer* c=cb.Get();ctx->VSSetConstantBuffers(0,1,&c);ctx->PSSetConstantBuffers(0,1,&c);
  if(nativeDraw)classifyField(g.world.size,c);
  ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);ctx->OMSetBlendState(nullptr,nullptr,~0u);ctx->OMSetDepthStencilState(writeDepth.Get(),0);
  mark(1);
  if(v.shadows&&(!parts.empty()||paperCount)){auto vp=viewport(shadowSize,shadowSize);ctx->RSSetViewports(1,&vp);ctx->OMSetRenderTargets(0,nullptr,sunDepth.Get());ctx->ClearDepthStencilView(sunDepth.Get(),D3D11_CLEAR_DEPTH,1,0);drawParts(castVS.Get(),nullptr);drawPaper(true);}
  // Unbind the solar DSV before sampling it from the secondary mesh view.
  ctx->OMSetRenderTargets(0,nullptr,nullptr);
  SRV* views[47]={directory.view.Get(),payload.bank[0].view.Get(),surface.view.Get(),sunView.Get(),vision.view.Get(),surveyDirectory.view?surveyDirectory.view.Get():directory.view.Get(),photoBase.Get(),photoDetail.Get(),liveLand.view.Get(),surveyLand.view?surveyLand.view.Get():liveLand.view.Get(),skylight.Get(),livery.Get(),roadBins.view.Get(),roadRefs.view.Get(),roadMarks.view.Get(),shellShapes.view.Get(),shellHeads.view.Get(),shellLinks.view.Get(),shellLossHeads.view.Get(),shellLoss.bank[0].view.Get(),surveyLossHeads.view.Get(),shellBlocks.view.Get(),importPaint.Get(),importDetail.Get(),surveySnow.view.Get()};
  views[45]=reliefBoxes.view.Get();
  static_assert(RawPool::Banks==10);
  for(size_t i=1;i<RawPool::Banks;++i){views[26+i]=payload.bank[i].view.Get();views[35+i]=shellLoss.bank[i].view.Get();}
  Buffer* banks=bankCB.Get();ctx->PSSetConstantBuffers(3,1,&banks);ctx->CSSetConstantBuffers(3,1,&banks);
  ctx->PSSetShaderResources(0,UINT(std::size(views)),views);ID3D11SamplerState* samplers[]={sunSampler.Get(),photoSampler.Get(),resolveSampler.Get()};ctx->PSSetSamplers(0,3,samplers);
  drawMirror(mirrorView);views[46]=mirrorView.z>0&&!parts.empty()?mirror.scene.Get():nullptr;
  mark(2);
  const bool checker=bool(samples[0].color);
  if(checker){
   const bool relit=std::abs(previous.solarSky.y-f.solarSky.y)>.015f || std::abs(previous.solarKey.w-f.solarKey.w)>.02f
          || previous.sun.x*f.sun.x+previous.sun.y*f.sun.y+previous.sun.z*f.sun.z<.998f;
   const bool moved=relit||previous.back.w!=t||std::memcmp(&previous,&f,offsetof(FrameCB,back))!=0;
   if(fresh){historyReady=false;phase=0;}else if(historyReady&&moved)phase^=1;
   const float facing=f.right.x*previous.right.x+f.right.y*previous.right.y+f.right.z*previous.right.z;
   const float pan=std::max(std::abs(f.cameraCenter.x-previous.cameraCenter.x),std::abs(f.cameraCenter.z-previous.cameraCenter.z));
   bool reuse=historyReady&&!relit&&previous.fog.viewerBit==f.fog.viewerBit&&previous.sun.w==f.sun.w&&previous.wind.w==f.wind.w
          &&facing>.98f&&pan<f.cameraCenter.w*.2f&&std::abs(f.cameraCenter.w-previous.cameraCenter.w)<f.cameraCenter.w*.15f
          &&t>=previous.back.w&&t-previous.back.w<.12f;
   const bool initialize=!historyReady || previous.fog.viewerBit!=f.fog.viewerBit;
   if(moved||!historyReady)history={F4{float(phase+1),reuse?1.f:0.f,float(sceneWidth),float(sceneHeight)},previous.cameraCenter,previous.right,previous.up,previous.back};
   else if(!reuse)history.lattice.y=0;
   historyChanges(g,v,f,solar.direction,changedIntel,initialize);
   ctx->UpdateSubresource(historyCB.Get(),0,nullptr,&history,0,0);previous=f;historyReady=true;
  }
  Buffer* sampling=checker?historyCB.Get():nullptr;ctx->PSSetConstantBuffers(2,1,&sampling);
  auto& raw=checker?samples[phase]:terrain;auto vp=viewport(checker?sceneWidth/2:sceneWidth,sceneHeight);
  ctx->RSSetViewports(1,&vp);auto* target=raw.colorTarget.Get();
  ctx->OMSetDepthStencilState(replaceDepth.Get(),0);
  bindImprints(g,v,visible,t,views);
  lastSceneBytes=sceneBytes;sceneBytes=0;
  // Both pools were synchronized above, including records allocated by the
  // current edit. Switch BEFORE sampling any row past the small edit bank.
  const bool local=terrainLocalBanks(g.world.bricks.size(),payload.prefix,g.world.shellLoss.size(),shellLoss.prefix);
  ctx->RSSetState(twoSided.Get());ctx->IASetInputLayout(nullptr);ctx->VSSetShader(fullscreen.Get(),nullptr,0);
  if(nativeDraw)nativeTerrain(local,v.nativeLighting==0,views,samplers);
  else {
   ctx->OMSetRenderTargets(1,&target,raw.depthTarget.Get());
   ctx->PSSetShader(local?terrainLocalPS.Get():terrainPS.Get(),nullptr,0);ctx->Draw(3,0);mark(7);
  }
  mark(3);
  // Start the expensive world trace while the host records the native
  // geometry, resolve and D2D instruments. Flush submits; it does not wait.
  if(!warpDevice)ctx->Flush();
  Buffer* dst=resolveCB.Get();ctx->PSSetConstantBuffers(1,1,&dst);auto* filter=resolveSampler.Get();
  if(checker){
   vp=viewport(sceneWidth,sceneHeight);ctx->RSSetViewports(1,&vp);target=terrain.linearTarget.Get();ctx->OMSetRenderTargets(1,&target,terrain.depthTarget.Get());
   auto& last=samples[1-phase];SRV* input[]={raw.color.Get(),raw.depth.Get(),nullptr,last.color.Get(),last.depth.Get()};
   ctx->PSSetShaderResources(0,5,input);ctx->PSSetShader(prepareTerrainPS.Get(),nullptr,0);ctx->Draw(3,0);
  }
  if(actors.color){
   // Reconstruct current-frame geometry, not the completed frame. Vehicles, troops,
   // foliage meshes, moving projectiles and weather then rasterize to native pixels.
   vp=viewport(width,height);ctx->RSSetViewports(1,&vp);target=actors.linearTarget.Get();
   ctx->OMSetRenderTargets(1,&target,actors.depthTarget.Get());
   SRV* background[]={terrain.color.Get(),terrain.depth.Get()};ctx->PSSetShaderResources(0,2,background);
   ctx->PSSetSamplers(1,1,&filter);ctx->PSSetShader(terrainResolvePS.Get(),nullptr,0);ctx->Draw(3,0);
   target=actors.colorTarget.Get();ctx->OMSetRenderTargets(1,&target,actors.depthTarget.Get());
   ctx->PSSetShaderResources(0,checker?5:2,views);ctx->PSSetSamplers(1,1,samplers+1);
   f.up.w=float(height);f.fog.invRasterWidth=1.f/width;ctx->UpdateSubresource(cb.Get(),0,nullptr,&f,0,0);
  }
  mark(4);ctx->OMSetDepthStencilState(writeDepth.Get(),0);
  if(!parts.empty()){
   // Shade only visible coat fragments. Dense fitted clothing, wheels and
   // panels otherwise repeat the full light and reflection traces on every
   // overlapping part. Both passes project identical vertices; <= retains
   // the authored draw order for coincident decals.
   auto* depthTarget=actors.color?actors.depthTarget.Get():terrain.depthTarget.Get();
   ctx->OMSetRenderTargets(0,nullptr,depthTarget);drawParts(modelDepthVS.Get(),nullptr);
   ctx->OMSetRenderTargets(1,&target,depthTarget);ctx->OMSetDepthStencilState(readDepth.Get(),0);
   drawParts(modelVS.Get(),local?modelLocalPS.Get():modelPS.Get());ctx->OMSetDepthStencilState(writeDepth.Get(),0);
  }
  groundCover(visible,g,v,views,samplers);
  drawPaper(false);
  ctx->RSSetState(oneSided.Get());drawEmitters(shards,opaque.size(),24*8,fragmentVS.Get(),fragmentPS.Get());
  ctx->RSSetState(twoSided.Get());ctx->OMSetDepthStencilState(readDepth.Get(),0);ctx->OMSetBlendState(blend.Get(),nullptr,~0u);
  // Blend in linear light against the actual opaque result. Read its D32
  // surface in place; the depth test stays active and no depth copy is made.
  auto& world=actors.color?actors:terrain;
  target=world.linearTarget.Get();ctx->OMSetRenderTargets(1,&target,world.particleDepth.Get());
  auto* depth=world.depth.Get();ctx->PSSetShaderResources(47,1,&depth);
  drawEmitters(streaks,shots.size(),6,shotVS.Get(),shotPS.Get());drawEmitters(soft,translucent.size(),6*8,effectVS.Get(),softPS.Get());precipitation(g,visible,t,v.precipitation);
  depth=nullptr;ctx->PSSetShaderResources(47,1,&depth);
  mark(5);
  // Resolve only the world. D2D text, hit regions and captures share the
  // native swap-chain surface and never inherit the internal viewport.
  ctx->OMSetBlendState(nullptr,nullptr,~0u);ctx->OMSetDepthStencilState(noDepth.Get(),0);ctx->RSSetState(twoSided.Get());
  ctx->IASetInputLayout(nullptr);ctx->VSSetShader(fullscreen.Get(),nullptr,0);
  SRV* sources[]={terrain.color.Get(),terrain.depth.Get(),static_cast<SRV*>(nullptr)};ctx->PSSetSamplers(1,1,&filter);
  if(actors.color && v.contactShadows){
   vp=viewport(sceneWidth,sceneHeight);ctx->RSSetViewports(1,&vp);target=contactTarget.Get();ctx->OMSetRenderTargets(1,&target,nullptr);
   sources[1]=actors.depth.Get();ctx->PSSetShaderResources(0,2,sources);ctx->PSSetShader(contactPS.Get(),nullptr,0);ctx->Draw(3,0);
   sources[0]=actors.color.Get();sources[2]=contactMask.Get();
  }else if(actors.color){
   sources[0]=actors.color.Get();sources[1]=actors.depth.Get();
  }
  vp=viewport(width,height);ctx->RSSetViewports(1,&vp);target=backRTV.Get();ctx->OMSetRenderTargets(1,&target,nullptr);
  ctx->PSSetShaderResources(0,3,sources);ctx->PSSetShader(actors.color?compositePS.Get():resolvePS.Get(),nullptr,0);ctx->Draw(3,0);
  selectionRings(g,v,visible);
  if(profiling){mark(6);ctx->End(frequency.Get());}
  SRV* empty[std::size(views)]{};ctx->PSSetShaderResources(0,UINT(std::size(empty)),empty);ctx->OMSetRenderTargets(0,nullptr,nullptr);
 }
 bool save(const std::wstring& path){
  if(!backBuffer)return false;
  if(!readback){D3D11_TEXTURE2D_DESC d{};backBuffer->GetDesc(&d);d.Usage=D3D11_USAGE_STAGING;d.BindFlags=d.MiscFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;if(FAILED(dev->CreateTexture2D(&d,nullptr,&readback)))return false;}
  std::ofstream out(std::filesystem::path(path),std::ios::binary);if(!out)return false;
  ctx->CopyResource(readback.Get(),backBuffer.Get());D3D11_MAPPED_SUBRESOURCE m{};if(FAILED(ctx->Map(readback.Get(),0,D3D11_MAP_READ,0,&m)))return false;
  BITMAPINFOHEADER info{};info.biSize=sizeof(info);info.biWidth=width;info.biHeight=-height;info.biPlanes=1;info.biBitCount=32;info.biCompression=BI_RGB;info.biSizeImage=DWORD(width)*height*4;
  BITMAPFILEHEADER file{};file.bfType=0x4d42;file.bfOffBits=sizeof(file)+sizeof(info);file.bfSize=file.bfOffBits+info.biSizeImage;
  out.write(reinterpret_cast<const char*>(&file),sizeof(file));out.write(reinterpret_cast<const char*>(&info),sizeof(info));const char* row=static_cast<const char*>(m.pData);
  for(int y=0;y<height&&out;++y,row+=m.RowPitch)out.write(row,std::streamsize(width)*4);
  ctx->Unmap(readback.Get(),0);out.close();return bool(out);
 }
 void markCompletion(){
  if(!completionQueue){
   check(dev.As(&completionQueue),"Open DXGI device completion queue");
   completed=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!completed)throw std::runtime_error("Create GPU completion event");
  }
  // EnqueueSetEvent flushes prior device work, including D2D's EndDraw. The
  // caller can now Present, without putting the completion marker behind a flip.
  check(completionQueue->EnqueueSetEvent(completed),"Mark submitted graphics completion");
 }
 void waitCompletion(){
  if(!completed||WaitForSingleObject(completed,INFINITE)!=WAIT_OBJECT_0)throw std::runtime_error("Wait for graphics completion event");
  check(dev->GetDeviceRemovedReason(),"Complete graphics commands");
 }
};
Renderer::Renderer():p(std::make_unique<Impl>()){}Renderer::~Renderer()=default;
bool Renderer::init(void* hwnd,int w,int h,std::string& error){try{p->create(static_cast<HWND>(hwnd),w,h);return true;}catch(const std::exception& e){error=e.what();return false;}}
bool Renderer::resize(int w,int h,std::string& error){try{p->targets(w,h,true);return true;}catch(const std::exception& e){error=e.what();return false;}}
void Renderer::draw(const Game& g,const View& v,float wallDt){p->render(g,v,wallDt);}
ID2D1RenderTarget* Renderer::overlay(){return p->overlay.Get();}
void Renderer::restoreOverlay(){p->restoreOverlay();}
bool Renderer::present(bool vsync){
 const UINT sync=vsync?1:0;
 const HRESULT hr=p->chain->Present(sync,!sync&&p->swapFlags?DXGI_PRESENT_ALLOW_TEARING:0);check(hr,"Present frame");return hr!=DXGI_STATUS_OCCLUDED;
}
void Renderer::markCompletion(){p->markCompletion();}
void Renderer::waitCompletion(){p->waitCompletion();}
void Renderer::finish(){markCompletion();waitCompletion();}
bool Renderer::capture(const std::wstring& path){return p->save(path);}
std::string Renderer::adapter()const{
 DXGI_QUERY_VIDEO_MEMORY_INFO info{};
 if(p->budgetAdapter&&SUCCEEDED(p->budgetAdapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&info)))
  return p->adapterName+" | local process use/budget "+std::to_string(info.CurrentUsage>>20)+"/"+std::to_string(info.Budget>>20)+" MiB";
 return p->adapterName+" | DXGI local budget unavailable";
}
uint64_t Renderer::sceneUploadBytes()const{return p->lastSceneBytes;}
uint32_t Renderer::weatherInstances()const{return p->lastWeatherInstances;}
int Renderer::maxSampling()const{return p->warpDevice?0:2;}
std::pair<int,int> Renderer::worldExtent()const{return {p->samples[0].color?p->sceneWidth/2:p->sceneWidth,p->sceneHeight};}
void Renderer::startProfile(){p->startProfile();}
std::array<double,5> Renderer::endProfile(){return p->endProfile();}
std::array<double,2> Renderer::nativeStages()const{return p->nativeTimes;}
}
