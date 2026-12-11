#include "world.hpp"
#include <ostream>

namespace fgcheck {
namespace {
using namespace vf;
struct Checks {
    std::ostream& out;bool ok=true;
    void require(bool value,const char* problem) {if(!value){ok=false;out<<"  Street life: "<<problem<<'\n';}}
};
struct Profile {
    std::array<int,int(Mat::Count)> material{};
    int lowX=256,highX=-1,lowZ=256,highZ=-1;float height=0;
    float length() const {return (highZ-lowZ+1)*Pitch;}
    float width() const {return (highX-lowX+1)*Pitch;}
};
Profile profile(const World& w,V2 center,float floor) {
    Profile p;
    for(int z=int((center.z-2)*8);z<int((center.z+2)*8);++z)for(int x=int((center.x-2)*8);x<int((center.x+2)*8);++x)
        for(int y=int(floor*8);y<int((floor+2)*8);++y) {
            Mat m=w.get(x,y,z);if(m==Mat::Air)continue;
            ++p.material[int(m)];p.lowX=std::min(p.lowX,x);p.highX=std::max(p.highX,x);
            p.lowZ=std::min(p.lowZ,z);p.highZ=std::max(p.highZ,z);p.height=std::max(p.height,(y+1)*Pitch-floor);
        }
    return p;
}
void yard(Checks& c) {
    World w;constexpr int n=27;constexpr float grade=2.f;
    w.reset(n);w.fillTerrain(std::vector<Tile>(n*n,{grade,Mat::Aggregate}));
    V2 hatch{3,5},estate{8,5},delivery{13,5},ajar{18,5},burnt{23,5};
    w.prop(Prop::ParkedCar,hatch,0,3);w.prop(Prop::ParkedCar,estate,0,1);w.prop(Prop::ParkedCar,delivery,0,2);
    w.prop(Prop::ParkedCar,ajar,0,12);w.prop(Prop::Wreck,burnt,0,3);
    auto h=profile(w,hatch,grade),e=profile(w,estate,grade),d=profile(w,delivery,grade),o=profile(w,ajar,grade),b=profile(w,burnt,grade);
    c.require(e.length()>h.length() && d.height>h.height+2*Pitch && o.width()>h.width()+Pitch,
              "the long estate, high-roof delivery and unlatched door lost their physical profiles");
    for(const Profile* p:{&h,&e,&d,&o})c.require(p->material[int(Mat::Glass)]>0 && p->material[int(Mat::Fabric)]>0,
              "a parked passenger compartment has no real glazing or seat backs");
    auto sight=[&](V2 q){return w.castView({{q.x+.20f,grade+2,q.z-.35f},{0,-1,0}},2,false,{},Biome::City,0);};
    auto roof=sight(hatch);
    auto shoulder=w.castView({{hatch.x+.245f,grade+2,hatch.z-.50f},{0,-1,0}},2,false,{},Biome::City,0);
    c.require(shoulder.hit&&shoulder.point.y>grade+.81f,"an intact rear roof shoulder shows a hole at its panel seam");
    for(float side:{-1.f,1.f}){
        auto hub=w.castView({{estate.x+side*1.3f,grade+.172f,estate.z-.88f},{-side,0,0}},1.5f,false,{},Biome::City,0);
        c.require(hub.hit&&hub.material==Mat::Steel,"a rear wheel has no visible steel hub backed by surviving cells");
    }
    auto across=[&](V2 q,float y,float z,float reach,bool survey=false){
        return w.castView({{q.x+1.f,grade+y,q.z+z},{-1,0,0}},reach,survey,{},Biome::City,0);
    };
    // A burned-out car can retain its roof. In the photographs what matters
    // is daylight through BOTH side windows and above the bare wheel.
    auto opening=across(burnt,.602f,.021f,1.9f);
    constexpr float toOuterTub=.64f; // stop outside the inboard floor pan
    auto arch=across(burnt,.334f,.79f,toOuterTub),barrel=across(burnt,.151f,.79f,toOuterTub),burntRoof=sight(burnt);
    c.require(roof.hit && burntRoof.material==Mat::Steel && burntRoof.point.y>grade+.67f &&
              !opening.hit && !arch.hit && barrel.material==Mat::Steel &&
              !b.material[int(Mat::Glass)] && !b.material[int(Mat::Fabric)] && b.material[int(Mat::Char)]>0,
              "burned body lost the sightline across the empty cabin or the open well above the loaded steel rim");
    V2 stop{5,12};constexpr float yaw=.35f;V2 front{std::sin(yaw),std::cos(yaw)},right{front.z,-front.x};
    w.prop(Prop::BusStop,stop,yaw,9);w.prop(Prop::Refuse,{11,12},.21f,31);w.prop(Prop::Crates,{16,12},-.34f,94);
    c.require(w.ground(stop)==grade && w.passable(stop+front*1.30f,true),"the shelter blocks the boarding approach");
    auto crate=profile(w,{16,12},grade),bin=profile(w,{11,12},grade);
    c.require(crate.material[int(Mat::Wood)]>0 && bin.material[int(Mat::Char)]>0 && bin.material[int(Mat::Fabric)]>0,
              "empty crates, sacks or bin lid are missing from editable street clutter");
    V2 hedge{5,19},heath{11,19},salt{17,19};w.prop(Prop::Hedge,hedge,0,331);w.prop(Prop::Heath,heath,0,331);w.prop(Prop::Saltbush,salt,0,331);
    auto row=profile(w,hedge,grade),low=profile(w,heath,grade),dry=profile(w,salt,grade);
    c.require(row.width()>row.length()*1.65f && low.height+2*Pitch<=row.height && dry.material[int(Mat::Leaf)]>0 &&
              row.material[int(Mat::Leaf)]>row.material[int(Mat::Wood)],"the hedge and prostrate scrub no longer have separate low growth habits");
    for(int z=17;z<=20;++z)for(int x=9;x<=13;++x)w.surface[x+z*n].wet=.96f;
    w.ignite(hedge,1);w.ignite(heath,1);
    c.require(w.conditions(hedge).fire>0 && !w.conditions(heath).fire,"dry hedge is inert or a saturated heath ignites on bare aggregate");
    w.freezeSurvey();
    Ray through{{stop.x+front.x*1.6f,grade+1.09f,stop.z+front.z*1.6f},{-front.x,0,-front.z}};
    // Clear only the material controlling the near front barrel. Its analytic
    // face must disappear with it; the opposite wheel and original survey stay.
    const Ray otherWheel{{burnt.x-1.f,grade+.151f,burnt.z+.79f},{1,0,0}};
    auto other=w.castView(otherWheel,toOuterTub,false,{},Biome::City,0);
    for(int x=int((burnt.x+.30f)*8);x<=int((burnt.x+.50f)*8);++x)
        for(int z=int((burnt.z+.60f)*8);z<=int((burnt.z+.98f)*8);++z)
            for(int y=int(grade*8);y<int((grade+.32f)*8);++y)
                if(w.get(x,y,z)==Mat::Steel)w.set(x,y,z,Mat::Air);
    auto liveHub=across(burnt,.151f,.79f,toOuterTub),surveyHub=across(burnt,.151f,.79f,toOuterTub,true);
    auto twin=w.castView(otherWheel,toOuterTub,false,{},Biome::City,0);
    c.require(!liveHub.hit && surveyHub.material==Mat::Steel && std::abs(surveyHub.distance-barrel.distance)<.01f &&
              other.material==Mat::Steel && twin.material==Mat::Steel && std::abs(twin.distance-other.distance)<.01f,
              "removing one rim leaves a pickable face, erases its opposite mate, or changes the frozen survey");
    auto glass=w.castView(through,3,false,{},Biome::City,0);
    c.require(glass.hit && glass.material==Mat::Glass,"open shelter front does not look into the back windscreen");
    if(glass.hit) {
        w.impact(glass.cellCenter,through.dir,1.1f,Blow::Kinetic,334);
        auto live=w.castView(through,3,false,{},Biome::City,0),known=w.castView(through,3,true,{},Biome::City,0);
        V2 beside=stop+right*.81f;Ray cover{{beside.x,grade+2.5f,beside.z},{0,-1,0}};
        c.require(!live.hit && known.material==Mat::Glass && std::abs(known.distance-glass.distance)<.01f &&
                  w.castView(cover,2,false,{},Biome::City,0).material==Mat::RoofSheet,
                  "a broken back pane remains pickable, damages the unhit canopy, or leaks into its deployment survey");
    }
    Ray windshield{{hatch.x,grade+.71f,hatch.z+1.58f},{0,0,-1}};
    auto screen=w.castView(windshield,3,false,{},Biome::City,0);
    c.require(screen.material==Mat::Glass,"parked car has no raked front glazing to break");
    if(screen.hit) {
        w.impact(screen.cellCenter,windshield.dir,.8f,Blow::Kinetic,912);
        w.step(.4f,{});
        auto opened=w.castView(windshield,3,false,{},Biome::City,0),survey=w.castView(windshield,3,true,{},Biome::City,0);
        c.require((!opened.hit || opened.distance>screen.distance+Pitch) && survey.material==Mat::Glass &&
                  std::abs(survey.distance-screen.distance)<.01f && std::abs(sight(hatch).point.y-roof.point.y)<.03f,
                  "the shattered windshield masks the cabin, removes its supported rear roof, or changes the survey");
    }
    c.out<<"  Fine lattice (scene units): hatch/estate lengths "<<h.length()<<'/'<<e.length()<<", hatch/delivery heights "
         <<h.height<<'/'<<d.height<<", latched/open widths "<<h.width()<<'/'<<o.width()<<", bare rim depth "<<barrel.distance<<".\n";
}
struct Stop {V2 at,front;};
std::vector<Stop> stops(const World& w) {
    std::vector<Stop> result;
    // Discover a long blue fascia in the authored world, then demand an open
    // entrance facing its bench and windscreen. No generation-side fixture IDs.
    for(const ShellShape& shape:w.shellShapes) {
        if(int(shape.axisXMat[3])!=int(Mat::MarkBlue) || shape.centerKind[3]!=0)continue;
        V2 across{shape.axisXMat[0],shape.axisXMat[2]},front=norm(V2{shape.axisZ[0],shape.axisZ[2]});
        float half=len(across);if(half<1.f || half>1.45f)continue;
        V2 q{shape.centerKind[0],shape.centerKind[2]};q=q-front*.535f;float g=w.ground(q);
        if(shape.centerKind[1]<g+1.45f || shape.centerKind[1]>g+2.f)continue;
        Ray pane{{q.x+front.x,g+1.03f,q.z+front.z},{-front.x,0,-front.z}};
        Ray seat{{q.x,g+.77f,q.z},{0,-1,0}};
        if(w.cast(pane,1.8f).material==Mat::Glass && w.cast(seat,.69f).material==Mat::Wood)result.push_back({q,front});
    }
    return result;
}
int countCurbBins(const World& w,const std::vector<Stop>& sites,int& adjacent) {
    int bins=0;adjacent=0;
    for(const ShellShape& s:w.shellShapes) {
        if(s.centerKind[3]!=0 || int(s.axisXMat[3])!=int(Mat::Char))continue;
        V2 q{s.centerKind[0],s.centerKind[2]};float h=s.centerKind[1],above=h-w.ground(q);
        if(above<.54f || above>.93f || len(V2{s.axisXMat[0],s.axisXMat[2]})<.21f)continue;
        int x=int(q.x*BrickEdge),z=int(q.z*BrickEdge);Mat body=w.get(x,int((h-.23f)*BrickEdge),z);
        if(w.get(x,int(h*BrickEdge),z)!=Mat::Char || (body!=Mat::Steel && body!=Mat::MarkGreen))continue;
        ++bins;
        for(const Stop& stop:sites)if(len(q-stop.at)<3.55f){++adjacent;break;}
    }
    return bins;
}
void street(Checks& c,Biome biome) {
    Config cfg;cfg.biome=biome;cfg.mode=Mode::Teams;cfg.side=1;cfg.seed=17091;
    World w;MapInfo map=generate(w,cfg);auto sites=stops(w);
    c.require(!sites.empty(),"generated town has no physical public stop with a bench and rear screen");
    if(sites.empty())return;
    V2 start=map.starts.front();auto close=*std::min_element(sites.begin(),sites.end(),[&](const Stop& a,const Stop& b){return dot(a.at-start,a.at-start)<dot(b.at-start,b.at-start);});
    int adjacent=0,bins=countCurbBins(w,sites,adjacent);
    c.require(adjacent>0,"the generated shelters have nowhere to put their bins");
    c.require(len(close.at-start)<32.f,"no transit stop is reachable in the opening district");
    bool loose=false;
    for(const Stop& s:sites) {
        for(const auto& leaf:w.papers())if(len(xz(leaf.pos)-s.at)<3.f)loose=true;
        V2 along{s.front.z,-s.front.x};
        for(float side:{-.95f,0.f,.95f}) {
            V2 lane=s.at+along*side+s.front*2.24f;
            c.require(w.passable(lane,true),"a transit stop or its curbside clutter obstructs the travel lane");
            c.require((w.surveySkin[int(lane.x*BrickEdge)+int(lane.z*BrickEdge)*w.size*BrickEdge]&LandTrafficBit)!=0,
                      "a public travel lane at a shelter accepts wild cover");
        }
        for(float x:{-1.04f,.98f,1.52f}) {
            V2 foot=s.at+along*x+s.front*(x>1.f?.17f:-.40f);int vx=int(foot.x*8),vz=int(foot.z*8);
            Mat coat=skinMaterial(w.surveySkin[vx+vz*w.size*8]);
            c.require(coat!=Mat::Water && coat!=Mat::Ice,"shelter set down on a wet/iced column");
        }
    }
    c.require(loose,"no loose sheet belongs to a public curb near a bus stop");
    for(size_t i=0;i<map.starts.size();++i) {
        V2 base=map.starts[i],dir=norm(map.nodes[i]-base);float run=len(map.nodes[i]-base);
        c.require(w.canPlace(Build::HQ,base,std::atan2(dir.x,dir.z)),"street dressing occupies a deployment foundation");
        for(float d=.25f;d<run;d+=.5f)c.require(w.passable(base+dir*d,true),"the HQ-to-first-flag easement is blocked");
    }
    V2 haul=map.launchPad-map.satelliteWorks;
    for(float t=0;t<=1;t+=1.f/64)c.require(w.passable(map.satelliteWorks+haul*t,true),"the port handling lane is obstructed");
    // Cutting a real lane must expose its subgrade, not erase its use and
    // start a crop in the road, nor disclose the excavation to the survey.
    V2 lane=close.at+close.front*2.24f;int x=int(lane.x*BrickEdge),z=int(lane.z*BrickEdge),i=x+z*w.size*BrickEdge;
    uint32_t before=w.landSkin[i];int top=int(w.ground(lane)*BrickEdge)-1;
    w.set(x,top,z,Mat::Air);uint32_t after=w.landSkin[i];
    c.require((after&LandTrafficBit) && (after&65535u)<(before&65535u) && w.surveySkin[i]==before &&
              skinMaterial(after)==w.get(x,top-1,z),"road cut lost its traffic history or contaminated the surveyed land");
    float face=std::atan2(close.front.x,close.front.z);
    c.out<<"  "<<map.title<<" (Teams 1v1, seed "<<cfg.seed<<"): "<<sites.size()<<" glazed stops, "<<bins<<" bins ("<<adjacent<<" by stops), "<<w.papers().size()<<" sheets; home stop center XZ ("
         <<close.at.x<<", "<<close.at.z<<"), yaw "<<face<<", suggested camera yaw "<<face+.41f<<", elevation .57, span 8.5; "<<len(close.at-start)<<" units from HQ.\n";
}
} // namespace
bool streetLife(std::ostream& out) {Checks c{out};yard(c);street(c,Biome::City);street(c,Biome::Village);return c.ok;}
} // namespace fgcheck
