// Inside Renderer::Impl. Weather publishes contiguous authoritative CPU rows.
// A new world/bulk edit still seeds all rows; isolated edits use the ordinary
// sparse path. Only dense weather bands are candidates for a GPU fill.
ComPtr<ID3D11ComputeShader> surfaceFill;
ComPtr<Buffer> surfaceFillCB;
ComPtr<ID3D11UnorderedAccessView> surfaceWrite;
struct SurfaceFillCB {uint32_t bits[8],begin,end,pad[2];};
static_assert(sizeof(Surface)==32 && sizeof(SurfaceFillCB)==48);

void createSurfaceFill(){
 auto b=shaderCode("surfaceFillCS");check(dev->CreateComputeShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,&surfaceFill),"Create weather surface fill");
 surfaceFillCB=constants(dev.Get(),sizeof(SurfaceFillCB));
}

bool fillSurfaceBand(const World& w,World::SurfaceSpan band){
 const uint32_t count=band.end-band.begin;
 if(count<512)return false; // a short box costs less bandwidth than a large climate strip
 const Surface* rows=w.surface.data();
 // Stratified majority vote chooses just a candidate; never infer a match
 // from probes, float equality, or a checksum. Even untouched track axes count.
 constexpr unsigned probes=9;unsigned votes=0;const Surface* common=nullptr;
 for(unsigned p=0;p<probes;++p){
  const Surface* sample=rows+band.begin+size_t(count)*(2*p+1)/(2*probes);
  if(!votes){common=sample;votes=1;}else if(!std::memcmp(common,sample,sizeof(Surface)))++votes;else --votes;
 }
 // The simulation may have made more edits since the weather tick. Compare
 // actual bytes, then patch the exceptions on this D3D context in row order.
 struct Run {uint32_t begin,end;};
 struct alignas(64) Patches {
  std::array<Run,96> runs;
  uint32_t used=0,exceptions=0;
 };
 std::array<Patches,weather::maxStrips> patches;
 std::array<Surface,weather::block> repeated;repeated.fill(*common);
 const uint32_t allowed=uint32_t(size_t(count)*15/100);
 const auto lanes=weather::distribute(band.begin,band.end,patches,[&](uint32_t first,uint32_t last,Patches& p){
  for(uint32_t start=first;start<last;start+=weather::block){
   const uint32_t end=std::min(start+weather::block,last);
   if(!std::memcmp(rows+start,repeated.data(),(end-start)*sizeof(Surface)))continue;
   for(uint32_t i=start;i<end;++i){
    if(!std::memcmp(common,rows+i,sizeof(Surface)))continue;
    if(++p.exceptions>allowed)return;
    if(p.used&&p.runs[p.used-1].end==i)++p.runs[p.used-1].end;
    else if(p.used<p.runs.size())p.runs[p.used++]={i,i+1};
    else{p.exceptions=allowed+1;return;}
   }
  }
 });
 Patches& merged=patches[0];
 for(uint32_t i=1;i<lanes;++i){
  const auto& p=patches[i];
  merged.exceptions+=p.exceptions;
  for(uint32_t j=0;j<p.used;++j){
   const auto& r=p.runs[j];
   if(merged.used&&merged.runs[merged.used-1].end==r.begin)merged.runs[merged.used-1].end=r.end;
   else if(merged.used<merged.runs.size())merged.runs[merged.used++]=r;
   else return false;
  }
 }
 if(merged.exceptions>allowed)return false;
 // t2 is the terrain PS / ground-cover CS surface SRV. A full-sized UAV
 // writes the very same structured buffer. Leave neither view live across
 // the change of access; all later consumers rebind their own scene slots.
 SRV* empty=nullptr;ctx->PSSetShaderResources(2,1,&empty);ctx->CSSetShaderResources(2,1,&empty);
 SurfaceFillCB cbits{};std::memcpy(cbits.bits,common,sizeof(Surface));cbits.begin=band.begin;cbits.end=band.end;
 ctx->UpdateSubresource(surfaceFillCB.Get(),0,nullptr,&cbits,0,0);sceneBytes+=sizeof(cbits);
 Buffer* params=surfaceFillCB.Get();auto* write=surfaceWrite.Get();
 ctx->CSSetConstantBuffers(0,1,&params);ctx->CSSetUnorderedAccessViews(0,1,&write,nullptr);ctx->CSSetShader(surfaceFill.Get(),nullptr,0);
 ctx->Dispatch((count+127)/128,1,1);
 write=nullptr;ctx->CSSetUnorderedAccessViews(0,1,&write,nullptr);ctx->CSSetShader(nullptr,nullptr,0);
 params=nullptr;ctx->CSSetConstantBuffers(0,1,&params);
 for(uint32_t j=0;j<merged.used;++j){
  const auto& run=merged.runs[j];
  surface.put(ctx.Get(),reinterpret_cast<const uint8_t*>(rows),sizeof(Surface),run.begin,run.end);
 }
 return true;
}

void syncSurface(const World& w,bool full){
 if(!full&&surfaceVersion==w.surfaceVersion)return;
 bool replace=full||w.surfaceFullRevision()>surfaceVersion;
 // WRL's overloaded & is an output argument: it releases the live view
 // even if sync does not reallocate. Pass the owner itself, non-destructively.
 surface.sync(dev.Get(),ctx.Get(),Layout::Structured,w.surface.data(),w.surface.size(),sizeof(Surface),replace,&w.dirtySurface,scratch,ArrayUse::Scene,std::addressof(surfaceWrite));
 if(!replace)for(auto band:w.weatherBands)if(band.end && !fillSurfaceBand(w,band))
  surface.put(ctx.Get(),reinterpret_cast<const uint8_t*>(w.surface.data()),sizeof(Surface),band.begin,band.end);
 surfaceVersion=w.surfaceVersion;
}
