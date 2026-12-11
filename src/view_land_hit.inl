V3 capNormal(const WorldView& scene,const ReliefPatch& l,double u,double v){
 // Shared vertex slopes, extrapolated rather than tipped into a neighboring hole.
 auto slope=[](float left,float h0,float h1,float right,double f){
  if(std::abs(left-h0)>=.222f)left=2*h0-h1;if(std::abs(right-h1)>=.222f)right=2*h1-h0;
  return 4*((1-f)*(h1-left)+f*(right-h0));
 };
 int x=l.ix,z=l.iz;double gx=(1-v)*slope(scene.height(x-1,z),l.a,l.b,scene.height(x+2,z),u)
                               +v*slope(scene.height(x-1,z+1),l.c,l.d,scene.height(x+2,z+1),u);
 double gz=(1-u)*slope(scene.height(x,z-1),l.a,l.c,scene.height(x,z+2),v)
               +u*slope(scene.height(x+1,z-1),l.b,l.d,scene.height(x+1,z+2),v);
 return norm(V3{-float(gx),1,-float(gz)});
}
Hit firstLand(const WorldView& scene,Ray ray,double first,double last){
 // Crossing a half-pitch plane can change either the containing voxel (and
 // its visibility) or the four bilinear controls. Y need not be stepped.
 constexpr int scale=BrickEdge*2;int n=scene.w.size*scale;
 const double o[]={ray.origin.x,ray.origin.z},d[]={ray.dir.x,ray.dir.z};
 int c[2],step[2];double next[2],delta[2];
 for(int i=0;i<2;++i){double q=(o[i]+first*d[i])*scale,nr=std::round(q);if(std::abs(q-nr)<1.e-10)q=nr;
  c[i]=d[i]<0?int(std::ceil(q))-1:int(std::floor(q));step[i]=d[i]<0?-1:1;
  next[i]=d[i]?((c[i]+(step[i]>0))/double(scale)-o[i])/d[i]:DBL_MAX;delta[i]=d[i]?1/(std::abs(d[i])*scale):DBL_MAX;
 }
 for(double lo=first;lo<last&&unsigned(c[0])<unsigned(n)&&unsigned(c[1])<unsigned(n);){
  double hi=std::min({next[0],next[1],last});int x=c[0]/2,z=c[1]/2;
  WorldView taps=scene;taps.survey=scene.hidden(x,z);uint32_t coat=taps.land(x,z);float h=float(coat&65535u)/skinScale;
  double y0=ray.origin.y+lo*ray.dir.y,y1=ray.origin.y+hi*ray.dir.y;
  // For a gentle patch the point is at most half a sample in each axis
  // from its containing control: .222 is a conservative total Y envelope.
  if(hi>lo&&landFabric(skinMaterial(coat))&&std::max(y0,y1)>=h-.2221&&std::min(y0,y1)<=h+.2221){
   ReliefPatch l(x-!(c[0]&1),z-!(c[1]&1),[&](int i,int j){return taps.height(i,j);});
   if(l.gentle())if(auto root=l.entering(ray,lo,hi,false);root&&*root<last){
    V3 p=at(ray,*root);int sx=cell(p.x),sz=cell(p.z);
    // Half-open border ownership at an exact crossing is not necessarily
    // that of the interval we just walked. Never borrow the opposite snapshot.
    if(unsigned(sx)<unsigned(n/2)&&unsigned(sz)<unsigned(n/2)&&scene.hidden(sx,sz)==taps.survey){
     auto word=taps.land(sx,sz);Cell src{sx,(int(word&65535u)+64)/128-1,sz};Mat m=skinMaterial(word);
     if(landFabric(m)&&taps.get(src)==m&&taps.get({sx,src[1]+1,sz})==Mat::Air&&fieldFor(taps,src,m)!=Field::Bank){
      V3 normal=capNormal(taps,l,(ray.origin.x+*root*ray.dir.x)*BrickEdge-.5-l.ix,(ray.origin.z+*root*ray.dir.z)*BrickEdge-.5-l.iz);
      return {true,p,normal,m,float(*root),center(src)};
     }
    }
   }
  }
  if(hi>=last)break;for(int i=0;i<2;++i)if(next[i]<=hi){next[i]+=delta[i];c[i]+=step[i];}lo=hi;
 }
 return {};
}
