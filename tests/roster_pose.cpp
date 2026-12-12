#include "aftermath_render.hpp"
#include "tank_secondary.hpp"
#include "unit_shapes.hpp"
#include <ostream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;
using J=RosterJoint;
void need(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
struct Atlas{
    std::vector<MeshVertex> v;std::vector<uint32_t> i;std::vector<MeshRange> r;
    Atlas(){unitMeshAtlas(v,i,r);}
};
V3 rotate(const Part& p,V3 q){
    float c=std::cos(p.roll),s=std::sin(p.roll),x=c*q.x-s*q.y,y=s*q.x+c*q.y;
    c=std::cos(p.pitch);s=std::sin(p.pitch);float z=s*y+c*q.z;y=c*y-s*q.z;
    c=std::cos(p.yaw);s=std::sin(p.yaw);return {c*x+s*z,y,-s*x+c*z};
}
V3 placed(const Part& part,const RosterMount& mount,V3 rest){return part.center+rotate(part,rest-mount.center);}
V3 scaled(V3 v,V3 extent){return {v.x*extent.x,v.y*extent.y,v.z*extent.z};}
const Part* part(const std::vector<Part>& p,uint16_t mesh){
    for(const auto& a:p)if(a.mesh==mesh)return &a;return nullptr;
}
const RosterMount* joint(const RosterRig& r,J j){for(const auto& m:r.mounts)if(m.joint==j)return &m;return nullptr;}
std::vector<Part> sample(const Unit& u,Faction f,float time){std::vector<Part> p;unitParts(u,f,0x42d8ff,time,p);return p;}
float floor(const Atlas& a,const Part& p){
    float sole=1.e4f;auto r=a.r.at(p.mesh);
    for(unsigned i=r.first;i<r.first+r.count;++i)sole=std::min(sole,p.center.y+rotate(p,scaled(a.v[a.i[i]].pos,p.half)).y);
    return sole;
}
bool cuts(V3 p,V3 end,V3 a,V3 b,V3 c){
    V3 d=end-p,e=b-a,f=c-a,h=cross(d,f);float det=dot(e,h);
    if(std::abs(det)<1.e-9f)return false;
    V3 s=p-a;float u=dot(s,h)/det;if(u<0||u>1)return false;
    V3 q=cross(s,e);float v=dot(d,q)/det;if(v<0||v>1-u)return false;
    float along=dot(f,q)/det;return along>0&&along<1;
}
// Intersect real swept outer-blade paths with real stationary shell triangles,
// not overlapping mesh boxes (a mast correctly enters the rotor at its hub).
void discClear(const Atlas& a,const RosterRig& r,const RosterMount& blade){
    auto range=a.r.at(blade.mesh);V3 radial{};float radius=0,offset=0;
    for(unsigned i=range.first;i<range.first+range.count;++i){
        V3 v=blade.center+scaled(a.v[a.i[i]].pos,blade.size*.5f)-blade.pivot;
        float depth=dot(v,blade.axis);V3 flat=v-blade.axis*depth;
        if(dot(flat,flat)>radius){radius=dot(flat,flat);radial=flat;offset=depth;}
    }
    if(radius<.0016f)return; // hub material in a multi-material rotor
    V3 lateral=cross(blade.axis,radial),hub=blade.pivot+blade.axis*offset;
    constexpr float reach[]={.55f,.80f,.98f};V3 arc[3][25];
    for(int k=0;k<=24;++k){float t=k*(2*Pi/24);V3 direction=radial*std::cos(t)+lateral*std::sin(t);
        for(int i=0;i<3;++i)arc[i][k]=hub+direction*reach[i];}
    for(const auto& body:r.mounts)if(body.joint==J::Body){
        auto surface=a.r.at(body.mesh);
        for(unsigned j=surface.first;j<surface.first+surface.count;j+=3){
            V3 tri[3];float lo=1.e4f,hi=-1.e4f;
            for(int k=0;k<3;++k){
                tri[k]=body.center+scaled(a.v[a.i[j+k]].pos,body.size*.5f);
                float h=dot(tri[k]-hub,blade.axis);lo=std::min(h,lo);hi=std::max(h,hi);
            }
            if(lo>.001f||hi<-.001f)continue;
            for(auto& path:arc)for(int k=1;k<=24;++k){
                need(!cuts(path[k-1],path[k],tri[0],tri[1],tri[2]),"outer rotating blade intersects stationary donor shell");
                if(lo<-.001f||hi>.001f)continue;
                // A second flat blade baked into the body is coplanar: no
                // segment pierces it, but the swept tip still enters its face.
                V3 q=(path[k-1]+path[k])*.5f;float e[3];
                for(int j=0;j<3;++j)e[j]=dot(cross(tri[(j+1)%3]-tri[j],q-tri[j]),blade.axis);
                need(!(std::min({e[0],e[1],e[2]})>1.e-8f||std::max({e[0],e[1],e[2]})< -1.e-8f),
                     "stationary donor face duplicates the moving rotor disc");
            }
        }
    }
}
float exteriorGap(const Atlas& a,const RosterRig& rig,V3 cue){
    float best=1.e5f;
    for(const auto& m:rig.mounts)if(m.joint==J::Body){
        auto range=a.r.at(m.mesh);
        for(unsigned j=range.first;j<range.first+range.count;j+=3){
            V3 t[3];for(int k=0;k<3;++k)t[k]=m.center+scaled(a.v[a.i[j+k]].pos,m.size*.5f);
            V3 n=cross(t[1]-t[0],t[2]-t[0]);float nn=dot(n,n);if(nn<1.e-15f)continue;
            bool inside=true;
            for(int k=0;k<3;++k){
                V3 e=t[(k+1)%3]-t[k],v=cue-t[k];
                inside&=dot(cross(e,v),n)>=0;
                V3 d=v-e*sat(dot(v,e)/dot(e,e));best=std::min(best,dot(d,d));
            }
            if(inside){const float h=dot(n,cue-t[0]);best=std::min(best,h*h/nn);}
        }
    }
    return std::sqrt(best);
}
void treadStep(const Atlas& a,Kind kind,Faction faction,const RosterRig& rig,const RosterMount& belt){
    need(belt.frames>1&&belt.cycle>0,"closed track has no travel cycle");
    Unit u;u.kind=kind;auto rest=sample(u,faction,0);
    const float travel=belt.cycle/belt.frames*1.002f;u.pos.z=u.travelPhase=travel;
    auto next=sample(u,faction,.1f);
    const Part* loop=nullptr;int visible=0;
    for(const auto& m:rig.mounts)if(m.joint==J::Track&&m.side==belt.side){
        if(auto p=part(next,m.mesh)){++visible;if(m.frame==1)loop=p;}
    }
    need(visible==1&&loop,"track layers overlap or skipped a shoe station");
    auto straight=[&](const Part& p,float translation){
        struct Stamp {V3 w;float u,v;};
        std::vector<Stamp> result;const auto range=a.r.at(p.mesh);float y=floor(a,p);
        for(unsigned j=range.first;j<range.first+range.count;++j){
            const auto& v=a.v[a.i[j]];V3 world=p.center+rotate(p,scaled(v.pos,p.half));
            if(world.y<y+.023f&&std::abs(world.z-translation-belt.center.z)<.28f*belt.size.z)
                result.push_back({world,v.u,v.v});
        }
        return result;
    };
    auto before=straight(*part(rest,belt.mesh),0),after=straight(*loop,travel);
    need(!before.empty()&&!after.empty(),"no lower tread geometry on its support");
    int tried=0,held=0;
    for(size_t j=0;j<before.size();j+=std::max<size_t>(1,before.size()/32)){
        ++tried;const auto& shoe=before[j];
        for(const auto& q:after)if(std::abs(q.u-shoe.u)<.002f&&std::abs(q.v-shoe.v)<.002f&&len(q.w-shoe.w)<.30f*travel){++held;break;}
    }
    need(held*2>=tried,"lower tread surface moved forward with the chassis");
}
void vehicles(const Atlas& a,Kind k,Faction f,const RosterRig& rig){
    Unit u;u.kind=k;u.yaw=.24f;u.turret=.24f;
    auto rest=sample(u,f,.37f);
    // With a source kit installed, taking away its pieces must remove every
    // physical surface, not leave a second chassis, canopy or set of blades.
    for(const auto& p:rest)if(p.finish!=Finish::Marking){
        need(std::any_of(rig.mounts.begin(),rig.mounts.end(),[&](const auto& m){return m.mesh==p.mesh;}),"extra shell behind fitted rig");
        need(a.r.at(p.mesh).importTile!=0,"donor rendered without source material");
    }
    const auto* body=joint(rig,J::Body);need(body,"no stationary chassis");
    u.pos={1.3f,2.1f};u.travelPhase=.012f;u.motion=.74f;u.turnBlend=.8f;u.turret+=.9f;
    auto moving=sample(u,f,.401f);const Part* chassis=part(moving,body->mesh);need(chassis,"no visible donor chassis");
    auto badge=std::find_if(moving.begin(),moving.end(),[](const Part& p){return p.finish==Finish::Marking;});
    need(badge!=moving.end()&&len(badge->center-placed(*chassis,*body,rig.markPoint))<.002f&&
         dot(rotate(*badge,{0,1,0}),rotate(*chassis,rig.markNormal))>.998f,
         "ownership patch left its fitted surface during motion");
    float contact[]={1.e4f,1.e4f},mainTurn=-1,tailTurn=-1;
    for(const auto& m:rig.mounts){
        auto before=part(rest,m.mesh),after=part(moving,m.mesh);
        if(m.joint==J::Track){
            if(m.frame==0)treadStep(a,k,f,rig,m);
            if(after){
                float y=floor(a,*after);need(y>-.025f,"tread penetrates field");
                auto& foot=contact[m.center.x>0];foot=std::min(foot,y);
            }continue;
        }
        need(before&&after,"fitted component disappeared in motion");
        if((m.joint==J::Wheel||m.joint==J::Steer)&&(k==Kind::Tank||k==Kind::Artillery||k==Kind::Jammer)){
            float low=floor(a,*before);
            if(low<.035f){
                auto& foot=contact[m.pivot.x>0];foot=std::min(foot,low);
                need(low>-.025f&&std::abs(floor(a,*after)-low)<.019f,"turning tire sinks or levitates");
            }
            Unit straight;straight.kind=k;auto on=sample(straight,f,0);straight.pos.z=straight.travelPhase=.012f;auto off=sample(straight,f,0);
            V3 rim=m.pivot-V3{0,m.radius,0};
            need(std::abs(placed(*part(off,m.mesh),m,rim).z-placed(*part(on,m.mesh),m,rim).z)<.0018f,"wheel contact slides in travel direction");
            if(m.joint==J::Steer)need(std::abs(dot(rotate(*after,{1,0,0}),V3{std::sin(u.yaw),0,std::cos(u.yaw)}))>.12f,"steering wheel never follows turn");
        }
        if(m.joint==J::Rotor||m.joint==J::Prop||m.joint==J::TailRotor||m.joint==J::Control||m.joint==J::Dish){
            // A translated spin about AABB centre also changes blade pixels,
            // but the physical bore must remain exactly attached to its shaft.
            const bool mainHead=m.joint==J::Rotor&&k==Kind::Heli;
            const V3 seat=m.pivot+V3{0,mainHead&&f==Faction::China?.0075f:0,0};
            need(len(placed(*after,m,m.pivot)-placed(*chassis,*body,seat))<.001f,"animated hinge walks away from its shaft");
            V3 lever=norm(cross(m.axis,std::abs(m.axis.y)>.8f?V3{1,0,0}:V3{0,1,0}));
            Unit v;v.kind=k;auto t0=sample(v,f,.37f),t1=sample(v,f,.401f);
            auto p0=part(t0,m.mesh),p1=part(t1,m.mesh);
            const float turn=len(rotate(*p0,lever)-rotate(*p1,lever));
            if(m.joint==J::Control){
                need(len(rotate(*after,lever)-rotate(*chassis,lever))>.025f,"control skin did not deflect relative to wing");
            }else{
                need(turn>(m.joint==J::Dish?.008f:.15f),"rotating equipment remains stationary");
                if(m.joint!=J::Dish)discClear(a,rig,m);
            }
            if(m.joint==J::Rotor)mainTurn=turn;if(m.joint==J::TailRotor)tailTurn=turn;
        }
    }
    if(k==Kind::Tank||k==Kind::Artillery||k==Kind::Jammer)need(std::max(contact[0],contact[1])<.065f,"both sides must bear on the field");
    if(mainTurn>0&&tailTurn>0)need(std::abs(mainTurn-tailTurn)>.1f,"main and tail rotors turn in lockstep");
    if(k==Kind::Plane)need(chassis->roll<-.18f,"airframe fails to bank in flight");
    if(k==Kind::Plane||k==Kind::Heli){
        u.previous={u.pos,u.y,u.yaw,u.turret,u.travelPhase,u.cover,u.motion,u.turnBlend};
        need(rig.noseCue.z>rig.wingCue.z+.1f&&rig.wingCue.x>rig.noseCue.x+.08f,"airframe effects do not distinguish nose from outboard station");
        for(bool wing:{false,true}){
            const V3 p=wing?rig.wingCue:rig.noseCue;
            need(exteriorGap(a,rig,p)<.045f,"aircraft cue floats off the licensed exterior");
            need(len(placed(*chassis,*body,p)-airDischargeSocket(u,f,wing))<.002f,"bank/turn detached displayed airframe from its release cue");
        }
    }
    Casualty c;c.kind=k;c.faction=f;c.seed=47;c.yaw=.52f;
    std::vector<Part> wreck,later;need(afx::sourceRemnant(c,{},0,0,1,false,wreck),"no donor wreck");
    afx::sourceRemnant(c,{},0,0,4,false,later);
    need(part(wreck,body->mesh)&&part(wreck,body->mesh)->finish==Finish::Charred,"wreck did not retain charred donor shell");
    // GPU ranges are shared: all seven road wheels on this side can use
    // one mesh. Compare the *multiset of placed surfaces*, not each wheel
    // against the first occurrence of that geometry on the other frame.
    need(std::is_permutation(wreck.begin(),wreck.end(),later.begin(),later.end(),[](const Part& p,const Part& q){
        return p.mesh==q.mesh && p.finish==Finish::Charred && q.finish==p.finish && p.color==q.color && p.tile==q.tile &&
               len(p.center-q.center)<.0001f && len(p.half-q.half)<.0001f &&
               len(rotate(p,{1,0,0})-rotate(q,{1,0,0}))<.0001f && len(rotate(p,{0,0,1})-rotate(q,{0,0,1}))<.0001f;
    }),"expended rotor, gear or chassis still animating");
}
void slope(const Atlas& a){
    World world;world.reset(10);std::vector<Tile> tiles(100,{2,Mat::Clay});
    for(int z=0;z<10;++z)for(int x=0;x<10;++x)tiles[z*10+x].height=2+.25f*x;
    world.fillTerrain(tiles);
    for(auto k:{Kind::Jammer,Kind::Tank}){
        Unit u;u.kind=k;u.pos={5.12f,5.2f};u.yaw=.21f;u.turret=1.3f;u.y=world.ground(u.pos);
        u.firedAt=2;u.previous={u.pos,u.y,u.yaw,u.turret};
        const auto f=k==Kind::Jammer?Faction::NATO:Faction::China;
        auto* r=rosterRig(k,f);need(r,"no slope subject");
        std::vector<Part> ramp;vehicleParts(world,u,u.previous,f,0x42d8ff,2,ramp);
        const auto* body=joint(*r,J::Body);need(body&&part(ramp,body->mesh),"no chassis on slope");
        need(part(ramp,body->mesh)->roll>.08f,"chassis remains level across uneven tire supports");
        if(k==Kind::Tank){
            auto* gun=joint(*r,J::Gun);need(gun,"tank without fitted tube");
            auto* tube=part(ramp,gun->mesh);need(tube,"traversing hull lost tube on slope");
            need(len(placed(*tube,*gun,r->barrelTip)-tankDischargeSocket(u,f,&world))<.006f,
                 "release marker missed traversed tube on banked terrain");
        }else{
            float lowest=1.e4f,highest=0;
            auto flat=sample(u,f,2);
            for(const auto& m:r->mounts)if(m.joint==J::Wheel||m.joint==J::Steer){
                auto& on=*part(ramp,m.mesh);auto& neutral=*part(flat,m.mesh);
                const float sole=floor(a,on),neutralClearance=floor(a,neutral)-u.y;
                if(neutralClearance>.035f)continue; // hub submesh
                V3 axle=placed(on,m,m.pivot);
                need(std::abs(sole-neutralClearance-figureSupportHeight(world,xz(axle)))<.052f,"tire floats or tunnels at its own ramp station");
                lowest=std::min(lowest,sole);highest=std::max(highest,sole);
            }
            need(highest-lowest>.080f,"wheels on opposite sides share a single road height");
        }
    }
}
// Check the tips on the real indexed surfaces. A shared world bearing is not
// sufficient: an offset muzzle or an unreleased copy still welded to the roof
// would be visible when the carrier turns crosswise on a slope.
void independentMounts(const Atlas& a,std::ostream& out){
    World w;w.reset(12);std::vector<Tile> tiles(144,{2,Mat::Clay});
    for(int z=0;z<12;++z)for(int x=0;x<12;++x)tiles[z*12+x].height=2+.18f*x-.07f*z;
    w.fillTerrain(tiles);
    float worst=0,smallest=1;
    for(int i=0;i<int(Faction::Count);++i){
        const Faction f=Faction(i);Unit u;u.kind=Kind::Tank;
        Pose at;at.pos={6.1f,5.7f};at.y=figureSupportHeight(w,at.pos);at.yaw=.61f;at.turret=-.96f;
        at.secondaryYaw=1.84f;at.driveBlend=.56f;at.turnBlend=-.34f;at.travelPhase=.28f;
        const auto rig=rosterRig(u.kind,f);
        uint16_t tube,main;
        if(rig){
            auto small=joint(*rig,J::Secondary),big=joint(*rig,J::Gun);
            need(small&&big&&joint(*rig,J::Bearing),"missing painted swivel or separate tube");
            tube=small->mesh;main=big->mesh;
        }else{
            tube=uint16_t(art::Shape::Tube);const auto* r=studioTankRig();need(r,"missing studio turret");
            auto m=std::find_if(r->mounts.begin(),r->mounts.end(),[](auto& m){return m.joint==StudioJoint::Gun;});
            need(m!=r->mounts.end(),"missing studio main gun");main=m->mesh;
        }
        auto draw=[&](){std::vector<Part> p;vehicleParts(w,u,at,f,0,3,p);return p;};
        auto distance=[&](const Part& p,V3 target){
            float gap=1.e4f;auto r=a.r[p.mesh];
            for(unsigned n=r.first;n<r.first+r.count;++n)
                gap=std::min(gap,len(p.center+rotate(p,scaled(a.v[a.i[n]].pos,p.half))-target));
            return gap;
        };
        for(float yaw:{-.43f,1.84f})for(float pitch:{-.08f,.69f}){
            at.secondaryYaw=yaw;at.secondaryPitch=pitch;u.secondaryFiredAt=3;u.firedAt=-100;auto start=draw();
            need(std::count_if(start.begin(),start.end(),[&](auto& p){return p.mesh==tube;})==1,"roof tube drawn more than once");
            V3 exit=tankSecondaryMuzzle(at,f,w);const auto& bore=*part(start,tube);
            worst=std::max(worst,distance(bore,exit));
            u.secondaryFiredAt=2.98f;auto second=draw();const auto& slid=*part(second,tube);
            const V3 axis{std::sin(yaw)*std::cos(pitch),std::sin(pitch),std::cos(yaw)*std::cos(pitch)},movement=bore.center-slid.center;
            smallest=std::min(smallest,dot(movement,axis));
            need(len(movement-axis*dot(movement,axis))<.001f&&len(part(second,main)->center-part(start,main)->center)<.0001f,
                 "roof recoil dragged the primary or left its own axis");
            u.firedAt=2.955f;u.secondaryFiredAt=-100;auto primary=draw();
            need(len(bore.center-part(primary,tube)->center)<.001f&&len(part(primary,main)->center-part(start,main)->center)>.09f,
                 "primary recoil retracted or displaced the roof weapon");
        }
    }
    need(worst<.018f&&smallest>.024f,"secondary flash missed the painted mouth or the barrel did not retract");
    out<<"  Four independent roof stations: maximum release-to-rim gap "<<worst<<", minimum isolated slide "<<smallest<<".\n";
}

// Sweep real fitted palms/boot outlines through a crossing and stop. The
// lowest point must stay on the sampled street; distance to the equipment is
// measured on painted vertices, not an IK handle that can out-reach a sleeve.
void plantedStride(const Atlas& a,std::ostream& out){
    Game g;g.world.reset(12);std::vector<Tile> tiles(144,{2,Mat::Clay});
    for(int z=0;z<12;++z)for(int x=0;x<12;++x)tiles[z*12+x].height=2+.135f*x+.083f*z;
    g.players.resize(1);
    g.world.fillTerrain(tiles);float maxSlide=0,maxGap=0,smallestSettle=1;
    for(Kind k:{Kind::Rifle,Kind::AntiTank}){
        Casualty c;c.kind=k;c.faction=Faction::NATO;c.loss.actor=0;c.loss.member=0;
        auto& loss=c.loss;MemberPose pose;pose.yaw=.61f;pose.speed=.56f;
        const auto* rig=rosterRig(k,c.faction);
        auto leg=std::find_if(rig->mounts.begin(),rig->mounts.end(),[](const auto& m){return m.joint==J::Foot&&m.side==1;});
        const auto kit=k==Kind::Rifle?joint(*rig,J::Gear)->mesh:uint16_t(art::Shape::Tube);
        V3 planted{};
        for(float d:{.16f,.20f,.24f}){
            pose.travelPhase=d;pose.pos=V2{5.12f,5.43f}+V2{std::sin(pose.yaw),std::cos(pose.yaw)}*d;
            pose.y=figureSupportHeight(g.world,pose.pos);
            auto sample=[&](float from,float to){
                loss.previous.speed=from;loss.current.speed=to;std::vector<Part> p;
                afx::departingMember(g,c,pose,.4f,p);return p;
            };
            auto leaving=sample(.12f,1.f),stopping=sample(1.f,.12f);
            auto sole=part(stopping,leg->mesh);need(sole,"planted boot not drawn");
            if(d==.16f)planted=sole->center;
            maxSlide=std::max(maxSlide,len(sole->center-planted));
            need(std::abs(floor(a,*sole)-figureSupportHeight(g.world,xz(sole->center)))<.04f,"stance foot floats on bank");
            const auto chest=joint(*rig,J::Spine);
            smallestSettle=std::min(smallestSettle,std::abs(part(stopping,chest->mesh)->pitch-part(leaving,chest->mesh)->pitch));
            for(const auto* parts:{&leaving,&stopping}){
                const auto* prop=part(*parts,kit);need(prop,"carried equipment missing through load change");
                auto range=a.r[prop->mesh];
                for(const auto& m:rig->mounts)if(m.joint==J::Hand){
                    const auto& glove=*part(*parts,m.mesh);
                    // Distance from the centre of the actual fitted glove to
                    // the closest triangle on the moving rifle/loaded tube.
                    float gap=1.e4f;
                    for(unsigned n=range.first;n<range.first+range.count;n+=3){
                        V3 tri[3];for(int j=0;j<3;++j)tri[j]=prop->center+rotate(*prop,scaled(a.v[a.i[n+j]].pos,prop->half));
                        V3 norm=cross(tri[1]-tri[0],tri[2]-tri[0]);float nn=dot(norm,norm);if(nn<1.e-17f)continue;
                        bool inside=true;
                        for(int j=0;j<3;++j){V3 e=tri[(j+1)%3]-tri[j],v=glove.center-tri[j];
                            inside&=dot(cross(e,v),norm)>=0;gap=std::min(gap,len(v-e*sat(dot(v,e)/dot(e,e))));}
                        if(inside)gap=std::min(gap,std::abs(dot(glove.center-tri[0],norm))/std::sqrt(nn));
                    }
                    maxGap=std::max(maxGap,gap);
                }
            }
        }
    }
    out<<"  Inclined rifle/support crossing: stance drift "<<maxSlide<<", palm clearance "<<maxGap
       <<", minimum opposed start/stop shoulder pitch "<<smallestSettle<<".\n";
    need(maxSlide<.008f&&maxGap<.032f&&smallestSettle>.065f,"planted crossing lost foot, grip or stop response");
}
void stoppedAtWall(const Atlas& atlas,const RosterRig& rig){
    Game g;g.world.reset(10);g.world.fillTerrain(std::vector<Tile>(100,{2,Mat::Clay}));
    Unit u;u.kind=Kind::Rifle;u.members=1;u.pos={5.2f,5.80f};u.y=2;
    auto& walk=u.squadState.walk;walk.kind=u.kind;walk.count=1;walk.anchor=u.pos;
    auto& person=walk.members[0];person.current.pos=u.pos;person.current.y=2;person.current.yaw=.27f;
    person.current.travelPhase=(2.f-gait::memberOffset(gait::actorOffset(u.id),0))*gait::stride(0,false);
    person.previous=person.current;
    const auto leg=std::find_if(rig.mounts.begin(),rig.mounts.end(),[](const auto& m){return m.joint==J::Foot&&m.side==1;});
    auto boot=[&](float time){std::vector<Part> p;squadParts(g,u,Faction::NATO,0,time,p,true);return *part(p,leg->mesh);};
    auto toe=[&](const Part& p){
        float furthest=-1.e4f;auto r=atlas.r.at(p.mesh);
        for(unsigned n=r.first;n<r.first+r.count;++n)furthest=std::max(furthest,p.center.z+rotate(p,scaled(atlas.v[atlas.i[n]].pos,p.half)).z);
        return furthest;
    };
    const float free=toe(boot(1));
    for(int ix=39;ix<45;++ix)for(int iy=16;iy<31;++iy)g.world.set(ix,iy,48,Mat::Brick);
    const auto held=boot(1);
    need(free>6.015f&&toe(held)<6.001f&&toe(held)>5.98f,"parked toe entered a solid wall or folded to the ankle");
    need(std::abs(floor(atlas,held)-2)<.002f&&len(held.center-boot(2.3f).center)<.0001f,"wall-side boot skated or floated during idle");
    // Leave the upper courses overhead. Rejecting a whole occupied column
    // instead of just the leather's height would keep this opening blocked.
    for(int ix=39;ix<45;++ix)for(int iy=16;iy<25;++iy)g.world.set(ix,iy,48,Mat::Air);
    need(std::abs(toe(boot(2.3f))-free)<.0001f,"open space below a surviving lintel still shortens the stance");
}

void survivorKit(const RosterRig& rig){
    Game g;g.world.reset(10);g.world.fillTerrain(std::vector<Tile>(100,{2,Mat::Clay}));
    Unit u;u.kind=Kind::Rifle;u.members=2;u.radio=1;u.pos={5,5};
    auto& w=u.squadState.walk;w.kind=u.kind;w.count=2;w.anchor=u.pos;
    for(int n=0;n<2;++n){auto& m=w.members[n];m.identity=n*2;m.current.pos={4.f+2*n,5};m.current.y=2;m.previous=m.current;}
    auto draw=[&](){std::vector<Part> p;squadParts(g,u,Faction::NATO,0,2.36f,p,true);return p;};
    auto old=draw();w.members[0]=w.members[1];w.count=u.members=1;
    auto alone=draw();
    for(auto& p:old)if(p.center.x>5.f){
        auto same=std::find_if(alone.begin(),alone.end(),[&](const Part& q){return q.mesh==p.mesh&&len(q.center-p.center)<.0001f&&
            len(rotate(q,{0,0,1})-rotate(p,{0,0,1}))<.0001f;});
        need(same!=alone.end(),"compacted survivor changed kit, stance or idle phase");
    }
    auto hand=std::find_if(rig.mounts.begin(),rig.mounts.end(),[](auto& m){return m.joint==J::Hand&&m.side>0;});
    u.throwAt=2;auto thrower=draw();
    need(len(part(thrower,hand->mesh)->center-part(alone,hand->mesh)->center)>.065f,"new live lead kept its outfit but failed to take the throw");
}

void stations(const Atlas& atlas,const RosterRig& rig){
    Game g;g.world.reset(12);std::vector<Tile> terrain(144,{2,Mat::Clay});
    for(int z=0;z<12;++z)for(int x=6;x<12;++x)terrain[z*12+x].height=2.5f;
    g.world.fillTerrain(terrain);Unit u;u.kind=Kind::Rifle;u.pos={6,6};u.y=2;u.members=2;
    auto& walk=u.squadState.walk;walk.anchor=u.pos;walk.count=2;walk.kind=u.kind;
    for(int i=0;i<2;++i){auto& w=walk.members[i];w.current.pos={5.4f+i*1.2f,6.2f};w.current.y=g.world.ground(w.current.pos);w.previous=w.current;}
    std::vector<Part> poses;squadParts(g,u,Faction::NATO,0x42d8ff,1,poses,true);
    float sole[]={1.e4f,1.e4f};
    for(const auto& p:poses)for(const auto& m:rig.mounts)if(m.mesh==p.mesh&&m.joint==J::Foot){
        int side=p.center.x>6;need(len(xz(p.center)-walk.members[side].current.pos)<.31f,"boot drawn at baked formation offset instead of its walk station");
        sole[side]=std::min(sole[side],floor(atlas,p));
    }
    need(std::abs(sole[0]-walk.members[0].current.y)<.034f&&std::abs(sole[1]-walk.members[1].current.y)<.034f&&sole[1]-sole[0]>.35f,"members share a floor or fail to plant on their own step");
    Casualty c;c.kind=Kind::Rifle;c.seed=3;c.faction=Faction::NATO;std::vector<Part> prone;
    need(afx::sourceRemnant(c,{},0,0,0,false,prone),"casualty lost licensed clothing");
    auto head=joint(rig,J::Head);need(head&&part(prone,head->mesh)&&part(prone,head->mesh)->center.y<.23f,"casualty stayed standing or changed uniform");
}
using Silhouette=std::array<uint8_t,64*64>;
Silhouette projection(const Atlas& a,const std::vector<Part>& parts,float heading){
    Camera cam;cam.yaw=heading;cam.elevation=.76f;V3 right=cam.right(),up=cam.up();
    Silhouette image{};auto edge=[](V2 a,V2 b,V2 c){return (b.x-a.x)*(c.z-a.z)-(b.z-a.z)*(c.x-a.x);};
    for(auto& p:parts){
        auto r=a.r[p.mesh];
        for(unsigned j=r.first;j<r.first+r.count;j+=3){
            V2 t[3];for(int k=0;k<3;++k){V3 q=p.center+rotate(p,scaled(a.v[a.i[j+k]].pos,p.half));
                t[k]={32+64*dot(q,right),32-64*dot(q,up)};}
            float sign=edge(t[0],t[1],t[2]);if(std::abs(sign)<1.e-6f)continue;
            int x0=std::max(0,int(std::floor(std::min({t[0].x,t[1].x,t[2].x})))),x1=std::min(63,int(std::ceil(std::max({t[0].x,t[1].x,t[2].x}))));
            int y0=std::max(0,int(std::floor(std::min({t[0].z,t[1].z,t[2].z})))),y1=std::min(63,int(std::ceil(std::max({t[0].z,t[1].z,t[2].z}))));
            for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
                V2 q{x+.5f,y+.5f};if(edge(t[0],t[1],q)*sign>=0&&edge(t[1],t[2],q)*sign>=0&&edge(t[2],t[0],q)*sign>=0)image[x+64*y]=1;
            }
        }
    }
    return image;
}
void remains(const Atlas& a){
    for(int f=0;f<int(Faction::Count);++f)for(unsigned side=0;side<2;++side){
        Casualty c;c.kind=Kind::AntiTank;c.faction=Faction(f);c.seed=side;
        std::vector<Part> close,far;
        afx::sourceRemnant(c,{},0,0,4,false,close,.030f);
        afx::sourceRemnant(c,{},0,0,4,false,far,.032f);
        const auto* rig=rosterRig(c.kind,c.faction);
        const auto paint=a.r.at(joint(*rig,J::Spine)->mesh).importTile;
        size_t detail=0,reduced=0;int skins=0;
        for(auto& p:close)detail+=a.r.at(p.mesh).count;
        for(auto& p:far){auto r=a.r.at(p.mesh);reduced+=r.count;
            if(r.rosterPaint){need(r.importTile==paint,"far uniform switched faction paint");++skins;}}
        need(skins==1&&far.size()<=2&&reduced<detail*.85f,"distant casualties still submit full per-limb geometry");
        if(c.faction==Faction::Russia||c.faction==Faction::Iran){
            Unit u;u.kind=c.kind;u.members=1;
            auto live=sample(u,c.faction,4);
            constexpr auto roll=uint16_t(art::Shape::Bedroll);
            const auto *bound=part(live,roll),*rest=part(close,roll),*distant=part(far,roll);
            need(bound&&rest&&distant&&bound->color==rest->color&&rest->color==distant->color,
                 "bedroll dye changed when the wearer settled or the camera pulled away");
        }
        for(float yaw:{.26f,1.74f}){auto before=projection(a,close,yaw),after=projection(a,far,yaw);
            int united=0,both=0;for(size_t j=0;j<after.size();++j){united+=before[j]||after[j];both+=before[j]&&after[j];}
            need(united>25&&both>united*.85f,"settled body changed silhouette at the LOD switch");}
    }
    World w;w.reset(12);std::vector<Tile> tiles(144,{2,Mat::Clay});
    for(int z=0;z<12;++z)for(int x=0;x<12;++x)tiles[z*12+x].height=2.f+.14f*x-.06f*z;
    w.fillTerrain(tiles);
    for(auto kind:{Kind::Rifle,Kind::Tank,Kind::Heli,Kind::Plane,Kind::FPV}){
        V2 centre{6,6};V3 anchor{6,w.ground(centre),6};Casualty c;c.kind=kind;c.faction=Faction::NATO;c.landed=true;c.yaw=.66f;
        for(float scale:{.015f,.046f}){
            std::vector<Part> parts;afx::sourceRemnant(c,anchor,0,0,0,false,parts,scale,&w);
            float clearance=1.e5f;
            for(auto& p:parts){auto r=a.r[p.mesh];
                for(unsigned j=r.first;j<r.first+r.count;++j){V3 q=p.center+rotate(p,scaled(a.v[a.i[j]].pos,p.half));
                    clearance=std::min(clearance,q.y-figureSupportHeight(w,xz(q)));}}
            need(clearance>-.020f&&clearance<.020f,"settled donor penetrates or floats above the slope");
        }
    }
    const float deck=5.f;int vy=int(deck/Pitch)-1;
    for(int z=5*BrickEdge;z<7*BrickEdge;++z)for(int x=5*BrickEdge;x<7*BrickEdge;++x)w.set(x,vy,z,Mat::Steel);
    Casualty c;c.kind=Kind::Rifle;c.faction=Faction::China;c.landed=true;
    std::vector<Part> onRoof;afx::sourceRemnant(c,{6,deck,6},0,0,1,false,onRoof,.05f,&w);
    float y=1.e5f;for(auto& p:onRoof)y=std::min(y,floor(a,p));need(std::abs(y-deck)<.020f,"far casualty left its roof support layer");
}
// Enclose the FULL blade sweep, rather than checking just a particular azimuth
// of the tip. The radial bands include the entire measured inclination cone.
void rotorEnvelope(const Atlas& a,const RosterRig& rig,Faction f){
    Unit u;u.kind=Kind::Heli;auto neutral=sample(u,f,0);
    const auto& rotor=*joint(rig,J::Rotor);const auto& tail=*joint(rig,J::TailRotor);
    const V3 hub=placed(*part(neutral,rotor.mesh),rotor,rotor.pivot);
    float maxTilt=0;
    for(int dir=0;dir<8;++dir){
        const float v=dir*Pi/4;u.discDrive={std::sin(v),std::cos(v)};
        auto tipped=sample(u,f,0);const auto& head=*part(tipped,rotor.mesh);
        const V3 axis=rotate(head,rotor.axis);
        need(dot(xz(axis),u.discDrive)>.019f&&len(placed(head,rotor,rotor.pivot)-hub)<.0002f,"disc fails to lead or the mast bore walks");
        maxTilt=std::max(maxTilt,std::acos(std::clamp(axis.y,-1.f,1.f)));
        for(const auto& m:rig.mounts)if(m.joint!=J::Rotor){
            const auto& before=*part(neutral,m.mesh);const auto& after=*part(tipped,m.mesh);
            need(len(before.center-after.center)<.0001f&&len(rotate(before,{0,1,0})-rotate(after,{0,1,0}))<.0001f,
                 "disc lead pulled fuselage, gear or tail off body attitude");
        }
    }
    struct Band{float low=1.e5f,high=-1.e5f;};
    constexpr float bin=.004f,collar=.10f; // the shaft and its cap intentionally mesh inside the collar
    std::vector<Band> swept;
    const float sn=std::sin(maxTilt+.0001f),vers=1-std::cos(maxTilt+.0001f);
    auto bounds=[](V3 p,V3 q,V3 t){
        V2 low{std::min({p.x,q.x,t.x}),std::min({p.z,q.z,t.z})},high{std::max({p.x,q.x,t.x}),std::max({p.z,q.z,t.z})};
        return V2{len(V2{std::max({0.f,low.x,-high.x}),std::max({0.f,low.z,-high.z})}),
                  std::sqrt(std::max({dot(xz(p),xz(p)),dot(xz(q),xz(q)),dot(xz(t),xz(t))}))};
    };
    auto triangles=[&](const RosterMount& m,V3 origin,auto apply){
        const auto range=a.r[m.mesh];auto vertex=[&](unsigned n){return m.center-origin+scaled(a.v[a.i[n]].pos,m.size*.5f);};
        for(unsigned n=range.first;n<range.first+range.count;n+=3)apply(vertex(n),vertex(n+1),vertex(n+2));
    };
    float tailRadius=0;
    for(const auto& m:rig.mounts)if(m.joint==J::TailRotor){
        triangles(m,tail.pivot,[&](V3 p,V3 q,V3 t){tailRadius=std::max({tailRadius,len(p),len(q),len(t)});});
    }else if(m.joint==J::Rotor){
        triangles(m,m.pivot,[&](V3 p,V3 q,V3 t){
            auto r=bounds(p,q,t);const float h0=std::min({p.y,q.y,t.y}),h1=std::max({p.y,q.y,t.y}),h=std::max(-h0,h1);
            const float dr=r.z*vers+h*sn;
            int end=int((r.z+dr)/bin);if(end>=int(swept.size()))swept.resize(size_t(end)+1);
            for(int i=int(std::max(0.f,r.x-dr)/bin);i<=end;++i){
                float dh=std::min(r.z,(i+1)*bin+dr)*sn+h*vers;
                swept[i].low=std::min(swept[i].low,h0-dh);swept[i].high=std::max(swept[i].high,h1+dh);
            }
        });
    }
    V3 tailDelta=tail.pivot-hub;const float tr=len(xz(tailDelta));
    for(int i=0;i<int(swept.size());++i){
        const auto b=swept[i];if(b.low>b.high)continue;
        need(len(V2{std::max({0.f,i*bin-tr,tr-(i+1)*bin}),std::max({0.f,b.low-tailDelta.y,tailDelta.y-b.high})})>tailRadius,
             "tilted main disc can enter swept tail fan");
    }
    auto shell=[&](auto&& visit,V3 p,V3 q,V3 t,int depth)->void{
        const auto r=bounds(p,q,t);int end=std::min(int(swept.size())-1,int(r.z/bin));
        for(int i=int(std::max(collar,r.x)/bin);i<=end;++i){
            if(swept[i].low>std::max({p.y,q.y,t.y})||swept[i].high<std::min({p.y,q.y,t.y}))continue;
            // A long cowl face's conservative box can reach the disc without
            // the actual triangle touching it. Refine only ambiguous faces.
            need(depth<16,"swept main blade intersects fitted shell outside the bearing");
            if(dot(q-t,q-t)>dot(p-q,p-q))std::swap(t,p);
            if(dot(t-p,t-p)>dot(p-q,p-q))std::swap(t,q);
            const auto mid=(p+q)*.5f;visit(visit,p,mid,t,depth+1);visit(visit,mid,q,t,depth+1);break;
        }
    };
    for(const auto& m:rig.mounts)if(m.joint==J::Body)triangles(m,hub,[&](V3 p,V3 q,V3 t){shell(shell,p,q,t,0);});
}

