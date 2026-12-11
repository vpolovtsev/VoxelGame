// Renderer::Impl members. The mirrored depth layer uses this frame's real mesh
// instances; no mirrored simulation, full-resolution reflection camera or CPU
// readback. Alpha keeps full float depth for ordering at the edge of a blocker.
struct MirrorLayer {
 ComPtr<ID3D11RenderTargetView> target;ComPtr<ID3D11DepthStencilView> depth;ComPtr<SRV> scene;
 int width=0,height=0;
} mirror;
ComPtr<Buffer> mirrorCB;ComPtr<ID3D11VertexShader> mirrorVS;ComPtr<ID3D11PixelShader> mirrorPS;
F4 mirrorSettings(const Camera& camera)const{
 const float receiverPitch=(samples[0].color?1.41421356f:1.f)*camera.span/sceneHeight;
 if(receiverPitch>=.145f)return {}; // no terrain receiver resolves the local lobe
 const double scale=std::min({1.,1024./sceneWidth,576./sceneHeight});
 const int mw=std::max(1,int(std::lround(sceneWidth*scale))),mh=std::max(1,int(std::lround(sceneHeight*scale)));
 const float pad=std::min(6.f,.22f*camera.span+.45f),h=camera.span+2*pad;
 if(h/mh>=.28f)return {}; // smaller than the footprint of a distant receiver
 return {1.f/(camera.span*width/height+2*pad),1.f/h,float(mw),float(mh)};
}
void drawMirror(F4 settings){
 if(parts.empty())settings={};
 ctx->UpdateSubresource(mirrorCB.Get(),0,nullptr,&settings,0,0);Buffer* b=mirrorCB.Get();
 ctx->PSSetConstantBuffers(5,1,&b);
 if(settings.z==0)return;
 const int w=int(settings.z),h=int(settings.w);
 if(mirror.width!=w||mirror.height!=h){
  mirror={};D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
  d.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
  ComPtr<ID3D11Texture2D> color,depth;check(dev->CreateTexture2D(&d,nullptr,&color),"Allocate posed reflection radiance");
  check(dev->CreateRenderTargetView(color.Get(),nullptr,&mirror.target),"Create reflection capture target");
  check(dev->CreateShaderResourceView(color.Get(),nullptr,&mirror.scene),"Create reflection layer sampler");
  d.Format=DXGI_FORMAT_D32_FLOAT;d.BindFlags=D3D11_BIND_DEPTH_STENCIL;
  check(dev->CreateTexture2D(&d,nullptr,&depth),"Allocate reflected mesh depth");
  check(dev->CreateDepthStencilView(depth.Get(),nullptr,&mirror.depth),"Create reflected mesh depth target");
  mirror.width=w;mirror.height=h;
 }
 auto vp=viewport(w,h);ctx->RSSetViewports(1,&vp);auto* target=mirror.target.Get();
 ctx->OMSetRenderTargets(1,&target,mirror.depth.Get());ctx->OMSetDepthStencilState(writeDepth.Get(),0);
 constexpr float empty[]={0,0,0,65504.f};ctx->ClearRenderTargetView(target,empty);ctx->ClearDepthStencilView(mirror.depth.Get(),D3D11_CLEAR_DEPTH,1,0);
 ctx->VSSetConstantBuffers(5,1,&b);drawParts(mirrorVS.Get(),mirrorPS.Get());
 ctx->OMSetRenderTargets(0,nullptr,nullptr);auto* view=mirror.scene.Get();ctx->PSSetShaderResources(46,1,&view);
}
