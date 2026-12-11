#include "app.hpp"
#include <fstream>
#include <ostream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;
void need(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
constexpr V2 lo{11,9},hi{22,22};
void order(Game& g,Action a,Id id,V2 p={}){Order o;o.action=a;o.units={id};o.point=p;auto reply=g.issue(0,o);if(!reply.ok)throw std::runtime_error(reply.message);}
int count(const Game& g){int n=0;g.surfaceMarks.visit(g.world,lo,hi,[&](const SurfaceMark&){++n;});return n;}
void tick(Game& g){g.step(SimulationStep);g.world.acknowledge();g.sounds.clear();g.world.effects.clear();}
void turningTires(World& w){
    // Each rear tyre has its own odometer. The outer side of a corner rolls
    // farther; simply offsetting two copies of the centreline fails this test.
    SurfaceMarks marks;Wheelpaths carry{};V2 at{24,12};float yaw=0;
    for(int i=0;i<10;++i){float next=yaw+.14f;V2 b=at+V2{std::sin((yaw+next)*.5f),std::cos((yaw+next)*.5f)}*.24f;
        marks.vehicleStep(w,Kind::Jammer,Faction::NATO,carry,at,b,yaw,next,i*.1f,.1f);at=b;yaw=next;}
    int inner=0,outer=0;bool bent=false;
    marks.visit(w,{21,9},{30,18},[&](const SurfaceMark& m){
        need(m.kind==ContactKind::Tire,"Tyres used a tracked-vehicle print");
        // Wheelpath centres describe concentric circles about the turn centre,
        // displaced by the rear axle's longitudinal offset.
        float r=len(m.pos-V2{24+.24f/(2*std::sin(.07f)),12});
        if(r>1.85f)++outer;else if(r<1.65f)++inner;else need(false,"Tyre cut across the median on the turn");
        bent|=m.yaw>.65f;
    });
    need(outer>=inner+3&&inner>=8&&bent,"Turn produced equal/straight wheelpaths");
}
#include "surface_receivers.inl"
}