// A left and right belt each register against their own road wheels, including
// negative travel. Exercise the separate studio assembly as well as roster kits.
void pairedGear(Kind k,Faction f){
    const auto* rig=rosterRig(k,f);const auto* studio=studioTankRig();
    float cycle=0;
    if(rig){if(const auto* belt=joint(*rig,J::Track))cycle=belt->cycle;}
    else if(studio)for(const auto& m:studio->mounts)if(m.joint==StudioJoint::Belt){cycle=m.cycle;break;}
    need(cycle>0,"missing two-track fitting");
    Unit u;u.kind=k;
    for(float sign:{-1.f,1.f}){
        u.treadBias={sign*cycle*.31f,-sign*cycle*.31f};auto p=sample(u,f,7);
        auto check=[&](const auto& m,bool belt,float radius){
            float d=m.side<0?u.treadBias.x:u.treadBias.z;
            if(belt){
                const int frame=int((d/m.cycle-std::floor(d/m.cycle))*m.frames);
                need((part(p,m.mesh)!=nullptr)==(m.frame==frame),"wrong belt direction or linked left/right shoes");return;
            }
            const Part* wheel=nullptr;float nearest=1.e5f;
            for(const auto& v:p)if(v.mesh==m.mesh&&len(v.center-m.center)<nearest){wheel=&v;nearest=len(v.center-m.center);}
            need(wheel&&len(rotate(*wheel,{0,-1,0})-V3{0,-std::cos(d/radius),-std::sin(d/radius)})<.001f,
                 "wheel/spoke advances against its own belt");
        };
        if(rig){for(const auto& m:rig->mounts)if(m.joint==J::Track||m.joint==J::Wheel)check(m,m.joint==J::Track,m.radius);}
        else for(const auto& m:studio->mounts)if(m.joint==StudioJoint::Belt||m.joint==StudioJoint::Wheel)check(m,m.joint==StudioJoint::Belt,m.size.y*.5f);
    }
}

