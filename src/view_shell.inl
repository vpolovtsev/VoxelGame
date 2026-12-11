// CPU counterpart of landscape_volume.hlsli and refineLand. A stencil can
// cross the visibility boundary even when the entire cursor segment does not.
#include "world_relief_patch.inl"
namespace {
namespace viewShell {
using Cell=std::array<int,3>;
using Weights=std::array<float,3>;
V3 xyz(const std::array<float,4>& a){return {a[0],a[1],a[2]};}
Cell voxel(V3 p){return {cell(p.x),cell(p.y),cell(p.z)};}
V3 center(Cell c){return {(c[0]+.5f)*Pitch,(c[1]+.5f)*Pitch,(c[2]+.5f)*Pitch};}
Cell neighbor(Cell c,int i){return {c[0]+i%3-1,c[1]+i/3%3-1,c[2]+i/9-1};}
V3 at(Ray r,double t){return {float(r.origin.x+r.dir.x*t),float(r.origin.y+r.dir.y*t),float(r.origin.z+r.dir.z*t)};}
Weights spline(float f){return {.5f*(1-f)*(1-f),.5f+f-f*f,.5f*f*f};}
Weights splineD(float f){return {f-1,1-2*f,f};}
struct WorldView {
    const World& w;
    const std::vector<uint32_t>& frozenDir;
    const std::vector<uint32_t>& frozenSkin;
    const uint16_t* vision;
    int sectors;
    uint16_t viewerBit;
    bool survey;
    WorldView(const World& world,bool frozen,const uint16_t* mask,uint16_t bit):w(world),
        frozenDir(w.surveyDirectory.empty()?w.directory:w.surveyDirectory),
        frozenSkin(w.surveySkin.empty()?w.landSkin:w.surveySkin),vision(mask),
        sectors((w.size+2)/3),viewerBit(bit),survey(frozen){}
    bool hidden(int x,int z)const {
        if(survey||!vision)return survey;
        constexpr int finePerSector=3*BrickEdge;
        int sx=std::clamp(x/finePerSector,0,sectors-1),sz=std::clamp(z/finePerSector,0,sectors-1);
        return (vision[sx+sectors*sz]&viewerBit)==0;
    }
    Mat get(Cell c,bool forceSurvey=false)const {
        int width=w.size*8;
        if(unsigned(c[0])>=unsigned(width)||unsigned(c[1])>=ceiling||unsigned(c[2])>=unsigned(width))return Mat::Air;
        const auto& dir=forceSurvey||hidden(c[0],c[2])?frozenDir:w.directory;
        uint32_t d=dir[(c[0]>>3)+w.size*((c[2]>>3)+w.size*(c[1]>>3))];
        return d&Mixed?Mat(w.bricks[d&~Mixed].v[local(c[0],c[1],c[2])]):Mat(d);
    }
    // Same material does not imply same authored volume: a loose refill must
    // not revive the analytic frame of a demolished wall. Cutoffs and material
    // must come from the same snapshot, including across a visibility seam.
    bool survives(Cell c,uint32_t birth,bool forceSurvey=false)const {
        uint32_t lost=w.shellCutoff(c[0],c[1],c[2],forceSurvey||hidden(c[0],c[2]));
        return !lost||birth>lost;
    }
    uint32_t land(int x,int z)const {
        int width=w.size*8;x=std::clamp(x,0,width-1);z=std::clamp(z,0,width-1);
        return (hidden(x,z)?frozenSkin:w.landSkin)[x+width*z];
    }
    float height(int x,int z)const {return (land(x,z)&65535u)/1024.f;}
    // Links are newest first, so coplanar paint agrees with the final stamp.
    template<class Visit> void frames(Cell brick,Visit visit)const {
        if(w.shellHeads.empty())return;
        uint32_t link=w.shellHeads[brick[0]+w.size*(brick[2]+w.size*brick[1])];
        bool staticOnly=hidden(brick[0]*8,brick[2]*8);
        while(link){const auto& pair=w.shellLinks[link-1];link=pair[1];const auto& s=w.shellShapes[pair[0]];
            if((!staticOnly||s.axisYSurvey[3]!=0)&&visit(s))break;
        }
    }
};

// Half-open cells, simultaneous advances at edges/corners. The grid walk uses
// doubles so long rays and tiny nearly-parallel segments do not accumulate drift.
bool clipWorld(Ray r,int size,double& first,double& last){
    const double o[]={r.origin.x,r.origin.y,r.origin.z},d[]={r.dir.x,r.dir.y,r.dir.z};
    const int bounds[]={size,WorldHeight,size};
    for(int i=0;i<3;++i){
        if(!d[i]){if(o[i]<0||o[i]>=bounds[i])return false;continue;}
        double a=-o[i]/d[i],b=(bounds[i]-o[i])/d[i];if(a>b)std::swap(a,b);
        first=std::max(first,a);last=std::min(last,b);
    }
    return first<last;
}
template<class Visit> void grid(Ray r,double lo,double hi,int scale,int size,Visit visit){
    double o[]={r.origin.x*scale,r.origin.y*scale,r.origin.z*scale};
    double v[]={r.dir.x*double(scale),r.dir.y*double(scale),r.dir.z*double(scale)};
    Cell c{},step{},bounds{size*scale,WorldHeight*scale,size*scale};double next[3],delta[3];
    for(int a=0;a<3;++a){
        double q=o[a]+v[a]*lo,integer=std::round(q);if(std::abs(q-integer)<1.e-10)q=integer;
        c[a]=v[a]<0?int(std::ceil(q))-1:int(std::floor(q));step[a]=v[a]<0?-1:1;
        next[a]=v[a]?(c[a]+(v[a]>0)-o[a])/v[a]:DBL_MAX;
        delta[a]=v[a]?1./std::abs(v[a]):DBL_MAX;
    }
    while(lo<hi && unsigned(c[0])<unsigned(bounds[0])&&unsigned(c[1])<unsigned(bounds[1])&&unsigned(c[2])<unsigned(bounds[2])){
        double edge=std::min({next[0],next[1],next[2]}),end=std::min(edge,hi);
        if(end>lo && visit(c,lo,end))return;
        if(edge>=hi)return;
        for(int a=0;a<3;++a)if(next[a]<=edge){c[a]+=step[a];next[a]+=delta[a];}
        lo=edge;
    }
}
struct Interval {double lo=-DBL_MAX,hi=DBL_MAX;V3 face{};};
// Intersect n·local <= bound. For a ray starting in the primitive the lower
// bound remains the actual entry, not the entry to the current spatial bin.
bool plane(Interval& h,double o,double d,double bound,V3 normal){
    if(d==0)return o<=bound;
    double t=(bound-o)/d;
    if(d<0){if(t>h.lo){h.lo=t;h.face=normal;}}else h.hi=std::min(h.hi,t);
    return h.lo<=h.hi;
}
bool quadratic(double a,double b,double c,double& lo,double& hi){
    // a*t*t + 2*b*t + c <= 0
    if(a==0){lo=-DBL_MAX;hi=DBL_MAX;return c<=0;}
    double s=b*b-a*c;if(s<0)return false;
    double q=-b-std::copysign(std::sqrt(s),b);
    if(q==0){lo=hi=0;return true;}
    lo=q/a;hi=c/q;if(lo>hi)std::swap(lo,hi);return true;
}
double product(V3 a,V3 b){return double(a.x)*b.x+double(a.y)*b.y+double(a.z)*b.z;}
struct FrameShape {
    int kind;Mat mat;V3 c,x,y,z; // x/y/z are dual basis covectors for affine shapes
    float radius2=0,half2=0;V3 box{1,1,1};
    explicit FrameShape(const ShellShape& s):kind(int(s.centerKind[3])),mat(Mat(int(s.axisXMat[3]))),
        c(xyz(s.centerKind)),x(xyz(s.axisXMat)),y(xyz(s.axisYSurvey)),z(xyz(s.axisZ)){
        if(kind==2){radius2=dot(x,x);half2=dot(y,y);return;}
        if(kind==5)box=s.boxExtent();
        V3 a=cross(y,z),b=cross(z,x),d=cross(x,y);float det=dot(x,a);
        if(!det){kind=-1;return;}float k=1/det;x=a*k;y=b*k;z=d*k;
    }
    V3 localPoint(V3 p)const {return {dot(x,p),dot(y,p),dot(z,p)};}
    V3 radial(V3 d)const {return half2?d-y*std::clamp(dot(d,y)/half2,-1.f,1.f):d;}
    bool inside(V3 world,bool surfaceRoot=false)const {
        V3 d=world-c;if(kind==2){V3 v=radial(d);return dot(v,v)<=radius2+1.e-8f;}
        V3 p=localPoint(d);if(kind==1)return dot(p,p)<=1.000002f;
        if(kind==4){
            if(p.y*p.y+p.z*p.z>1.000002f)return false;
            return surfaceRoot?std::abs(p.x)<=1.000002f:(p.x>=-1.000002f&&p.x<1&&p.y<1&&p.z<1);
        }
        if(kind==5&&surfaceRoot)return std::abs(p.x)<=box.x+.000002f && std::abs(p.y)<=box.y+.000002f && std::abs(p.z)<=box.z+.000002f;
        return kind>=0&&p.x>=-1.000002f&&p.x<1&&p.y>=-1.000002f&&p.y<1&&p.z>=-1.000002f&&p.z<1&&(kind!=3||p.x+p.z<=.000002f);
    }
    bool interval(Ray r,Interval& h)const {
        V3 d=r.dir,o=r.origin-c;
        if(kind==2){
            // Union of the segment's bounded cylinder and its two spheres.
            // This also covers an end-on ray and a zero-length capsule.
            double lo=DBL_MAX,hi=-DBL_MAX,a=product(d,d),t0,t1;
            auto sphere=[&](V3 q){if(quadratic(a,product(q,d),product(q,q)-radius2,t0,t1)){
                lo=std::min(lo,t0);hi=std::max(hi,t1);}};
            sphere(o-y);
            if(half2){
                sphere(o+y);
                double axial=product(o,y)/half2,speed=product(d,y)/half2;
                V3 perp=o-y*float(axial),trans=d-y*float(speed);Interval body;
                if(plane(body,axial,speed,1,{})&&plane(body,-axial,-speed,1,{})&&
                   quadratic(product(trans,trans),product(perp,trans),product(perp,perp)-radius2,t0,t1)){
                    t0=std::max(t0,body.lo);t1=std::min(t1,body.hi);
                    if(t0<=t1){lo=std::min(lo,t0);hi=std::max(hi,t1);}
                }
            }
            h.lo=lo;h.hi=hi;return lo<=hi;
        }
        if(kind<0)return false;
        V3 p=localPoint(o),v=localPoint(d);
        if(kind==1)return quadratic(product(v,v),product(p,v),product(p,p)-1,h.lo,h.hi);
        if(kind==4){
            // Intersection of the elliptical barrel with two flat end planes.
            if(!quadratic(double(v.y)*v.y+double(v.z)*v.z,double(p.y)*v.y+double(p.z)*v.z,
                          double(p.y)*p.y+double(p.z)*p.z-1,h.lo,h.hi))return false;
            return plane(h,p.x,v.x,1,x)&&plane(h,-p.x,-v.x,1,x*(-1));
        }
        return plane(h,p.x,v.x,box.x,x)&&plane(h,-p.x,-v.x,box.x,x*(-1))&&
               plane(h,p.y,v.y,box.y,y)&&plane(h,-p.y,-v.y,box.y,y*(-1))&&
               plane(h,p.z,v.z,box.z,z)&&plane(h,-p.z,-v.z,box.z,z*(-1))&&
               (kind!=3||plane(h,p.x+p.z,v.x+v.z,0,x+z));
    }
    V3 normal(V3 p,Interval h)const {
        if(kind==2)return norm(radial(p-c));
        if(kind==1){V3 q=localPoint(p-c);return norm(x*q.x+y*q.y+z*q.z);}
        if(kind==4 && dot(h.face,h.face)==0){V3 q=localPoint(p-c);return norm(y*q.y+z*q.z);}
        return norm(h.face);
    }
};
// Continuous survival fraction on the original hull. Do not simply search for
// any matching neighbor: it could seal an erased one-cell slit in a wall.
bool support(const WorldView& scene,const FrameShape& shape,const ShellShape& data,V3 p,Cell& source){
    Cell c=voxel(p);auto X=spline(sat(p.x*8-c[0])),Y=spline(sat(p.y*8-c[1])),Z=spline(sat(p.z*8-c[2]));
    bool neutral=data.axisYSurvey[3]!=0;uint32_t birth=World::shellBirth(data);
    bool staticOnly=scene.hidden(c[0],c[2]);if(staticOnly&&!neutral)return false;
    float expected=0,retained=0,nearest=FLT_MAX;
    for(int i=0;i<27;++i){Cell tap=neighbor(c,i);V3 q=center(tap);
        if(!shape.inside(q))continue;
        float weight=X[i%3]*Y[i/3%3]*Z[i/9];expected+=weight;
        if(weight>0&&(neutral||!scene.hidden(tap[0],tap[2]))&&scene.get(tap,staticOnly)==shape.mat&&scene.survives(tap,birth,staticOnly)){
            retained+=weight;float distance=dot(q-p,q-p);
            if(distance<nearest){nearest=distance;source=tap;}}
    }
    return expected>.000001f&&retained>=.5f*expected;
}
Hit exactSurfaces(const WorldView& scene,Ray ray,double first,double last){
    Hit best;if(scene.w.shellShapes.empty())return best;
    grid(ray,first,last,1,scene.w.size,[&](Cell brick,double begin,double end){
        // Rebase before the local-space solve, especially for thin sloping
        // panels and small ellipsoids under a distant orthographic camera.
        Ray localRay{at(ray,begin),ray.dir};
        scene.frames(brick,[&](const ShellShape& data){
            FrameShape shape(data);Interval range;if(!shape.interval(localRay,range)||range.hi<0)return false;
            if(range.lo<-.000025)return false;
            double t=begin+std::max(0.,range.lo);if(t>=end||(best.hit&&t+.000025>=best.distance))return false;
            V3 p=at(ray,t);Cell source;if(!support(scene,shape,data,p,source))return false;
            V3 n=shape.normal(p,range);if(dot(n,n)==0)n=ray.dir*(-1);
            best={true,p,n,shape.mat,float(t),center(source)};return false;
        });return best.hit;
    });return best;
}

bool landFabric(Mat m){int a=int(m);return (a>=1&&a<=7)||a==9||(a>=14&&a<=17)||(a>=19&&a<=22)||m==Mat::Aggregate;}
bool soilID(Mat m){int a=int(m);return (a>=1&&a<=7)||a==9||a==16||a==17||m==Mat::Aggregate;}
bool rigidID(Mat m){int a=int(m);return a==2||(a>=7&&a<=10)||a==12||a==13||(a>=16&&a<=int(Mat::Aggregate));}
enum class Field { None,Rigid,Bank };
Field fieldFor(const WorldView& scene,Cell c,Mat m){
    if(!soilID(m)&&!rigidID(m))return Field::None;
    float y=(c[1]+.5f)*Pitch;int x=c[0],z=c[2];float h=scene.height(x,z);
    if(soilID(m)&&y<=h+.08f && (y<h-.177f || std::abs(scene.height(x-1,z)-h)>.205f ||
       std::abs(scene.height(x+1,z)-h)>.205f || std::abs(scene.height(x,z-1)-h)>.205f || std::abs(scene.height(x,z+1)-h)>.205f))return Field::Bank;
    if(!rigidID(m) || (landFabric(m)&&y<h+.001f))return Field::None;
    return Field::Rigid;
}
#include "view_land_hit.inl"
bool cap(const WorldView& segment,Ray ray,Hit& h){
    if(!landFabric(h.material)||h.normal.y<0)return false;
    Cell owner=voxel(h.cellCenter);WorldView scene=segment;scene.survey=scene.hidden(owner[0],owner[2]);
    uint32_t col=scene.land(owner[0],owner[2]);
    if(skinMaterial(col)!=h.material||std::abs((owner[1]+1)*Pitch-(col&65535u)/1024.f)>.063f)return false;
    double t=h.distance;
    for(int i=0;i<4;++i){
        V3 p=at(ray,t);auto u=p.x*8-.5f,v=p.z*8-.5f;int x=fi(u),z=fi(v);u-=x;v-=z;
        ReliefPatch patch(x,z,[&](int i,int j){return scene.height(i,j);});if(!patch.gentle())return false;
        float a=patch.a,b=patch.b,c=patch.c,d=patch.d;
        float gx=8*((1-v)*(b-a)+v*(d-c)),gz=8*((1-u)*(c-a)+u*(d-b));
        float residual=p.y-((1-u)*a+u*b)*(1-v)-((1-u)*c+u*d)*v;
        float denom=ray.dir.y-ray.dir.x*gx-ray.dir.z*gz;if(denom>=-.055f)return false;
        if(std::abs(residual)<.0015f){
            if(!scene.survey&&scene.hidden(cell(p.x),cell(p.z)))return false;
            if(std::abs(p.y-h.point.y)>.008f){
                float support=scene.height(cell(p.x),cell(p.z));Cell probe=voxel({p.x,p.y+.078f,p.z});
                if(p.y+.078f>=std::floor(support*8+.5f)*Pitch&&scene.get(probe)!=Mat::Air)return false;
            }
            Cell src=voxel(p);uint32_t coat=scene.land(src[0],src[2]);
            src[1]=int(std::floor((coat&65535u)/128.f+.5f))-1;
            Mat coatMat=skinMaterial(coat);
            if(coatMat!=Mat::Air&&scene.get(src)==coatMat){h.material=coatMat;h.cellCenter=center(src);}
            h.distance=float(t);h.point=p;h.normal=capNormal(scene,patch,u,v);return true;
        }
        t-=residual/denom;V3 q=at(ray,t);if(std::abs(t-h.distance)>.25||q.x<0||q.z<0||q.x>=scene.w.size||q.z>=scene.w.size)return false;
    }return false;
}

// The fallback is a boundary of the current matter field, never an intact
// stamp's voxel silhouette. Test missing controls only for the winning source.
enum class Control { Loose,Intact,Cut };
Control control(const WorldView& scene,Cell src,Mat m,const V3* root=nullptr){
    bool authored=false,cut=false;V3 q=center(src);
    scene.frames({src[0]>>3,src[1]>>3,src[2]>>3},[&](const ShellShape& data){
        if(int(data.axisXMat[3])!=int(m))return false;
        FrameShape shape(data);uint32_t birth=World::shellBirth(data);
        if(!shape.inside(q)||!scene.survives(src,birth))return false;authored=true;
        if(!root||shape.inside(*root,true))for(int i=0;i<27;++i){Cell a=neighbor(src,i);
            if(shape.inside(center(a))&&(scene.get(a)!=m||!scene.survives(a,birth))){cut=true;return true;}}
        return false;
    });return cut?Control::Cut:authored?Control::Intact:Control::Loose;
}
double cellExit(Ray ray,Cell c){
    const double o[]={ray.origin.x,ray.origin.y,ray.origin.z},v[]={ray.dir.x,ray.dir.y,ray.dir.z};
    double end=DBL_MAX;
    for(int a=0;a<3;++a)if(v[a])end=std::min(end,((c[a]+(v[a]>0))*Pitch-o[a])/v[a]);
    return end;
}
struct Patch {
    uint32_t bits=0;Cell cell;
    Patch(const WorldView& scene,Field type,Cell c,Mat authored):cell(c){
        for(int i=0;i<27;++i){Cell a=neighbor(c,i);Mat m=scene.get(a);
            bool filled=type==Field::Bank?soilID(m)&&(a[1]+.5f)*Pitch<=scene.height(a[0],a[2])+.08f
                                         :rigidID(m)||(authored!=Mat::Air&&m==authored);
            if(filled)bits|=1u<<i;
        }
    }
    float sample(V3 p,V3* gradient=nullptr)const {
        float u=sat(p.x*8-cell[0]),v=sat(p.y*8-cell[1]),w=sat(p.z*8-cell[2]);
        auto X=spline(u),Y=spline(v),Z=spline(w);Weights DX{},DY{},DZ{};
        if(gradient){DX=splineD(u);DY=splineD(v);DZ=splineD(w);}
        float sum=0;V3 g{};
        for(int z=0;z<3;++z)for(int y=0;y<3;++y){uint32_t row=(bits>>(9*z+3*y))&7u;
            float sx=0,dx=0;for(int x=0;x<3;++x)if(row&(1u<<x)){sx+=X[x];if(gradient)dx+=DX[x];}
            sum+=sx*Y[y]*Z[z];if(gradient){g.x+=dx*Y[y]*Z[z];g.y+=sx*DY[y]*Z[z];g.z+=sx*Y[y]*DZ[z];}
        }
        if(gradient)*gradient=g;return sum;
    }
    Hit hit(const WorldView& scene,Ray ray,double first,double last,V3 face)const {
        constexpr float iso=.385f;if(!bits)return {};
        double lo=first;float value=sample(at(ray,lo));
        for(int j=1;j<=3;++j){double end=first+(last-first)*j/3,hi=end;float next=sample(at(ray,hi));
            if(next>=iso||value>=iso){
                if(value<iso){for(int k=0;k<4;++k){double mid=(lo+hi)*.5;if(sample(at(ray,mid))>=iso)hi=mid;else lo=mid;}}
                else hi=lo;
                V3 p=at(ray,hi),g;sample(p,&g);V3 n=dot(g,g)>.00001f?norm(g)*(-1):face;
                V3 aim=p-n*(.31f*Pitch);float best=FLT_MAX;Cell src{};
                for(int i=0;i<27;++i)if(bits&(1u<<i)){Cell c=neighbor(cell,i);V3 delta=center(c)-aim;
                    float d=dot(delta,delta);if(d<best){best=d;src=c;}}
                Mat m=scene.get(src);if(control(scene,src,m,&p)!=Control::Intact)return {true,p,n,m,float(hi),center(src)};
            }
            lo=end;value=next;
        }return {};
    }
};
} // namespace viewShell

template<class Raw> Hit presentationHit(const World& w,Ray ray,float limit,bool surveyed,Raw&& raw,
                                         const uint16_t* vision=nullptr,uint16_t viewerBit=0){
    using namespace viewShell;
    double first=0,last=limit;float length=len(ray.dir);
    if(!w.size||!(length>1.e-8f)||!(limit>0))return {};
    ray.dir=ray.dir*(1/length);if(!clipWorld(ray,w.size,first,last))return {};
    WorldView scene(w,surveyed,vision,viewerBit);Hit best=exactSurfaces(scene,ray,first,last);
    double stop=best.hit?std::min(last,double(best.distance)):last;
    auto withLand=[&](Hit old,double axialDistance){
        Hit earlier=firstLand(scene,ray,first,std::min(last,axialDistance));return earlier.hit?earlier:old;
    };
    // The voxel marcher remains the sparse broad phase for foliage, land and
    // fractures. A rejected axial hit consumes only its bounded neighborhood.
    // Standalone voxels never become invisible analytic proxy boxes.
    double cursor=first;
    while(cursor<stop){
        auto physical=[&](double start,double end){
            Hit h=raw(Ray{at(ray,start),ray.dir},float(end-start));
            if(h.hit)h.distance+=float(start);return h;
        };
        Hit rigid=physical(cursor,stop);if(!rigid.hit)break;
        Cell owner=voxel(rigid.cellCenter);
        Control state=rigid.material==Mat::Leaf?Control::Loose:control(scene,owner,rigid.material);
        if(state==Control::Intact){
            // Do not march the spline at every stair tread of an uncut wall.
            cursor=std::max(double(rigid.distance),cellExit(ray,owner))+.00012;continue;
        }
        Mat authored=state==Control::Cut?rigid.material:Mat::Air;
        Field mode=state==Control::Cut?Field::Rigid:fieldFor(scene,owner,rigid.material);
        if(mode==Field::None){double axial=rigid.distance;cap(scene,ray,rigid);if(rigid.distance>=first&&rigid.distance<stop)return withLand(rigid,axial);break;}
        double start=std::max(cursor,double(rigid.distance)-.082),end=std::min(stop,double(rigid.distance)+.26),axial=DBL_MAX;Hit picked;
        grid(ray,start,end,8,w.size,[&](Cell c,double begin,double finish){
            if(begin>=rigid.distance-.0001){
                Mat m=scene.get(c);if(m!=Mat::Air && !(mode==Field::Bank&&soilID(m)) &&
                    fieldFor(scene,c,m)==Field::None && (m==Mat::Leaf||control(scene,c,m)==Control::Loose)){
                    Hit other=physical(begin,finish);
                    if(other.hit&&voxel(other.cellCenter)==c){
                        double original=other.distance;cap(scene,ray,other);if(other.distance>=first && other.distance<stop){picked=other;axial=original;return true;}
                    }
                }
            }
            picked=Patch(scene,mode,c,authored).hit(scene,ray,begin,finish,rigid.normal);return picked.hit;
        });
        if(picked.hit&&picked.distance<stop)return withLand(picked,axial==DBL_MAX?picked.distance:axial);
        cursor=end;
    }
    return withLand(best,stop);
}
} // anonymous namespace
