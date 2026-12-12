#include "aftermath_render.hpp"
#include <ostream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;
using J=RosterJoint;
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
const Part& piece(const std::vector<Part>& parts,const RosterMount& m){
    auto it=std::find_if(parts.begin(),parts.end(),[&](const Part& p){return p.mesh==m.mesh;});
    if(it==parts.end())throw std::runtime_error("Missing posed garment");return *it;
}
V3 rotated(const Part& p,V3 v){
    float c=std::cos(p.roll),s=std::sin(p.roll);v={c*v.x-s*v.y,s*v.x+c*v.y,v.z};
    c=std::cos(p.pitch);s=std::sin(p.pitch);v={v.x,c*v.y-s*v.z,s*v.y+c*v.z};
    c=std::cos(p.yaw);s=std::sin(p.yaw);return {c*v.x+s*v.z,v.y,-s*v.x+c*v.z};
}
// Measure two points on the moving bag relative to the shirt, not in the
// camera or walking-root frame (a rigid whole-figure sway would pass either).
V3 relative(const Part& chest,const Part& bag,float vertical){
    V3 v=bag.center+rotated(bag,{0,vertical,0})-chest.center;
    return {dot(v,rotated(chest,{1,0,0})),dot(v,rotated(chest,{0,1,0})),dot(v,rotated(chest,{0,0,1}))};
}
V3 garmentPoint(const Part& p,const RosterMount& m,V3 at){return p.center+rotated(p,at-m.center);}
// A waiting group should be able to look around independently, even
// though every shoe stays at its original position AND heading. Compare
// the head to its own shirt so turning a whole figure cannot pass.
void waitingLine(Game& g,std::ostream& out){
    Unit u;u.id=3;u.kind=Kind::Rifle;u.members=5;u.pos={6,6};u.y=2;
    const auto* rig=rosterRig(u.kind,Faction::China);
    require(rig,"Missing waiting-line rig");
    const RosterMount *head=nullptr,*shirt=nullptr,*shoe[2]{};
    for(const auto& m:rig->mounts){
        if(m.joint==J::Head)head=&m;
        if(m.joint==J::Spine&&(!shirt||m.center.z>shirt->center.z))shirt=&m;
        if(m.joint==J::Foot)shoe[m.side>0]=&m;
    }
    require(head&&shirt&&shoe[0]&&shoe[1],"Missing waiting-line garments");
    std::vector<Part> frame;
    auto draw=[&](float time){frame.clear();squadParts(g,u,Faction::China,0,time,frame,true);};
    auto at=[&](const RosterMount& m,V2 station)->const Part&{
        const Part* closest=nullptr;float distance=.22f;
        for(const auto& p:frame)if(p.mesh==m.mesh){
            const float d=len(xz(p.center)-station);
            if(d<distance){closest=&p;distance=d;}
        }
        if(!closest)throw std::runtime_error("Missing member of the waiting line");
        return *closest;
    };
    draw(0);
    Part planted[5][2];float low[5]{},high[5]{};
    for(int i=0;i<u.members;++i){
        const V2 station=g.memberPose(u,i).pos;
        for(int k=0;k<2;++k)planted[i][k]=at(*shoe[k],station);
        low[i]=high[i]=at(*head,station).yaw-at(*shirt,station).yaw;
    }
    float drift=0,fan=0;
    for(int n=1;n<=100;++n){
        draw(n*SimulationStep);
        float left=Pi,right=-Pi;
        for(int i=0;i<u.members;++i){
            const V2 station=g.memberPose(u,i).pos;
            for(int k=0;k<2;++k){
                const auto& now=at(*shoe[k],station);const auto& base=planted[i][k];
                drift=std::max(drift,len(now.center-base.center)+len(rotated(now,{0,0,.1f})-rotated(base,{0,0,.1f})));
            }
            const float yaw=at(*head,station).yaw,relativeYaw=yaw-at(*shirt,station).yaw;
            low[i]=std::min(low[i],relativeYaw);high[i]=std::max(high[i],relativeYaw);
            left=std::min(left,yaw);right=std::max(right,yaw);
        }
        fan=std::max(fan,right-left);
    }
    for(int i=0;i<u.members;++i)require(high[i]-low[i]>.38f,"Idle head remained locked to the shirt");
    require(drift<.0001f&&fan>.85f,"Waiting members slid a shoe or followed one shared gaze");
    out<<"  Standing line: widest simultaneous eye lines "<<fan<<" rad, maximum toe drift "<<drift<<".\n";
}
void stoppedLoad(Game& g,std::ostream& out){
    Unit u;u.id=13;u.kind=Kind::AntiTank;u.members=1;u.pos={5,5};u.y=2;
    const auto* rig=rosterRig(u.kind,Faction::NATO);
    const RosterMount *thigh[2]{},*shin[2]{},*shoe[2]{};
    for(const auto& m:rig->mounts){int k=m.side>0;
        if(m.joint==J::Thigh)thigh[k]=&m;if(m.joint==J::Shin)shin[k]=&m;if(m.joint==J::Foot)shoe[k]=&m;}
    auto& walk=u.squadState.walk;walk.kind=u.kind;walk.count=1;walk.anchor=u.pos;
    MemberPose start{u.pos,2,0,0,0,0};start.soles.fill({start.pos,0,0});
    float lowest=1,worstGap=0;
    // Interrupt the *opening* exchange at several distances, including
    // the long first support. Both shoes settle onto clay; the waistband
    // cannot descend to the ankle to disguise an unreachable trouser cuff.
    for(float cycle:{.35f,.40f,.44f,.48f,.52f,.57f}){
        MemberPose p=start;p.travelPhase=cycle*gait::stride(0,true);p.pos.z+=p.travelPhase;
        gait::eachHeel(u.id,u.kind,0,start,p,[&](int k,float,SolePlant hit,float){p.soles[k]=hit;});
        walk.members[0].previous=walk.members[0].current=p;
        std::vector<Part> parts;squadParts(g,u,Faction::NATO,0,1,parts,true);
        for(int k=0;k<2;++k){const auto& boot=piece(parts,*shoe[k]);
            const auto hip=garmentPoint(piece(parts,*thigh[k]),*thigh[k],thigh[k]->pivot);
            const auto ankle=garmentPoint(boot,*shoe[k],shoe[k]->pivot);
            const auto cuff=garmentPoint(piece(parts,*shin[k]),*shin[k],shoe[k]->pivot);
            lowest=std::min(lowest,hip.y-ankle.y);worstGap=std::max(worstGap,len(cuff-ankle));
            require(std::abs(boot.center.y-boot.half.y-2)<.002f,"Stopped opening boot floated above the lane");
        }
    }
    require(lowest>.14f&&worstGap<.001f,"Late opening step collapsed a hip or separated a boot from its cuff");
    out<<"  Interrupted loaded opening: minimum hip above ankle "<<lowest<<", cuff error "<<worstGap<<".\n";
}
// Compare opposite changes of pace at the same speed and phase. A bag
// swinging backwards on braking is easy to miss in the pitching body frame.
void loadTransfer(Game& g,Kind kind,const RosterMount& shirt,const RosterMount& bag,const RosterMount& shoe){
    Casualty c;c.kind=kind;c.faction=Faction::China;c.loss.actor=3;c.loss.member=0;
    const float stride=gait::stride(0,kind==Kind::AntiTank);
    const float strike=(3-gait::memberOffset(gait::actorOffset(c.loss.actor),0))*stride;
    MemberPose p{{6,6},2,0,strike+.16f*stride,.5f,0};
    p.soles[1]={{6,6-.16f*stride},0,strike};
    std::vector<Part> frame;
    auto sample=[&](float from,float to){
        c.loss.previous.speed=from;c.loss.current.speed=to;
        frame.clear();afx::departingMember(g,c,p,1,frame);
        const auto& chest=piece(frame,shirt);const auto& pack=piece(frame,bag);
        return relative(chest,pack,-pack.half.y).z-relative(chest,pack,pack.half.y).z;
    };
    const float push=sample(0,1);
    const auto planted=piece(frame,shoe);
    const float arrest=sample(1,0);
    require(arrest>push+.01f,"Bag bottom did not swing forward relative to its straps on a hard stop");
    require(len(piece(frame,shoe).center-planted.center)<.0001f,"Change of pace pulled the flat supporting boot");
}
// Sample actual outsole vertices through heel strike, flat support and
// toe-off. A box can appear grounded while the rounded leather floats.
void rollingContact(Game& g,const std::vector<MeshVertex>& vertices,const std::vector<uint32_t>& indices,
                    const std::vector<MeshRange>& ranges,std::ostream& out){
    float gap=0,slip=0,drift=0,shortest=1;
    float skim=0,rebound=0;
    auto leather=[&](const Part& p,int index){
        const V3 q=vertices[index].pos;
        return p.center+rotated(p,{q.x*p.half.x,q.y*p.half.y,q.z*p.half.z});
    };
    auto lowest=[&](const Part& p){
        const auto& r=ranges[p.mesh];V3 low{0,1.e4f,0};int contact=-1;
        for(unsigned j=r.first;j<r.first+r.count;++j){
            const V3 point=leather(p,indices[j]);
            if(point.y<low.y){low=point;contact=int(indices[j]);}
        }
        return std::pair{low,contact};
    };
    for(bool loaded:{false,true}){
        Unit u;u.id=3;u.kind=loaded?Kind::AntiTank:Kind::Rifle;u.members=1;u.pos={5,5};u.y=2;
        auto& walk=u.squadState.walk;walk.kind=u.kind;walk.count=1;walk.anchor=u.pos;
        auto& wearer=walk.members[0];wearer.identity=loaded?0:4; // longer free stride vs longer double support
        const auto* rig=rosterRig(u.kind,Faction::NATO);
        const RosterMount *shoe[2]{},*belt=nullptr;
        for(const auto& m:rig->mounts){
            if(m.joint==J::Foot)shoe[m.side>0]=&m;
            if(m.joint==J::Pelvis)belt=&m;
        }
        require(shoe[0]&&shoe[1]&&belt,"Missing lower-body garments");
        const float stride=gait::stride(wearer.identity,loaded),stance=gait::stance(loaded);
        const float seed=gait::memberOffset(gait::actorOffset(u.id),wearer.identity);
        std::vector<Part> parts;
        auto boots=[&](float cycle,float speed){
            const MemberPose start{u.pos,2,0,0,0,0};
            MemberPose p=start;p.travelPhase=(cycle-seed)*stride;p.pos.z+=p.travelPhase;p.speed=speed;
            gait::eachHeel(u.id,u.kind,wearer.identity,start,p,[&](int k,float,SolePlant hit,float){p.soles[k]=hit;});
            wearer.previous=wearer.current=p;parts.clear();squadParts(g,u,Faction::NATO,0,1,parts,true);
            return std::array<Part,2>{piece(parts,*shoe[0]),piece(parts,*shoe[1])};
        };
        for(int side=0;side<2;++side){
            const float strike=side?3.f:3.5f;
            for(float speed:{.5f,1.f}){
                int pivot=-1;float planted=0;
                for(int n=0;n<40;++n){
                    const auto p=boots(strike+stance*((n+.5f)/40),speed)[side];
                    const auto [low,contact]=lowest(p);
                    gap=std::max(gap,std::abs(low.y-2));
                    // The centre must move while the heel lifts. The same
                    // patch of leather, while it bears weight, must not.
                    if(contact!=pivot){pivot=contact;planted=low.z;}
                    else slip=std::max(slip,std::abs(low.z-planted));
                }
            }
            // At full extension the longest stride used to skim a heel
            // forward along the clay and bounce the belt before loading
            // that leg. Follow the same leather point to its landing.
            if(!loaded){
                const auto landed=boots(strike,1)[side];
                float trough=1.e4f;
                for(int n=-12;n<=5;++n){
                    const auto p=boots(strike+n*.005f,1)[side];
                    const float height=piece(parts,*belt).center.y;
                    trough=std::min(trough,height);
                    rebound=std::max(rebound,height-trough);
                    if(n>=0)continue;
                    const auto [low,contact]=lowest(p);
                    if(low.y<2.004f)skim=std::max(skim,len(xz(leather(landed,contact)-low)));
                }
            }
            // Interrupt the return while the other boot is flat. The
            // moving shoe should set down under the wearer, not freeze
            // at full extension or tow its opposite number along with it.
            const float interrupted=strike+stance+.32f*(1-stance);
            const auto moving=boots(interrupted,1),rest=boots(interrupted,0);
            const float gain=std::abs(moving[side].center.z-moving[1-side].center.z)-
                             std::abs(rest[side].center.z-rest[1-side].center.z);
            shortest=std::min(shortest,gain);
            require(std::abs(rest[side].center.y-rest[side].half.y-2)<.001f,"Interrupted swing did not settle");
            for(float speed:{.7f,.4f,.1f,0.f})
                drift=std::max(drift,len(boots(interrupted,speed)[1-side].center-moving[1-side].center));
        }
    }
    out<<"  Rolling tread: maximum leather gap "<<gap<<", slip "<<slip<<", halt drift "<<drift
       <<", minimum step gathered "<<shortest<<".\n";
    out<<"  Long-stride heel approach: near-floor travel "<<skim<<", pre-load belt rebound "<<rebound<<".\n";
    require(gap<.0005f&&slip<.0005f,"Curved outsole slipped or lost contact during heel or toe roll");
    require(drift<.0005f&&shortest>.035f,"Stopping mid-return dragged the supporting boot or left the legs split");
    require(skim<.010f&&rebound<.002f,"Long stride skated into the print or bounced the hips before taking weight");
}
void clippedPlant(Game& g,const std::vector<MeshVertex>& v,const std::vector<uint32_t>& ix,
                  const std::vector<MeshRange>& ranges,std::ostream& out){
    Unit u;u.kind=Kind::Rifle;u.members=1;u.id=7;u.pos={5.2f,5.80f};u.y=2;
    auto& walk=u.squadState.walk;walk.kind=u.kind;walk.count=1;walk.anchor=u.pos;
    const auto* rig=rosterRig(u.kind,Faction::NATO);const RosterMount* shoe=nullptr;
    for(const auto& m:rig->mounts)if(m.joint==J::Foot&&m.side>0)shoe=&m;
    float strike=(2-gait::memberOffset(gait::actorOffset(u.id),0))*gait::stride(0,false);
    auto pose=[&](float after){return MemberPose{u.pos+V2{after,0},2,.27f,strike+after,.6f,0};};
    const auto from=pose(-.05f);auto plant=pose(.05f);
    gait::eachHeel(u.id,u.kind,0,from,plant,[&](int k,float,SolePlant hit,float){plant.soles[k]=hit;});
    require(plant.soles[1].travel>0,"Sideways pass did not cross a right heel strike");
    auto sample=[&](float after){auto p=pose(after);p.soles=plant.soles;walk.members[0].previous=walk.members[0].current=p;
        std::vector<Part> parts;squadParts(g,u,Faction::NATO,0,1,parts,true);return Part(piece(parts,*shoe));};
    auto toe=[&](const Part& boot){const auto r=ranges[boot.mesh];float z=-1e4f;
        for(unsigned n=r.first;n<r.first+r.count;++n){V3 p=v[ix[n]].pos;
            z=std::max(z,boot.center.z+rotated(boot,{p.x*boot.half.x,p.y*boot.half.y,p.z*boot.half.z}).z);}return z;};
    const float open=toe(sample(.10f));
    for(int x=39;x<=46;++x)for(int y=16;y<31;++y)g.world.set(x,y,48,Mat::Brick);
    const Part a=sample(.10f),b=sample(.14f);const float drift=len(a.center-b.center);
    require(open>6.015f&&toe(a)<6.001f&&toe(a)>5.98f&&std::abs(a.center.y-a.half.y-2)<.002f,
            "Wall test did not actually shorten a grounded toe against the brick");
    require(drift<.0005f,"World-planted boot slid along the wall as its wearer passed sideways");
    SurfaceMarks marks;
    marks.memberStep(g.world,u.id,u.kind,0,from,plant,0,SimulationStep);
    float miss=1;int count=0;
    marks.visit(g.world,{4,5},{6,7},[&](const SurfaceMark& mark){
        require(mark.kind==ContactKind::RightBoot&&std::abs(mark.yaw-a.yaw)<.001f,
                "Wall-side imprint belongs to the wrong foot or heading");
        miss=len(mark.pos-xz(a.center));++count;
        require(g.world.terrainSupport(mark.pos)<1.999f&&g.world.surveyedGround(mark.pos)==2.f,
                "A wall-side shoe missed the live clay or disturbed the survey");
    });
    require(count==1&&miss<.004f,"Shortened strike pressed at its nominal reach or at the walker root");
    out<<"  Wall-side plant: shortened toe by "<<open-toe(a)<<" with stance drift "<<drift
       <<" over .04 sideways travel; imprint error "<<miss<<".\n";
}
void brickStance(Game& g,const std::vector<MeshVertex>& vertices,const std::vector<uint32_t>& indices,
                 const std::vector<MeshRange>& ranges,std::ostream& out){
    for(int z=64;z<72;++z)for(int x=40;x<56;++x)for(int y=16;y<18;++y)g.world.set(x,y,z,Mat::Brick);
    Unit u;u.kind=Kind::Rifle;u.members=1;u.id=7;
    auto& walk=u.squadState.walk;walk.kind=u.kind;walk.count=1;
    const auto* rig=rosterRig(u.kind,Faction::NATO);
    const RosterMount *shoe[2]{},*shin[2]{},*thigh[2]{};
    for(const auto& m:rig->mounts){
        const int k=m.side>0;
        if(m.joint==J::Foot)shoe[k]=&m;
        if(m.joint==J::Shin)shin[k]=&m;
        if(m.joint==J::Thigh)thigh[k]=&m;
    }
    const float stride=gait::stride(0,false);
    const float strike=(2-gait::memberOffset(gait::actorOffset(u.id),0))*stride;
    float cuffGap=0,groundGap=0,lowest=1;
    std::vector<Part> parts;
    // Start both approaches just short of the edge. Populate the prior
    // opposite heel too: testing just a pose without its history misses
    // the short plant left behind half a stride later.
    for(float lip:{8.f,9.f})for(float before:{.085f,.17f}){
        auto pose=[&](float after){
            const V2 p{6,lip-before+after};
            return MemberPose{p,figureSupportHeight(g.world,p),0,strike+after,.8f,0};
        };
        const auto previous=pose(-.6f*stride);
        for(int tick=0;tick<80;++tick){
            auto p=pose(stride*gait::stance(false)*((tick+.5f)/80));
            gait::eachHeel(u.id,u.kind,0,previous,p,[&](int k,float,SolePlant hit,float){p.soles[k]=hit;});
            require(p.soles[0].travel>0&&p.soles[1].travel>0,"Brick crossing omitted a heel record");
            u.pos=walk.anchor=p.pos;u.y=p.y;walk.members[0].previous=walk.members[0].current=p;
            parts.clear();squadParts(g,u,Faction::NATO,0,1,parts,true);
            for(int k=0;k<2;++k){
                const auto& boot=piece(parts,*shoe[k]);
                const V3 ankle=garmentPoint(boot,*shoe[k],shoe[k]->pivot);
                const V3 cuff=garmentPoint(piece(parts,*shin[k]),*shin[k],shoe[k]->pivot);
                const V3 hip=garmentPoint(piece(parts,*thigh[k]),*thigh[k],thigh[k]->pivot);
                cuffGap=std::max(cuffGap,len(cuff-ankle));
                if(!k)continue; // the opposite leg is allowed to swing
                lowest=std::min(lowest,hip.y-ankle.y);
                const auto& r=ranges[boot.mesh];V3 low{0,1.e4f,0};
                for(unsigned j=r.first;j<r.first+r.count;++j){
                    const V3 q=vertices[indices[j]].pos;
                    const V3 at=boot.center+rotated(boot,{q.x*boot.half.x,q.y*boot.half.y,q.z*boot.half.z});
                    if(at.y<low.y)low=at;
                }
                groundGap=std::max(groundGap,std::abs(low.y-figureSupportHeight(g.world,xz(low))));
            }
        }
    }
    require(cuffGap<.001f&&lowest>.10f,"Crossing a two-course step detached a cuff or collapsed the planted leg");
    require(groundGap<.001f,"A released support boot missed the live tread");
    out<<"  Two-course stance up/down: cuff error "<<cuffGap<<", tread error "<<groundGap<<", lowest hip "<<lowest<<".\n";
}
// Exercise the real controller: turn across a planted sole, interrupt the
// first steps, then resume toward a different point. Absolute shoe centres
// and headings come from the displayed mesh, not from the walk solver.
void turningLaunch(std::ostream& out){
    Game g;g.world.reset(48);g.world.fillTerrain(std::vector<Tile>(48*48,{2,Mat::Clay}));g.world.freezeSurvey();
    Config cfg;cfg.climate=Climate::Clear;MapInfo map;map.starts={{8,8},{40,40}};map.nodes={{26,26}};
    map.satelliteWorks={30,28};map.launchPad={26,29};g.deploy(cfg,std::move(map));
    Id id=0;
    for(auto& u:g.units)if(!u.owner&&u.kind==Kind::Rifle){
        id=u.id;u.pos={14,18};u.y=2;u.members=1;u.yaw=u.turret=0;break;
    }
    require(id,"No infantry slot for turning launch");
    auto order=[&](Action action,V2 target){Order o;o.units={id};o.action=action;o.point=target;
        require(g.issue(0,o).ok,"Turn/stop order rejected");};
    order(Action::Stop,{});g.step(2*SimulationStep);
    const auto* rig=rosterRig(Kind::Rifle,Faction::China);const RosterMount* boots[2]{};
    for(const auto& m:rig->mounts)if(m.joint==J::Foot)boots[m.side>0]=&m;
    auto shoes=[&](){std::vector<Part> p;squadParts(g,*g.unit(id),Faction::China,0,g.presentationTime(),p,true);
        return std::array<Part,2>{piece(p,*boots[0]),piece(p,*boots[1])};};
    const auto initial=shoes();const int support=initial[1].center.z>initial[0].center.z;
    order(Action::Move,{19,20});float drift=0,turned=0;bool sawPlant=false;
    for(int i=0;i<60;++i){
        g.step(.01f);const auto p=g.memberPose(*g.unit(id),0);
        if(p.travelPhase>.02f&&p.travelPhase<.09f){
            const auto sole=shoes()[support];drift=std::max(drift,len(xz(sole.center)-xz(initial[support].center)));
            require(std::abs(std::remainder(sole.yaw-initial[support].yaw,2*Pi))<.015f,"Root rotation twisted the loaded shoe");
            turned=std::max(turned,std::abs(p.yaw));
        }
        if(p.soles[1-support].travel>0&&p.travelPhase>p.soles[1-support].travel+.025f){sawPlant=true;break;}
    }
    require(turned>.12f&&drift<.003f&&sawPlant,"Crosswise first step failed to leave a fixed supporting sole");
    order(Action::Stop,{});g.step(3*SimulationStep);
    const auto stopped=shoes();const auto stop=g.memberPose(*g.unit(id),0);
    g.step(.04f);const auto held=shoes();
    for(int k=0;k<2;++k)require(len(held[k].center-stopped[k].center)<.0001f,"Stopped turn moved an already planted shoe");
    // Resume across the planted side, not along its old direction. Watch the
    // last struck shoe for a small but real root translation before toe-off.
    int loaded=stop.soles[1].travel>stop.soles[0].travel?1:0;
    order(Action::Move,stop.pos+V2{.8f,4});float resumed=0,slide=0;
    for(int i=0;i<40;++i){g.step(.004f);auto p=g.memberPose(*g.unit(id),0);
        const float d=p.travelPhase-stop.travelPhase;if(d>.033f)break;
        if(d>0){resumed=d;slide=std::max(slide,len(xz(shoes()[loaded].center)-xz(stopped[loaded].center)));}
    }
    require(resumed>.012f&&slide<.009f,"Interrupted turn reset or dragged the last planted shoe on restart");
    out<<"  Crosswise launch: root turned "<<turned<<" rad over fixed shoe (drift "<<drift
       <<"); Stop/restart translated "<<resumed<<" with "<<slide<<" stance drift.\n";
}
}