// Cross a saddle: the left run climbs towards the rear, the right towards
// the front. A common rigid floor leaves the opposite two corners airborne.
void twistedBed(){
    World w;w.reset(10);std::vector<Tile> tiles(100,{2,Mat::Clay});
    for(int z=0;z<10;++z)for(int x=0;x<10;++x)
        tiles[z*10+x].height=2.f+.10f*std::clamp(x-4.5f,-1.5f,1.5f)*std::clamp(z-4.5f,-1.5f,1.5f);
    w.fillTerrain(tiles);
    Unit u;u.kind=Kind::Tank;Pose pose;pose.pos={5,5};pose.y=2;
    for(auto f:{Faction::NATO,Faction::China}){
        std::vector<Part> parts;vehicleParts(w,u,pose,f,0,0,parts);
        auto check=[&](const auto& m){
            const auto* p=part(parts,m.mesh);need(p,"missing loaded run on a twisted road");
            const auto up=rotate(*p,{0,1,0});
            need(-up.z*m.side>.025f&&std::abs(up.z)<.06f,"opposite track slopes did not take up the road twist");
        };
        if(auto r=rosterRig(u.kind,f)){
            for(const auto& m:r->mounts)if(m.joint==J::Track&&!m.frame)check(m);
        }else for(const auto& m:studioTankRig()->mounts)if(m.joint==StudioJoint::Belt&&!m.frame)check(m);
    }
}

