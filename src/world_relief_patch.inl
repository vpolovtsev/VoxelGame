namespace {
struct ReliefPatch {
 int ix,iz;float a,b,c,d;
 template<class Height> ReliefPatch(int x,int z,Height height):ix(x),iz(z),a(height(x,z)),b(height(x+1,z)),c(height(x,z+1)),d(height(x+1,z+1)){}
 ReliefPatch(const World& w,int x,int z):ReliefPatch(x,z,[&](int i,int j){int n=w.size*BrickEdge;return float(w.landSkin[std::clamp(i,0,n-1)+n*std::clamp(j,0,n-1)]&65535u)/skinScale;}){}
 bool gentle()const{return std::min({a,b,c,d})>0&&std::max({std::abs(a-b),std::abs(c-d),std::abs(a-c),std::abs(b-d)})<.222f;}
 double level(double u,double v)const{return (a+(b-a)*u)*(1-v)+(c+(d-c)*u)*v;}
 V3 normal(double u,double v)const{return norm(V3{-float(((b-a)*(1-v)+(d-c)*v)*BrickEdge),1,-float(((c-a)*(1-u)+(d-b)*u)*BrickEdge)});}
 // The ray must stay within this single bilinear patch. In normalized
 // interval coordinates F=y-height is a quadratic; of its two roots the
 // one with derivative -sqrt(discriminant) enters solid matter. Unlike
 // endpoint-sign tests this also catches an entire lip inside the segment.
 std::optional<double> entering(Ray r,double lo,double hi,bool solidStart)const{
  double u=(r.origin.x+lo*r.dir.x)*BrickEdge-.5-ix,v=(r.origin.z+lo*r.dir.z)*BrickEdge-.5-iz,span=hi-lo;
  double C=r.origin.y+lo*r.dir.y-level(u,v);if(solidStart&&C<0)return lo;
  double du=r.dir.x*span*BrickEdge,dv=r.dir.z*span*BrickEdge,cross=a-b-c+d;
  double B=r.dir.y*span-(b-a+cross*v)*du-(c-a+cross*u)*dv,A=-cross*du*dv,t;
  if(!A){if(B>=0)return {};t=-C/B;}
  else{double disc=B*B-4*A*C;if(disc<=0)return {};double s=std::sqrt(disc);
   // Rationalize the numerator on the cancellation-prone branch.
   t=B<0?2*C/(-B+s):(-B-s)/(2*A);
  }
  if(t<0||t>1)return {};return lo+t*span;
 }
};
}
