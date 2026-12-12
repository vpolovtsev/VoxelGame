// Members of Renderer::Impl. Native has no previous frame. Splitting the
// geometry program from the material program avoids carrying a long-lived
// lighting workload through nested voxel and parametric shape traversals.
struct NativeBuffer {
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<SRV> samples;
} native;
ComPtr<ID3D11PixelShader> hitLocal,hitAll,coatLocal,coatAll;
ComPtr<ID3D11PixelShader> hitFast,hitFastAll,coatFast;
ComPtr<ID3D11ComputeShader> fieldCS;
ComPtr<SRV> uniformField;
ComPtr<Buffer> graphicsCB;
std::array<double,2> nativeTimes{};
bool nativeDraw=false;

void configureGraphics(const View& v){
    const UINT options[]={UINT(v.nativeLighting==1),UINT(v.contactShadows),0,0};
    ctx->UpdateSubresource(graphicsCB.Get(),0,nullptr,options,0,0);
    auto* params=graphicsCB.Get();ctx->PSSetConstantBuffers(6,1,&params);
    nativeDraw=activeSampling==0 && v.nativeLighting<2;
    if(!nativeDraw){native={};return;}
    if(native.target)return;
    D3D11_TEXTURE2D_DESC d{};
    d.Width=width;d.Height=height;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
    d.Format=DXGI_FORMAT_R32G32B32A32_UINT;
    d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> tex;
    check(dev->CreateTexture2D(&d,nullptr,&tex),"Allocate native primary samples");
    check(dev->CreateRenderTargetView(tex.Get(),nullptr,&native.target),"Create native visibility target");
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
void nativeTerrain(bool local,bool quick){
    auto* hits=native.target.Get();ctx->OMSetRenderTargets(1,&hits,nullptr);
    auto* primary=quick?(local?hitFast.Get():hitFastAll.Get()):(local?hitLocal.Get():hitAll.Get());
    ctx->PSSetShader(primary,nullptr,0);
    ctx->Draw(3,0);mark(7);
    auto* surface=terrain.colorTarget.Get();ctx->OMSetRenderTargets(1,&surface,terrain.depthTarget.Get());
    SRV* inputs[]={native.samples.Get(),uniformField.Get()};ctx->PSSetShaderResources(48,2,inputs);
    ctx->PSSetShader(!local?coatAll.Get():quick?coatFast.Get():coatLocal.Get(),nullptr,0);ctx->Draw(3,0);
    SRV* empty[2]{};ctx->PSSetShaderResources(48,2,empty);
}