// Depress all three probes on the left and the middle one on the right
// equally in aggregate. The deck stays level; an untouched intermediate
// station must still carry the left run instead of letting it sink.
void bridgedRut(const Atlas& atlas){
    World w;w.reset(10);Unit u;u.kind=Kind::Tank;Pose pose;pose.pos={5,5};pose.y=2;
    const std::vector<Tile> level(100,{2,Mat::Clay});
    auto depress=[&](float x,float z,float depth){
        const int vx=int((pose.pos.x+x)*BrickEdge-.5f),vz=int((pose.pos.z+z)*BrickEdge-.5f);
        for(int j=0;j<2;++j)for(int i=0;i<2;++i)w.terrainColumn(vx+i,vz+j,pose.y-depth,Mat::Clay);
    };
    for(auto f:{Faction::NATO,Faction::China}){
        w.fillTerrain(level);
        const auto* rig=rosterRig(u.kind,f);
        const V2 low=rig?rig->supportMin:V2{-.42f,-.68f},high=rig?rig->supportMax:V2{.42f,.68f};
        const float mid=.5f*(low.z+high.z);
        for(float z:{low.z,mid,high.z})depress(low.x,z,.0625f);
        depress(high.x,mid,.1875f);
        std::vector<Part> parts;vehicleParts(w,u,pose,f,0,0,parts);
        auto check=[&](const auto& mounts,auto wheel,float station){
            for(const auto& m:mounts)if(m.joint==wheel&&m.side<0&&std::abs(m.pivot.z-station)<.01f){
                const V2 axle=pose.pos+xz(m.pivot);
                need(std::abs(figureSupportHeight(w,axle)-pose.y)<.001f,"intermediate station is not on the undisturbed road");
                for(const auto& p:parts)if(p.mesh==m.mesh&&len(xz(p.center)-pose.pos-xz(m.center))<.01f){
                    need(floor(atlas,p)>=pose.y-.001f&&p.center.y>=pose.y+m.center.y-.002f,
                         "a lowered track buried a loaded wheel between grade probes");
                    return;
                }
            }
            need(false,"no loaded wheel at intermediate road station");
        };
        if(rig)check(rig->mounts,J::Wheel,-.276f);
        else check(studioTankRig()->mounts,StudioJoint::Wheel,.339f);
    }
    // The middle wheel nearly coincides with the pitch axis. When that
    // wheel first reaches its stop, the outer end must not jump upwards.
    auto leftRun=[&](int grains){
        w.fillTerrain(level);
        for(int z=32;z<39;++z)for(int x=35;x<39;++x){
            w.terrainColumn(x,z,2-grains/1024.f,Mat::Clay);
            w.terrainColumn(79-x,79-z,2-grains/1024.f,Mat::Clay);
        }
        std::vector<Part> parts;vehicleParts(w,u,pose,Faction::NATO,0,0,parts);
        for(const auto& m:studioTankRig()->mounts)if(m.joint==StudioJoint::Belt&&m.side<0&&!m.frame){
            const auto* p=part(parts,m.mesh);need(p,"missing left run over a diagonal dip");
            return rotate(*p,{0,1,0}).z;
        }
        throw std::runtime_error("missing studio belt");
    };
    float previous=leftRun(50);
    need(std::abs(previous)>.02f,"diagonal lanes did not flex the loaded run");
    for(int d=51;d<=70;++d){
        const float next=leftRun(d);
        need(std::abs(next-previous)<.003f,"a single height increment snapped the loaded run");
        previous=next;
    }
}

