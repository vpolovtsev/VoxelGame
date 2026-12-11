// Shape/link slots are only storage addresses. A birth serial, never the
// slot, identifies which authored generation a surviving voxel can support.
namespace {
struct ShellBins {
 int lo[3],hi[3];
 ShellBins(const World& w,const ShellShape& s,float pad=.16f){
  const int kind=int(s.centerKind[3]);
  const float radius=kind==2?len(V3{s.axisXMat[0],s.axisXMat[1],s.axisXMat[2]}):0.f;
  for(int a=0;a<3;++a){
   float x=s.axisXMat[a],y=s.axisYSurvey[a],z=s.axisZ[a];
   float extent=kind==2?std::abs(y)+radius:kind==1?std::sqrt(x*x+y*y+z*z):
                kind==4?std::abs(x)+std::sqrt(y*y+z*z):std::abs(x)+std::abs(y)+std::abs(z);
   extent+=pad;
   lo[a]=std::max(0,fi(s.centerKind[a]-extent));hi[a]=std::min((a==1?WorldHeight:w.size)-1,fi(s.centerKind[a]+extent));
  }
 }
 bool empty()const{return lo[0]>hi[0]||lo[1]>hi[1]||lo[2]>hi[2];}
 template<class F> void each(int size,F visit)const{
  for(int y=lo[1];y<=hi[1];++y)for(int z=lo[2];z<=hi[2];++z)for(int x=lo[0];x<=hi[0];++x)visit(uint32_t(x+size*(z+size*y)));
 }
};
uint32_t takeSlot(std::vector<uint32_t>& slots){uint32_t n=slots.back();slots.pop_back();return n;}
void markShell(std::vector<uint8_t>& flags,std::vector<uint32_t>& pending,uint32_t i,uint8_t bit=1){
 if(!(flags[i]&bit)){flags[i]|=bit;pending.push_back(i);}
}
}
void World::addShellShape(const ShellShape& source){
 ShellBins bins(*this,source);if(bins.empty())return;
 auto& a=*impl;uint32_t shape;
 if(a.freeShapes.empty()){shape=uint32_t(shellShapes.size());shellShapes.push_back(source);a.shapeFlags.push_back(0);}
 else{shape=takeSlot(a.freeShapes);shellShapes[shape]=source;markShell(a.shapeFlags,dirtyShellShapes,shape);}
 auto& s=shellShapes[shape];s.axisYSurvey[3]=surveyDirectory.empty()?1.f:0.f;
 ++a.shellEpoch;std::memcpy(&s.axisZ[3],&a.shellEpoch,sizeof(a.shellEpoch));
 a.shellGeometry(*this,s);
 if(a.author)a.fabricShells[a.author].push_back(shape);
 bins.each(size,[&](uint32_t b){
  uint32_t i;
  if(a.freeLinks.empty()){i=uint32_t(shellLinks.size());shellLinks.push_back({shape,shellHeads[b]});a.linkFlags.push_back(0);}
  else{i=takeSlot(a.freeLinks);shellLinks[i]={shape,shellHeads[b]};markShell(a.linkFlags,dirtyShellLinks,i);}
  shellHeads[b]=i+1;markShell(a.dh,dirtyShellHeads,b);
 });
}
void World::Impl::dropShells(World& w,uint32_t owner){
 auto it=fabricShells.find(owner);if(it==fabricShells.end())return;
 // Only unpinned shapes of this fabric are registered here. Rebuild each
 // touched list once, preserving the order and links of every other owner.
 reapBins.clear();
 for(auto i:it->second){shapeFlags[i]|=2;shellGeometry(w,w.shellShapes[i]);ShellBins(w,w.shellShapes[i]).each(w.size,[&](uint32_t d){markShell(dh,reapBins,d,2);});}
 for(auto b:reapBins){dh[b]&=uint8_t(~2u);uint32_t previous=0;
  for(uint32_t p=w.shellHeads[b];p;){auto& link=w.shellLinks[p-1];uint32_t next=link[1];
   if(shapeFlags[link[0]]&2){freeLinks.push_back(p-1);
    if(previous){w.shellLinks[previous-1][1]=next;markShell(linkFlags,w.dirtyShellLinks,previous-1);}
    else {w.shellHeads[b]=next;markShell(dh,w.dirtyShellHeads,b);}
   }else previous=p;
   p=next;
  }
 }
 for(auto i:it->second){shapeFlags[i]&=uint8_t(~2u);freeShapes.push_back(i);}
 fabricShells.erase(it);
}
void World::Impl::loseContact(World& w,uint32_t brick,int localCell,Mat old){
 const uint32_t entry=w.shellLossHeads[brick];
 const uint32_t cutoff=entry?w.shellLoss[entry-1][localCell]:0;
 if(cutoff==shellEpoch)return;
 for(uint32_t p=w.shellHeads[brick];p;p=w.shellLinks[p-1][1]){
  const ShellShape& s=w.shellShapes[w.shellLinks[p-1][0]];
  if(int(s.axisXMat[3])!=int(old)||World::shellBirth(s)<=cutoff)continue;
  // An unchanged cell of the same frame remains valid. Advancing this
  // cell's cutoff never prevents a subsequently painted shape from using it.
  uint32_t out=entry;
  if(!entry||(!w.surveyLossHeads.empty()&&w.surveyLossHeads[brick]==entry)){
   out=uint32_t(w.shellLoss.size())+1;
   if(entry)w.shellLoss.push_back(w.shellLoss[entry-1]);else w.shellLoss.emplace_back();
   lossFlags.push_back(0);w.shellLossHeads[brick]=out;markShell(dh,w.dirtyLossHeads,brick,4);
  }
  w.shellLoss[out-1][localCell]=shellEpoch;markShell(lossFlags,w.dirtyLoss,out-1);return;
 }
}
uint32_t World::shellCutoff(int x,int y,int z,bool surveyed)const{
 if(!Impl::valid(*this,x,y,z))return 0;
 const auto& heads=surveyed&&!surveyDirectory.empty()?surveyLossHeads:shellLossHeads;
 if(heads.empty())return 0;
 uint32_t entry=heads[Impl::id(*this,x,y,z)];return entry?shellLoss[entry-1][local(x,y,z)]:0;
}