bool surfaceMarks(std::ostream& out){
 try{
    out<<"  Contact sequence: deploy, Move, Stop, rain, snow, cut and repave.\n";
    using namespace vf;Game g;auto& w=g.world;constexpr int n=48;
    w.reset(n);w.fillTerrain(std::vector<Tile>(n*n,{2,Mat::Clay}));w.freezeSurvey();
    // A one-grain excavation traversable by both actors. Do not modify the
    // survey or stage prints: marks must come only from their issued moves.
    for(int x=11*8;x<22*8;++x)for(int z=13*8;z<15*8;++z)w.set(x,15,z,Mat::Air);
    for(auto& s:w.surface)s.wet=.46f;
    Config cfg;cfg.climate=Climate::Clear;MapInfo map;map.starts={{8,8},{40,40}};map.nodes={{26,26}};map.satelliteWorks={30,28};map.launchPad={26,29};
    g.deploy(cfg,std::move(map));Id squad=0,vehicle=0;
    for(auto& u:g.units)if(!u.owner&&(u.kind==Kind::Rifle||u.kind==Kind::Tank)){
        bool foot=u.kind==Kind::Rifle;(foot?squad:vehicle)=u.id;
        u.pos={foot?14.f:19.f,11.f};u.y=w.ground(u.pos);u.yaw=u.turret=0;order(g,Action::Stop,u.id);
    }
    need(squad&&vehicle,"Missing deployed section or ground vehicle");tick(g);tick(g);
    need(count(g)==0,"Deployment or standing put marks in the lane");
    order(g,Action::Move,squad,{14,20});order(g,Action::Move,vehicle,{19,20});
    std::array<float,5> startDistance{},firstPlant{};
    for(int j=0;j<5;++j)startDistance[j]=g.unit(squad)->squadState.walk.members[j].current.travelPhase;
    int bootN=0,pairs=0;std::array<int,5> last{},steps{};int scarFeet=0,scarL=0,scarR=0;
    for(int i=0;i<32;++i){tick(g);const auto& u=*g.unit(squad);float start=g.time-SimulationStep;
        g.surfaceMarks.visit(w,lo,hi,[&](const SurfaceMark& m){
            if(m.born<=start+.000001f||m.born>g.time+.00001f)return;
            bool scar=m.pos.z>13.2f&&m.pos.z<14.8f;
            if(scar)need(m.supportY<1.88f&&w.surveyedGround(m.pos)>1.99f,"Contact did not reach the excavated bed");
            if(m.kind==ContactKind::Tread){
                need(std::abs(std::abs(m.pos.x-19)-.351f)<.012f&&std::abs(m.yaw)<.003f,"Straight rut missed fitted left or right belt");
                if(m.pos.x<19)++pairs;if(scar)(m.pos.x<19?scarL:scarR)++;return;
            }
            need(m.kind==ContactKind::LeftBoot||m.kind==ContactKind::RightBoot,"Unexpected wheel in section");
            const int handed=m.kind==ContactKind::LeftBoot?-1:1;float t=sat((m.born-start)/SimulationStep);int member=-1;
            for(int j=0;j<u.members;++j){const auto& mbr=u.squadState.walk.members[j];auto p=afx::memberAt(mbr.previous,mbr.current,t);
                V2 f{std::sin(p.yaw),std::cos(p.yaw)},off=m.pos-p.pos;
                if(std::abs(dot(off,{f.z,-f.x})-handed*.066f)<.006f&&dot(off,f)>.17f&&dot(off,f)<.225f){
                    need(member==-1&&len(mbr.current.pos-mbr.previous.pos)>0&&std::abs(m.yaw-p.yaw)<.004f,"Boot did not belong to a single moving figure");member=j;
                }
            }
            need(member>=0&&2*m.halfLength<Pitch&&m.halfLength>2*m.halfWidth,"Missing, squad-centred or oversized sole");
            if(!steps[member]){
                const auto& mb=u.squadState.walk.members[member];
                float at=mb.previous.travelPhase+t*(mb.current.travelPhase-mb.previous.travelPhase);
                firstPlant[member]=(at-startDistance[member])/(.5f*gait::stride(member,false));
            }
            need(last[member]!=handed,"Repeated same heel for a moving figure");last[member]=handed;++steps[member];++bootN;scarFeet+=scar;
        });
    }
    for(auto nsteps:steps)need(nsteps>=7,"One moving formation member left no walking trail");
    // First *observed* heel imprints should not all land at the same point
    // in a step, even if the matching left/right boots alternate by member.
    int separated=0;
    for(int i=0;i<5;++i)for(int j=0;j<i;++j)
        separated+=std::abs(std::remainder(firstPlant[i]-firstPlant[j],1.f))>.22f;
    need(separated>=3,"The whole section launched into the same bound on its first Move");
    need(scarFeet>=8&&scarL>=6&&scarR>=6,"Tracks/individual feet did not continue through the scar");
    const V2 median{19,14};need(std::abs(w.terrainSupport(median)-1.875f)<.002f,"Centre of paired ruts was compacted");
    float rut=0;g.surfaceMarks.visit(w,{18.6f,13.4f},{18.7f,14.6f},[&](const SurfaceMark& m){if(m.kind==ContactKind::Tread)rut=std::max(rut,1.875f-w.terrainSupport(m.pos));});
    need(rut>.008f,"Wheelpaths left colour but no fine-ground compression");
    order(g,Action::Stop,squad);order(g,Action::Stop,vehicle);tick(g);
    const int held=count(g);SurfaceMark shoe{},tread{};
    g.surfaceMarks.visit(w,lo,hi,[&](const SurfaceMark& m){if(m.kind==ContactKind::LeftBoot)shoe=m;if(m.kind==ContactKind::Tread)tread=m;});
    const float dry=g.surfaceMarks.strength(shoe);g.setClimate(Climate::Rain);for(int i=0;i<8;++i)tick(g);const float rainy=g.surfaceMarks.strength(shoe);
    g.setClimate(Climate::Snow);for(int i=0;i<8;++i)tick(g);const float snowy=g.surfaceMarks.strength(shoe);
    need(count(g)==held&&snowy>0&&dry>rainy&&rainy-snowy>1.6f*(dry-rainy),"Stop created marks or snow failed to cover impressions faster than rain");
    // Several minutes of deposition can be integrated without a whole-world
    // fast-forward. Heavy ruts outlast boot relief; clearing cannot undo burial.
    g.surfaceMarks.step(20,g.air);need(!g.surfaceMarks.strength(shoe)&&g.surfaceMarks.strength(tread)>0,"Filled boot or deep rut had the wrong lifetime");
    g.surfaceMarks.step(1,Atmos{});need(!g.surfaceMarks.strength(shoe),"Clearing weather brought a buried print back");
    turningTires(w);
    // A reachable board above a shallow gap is the boot's support, not the
    // geological cap less than two grains below it. Do not emboss that soil.
    for(int z=15*8;z<18*8;++z)for(int x=28*8;x<29*8;++x){
        w.terrainColumn(x,z,2.05f,Mat::Clay);w.set(x,17,z,Mat::Wood);
    }
    SurfaceMarks deck;MemberPose a{{28.5f,15.5f},2.25f,0,0,1,0},b=a;
    for(int i=0;i<8;++i){b.pos.z+=.20f;b.travelPhase+=.20f;deck.memberStep(w,squad,Kind::Rifle,0,a,b,i*.1f,.1f);a=b;}
    need(deck.empty(),"Board-walking pressed the soil underneath a suspended deck");
    receiverProof(out);
    out<<"  48x48 clay field, 32 Move ticks: section heel strikes="<<bootN<<" across five members; left track patches="<<pairs
       <<", in cut (boot/left/right)="<<scarFeet<<'/'<<scarL<<'/'<<scarR<<", rut depth="<<rut
       <<". Stop + rain/snow: "<<held<<" local marks held, boot strength "<<dry<<" -> "<<rainy<<" -> "<<snowy<<".\n";return true;
 }catch(const std::exception& e){out<<"  Surface contacts: "<<e.what()<<'\n';return false;}
}
} // namespace fgcheck