// Measure *advance*, not starting azimuth. Fixed actor offsets still leave
// two craft locked together for the whole flight. Sample the same undriven
// hover twice, with another actor drawn between, to catch mutable phase.
void flightLine(){
    constexpr auto f=Faction::NATO;
    for(auto k:{Kind::Heli,Kind::FPV,Kind::Recon,Kind::Loiter}){
        const auto& rig=*rosterRig(k,f);
        const auto* spindle=joint(rig,k==Kind::Heli||k==Kind::FPV?J::Rotor:J::Prop);
        need(spindle,"missing flight line spindle");
        Unit u;u.kind=k;u.id=53;
        auto start=sample(u,f,4),end=sample(u,f,4.09f);
        ++u.id;auto other=sample(u,f,4),later=sample(u,f,4.09f);
        --u.id;auto held=sample(u,f,4.09f);
        auto advance=[](const RosterMount& m,const auto& from,const auto& to){
            const auto *p=part(from,m.mesh),*q=part(to,m.mesh);
            need(p&&q,"spindle disappeared during hover");
            const V3 a=rotate(*p,{1,0,0}),b=rotate(*q,{1,0,0});
            return std::atan2(dot(cross(a,b),m.axis),dot(a,b));
        };
        const float swept=advance(*spindle,start,end);
        need(std::abs(swept-advance(*spindle,other,later))>.005f,"formation propellers remained phase locked");
        need(std::abs(advance(*spindle,end,held))<.0001f,"drawing another actor wound the held rotor");
        if(k==Kind::Heli){
            // With five identical sweeps, one blade spacing per fixed tick
            // looks like a stationary head even though the shaft turns.
            const auto five=Faction::Russia;
            const auto* rotor=joint(*rosterRig(k,five),J::Rotor);
            auto a=sample(u,five,4),b=sample(u,five,4+SimulationStep);
            need(std::abs(std::remainder(advance(*rotor,a,b),2*Pi/5))>.06f,"five-blade silhouette froze at fixed-tick cadence");
        }
        if(k==Kind::FPV)for(const auto& m:rig.mounts)if(m.joint==J::Rotor&&m.side!=spindle->side&&m.axis.y==spindle->axis.y)
            need(std::abs(swept-advance(m,start,end))>.005f,"diagonal quad rotors remained phase locked");
    }
}

