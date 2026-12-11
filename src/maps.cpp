#include "game.hpp"
#include "street_grade.hpp"
#include <utility>

namespace vf {
namespace {

uint32_t mix(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu;
    return x ^ (x >> 16);
}
uint32_t key(int x,int z,uint32_t seed) {
    return mix(uint32_t(x)*0x9e3779b9u ^ uint32_t(z)*0x85ebca6bu ^ seed);
}
float unit(uint32_t x) { return float(x >> 8)*(1.f/16777216.f); }
float smooth(float x) { x=sat(x); return x*x*(3.f-2.f*x); }
float lerp(float a,float b,float t) { return a+(b-a)*t; }
float patch(float x,float z,uint32_t seed) {
    int i=int(std::floor(x)), j=int(std::floor(z));
    float u=smooth(x-i), v=smooth(z-j);
    return lerp(lerp(unit(key(i,j,seed)),unit(key(i+1,j,seed)),u),
                lerp(unit(key(i,j+1,seed)),unit(key(i+1,j+1,seed)),u),v);
}
float mod(float x,float period) { return x-period*std::floor(x/period); }
V2 polar(float a) { return {std::sin(a),std::cos(a)}; }
struct Frame {
    V2 forward;
    V2 right() const { return {forward.z,-forward.x}; }
    V2 turn(V2 p) const { return right()*p.x+forward*p.z; }
};
// Local Z runs from the fabrication hall's gate to the launch pad. These
// distances are in world units, independent of theater or lobby size.
constexpr float FreightSpan=18.f;
struct YardEdges {
    float pad,works,lane;
    float edge() const {return std::min({pad,works,lane});}
};
YardEdges yardEdges(V2 q) {
    float x=std::abs(q.x),z=std::abs(q.z-FreightSpan);
    return {std::max({x-5.6f,z-5.6f,(x+z-8.85f)*.70710678f}),
            std::max(x-6.05f,std::abs(q.z)-4.75f),
            std::max({x-2.25f,-q.z,q.z-FreightSpan})};
}
struct Route { V2 a,b,delta; float invLength2,length,width,station; bool primary,paint,park=false,court=false,publicStreet=false; };
struct CityCourt {V2 center; Frame street; uint32_t seed; bool paved;};
// Private timber landings sit at the ends of actual spurs. Coordinates and
// distances describe the scraped yard and its surrounding regrowth, not a prop.
struct Landing {V2 center;Frame axis;float width,depth;};
struct District { V2 center;float radius; };
constexpr float DowntownRadius=99.f;
struct Plan {
    MapInfo info;
    int size=0,copies=0; V2 center{};
    Biome biome{}; Mode mode{}; uint32_t seed=0;
    std::array<Frame,10> frames{};V2 shoreNormal{},shoreTangent{};float coast=0;
    Frame district{},freight{};
    V2 yardLocal(V2 at) const {
        V2 d=at-info.satelliteWorks;
        return {dot(d,freight.right()),dot(d,freight.forward)};
    }
    float ornament=0; bool paintRoads=false;
    std::vector<Route> roads;
    std::vector<V2> publicJunctions;
    std::vector<CityCourt> courts;
    std::vector<Landing> landings;
    std::vector<District> districts;
    void districtAt(V2 at,float radius) {
        if(at.x<6 || at.z<6 || at.x>size-6 || at.z>size-6) return;
        for(const auto& d:districts) {
            float separation=.66f*(d.radius+radius);
            if(dot(at-d.center,at-d.center)<separation*separation) return;
        }
        districts.push_back({at,radius});
    }
    V2 place(int i,V2 local) const { return center+frames[i].turn(local); }
    // A vehicle easement reserves a straight, graded passage for travel.
    // It does not create a painted street or roadside development.
    void clearance(V2 a,V2 b,bool trunk=false) {road(a,b,trunk?1.35f:1.05f,trunk,false);}
    float parkRoad(float v) const {return DowntownRadius*.68f+.047f*v+5.8f*std::sin(v*.044f+ornament)+2.1f*std::sin(v*.12f+ornament*.37f);}
    float parkDepth(V2 q) const {return dot(q,district.right())-parkRoad(dot(q,district.forward));}
    float shore(float along) const {
        float line=coast+4.8f*std::sin(along*.081f+ornament)+2.1f*std::sin(along*.192f+ornament*.38f);
        for(V2 yard:info.starts) {
            V2 q=yard-center;float d=along-dot(q,shoreTangent);
            line=std::max(line,dot(q,shoreNormal)+14.f-d*d/(size*.31f));
        }
        return line;
    }
    void road(V2 a,V2 b,float width,bool primary=false,bool paint=true,bool court=false) {
        if(!paintRoads) return;
        float length=len(b-a); if(length<.04f) return;
        auto segment=[&](V2 u,V2 v,bool surface,float station) {
            V2 d=v-u;float d2=dot(d,d);
            roads.push_back({u,v,d,1.f/d2,std::sqrt(d2),width,station,primary,surface,false,court});
        };
        if(!paint || biome==Biome::City || length<9.f) {segment(a,b,paint,0);return;}
        // A surveyed route is an access guarantee, not a ruler laid across every
        // field. The worn track follows a gentle bow inside the navigable strip.
        if(primary) segment(a,b,false,0);
        V2 d=b-a, normal={d.z/length,-d.x/length};
        float swing=(unit(key(int(a.x+b.x),int(a.z+b.z),seed+72))-.5f)*std::min(6.8f,length*.37f);
        int pieces=std::clamp(int(length/5.f),3,8);
        V2 from=a;float station=0;
        for(int j=1;j<=pieces;++j) {
            float t=float(j)/pieces;
            V2 to=a+d*t+normal*(4.f*t*(1.f-t)*swing);
            segment(from,to,true,station);station+=len(to-from);from=to;
        }
    }
};
V2 streetAccess(const Plan& p,V2 site) {
    float best=1.e10f;V2 gate=site;
    for(const auto& r:p.roads) if(r.paint && !r.court) {
        // Nearest point on the playable portion, never the other side of the
        // theater boundary (an edge hamlet must have an in-bounds tie-in).
        float lo=0,hi=1;
        auto clip=[&](float a,float delta) {
            if(std::abs(delta)<.0001f) return a>=1 && a<=p.size-1;
            float t0=(1.f-a)/delta,t1=(p.size-1.f-a)/delta;
            lo=std::max(lo,std::min(t0,t1));hi=std::min(hi,std::max(t0,t1));
            return lo<=hi;
        };
        if(!clip(r.a.x,r.delta.x) || !clip(r.a.z,r.delta.z)) continue;
        V2 v=r.a+r.delta*std::clamp(dot(site-r.a,r.delta)*r.invLength2,lo,hi);
        float d=dot(v-site,v-site);if(d<best) {best=d;gate=v;}
    }
    return gate;
}
void cityNetwork(Plan& p) {
    // The street-block dimensions belong to the town, not to the match size.
    // Survey the main urban district, then extend its collectors into commuter
    // corridors. A bigger theater adds stops, not longer city blocks.
    constexpr float extent=DowntownRadius;
    float angle=.10f+.26f*unit(mix(p.seed+42))+(p.mode==Mode::FFA?.39f:0.f);
    if(p.seed&1u) angle=-angle;
    p.district={polar(angle)};
    float mainX=-14.f+21.f*unit(mix(p.seed+43));
    std::vector<float> cols{mainX},rows{-extent};
    for(float x=mainX;x>-extent;) {x-=16.f+12.f*unit(key(int(cols.size()),0,p.seed+61));cols.push_back(x);}
    std::reverse(cols.begin(),cols.end());int avenue=int(cols.size())-1;
    for(float x=mainX;;) {
        x+=15.5f+11.f*unit(key(int(cols.size()),1,p.seed+61));
        if(x>DowntownRadius*.68f-15.f) break;
        cols.push_back(x);
    }
    cols.push_back(extent); // last column follows the park boundary
    while(rows.back()<extent) rows.push_back(rows.back()+21.f+17.f*unit(key(int(rows.size()),3,p.seed+62)));
    int nc=int(cols.size()),nr=int(rows.size());
    std::vector<V2> junctions(size_t(nc)*nr);
    auto point=[&](int col,int row)->V2& {return junctions[col+row*nc];};
    for(int j=0;j<nr;++j) for(int i=0;i<nc;++i) {
        float u=cols[i],v=rows[j];
        if(i==nc-1) u=p.parkRoad(v);
        else u+=(i==avenue?1.65f:3.1f)*std::sin(v*.043f+i*.79f+p.ornament);
        v+=.035f*u+2.6f*std::sin(u*.036f+float(j))+.95f*std::sin(u*.11f+p.ornament);
        V2 at=p.center+p.district.turn({u,v});
        // Keep the public intersection off the buildings in a deployment yard.
        for(V2 yard:p.info.starts) {
            V2 d=at-yard;float l=len(d);
            if(l<6.1f) at=yard+(l>.01f?d*(1.f/l):p.district.right())*6.1f;
        }
        point(i,j)=at;
    }
    auto street=[&](V2 a,V2 b,float width,bool major) {
        V2 d=b-a;float l=len(d);if(l<.05f) return;
        V2 axis=d*(1.f/l),normal={axis.z,-axis.x};
        V2 previous=a;
        // A lane threads around a courtyard instead of running under the HQ.
        std::array<std::pair<float,V2>,10> bends{};int nb=0;
        for(V2 yard:p.info.starts) {
            float along=dot(yard-a,axis),side=dot(yard-a,normal);
            if(along>0 && along<l && std::abs(side)<5.75f)
                bends[nb++]={along,yard+normal*(side<0?6.45f:-6.45f)};
        }
        std::sort(bends.begin(),bends.begin()+nb,[](const auto& left,const auto& right){return left.first<right.first;});
        size_t first=p.roads.size();
        for(int k=0;k<nb;++k) {
            V2 q=bends[k].second;
            V2 entry=q-axis*std::min(2.8f,bends[k].first*.36f), exit=q+axis*std::min(2.8f,(l-bends[k].first)*.36f);
            p.road(previous,entry,width,major);p.road(entry,exit,width,major);previous=exit;
        }
        p.road(previous,b,width,major);
        for(size_t i=first;i<p.roads.size();++i) p.roads[i].publicStreet=true;
    };
    for(int j=0;j<nr;++j) for(int i=0;i<nc;++i) {
        V2 intersection=point(i,j);
        if(intersection.x>1.f && intersection.z>1.f && intersection.x<p.size-1.f && intersection.z<p.size-1.f)
            p.publicJunctions.push_back(intersection);
        if(i+1<nc) street(point(i,j),point(i+1,j),j%4==1?1.46f:1.03f,j%4==1);
        if(j+1==nr) continue;
        if(i==nc-1) {
            V2 a=point(i,j),b=point(i,j+1);
            float mid=(rows[j]+rows[j+1])*.5f;
            V2 corner=p.center+p.district.turn({p.parkRoad(mid),mid});
            size_t first=p.roads.size();
            street(a,corner,1.18f,false);street(corner,b,1.18f,false);
            for(size_t k=first;k<p.roads.size();++k) p.roads[k].park=true;
            // A few of the public streets continue into the wooded terraces.
            // Land use thins along these old curved lanes, not at one hard line.
            if((unsigned(j)+p.seed)%3u==0) {
                V2 out=p.district.right();
                float reach=10.f+11.f*unit(key(i,j,p.seed+201));
                V2 high=a+(b-a)*.27f+out*reach,returning=a+(b-a)*.78f+out*(reach*.72f);
                street(a,high,.90f,false);street(high,returning,.85f,false);street(returning,b,.90f,false);
            }
        } else {
            bool through=i==avenue || i%3==0;
            if(through || key(i,j,p.seed+59)%5u!=0) street(point(i,j),point(i,j+1),i==avenue?1.82f:1.07f,i==avenue);
        }
    }
    auto collector=[&](V2 from,V2 dir,uint32_t seed) {
        V2 cross={dir.z,-dir.x};float run=0;V2 prev=from;
        for(int leg=0;;++leg) {
            uint32_t h=mix(seed+leg);
            run+=93.f+46.f*unit(h);
            V2 at=from+dir*run+cross*((unit(mix(h+1))-.5f)*20.f);
            street(prev,at,1.48f,true);
            if(at.x<0 || at.z<0 || at.x>=p.size || at.z>=p.size) break;
            p.districtAt(at+cross*((unit(mix(h+2))-.5f)*9.f),22.f+7.f*unit(mix(h+3)));
            prev=at;
        }
    };
    for(int i:{avenue,nc-1}) {
        collector(point(i,0),p.district.forward*-1.f,key(i,0,p.seed+231));
        collector(point(i,nr-1),p.district.forward,key(i,1,p.seed+231));
    }
    for(int j:{nr/3,2*nr/3}) {
        collector(point(0,j),p.district.right()*-1.f,key(0,j,p.seed+232));
        collector(point(nc-1,j),p.district.right(),key(1,j,p.seed+232));
    }
    // Attach a local street and service court in each occupied district. Long
    // unbuilt stretches between them remain real connected roads. Choose the
    // public tie-in before adding local streets so a court cannot serve itself.
    for(size_t i=0;i<p.districts.size();++i) {
        const District& d=p.districts[i];uint32_t h=key(int(i),0,p.seed+202);
        if(d.radius>=DowntownRadius) continue; // already surveyed block by block
        V2 tie=streetAccess(p,d.center),along=norm(d.center-tie);
        if(len(d.center-tie)<1.f) along=p.district.forward;
        Frame f{along};V2 cross=f.right();
        V2 middle=d.center+along*(4.5f+unit(h)*2.f);
        V2 frontage=middle-cross*(d.radius*.71f),farEnd=middle+cross*(d.radius*.69f);
        street(tie,frontage,1.12f,false);
        street(frontage,middle,1.06f,false);street(middle,farEnd,1.06f,false);
        if(d.radius>=22.f) {
            // A second face and two cross streets form an inhabited block
            // behind the stop, instead of a lone shop in a traffic turnaround.
            V2 back=along*(-16.f-5.f*unit(mix(h+7)));
            street(frontage,frontage+back,.96f,false);
            street(frontage+back,farEnd+back,1.02f,false);
            street(farEnd+back,farEnd,.96f,false);
        }
        V2 hub=middle+along*(5.f+2.7f*unit(mix(h)));
        bool paved=(h%3u!=0);
        for(V2 start:p.info.starts) if(len(hub-start)<10.f) paved=false;
        if(yardEdges(p.yardLocal(hub)).edge()<5.f) paved=false;
        p.courts.push_back({hub,f,h,paved});
        if(paved) {p.road(middle,hub,.88f,false,true,true);p.road(hub-cross*1.35f,hub+cross*2.4f,1.68f,false,true,true);}
    }
}
constexpr const char* Titles[5][2]={{"Foundry Mile","Meridian Circus"},{"Ochre Caravan","Sirocco Basin"},
    {"Larch Divide","Canopy Court"},{"Blueglass Traverse","Aurora Sound"},{"Alderbrook Parish","Harvest Common"}};

Plan plan(const Config& cfg,bool paintRoads) {
    Plan p; const int side=std::clamp(cfg.side,1,5), total=side*2;
    p.biome=cfg.biome; p.mode=cfg.mode;
    p.seed=mix(cfg.seed ^ (uint32_t(cfg.biome)+1u)*0x9e3779b9u ^ uint32_t(cfg.mode)*0x517cc1b7u);
    // Five times each original world edge, without changing a voxel, parcel,
    // freight lane or building footprint. The briefing uses this same plan.
    p.size=MaxTheaterEdge-(5-side)*120; float half=p.size*.5f; p.center={half,half};
    bool ring=cfg.mode==Mode::FFA;
    p.info.title=Titles[int(p.biome)][ring?1:0];
    p.copies=ring?total:2;
    p.paintRoads=paintRoads;
    p.ornament=unit(mix(p.seed+1))*12.f;
    p.info.starts.reserve(total);p.info.nodes.reserve(ring?2*total+3:2*total+side+6);
    if(paintRoads) p.roads.reserve(total*10+8);
    float phase=ring?(unit(mix(p.seed+10))-.5f)*.39f:0.f;
    for(int i=0;i<p.copies;++i) {
        // Form diametric pairs from the same basis; the second team is an exact half-turn.
        p.frames[i].forward=i<p.copies/2?polar(phase+i*(2.f*Pi/p.copies)):p.frames[i-p.copies/2].forward*(-1.f);
    }
    const float depth=half-15.35f-unit(mix(p.seed+3));
    const float home=std::max(10.75f,depth-12.25f-1.5f*unit(mix(p.seed+4)));
    if(ring) {
        const float step=2.f*Pi/total;
        float middle=depth*(total==2?.82f:.50f+.045f*unit(mix(p.seed+6)));
        // Home sites may lean towards either shared approach, but the capture
        // disks must remain distinct. Bound that lean using the actual radii
        // of the two rings instead of assuming a fixed angular step is safe.
        constexpr float gap=10.25f;
        float cosine=(home*home+middle*middle-gap*gap)/(2.f*home*middle);
        float maxSlip=step*.5f-std::acos(std::clamp(cosine,-1.f,1.f));
        // Keep the opening a short local trip as the surrounding theater grows.
        float slip=std::min({(.045f+.08f*unit(mix(p.seed+5)))*step,maxSlip,6.f/home});
        if(mix(p.seed+13)&1u) slip=-slip;
        for(int i=0;i<total;++i) {
            p.info.starts.push_back(p.place(i,{0,depth}));
            p.info.nodes.push_back(p.place(i,polar(slip)*home));
        }
        for(int i=0;i<total;++i) p.info.nodes.push_back(p.place(i,polar(step*.5f)*middle));
        p.info.nodes.push_back(p.center);
        for(int i=0;i<total;++i) {
            V2 start=p.info.starts[i], h=p.info.nodes[i], shared=p.info.nodes[total+i];
            p.clearance(start,h,true);
            p.clearance(h,p.center,true);
            if(p.biome==Biome::Desert || p.biome==Biome::Village) {
                // The caravan track hugs a draw; farm lanes turn around field corners.
                V2 elbow=p.place(i,polar(step*.32f)*(p.biome==Biome::Desert?home*.88f:middle+3.f));
                p.clearance(h,elbow);p.clearance(elbow,shared);
            } else p.clearance(h,shared);
            p.clearance(shared,p.info.nodes[(i+1)%total]);
            // The perimeter spur bypasses one's home sector; no single spoke gates a start.
            V2 spur=p.place(i,polar(step*.26f)*(depth+2.f));
            p.clearance(start,spur);p.clearance(spur,shared);
            if(total==2) p.clearance(shared,p.center);
        }
        if(total==2) for(int i=0;i<total;++i) {
            V2 relay=(p.info.nodes[i]+p.center)*.5f;
            p.info.nodes.push_back(relay);
        }
    } else {
        const float spacing=(p.size-14.f)/(side+.12f);
        const float bend=p.biome==Biome::City?0.f:(unit(mix(p.seed+5))-.5f)*6.5f;
        for(int team=0;team<2;++team) {
            for(int i=0;i<side;++i) {
                float x=(i-(side-1)*.5f)*spacing;
                V2 start=p.place(team,{x,depth}), h=p.place(team,{x+bend,home});
                p.info.starts.push_back(start); p.info.nodes.push_back(h);
                p.clearance(start,h,true);
                V2 kink=p.place(team,{x+bend*1.55f,home*.53f});
                p.clearance(h,kink,true);p.clearance(kink,p.place(team,{x,0}),true);
                if(i) p.clearance(p.info.nodes[team*side+i-1],h);
            }
        }
        float end;
        if(side==1) {
            end=half*(.57f+.05f*unit(mix(p.seed+7)));
            p.info.nodes.push_back(p.center+V2{-end,0}); p.info.nodes.push_back(p.center+V2{end,0});
            for(int t=0;t<2;++t) for(float sign:{-1.f,1.f}) {
                V2 elbow=p.place(t,{sign*end,home+1.f});
                p.clearance(p.info.starts[t],elbow);
                p.clearance(elbow,p.place(t,{sign*end,0}));
            }
        } else {
            end=(side-1)*.5f*spacing;
            for(int i=0;i<side;++i) {
                float x=(i-(side-1)*.5f)*spacing;
                if(x!=0.f) p.info.nodes.push_back(p.center+V2{x,0});
            }
            // Cross two neighbouring lanes between the base line and the front.
            for(int t=0;t<2;++t) for(int i=0;i<side-1;++i) {
                float x=(i-(side-1)*.5f)*spacing;
                p.clearance(p.place(t,{x+bend*1.55f,home*.53f}),p.place(t,{x+spacing+bend*1.55f,home*.53f}));
            }
        }
        // Capture and scout at successive depths rather than driving the
        // entire expanded home-to-front distance for one central flag.
        for(int t=0;t<2;++t) for(int i=0;i<side;++i) {
            float x=(i-(side-1)*.5f)*spacing;
            p.info.nodes.push_back(p.place(t,{x+bend*1.55f,home*.53f}));
        }
        for(int t=0;t<2;++t) for(float hand:{-1.f,1.f}) {
            V2 depot=p.place(t,{hand*(half-24.f),home*.76f});
            p.info.nodes.push_back(depot);
            p.clearance(depot,p.place(t,{hand*end+(side==1?0.f:bend*1.55f),home*.53f}));
        }
        p.info.nodes.push_back(p.center);
        p.clearance(p.center+V2{-end-5.f,0},p.center+V2{end+5.f,0},true);
        if(p.biome==Biome::Desert || p.biome==Biome::Village) {
            // An old diagonal wash crosses the dunes; the farm bypass follows
            // the rectangular headland instead. Neither seals the main avenue.
            for(int t=0;t<2;++t) {
                float outer=half-7.f;
                V2 turn=p.place(t,{outer,p.biome==Biome::Desert?home*.63f:depth});
                p.clearance(p.place(t,{end,depth}),turn);
                p.clearance(turn,p.place(t,{outer,2.f}));
                p.clearance(p.place(t,{outer,2.f}),p.place(t,{end,0}));
            }
        }
    }
    // Prefer a cross-front address (equidistant from the two deployment
    // lines), turning away only if another capture disk occupies this parcel.
    p.info.launchPad=p.center;
    float hand=(mix(p.seed+186)&1u)?1.f:-1.f;
    float turn=(mix(p.seed+187)&1u)?1.f:-1.f;
    Frame cross{p.frames[0].right()*hand};
    float best=-1.f;
    for(int k=0;k<32;++k) {
        V2 dir=cross.turn(polar(turn*k*(2.f*Pi/32.f))),site=p.center-dir*FreightSpan;
        float clear=FreightSpan*FreightSpan;
        for(V2 v:p.info.nodes) clear=std::min(clear,dot(v-site,v-site));
        if(clear>best) {best=clear;p.info.satelliteWorks=site;p.freight={dir};}
        if(best>=10.f*10.f) break;
    }
    if(!paintRoads) return p;
    // Local population is budgeted by strategic sites, not surface area.
    // Remote corner hamlets and stops make useful reconnaissance terrain
    // even in a two-player lobby with just one home on either front.
    for(size_t i=0;i<p.info.nodes.size();++i) {
        bool home=i<p.info.starts.size();V2 at=p.info.nodes[i];
        if(home) at=(at+p.info.starts[i])*.5f;
        float r=(home?20.f:15.f)+2.5f*unit(key(int(i),0,p.seed+223));
        bool hub=len(at-p.center)<1.f;
        if(p.biome==Biome::City) r=hub?DowntownRadius:r+7.f;
        if(p.biome==Biome::Village) r=hub?56.f:r+3.f;
        p.districtAt(at,r);
    }
    for(int z:{-1,1}) for(int x:{-1,1}) {
        uint32_t h=key(x,z,p.seed+224);
        p.districtAt(p.center+V2{x*(.40f+.04f*unit(h)),z*(.40f+.04f*unit(mix(h)))}*float(p.size),16.f);
    }
    if(p.biome==Biome::City) {
        cityNetwork(p);
    } else {
        float bearing=.54f+unit(mix(p.seed+93))*.96f;
        Frame valley{polar(bearing)};
        if(p.biome==Biome::Tundra) {
            float orientation=(.62f+unit(mix(p.seed+60))*.32f)+(p.seed%4u)*(Pi*.5f);
            p.shoreNormal=polar(orientation);p.shoreTangent={p.shoreNormal.z,-p.shoreNormal.x};
            p.coast=half*.49f;
            valley.forward=p.shoreTangent;
        }
        float sideOffset=(unit(mix(p.seed+94))-.5f)*.35f;
        auto highway=[&](float t) {
            if(p.biome==Biome::Tundra) return p.center+p.shoreTangent*(t*half)+p.shoreNormal*(p.shore(t*half)-3.85f);
            float x=sideOffset+.17f*std::sin(t*2.7f+.45f*p.ornament)+.055f*std::sin(t*5.2f);
            return p.center+valley.turn({x*half,t*half});
        };
        float thoroughfare=p.biome==Biome::Village?1.09f:p.biome==Biome::Desert?1.03f:.94f;
        // Sample the coast and valley at road scale. Chords across a whole
        // inlet left pieces of the coast road and its branches out in the bay.
        int spans=int(std::ceil(2.86f*half/4.8f));float station=0;
        V2 previous=highway(-1.43f);
        for(int k=1;k<=spans;++k) {
            V2 q=highway(-1.43f+2.86f*k/spans);
            size_t first=p.roads.size();p.road(previous,q,thoroughfare,true);
            for(size_t j=first;j<p.roads.size();++j) p.roads[j].station+=station;
            // The parish is a ribbon village: several occupied stretches on
            // the actual through road, not a ring of isolated farm buildings.
            float nextStation=station+len(q-previous);
            if(p.biome==Biome::Village && int(nextStation/84.f)>int(station/84.f))
                p.districtAt(q,22.f+8.f*unit(key(k,0,p.seed+235)));
            station=nextStation;previous=q;
        }
        for(int branch=0;branch<3+(side>=4);++branch) {
            float t=-.64f+.46f*branch;V2 joint=streetAccess(p,highway(t));
            float sign=(branch%2?1.f:-1.f);float reach=(.62f+.21f*unit(mix(p.seed+95+branch)))*half;
            if(p.biome==Biome::Tundra) sign=1.f; // rock-bench accesses run inland from the strand
            V2 midway=joint+valley.turn({sign*reach*.53f,(-.07f+.15f*unit(mix(p.seed+74+branch)))*half});
            V2 end=joint+valley.turn({sign*reach,half*(.18f-.06f*branch)});
            end.x=std::clamp(end.x,12.f,p.size-12.f);end.z=std::clamp(end.z,12.f,p.size-12.f);
            midway.x=std::clamp(midway.x,8.f,p.size-8.f);midway.z=std::clamp(midway.z,8.f,p.size-8.f);
            p.road(joint,midway,thoroughfare*.77f);p.road(midway,end,thoroughfare*.61f);
            if(p.biome==Biome::Forest) {
                Frame approach{norm(end-midway)};
                p.landings.push_back({end+approach.forward*1.15f,approach,2.35f+1.35f*unit(mix(p.seed+133+branch)),4.7f});
                p.districtAt(end,18.f);
            }
        }
        // A connected local access for each village, farm or woodlot. Offset
        // stops from the capture circle and keep the HQ exit in the easement.
        for(const District& d:p.districts) {
            V2 joint=streetAccess(p,d.center),delta=joint-d.center;
            V2 axis=len(delta)>1.f?norm(delta):valley.forward,across={axis.z,-axis.x};
            V2 gate=d.center+across*5.75f;
            p.road(gate,joint,.94f);
            p.road(gate,gate-axis*(d.radius*.67f),.86f);
            if(p.biome==Biome::Village && d.radius>45.f) {
                V2 left=gate-across*d.radius*.90f,right=gate+across*d.radius*.88f;
                p.road(left,gate,1.02f);p.road(gate,right,1.02f);
                p.road(left,left-axis*23.f,.78f);p.road(right,right+axis*24.f,.78f);
            }
        }
    }
    // The curb cut is on the open shoulder, opposite the physical hall.
    V2 gate=p.info.satelliteWorks-p.freight.right()*5.7f;
    p.road(gate,streetAccess(p,gate),1.45f,true);
    return p;
}

constexpr float Far=1.e4f;
constexpr float EasementQuantum=1.f/64.f;
// Positive only inside the cultivated ground, excluding turn strips and the
// stream bank. A building reservation is neither land use nor a field edge.
struct Plot { float margin=-Far; Mat coat=Mat::Grass; bool pasture=false; };
struct Cell {
    float road=Far,lane=Far,pad=Far,sector=Far,prop=Far;
    int roadId=-1;
    float landing=Far;
    int roadHead=-1;
    Mat earth=Mat::Grass;
    uint8_t easement=255; // City only: nonnegative distance to an unpainted route edge, saturated in EasementQuantum
    Plot plot;
    float grain=0,water=Far;
    float wetDistance=Far,shoreBand=Far,rockBand=Far;
    int district=-1;
    float districtEdge=Far;
    uint32_t parcels=0; // two bits per quarter-metre cell: solid lot and driveway
};
template<class Fn> void box(const Plan& p,float left,float top,float right,float bottom,Fn f) {
    int x0=std::max(0,int(std::floor(left))),x1=std::min(p.size-1,int(std::ceil(right)));
    int z0=std::max(0,int(std::floor(top))),z1=std::min(p.size-1,int(std::ceil(bottom)));
    for(int z=z0;z<=z1;++z) for(int x=x0;x<=x1;++x) f(x+z*p.size,V2{x+.5f,z+.5f});
}
void disc(const Plan& p,std::vector<Cell>& cells,V2 c,float radius,float fringe,float Cell::* field) {
    float r=radius+fringe;
    box(p,c.x-r,c.z-r,c.x+r,c.z+r,[&](int i,V2 at) {
        float d=dot(at-c,at-c);
        if(d<=r*r) cells[i].*field=std::min(cells[i].*field,std::sqrt(d)-radius);
    });
}
// Overlapping segments may exchange ownership *inside* a metre tile. Keep
// only those which could paint one of its columns, separately from the much
// larger lot-access search radius. No per-cell heap allocation.
struct RoadRef {int road,next;};
// A four-unit bench needs room to meet the carriageway at a drivable
// grade, including the full depth of a street-facing lot.
constexpr float GradeReach=26.f;
std::vector<Cell> reserveGround(const Plan& p,std::vector<RoadRef>& refs) {
    std::vector<Cell> cells(size_t(p.size)*p.size);
    for(int j=0;j<int(p.districts.size());++j) {
        const auto& d=p.districts[j];const float r=d.radius;
        // Include the feathered regrowth and shore of an outlying skerry.
        box(p,d.center.x-r-12,d.center.z-r-12,d.center.x+r+12,d.center.z+r+12,[&](int i,V2 at) {
            float outer=r*(.85f+.15f*patch(at.x*.095f,at.z*.095f,p.seed+225)),edge=len(at-d.center)-outer;
            if(edge<cells[i].districtEdge) {cells[i].districtEdge=edge;if(edge<0) cells[i].district=j;}
        });
    }
    for(size_t k=0;k<p.roads.size();++k) {
        const auto& s=p.roads[k];float reach=s.width+GradeReach;
        const bool easement=p.biome==Biome::City && !s.paint;
        // Scan a narrow capsule row by row, not the bounding *area* of a
        // diagonal joining opposite sides of a 1,280-unit theater.
        int z0=std::max(0,int(std::floor(std::min(s.a.z,s.b.z)-reach)));
        int z1=std::min(p.size-1,int(std::ceil(std::max(s.a.z,s.b.z)+reach)));
        for(int z=z0;z<=z1;++z) {
          float lo=s.a.x,hi=s.b.x;
          if(std::abs(s.delta.z)>.001f) {
              float t=(z+.5f-s.a.z)/s.delta.z,dt=reach/std::abs(s.delta.z);
              lo=s.a.x+s.delta.x*sat(t-dt);hi=s.a.x+s.delta.x*sat(t+dt);
          }
          int x0=std::max(0,int(std::floor(std::min(lo,hi)-reach)));
          int x1=std::min(p.size-1,int(std::ceil(std::max(lo,hi)+reach)));
          for(int x=x0;x<=x1;++x) {
            int i=x+z*p.size;V2 at={x+.5f,z+.5f};
            float t=sat(dot(at-s.a,s.delta)*s.invLength2);
            V2 d=at-(s.a+s.delta*t);float d2=dot(d,d);
            if(d2>reach*reach) continue;
            Cell& c=cells[i];float edge=std::sqrt(d2)-s.width;
            c.lane=std::min(c.lane,edge);
            if(easement && edge<c.easement*EasementQuantum)
                c.easement=uint8_t(std::max(0.f,edge)/EasementQuantum);
            if(s.paint && edge<c.road) {c.road=edge;c.roadId=edge<13.f?int(k):-1;}
            if(s.paint && edge<2.45f) {refs.push_back({int(k),c.roadHead});c.roadHead=int(refs.size())-1;}
          }
        }
    }
    for(const Landing& s:p.landings) {
        float r=s.width+s.depth+3.f;
        box(p,s.center.x-r,s.center.z-r,s.center.x+r,s.center.z+r,[&](int i,V2 at){
            V2 d=at-s.center;float v=dot(d,s.axis.forward)/s.depth;
            // The entrance flares into a turn. The outside shoulder softens
            // into a coppice rather than cutting a cookie-shaped round lawn.
            float u=dot(d,s.axis.right())/(s.width*(1.f+.18f*std::clamp(v,-1.f,1.f)));
            cells[i].landing=std::min(cells[i].landing,(std::sqrt(u*u+v*v)-1.f)*s.width);
        });
    }
    for(V2 start:p.info.starts) {
        V2 toward=norm(p.center-start),flank={toward.z,-toward.x};
        // Actual HQ, first-production footprints and the formation exit fan.
        // The rest of the parcel can contain a neighbour or an overgrown yard.
        disc(p,cells,start,3.55f,GradeReach,&Cell::pad);
        disc(p,cells,start+toward*3.55f,1.75f,GradeReach,&Cell::pad);
        disc(p,cells,start+flank*5.6f,2.9f,GradeReach,&Cell::pad);
        disc(p,cells,start-flank*6.75f,3.35f,GradeReach,&Cell::pad);
        disc(p,cells,start-toward*7.85f,3.8f,GradeReach,&Cell::pad);
        disc(p,cells,start+V2{5.6f,0},2.7f,GradeReach,&Cell::pad);
        disc(p,cells,start+V2{-5.8f,0},3.0f,GradeReach,&Cell::pad);
    }
    // Grade a single shared elevation under both lots and the *straight*
    // freight strip. The apron margin also drains wet biomes at fine pitch.
    V2 a=p.info.launchPad,b=p.info.satelliteWorks;
    constexpr float shoulder=GradeReach+8.f;
    box(p,std::min(a.x,b.x)-shoulder,std::min(a.z,b.z)-shoulder,
          std::max(a.x,b.x)+shoulder,std::max(a.z,b.z)+shoulder,[&](int i,V2 at) {
        float d=yardEdges(p.yardLocal(at)).edge()-1.25f;
        if(d<GradeReach) cells[i].pad=std::min(cells[i].pad,d);
    });
    for(V2 node:p.info.nodes) disc(p,cells,node,1.6f,GradeReach,&Cell::sector);
    return cells;
}
// Each site has equal access, not a duplicate watershed or a reflected town.
// The stream and field strips continue through slot boundaries in world space.
float channelAt(const Plan& p,V2 q) {
    return q.z-.29f*q.x-p.size*.095f-4.8f*std::sin(q.x*.071f+p.ornament)
        -2.25f*std::sin(q.x*.153f+p.ornament*.43f);
}
constexpr float FarmStrip=30.f;
float headland(const Plan& p,int strip) {return strip*FarmStrip+4.2f*std::sin(strip*1.73f+p.ornament);}
struct FarmAddress {
    int strip,field;float u,v,length,lower;
};
FarmAddress farmAddress(const Plan& p,V2 q) {
    float v=q.z-.29f*q.x+2.2f*std::sin(q.x*.050f+p.ornament);
    int strip=int(std::floor(v/FarmStrip));
    if(v<headland(p,strip)) --strip;else if(v>=headland(p,strip+1)) ++strip;
    float u=q.x+.29f*q.z+1.65f*std::sin(q.z*.058f+.6f*p.ornament)+unit(key(strip,0,p.seed+32))*14.f;
    float length=42.f+unit(key(strip,1,p.seed+32))*30.f,lower=headland(p,strip);
    int field=int(std::floor(u/length));
    return {strip,field,u-field*length,v,length,lower};
}
Plot plotAt(const Plan& p,V2 q,float water) {
    auto address=farmAddress(p,q);
    auto [strip,field,u,v,length,lower]=address;
    // A plough turns short of the corner; the sweep is wider on the stream
    // side. Two adjoining fields need not have ruler-straight square corners.
    float cross=std::min(u-1.f,length-.8f-u),along=std::min(v-lower-1.f,headland(p,strip+1)-v-.8f);
    float turn=1.2f+2.1f*unit(key(field,strip,p.seed+75));
    float dx=std::max(0.f,turn-cross),dz=std::max(0.f,turn-along);
    float margin=std::min(std::min(cross,along),water-(2.05f+.26f*turn));
    if(dx>0 && dz>0) margin=std::min(margin,turn-std::sqrt(dx*dx+dz*dz));
    // Meadow/growing cover, turned clay, cut straw and bare loam. The
    // photographs supply leaf, stubble and clod detail, not bands of subsoil.
    constexpr Mat rotation[]={Mat::Grass,Mat::Clay,Mat::Grass,Mat::Sand,Mat::Soil};
    uint32_t use=key(field,strip,p.seed+51)%5u;
    return {margin,rotation[use],use==0};
}

// Signed distances in the neutral landscape, evaluated in the same continuous
// coordinates for the coarse survey and the fine shore columns (negative = wet).
struct Inlet { float sea,wet,liquid; };
Inlet inletAt(const Plan& p,V2 q,float n,float fine,float pad,float edge,float districtEdge) {
    float u=dot(q,p.shoreTangent),v=dot(q,p.shoreNormal),phase=p.ornament;
    float warped=v+.29f*u+4.5f*std::sin(u*.109f+phase)+2.6f*std::sin(u*.227f+.6f*phase);
    float width=3.9f+2.9f*std::sin(u*.142f+.46f*phase)+3.3f*(n-.5f)-std::abs(u)*.083f;
    float finger=2.2f+1.5f*std::sin(u*.162f+1.2f)-std::abs(u+p.size*.16f)*.091f;
    // An outpost beyond the mainland occupies a low rock skerry. The shore
    // and winding winter approach remain physical, rather than a building
    // dropped into open water at a far objective.
    float tarn=std::abs(warped+p.size*.18f+.19f*u),sea=std::min(v-p.shore(u),districtEdge+3.f);
    float wet=std::max(1.8f-pad,std::min({.9f-sea,std::abs(warped-p.size*.020f)-width,tarn-finger}));
    float liquid=std::max(1.4f-edge,std::min(3.5f-sea,std::max(tarn-finger*.58f,(.42f-fine)*8.f)));
    return {sea,wet,liquid};
}
Mat tundraMineral(V2 q,float n,float channel,float& band,float& seam) {
    // Glacial scouring leaves lenses of bedrock with discontinuous vegetated
    // hollows. An absolute sine here used to draw parallel green wires across
    // the entire plateau, through every ridge regardless of relief.
    float across=.036f*q.x-.072f*q.z+.56f*n,along=.019f*q.x+.010f*q.z;
    seam=patch(across,along,0x7b416u);
    float hollow=.31f+.13f*(n-.5f),toe=hollow+.15f;
    band=std::min({std::abs(seam-hollow)*12.f,std::abs(seam-toe)*12.f,std::abs(channel-2.1f)});
    return seam<hollow?Mat::Grass:(seam<toe || channel<2.1f?Mat::Soil:Mat::Rock);
}
bool wetGround(Mat m) {return m==Mat::Water || m==Mat::Ice;}

// Distance beyond the surveyed carriageway occupied by its worn shoulder.
// Keep the parish's grassy field verge, woods and timber landings unmarked;
// a route reserved purely for deployment never enters the paint index.
float trafficShoulder(Biome biome,const Route& r,float grain) {
    switch(biome) {
    case Biome::City:return r.court?.18f:r.primary?.64f:r.park?.25f:.40f;
    case Biome::Desert:return .16f+.40f*grain;
    case Biome::Forest:return .55f+.42f*grain;
    case Biome::Tundra:return .38f+.35f*grain;
    default:return .16f;
    }
}
Mat coating(const Plan& p,const Cell& c,const Route* r,float axis,float edge,bool traffic) {
    Mat ground=c.earth;
    if(wetGround(ground)) return ground;
    if(c.plot.margin>0.f && edge>1.05f+.68f*c.grain) ground=c.plot.coat;
    if(c.landing<.15f) ground=c.landing<-.55f?Mat::Aggregate:Mat::Soil;
    if(!r || (!traffic && p.biome!=Biome::Village)) return ground;
    switch(p.biome) {
    case Biome::City: {
        if(r->court) {
            return edge>-.18f || r->width<1.2f?Mat::Aggregate:Mat::Asphalt;
        }
        if(edge>-.06f) return r->park && c.grain>.52f?Mat::Aggregate:Mat::Concrete;
        if(edge>-.16f && r->primary) return Mat::Rock;
        return Mat::Asphalt;
    }
    case Biome::Desert: {
        if(edge>.01f) return c.grain>.56f?Mat::Sand:ground;
        if(!r->primary && axis<.19f+.10f*c.grain) return ground;
        return r->primary || std::abs(axis-.46f)<.17f?Mat::Clay:Mat::Sand;
    }
    case Biome::Forest:
        if(edge>.04f) return c.grain>.48f?Mat::Soil:ground;
        if(r->primary) return edge<-.19f?Mat::Aggregate:Mat::Soil;
        return std::abs(axis-.38f)<.16f+.07f*c.grain?Mat::Soil:ground;
    case Biome::Tundra:
        if(edge>-.08f) return c.grain>.47f?Mat::Sand:Mat::Soil;
        return r->primary?Mat::Aggregate:Mat::Soil;
    case Biome::Village:
        if(edge>.78f+.26f*c.grain) return ground;
        if(!traffic) return Mat::Grass;
        if(r->primary) return edge<-.10f?Mat::Asphalt:Mat::Aggregate;
        if(edge>.02f || axis<.15f+.12f*c.grain) return Mat::Grass;
        return std::abs(axis-.42f)<.18f?Mat::Soil:Mat::Sand;
    default:return ground;
    }
}
float terrain(const Plan& p,Cell& c,V2 pos) {
    V2 q=pos-p.center;float x=q.x,z=q.z,offset=p.ornament;
    // Broad landforms between sites have their own geological wavelength.
    // Introduce metre-scale relief near settlement and woodland, smoothly,
    // rather than copying an old map's mixed rock bricks onto every acre.
    float detail=smooth((4.f-c.districtEdge)*.12f);
    float n=patch(x*.012f,z*.012f,p.seed),fine=patch(x*.024f,z*.024f,p.seed+37);
    if(detail>0) {
        n=lerp(n,patch(x*.066f,z*.066f,p.seed),detail);
        fine=lerp(fine,patch(x*.137f,z*.137f,p.seed+37),detail);
    }
    float edge=std::min({c.lane,c.pad,c.sector});
    float ch=channelAt(p,q);c.water=std::abs(ch);c.grain=fine;
    float h=0;Mat m=Mat::Grass;
    switch(p.biome) {
    case Biome::City: {
        // Green courts are continuous ground. Hard surfaces belong to streets,
        // buildings and their connected accesses, not to square noise samples.
        float escarp=smooth((p.parkDepth(q)+2.f)*.072f);
        h=.42f*n+.22f*fine+escarp*(1.3f+2.2f*n);
        m=n>.74f && fine>.55f && c.road>1.3f?Mat::Soil:Mat::Grass;
        break;
    }
    case Biome::Desert: {
        // Sand accumulates in the lee of the fan, not in identical dunes on
        // every acre. Long exposed gravel benches flank the deeper drainages.
        float fan=patch(.012f*x+.006f*z,.015f*z-.004f*x,p.seed+216);
        float w=mod(.013f*x+.006f*z+.45f*n+.23f*fan+offset,1.f);
        float crest=smooth(w<.73f?w/.73f:(1.f-w)/.27f);
        // Two tributary fingers taper into the wash from the upslope fan.
        float fork=x+p.size*.17f;
        if(fork>0.f) c.water=std::min(c.water,std::abs(ch-fork*.62f-.9f*std::sin(fork*.14f))*1.55f);
        float gully=p.size*.22f-x;
        if(gully>0.f) c.water=std::min(c.water,std::abs(ch+gully*.63f+1.1f*std::sin(gully*.11f))*1.8f);
        float bank=smooth((c.water-1.1f)*.31f);
        float bench=smooth((fan-.42f)*3.8f),lee=1.f-bench;
        h=(.27f+.58f*n+bench*(1.05f+1.28f*fine)+lee*crest*crest*(1.55f+1.72f*n))*bank-.28f*(1.f-bank);
        m=fan>.67f && n>.48f?Mat::Rock:(fan>.55f || (c.water>2.1f && c.water<4.1f+2.9f*n)?Mat::Clay:Mat::Sand);
        break;
    }
    case Biome::Forest: {
        c.wetDistance=std::max(c.water-(.68f+.43f*n),1.35f-edge);
        c.shoreBand=std::abs(c.wetDistance);
        h=(.22f+2.25f*smooth((n-.21f)*1.6f)+fine*.51f)*smooth(c.wetDistance*.55f);
        m=n>.76f && fine>.6f?Mat::Rock:(fine<.21f || c.water<1.6f?Mat::Soil:Mat::Grass);
        if(c.wetDistance<0) m=Mat::Water;
        break;
    }
    case Biome::Tundra: {
        Inlet inlet=inletAt(p,q,n,fine,c.pad,edge,c.districtEdge);
        float seam;c.wetDistance=inlet.wet;
        c.shoreBand=std::min(std::abs(inlet.wet),inlet.wet<2.f?std::abs(inlet.liquid):Far);
        m=tundraMineral(q,n,c.water,c.rockBand,seam);
        float bench=smooth((-inlet.sea-2.5f)*.14f);
        h=(.12f+bench*(.5f+2.3f*n+.8f*seam))*smooth(inlet.wet*.35f);
        if(inlet.sea>-1.3f && inlet.sea<.9f) {h=.05f*smooth(inlet.wet*.35f);m=Mat::Sand;}
        if(inlet.wet<0) m=inlet.liquid<0?Mat::Water:Mat::Ice;
        break;
    }
    case Biome::Village: {
        c.plot=plotAt(p,q,c.water);
        c.wetDistance=std::max(c.water-.65f,1.3f-edge);
        c.shoreBand=std::abs(c.wetDistance);
        h=(.25f+1.43f*n)*smooth(c.wetDistance*.47f);
        m=c.water<1.15f?Mat::Soil:Mat::Grass;
        if(c.wetDistance<0) m=Mat::Water;
        break;
    }
    default:break;
    }
    c.earth=m;
    // Limit the cross grade of the cut itself. Interpolating the full
    // difference in a fixed five-metre shoulder made steep plateaus shed
    // their paved drives onto disconnected one- and two-metre ledges.
    auto recovery=[](float d) {d=std::max(0.f,d);return .285f*d*(d/(d+.85f));};
    float bench=std::clamp(h,0.f,.20f);
    float buildVerge=p.biome!=Biome::Forest?5.4f*smooth((8.f-c.districtEdge)*(1.f/16.f)):0.f;
    float r=recovery(std::min(c.lane,c.road-buildVerge)-.70f),lot=recovery(std::min(c.pad,c.sector));
    float relieved=std::clamp(h,bench-r,bench+r);
    // Shallow road drain outside the wheelway. It fades across preserved lots
    // and fords instead of gouging the lane, or entering the launch apron.
    float drain=0;
    if(p.biome!=Biome::City && c.road>0 && c.road<2.f && !wetGround(m))
        drain=.110f*smooth(1.f-std::abs(c.road-.85f)*1.18f);
    return 3.f+std::clamp(relieved-drain,-lot,lot);
}
struct RoadHit {const Route* road=nullptr;float axis=0,edge=Far;};
RoadHit roadHit(const Route& r,V2 pos) {
    V2 d=pos-r.a;float t=sat(dot(d,r.delta)*r.invLength2);
    float axis=len(d-r.delta*t);
    return {&r,axis,axis-r.width};
}
// The continuous carriageway takes right of way at an access mouth. In the
// adjoining verge the nearest edge still wins, so the spur flares into it.
int roadPriority(Biome biome,const RoadHit& h) {
    if(biome==Biome::City && !h.road->court)
        return h.edge<-.06f?2:0;
    if(h.road->primary && biome==Biome::Village)
        return h.edge<-.10f?2:h.edge<.16f?1:0;
    if(h.road->primary && (biome==Biome::Forest || biome==Biome::Tundra))
        return h.edge<-.08f?1:0;
    return 0;
}
RoadHit roadAt(const Plan& p,const std::vector<RoadRef>& refs,int head,V2 at) {
    if(head<0) return {};
    RoadHit hit=roadHit(p.roads[refs[head].road],at);
    int next=refs[head].next;
    if(next<0) return hit;
    int priority=roadPriority(p.biome,hit);
    for(;next>=0;next=refs[next].next) {
        RoadHit candidate=roadHit(p.roads[refs[next].road],at);
        int rank=roadPriority(p.biome,candidate);
        if(rank>priority || (rank==priority && candidate.edge<hit.edge)) {hit=candidate;priority=rank;}
    }
    return hit;
}

// Coarse route/yard clearances are distance fields, not square ownership flags.
// Bilinear samples give each ford a continuous meeting with its bank.
struct Margins {
    const Cell &a,&b,&d,&e; float u,v;
    template<class T> float get(T Cell::*f)const {return lerp(lerp(a.*f,b.*f,u),lerp(d.*f,e.*f,u),v);}
};
Margins marginsAt(const std::vector<Cell>& cells,int size,V2 pos) {
    float x=std::clamp(pos.x-.5f,0.f,float(size-1)),z=std::clamp(pos.z-.5f,0.f,float(size-1));
    int l=int(x),r=std::min(l+1,size-1),t=int(z)*size,b=std::min(t+size,(size-1)*size);
    return {cells[l+t],cells[r+t],cells[l+b],cells[r+b],x-l,z-int(z)};
}
// The gutter belongs to the sealed public street, never its concrete verge,
// an objective easement, a private court or the spaceport's freight access.
float streetCut(const Plan& p,const std::vector<Cell>& cells,const std::vector<RoadRef>& refs,
                const Cell& c,const RoadHit& hit,V2 at) {
    const Route& s=*hit.road;
    V2 d=at-s.a;
    float along=dot(d,s.delta)*(s.invLength2*s.length);
    // Leave the full pedestrian crossing and its setback on the intact bench.
    float clear=std::min(along,s.length-along)-3.75f;
    if(clear<=0.f)return 0.f;
    float inside=-hit.edge-(s.primary?.16f:.06f);
    float phase=.37f*s.a.x+.61f*s.a.z+(d.x*s.delta.z>d.z*s.delta.x?4.f:0.f);
    float cut=streetDepression(inside,along+phase);
    if(cut<=0.f)return 0.f;
    if(c.pad<3.f || c.sector<3.f || c.easement*EasementQuantum<3.f) {
        Margins g=marginsAt(cells,p.size,at);
        // Signed road distance becomes unsigned at the corridor boundary.
        // Bilinear averaging on the unit grid can overestimate that distance
        // by at most half the tile diagonal: keep the entire easement intact.
        clear=std::min({clear,g.get(&Cell::pad)-.60f,g.get(&Cell::sector)-.60f,
                        g.get(&Cell::easement)*EasementQuantum-.71f});
    }
    // A side street/drive can join partway down this block. The fine paint
    // index already contains every competing edge within the 1.70-unit fade.
    for(int ref=c.roadHead;ref>=0;ref=refs[ref].next) {
        const Route& other=p.roads[refs[ref].road];
        if(&other!=&s)clear=std::min(clear,roadHit(other,at).edge-.70f);
    }
    return cut*smooth(clear);
}
// Most columns inherit the inexpensive bilinear terrain. Re-evaluate the
// actual water, ice, mineral or field contour only where it can change class.
void paintGround(World& w,const Plan& p,const std::vector<Cell>& cells,const std::vector<RoadRef>& refs,const std::vector<Tile>& tiles) {
    // A turned bed is a shallow landform, not repeated dark lines across
    // any brown material. Follow the actual field contour right up to the
    // headland; neither a driveway nor the bank of the stream gets furrows.
    std::vector<float> bedOffset;
    if(p.biome==Biome::Village) {
        bedOffset.resize(p.size*BrickEdge);
        for(int i=0;i<int(bedOffset.size());++i) {
            float x=(i+.5f)*Pitch-p.center.x;
            bedOffset[i]=-.29f*x+2.20f*std::sin(.050f*x+p.ornament)+.085f*std::sin(.28f*x+.41f*p.ornament);
        }
    }
    for(int z=0;z<p.size;++z) for(int x=0;x<p.size;++x) {
        int j=x+z*p.size;const Cell& c=cells[j];
        bool alluvium=p.biome==Biome::Desert && c.district>=0 && c.water<5.2f;
        bool shore=c.shoreBand<(p.biome==Biome::Tundra?4.7f:2.5f);
        bool mineral=p.biome==Biome::Tundra && c.district>=0 && c.rockBand<.77f && !wetGround(c.earth) && c.earth!=Mat::Sand;
        bool head=p.biome==Biome::Village && std::abs(c.plot.margin)<1.25f;
        bool landing=c.landing<1.1f;
        // Every field has a physical crop cap and headland. Closely spaced
        // displaced plough ridges are reserved for cultivated settlement lots.
        bool beds=c.district>=0 && c.plot.margin>0 && (c.plot.coat==Mat::Clay || c.plot.coat==Mat::Soil);
        if(!beds && !shore && !mineral && !head && !alluvium && !landing && c.roadHead<0) {
            // Parcel interiors need no fine survey; only replace a different
            // cap. In particular, cut straw must not generate a sand stratum.
            if(c.plot.margin>0.f && c.plot.coat!=tiles[j].material)
                for(int vz=z*BrickEdge;vz<(z+1)*BrickEdge;++vz) for(int vx=x*BrickEdge;vx<(x+1)*BrickEdge;++vx) {
                    V2 at={(vx+.5f)*Pitch,(vz+.5f)*Pitch};
                    w.set(vx,int(w.ground(at)*BrickEdge)-1,vz,c.plot.coat);
                }
            continue;
        }
        for(int k=0;k<8;++k) for(int l=0;l<8;++l) {
            int vx=x*8+l,vz=z*8+k;
            V2 at={(vx+.5f)*Pitch,(vz+.5f)*Pitch},q=at-p.center;
            Cell local=c;float top=0;
            if(landing) local.landing=marginsAt(cells,p.size,at).get(&Cell::landing);
            if(shore) {
                Margins g=marginsAt(cells,p.size,at);
                local.pad=g.get(&Cell::pad);local.sector=g.get(&Cell::sector);local.lane=g.get(&Cell::lane);
                local.districtEdge=g.get(&Cell::districtEdge);
                local.road=g.get(&Cell::road);top=terrain(p,local,at);
            } else if(head) {
                float water=std::abs(channelAt(p,q));
                local.plot=plotAt(p,q,water);
                local.earth=water<1.15f?Mat::Soil:Mat::Grass;
            } else if(mineral) {
                float ignore,seam;
                float detail=smooth((4.f-marginsAt(cells,p.size,at).get(&Cell::districtEdge))*.12f);
                float n=lerp(patch(q.x*.012f,q.z*.012f,p.seed),patch(q.x*.066f,q.z*.066f,p.seed),detail);
                local.earth=tundraMineral(q,n,std::abs(channelAt(p,q)),ignore,seam);
            }
            RoadHit hit=roadAt(p,refs,c.roadHead,at);
            // Grade breakup follows the surveyed landscape rather than jumping
            // a whole tile at its centre. No independent stochastic stipple.
            if(hit.edge<1.74f && !shore) local.grain=marginsAt(cells,p.size,at).get(&Cell::grain);
            bool traffic=hit.road && hit.edge<=trafficShoulder(p.biome,*hit.road,local.grain);
            // Generation precedes the full survey upload. Write even when
            // the road's material is identical to the terrain on either side.
            if(traffic)w.landSkin[vx+vz*p.size*BrickEdge]|=LandTrafficBit;
            Mat m=coating(p,local,hit.road,hit.axis,hit.edge,traffic);
            float boundary=1.05f+.68f*local.grain;
            bool bed=c.district>=0 && (m==Mat::Clay || m==Mat::Soil) && m==local.plot.coat && local.plot.margin>0 && hit.edge>boundary;
            if(bed) {
                if(!shore) top=(w.landSkin[vx+vz*p.size*BrickEdge]&65535u)/1024.f;
                float run=(q.z+bedOffset[vx])*(1.f/.66f),phase=run-std::floor(run);
                float ridge=smooth(phase<.33f?phase/.33f:(1.f-phase)/.67f);
                float fade=smooth(std::min(local.plot.margin,hit.edge-boundary)*1.75f);
                // A complete bed is 25–35 cm deep at the established scale.
                // Even on an otherwise level deployment lot the crest stays
                // within half a voxel; vehicle access hasn't acquired steps.
                top+=(ridge-.50f)*(.078f+.030f*local.grain)*fade;
            }
            if(shore || bed) {
                int layers=wetGround(m)?std::clamp(1+int(std::max(0.f,-local.wetDistance)*1.7f),1,m==Mat::Ice?3:5):0;
                w.terrainColumn(vx,vz,top,local.earth,layers);
                if(m==local.earth) continue;
            }
            if(alluvium && (m==Mat::Sand || m==Mat::Clay) && hit.edge>.18f) {
                float wash=marginsAt(cells,p.size,at).get(&Cell::water);
                // Deposited silt in the braided bed, freckled clay at its
                // margins. The dry wash reads without introducing a blue river.
                uint32_t blot=key(int(at.x*2.7f),int(at.z*2.7f),p.seed+118);
                float eddy=.52f+.30f*std::sin(.47f*q.x+.35f*q.z+p.ornament)+.48f*c.grain;
                if(wash<eddy) m=(blot&3u)==0?Mat::Clay:Mat::Soil;
                else if(unit(blot)<sat((4.4f-wash)*.227f)*(.11f+.34f*c.grain)+.028f) m=(blot&7u)==0?Mat::Rock:Mat::Clay;
            }
            if(!shore && !bed && m==tiles[j].material) continue;
            if(m==Mat::Asphalt && hit.road && hit.road->publicStreet) {
                float cut=streetCut(p,cells,refs,c,hit,at);
                if(cut>.5f/1024.f) {
                    float grade=float(w.landSkin[vx+vz*p.size*BrickEdge]&65535u)/1024.f;
                    // Replace the measured support and solid courses together.
                    // terrainColumn seats the seal; the third course is its base.
                    w.terrainColumn(vx,vz,grade-cut,Mat::Asphalt);
                    w.set(vx,int(w.ground(at)*BrickEdge)-3,vz,Mat::Aggregate);
                    continue;
                }
            }
            // Seal and subbase follow the *fine* paved strip. An adjacent
            // dune or garden must not inherit a square of buried road.
            int cap=int(w.ground(at)*BrickEdge)-1;
            w.set(vx,cap,vz,m);
            if(m==Mat::Asphalt || m==Mat::Concrete) {
                w.set(vx,cap-1,vz,m);w.set(vx,cap-2,vz,Mat::Aggregate);
            }
        }
    }
}

// Conservative horizontal bounds for the authored stamps, independent of yaw.
constexpr float PropRadius[]={2.8f,3.85f,3.9f,3.2f,3.f,2.4f,1.8f,1.5f,2.f,1.1f,1.2f,1.85f,.85f,2.f,1.1f,.8f,1.15f,3.45f,1.65f,
    1.90f,.87f,.81f,2.f,1.52f,1.52f};
static_assert(sizeof(PropRadius)/sizeof(float)==size_t(Prop::Count));
struct SetDresser {
    const Plan& p;std::vector<Cell>& cells;const std::vector<RoadRef>& refs;World& world;
    // Quarter-unit oriented footprint atlas. A trunk can fit between two
    // buildings, a long fence next to a lane, and adjoining houses can share
    // a street wall without any of these objects intersecting physically.
    struct Lot {V2 q,half;Frame axes;};
    std::vector<Lot> lots;
    std::vector<std::pair<V2,uint32_t>> loose;
    SetDresser(const Plan& p_,std::vector<Cell>& c,const std::vector<RoadRef>& refs_,World& w):
        p(p_),cells(c),refs(refs_),world(w) {
        lots.reserve(7*p.info.starts.size());
        auto lot=[&](V2 q,Build kind,Frame axis) {
            // canPlace includes cells touching the rotated perimeter.
            V2 h=spec(kind).half+V2{Pitch,Pitch};lots.push_back({q,h,axis});
        };
        Frame north{{0,1}};
        for(V2 s:p.info.starts) {
            Frame home{norm(p.center-s)};lot(s,Build::HQ,home);lot(s,Build::HQ,north);
            lot(s+home.right()*5.6f,Build::Barracks,home);lot(s-home.right()*6.75f,Build::MotorPool,home);
            lot(s-home.forward*7.85f,Build::Airfield,home);
            lot(s+V2{5.6f,0},Build::Barracks,north);lot(s-V2{5.8f,0},Build::MotorPool,Frame{polar(.28f)});
        }
    }
    const Cell& cell(V2 q) const {return cells[int(q.x)+int(q.z)*p.size];}
    bool inhabited(V2 q) const {
        return q.x>=0 && q.z>=0 && q.x<p.size && q.z<p.size && cell(q).district>=0;
    }
    static uint32_t lotBit(int x,int z) {return 1u<<(2*((x&3)+4*(z&3)));}
    uint32_t& parcel(int x,int z) {return cells[(x>>2)+(z>>2)*p.size].parcels;}
    static bool tree(Prop k){return k==Prop::Pine || k==Prop::Broadleaf;}
    static bool building(Prop k){return k==Prop::Apartment || k==Prop::Shop || k==Prop::House || k==Prop::Shed;}
    static V2 footprint(Prop k) {
        constexpr V2 half[]={{.56f,.56f},{.58f,.58f},{2.44f,2.82f},{2.18f,2.02f},{1.78f,1.98f},{1.46f,1.75f},
            {1.16f,1.13f},{1.26f,1.01f},{.77f,1.31f},{.78f,.28f},{.22f,.22f},{1.05f,1.32f},{.59f,.47f},
            {1.90f,.16f},{.85f,.65f},{.59f,.54f},{.72f,.66f},{2.1f,2.7f},{1.f,1.2f},
            {1.76f,.64f},{.69f,.47f},{.71f,.36f},{1.80f,.85f},{1.21f,.97f},{1.21f,.97f}};
        static_assert(sizeof(half)/sizeof(V2)==size_t(Prop::Count));return half[int(k)];
    }
    // The atlas packs trunks, posts and walls. Foundations must clear the
    // *whole* prop: balcony, porch roof, lamp arm, leaning crown and all.
    bool blocksLot(Prop k,V2 q,float yaw) const {
        Frame axis{polar(yaw)};V2 h=footprint(k);
        switch(k) {
        case Prop::Pine:case Prop::Broadleaf:case Prop::Boulder:case Prop::Stump:case Prop::Scrub: {
            float r=PropRadius[int(k)]+Pitch;
            for(const Lot& lot:lots) {
                V2 d=q-lot.q;
                float x=std::max(0.f,std::abs(dot(d,lot.axes.right()))-lot.half.x);
                float z=std::max(0.f,std::abs(dot(d,lot.axes.forward))-lot.half.z);
                if(x*x+z*z<=r*r) return true;
            }
            return false;
        }
        case Prop::Apartment:q=q+axis.forward*.20f;h={2.86f,3.05f};break; // includes the three-address rowhouse
        case Prop::Shop:q=q+axis.forward*.15f;h={2.27f,2.74f};break; // loading awning on the deep warehouse
        case Prop::House:q=q+axis.forward*.10f;h={1.97f,2.43f};break;
        case Prop::Shed:h={1.49f,2.f};break;
        case Prop::StreetLamp:q=q+axis.forward*.43f;h={.22f,.66f};break;
        case Prop::Tower:h={1.12f,1.25f};break;
        case Prop::Fence:h={1.90f,.21f};break;
        case Prop::Cactus:h={.86f,.37f};break;
        case Prop::HayBale:h={.85f,.83f};break;
        default:break;
        }
        for(const Lot& lot:lots) {
            V2 d=q-lot.q;
            if(std::abs(d.x)>11.f || std::abs(d.z)>11.f) continue;
            bool apart=false;
            for(V2 n:{axis.right(),axis.forward,lot.axes.right(),lot.axes.forward}) {
                float r=h.x*std::abs(dot(n,axis.right()))+h.z*std::abs(dot(n,axis.forward))+
                        lot.half.x*std::abs(dot(n,lot.axes.right()))+lot.half.z*std::abs(dot(n,lot.axes.forward));
                if(std::abs(dot(d,n))>r){apart=true;break;}
            }
            if(!apart)return true;
        }
        return false;
    }
    template<class Fn> bool footprintCells(Prop k,V2 q,float yaw,Fn use) const {
        V2 h=footprint(k),f=polar(yaw),right={f.z,-f.x};
        // Allow an urban crown to overhang its yard, but do not subsequently
        // fill the space up to the trunk with another building.
        if(k==Prop::Broadleaf && p.biome==Biome::City) h={1.70f,1.70f};
        float ex=std::abs(right.x)*h.x+std::abs(f.x)*h.z,ez=std::abs(right.z)*h.x+std::abs(f.z)*h.z;
        int width=p.size*4;
        if(q.x-ex<.16f || q.z-ez<.16f || q.x+ex>p.size-.16f || q.z+ez>p.size-.16f) return false;
        int left=int((q.x-ex)*4),top=int((q.z-ez)*4),endX=int((q.x+ex)*4),endZ=int((q.z+ez)*4);
        for(int z=top;z<=endZ;++z) for(int x=left;x<=endX;++x) {
            V2 d={(x+.5f)*.25f-q.x,(z+.5f)*.25f-q.z};
            if(std::abs(dot(d,right))>h.x+.075f || std::abs(dot(d,f))>h.z+.075f) continue;
            if(!use(x+z*width,cells[(x>>2)+(z>>2)*p.size])) return false;
        }
        return true;
    }
    bool fits(Prop k,V2 q,float yaw=0) const {
        if(q.x<.3f || q.z<.3f || q.x>=p.size-.3f || q.z>=p.size-.3f) return false;
        const Cell& c=cell(q);
        if(c.earth==Mat::Ice || c.earth==Mat::Water) return false;
        float radius=PropRadius[int(k)];
        if(c.pad<6.f && yardEdges(p.yardLocal(q)).edge()<=radius+Pitch) return false;
        if(c.pad<7.f && blocksLot(k,q,yaw)) return false;
        // Footprint packing alone tests a trunk or wall, not a canopy,
        // awning or roof. Keep the first straight trip to the home flag clear.
        if(c.lane<radius+1.5f) for(size_t i=0;i<p.info.starts.size();++i) {
            V2 a=p.info.starts[i],d=p.info.nodes[i]-a;
            V2 near=a+d*sat(dot(q-a,d)/dot(d,d));
            float clear=radius+.65f;
            if(dot(q-near,q-near)<clear*clear) return false;
        }
        if(tree(k) && (c.pad<radius+.4f || c.prop<1.15f || c.landing<radius*.72f)) return false;
        bool curb=k==Prop::BusStop || k==Prop::Refuse || k==Prop::Crates || k==Prop::ParkedCar || k==Prop::Wreck;
        bool verge=curb || k==Prop::Hedge || k==Prop::Heath || k==Prop::Saltbush;
        float grade=curb?world.ground(q):0.f;
        if(building(k)) {
            float h=world.ground(q);V2 extent=footprint(k);Frame f{polar(yaw)};
            // Perimeter checks include the downhill corner. A building with
            // a 0.40-unit footing cannot bridge twice that much exposed air.
            for(int z=-1;z<=1;++z) for(int x=-1;x<=1;++x) if(x || z)
                if(std::abs(world.ground(q+f.turn({extent.x*x,extent.z*z}))-h)>.375f) return false;
        }
        return footprintCells(k,q,yaw,[&](int at,const Cell& v) {
            int x=at%(p.size*4),z=at/(p.size*4);
            if((v.parcels&(3u*lotBit(x,z))) || v.pad<=.27f || v.sector<=.16f || v.landing<=.18f ||
               v.lane<=(k==Prop::StreetLamp?-.12f:.05f) || wetGround(v.earth)) return false;
            if(verge) {
                int width=p.size*4,ix=2*(at%width),iz=2*(at/width);
                V2 sample={(ix+1)*Pitch,(iz+1)*Pitch};
                if(v.roadHead>=0 && v.road<1.f) for(int j=v.roadHead;j>=0;j=refs[j].next)
                    if(roadHit(p.roads[refs[j].road],sample).edge<.15f) return false;
                // The packing atlas reserves walls, not roof overhangs. Don't
                // push a new stop or hedge through a porch or across a bank.
                float local=world.ground(sample);
                if(world.height(sample)>local+Pitch || (curb && std::abs(local-grade)>Pitch)) return false;
                if(v.shoreBand<4.7f) for(int z=iz;z<iz+2;++z) for(int x=ix;x<ix+2;++x)
                    if(wetGround(skinMaterial(world.landSkin[x+z*(2*width)]))) return false;
            }
            else if(v.shoreBand<4.7f) {
                int width=p.size*4,x=(at%width)*2+1,z=(at/width)*2+1;
                if(wetGround(skinMaterial(world.landSkin[x+z*(2*width)]))) return false;
            }
            return true;
        });
    }
    void mark(Prop k,V2 q,float yaw) {
        footprintCells(k,q,yaw,[&](int at,const Cell&){int x=at%(p.size*4),z=at/(p.size*4);parcel(x,z)|=lotBit(x,z);return true;});
        if(building(k)) disc(p,cells,q,std::min(footprint(k).x,footprint(k).z),4.f,&Cell::prop);
        if(k==Prop::BusStop) disc(p,cells,q,1.95f,3.f,&Cell::prop);
    }
    template<class Fn> void groundRect(V2 q,Frame f,float wide,float deep,Fn paint) {
        V2 right=f.right();float rx=std::abs(right.x)*wide+std::abs(f.forward.x)*deep;
        float rz=std::abs(right.z)*wide+std::abs(f.forward.z)*deep;
        int x0=std::max(0,int((q.x-rx)*8)),x1=std::min(p.size*8,int(std::ceil((q.x+rx)*8)));
        int z0=std::max(0,int((q.z-rz)*8)),z1=std::min(p.size*8,int(std::ceil((q.z+rz)*8)));
        for(int z=z0;z<z1;++z) for(int x=x0;x<x1;++x) {
            V2 at={(x+.5f)*Pitch,(z+.5f)*Pitch},d=at-q;
            V2 local={dot(d,right),dot(d,f.forward)};
            if(std::abs(local.x)<=wide && std::abs(local.z)<=deep) paint(x,z,at,local);
        }
    }
    // Door aprons and service courts join their access street; never paint
    // over a public lane, a ford, or the field on the other side of the road.
    void apron(V2 q,Frame f,float wide,float deep,Mat m,bool driveway=false) {
        groundRect(q,f,wide,deep,[&](int x,int z,V2 at,V2) {
            uint32_t& bits=parcel(x>>1,z>>1);uint32_t bit=lotBit(x>>1,z>>1);
            if(bits&bit) return;
            const Cell& c=cell(at);if(wetGround(c.earth)) return;
            if(c.roadHead>=0) {
                RoadHit h=roadAt(p,refs,c.roadHead,at);const Route& s=*h.road;
                float curb=p.biome==Biome::City && !s.court && !driveway?(s.primary?.64f:s.park?.25f:.40f):-.04f;
                if(h.edge<curb) return;
            }
            auto& skin=world.landSkin[x+z*world.size*BrickEdge];
            if(c.shoreBand<5.f && wetGround(skinMaterial(skin))) return;
            skin|=LandTrafficBit;
            world.set(x,int(world.ground(at)*8)-1,z,m);
            if(driveway) bits|=2u*bit;
        });
    }
    void farmyard(Prop k,V2 q,Frame f,uint32_t seed) {
        bool house=k==Prop::House;V2 h=footprint(k);
        float front=h.z+(house?1.20f:.90f),back=h.z+.75f+1.35f*unit(seed);
        float wide=h.x+.52f+.73f*unit(mix(seed+1)),shift=(front-back)*.5f,deep=(front+back)*.5f;
        groundRect(q+f.forward*shift,f,wide,deep,[&](int x,int z,V2 at,V2 local) {
            // Curtilage wraps the building: wider at the front, and rounded
            // into the orchard behind. No rectangular patch floating in a field.
            float u=std::max(0.f,std::abs(local.x)-(wide-1.05f)),v=std::max(0.f,std::abs(local.z)-(deep-1.05f));
            if(u*u+v*v>1.1f) return;
            if(parcel(x>>1,z>>1)&(3u*lotBit(x>>1,z>>1))) return;
            const Cell& c=cell(at);
            if(c.water<2.25f && std::abs(channelAt(p,at-p.center))<1.25f) return;
            if(c.roadHead>=0 && roadAt(p,refs,c.roadHead,at).edge<.12f) return;
            Mat old=skinMaterial(world.landSkin[x+z*p.size*BrickEdge]);
            if(old!=Mat::Grass && old!=Mat::Clay && old!=Mat::Sand && old!=Mat::Soil) return;
            Mat finish=house?Mat::Grass:Mat::Soil;
            if(finish!=old) world.set(x,int(world.ground(at)*BrickEdge)-1,z,finish);
        });
    }
    void stamp(Prop k,V2 q,float yaw,uint32_t seed) {
        world.prop(k,q,yaw,seed);
        mark(k,q,yaw);
        if(k==Prop::Refuse && p.biome!=Biome::Forest && seed%3u!=0) {
            Frame side{polar(yaw)};loose.push_back({q+side.turn({.91f,.34f}),mix(seed+211)});
        }
    }
    bool add(Prop k,V2 q,float yaw,uint32_t seed) {
        if(!fits(k,q,yaw)) return false;
        if(building(k)) {
            Frame f{polar(yaw)};V2 half=footprint(k);float door=half.z-.2f;
            const Cell& lot=cell(q);
            if(p.biome==Biome::Village) farmyard(k,q,f,seed);
            if(lot.roadId>=0) {
                // Connect the actual doorway to its verge. An isolated rural
                // shed needs no token rectangle of paving in front of it.
                const Route& s=p.roads[lot.roadId];
                V2 sill=q+f.forward*door,curb=s.a+s.delta*sat(dot(sill-s.a,s.delta)*s.invLength2);
                V2 d=curb-sill;float reach=len(d);
                if(reach>.1f && reach<9.f) {
                    Mat finish=p.biome==Biome::City?Mat::Concrete:k==Prop::House?Mat::Soil:Mat::Aggregate;
                    float wide=k==Prop::Shop?.95f:k==Prop::Shed?.73f:.39f;
                    // Only the first, straight step leaves through the sill.
                    // All later legs must stay outside the proposed building
                    // (not yet in the atlas), including the driveway's width.
                    float margin=wide+.20f,front=half.z+margin,side=half.x+margin;
                    V2 offset=curb-q;float gateX=dot(offset,f.right()),gateZ=dot(offset,f.forward);
                    std::array<V2,5> path{};int count=0;
                    path[count++]=sill;
                    path[count++]=q+f.forward*front;
                    if(gateZ<front && std::abs(gateX)<side && gateZ>-front) {
                        // The street is already at the wall or sill; there is
                        // no separate drive to stamp into this narrow gap.
                        count=0;
                    } else if(gateZ<front) {
                        float hand=gateX<0?-side:side;
                        path[count++]=q+f.turn({hand,front});
                        path[count++]=q+f.turn({hand,std::max(-front,gateZ)});
                    }
                    if(count) path[count++]=curb;
                    auto open=[&](V2 a,V2 b) {
                        int count=std::max(1,int(std::ceil(len(b-a)*4)));
                        for(int j=0;j<=count;++j) {
                            V2 v=a+(b-a)*(float(j)/count);
                            if(v.x<0 || v.z<0 || v.x>=p.size || v.z>=p.size) return false;
                            int x=int(v.x*4),z=int(v.z*4);
                            if((parcel(x,z)&lotBit(x,z)) || !world.passable(v,true) ||
                               wetGround(skinMaterial(world.landSkin[int(v.x*8)+int(v.z*8)*p.size*8]))) return false;
                        }
                        return true;
                    };
                    bool clear=count>=2;
                    for(int i=1;i<count && clear;++i) clear=open(path[i-1],path[i]);
                    if(clear) for(int i=1;i<count;++i) {
                        V2 drive=path[i]-path[i-1];float run=len(drive);if(run<.05f) continue;
                        apron((path[i-1]+path[i])*.5f,Frame{drive*(1.f/run)},wide,run*.5f,finish,true);
                    }
                }
            }
        }
        stamp(k,q,yaw,seed);return true;
    }
    float facing(V2 q,float fallback) const {
        const Cell& c=cell(q);if(c.roadId<0) return fallback;
        const Route& s=p.roads[c.roadId];V2 to=s.a+s.delta*sat(dot(q-s.a,s.delta)*s.invLength2)-q;
        return std::atan2(to.x,to.z);
    }
    void fence(V2 q,V2 direction,int count,uint32_t seed) {
        direction=norm(direction);float yaw=std::atan2(-direction.z,direction.x);
        // Test each rail against the landscape before adjacent sections share posts.
        std::array<V2,4> at{};std::array<bool,4> use{};
        for(int j=0;j<count;++j) {at[j]=q+direction*(3.76f*j);use[j]=fits(Prop::Fence,at[j],yaw);}
        for(int j=0;j<count;++j) if(use[j]) stamp(Prop::Fence,at[j],yaw,mix(seed+j));
    }
    void surrounds(Prop k,V2 q,float yaw,uint32_t seed) {
        Frame f{polar(yaw)};float hand=(seed&1)?1.f:-1.f;
        auto put=[&](Prop what,float x,float z,float turn,int n) {
            return add(what,q+f.turn({hand*x,z}),yaw+turn,mix(seed+n));
        };
        if(p.biome!=Biome::City && p.biome!=Biome::Forest &&
           (k==Prop::Shed || (k==Prop::House && seed%3u==0))) {
            // Park beside a wall, not in the driveway running from its door.
            // The second side and rear of a sloping lot may be the level side.
            Prop car=k==Prop::Shed && seed%3u==0?Prop::Wreck:Prop::ParkedCar;
            for(V2 v:{V2{3.20f,-.65f},V2{-3.35f,-1.05f},V2{1.15f,-3.67f},V2{-2.98f,1.65f}}) {
                float turn=v.z< -3.f?Pi*.52f:car==Prop::Wreck?.27f:.035f;
                if(put(car,v.x,v.z,turn,20))break;
            }
        }
        switch(p.biome) {
        case Biome::City:
            put(seed%3u?Prop::Refuse:Prop::UtilityBox,3.95f,1.45f,0,1);
            put(Prop::ParkedCar,4.75f,4.6f,Pi*.5f,2);
            put(Prop::StreetLamp,-3.9f,4.3f,0,3);
            if(k==Prop::House) put(Prop::Broadleaf,-3.3f,-2.6f,.55f,4);
            break;
        case Biome::Desert:
            put(Prop::Shed,5.4f,-2.25f,.08f,4);
            put(seed&8u?Prop::Crates:Prop::UtilityBox,-3.65f,.5f,0,5);
            fence(q+f.turn({-3.9f,-3.15f}),f.right()*-1.f,2,mix(seed+6));
            put(Prop::Saltbush,4.1f,3.4f,.6f,7);
            break;
        case Biome::Forest:
            put(Prop::Pine,2.85f,-2.35f,.43f,8);
            put(Prop::Broadleaf,-3.15f,2.3f,1.16f,9);
            put(Prop::Heath,-2.1f,-1.7f,.26f,10);
            put(Prop::Stump,1.9f,2.3f,.93f,11);
            break;
        case Biome::Tundra:
            if(k==Prop::Tower || seed%4u==0) put(k==Prop::Tower?Prop::Shed:Prop::Tower,4.85f,-2.0f,0,12);
            put(seed&8u?Prop::Crates:Prop::Refuse,-3.1f,-1.5f,0,13);
            put(Prop::StreetLamp,3.4f,3.7f,0,15);
            break;
        case Biome::Village:
            put(Prop::Shed,5.25f,-2.65f,.05f,16);
            put(seed&4u?Prop::HayBale:Prop::Crates,3.55f,-4.1f,0,17);
            if(seed%3u==0)put(Prop::Refuse,2.48f,2.16f,0,21);
            fence(q+f.turn({-3.5f,-3.3f}),f.forward*-1.f,2,mix(seed+18));
            put(Prop::Broadleaf,-3.7f,2.7f,1.2f,19);
            break;
        default:break;
        }
    }
    void districtAnchors() {
        // Equivalent opening space; each outlying stop also gets a working
        // address or a stand instead of depending on a lucky frontage roll.
        for(size_t k=0;k<p.districts.size();++k) for(int parcel=0;parcel<(k<p.info.starts.size()?2:1);++parcel) {
            bool home=k<p.info.starts.size();uint32_t seed=key(int(k),parcel,p.seed+103);
            V2 base=home?p.info.starts[k]:p.districts[k].center;
            V2 advance=home?norm(p.info.nodes[k]-base):polar(2.f*Pi*unit(seed));
            float heading=std::atan2(advance.x,advance.z);
            if(home && parcel==0 && p.biome==Biome::City) {
                Frame court{advance};
                apron(base,court,3.1f,2.85f,Mat::Concrete);
                V2 parking=base+court.turn({4.8f,-3.9f});
                apron(parking,court,2.15f,1.65f,Mat::Asphalt);
            }
            float off=(parcel==0?1.f:-1.f)*(.79f+.65f*unit(seed));
            V2 ideal=base+polar(heading+off)*(parcel==0?10.2f:12.1f);
            Prop anchor=Prop::House;
            switch(p.biome) {
            case Biome::City:anchor=parcel==0?Prop::Shop:(seed&1?Prop::Apartment:Prop::House);break;
            case Biome::Desert:anchor=parcel==0?Prop::House:Prop::Shed;break;
            case Biome::Forest:anchor=seed&1?Prop::Broadleaf:Prop::Pine;break;
            case Biome::Tundra:anchor=parcel==0?Prop::Shed:(seed%4u==0?Prop::Tower:Prop::House);break;
            case Biome::Village:anchor=parcel==0?Prop::House:Prop::Shed;break;
            default:break;
            }
            float best=Far;V2 selected{};
            for(float r=8.0f;r<=21.5f;r+=1.5f) for(int j=0;j<36;++j) {
                V2 v=base+polar(heading+j*(2.f*Pi/36.f))*r;
                if(v.x<.3f || v.z<.3f || v.x>=p.size-.3f || v.z>=p.size-.3f) continue;
                float error=dot(v-ideal,v-ideal);
                if(error>=best || !fits(anchor,v,facing(v,heading))) continue;
                error+=.4f*std::min(20.f,std::abs(cell(v).road-5.6f));
                if(error<best) {best=error;selected=v;}
            }
            if(best==Far) continue;
            float yaw=facing(selected,heading);add(anchor,selected,yaw,seed);surrounds(anchor,selected,yaw,seed);
        }
    }
    void urbanParcels() {
        // Establish a back court *before* its street frontage. Homes can then
        // share mature garden crowns; working blocks instead face a worn
        // driveway with a shop wing, shed or loading yard. Some stay vacant.
        for(const CityCourt& c:p.courts) {
            float hand=(c.seed&2u)?1.f:-1.f;
            V2 along=c.street.right()*hand,in=c.street.forward;
            float yaw=std::atan2(-in.x,-in.z);
            if(c.paved) {
                if(add(Prop::Shop,c.center+in*4.6f,yaw,c.seed)) {
                    // Halls assembled around a shared truck court read as a
                    // single deep premises rather than another detached box.
                    V2 wing=c.center+in*5.65f+along*4.25f;
                    add(Prop::Shop,wing,yaw+hand*.5f*Pi,mix(c.seed+16));
                    apron(c.center+in*2.8f+along*1.35f,c.street,2.75f,1.25f,Mat::Aggregate,true);
                }
                add(Prop::Shed,c.center-along*4.7f,std::atan2(along.x,along.z),mix(c.seed+4));
                if(c.seed&8u) add(Prop::ParkedCar,c.center+along*2.f+in*2.8f,yaw,mix(c.seed+5));
            } else if(c.seed%6u!=0) {
                int crowns=2+int(mix(c.seed+8)%4u);
                for(int j=0;j<crowns;++j) {
                    uint32_t h=mix(c.seed+31+j);float a=j*2.42f+unit(h)*1.4f;
                    V2 tree=c.center+along*(std::cos(a)*(1.7f+2.6f*unit(mix(h+1))))+in*(std::sin(a)*3.4f);
                    add(Prop::Broadleaf,tree,a,h);
                }
            }
        }
        // Coherent runs of attached addresses, detached garden houses and
        // workshops. Break a run for an access gap rather than retrying a
        // progressively tighter row of tiny roofs on the next parallel line.
        for(const Route& s:p.roads) if(s.paint && !s.court) {
            V2 line=s.delta*(1.f/s.length),normal={line.z,-line.x};
            for(int side:{-1,1}) {
                V2 out=normal*float(side);float front=std::atan2(-out.x,-out.z);
                uint32_t face=key(int(s.a.x+s.b.x),int(s.a.z+s.b.z),p.seed+side+149);
                float along=.9f+3.3f*unit(face);
                while(along<s.length-.7f) {
                    V2 foot=s.a+line*along;uint32_t h=key(int(foot.x*2),int(foot.z*2),p.seed+side+207);
                    if(!inhabited(foot)) {along+=4.f;continue;}
                    float district=patch(foot.x*.041f,foot.z*.041f,p.seed+204);
                    float park=p.parkDepth(foot-p.center);
                    bool terrace=s.primary || (district>.52f && park<1.f);
                    float u=unit(h),setback=unit(mix(h+1));
                    if(u<(terrace?.10f:.17f)+.28f*smooth((park+1.f)/16.f)) {
                        along+=3.6f+3.8f*setback;continue;
                    }
                    Prop k=terrace?(u<.65f?Prop::Apartment:Prop::Shop):
                        (u<.71f || park>6.f?Prop::House:district<.40f?Prop::Shop:Prop::Apartment);
                    float yaw=front;
                    if(k==Prop::House && h%5u==0) yaw+=Pi*.5f;
                    V2 half=footprint(k);bool gableEnd=yaw!=front;
                    float depth=gableEnd?half.x:half.z,width=gableEnd?half.z:half.x;
                    float garden=terrace?.43f+.62f*setback:.95f+2.8f*setback;
                    V2 q=foot+out*(s.width+depth+garden);
                    bool placed=add(k,q,yaw,h);
                    if(placed && (h%4u==0 || (terrace && k==Prop::Shop && h%4u==1))) {
                        // An offset rear wing makes L-shaped roof groups and
                        // gives the shared yard an inward-facing elevation.
                        V2 wing=q+out*(depth+1.70f)+line*((h&16u)?1.45f:-1.45f);
                        add(Prop::Shed,wing,front+Pi*.5f,mix(h+9));
                    }
                    along+=placed?2*width+(terrace?.25f+.72f*setback:1.f+2.2f*setback):1.45f;
                }
            }
        }
        for(const Route& s:p.roads) if(s.paint && !s.court) {
            V2 line=s.delta*(1.f/s.length),normal={line.z,-line.x};
            for(int side:{-1,1}) for(float a=2.4f;a<s.length;a+=5.75f) {
                V2 foot=s.a+line*a,out=normal*float(side);float yaw=std::atan2(line.x,line.z);
                if(!inhabited(foot)) continue;
                uint32_t h=key(int(foot.x*2),int(foot.z*2),p.seed+side+79);
                // Denser commercial blocks have an actual parking lane;
                // grassy outer streets don't grow a car at every lamp.
                V2 bay=foot+out*(s.width+1.47f);
                Prop car=!s.primary && h%23u==0?Prop::Wreck:Prop::ParkedCar;
                float parked=yaw+(side<0?Pi:0.f);
                // The ajar door opens away from traffic. Allow walkers past
                // the near side instead of occupying the painted lane.
                if((h%4u==0 || (s.primary && h%4u<3)) && fits(car,bay,parked)) {
                    apron(bay,Frame{line},.71f,1.35f,s.primary?Mat::Asphalt:Mat::Aggregate);
                    stamp(car,bay,parked,h);
                }
                if((h%7u)==0 || (s.primary && (h&1u))) add(Prop::StreetLamp,foot+line*1.9f+out*(s.width+.58f),yaw+side*Pi*.5f,h);
                if(h%8u==1) add(h&16u?Prop::Refuse:Prop::UtilityBox,foot+out*(s.width+1.5f),yaw,h);
            }
        }
    }
    void frontages() {
        if(p.biome==Biome::City) {urbanParcels();return;}
        if(p.biome==Biome::Forest) return;
        for(const Route& s:p.roads) if(s.paint) {
            V2 forward=s.delta*(1.f/s.length),right={forward.z,-forward.x};
            float step=p.biome==Biome::Tundra?8.f:5.4f;
            for(int side:{-1,1}) {
                for(float local=mod((side<0?step*.33f:step*.71f)-s.station,step);local<s.length;local+=step) {
                    V2 foot=s.a+forward*local;uint32_t h=key(int(foot.x*2),int(foot.z*2),p.seed+uint32_t(29+side));
                    if(!inhabited(foot)) continue;
                    float u=unit(h),district=patch(foot.x*.039f,foot.z*.039f,p.seed+73);
                    Prop k;float chance;
                    if(p.biome==Biome::Tundra) {k=u<.07f?Prop::Tower:u<.57f?Prop::House:Prop::Shed;chance=smooth((district-.36f)*3.6f)*.85f;}
                    else {k=u<.70f?Prop::House:Prop::Shed;chance=.06f+.88f*smooth((district-(p.biome==Biome::Village?.30f:.45f))*3.5f);}
                    if(unit(mix(h+1))>=chance) continue;
                    V2 verge=right*float(side);float yaw=std::atan2(-verge.x,-verge.z);
                    V2 lot=foot+verge*(s.width+footprint(k).z+1.2f+unit(mix(h+2))*1.45f);
                    if(add(k,lot,yaw,h)) {
                        surrounds(k,lot,yaw,h);
                        if(district>.58f && u>.53f && p.biome!=Biome::Tundra) {
                            V2 yard=lot+verge*4.75f+forward*1.8f;
                            add(Prop::Shed,yard,yaw+Pi*.5f,mix(h+16));
                            if(p.biome==Biome::Village) add(Prop::Broadleaf,yard+forward*3.15f,yaw,mix(h+17));
                        }
                    }
                }
            }
        }
    }
    void transit() {
        if(p.biome==Biome::Forest) {
            // Freight was put down beside the turn, not across the timber spur.
            for(size_t j=0;j<p.landings.size();++j) {
                const Landing& l=p.landings[j];uint32_t h=mix(p.seed+241+uint32_t(j));
                float yaw=std::atan2(l.axis.forward.x,l.axis.forward.z),hand=h&1u?1.f:-1.f;
                V2 side=l.axis.right()*hand;
                for(float offset:{1.55f,-1.55f,3.15f,-3.15f}) {
                    V2 at=l.center+side*(l.width+1.12f)+l.axis.forward*offset;
                    if(!add(Prop::Crates,at,yaw,h))continue;
                    if(h%3u!=0)add(Prop::Wreck,at+side*1.8f+l.axis.forward*.95f,yaw+.31f,mix(h));
                    break;
                }
            }
            return;
        }
        // Pick a real public shoulder close to each district, not a fixed
        // prop at the same reflection of every HQ. All road candidates also
        // pass the normal lot, lane, porch, grade and shore checks.
        std::vector<V2> stops;
        auto choose=[&](V2 desired,uint32_t seed,float reach) {
            float best=reach*reach,roadWidth=0;V2 at{},face{};bool found=false;
            for(const Route& road:p.roads) if(road.paint && !road.court) {
                V2 along=road.delta*(1.f/road.length),right={along.z,-along.x};
                float start=mod(1.75f-road.station,3.5f);
                float near=dot(desired-road.a,along),range=reach+road.width+1.32f;
                if(std::abs(dot(desired-road.a,right))>range || near+range<0 || near-range>road.length) continue;
                start+=3.5f*std::max(0.f,std::ceil((near-range-start)/3.5f));
                for(float a=start;a<std::min(near+range,road.length);a+=3.5f)for(int s:{-1,1}) {
                    V2 out=right*float(s),point=road.a+along*a+out*(road.width+1.32f);
                    float score=dot(point-desired,point-desired)+(road.primary?0.f:5.f);
                    if(score>=best)continue;
                    bool separated=true;
                    for(V2 other:stops)if(dot(point-other,point-other)<25.f*25.f){separated=false;break;}
                    if(!separated || !fits(Prop::BusStop,point,std::atan2(-out.x,-out.z)))continue;
                    best=score;at=point;face=out*-1.f;roadWidth=road.width;found=true;
                }
            }
            if(!found)return;
            float yaw=std::atan2(face.x,face.z);Frame f{face};stops.push_back(at);
            // Keep a strip from the bench to the curb free of later shrubs.
            apron(at+face*.49f,f,1.22f,.85f,p.biome==Biome::City?Mat::Concrete:Mat::Aggregate,true);
            stamp(Prop::BusStop,at,yaw,seed);
            float hand=seed&1u?1.f:-1.f;
            // Keep the bin and its sacks beyond the full shelter (including
            // its flag) and out of the boarding strip. Some stops only have
            // room for a bin at the back of the shelter.
            for(V2 pocket:{V2{hand*2.82f,-.23f},V2{-hand*2.82f,-.23f},V2{hand*1.15f,-1.58f},V2{-hand*1.15f,-1.58f}})
                if(add(Prop::Refuse,at+f.turn(pocket),yaw,mix(seed+1)))break;
            // A short pull-off can sit on either side of the street. If a
            // service gate or steep bank takes both bays, leave it empty.
            bool parked=false;
            for(float setback:{-.58f,-1.28f,2.f*roadWidth+3.04f}) {
                for(float run:{3.90f,-3.90f,5.65f,-5.65f}) {
                    V2 bay=at+f.turn({hand*run,setback});
                    if(add(Prop::ParkedCar,bay,yaw+(setback<0?1.f:-1.f)*Pi*.5f,mix(seed+2))) {parked=true;break;}
                }
                if(parked)break;
            }
            loose.push_back({at+f.turn({-.74f,.89f}),mix(seed+3)});
            loose.push_back({at+f.turn({1.58f,.83f}),mix(seed+4)});
        };
        for(size_t j=0;j<p.info.starts.size();++j) {
            uint32_t h=mix(p.seed+216+uint32_t(j));
            Frame f{norm(p.info.nodes[j]-p.info.starts[j])};
            choose(p.info.starts[j]+f.turn({h&1u?5.f:-5.f,9.f}),h,27.f);
        }
        if(p.biome==Biome::City || p.biome==Biome::Village) {
            for(size_t j=p.info.starts.size();j<p.districts.size();++j) {
                uint32_t h=key(int(j),0,p.seed+218);choose(p.districts[j].center,h,16.f);
            }
        }
    }
    void fieldEdges() {
        // Follow actual parcel headlands. Gates interrupt the fence at paths;
        // alternating hedges and post rails make long boundaries legible above.
        float half=p.size*.5f;
        int strips=int(std::ceil((half*1.29f+8.f)/FarmStrip));
        for(int strip=-strips;strip<=strips;++strip) for(int ix=0;ix*13.6f<p.size;++ix) {
            float x=ix*13.6f-half;
            float phase=x*.050f+p.ornament;
            float z=headland(p,strip)+.55f+.29f*x-2.2f*std::sin(phase);
            V2 q=p.center+V2{x,z};V2 d=norm(V2{1,.29f-.11f*std::cos(phase)});
            if(q.x<0 || q.z<0 || q.x>=p.size || q.z>=p.size) continue;
            if(!inhabited(q)) {
                // Regional shelter belts follow selected headlands for several
                // adjacent fields. Many field edges are merely grassy strips.
                float belt=patch(x*.010f,strip*.46f,p.seed+238);
                if(belt<.60f || key(strip,int(std::floor(x/72.f)),p.seed+239)%5u==0) continue;
            }
            uint32_t h=key(int(x),strip,p.seed+63);
            float belt=patch((x+.28f*strip)*.023f,strip*.81f,p.seed+177);
            if(belt>.51f) {
                for(int j=0;j<5;++j) {
                    uint32_t h2=mix(h+j);
                    V2 at=q+d*(j*2.75f)+V2{-d.z,d.x}*(.86f*(unit(h2)-.5f));
                    bool tall=h2%5u==0 || (belt>.69f && j==1);
                    add(tall?Prop::Broadleaf:Prop::Hedge,at,tall?unit(h2)*Pi:std::atan2(-d.z,d.x),h2);
                }
            } else if(belt>.32f && h%4u!=0) fence(q,d,2+int(h&1u),h);
            // A hay roll belongs to a harvested field, not a ploughed parcel.
            if(h%5u==2 && plotAt(p,q-p.center+V2{-d.z,d.x}*3.2f,Far).coat==Mat::Sand) {
                V2 bale=q+V2{-d.z,d.x}*3.2f;
                add(Prop::HayBale,bale,.25f,h);add(Prop::HayBale,bale+d*2.65f,.25f,mix(h+1));
            }
        }
    }
    void openLand() {
        constexpr float spacing[]={3.0f,3.7f,3.45f,9.8f,7.4f};float step=spacing[int(p.biome)];
        for(int i=0;i<int(p.districts.size());++i) {
          const auto& d=p.districts[i];
          int x0=std::max(0,int((d.center.x-d.radius)/step)),z0=std::max(0,int((d.center.z-d.radius)/step));
          int x1=int((d.center.x+d.radius)/step),z1=int((d.center.z+d.radius)/step);
          for(int z=z0;z<=z1;++z) for(int x=x0;x<=x1;++x) {
            uint32_t h=key(x,z,p.seed+90);float u=unit(h),yaw=unit(mix(h+6))*2.f*Pi;
            V2 q={(x+.08f+.84f*unit(mix(h+1)))*step,(z+.08f+.84f*unit(mix(h+2)))*step};
            if(!inhabited(q) || cell(q).district!=i) continue;
            const Cell& c=cell(q);Frame f{polar(yaw)};
            auto group=[&](Prop k,float dx,float dz,int salt) {
                return add(k,q+f.turn({dx,dz}),yaw+unit(mix(h+salt)),mix(h+salt));};
            switch(p.biome) {
            case Biome::City: {
                // A coarse mosaic opens meadows beyond the winding lane and
                // brings pockets of canopy back inside the developed blocks.
                float grove=patch(q.x*.057f,q.z*.057f,p.seed+205);
                float fringe=smooth((p.parkDepth(q-p.center)+8.f)/24.f);
                if(u<sat((grove-.28f)*1.6f+.26f*fringe)) {
                    group(Prop::Broadleaf,0,0,5);
                    if(u>.86f) group(Prop::Hedge,2.25f,1.15f,6);
                }
                break;
            }
            case Biome::Forest: {
                float stand=patch(.039f*q.x+.016f*q.z,.041f*q.z-.009f*q.x,p.seed+81);
                if(c.water<2.7f) {group(Prop::Scrub,1.75f,.4f,7);group(Prop::Broadleaf,-1.25f,1.75f,8);}
                else if(c.landing<3.7f) {
                    if(u>.24f) group(Prop::Stump,0,0,13);
                    if(u<.64f) group(Prop::Heath,.9f,-1.2f,14);
                } else if(stand>.22f) {
                    Prop k=stand+.21f*(u-.5f)>.53f?Prop::Pine:Prop::Broadleaf;
                    group(k,0,0,9);
                    if(u<.83f) group(k,1.85f+1.3f*u,-1.9f,10);
                    if(stand>.47f && u>.22f) group(k,-2.4f,1.7f+.8f*u,11);
                    if(u<.70f) group(u<.33f?Prop::Heath:Prop::Scrub,.5f,2.3f,12);
                } else if(u>.46f) {group(Prop::Stump,0,0,13);group(Prop::Scrub,1.6f,-1.2f,14);}
                break;
            }
            case Biome::Desert:
                if(c.water<5.8f || u<(c.earth==Mat::Sand?.08f:.32f)) {
                    group(Prop::Saltbush,0,0,15);
                    group(c.water<4.1f?Prop::Saltbush:Prop::Cactus,1.75f,.78f,16);
                    if(c.water<3.2f) group(c.grain>.79f && u>.58f?Prop::Broadleaf:Prop::Scrub,-1.6f,-1.35f,17);
                } else if(u>.93f && c.grain>.53f) {group(Prop::Boulder,0,0,18);group(Prop::Boulder,2.15f,-1.9f,19);}
                break;
            case Biome::Tundra:
                if(c.earth==Mat::Grass) {group(Prop::Heath,0,0,20);if(u>.77f && c.water<5.f) group(Prop::Pine,2.2f,1.45f,21);}
                else if(c.earth==Mat::Rock && c.grain>.58f) {group(Prop::Boulder,0,0,22);if(u>.69f) group(Prop::Boulder,-1.8f,1.3f,23);}
                break;
            case Biome::Village:
                if(c.water<3.4f || (c.plot.pasture && c.plot.margin<3.f && u>.37f)) {
                    group(Prop::Broadleaf,0,0,24);
                    if(c.water<3.4f) group(Prop::Scrub,2.45f,.95f,25);
                }
                break;
            default:break;
            }
          }
        }
    }
    void spaceport() {
        // Pour the apron into the editable strata; pale rims, corner ticks
        // and the carrier guide strips are inlaid material, not overlay meshes.
        V2 works=p.info.satelliteWorks,pad=p.info.launchPad;
        groundRect((works+pad)*.5f,p.freight,6.05f,FreightSpan*.5f+5.6f,[&](int x,int z,V2 at,V2) {
            V2 q=p.yardLocal(at);auto e=yardEdges(q);
            if(e.edge()>0.f) return;
            float u=std::abs(q.x);
            Mat m=Mat::Asphalt;
            if(e.works<=0.f) {
                m=Mat::Concrete;
            } else if(e.pad<=0.f) {
                float v=std::abs(q.z-FreightSpan);
                if((e.pad>-.48f && e.pad<-.22f && (u>2.25f || q.z>FreightSpan)) ||
                   (std::max(u,v)<3.20f && std::max(u,v)>2.96f && std::min(u,v)>1.85f)) m=Mat::Concrete;
            } else if(u>1.88f && u<2.12f) m=Mat::Concrete;
            world.terrainColumn(x,z,3.f,m);
            world.landSkin[x+z*world.size*BrickEdge]|=LandTrafficBit;
        });
        float yaw=std::atan2(p.freight.forward.x,p.freight.forward.z);
        world.prop(Prop::PayloadHall,works+p.freight.right()*3.3f,yaw,mix(p.seed+188));
        world.prop(Prop::LaunchTower,pad+p.freight.right()*2.75f,yaw,mix(p.seed+189));
    }
#include "regional_canopy.inl"
    std::vector<std::pair<V2,uint32_t>> populate() {
        districtAnchors();transit();frontages();
        if(p.biome==Biome::Village) fieldEdges();
        openLand();
        regionalCanopy();
        spaceport();
        return std::move(loose);
    }
};
void newspapers(World& world,const Plan& p,const std::vector<Cell>& cells,const std::vector<std::pair<V2,uint32_t>>& loose) {
    for(const auto& candidate:loose) {
        V2 q=candidate.first;
        if(q.x<.25f || q.z<.25f || q.x>p.size-.25f || q.z>p.size-.25f)continue;
        const Cell& c=cells[int(q.x)+int(q.z)*p.size];if(c.pad<.35f || c.sector<.2f)continue;
        Mat coat=skinMaterial(world.landSkin[int(q.x*8)+int(q.z*8)*p.size*8]);
        if(!wetGround(coat) && world.height(q)==world.ground(q))world.addPaper(q,candidate.second);
    }
}
// Thin bound paint stays separate from the editable subgrade. Only actual
// public-grid intersections get stop bars/zebras; a bend, private driveway or
// objective easement is never interpreted as a road junction.
void makeRoadPaint(const Plan& p,World& w) {
    w.roadMarks.clear();
    if(p.biome!=Biome::City) return;
    auto asphalt=[&](V2 point) {
        if(point.x<.12f || point.z<.12f || point.x>w.size-.12f || point.z>w.size-.12f) return false;
        if(yardEdges(p.yardLocal(point)).edge()<=0.f) return false;
        return w.get(int(point.x*8),int(w.ground(point)*8)-1,int(point.z*8))==Mat::Asphalt;
    };
    auto stripe=[&](V2 at,V2 along,float halfWidth,float halfLength,float ochre,float age) {
        if(halfLength<.075f || !asphalt(at) || !asphalt(at+along*halfLength) || !asphalt(at-along*halfLength)) return;
        w.roadMarks.push_back({at,along,{halfWidth,halfLength},ochre,age});
    };
    struct Arm {size_t index;bool head;V2 away;};
    std::vector<V2> trim(p.roads.size(),V2{.12f,.12f});
    // Only identical surveyed endpoints form a junction. Index both ends
    // once; a central street crossing does not visit distant service lanes.
    struct End {V2 at;size_t road;bool head;};
    std::vector<End> ends;ends.reserve(2*p.roads.size());
    for(size_t i=0;i<p.roads.size();++i) if(p.roads[i].paint && !p.roads[i].court) {
        ends.push_back({p.roads[i].a,i,true});ends.push_back({p.roads[i].b,i,false});
    }
    auto before=[](V2 a,V2 b){return a.x<b.x || (a.x==b.x && a.z<b.z);};
    std::sort(ends.begin(),ends.end(),[&](const End& a,const End& b){return before(a.at,b.at);});
    for(V2 j:p.publicJunctions) {
        std::array<Arm,4> arms{};int count=0;float widest=0;bool districtStreet=false;
        auto it=std::lower_bound(ends.begin(),ends.end(),j,[&](const End& e,V2 v){return before(e.at,v);});
        for(;it!=ends.end() && it->at.x==j.x && it->at.z==j.z;++it) {
            const auto& s=p.roads[it->road];
            if(count<4) arms[count++]={it->road,it->head,s.delta*((it->head?1.f:-1.f)/s.length)};
            widest=std::max(widest,s.width);districtStreet|=s.primary||s.park;
        }
        if(count<3 || !districtStreet) continue;
        uint32_t h=key(int(j.x*2),int(j.z*2),p.seed+173);
        bool crossing=(h%4u==1 || len(j-p.center)<p.size*.20f);
        for(int k=0;k<count;++k) {
            const auto& a=arms[k];const auto& s=p.roads[a.index];
            V2 normal={a.away.z,-a.away.x};bool zebra=crossing && (s.primary || s.park);
            float mouth=widest+.42f, setback=mouth+(zebra?1.35f:.67f);
            (a.head?trim[a.index].x:trim[a.index].z)=setback+.40f;
            if(s.length<setback+.6f) continue;
            float age=.30f+.31f*unit(mix(h+k));
            if(zebra) {
                float reach=s.width-.30f;
                int pairs=std::max(1,int(reach/.45f));
                for(int n=-pairs;n<=pairs;++n)
                    stripe(j+a.away*(mouth+.44f)+normal*(n*reach/(pairs+.22f)),a.away,.115f,.38f,0,age);
            }
            if(zebra || (!s.primary && (h&3u)!=3u)) {
                V2 incoming=j+a.away*setback-normal*(s.width*.48f);
                stripe(incoming,normal,.068f,s.width*.39f,0,age);
            }
        }
    }
    for(size_t i=0;i<p.roads.size();++i) {
        const auto& s=p.roads[i];if(!s.paint || (!s.primary && !s.park)) continue;
        V2 dir=s.delta*(1.f/s.length),n={dir.z,-dir.x};
        float lo=trim[i].x,hi=s.length-trim[i].z;
        bool divided=s.width>1.6f;float period=divided?5.4f:4.05f;
        float phase=mod(dot(s.a,dir),period);
        for(float start=-phase;start<hi;start+=period) {
            float a=std::max(lo,start),b=std::min(hi,start+(divided?4.85f:1.62f));
            if(b-a<.30f) continue;
            V2 at=s.a+dir*((a+b)*.5f);float len=(b-a)*.5f;
            float age=.35f+.37f*unit(key(int(at.x),int(at.z),p.seed+174));
            if(divided) {stripe(at+n*.105f,dir,.041f,len,1,age);stripe(at-n*.105f,dir,.041f,len,1,age+.04f);}
            else stripe(at,dir,.045f,len,s.park?1.f:0.f,age);
        }
        if((s.park || divided) && s.length>15.f && i%3u==1 && hi-lo>6.f)
            stripe(s.a+dir*(lo+1.55f)+n*(s.width-.32f),dir,.052f,1.40f,1,.67f);
    }
    for(size_t i=0;i<p.info.starts.size();++i) {
        Frame court{norm(p.info.nodes[i]-p.info.starts[i])};V2 parking=p.info.starts[i]+court.turn({4.8f,-3.9f});
        for(int stall=-1;stall<=1;++stall) stripe(parking+court.right()*(1.4f*stall),court.forward,.041f,1.46f,0,.48f);
    }
}
void buildField(World& world,const Plan& p) {
    std::vector<RoadRef> refs;auto cells=reserveGround(p,refs);
    std::vector<Tile> tiles(size_t(p.size)*p.size);
    for(int z=0;z<p.size;++z) for(int x=0;x<p.size;++x) {
        int i=x+z*p.size;V2 at={x+.5f,z+.5f};Cell& c=cells[i];
        float h=terrain(p,c,at);
        // Only the substrate determines the profile of a coarse tile. Crops,
        // travel wear and road construction are applied at their own pitch.
        tiles[i]={h,c.earth};
    }
    world.reset(p.size); world.fillTerrain(tiles);
    paintGround(world,p,cells,refs,tiles);
    auto loose=SetDresser{p,cells,refs,world}.populate();
    if(p.biome==Biome::Tundra) {
        for(size_t i=0;i<tiles.size();++i) {
            auto& s=world.surface[i];
            const Cell& c=cells[i];
            // Measure the actual finish after drives and aprons are stamped.
            // A vacant expansion reservation is neither plowed nor paved. At
            // the edge of a rock lens or a narrow scraped driveway, the live
            // weather solver starts with a partial tile of settled snow.
            int x=int(i%p.size)*8,z=int(i/p.size)*8;
            auto depositAt=[&](Mat m) {
                float deposit=m==Mat::Water?0.f:m==Mat::Ice?.045f+.105f*c.grain:
                    m==Mat::Rock?.06f+.28f*c.grain:m==Mat::Asphalt || m==Mat::Concrete?.10f+.10f*c.grain:
                    m==Mat::Aggregate?.14f+.15f*c.grain:m==Mat::Grass?.50f+.36f*c.grain:.44f+.36f*c.grain;
                if(m==Mat::Soil && c.roadId>=0 && c.road<.30f)
                    deposit*=1.f-.43f*smooth((.30f-c.road)/.65f);
                return deposit;
            };
            if(c.districtEdge>10 && c.shoreBand>=4.7f && c.roadHead<0 && c.pad>=7) {
                s.snow=depositAt(c.earth);
            } else {
                float settled=0;
                for(int dz=1;dz<8;dz+=2) for(int dx=1;dx<8;dx+=2)
                    settled+=depositAt(skinMaterial(world.landSkin[(x+dx)+(z+dz)*p.size*8]));
                s.snow=settled/16.f;
            }
            s.heat=-8.f;
        }
        ++world.surfaceVersion;
    }
    makeRoadPaint(p,world);
    newspapers(world,p,cells,loose);
}
} // namespace

MapInfo describeMap(const Config& cfg,int& size) {
    Plan p=plan(cfg,false);size=p.size;return std::move(p.info);
}
MapInfo generate(World& world,const Config& cfg) {
    Plan p=plan(cfg,true);
    // Drop the temporary land-use atlas, route references and coarse tiles
    // before freezing the new theater's full-resolution observation.
    buildField(world,p);
    world.freezeSurvey();
    return std::move(p.info);
}
} // namespace vf
