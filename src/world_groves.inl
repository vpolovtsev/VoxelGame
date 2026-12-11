// Generation batches only the storage of a tree. Once installed there are
// no instance objects: collision, cutting, fire, wind and the frozen survey
// see exactly the same wood and foliage cells as for an individual tree.
void World::plantGroves(const std::vector<GroveTree>& trees){
 if(trees.empty())return;
 auto& a=*impl;
 struct Piece {int dx,dy,dz;uint32_t entry;};
 struct StemColumn {int16_t dx,dz;uint16_t low,high;};
 struct TreeForm {std::vector<Piece> pieces;std::vector<StemColumn> columns;std::vector<ShellShape> stems;int height=0;};
 constexpr int variants=16;
 std::array<TreeForm,2*variants> forms;
 // Hold palette entries across the batch. A merged key may name a prior
 // terrain payload whose last spatial reference was replaced: do not recycle
 // its index while those keys are live.
 std::vector<uint32_t> pins,retired;
 auto payload=[&](const Brick& b,const Impl::Counts& counts){
  uint32_t slot=a.alloc(*this);bricks[slot]=b;a.hist[slot]=counts;pins.push_back(slot);return Mixed|slot;
 };
 auto compile=[&](TreeForm& f,int type){
  constexpr int n=9,root=4;World donor;donor.reset(n);uint32_t seed=mix(0xb75dbu+type*281u);
  donor.prop(type>=variants?Prop::Pine:Prop::Broadleaf,{root+.5f,root+.5f},2*Pi*float(mix(seed)>>8)/16777216.f,seed);
  // Carry the donor's bole, leader and load-bearing forks. The fine outer
  // sprays retain voxel/leaf contacts without adding a shell link for
  // every twig. Store root-tile offsets, not a second rotated approximation.
  for(auto s:donor.shellShapes){
   if(s.centerKind[3]!=2||int(s.axisXMat[3])!=int(Mat::Wood))continue;
   V3 radial{s.axisXMat[0],s.axisXMat[1],s.axisXMat[2]};
   if(dot(radial,radial)<Pitch*Pitch&&std::abs(s.axisYSurvey[1])<1.f)continue;
   s.centerKind[0]-=root;s.centerKind[2]-=root;f.stems.push_back(s);
  }
  std::vector<uint32_t> remap(donor.bricks.size(),0);
  for(int y=0;y<WorldHeight;++y)for(int z=0;z<n;++z)for(int x=0;x<n;++x){
   uint32_t entry=donor.directory[x+n*(z+n*y)];if(!entry)continue;
   if(entry&Mixed){uint32_t b=entry&~Mixed;if(!remap[b])remap[b]=payload(donor.bricks[b],donor.impl->hist[b]);entry=remap[b];}
   f.pieces.push_back({x-root,y,z-root,entry});
  }
  for(int z=0;z<n*8;++z)for(int x=0;x<n*8;++x){
   int top=donor.impl->col(donor,x,z).top;if(!top)continue;
   int low=0;while(donor.get(x,low,z)==Mat::Air)++low;
   f.columns.push_back({int16_t(x-root*8),int16_t(z-root*8),uint16_t(low),uint16_t(top)});f.height=std::max(f.height,top);
  }
 };
 auto airCount=[&](uint32_t e){return !(e&Mixed)?(e?0:512):int(a.hist[e&~Mixed][int(Mat::Air)]);};
 std::unordered_map<uint64_t,uint32_t> joins;
 auto merge=[&](uint32_t dst,uint32_t tree){
  if(!dst)return tree;if(!(dst&Mixed)||!airCount(dst))return dst;
  uint64_t key=(uint64_t(dst)<<32)|tree;auto found=joins.find(key);if(found!=joins.end())return found->second;
  // Only touch air. An intersecting branch/crown, pad, roof or soil layer
  // keeps its material, ownership and any analytic surface that it supports.
  Brick b=bricks[dst&~Mixed];auto counts=a.hist[dst&~Mixed];
  const uint8_t* src=tree&Mixed?bricks[tree&~Mixed].v.data():nullptr;
  for(int i=0;i<512;++i)if(!b.v[i]){uint8_t m=src?src[i]:uint8_t(tree);if(m){b.v[i]=m;--counts[0];++counts[m];}}
  uint32_t entry=dst;if(counts[0]!=airCount(dst))entry=counts[b.v[0]]==512?uint32_t(b.v[0]):payload(b,counts);
  joins.emplace(key,entry);return entry;
 };
 for(const auto& tree:trees){
  if(unsigned(tree.x)>=unsigned(size)||unsigned(tree.z)>=unsigned(size))continue;
  int type=int(tree.seed%variants)+(tree.conifer?variants:0);auto& form=forms[type];if(form.pieces.empty())compile(form,type);
  // Start the prototype's continuous trunk at the brick floor BELOW the
  // local terrain. Fitting its lower end by air-only union avoids both
  // levelling sloped ground and suspending a tree at a rounded elevation.
  int base=a.col(*this,tree.x*8+4,tree.z*8+4).land/8,y0=base*8;
  if(y0+form.height>ceiling)continue;
  for(auto piece:form.pieces){int x=tree.x+piece.dx,z=tree.z+piece.dz;if(unsigned(x)>=unsigned(size)||unsigned(z)>=unsigned(size))continue;
   int tile=x+size*z;auto& old=directory[tile+size*size*(base+piece.dy)];uint32_t next=merge(old,piece.entry);if(next==old)continue;
   a.food[tile]+=airCount(old)-airCount(next);a.walkTiles[tile].known=false;
   if((old&Mixed)&&!--a.refs[old&~Mixed])retired.push_back(old&~Mixed);
   if(next&Mixed)++a.refs[next&~Mixed];old=next;
  }
  for(auto s:form.columns){int x=tree.x*8+s.dx,z=tree.z*8+s.dz;if(!Impl::valid(*this,x,0,z))continue;
   auto& c=a.col(*this,x,z);c.top=std::max(c.top,uint16_t(y0+s.high));
   if(c.base>=y0+s.low&&c.base<y0+s.high)while(c.base<c.top&&cohesive(get(x,c.base,z)))++c.base;
  }
  // Publish after the editable wood. addShellShape assigns each real
  // placement its own birth and live/survey links; a cut at one tree
  // cannot expose the original capsule or erase a neighboring instance.
  for(auto s:form.stems){
   s.centerKind[0]+=tree.x;s.centerKind[1]+=base;s.centerKind[2]+=tree.z;addShellShape(s);
  }
 }
 for(uint32_t b:pins)if(!--a.refs[b])a.unused.push_back(b);
 a.unused.insert(a.unused.end(),retired.begin(),retired.end());a.vents.clear();
 ++generation; // all direct directory writes and the new palette publish together
}
