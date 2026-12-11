// Soil pressure moves existing grains. A cut, coat replacement or new fill
// supplies a different supporting surface even if its final height/Mat matches.
// Allocate revision blocks only for edited tiles after the first real imprint.
uint32_t World::witnessSubstrate(){impl->watchSubstrate=true;return impl->soilSerial;}
void World::Impl::replaceSubstrate(const World& w,int x,int z){
 if(!watchSubstrate)return;
 auto& block=soilLoss[tile(w,x,z)];block.last=++soilSerial;block.column[(x&7)+8*(z&7)]=block.last;
}
bool World::substrateIntact(uint32_t stamp,V2 p,float yaw,float hw,float hl)const{
 const auto& a=*impl;if(stamp==a.soilSerial)return true;
 const float pad=hw+hl;int tx0=std::max(0,fi(p.x-pad)),tx1=std::min(size-1,fi(p.x+pad));
 int tz0=std::max(0,fi(p.z-pad)),tz1=std::min(size-1,fi(p.z+pad));
 for(int tz=tz0;tz<=tz1;++tz)for(int tx=tx0;tx<=tx1;++tx){
  auto it=a.soilLoss.find(tx+tz*size);if(it==a.soilLoss.end()||it->second.last<=stamp)continue;
  // Don't cancel a neighbour's print just because it lives in the same tile,
  // or even the same diagonal bounding box. Test the four separating axes.
  Frame f(p,yaw);Rect r=bounds(f,-hw,-hl,hw,hl);float cellRadius=.5f*Pitch*(std::abs(f.s)+std::abs(f.k));
  for(int z=std::max(r.z0,tz*8);z<std::min(r.z1,(tz+1)*8);++z)for(int x=std::max(r.x0,tx*8);x<std::min(r.x1,(tx+1)*8);++x){
   if(it->second.column[(x&7)+8*(z&7)]<=stamp)continue;
   V2 d=f.point((x+.5f)*Pitch,(z+.5f)*Pitch);
   if(std::abs(d.x)<hw+cellRadius&&std::abs(d.z)<hl+cellRadius)return false;
  }
 }
 return true;
}