void halfTickResponse(Game& g){
    constexpr auto f=Faction::NATO;
    auto body=[&](const Unit& u){
        const auto pose=g.pose(u);
        std::vector<Part> draw;vehicleParts(g.world,u,pose,f,0,1.f,draw);
        const auto* m=joint(*rosterRig(u.kind,f),J::Body);
        const auto* shell=part(draw,m->mesh);need(shell,"missing moving body");
        return *shell;
    };
    // The same legal diagonal loses more position precision on a large map.
    // Only the airborne pose is sampled here; no distant terrain is needed.
    auto nose=[&](float coordinate){
        Unit u;u.kind=Kind::Plane;u.previous.pos={coordinate,coordinate};
        u.previous.y=u.y=12;u.driveBlend=.37f;
        u.pos=u.previous.pos+norm(V2{5215,5096})*(SimulationStep*spec(u.kind).speed);
        return rotate(body(u),{0,0,1});
    };
    const V3 nearNose=nose(8),farNose=nose(1200);
    need(nearNose.y>.001f&&len(nearNose-farNose)<.0001f,"legal large-map stride reset the aircraft attitude");

    // After a reversal cancels the velocity spring the unsigned drive
    // envelope can still be decaying. It must not pitch a stopped nose down.
    for(auto kind:{Kind::FPV,Kind::Heli}){
        Unit stopped;stopped.kind=kind;stopped.y=stopped.previous.y=10;
        stopped.previous.driveBlend=.011f;stopped.driveBlend=.0069f;
        need(std::abs(rotate(body(stopped),{0,0,1}).y)<.0001f,"settled rotorcraft nodded forward again after braking");
    }

    // Remove support beneath the centre, but not beneath either tire path.
    // The same straight passage should put the cab at the same height and pitch.
    Unit u;u.kind=Kind::Jammer;u.pos={36.0625f,70.0625f};
    const float stride=SimulationStep*spec(u.kind).speed;
    u.previous.pos=u.pos-V2{0,stride};u.previous.driveBlend=u.driveBlend=1;
    u.previous.y=u.y=figureSupportHeight(g.world,u.pos);
    auto cab=[&](){
        u.groundStride=sampleGroundStride(g.world,u,f,stride);
        return body(u);
    };
    const auto supported=cab();
    g.world.set(int(u.pos.x*BrickEdge),int(u.y*BrickEdge)-1,int(u.pos.z*BrickEdge),Mat::Air);
    u.y=figureSupportHeight(g.world,u.pos);
    need(u.previous.y-u.y>.08f,"centre depression never reached the road");
    const auto straddling=cab();
    need(len(supported.center-straddling.center)<.0002f&&std::abs(supported.pitch-straddling.pitch)<.0002f,
         "cab took a bump from a depression between the tire paths");
}

