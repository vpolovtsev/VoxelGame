// Members of Renderer::Impl. Native has no previous frame. Splitting the
// geometry program from the material program avoids carrying a long-lived
// lighting workload through nested voxel and parametric shape traversals.
struct NativeBuffer {
    ComPtr<ID3D11UnorderedAccessView> writer;
    ComPtr<SRV> samples;
} native;
ComPtr<ID3D11ComputeShader> hitLocal,hitAll,hitFast,hitFastAll,coatLocal,coatAll,coatFast,fieldCS;
ComPtr<ID3D11PixelShader> nativeDepth;
ComPtr<SRV> uniformField;
ComPtr<Buffer> graphicsCB;
std::array<double,2> nativeTimes{};
bool nativeDraw=false;

void configureGraphics(const View& v){
    const UINT options[]={UINT(v.nativeLighting==1),UINT(v.contactShadows),UINT(width),UINT(height)};
    ctx->UpdateSubresource(graphicsCB.Get(),0,nullptr,options,0,0);
    auto* params=graphicsCB.Get();ctx->PSSetConstantBuffers(6,1,&params);
    nativeDraw=activeSampling==0 && v.nativeLighting<2;
    if(!nativeDraw){native={};return;}
    if(native.writer)return;
    D3D11_TEXTURE2D_DESC d{};
    d.Width=width;d.Height=height;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
    d.Format=DXGI_FORMAT_R32G32B32A32_UINT;
    d.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
    ComPtr<ID3D11Texture2D> tex;
    check(dev->CreateTexture2D(&d,nullptr,&tex),"Allocate native primary samples");
    check(dev->CreateUnorderedAccessView(tex.Get(),nullptr,&native.writer),"Create native visibility writer");
    check(dev->CreateShaderResourceView(tex.Get(),nullptr,&native.samples),"Create native material input");
}
// The halo classification depends only on the sealed survey. Do not feed
// mutable data (or a display history) to this optimization. Before survey
// freeze the null view reads zero, retaining the full material gather.
void classifyField(int side,Buffer* frame){
    if(uniformField || !surveyLand.view)return;
    const UINT edge=UINT(side+1)/2;
    D3D11_BUFFER_DESC d{};d.ByteWidth=edge*edge*sizeof(UINT);
    d.BindFlags=D3D11_BIND_UNORDERED_ACCESS|D3D11_BIND_SHADER_RESOURCE;
    ComPtr<Buffer> buffer;check(dev->CreateBuffer(&d,nullptr,&buffer),"Allocate surveyed material index");
    D3D11_SHADER_RESOURCE_VIEW_DESC s{};s.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;
    s.Format=DXGI_FORMAT_R32_UINT;s.Buffer.NumElements=edge*edge;
    check(dev->CreateShaderResourceView(buffer.Get(),&s,&uniformField),"Create material index view");
    D3D11_UNORDERED_ACCESS_VIEW_DESC u{};u.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;
    u.Format=s.Format;u.Buffer.NumElements=s.Buffer.NumElements;
    ComPtr<ID3D11UnorderedAccessView> writer;
    check(dev->CreateUnorderedAccessView(buffer.Get(),&u,&writer),"Create material index writer");
    auto* dest=writer.Get();auto* src=surveyLand.view.Get();
    ctx->CSSetConstantBuffers(0,1,&frame);ctx->CSSetShaderResources(9,1,&src);
    ctx->CSSetUnorderedAccessViews(0,1,&dest,nullptr);ctx->CSSetShader(fieldCS.Get(),nullptr,0);
    ctx->Dispatch(edge,edge,1);
    dest=nullptr;src=nullptr;
    ctx->CSSetUnorderedAccessViews(0,1,&dest,nullptr);ctx->CSSetShaderResources(9,1,&src);
    ctx->CSSetShader(nullptr,nullptr,0);
}
template<size_t Slots>
void nativeTerrain(bool local,bool quick,SRV* const (&views)[Slots],ID3D11SamplerState* const* samplers){
    Buffer* frame=cb.Get();Buffer* params[]={markCB.Get(),mirrorCB.Get(),graphicsCB.Get()};
    ctx->CSSetConstantBuffers(0,1,&frame);ctx->CSSetConstantBuffers(4,3,params);
    ctx->CSSetShaderResources(0,UINT(Slots),views);ctx->CSSetSamplers(0,2,samplers);
    auto dispatch=[&](ID3D11ComputeShader* program,ID3D11UnorderedAccessView* target){
        ctx->CSSetUnorderedAccessViews(0,1,&target,nullptr);ctx->CSSetShader(program,nullptr,0);
        ctx->Dispatch((width+7)/8,(height+7)/8,1);
        target=nullptr;ctx->CSSetUnorderedAccessViews(0,1,&target,nullptr);
    };
    auto* hit=quick?(local?hitFast.Get():hitFastAll.Get()):(local?hitLocal.Get():hitAll.Get());
    dispatch(hit,native.writer.Get());mark(7);
    SRV* inputs[]={native.samples.Get(),uniformField.Get()};
    ctx->CSSetShaderResources(48,2,inputs);
    dispatch(!local?coatAll.Get():quick?coatFast.Get():coatLocal.Get(),terrain.fieldColor.Get());
    SRV* empty[50]{};ctx->CSSetShaderResources(0,50,empty);ctx->CSSetShader(nullptr,nullptr,0);

    ctx->OMSetRenderTargets(0,nullptr,terrain.depthTarget.Get());
    ctx->PSSetShaderResources(48,1,inputs);ctx->PSSetShader(nativeDepth.Get(),nullptr,0);ctx->Draw(3,0);
    ctx->PSSetShaderResources(48,1,empty);
    auto* surface=terrain.colorTarget.Get();ctx->OMSetRenderTargets(1,&surface,terrain.depthTarget.Get());
}