bool gaitStudy(std::ostream& out){
 try {
    std::vector<MeshVertex> vertices;std::vector<uint32_t> indices;std::vector<MeshRange> ranges;
    unitMeshAtlas(vertices,indices,ranges);
    Game g;g.players.resize(1);g.world.reset(12);g.world.fillTerrain(std::vector<Tile>(144,{2,Mat::Clay}));
    g.world.freezeSurvey();
    waitingLine(g,out);
    float worstSpread=0,worstDrift=0,worstMark=0,leastBag=1;
    for(Kind k:{Kind::Rifle,Kind::AntiTank}){
        const auto* rig=rosterRig(k,Faction::China);require(rig,"Missing fitted infantry asset");
        const RosterMount *boots[2]{},*shirt=nullptr,*bag=nullptr;
        for(const auto& m:rig->mounts){
            if(m.joint==J::Foot)boots[m.side>0]=&m;
            if(m.joint==J::Spine){if(!bag||m.center.z<bag->center.z)bag=&m;if(!shirt||m.center.z>shirt->center.z)shirt=&m;}
        }
        require(boots[0]&&boots[1]&&shirt&&shirt!=bag,"Missing fitted pair of boots, shirt or bag");
        loadTransfer(g,k,*shirt,*bag,*boots[1]);
        for(Id id:{3u,41u})for(int i=0;i<(k==Kind::Rifle?5:3);++i){
            Unit u;u.kind=k;u.members=1;u.id=id;u.pos={6,6};u.y=2;
            auto& w=u.squadState.walk;w.anchor=u.pos;w.kind=k;w.count=1;
            auto& m=w.members[0];m.identity=int8_t(i);
            auto pose=[&](float d,float speed){return MemberPose{{6,6+d},2,0,d,speed,0};};
            auto sample=[&](float d,float speed){m.previous=m.current=pose(d,speed);std::vector<Part> p;
                squadParts(g,u,Faction::China,0,1,p,true);return p;};
            const auto rest=sample(0,0);const float shoe=boots[1]->size.z;
            const float spread=std::abs(piece(rest,*boots[1]).center.z-piece(rest,*boots[0]).center.z);
            worstSpread=std::max(worstSpread,spread);
            require(spread<shoe,"A newly deployed person's fore-aft stance is longer than one boot");
            // The imprint itself tells us who steps first and when. Check the
            // OTHER boot across the takeoff, and the actual arriving boot over
            // its mark, using the live roster and two different actor seeds.
            SurfaceMarks marks;marks.memberStep(g.world,id,k,i,pose(0,0),pose(.5f,1),0,.5f);
            SurfaceMark first{};first.born=1;marks.visit(g.world,{5,5},{7,7},[&](const SurfaceMark& hit){if(hit.born<first.born)first=hit;});
            require(first.born<.5f,"Missing first physical heel strike");
            const int swing=first.kind==ContactKind::RightBoot;
            for(float fraction:{.20f,.42f,.65f}){
                const auto step=sample(first.born*fraction,fraction);
                const auto& stance=piece(step,*boots[1-swing]);
                const auto drift=len(xz(stance.center)-xz(piece(rest,*boots[1-swing]).center));
                worstDrift=std::max(worstDrift,drift);
                require(drift<.002f,"Grounded boot slid while the first foot advanced");
                if(fraction==.65f)require(piece(step,*boots[swing]).center.y>stance.center.y+.02f,"First shoe advanced without lifting clear");
            }
            const auto at=sample(first.born,1);
            const float miss=len(xz(piece(at,*boots[swing]).center)-first.pos);
            worstMark=std::max(worstMark,miss);require(miss<shoe*.34f,"First shoe landed away from its actual imprint");
            // The moving load pivots near its straps. Over the next two steps
            // the bottom should travel farther relative to the shirt than the
            // upper lip does. Checking displacement rejects a rigid backpack.
            const float size=piece(at,*bag).half.y;
            const auto compare=[&](const std::vector<Part>& p,float dy){return relative(piece(p,*shirt),piece(p,*bag),dy);};
            V3 top=compare(at,size),bottom=compare(at,-size);float maxTop=0,maxBottom=0;
            for(int j=1;j<=16;++j){auto frame=sample(first.born+j*.047f,1);
                maxTop=std::max(maxTop,len(compare(frame,size)-top));maxBottom=std::max(maxBottom,len(compare(frame,-size)-bottom));}
            leastBag=std::min(leastBag,maxBottom);
            require(maxBottom>.015f&&maxTop<.72f*maxBottom,"The carried load didn't settle around its retained shoulder attachment");
        }
    }
    rollingContact(g,vertices,indices,ranges,out);
    stoppedLoad(g,out);clippedPlant(g,vertices,indices,ranges,out);
    brickStance(g,vertices,indices,ranges,out);
    turningLaunch(out);
    out<<"  First steps of rifle and support wearers: max rest fore-aft spread "<<worstSpread
       <<", supporting boot drift "<<worstDrift<<", first heel-mark error "<<worstMark
       <<", minimum bag-bottom travel relative to shirt "<<leastBag<<" scene units.\n";
    return true;
 }catch(const std::exception& e){out<<"  Gait study: "<<e.what()<<'\n';return false;}
}
} // namespace fgcheck