void steeredContact(Game& g,Unit& u){
    const auto f=g.players[u.owner].faction;
    const auto& rig=*rosterRig(u.kind,f);
    auto draw=[&](const Pose& pose){
        std::vector<Part> parts;vehicleParts(g.world,u,pose,f,0,g.presentationTime(),parts);
        return parts;
    };
    // Sample either side of midtick. Follow an actual bottom point on the
    // rolling tire, not the projected centre velocity or an odometer field.
    const auto before=draw(g.pose(u));g.step(.01f);
    const auto pose=g.pose(u);const auto after=draw(pose);
    const auto* cab=joint(rig,J::Body);
    // The tires have already pressed ruts into the clay. Isolate the
    // departure load from the grade and engine vibration at this same pose.
    Pose coast=pose;coast.flex={};coast.turnBlend=0;
    const auto level=draw(coast);
    auto up=[&](const auto& parts){return rotate(*part(parts,cab->mesh),{0,1,0});};
    const auto lean=up(after)-up(level);
    need(lean.x<-.022f&&std::abs(lean.z)<.015f,"a sideways departure loaded the rear springs instead of the outside tires");
    bool inside=false;
    for(const auto& m:rig.mounts)if(m.joint==J::Steer){
        const auto& a=*part(before,m.mesh);const auto& b=*part(after,m.mesh);
        const V3 hubA=placed(a,m,m.pivot),hubB=placed(b,m,m.pivot);
        const V3 axle=rotate(a,{1,0,0}),forward=norm(cross(axle,{0,1,0}));
        const V3 bottom=cross(axle,forward)*m.radius;
        const V3 local{dot(bottom,axle),dot(bottom,rotate(a,{0,1,0})),dot(bottom,rotate(a,{0,0,1}))};
        const V3 tangent=norm(forward+cross(rotate(b,{1,0,0}),{0,1,0}));
        const float slide=dot(hubB+rotate(b,local)-hubA-bottom,tangent);
        need(std::abs(slide)<.0005f,"front tire slid along its steered heading");
        if(m.side>0)inside|=dot(hubB-hubA,tangent)>.0005f;
    }
    need(inside,"inside front wheel never rolled forward during departure");
}

