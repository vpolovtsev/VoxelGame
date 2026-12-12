// Visible sole and tread impressions. Their displacement belongs to the editable land
// surface; this index adds the sub-column sole/grouser relief at its real footprint.
struct MarkPixel {F4 contact,axes;};
struct IndexedMark {uint32_t tile;MarkPixel pixel;};
struct MarkWindow {int x,z;UINT w,h;};
ComPtr<Buffer> markCB;Array markRows,markRecords;
std::vector<IndexedMark> visibleMarks;
std::vector<MarkPixel> markPixels;
std::vector<uint32_t> markOffsets;
void bindImprints(const Game& g,const View& v,const Footprint& visible,float t,SRV** scene){
 MarkWindow window{};V2 lo,hi;
 // Even the largest track pad is subpixel at chart scale. Stay out of the
 // spatial index entirely there and in the immutable deployment survey.
 if(v.screen!=Screen::Setup && !g.surfaceMarks.empty() && v.camera.span/sceneHeight<.64f && visible.fieldPrism(float(g.world.size),float(WorldHeight),lo,hi)){
  visibleMarks.clear();int x0=g.world.size,z0=x0,x1=-1,z1=-1;
  // The finite pixel filter in contactRelief reaches at most 3 half-extents.
  g.surfaceMarks.visit(g.world,lo-V2{.61f,.61f},hi+V2{.61f,.61f},[&](const SurfaceMark& m){
   if(m.born>t || !g.visibleTo(0,m.pos))return;
   float s=g.surfaceMarks.strength(m);if(s<=.001f)return;
   float bed=g.world.terrainSupport(m.pos);if(!visible.covers({m.pos.x,bed,m.pos.z},3*(m.halfLength+m.halfWidth)))return;
   float sn=std::sin(m.yaw),cs=std::cos(m.yaw);
   float ex=3*(std::abs(cs)*m.halfWidth+std::abs(sn)*m.halfLength),ez=3*(std::abs(sn)*m.halfWidth+std::abs(cs)*m.halfLength);
   int l=std::max(0,int(std::floor(m.pos.x-ex))),r=std::min(g.world.size-1,int(std::floor(m.pos.x+ex)));
   int b=std::max(0,int(std::floor(m.pos.z-ez))),h=std::min(g.world.size-1,int(std::floor(m.pos.z+ez)));
   if(r<l||h<b)return;
   MarkPixel q{{m.pos.x,m.pos.z,bed,float(m.kind)+.5f*s},{cs,-sn,1.f/m.halfWidth,1.f/m.halfLength}};
   x0=std::min(x0,l);x1=std::max(x1,r);z0=std::min(z0,b);z1=std::max(z1,h);
   for(int z=b;z<=h;++z)for(int x=l;x<=r;++x)visibleMarks.push_back({uint32_t(x+z*g.world.size),q});
  });
  if(!visibleMarks.empty()){
   window={x0,z0,UINT(x1-x0+1),UINT(z1-z0+1)};
   markOffsets.assign(size_t(window.w)*window.h+1,0);
   auto local=[&](uint32_t i){return i%g.world.size-uint32_t(x0)+(i/g.world.size-uint32_t(z0))*window.w;};
   for(const auto& rec:visibleMarks)++markOffsets[local(rec.tile)];
   uint32_t end=0;for(auto& count:markOffsets){end+=count;count=end;}
   markPixels.resize(end);
   for(const auto& rec:visibleMarks)markPixels[--markOffsets[local(rec.tile)]]=rec.pixel;
   markRows.sync(dev.Get(),ctx.Get(),Layout::Words,markOffsets.data(),markOffsets.size(),sizeof(uint32_t),true,nullptr,scratch,ArrayUse::Transient);
   markRecords.sync(dev.Get(),ctx.Get(),Layout::Structured,markPixels.data(),markPixels.size(),sizeof(MarkPixel),true,nullptr,scratch,ArrayUse::Transient);
  }
 }
 if(!markCB)markCB=constants(dev.Get(),sizeof(window));
 ctx->UpdateSubresource(markCB.Get(),0,nullptr,&window,0,0);auto* cbMark=markCB.Get();ctx->PSSetConstantBuffers(4,1,&cbMark);
 scene[25]=window.w?markRows.view.Get():nullptr;scene[26]=window.w?markRecords.view.Get():nullptr;
 ctx->PSSetShaderResources(25,2,scene+25);
}
