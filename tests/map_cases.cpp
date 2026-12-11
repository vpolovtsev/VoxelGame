#include "../src/world.hpp"
#include <chrono>
#include <limits>
#include <ostream>
#include <queue>

namespace vf {
namespace {
float distance2(V2 a,V2 b) { V2 d=a-b; return dot(d,d); }
bool close(V2 a,V2 b) { return distance2(a,b)<.001f*.001f; }
bool samePoints(const std::vector<V2>& a,const std::vector<V2>& b) {
    if(a.size()!=b.size()) return false;
    for(size_t i=0;i<a.size();++i) if(a[i].x!=b[i].x || a[i].z!=b[i].z) return false;
    return true;
}
bool sameMap(const MapInfo& a,const MapInfo& b) {
    return a.title==b.title && samePoints(a.starts,b.starts) && samePoints(a.nodes,b.nodes) &&
           close(a.launchPad,b.launchPad) && close(a.satelliteWorks,b.satelliteWorks);
}
struct Case {
    const Config& cfg; std::ostream& out;
    bool fail(const char* detail) const {
        out<<"map "<<label(cfg.biome)<<' '<<(cfg.mode==Mode::Teams?"teams":"FFA")
           <<' '<<2*cfg.side<<" players, seed "<<cfg.seed<<": "<<detail<<'\n';
        return false;
    }
};
bool inside(V2 v,int size,float margin) {
    return v.x>=margin && v.z>=margin && v.x<=size-margin && v.z<=size-margin;
}
bool contains(const std::vector<V2>& points,V2 v) {
    for(V2 p:points) if(close(p,v)) return true;
    return false;
}
V2 nearest(const std::vector<V2>& points,V2 v) {
    float best=std::numeric_limits<float>::max(); V2 result{};
    for(V2 p:points) { float d=distance2(p,v); if(d<best) {best=d;result=p;} }
    return result;
}
bool descriptor(Case test,int& size,MapInfo& map) {
    const Config& cfg=test.cfg; int players=cfg.side*2, checkSize;
    map=describeMap(cfg,size);
    constexpr int priorEdges[]={160,184,208,232,256};
    if(size!=5*priorEdges[cfg.side-1]) return test.fail("each horizontal edge must be five times its previous extent");
    if(map.title.empty() || int(map.starts.size())!=players || map.nodes.size()<=map.starts.size())
        return test.fail("missing battlefield identity, slots or contested sectors");
    if(!sameMap(map,describeMap(cfg,checkSize)) || size!=checkSize) return test.fail("same seed changed the preview");
    Config altered=cfg; altered.seed^=0x3ed193ebu;
    if(sameMap(map,describeMap(altered,checkSize))) return test.fail("seed did not change the layout");
    altered=cfg; altered.faction=Faction::China; altered.climate=Climate::Rain;
    if(!sameMap(map,describeMap(altered,checkSize))) return test.fail("faction or climate shuffled player slots");
    V2 center={size*.5f,size*.5f};
    if(!close(map.launchPad,center) || !contains(map.nodes,map.launchPad)) return test.fail("pad is not the central capture point");
    float freight=len(map.satelliteWorks-map.launchPad);
    if(freight<14 || freight>22 || !inside(map.satelliteWorks,size,8)) return test.fail("no distinct central works apron");
    float angle=cfg.mode==Mode::Teams?Pi:2*Pi/players;
    auto turn=[&](V2 p) { p=p-center; return center+V2{p.x*std::cos(angle)+p.z*std::sin(angle),p.z*std::cos(angle)-p.x*std::sin(angle)}; };
    float opening=len(map.starts.front()-nearest(map.nodes,map.starts.front()));
    for(int i=0;i<players;++i) {
        V2 s=map.starts[i], home=nearest(map.nodes,s);
        if(!inside(s,size,14.f)) return test.fail("HQ pad clips the map boundary");
        if(len(s-center)<.45f*size) return test.fail("HQ deployment does not use the outer theater");
        if(len(s-map.satelliteWorks)<24.f) return test.fail("fabrication works occupies a deployment district");
        if(!close(home,map.nodes[i])) return test.fail("assigned home sector is not the local capture");
        V2 axis=norm(s-center),normal={axis.z,-axis.x};float depth=len(s-center);
        bool staging=false;
        for(V2 v:map.nodes) {
            float d=dot(v-center,axis);
            if(d>depth*.26f && d<depth*.75f && std::abs(dot(v-center,normal))<depth*.44f) staging=true;
        }
        if(!staging) return test.fail("no intermediate economic objective between home and the port");
        if(std::abs(len(s-home)-opening)>.05f || opening<9.f || opening>17.f)
            return test.fail("unequal or unusable opening sector distance");
        if(!contains(map.starts,turn(s))) return test.fail("a start has no balanced counterpart");
        if(cfg.mode==Mode::Teams && i<cfg.side) {
            bool enemy=false;
            for(int j=cfg.side;j<players;++j) enemy|=close(turn(s),map.starts[j]);
            if(!enemy) return test.fail("opposing team does not mirror the allied line");
        }
        for(int j=0;j<i;++j) if(len(s-map.starts[j])<22.f) return test.fail("base build areas overlap");
    }
    for(size_t i=0;i<map.nodes.size();++i) {
        V2 v=map.nodes[i];
        if(!inside(v,size,5.f) || !contains(map.nodes,turn(v))) return test.fail("off-map or asymmetric objective");
        if(len(v-map.satelliteWorks)<9.f) return test.fail("works overlaps another capture district");
        for(size_t j=0;j<i;++j) if(distance2(v,map.nodes[j])<9.6f*9.6f) return test.fail("capture disks overlap");
    }
    V2 low=center,high=center;
    for(V2 v:map.nodes) {
        low.x=std::min(low.x,v.x);low.z=std::min(low.z,v.z);
        high.x=std::max(high.x,v.x);high.z=std::max(high.z,v.z);
    }
    if(high.x-low.x<.70f*size || high.z-low.z<.70f*size)
        return test.fail("control points do not contest the expanded width and depth");
    return true;
}
// Traverse the produced voxel terrain, not the planner's roads. Sample the shared
// edge as well as the tile centre so a narrow wall cannot disappear between samples.
bool connected(Case test,const World& w,const MapInfo& m,const std::array<V2,4>& outposts) {
    const int n=w.size; V2 center={n*.5f,n*.5f};
    auto index=[n](V2 v){return int(v.x)+int(v.z)*n;};
    auto point=[n](int j){return V2{j%n+.5f,j/n+.5f};};
    // Trace each requested journey; don't exhaustively flood 1.6 million
    // irrelevant squares before asking about a single station. Cache real
    // vehicle-footprint and shared-edge probes across all journeys.
    struct Visit {int trip=0,distance=0;};
    struct Step {
        int index,g,f;
        bool operator<(const Step& other) const {return f!=other.f?f>other.f:g<other.g;}
    };
    int root=index(center),trip=0;
    std::vector<Visit> visits(size_t(n)*n);
    std::vector<uint8_t> access(visits.size()),edges(visits.size());
    auto open=[&](int i) {
        if(!access[i]) access[i]=w.passable(point(i),true)?1:2;
        return access[i]==1;
    };
    auto distance=[&](V2 start) {
        ++trip;int first=index(start);
        if(!open(first) || !open(root)) return -1;
        auto remaining=[&](int v){return std::abs(v%n-root%n)+std::abs(v/n-root/n);};
        std::priority_queue<Step> queue;
        visits[first]={trip,0};queue.push({first,0,remaining(first)});
        while(!queue.empty()) {
            Step step=queue.top();queue.pop();int j=step.index;
            if(step.g!=visits[j].distance) continue;
            if(j==root) return step.g;
            int x=j%n,z=j/n;
            for(int dir=0;dir<4;++dir) {
                int nx=x+(dir==0)-(dir==1),nz=z+(dir==2)-(dir==3);
                if(nx<0 || nz<0 || nx>=n || nz>=n) continue;
                int nb=nx+n*nz,g=step.g+1;
                if((visits[nb].trip==trip && visits[nb].distance<=g) || !open(nb)) continue;
                uint8_t& edge=edges[std::min(j,nb)];int bit=1<<(dir/2);
                if(!(edge&bit)) {edge|=bit;if(w.passable((point(j)+point(nb))*.5f,true)) edge|=bit<<2;}
                if(!(edge&(bit<<2))) continue;
                visits[nb]={trip,g};queue.push({nb,g,g+remaining(nb)});
            }
        }
        return -1;
    };
    for(V2 s:m.starts) {
        int d=distance(s);
        if(d<0 || d>len(s-center)*2.f+5.f) return test.fail("no practical tracked route from HQ to the front");
    }
    for(V2 node:m.nodes) if(distance(node)<0) return test.fail("an objective is isolated by terrain or props");
    for(V2 road:outposts) if(distance(road)<0) {
        test.out<<"  Disconnected district access XZ "<<road.x<<", "<<road.z<<'\n';
        return test.fail("an occupied outer district is cut off from the freight network");
    }
    if(distance(m.satelliteWorks)<0) return test.fail("fabrication gate is isolated from the capture network");
    return true;
}

bool portCase(Case test,World& w,const MapInfo& m) {
    V2 route=m.launchPad-m.satelliteWorks,f=norm(route),right={f.z,-f.x};
    float run=len(route),yaw=std::atan2(f.x,f.z),grade=w.ground(m.launchPad);
    auto open=[&](V2 p) {
        Mat coat=w.get(int(p.x*BrickEdge),int(w.ground(p)*BrickEdge)-1,int(p.z*BrickEdge));
        return w.passable(p,true) && w.ground(p)==grade && w.height(p)==grade &&
               (coat==Mat::Asphalt || coat==Mat::Concrete);
    };
    if(!open(m.launchPad-f*4.8f)) return test.fail("rollout transfer point is obstructed");
    int steps=int(std::ceil(run/Pitch));
    for(int j=0;j<=steps;++j) {
        V2 p=m.satelliteWorks+route*(float(j)/steps);
        for(float offset:{-.38f,0.f,.38f}) if(!open(p+right*offset))
            return test.fail("freight cannot traverse the graded apron-to-pad centerline");
    }
    for(V2 site:{m.launchPad,m.satelliteWorks}) {
        if(!w.canPlace(Build::Barracks,site-right*2.9f,yaw)) return test.fail("no usable open apron beside port building");
        // Locate real fabric rather than assuming a solid roof over an open
        // tower. It must disappear on contact without changing the neutral survey.
        V2 center=site+right*(close(site,m.launchPad)?2.75f:3.3f);
        V2 sample=center;float peak=grade;
        for(int j=-8;j<=8;++j) for(int i=-8;i<=8;++i) {
            V2 p=center+right*(i*Pitch)+f*(j*Pitch);
            float top=w.height(p);
            if(top>peak) {sample=p;peak=top;}
        }
        Ray ray{{sample.x,peak+1.f,sample.z},{0,-1,0}};
        Hit hit=w.cast(ray,4.f);
        if(peak<=grade+.75f || !hit.hit) return test.fail("no physical hall or tower beside its handling gate");
        w.impact(hit.cellCenter,ray.dir,1.25f,Blow::Kinetic,93017);
        Hit survey=w.castSurvey(ray,4.f);
        if(w.height(sample)>=peak || !survey.hit || std::abs(survey.point.y-peak)>Pitch*.5f)
            return test.fail("port building does not retain an editable live shell and independent survey");
    }
    V2 mid=(m.satelliteWorks+m.launchPad)*.5f;
    w.impact({mid.x,grade-.5f*Pitch,mid.z},{0,-1,0},1.5f,Blow::Blast,93018);
    if(w.ground(mid)>=grade || std::abs(w.surveyedGround(mid)-grade)>Pitch*.5f)
        return test.fail("carrier pavement did not excavate independently of the survey");
    return true;
}

// Follow the occupied top layer, not the route graph: the parish through road
// should remain one connected surface through a junction, ford or field edge.
// A painted axis ending at a tile seam would still pass the mobility flood.
bool throughRoad(const World& w) {
    const int n=w.size*2;
    std::vector<uint8_t> seen(size_t(n)*n);
    std::vector<int> queue;
    auto visit=[&](int x,int z) {
        int i=x+z*n;if(seen[i]) return;
        seen[i]=1;
        int vx=4*x+2,vz=4*z+2;
        // Require room for the carriageway through the mouth, not merely a
        // one-column path around a grass median that intrudes on the road.
        for(V2 offset:{V2{0,0},V2{-3,0},V2{3,0},V2{0,-3},V2{0,3}}) {
            int sx=vx+int(offset.x),sz=vz+int(offset.z);
            if(sx<0 || sz<0 || sx>=w.size*BrickEdge || sz>=w.size*BrickEdge) continue;
            V2 at={(sx+.5f)*Pitch,(sz+.5f)*Pitch};
            Mat cap=w.get(sx,int(w.ground(at)*BrickEdge)-1,sz);
            if(cap!=Mat::Asphalt && cap!=Mat::Concrete && cap!=Mat::Aggregate) return;
        }
        queue.push_back(i);
    };
    for(int i=0;i<n;++i) for(int side=0;side<4;++side) {
        int sx=side<2?i:side==2?0:n-1,sz=side>=2?i:side==0?0:n-1;
        queue.clear();visit(sx,sz);
        for(size_t j=0;j<queue.size();++j) {
            int x=queue[j]%n,z=queue[j]/n;
            if((x==0 || x==n-1 || z==0 || z==n-1) &&
               (x-sx)*(x-sx)+(z-sz)*(z-sz)>.75f*n*n) return true;
            if(x) visit(x-1,z);if(x+1<n) visit(x+1,z);
            if(z) visit(x,z-1);if(z+1<n) visit(x,z+1);
        }
    }
    return false;
}

bool voxelCase(Case test) {
    World world;int size;MapInfo preview=describeMap(test.cfg,size);
    auto start=std::chrono::steady_clock::now();MapInfo map=generate(world,test.cfg);
    std::chrono::duration<double> elapsed=std::chrono::steady_clock::now()-start;
    test.out<<"  "<<map.title<<", "<<size<<" x "<<size<<" world units, "<<map.starts.size()
            <<" slots, seed "<<test.cfg.seed<<": generated in "<<elapsed.count()<<" s, "
            <<world.landSkin.size()<<" fine columns, "<<world.bricks.size()*sizeof(Brick)<<" mixed-brick payload bytes\n";
    if(world.size!=size || !sameMap(preview,map)) return test.fail("preview disagrees with generated world");
    if(test.cfg.biome==Biome::City) {
        bool pale=false,ochre=false;
        for(const RoadMark& m:world.roadMarks) {
            if(std::abs(dot(m.along,m.along)-1.f)>.001f || !(m.half.x>0 && m.half.z>0))
                return test.fail("road mark has unstable projection");
            for(V2 v:{m.center,m.center+m.along*m.half.z,m.center-m.along*m.half.z}) {
                if(!inside(v,size,0.f) || world.get(int(v.x*8),int(world.ground(v)*8)-1,int(v.z*8))!=Mat::Asphalt)
                    return test.fail("road paint spills onto an unpaved surface");
            }
            pale|=m.ochre<.5f;ochre|=m.ochre>.5f;
        }
        if(!pale || !ochre) return test.fail("city has no public lane/court paint contrast");
    } else if(!world.roadMarks.empty()) return test.fail("pavement paint on a natural track");
    if(test.cfg.biome==Biome::Village && !throughRoad(world)) return test.fail("parish road surface ends inside the fields");
    for(V2 s:map.starts) {
        if(!world.canPlace(Build::HQ,s,0)) return test.fail("obstructed headquarters lot");
        if(!world.canPlace(Build::Barracks,s+V2{5.6f,0},0)) return test.fail("obstructed east barracks lot");
        if(!world.canPlace(Build::MotorPool,s+V2{-5.8f,0},.28f)) return test.fail("obstructed rotated west motor yard");
        V2 h=nearest(map.nodes,s), d=norm(h-s);
        if(world.cast({{s.x,world.ground(s)+1.2f,s.z},{d.x,0,d.z}},len(h-s)-.2f).hit)
            return test.fail("opening lane is obstructed above ground");
        // Look around the build yard itself: a populated far corner does not
        // make a believable opening district. Read the neutral survey, too.
        bool neighbourhood=false;
        for(int z=std::max(0,int(s.z)-22);z<size && z<=s.z+22 && !neighbourhood;++z)
            for(int x=std::max(0,int(s.x)-22);x<size && x<=s.x+22;++x) {
                V2 at={x+.5f,z+.5f};if(distance2(s,at)>22.f*22.f) continue;
                float top=world.height(at);
                if(top<world.ground(at)+1.f) continue;
                Hit survey=world.castSurvey({{at.x,top+2.f,at.z},{0,-1,0}},3.f);
                if(survey.hit && std::abs(survey.point.y-top)<Pitch) {neighbourhood=true;break;}
            }
        if(!neighbourhood) return test.fail("no surveyed neighbourhood at edge of HQ yard");
    }
    std::array<int,int(Mat::Count)> coat{};
    int canopy=0,brush=0,buildings=0,frozen=0;
    int fineBanks=0;
    std::array<V2,4> outposts{};
    // Same physical central windows as the paired aerial study (three metres
    // per game unit). Theater-wide averages cannot distinguish a real town,
    // forest or farming parish from its freight hall surrounded by grass.
    int halfWindow=test.cfg.biome==Biome::City?73:test.cfg.biome==Biome::Village?208:216;
    struct Cover {int tiles=0,roof=0,crowns=0,arable=0,open=0;};
    std::array<Cover,4> central{};
    float reliefLo=1.e4f,reliefHi=0;
    for(int z=0;z<size;++z) for(int x=0;x<size;++x) {
        V2 p={x+.5f,z+.5f};float h=world.ground(p), top=world.height(p);
        if(h<=0 || top<h) return test.fail("terrain column has no support");
        int vx=int(p.x*BrickEdge), vz=int(p.z*BrickEdge);
        ++coat[int(world.get(vx,int(h*BrickEdge)-1,vz))];
        if(std::abs(p.x-size*.5f)<halfWindow && std::abs(p.z-size*.5f)<halfWindow) {
            auto& s=central[(x>=size/2)+2*(z>=size/2)];++s.tiles;
            auto word=world.surveySkin[vx+vz*size*BrickEdge];Mat bed=skinMaterial(word);
            if(top<=h+Pitch) {
                s.arable+=!(word&LandTrafficBit) && (bed==Mat::Clay || bed==Mat::Soil || bed==Mat::Sand);
                s.open+=bed==Mat::Grass || bed==Mat::Soil || bed==Mat::Rock;
            } else if(top>h+.65f) {
                Mat cap=world.get(vx,int(top*BrickEdge)-1,vz);
                s.crowns+=top>h+1.25f && (cap==Mat::Leaf || cap==Mat::Wood);
                s.roof+=cap==Mat::RoofSheet || cap==Mat::TileRoof || cap==Mat::Brick || cap==Mat::Concrete ||
                        cap==Mat::Plaster || cap==Mat::Steel || cap==Mat::Glass || cap==Mat::Fabric;
            }
        }
        if(test.cfg.biome==Biome::Tundra) {
            bool wet=false,dry=false;
            for(int dz:{1,6}) for(int dx:{1,6}) {
                int xx=x*BrickEdge+dx,zz=z*BrickEdge+dz;
                uint32_t skin=world.surveySkin[xx+zz*size*BrickEdge];Mat m=skinMaterial(skin);
                bool water=m==Mat::Ice || m==Mat::Water;wet|=water;dry|=!water;
                if(water) {
                    V2 sample={(xx+.5f)*Pitch,(zz+.5f)*Pitch};int y=int(world.ground(sample)*BrickEdge)-1;
                    if(world.get(xx,y,zz)!=m) return test.fail("survey bank disagrees with editable wet column");
                    while(y>0 && (world.get(xx,y,zz)==Mat::Ice || world.get(xx,y,zz)==Mat::Water)) --y;
                    if(y==0 || world.get(xx,y,zz)==Mat::Air) return test.fail("wet column has no mineral bed");
                }
            }
            fineBanks+=wet&&dry;
        }
        if(top>h+.75f && std::abs(p.x-size*.5f)>.32f*size && std::abs(p.z-size*.5f)>.32f*size) {
            V2& road=outposts[(p.x>size*.5f)+2*(p.z>size*.5f)];
            if(!road.x) for(int j=std::max(1,z-30);j<=std::min(z+30,size-2) && !road.x;++j)
                for(int i=std::max(1,x-30);i<=std::min(x+30,size-2);++i) {
                    V2 q={i+.5f,j+.5f};
                    if((world.surveySkin[(i*8+4)+(j*8+4)*size*8]&LandTrafficBit) && world.passable(q,true)) {road=q;break;}
                }
        }
        if(top<=h+.5f) {reliefLo=std::min(reliefLo,h);reliefHi=std::max(reliefHi,h);}
        for(float dz:{-.25f,.25f}) for(float dx:{-.25f,.25f}) {
            V2 at=p+V2{dx,dz};float sky=world.height(at),rise=sky-world.ground(at);
            if(rise<=Pitch) continue;
            Mat cap=world.get(int(at.x*BrickEdge),int(sky*BrickEdge)-1,int(at.z*BrickEdge));
            if(cap==Mat::Leaf) {if(rise>1.25f) ++canopy;else ++brush;}
            else if(rise>.5f && (cap==Mat::Plaster || cap==Mat::RoofSheet || cap==Mat::TileRoof ||
                cap==Mat::Steel || cap==Mat::Brick || cap==Mat::Concrete || cap==Mat::Glass || cap==Mat::Fabric))
                ++buildings;
        }
        if(world.conditions(p).snow>.45f && world.conditions(p).heat<0) ++frozen;
    }
    for(V2 road:outposts) if(!road.x) return test.fail("expanded corner has no physical neighborhood or woodlot with a travel lane");
    if(!connected(test,world,map,outposts) || !portCase(test,world,map)) return false;
    auto area=[&](Mat m){return coat[int(m)];};
    const int probes=4*size*size;
    auto pct=[](int hits,int count){return std::round(10000.f*hits/count)*.01f;};
    test.out<<"  "<<map.title<<", "<<map.starts.size()<<" slots: canopy "<<pct(canopy,probes)<<"%, low brush "
            <<pct(brush,probes)<<"%, built tops "<<pct(buildings,probes)<<"%, frozen ground "<<pct(frozen,size*size)<<"%\n";
    Cover sum{};
    for(const Cover& q:central) {
        sum.tiles+=q.tiles;sum.roof+=q.roof;sum.crowns+=q.crowns;sum.arable+=q.arable;
        if(test.cfg.biome==Biome::City && q.roof<q.tiles/24)
            return test.fail("a central city quarter has no substantial frontage beyond the freight lot");
        if(test.cfg.biome==Biome::Forest && (q.crowns<q.tiles/80 || q.open<64))
            return test.fail("the woodland survey lacks substantial standing crowns or open clearings");
        if(test.cfg.biome==Biome::Village && q.arable<q.tiles/8)
            return test.fail("a parish quarter is meadow without substantial worked fields");
    }
    if(test.cfg.biome==Biome::City || test.cfg.biome==Biome::Forest || test.cfg.biome==Biome::Village)
        test.out<<"  Central "<<2*halfWindow<<" x "<<2*halfWindow<<" world units: roofs "<<pct(sum.roof,sum.tiles)
                <<"%, crowns "<<pct(sum.crowns,sum.tiles)<<"%, exposed untraveled clay/soil/sand "<<pct(sum.arable,sum.tiles)<<"%\n";
    switch(test.cfg.biome) {
    case Biome::City:
        if(area(Mat::Asphalt)<80 || area(Mat::Concrete)<120 || buildings<10) return test.fail("missing avenues, paved blocks or rooflines");
        break;
    case Biome::Desert:
        if(area(Mat::Sand)<size*size/3 || area(Mat::Clay)<80 || reliefHi-reliefLo<1.25f) return test.fail("missing dunes or hardpan routes");
        break;
    case Biome::Forest:
        if(canopy<60 || area(Mat::Grass)<180 || area(Mat::Soil)<80 || reliefHi-reliefLo<.75f) return test.fail("missing canopy, trails or layered clearings");
        break;
    case Biome::Tundra:
        if(area(Mat::Ice)<100 || frozen<300 || buildings<4) return test.fail("missing frozen channel, snowfield or outpost");
        if(fineBanks<size/8) return test.fail("banks follow metre tiles instead of fine shoreline");
        break;
    case Biome::Village:
        if(area(Mat::Grass)<120 || area(Mat::Soil)<80 || area(Mat::Clay)<80 || buildings<6) return test.fail("missing farm headlands, furrows or village roofs");
        break;
    default: return test.fail("unknown biome");
    }
    V2 s=map.starts.front();Ray roofRay{{s.x,12.f,s.z},{0,-1,0}};
    Hit before=world.castSurvey(roofRay,12.f);
    for(size_t i=0;i<map.starts.size();++i) {
        V2 base=map.starts[i],toward=norm(V2{size*.5f,size*.5f}-base);
        V2 flank={toward.z,-toward.x};float yaw=std::atan2(toward.x,toward.z);
        if(!world.canPlace(Build::HQ,base,yaw)) return test.fail("HQ fails at actual deployment yaw");
        world.stamp(Build::HQ,base,yaw,int(i));
        V2 barracks=base+flank*5.6f;
        if(!world.canPlace(Build::Barracks,barracks,yaw)) return test.fail("starter barracks blocked beside occupied HQ");
        world.stamp(Build::Barracks,barracks,yaw,int(i));
        V2 gate=base+toward*3.65f;
        if(!world.passable(gate,true) || !world.passable(gate+toward*.75f,true)) return test.fail("HQ vehicle exit is blocked");
        // Both production footprints must fit on real, distinct expansion
        // sites after deployment, not just on a fresh empty command pad.
        for(Build kind:{Build::MotorPool,Build::Airfield}) {
            bool placed=false;float angle=yaw+.37f*float(i);
            for(float r=kind==Build::Airfield?6.f:5.f;r<=14.f && !placed;r+=1.85f) for(int j=0;j<16;++j) {
                float a=angle+j*Pi/8.f;V2 q=base+V2{std::sin(a),std::cos(a)}*r;
                if(!world.canPlace(kind,q,yaw)) continue;
                world.stamp(kind,q,yaw,int(i));placed=true;break;
            }
            if(!placed) return test.fail("no reachable production lot beside deployed base");
        }
    }
    Hit live=world.cast(roofRay,12.f), after=world.castSurvey(roofRay,12.f);
    if(!before.hit || !live.hit || !after.hit || live.point.y<before.point.y+1.f ||
       std::abs(after.point.y-before.point.y)>Pitch*.5f || after.material!=before.material)
        return test.fail("pre-deployment survey revealed a live HQ");
    return true;
}

// An expansion reservation must not erase the field. Where the entire rim
// is an untraveled crop, its vacant interior must retain that same crop.
bool farmContinuity(std::ostream& out) {
    Config c;c.biome=Biome::Village;c.mode=Mode::Teams;c.side=1;c.seed=17091;
    World w;const V2 home=generate(w,c).starts.front();
    V2 rear=norm(home-V2{w.size*.5f,w.size*.5f}),east={rear.z,-rear.x};
    auto coat=[&](V2 p) {return w.surveySkin[int(p.x*BrickEdge)+int(p.z*BrickEdge)*w.size*BrickEdge];};
    for(V2 offset:{rear*7.85f,east*6.75f,east*-5.60f}) {
        V2 at=home+offset;
        Mat field=skinMaterial(coat(at+V2{3.8f,0}));
        bool intact=field==Mat::Sand || field==Mat::Clay || field==Mat::Soil;
        for(int j=0;j<24 && intact;++j) {
            float a=2*Pi*j/24;uint32_t word=coat(at+V2{std::cos(a),std::sin(a)}*3.8f);
            intact=!(word&LandTrafficBit) && skinMaterial(word)==field;
        }
        if(intact && !(coat(at)&LandTrafficBit) && skinMaterial(coat(at))!=field)
            return Case{c,out}.fail("unbuilt expansion clearance interrupts the cultivated parcel");
    }
    // Build in the actual opening field. A trench must lower the walking
    // surface, a bunker must rise above it, and an impact must remove the
    // owned material in both, without retroactively disturbing the survey.
    for(Build kind:{Build::Trench,Build::Bunker}) {
        V2 at=home+(kind==Build::Trench?rear*7.85f:east*6.75f);
        if(!w.canPlace(kind,at,0)) return Case{c,out}.fail("no fieldwork foundation on the opening parcel");
        float grade=w.ground(at),survey=w.surveyedGround(at);
        Stamp stamp=w.stamp(kind,at,0,0);
        Hit top=w.cast({{at.x,grade+4.f,at.z},{0,-1,0}},8.f);
        if(!top.hit || !w.belongs(stamp,top.cellCenter) ||
           (kind==Build::Trench?w.ground(at)>=grade || top.point.y>=grade:top.point.y<=grade+.75f))
            return Case{c,out}.fail("fieldwork did not change the physical excavation or shelter");
        float integrity=w.integrity(stamp);
        w.impact(top.cellCenter,{0,-1,0},1.3f,Blow::Blast,41823);
        if(w.belongs(stamp,top.cellCenter) || w.integrity(stamp)>=integrity || w.surveyedGround(at)!=survey)
            return Case{c,out}.fail("fieldwork did not lose actual construction fabric");
    }
    // Strip a patch of harvested stubble with the real impact path. A painted
    // decal would survive; a field accidentally filled with sand would expose
    // more sand. Choose open field interior, not a narrow dry lane or doorstep.
    auto topMaterial=[&](V2 p) {
        return w.get(int(p.x*BrickEdge),int(w.ground(p)*BrickEdge)-1,int(p.z*BrickEdge));
    };
    for(int z=4;z<w.size-4;++z) for(int x=4;x<w.size-4;++x) {
        V2 p={x+.5625f,z+.5625f};
        bool field=true;
        for(int j:{-2,0,2}) for(int i:{-2,0,2}) {
            V2 q=p+V2{float(i),float(j)};
            if(topMaterial(q)!=Mat::Sand || w.height(q)>w.ground(q)+Pitch) field=false;
        }
        if(!field) continue;
        if(w.surveySkin[int(p.x*BrickEdge)+int(p.z*BrickEdge)*w.size*BrickEdge]&LandTrafficBit)
            return Case{c,out}.fail("harvested field interior carries a cart-track mask");
        w.impact({p.x,w.ground(p)-.02f,p.z},{0,-1,0},1.3f,Blow::Blast,31703);
        int groundCuts=0;
        for(int j=-4;j<=4;++j) for(int i=-4;i<=4;++i) {
            V2 q=p+V2{i*Pitch,j*Pitch};
            int column=int(q.x*BrickEdge)+int(q.z*BrickEdge)*w.size*BrickEdge;
            Mat original=skinMaterial(w.surveySkin[column]),exposed=topMaterial(q);
            if(original==Mat::Sand && w.ground(q)<w.surveyedGround(q)-Pitch &&
               (exposed==Mat::Soil || exposed==Mat::Clay)) ++groundCuts;
        }
        out<<"  Harvested field impact: earthy substrate exposed in "<<groundCuts<<"/81 sampled columns\n";
        return groundCuts>0 || Case{c,out}.fail("impacted stubble masks the excavated soil");
    }
    return Case{c,out}.fail("no open harvested parcel for a field impact");
}
// Production seeds from the player view and the tributary crossing. Exercise
// edits against the frozen observation as well as the initial surface.
bool landscapeEdges(std::ostream& out) {
    Config c;c.biome=Biome::Desert;c.side=5;c.seed=0x3c6ef372u;
    {
        World w;MapInfo m=generate(w,c);
        // Drive the central deployment lane through the actual tributaries.
        // Leave the last apron-length to portCase, which follows its own gate.
        V2 home=m.nodes[c.side/2],stage=nearest(m.nodes,(home+m.launchPad)*.5f);
        V2 path=m.launchPad-stage;float length=len(path);
        for(float d=0;d<length-10;d+=.5f)
            if(!w.passable(stage+path*(d/length),true)) return Case{c,out}.fail("tributary breaks the reserved tracked crossing");
        // Discover a real fine-column sand/track edge in a single tile. Both
        // exposed columns must retain its dune substrate, including after a
        // cut; the frozen survey must still distinguish track from shoulder.
        bool cut=false;const int wide=w.size*BrickEdge;
        auto word=[&](int x,int z){return w.surveySkin[x+z*wide];};
        for(int z=0;z<w.size && !cut;++z) for(int x=0;x<w.size && !cut;++x) {
            int vx=x*8,vz=z*8;
            if(!(word(vx,vz)&LandTrafficBit) && !(word(vx+7,vz)&LandTrafficBit) &&
               !(word(vx,vz+7)&LandTrafficBit) && !(word(vx+7,vz+7)&LandTrafficBit)) continue;
            V2 shoulder{},track{};
            for(int dz=0;dz<8 && (!track.x || !shoulder.x);++dz) for(int dx=0;dx<8;++dx) {
                int xx=vx+dx,zz=vz+dz;auto skin=word(xx,zz);V2 at={(xx+.5f)*Pitch,(zz+.5f)*Pitch};
                if(w.height(at)!=w.ground(at)) continue;
                if((skin&LandTrafficBit) && skinMaterial(skin)==Mat::Clay) track=at;
                if(!(skin&LandTrafficBit) && skinMaterial(skin)==Mat::Sand && w.get(xx,int(w.ground(at)*8)-2,zz)==Mat::Sand) shoulder=at;
            }
            if(!track.x || !shoulder.x) continue;
            for(V2 at:{track,shoulder}) {
                int cx=int(at.x*8),cz=int(at.z*8),y=int(w.ground(at)*8)-1;
                Mat cap=w.get(cx,y,cz);w.set(cx,y,cz,Mat::Air);
                if(w.get(cx,y-1,cz)!=Mat::Sand || int(w.ground(at)*8)!=y ||
                   w.castSurvey({{at.x,(y+2)*Pitch,at.z},{0,-1,0}},1).material!=cap)
                    return Case{c,out}.fail("removing a track or shoulder exposes tile-center road strata");
            }
            cut=true;
        }
        if(!cut) return Case{c,out}.fail("no fine sand/track edge found for the geological cut");
    }
    c.biome=Biome::Tundra;c.side=1;c.seed=17091;
    World w;auto map=generate(w,c);
    // Find an empty, naturally covered expansion lot, independent of its
    // coordinates. A homogeneous tile is not a mixed rock/road shoulder.
    V2 lot{};bool found=false;Mat cover=Mat::Air;
    for(V2 start:map.starts) {
        V2 rear=norm(start-map.launchPad),side={rear.z,-rear.x};
        for(V2 center:{start+rear*7.85f,start+side*6.75f,start-side*5.60f}) {
            for(int z=int(center.z)-1;z<=int(center.z)+1 && !found;++z) for(int x=int(center.x)-1;x<=int(center.x)+1 && !found;++x) {
                Mat m=skinMaterial(w.surveySkin[(x+z*w.size*8)*8]);
                bool clear=m==Mat::Grass || m==Mat::Sand || m==Mat::Soil || m==Mat::Rock;
                for(int j=0;j<8 && clear;++j) for(int i=0;i<8;++i) {
                    auto word=w.surveySkin[x*8+i+(z*8+j)*w.size*8];clear&=!(word&LandTrafficBit) && skinMaterial(word)==m;
                }
                if(clear) {lot={x+.5f,z+.5f};cover=m;found=true;}
            }
        }
    }
    if(!found) return Case{c,out}.fail("no untraveled expansion plot for the cover check");
    float original=w.conditions(lot).snow;
    if(original<(cover==Mat::Rock?.05f:.40f)) return Case{c,out}.fail("vacant tundra expansion site cuts a bare patch out of the snowfield");
    int tile=int(lot.x)+int(lot.z)*w.size;
    w.track(lot,0,true);
    if(w.conditions(lot).snow>=original || w.surveySnow.size()!=w.surface.size() || w.surveySnow[tile]!=original)
        return Case{c,out}.fail("hidden tracked snow and its immutable predeployment cover were not distinct");
    return true;
}
} // namespace

bool testMapExtents(std::ostream& out) {
    bool ok=true;std::vector<std::string> identities;
    for(int b=0;b<int(Biome::Count);++b) {
        for(Mode mode:{Mode::Teams,Mode::FFA}) {
            size_t firstSectors=0;
            for(int side=1;side<=5;++side) {
                Config c;c.biome=Biome(b);c.mode=mode;c.side=side;c.seed=17179;
                Case test{c,out};int size=0;MapInfo m;
                if(!descriptor(test,size,m)) {ok=false;continue;}
                if(side==1) {
                    firstSectors=m.nodes.size();
                    if(std::find(identities.begin(),identities.end(),m.title)!=identities.end()) {test.fail("biome/mode identity repeated");ok=false;}
                    identities.push_back(m.title);
                }
                if(side==5 && m.nodes.size()<=firstSectors) {test.fail("sector economy did not scale with lobby");ok=false;}
                for(uint32_t seed:{0u,1u,157u,0x6d89e102u,0xaaaaaaaaU,0xffffffffu}) {
                    Config variant=c;variant.seed=seed;MapInfo variantMap;int variantSize;
                    if(!descriptor({variant,out},variantSize,variantMap)) ok=false;
                }
                if(b==0) out<<"  "<<(mode==Mode::Teams?"Teams":"FFA")<<", "<<c.side*2<<" slots: "
                    <<size<<" x "<<size<<" world units, "<<m.nodes.size()<<" capture sites; seed "<<c.seed<<'\n';
            }
        }
    }
    return ok;
}

bool testMaps(std::ostream& out) {
    bool ok=testMapExtents(out);
    for(int b=0;b<int(Biome::Count);++b) for(Mode mode:{Mode::Teams,Mode::FFA}) {
        // Cross all five physical extents in both modes and both layouts of
        // every biome, without generating fifty full theaters.
        Config c;c.biome=Biome(b);c.mode=mode;c.side=1+(b+(mode==Mode::FFA?2:0))%5;c.seed=17179;
        if(!voxelCase({c,out})) ok=false;
    }
    if(!farmContinuity(out)) ok=false;
    if(!landscapeEdges(out)) ok=false;
    if(ok) out<<"maps: 350 seeded layouts and ten biome/mode worlds; central ports, live freight corridors, build sites and field continuity passed\n";
    return ok;
}
} // namespace vf
