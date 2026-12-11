float World::terrainSupport(V2 p)const{
 int n=size*BrickEdge,cx=cell(p.x),cz=cell(p.z);if(unsigned(cx)>=unsigned(n)||unsigned(cz)>=unsigned(n))return 0;
 float x=p.x*BrickEdge-.5f,z=p.z*BrickEdge-.5f;ReliefPatch patch(*this,fi(x),fi(z));
 return patch.gentle()?float(patch.level(x-patch.ix,z-patch.iz)):float(landSkin[cx+cz*n]&65535u)/skinScale;
}
Hit World::castRelief(Ray ray,float limit)const{
 float length=len(ray.dir);if(!size||length<=1.e-8f||limit<0)return {};
 ray.dir=ray.dir*(1/length);double first=0,last=std::nextafter(double(limit),DBL_MAX);
 if(!viewShell::clipWorld(ray,size,first,last))return {};
 Hit hit;viewShell::grid(ray,first,last,BrickEdge,size,[&](viewShell::Cell voxel,double begin,double end){
  int x=voxel[0],y=voxel[1],z=voxel[2];const auto& col=impl->col(*this,x,z);Mat m=get(x,y,z);
  // Preserve the exact voxel (and slab normal) for a wall, tree, roof, deep
  // strike or hole. Only the thin band around an actual skin is replaced.
  auto raw=[&](double t){if(m==Mat::Air)return false;
   double face=-DBL_MAX;V3 normal{};
   auto slab=[&](int cell,float origin,float dir,V3 axis){if(!dir)return;double t0=((cell+(dir<0))*double(Pitch)-origin)/dir;
    if(t0>face){face=t0;normal=axis*(dir>0?-1.f:1.f);}};
   slab(x,ray.origin.x,ray.dir.x,{1,0,0});slab(y,ray.origin.y,ray.dir.y,{0,1,0});slab(z,ray.origin.z,ray.dir.z,{0,0,1});
   hit={true,viewShell::at(ray,t),face>=0?normal:V3{},m,float(t),viewShell::center(voxel)};return true;
  };
  if(y<int(col.land)-3||y>int(col.land)+2||!impl->openBed(*this,x,z))return raw(begin);
  // A bilinear patch boundary runs through each voxel center. Subdivide at
  // both XZ center planes, so the ray-minus-height function is a quadratic
  // over each interval, even for a horizontal grazing segment with TWO roots.
  std::array<double,4> edge{begin,end};int edges=2;
  auto centerPlane=[&](int i,float o,float d){if(!d)return;double t=((i+.5)*Pitch-o)/d;if(t>begin&&t<end)edge[edges++]=t;};
  centerPlane(x,ray.origin.x,ray.dir.x);centerPlane(z,ray.origin.z,ray.dir.z);std::sort(edge.begin(),edge.begin()+edges);
  for(int k=1;k<edges;++k){double lo=edge[k-1],hi=edge[k],span=hi-lo;if(span<=0)continue;
   auto coord=[&](float origin,float dir,double t){return (origin+dir*t)*BrickEdge-.5;};double mid=(hi+lo)*.5;
   int ix=int(std::floor(coord(ray.origin.x,ray.dir.x,mid))),iz=int(std::floor(coord(ray.origin.z,ray.dir.z,mid)));
   ReliefPatch patch(*this,ix,iz);if(!patch.gentle()){if(raw(lo))return true;continue;}
   auto t=patch.entering(ray,lo,hi,true);if(!t)continue;
   double u=coord(ray.origin.x,ray.dir.x,*t)-ix,v=coord(ray.origin.z,ray.dir.z,*t)-iz;
   if(*t==lo&&m!=Mat::Air&&y!=int(col.land)-1&&ray.origin.y+lo*ray.dir.y<patch.level(u,v))return raw(lo);
   viewShell::Cell owner{x,int(col.land)-1,z};
   hit={true,viewShell::at(ray,*t),patch.normal(u,v),get(x,owner[1],z),float(*t),viewShell::center(owner)};return true;
  }
  return false;
 });return hit;
}
