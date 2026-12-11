// Per four world units, exact extrema over the 32x32 fine controls plus the
// one-control halo needed when a bilinear patch straddles a block boundary.
Array reliefBoxes;std::vector<uint32_t> reliefRanges,reliefDirty;
void syncRelief(const World& w,bool full){
 if(!full&&w.dirtySkinTiles.empty())return;
 const int blocks=(w.size+3)/4,width=w.size*BrickEdge;
 auto fill=[&](uint32_t id){
  const int x=int(id%blocks)*32,z=int(id/blocks)*32;
  const int x0=std::max(0,x-1),x1=std::min(width,x+33),z0=std::max(0,z-1),z1=std::min(width,z+33);
  uint32_t low=65535,high=0;
  auto include=[&](const std::vector<uint32_t>& skin){
   for(int iz=z0;iz<z1;++iz){auto row=skin.data()+size_t(iz)*width;
    for(int ix=x0;ix<x1;++ix){auto h=row[ix]&65535u;low=std::min(low,h);high=std::max(high,h);}}
  };
  include(w.landSkin);if(!w.surveySkin.empty())include(w.surveySkin);
  // The interpolant of a constant sheet at or below its occupied top
  // cannot be the first hit ahead of the voxel defining that same surface.
  // Its full halo and *both* visibility states must agree before skipping it.
  bool buried=low==high&&((low&127u)==0u||(low&127u)>=64u);
  uint32_t packed=buried?0xffffu:(high<<16)|low;
  bool changed=reliefRanges[id]!=packed;reliefRanges[id]=packed;return changed;
 };
 reliefDirty.clear();
 if(full){reliefRanges.resize(size_t(blocks)*blocks);for(uint32_t i=0;i<reliefRanges.size();++i)fill(i);}
 else{
  for(uint32_t id:w.dirtySkinTiles){const int x=int(id%w.size),z=int(id/w.size);
   for(int j=std::max(0,z-1)/4;j<=std::min(w.size-1,z+1)/4;++j)
    for(int i=std::max(0,x-1)/4;i<=std::min(w.size-1,x+1)/4;++i)reliefDirty.push_back(uint32_t(i+j*blocks));
  }
  std::sort(reliefDirty.begin(),reliefDirty.end());auto end=std::unique(reliefDirty.begin(),reliefDirty.end());
  reliefDirty.erase(std::remove_if(reliefDirty.begin(),end,[&](uint32_t id){return !fill(id);}),reliefDirty.end());
 }
 reliefBoxes.sync(dev.Get(),ctx.Get(),Layout::Words,reliefRanges.data(),reliefRanges.size(),sizeof(uint32_t),full,&reliefDirty,scratch);
}
