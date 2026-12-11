#include "../src/front.hpp"
#include <ostream>

namespace vf {
namespace {
constexpr int Side=92;
constexpr uint32_t Sky=0xffffffffu;
struct Image {
    std::vector<uint32_t> color=std::vector<uint32_t>(Side*Side,Sky);
    std::vector<float> depth=std::vector<float>(Side*Side,-1.e5f);
    int area() const {return int(color.size()-std::count(color.begin(),color.end(),Sky));}
};
struct Atlas {
    std::vector<MeshVertex> v; std::vector<uint32_t> i; std::vector<MeshRange> r;
    std::vector<std::pair<uint32_t,uint32_t>> bounds;
    uint32_t edge=0,sourceEdge=0;std::vector<uint8_t> paint,source;
    Atlas(){unitMeshAtlas(v,i,r);unitMaterialTiles(edge,paint);unitMeshMaterials(sourceEdge,source);}
    bool valid() {
        if(r.empty() || !edge || paint.size()!=size_t(edge)*edge*4*16) return false;
        if(!sourceEdge || source.empty() || source.size()%(size_t(sourceEdge)*sourceEdge*4))return false;
        for(const auto& a:v) {
            if(!(std::abs(a.pos.x)<=1.0001f && std::abs(a.pos.y)<=1.0001f && std::abs(a.pos.z)<=1.0001f &&
                 std::abs(dot(a.normal,a.normal)-1)<.015f && a.ao>0 && a.ao<=1 && std::isfinite(a.u) && std::isfinite(a.v))) return false;
        }
        for(auto range:r) {
            if(!range.count || range.count%3 || size_t(range.first)+range.count>i.size()) return false;
            if(range.importTile>source.size()/(size_t(sourceEdge)*sourceEdge*4))return false;
            auto start=i.begin()+range.first; auto ends=std::minmax_element(start,start+range.count);
            if(*ends.second>=v.size()) return false;
            bounds.emplace_back(*ends.first,*ends.second);
            for(uint32_t k=range.first;k<range.first+range.count;k+=3) {
                auto &a=v[i[k]],&b=v[i[k+1]],&c=v[i[k+2]];
                V3 n=cross(b.pos-a.pos,c.pos-a.pos);
                if(dot(n,a.normal+b.normal+c.normal)<=0) return false;
            }
        }
        return true;
    }
};
struct ScreenPoint {float x,y,z,u,v;};
float edge(ScreenPoint a,ScreenPoint b,float x,float y){return (b.x-a.x)*(y-a.y)-(b.y-a.y)*(x-a.x);}

// Orthographic front-face triangle raster with a real depth buffer. A buried
// window, backwards fin, blank material or hidden upgrade cannot pass simply
// by adding another box to an instance list.
Image render(const Atlas& atlas,const std::vector<Part>& parts,const Unit& anchor,float yaw=.64f,float el=.78f,float span=3.1f,bool paint=true) {
    Camera cam; cam.yaw=yaw; cam.elevation=el;
    V3 center{anchor.pos.x,anchor.y+.43f,anchor.pos.z},right=cam.right(),up=cam.up(),back=cam.back();
    float px=Side/span;
    Image image; std::vector<ScreenPoint> points;
    for(auto& b:parts) {
        if(b.mesh>=atlas.r.size()) continue;
        float sy=std::sin(b.yaw),cy=std::cos(b.yaw),cp=std::cos(b.pitch),sp=std::sin(b.pitch),cr=std::cos(b.roll),sr=std::sin(b.roll);
        V3 x=V3{cy*cr+sy*sp*sr,cp*sr,-sy*cr+cy*sp*sr}*b.half.x;
        V3 y=V3{-cy*sr+sy*sp*cr,cp*cr,sy*sr+cy*sp*cr}*b.half.y;
        V3 z=V3{sy*cp,-sp,cy*cp}*b.half.z;
        V3 base=b.center-center;
        const auto [first,last]=atlas.bounds[b.mesh]; points.resize(last-first+1);
        for(uint32_t j=first;j<=last;++j) {
            V3 v=atlas.v[j].pos,p=base+x*v.x+y*v.y+z*v.z;
            points[j-first]={Side*.5f+dot(right,p)*px,Side*.5f-dot(up,p)*px,dot(back,p),atlas.v[j].u,atlas.v[j].v};
        }
        MeshRange range=atlas.r[b.mesh];
        std::array<float,3> sourceTint{};
        if(range.importTile){
            auto lin=[](float x){return x<=.04045f?x/12.92f:std::pow((x+.055f)/1.055f,2.4f);};
            for(int k=0;k<3;++k)sourceTint[k]=.55f+.45f*std::clamp(lin(((b.color>>(16-k*8))&255)/255.f)/lin(.55f),.30f,2.f);
        }
        for(uint32_t j=range.first;j<range.first+range.count;j+=3) {
            ScreenPoint a=points[atlas.i[j]-first],c=points[atlas.i[j+1]-first],d=points[atlas.i[j+2]-first];
            float area=edge(a,c,d.x,d.y); if(area>=-1.e-6f) continue;
            int left=std::max(0,int(std::floor(std::min({a.x,c.x,d.x}))));
            int rightEdge=std::min(Side-1,int(std::floor(std::max({a.x,c.x,d.x}))));
            int top=std::max(0,int(std::floor(std::min({a.y,c.y,d.y}))));
            int bottom=std::min(Side-1,int(std::floor(std::max({a.y,c.y,d.y}))));
            float inv=1/area;
            for(int v=top;v<=bottom;++v) for(int u=left;u<=rightEdge;++u) {
                float l=edge(c,d,u+.5f,v+.5f)*inv,m=edge(d,a,u+.5f,v+.5f)*inv,n=1-l-m;
                if(l<0 || m<0 || n<0) continue;
                float dist=l*a.z+m*c.z+n*d.z; int p=v*Side+u;
                if(dist<image.depth[p]) continue;
                uint32_t ink=b.color;
                if(paint && range.importTile){
                    auto ix=[&](float t){return std::min(atlas.sourceEdge-1,uint32_t(sat(t)*atlas.sourceEdge));};
                    uint32_t x=ix(l*a.u+m*c.u+n*d.u),y=ix(l*a.v+m*c.v+n*d.v);
                    const uint8_t* texel=atlas.source.data()+((size_t(range.importTile-1)*atlas.sourceEdge+y)*atlas.sourceEdge+x)*4;
                    // The game samples an sRGB texture in linear light. Apply
                    // the same linear tint, encoded back to display-space RGB.
                    ink=0;
                    for(int k=0;k<3;++k){
                        float t=texel[k]/255.f;
                        float radiance=(t<=.04045f?t/12.92f:std::pow((t+.055f)/1.055f,2.4f))*sourceTint[k];
                        t=radiance<=.0031308f?radiance*12.92f:1.055f*std::pow(radiance,1.f/2.4f)-.055f;
                        ink=(ink<<8)|uint32_t(255.f*sat(t)+.5f);
                    }
                }else if(paint && b.tile && b.tile<=16){
                    auto index=[&](float t){return std::min(atlas.edge-1,uint32_t(sat(t)*atlas.edge));};
                    uint32_t x=index(l*a.u+m*c.u+n*d.u),y=index(l*a.v+m*c.v+n*d.v);
                    size_t offset=((size_t(b.tile-1)*atlas.edge+y)*atlas.edge+x)*4;
                    uint32_t r=std::min(255u,((ink>>16)&255)*atlas.paint[offset]/171u);
                    uint32_t g=std::min(255u,((ink>>8)&255)*atlas.paint[offset+1]/171u);
                    uint32_t v=std::min(255u,(ink&255)*atlas.paint[offset+2]/171u);ink=(r<<16)|(g<<8)|v;
                }
                image.depth[p]=dist; image.color[p]=ink|(uint32_t(b.finish)<<24);
            }
        }
    }
    return image;
}
int difference(const Image& a,const Image& b,float relief) {
    int n=0;
    for(size_t i=0;i<a.color.size();++i) {
        if((a.color[i]==Sky)!=(b.color[i]==Sky)) ++n;
        else if(a.color[i]!=Sky && std::abs(a.depth[i]-b.depth[i])>relief) ++n;
    }
    return n;
}
int separation(uint32_t a,uint32_t b) {
    int x=int((a>>16)&255)-int((b>>16)&255),y=int((a>>8)&255)-int((b>>8)&255),z=int(a&255)-int(b&255);
    return x*x+y*y+z*z;
}
int colored(const Image& image,Finish f) {
    return int(std::count_if(image.color.begin(),image.color.end(),[=](uint32_t c){return c!=Sky && c>>24==uint32_t(f);}));
}
int slice(const Image& image,int k,bool column) {
    int sum=0;for(int i=0;i<Side;++i) sum+=image.color[column?i*Side+k:k*Side+i]!=Sky;return sum;
}
int top(const Image& image){for(int j=0;j<Side;++j) if(slice(image,j,false)) return j;return Side;}
} // namespace

bool testModels(std::ostream& out) {
    auto fail=[&](const char* what,int which){out<<"Unit presentation: "<<what<<" (case "<<which<<")\n";return false;};
    Atlas atlas; if(!atlas.valid()) return fail("invalid normalized surface, vertex normal or winding",0);
    uint32_t mark=teamColor(0,0,0);
    auto mesh=[&](const Unit& u,Faction f,float time) {std::vector<Part> a;unitParts(u,f,mark,time,a);return a;};
    auto card=[&](const Unit& u,Faction f,float yaw,float el,float span,float t=.24f) {return render(atlas,mesh(u,f,t),u,yaw,el,span);};
    constexpr Faction blue=Faction::NATO;
    for(int i=0;i<10;++i) {
        auto ally=teamColor(i,1,1), enemy=teamColor(i,i+1,0);
        if(separation(ally,enemy)<60*60) return fail("allegiance colors too similar",i);
        for(int j=0;j<i;++j) if(separation(enemy,teamColor(j,j+1,0))<35*35 || (i<5 && separation(ally,teamColor(j,1,1))<35*35))
            return fail("owner markings ambiguous",i);
    }
    std::vector<Image> roles;
    for(int i=0;i<int(Kind::Count);++i) {
        Unit u;u.kind=Kind(i);u.members=u.kind==Kind::AntiTank?3:5;u.turret=.32f;
        auto parts=mesh(u,blue,.24f); auto a=render(atlas,parts,u);
        if(!a.area()) return fail("nothing visible",i);
        if(colored(a,Finish::Marking)*8>a.area()) return fail("identification swamps vehicle finish",i);
        auto otherMarks=[&](const Image& base,float yaw,float el,float span){
            std::vector<Part> enemy;unitParts(u,blue,teamColor(1,1,0),.24f,enemy);
            auto changed=render(atlas,enemy,u,yaw,el,span);
            for(size_t j=0;j<base.color.size();++j)if(base.color[j]>>24==uint32_t(Finish::Marking) &&
                separation(base.color[j],changed.color[j])>40*40)return true;
            return false;
        };
        if(!otherMarks(a,.64f,.78f,3.1f) && !otherMarks(card(u,blue,.91f,1.17f,1.34f),.91f,1.17f,1.34f))
            return fail("team dye hidden on unit",i);
        for(const auto& b:roles) if(difference(a,b,100.f)*18<std::max(a.area(),b.area())) return fail("indistinct class silhouette",i);
        roles.push_back(a);
        Unit b=u;b.pos={17.25f,30.125f};b.y=11.375f;b.yaw+=Pi*.5f;b.turret+=Pi*.5f;
        b.secondaryYaw+=Pi*.5f;
        unitParts(b,blue,mark,.24f,parts);
        if(difference(a,render(atlas,parts,b,.64f+Pi*.5f),.004f)>2+a.area()/80) return fail("rotated or translated mesh misplaced",i);
        if(difference(a,render(atlas,parts,u),.004f)>0) return fail("second unit erased the first",i);
    }
    // A flat-roof marker can disappear entirely on a curved proxy from
    // another faction. At a close field-camera density, require multiple
    // pixels to carry the owner's colour over more than one camera quarter.
    for(int i=int(Kind::Tank);i<int(Kind::Count);++i)for(int f=0;f<int(Faction::Count);++f){
        Unit u;u.kind=Kind(i);auto own=mesh(u,Faction(f),.24f);std::vector<Part> rival;
        unitParts(u,Faction(f),teamColor(1,1,0),.24f,rival);
        int views=0;
        for(float yaw:{.64f,2.21f,3.78f,5.35f}){
            auto a=render(atlas,own,u,yaw,.78f,1.95f),b=render(atlas,rival,u,yaw,.78f,1.95f);
            int dye=0;for(size_t j=0;j<a.color.size();++j)if(a.color[j]>>24==uint32_t(Finish::Marking)&&separation(a.color[j],b.color[j])>40*40)++dye;
            if(dye*8>a.area())return fail("owner dye covers donor paint",i*4+f);
            views+=dye>=2;if(views>=2)break;
        }
        if(views<2)return fail("owner dye not legible from multiple quarters",i*4+f);
    }
    // Different factions can legitimately field the same disclosed class
    // proxy. Inspect each *visible* donor surface rather than manufacturing a
    // canard, a second tail or a glass overlay just to distinguish two kits.
    for(int i=0;i<int(Faction::Count);++i)for(Kind k:{Kind::Tank,Kind::Artillery,Kind::Plane,Kind::Heli,Kind::Jammer}){
        Unit u;u.kind=k;auto all=mesh(u,Faction(i),.24f);
        auto skin=render(atlas,all,u,.61f,.72f,3.3f);
        std::vector<Part> donor,other;
        for(auto& p:all)(atlas.r[p.mesh].importTile?donor:other).push_back(p);
        auto body=render(atlas,donor,u,.61f,.72f,3.3f),extras=render(atlas,other,u,.61f,.72f,3.3f);
        if(body.area()<60||body.area()<skin.area()*.90f||extras.area()>skin.area()*.20f)
            return fail("field silhouette not made by the licensed source",int(k)*4+i);
        if(difference(body,skin,.018f)>skin.area()/8)return fail("another assembly occluded fitted donor",int(k)*4+i);
    }
    // A dark donor can have no paint lighter than the neutral instance dye.
    // Require real visible colour variation, not a particular weathering preset.
    for(Kind k:{Kind::Plane,Kind::Tank}){
        Unit u;u.kind=k;auto parts=mesh(u,blue,.24f);
        auto skin=render(atlas,parts,u,.40f,1.03f,2.51f);
        auto plain=render(atlas,parts,u,.40f,1.03f,2.51f,false);
        int repainted=0;float n=0,mean[3]{},variance[3]{};
        for(size_t j=0;j<skin.color.size();++j){
            auto x=skin.color[j],y=plain.color[j];if(x==Sky || y==Sky)continue;
            if(x>>24==uint32_t(Finish::Marking))continue;
            repainted+=separation(x,y)>18*18;++n;
            for(int i=0;i<3;++i){float v=float((x>>(8*i))&255),delta=v-mean[i];mean[i]+=delta/n;variance[i]+=delta*(v-mean[i]);}
        }
        if(repainted<skin.area()/8 || std::max({variance[0],variance[1],variance[2]})<n*36)
            return fail("imported paint missing or reduced to one flat dye",int(k));
        if(const auto* rig=studioTankRig();k==Kind::Tank && rig){
            // A fitted turret pasted over an entire second hull would still
            // pass a UV/color test. Remove the donor and inspect what remains.
            parts.erase(std::remove_if(parts.begin(),parts.end(),[&](const Part& part){
                return std::any_of(rig->mounts.begin(),rig->mounts.end(),[&](const StudioMount& mount){return mount.mesh==part.mesh;});
            }),parts.end());
            if(render(atlas,parts,u,.40f,1.03f,2.51f).area()*4>skin.area())
                return fail("duplicate chassis or turret under selected studio assembly",int(k));
        }
    }
    // Traverse is independent of the chassis. Measure the centroid direction
    // of the authored visible tube in a top-down card relative to its *own*
    // bearing, not a hard-coded pixel at the old procedural model's muzzle.
    for(Kind k:{Kind::Tank,Kind::Artillery})for(int i=0;i<int(Faction::Count);++i){
        Unit u;u.kind=k;u.yaw=.76f;auto faction=Faction(i);
        auto direction=[&](float heading){
            u.turret=heading;u.firedAt=.24f;u.previous={u.pos,u.y,u.yaw,u.turret};
            auto parts=mesh(u,faction,.24f);
            auto* rig=rosterRig(k,faction);auto* m1=studioTankRig();
            parts.erase(std::remove_if(parts.begin(),parts.end(),[&](const Part& p){
                if(rig)return std::none_of(rig->mounts.begin(),rig->mounts.end(),[&](const auto& m){return m.mesh==p.mesh&&m.joint==RosterJoint::Gun;});
                return !m1||std::none_of(m1->mounts.begin(),m1->mounts.end(),[&](const auto& m){return m.mesh==p.mesh&&m.joint==StudioJoint::Gun;});
            }),parts.end());
            const V3 socket=tankDischargeSocket(u,faction);
            const float span=2.35f*std::max({1.f,std::abs(socket.x),std::abs(socket.z)});
            const auto image=render(atlas,parts,u,0,Pi*.5f,span);
            // Camera right is +X, up is -Z at this elevation. The assigned
            // emission point must lie on the end of the actual visible tube.
            const float sx=Side*(.5f+socket.x/span),sy=Side*(.5f+socket.z/span);
            float closest=1.e5f,behind=0;
            for(int y=0;y<Side;++y)for(int x=0;x<Side;++x)if(image.color[y*Side+x]!=Sky){
                V2 d{x+.5f-sx,y+.5f-sy};closest=std::min(closest,len(d));
                behind=std::max(behind,-dot(d,V2{std::sin(heading),std::cos(heading)}));
            }
            return closest<2.7f&&behind>4;
        };
        if(!direction(0)||!direction(Pi*.5f))return fail("source tube and release socket disagree on traverse",int(k)*4+i);
    }
    for(Kind k:{Kind::Rifle,Kind::AntiTank}){
        Unit u;u.kind=k;u.members=1;u.yaw=.34f;u.turret=-.16f;u.moving=false;
        auto before=card(u,blue,.78f,.92f,1.f);
        u.turret+=Pi*.5f;
        auto after=card(u,blue,.78f+Pi*.5f,.92f,1.f);
        if(difference(before,after,.01f)>2+before.area()/60) return fail("stopped soldier failed to face absolute aim",int(k));
        u.members=(k==Kind::Rifle?5:3);
        auto left=mesh(u,blue,.24f);u.turret+=Pi*.5f;auto right=mesh(u,blue,.24f);
        auto* rig=rosterRig(k,blue);if(!rig)return fail("missing clothed figure source",int(k));
        // A leaned head draws an arc around the station; its world centre
        // is not the formation pivot. Measure both visible shoes at every
        // slot and the shirt's facing and offset from their midpoint.
        const RosterMount *sole[2]{},*shirt=nullptr;
        for(const auto& m:rig->mounts){
            if(m.joint==RosterJoint::Foot)sole[m.side>0]=&m;
            if(m.joint==RosterJoint::Spine&&(!shirt||m.center.z>shirt->center.z))shirt=&m;
        }
        if(!sole[0]||!sole[1]||!shirt)return fail("missing shoes or shirt for formation check",int(k));
        const V2 f{std::sin(u.yaw),std::cos(u.yaw)};
        auto quarter=[](V2 v){return V2{v.z,-v.x};};
        for(int i=0;i<u.members;++i){
            const V2 slot=formationSlot(k,u.members,i),station=u.pos+quarter(f)*slot.x+f*slot.z;
            auto at=[&](const std::vector<Part>& parts,const RosterMount& m){
                const Part* closest=nullptr;float distance=.15f;
                for(const auto& p:parts)if(p.mesh==m.mesh){
                    float d=len(xz(p.center)-station);if(d<distance){distance=d;closest=&p;}
                }return closest;
            };
            const auto *a=at(left,*sole[0]),*b=at(left,*sole[1]),*c=at(left,*shirt);
            const auto *d=at(right,*sole[0]),*e=at(right,*sole[1]),*h=at(right,*shirt);
            if(!a||!b||!c||!d||!e||!h)return fail("aim left a formation station unoccupied",int(k));
            V2 beforeFeet=xz((a->center+b->center)*.5f),afterFeet=xz((d->center+e->center)*.5f);
            if(len(afterFeet-station-quarter(beforeFeet-station))>.001f)return fail("aim displaced a soldier from its own station",int(k));
            if(len(xz(h->center)-afterFeet-quarter(xz(c->center)-beforeFeet))>.001f||
               std::abs(std::remainder(h->yaw-c->yaw-Pi*.5f,2*Pi))>.001f)
                return fail("soldier torso failed to turn relative to its station",int(k));
        }
    }
    for(Kind k:{Kind::AntiTank,Kind::Rifle}) {
        Unit u;u.kind=k;u.members=1;
        auto a=card(u,blue,.92f,0,1.f);u.weapon=1;auto w=card(u,blue,.92f,0,1.f);
        u.weapon=0;u.radio=1;auto r=card(u,blue,.92f,0,1.f);
        if(difference(a,w,.01f)<7 || top(r)+5>=top(a) || difference(w,r,.01f)<12) return fail("weapon and radio kits not visible",int(k));
        u.radio=0;u.members=k==Kind::Rifle?5:3;auto full=card(u,blue,0,Pi*.5f,2.1f);
        u.members=1;if(full.area()<2*card(u,blue,0,Pi*.5f,2.1f).area()) return fail("squad casualties not reflected",int(k));
    }
    for(Kind k:{Kind::Rifle,Kind::Tank,Kind::Artillery,Kind::Jammer}) {
        Unit u;u.kind=k;u.members=3;auto a=card(u,blue,.84f,0,2.4f);u.mud=1;auto b=card(u,blue,.84f,0,2.4f);
        int warmer=0;
        for(int i=0;i<Side*Side;++i) {
            auto x=a.color[i],y=b.color[i];if(x==y) continue;
            if(x==Sky || y==Sky || x>>24==uint32_t(Finish::Marking) || i/Side<Side/2-10) return fail("dirt reached markings, roof or sky",int(k));
            int old=int((x>>16)&255)-int(x&255), now=int((y>>16)&255)-int(y&255);
            warmer+=now>old+12;
        }
        if(warmer<8) return fail("undercarriage or legs did not stain",int(k));
    }
    for(Kind k:{Kind::Heli,Kind::FPV}) {
        Unit u;u.kind=k;float span=k==Kind::FPV?1.1f:2.8f;
        if(difference(card(u,blue,.47f,.30f,span,.16f),card(u,blue,.47f,.30f,span,.44f),.012f)<6)
            return fail("rotor silhouette stationary",int(k));
    }
    // Check the figure's actual cloth, helmet and field equipment under the
    // same light. Licensed variants may share cut/shape but not become the
    // same grey default when their diffuse textures are packed.
    Unit uniform;uniform.kind=Kind::Rifle;
    auto kit=[&](Faction f){return card(uniform,f,Pi+.48f,.21f,.90f);};
    auto baseKit=kit(blue);
    for(auto faction:{Faction::China,Faction::Russia,Faction::Iran}){
        auto other=kit(faction);int distinct=0;
        for(size_t j=0;j<other.color.size();++j)
            distinct+=other.color[j]!=Sky&&baseKit.color[j]!=Sky&&separation(other.color[j],baseKit.color[j])>16*16;
        if(distinct<baseKit.area()/12&&difference(baseKit,other,.012f)<baseKit.area()/12)
            return fail("clothing and kit are indistinguishable in inspection",int(faction));
    }
    // Identical lighting/heading, mirrored turn request: the *outer wing*
    // must change height. Texture changes or a tilted cockpit alone cannot pass.
    Unit banking;banking.kind=Kind::Plane;banking.moving=true;banking.motion=1;
    banking.turnBlend=1;auto rightWing=card(banking,blue,0,.20f,2.65f);
    banking.turnBlend=-1;auto leftWing=card(banking,blue,0,.20f,2.65f);
    auto wingHeight=[](const Image& a,int x){for(int y=0;y<Side;++y)if(a.color[y*Side+x]!=Sky)return y;return -1;};
    banking.turnBlend=0;auto levelWing=card(banking,blue,0,.20f,2.65f);
    int l=0,r=Side-1;while(l<Side&&!slice(levelWing,l,true))++l;while(r>=0&&!slice(levelWing,r,true))--r;
    const int left=l+(r-l)/5,right=r-(r-l)/5;
    if(l>=r)return fail("jet not visible at inspection scale",0);
    int rl=wingHeight(rightWing,left),rr=wingHeight(rightWing,right),ll=wingHeight(leftWing,left),lr=wingHeight(leftWing,right);
    if(std::min({rl,rr,ll,lr})<0||rr-rl<(r-l)/10||ll-lr<(r-l)/10)return fail("bank did not reverse both wingtip heights",0);
    // Locomotion is sampled at displayed travel, not the next tick and not
    // wall time. Inspect the planted sole in a fixed world-space side camera.
    Unit walker;walker.kind=Kind::Rifle;walker.members=1;walker.moving=true;
    Unit anchor=walker;
    auto contact=[&](const Image& a){
        int count=0,sum=0;
        // Only the bottom two hundredths of world height. At half speed the
        // passing boot clears this band but not the entire lower leg.
        for(int j=int(std::ceil(Side*(.5f+(.43f-.02f)/1.05f)-.5f));j<Side;++j)for(int i=0;i<Side;++i)
            if(a.color[j*Side+i]>>24==uint32_t(Finish::Rubber)){++count;sum+=i;}
        return count?float(sum)/count:-100.f;
    };
    for(float speed:{1.f,.5f}){
        walker.motion=speed;walker.travelPhase=.100f;walker.pos.z=0;
        auto start=render(atlas,mesh(walker,blue,7),anchor,Pi*.5f,0,1.05f);
        float planted=contact(start);
        for(float distance:{.026f,.054f}){
            walker.travelPhase=.100f+distance;walker.pos.z=distance;
            auto sample=render(atlas,mesh(walker,blue,7+distance/speed),anchor,Pi*.5f,0,1.05f);
            float sole=contact(sample);
            if(planted<0 || sole<0 || std::abs(planted-sole)>1.f || difference(start,sample,.016f)<12)
                return fail("planted boot slid in world space or whole actor froze",int(speed*100));
        }
    }
    for(Kind k:{Kind::Rifle,Kind::Tank,Kind::Artillery}){
        Unit u;u.kind=k;u.motion=1;u.moving=true;float span=k==Kind::Rifle?1.04f:2.30f;
        auto a=card(u,blue,1.27f,.12f,span,4);
        if(difference(a,card(u,blue,1.27f,.12f,span,9),.001f))
            return fail("frozen travel advanced with clock alone",int(k));
        u.travelPhase+=.117f;
        if(difference(a,card(u,blue,1.27f,.12f,span,4),.009f)<12)
            return fail("changed travel did not animate running gear or gait",int(k));
    }
    Unit actor;actor.kind=Kind::Rifle;actor.members=1;actor.id=913;
    auto clip=[&](float t){return card(actor,blue,1.24f,.16f,.91f,t);};
    auto idleAt=[&](float t){Unit idle=actor;idle.firedAt=idle.reloadAt=idle.throwAt=-100.f;return card(idle,blue,1.24f,.16f,.91f,t);};
    auto rest=clip(6);
    actor.cover=1;
    if(top(clip(6))-top(rest)<9)return fail("sheltered figure kept standing height",0);
    actor.cover=0;actor.firedAt=8;
    if(difference(idleAt(7.99f),clip(7.99f),.002f) || difference(idleAt(8.04f),clip(8.04f),.012f)<26 || difference(idleAt(8.18f),clip(8.18f),.002f))
        return fail("shouldered recoil missed its shot or didn't settle",0);
    actor.reloadAt=10;
    auto change=clip(10.75f);
    if(difference(idleAt(10.75f),change,.014f)<38 || difference(idleAt(11.62f),clip(11.62f),.002f))
        return fail("magazine-change silhouette missing or still held",0);
    actor.throwAt=12;
    auto windup=clip(12.36f),release=clip(12.51f);
    if(difference(windup,release,.016f)<48 || difference(change,windup,.016f)<48 ||
       difference(idleAt(12.51f),release,.016f)<48 || difference(idleAt(12.92f),clip(12.92f),.002f))
        return fail("throw did not wind up, reach and recover separately from reload",0);
    for(Kind k:{Kind::Tank,Kind::Artillery}){
        Unit u;u.kind=k;u.id=238;u.firedAt=12;
        u.previous={u.pos,u.y,u.yaw,u.turret};V3 muzzle=tankDischargeSocket(u,blue);
        Unit camera=u;camera.pos=xz(muzzle);camera.y=muzzle.y-.43f;
        auto tip=[&](float t){
            auto im=render(atlas,mesh(u,blue,t),camera,Pi*.5f,.025f,.92f);
            const int middle=Side/2;
            for(int x=0;x<Side;++x)for(int y=middle-7;y<=middle+7;++y)if(im.color[y*Side+x]!=Sky)return x;
            return Side;
        };
        int restTip=tip(12);
        if(restTip<Side/4||restTip>Side*3/4||tip(12.05f)<restTip+6||std::abs(tip(12.32f)-restTip)>1)
            return fail("visible tube failed to retract and return at release",int(k));
    }
    out<<"Unit presentation: fitted silhouettes, authored clothing/paint, socket registration, member heading, ground contact and held clips passed\n";
    return true;
}
} // namespace vf