void acceptedMotion(std::ostream& out){
    Game g;Config cfg;cfg.side=1;cfg.faction=Faction::China;cfg.climate=Climate::Clear;
    // Keep both HQs on live stamps, but separate the starts far enough
    // that the advancing opponent cannot interrupt the whole flight line.
    constexpr int edge=160;
    g.world.reset(edge);g.world.fillTerrain(std::vector<Tile>(edge*edge,{2,Mat::Clay}));g.world.freezeSurvey();
    g.deploy(cfg,{"Vehicle yard",{{48,80},{144,16}}});
    g.players[1].credits=0;
    auto it=std::find_if(g.units.begin(),g.units.end(),[](const auto& u){return u.owner==0&&u.kind==Kind::Tank;});
    need(it!=g.units.end(),"yard has no vehicle");auto& u=*it;u.pos=u.goal={43,74};u.y=2;u.yaw=u.turret=0;
    auto order=[&](Action action,V2 delta){
        Order o;o.action=action;o.units={u.id};o.point=u.pos+delta;
        const auto reply=g.issue(0,o);
        if(!reply.ok){
            out<<"  Yard "<<(action==Action::Move?"Move":"Stop")<<" at "<<g.time<<" s to ("<<o.point.x<<", "<<o.point.z<<"): ";
            throw std::runtime_error(reply.message);
        }
    };
    auto travel=[](float phase,V2 bias){return bias+V2{phase,phase};};
    const auto& rig=*rosterRig(u.kind,cfg.faction);V2 rails{};
    for(const auto& m:rig.mounts)if(m.joint==J::Track)(m.side<0?rails.x:rails.z)=m.pivot.x;
    g.step(.05f);
    auto tick=[&](V2 goal){
        order(Action::Move,goal);g.step(SimulationStep);auto before=u.previous,mid=g.pose(u);
        const auto delta=u.pos-before.pos;const float sweep=u.yaw-before.yaw;
        // Independently walk each fitted rail through the accepted poses and
        // measure longitudinal displacement on the ground at each substep.
        auto path=[&](float rail,float until){
            float sum=0;V2 last=V2{std::cos(before.yaw),-std::sin(before.yaw)}*rail;
            for(int n=1;n<=16;++n){float t=until*(n/16.f),a=before.yaw+sweep*t,am=a-sweep*until/32;
                V2 at=delta*t+V2{std::cos(a),-std::sin(a)}*rail;
                sum+=dot(at-last,{std::sin(am),std::cos(am)});last=at;}
            return sum;
        };
        V2 expected{path(rails.x,1),path(rails.z,1)},half{path(rails.x,.5f),path(rails.z,.5f)};
        V2 start=travel(before.travelPhase,before.treadBias);
        V2 got=travel(u.travelPhase,u.treadBias)-start;
        need(len(got-expected)<.0006f&&len(travel(mid.travelPhase,mid.treadBias)-start-half)<.0006f,
             "track travel or midtick interpolation disagrees with accepted hull poses");
        // Measure a spoke on the actual mid-tick Battle instance, against
        // its unrolled axle on the same sampled contact plane.
        Pose level=mid;level.travelPhase=0;level.treadBias={};
        std::vector<Part> actual,rest;
        vehicleParts(g.world,u,mid,cfg.faction,0,g.presentationTime(),actual);
        vehicleParts(g.world,u,level,cfg.faction,0,g.presentationTime(),rest);
        for(const auto& m:rig.mounts)if(m.joint==J::Wheel){
            const float d=m.side<0?start.x+half.x:start.z+half.z,angle=d/m.radius;
            const auto* shown=part(actual,m.mesh);const auto* axle=part(rest,m.mesh);
            need(shown&&axle&&len(rotate(*shown,{0,-1,0})-rotate(*axle,{0,-std::cos(angle),-std::sin(angle)}))<.006f,
                 "presented wheel is a tick ahead of its contact");
        }
        return got;
    };
    const V2 straight=tick({0,4}),right=tick({4,0}),left=tick({-4,0});
    need(straight.x>.15f&&std::abs(straight.x-straight.z)<.001f&&right.x>0&&right.z<0&&left.x<0&&left.z>0,
         "straight or opposed turns did not produce distinct signed travel");
    order(Action::Stop,{});g.step(SimulationStep);const auto parked=g.pose(u);
    need(parked.travelPhase==u.travelPhase&&len(parked.treadBias-u.treadBias)<.00001f,"stopped belts crept");
    // A newly collapsed beam occupies the swept clearance, not the ground.
    const int x=int(u.pos.x*BrickEdge),z=int(u.pos.z*BrickEdge);
    for(int dz=-9;dz<=9;++dz)for(int dx=-9;dx<=9;++dx)g.world.set(x+dx,22,z+dz,Mat::Concrete);
    need(len(tick({0,4}))==0&&len(u.pos-parked.pos)==0,"rejected stride wound a belt");
    // Restore a hovering aircraft into the same live controller for departure.
    u.kind=Kind::Heli;u.y=10;u.yaw=u.motion=u.driveBlend=u.turnBlend=0;
    order(Action::Move,{4,0});g.step(SimulationStep);
    const auto flying=g.pose(u);const float frozen=g.presentationTime();
    need(u.pos.x>u.previous.pos.x&&flying.discDrive.x>flying.driveBlend&&std::abs(flying.discDrive.z)<.001f,
         "head did not lead cabin on actual sideways departure");
    g.step(0);need(g.presentationTime()==frozen&&len(g.pose(u).discDrive-flying.discDrive)==0,"paused head advances");
    auto cabin=[&](const Pose& pose){
        std::vector<Part> p;vehicleParts(g.world,u,pose,cfg.faction,0,frozen,p);
        auto* shell=joint(*rosterRig(u.kind,cfg.faction),J::Body);
        return rotate(*part(p,shell->mesh),{0,1,0});
    };
    Pose straightAhead=flying;straightAhead.discDrive={};
    need(cabin(flying).x>cabin(straightAhead).x+.004f,"sideways departure tipped only the disc, not the following cabin");
    u.kind=Kind::FPV;
    need(cabin(flying).x>cabin(straightAhead).x+.01f,"quad ignored lateral velocity while slewing");
    u.kind=Kind::Heli;
    order(Action::Stop,{});g.step(2);need(len(g.pose(u).discDrive)==0,"halted head kept its translating lean");
    need(len(xz(cabin(g.pose(u))))<.001f,"braking left a permanent cabin lean at hover");
    halfTickResponse(g);
    g.players[u.owner].faction=Faction::NATO;
    const Id id=u.id;u=Unit{};u.id=id;u.kind=Kind::Jammer;u.hp=spec(u.kind).hp;
    u.pos=u.goal={39,70};u.y=2;u.previous={u.pos,u.y};
    order(Action::Move,{4,0});g.step(.095f); // 50 ms carry + 95 ms: 45% through the first stride
    steeredContact(g,u);
    // The front tire test leaves 55 ms of carry. Start each flight at a
    // boundary, then sample *displayed* axes inside the accepted strides.
    g.step(.045f);
    for(Kind kind:{Kind::Heli,Kind::FPV,Kind::Recon,Kind::Loiter}){
        u=Unit{};u.id=id;u.kind=kind;u.hp=spec(kind).hp;
        const V2 pad{39,70};const float height=kind==Kind::Heli?10.f:kind==Kind::FPV?7.f:9.f;
        u.pos=u.goal=pad;u.y=height;u.previous={pad,height};
        const auto f=g.players[u.owner].faction;
        const auto& kit=*rosterRig(kind,f);const auto* shell=joint(kit,J::Body);
        auto draw=[&](){
            need(g.unit(id)==&u&&u.kind==kind,"motion yard lost the staged aircraft");
            std::vector<Part> parts;
            vehicleParts(g.world,u,g.pose(u),f,0,g.presentationTime(),parts);
            const auto* p=part(parts,shell->mesh);need(p,"missing airborne body");
            return *p;
        };
        const auto centre=(kit.lo+kit.hi)*.5f;
        auto anchor=[&](){return placed(draw(),*shell,centre)-centre;};
        order(Action::Stop,{});g.step(1.1f);
        float low=1.e5f,high=-1.e5f;
        for(int i=0;i<12;++i){
            g.step(.2f);const V3 held=anchor();
            low=std::min(low,held.y);high=std::max(high,held.y);
            need(len(xz(held)-pad)<.0001f&&len(u.pos-pad)==0&&u.y==height,
                 "station keeping moved the route or circled a held position");
            g.step(0);need(len(anchor()-held)<.00001f,"paused altitude correction advanced");
        }
        need(high-low>.002f&&high-low<.065f,"held craft froze in space or bounced beyond a trim correction");
        if(kind==Kind::Recon||kind==Kind::Loiter)continue;
        auto lean=[&](){return rotate(draw(),{0,1,0});};
        order(Action::Move,{12,0});g.step(.15f);const auto side=lean();
        need(side.x>.055f&&std::abs(side.z)<.018f,"side departure leaned toward the nose before it had turned");
        order(Action::Stop,{});g.step(.30f);
        need(lean().x<-.012f,"braking lost the sideways course while yaw was still catching up");
        order(Action::Move,{0,12});g.step(.8f);
        need(lean().z>.10f,"airframe did not settle into forward flight");
        order(Action::Move,{0,-12});g.step(.1498f);
        const auto reverse=lean();
        need(reverse.z<-.11f,"equal-speed reversal kept the old forward trim");
        g.step(.0004f);
        need(len(lean()-reverse)<.008f,"lean jumped across the first reversing tick");
        g.step(.0998f);
    }
    out<<"  Accepted tread distances (L/R): straight "<<straight.x<<"/"<<straight.z<<", right "<<right.x<<"/"<<right.z
       <<", left "<<left.x<<"/"<<left.z<<"; bridge rejection and pause held.\n";
}
} // namespace
bool rosterPose(std::ostream& out){
    int kind=0,faction=0;
    try{
        Atlas atlas;
        for(faction=0;faction<int(Faction::Count);++faction)for(kind=0;kind<int(Kind::Count);++kind){
            auto k=Kind(kind);auto f=Faction(faction);
            if(k==Kind::Tank||k==Kind::Artillery)pairedGear(k,f);
            if(k==Kind::Tank&&f==Faction::NATO){need(studioTankRig()!=nullptr,"original M1 unavailable");continue;}
            auto* rig=rosterRig(k,f);need(rig,"required source kit absent");
            if(k==Kind::Heli)rotorEnvelope(atlas,*rig,f);
            if(afx::infantry(k)){
                need(joint(*rig,J::Foot)&&joint(*rig,J::Head),"figure lacks independent boots or head");
                if(k==Kind::Rifle&&f==Faction::NATO){stations(atlas,*rig);stoppedAtWall(atlas,*rig);survivorKit(*rig);}
            }else vehicles(atlas,k,f,*rig);
        }
        bridgedRut(atlas);
        twistedBed();flightLine();
        acceptedMotion(out);
        slope(atlas);
        independentMounts(atlas,out);plantedStride(atlas,out);
        remains(atlas);
        out<<"  Fitted roster: axle registration, disc clearance, banks, ground contact, separate member floors and stopped wrecks.\n";return true;
    }catch(const std::exception& e){out<<"  Roster pose [kind "<<kind<<", faction "<<faction<<"]: "<<e.what()<<'\n';return false;}
}
} // namespace fgcheck
