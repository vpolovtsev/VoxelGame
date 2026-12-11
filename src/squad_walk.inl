namespace {
constexpr float footRadius=.16f, personalSpace=.32f;
V2 station(const Unit& u,V2 at,float yaw,int i){
    V2 slot=formationSlot(u.kind,u.members,i),f=front(yaw);
    return at+V2{f.z,-f.x}*slot.x+f*slot.z;
}
bool firmStep(Mat m){return m!=Mat::Air&&m!=Mat::Leaf&&m!=Mat::Fabric&&m!=Mat::Water;}
bool footOpen(const Game& g,V2 p,bool formation=false){return inside(g,p)&&g.world.walkOverlap(p,formation)==0;}
float walkingMud(const World& w,V2 p,Surface surface){
    float h=w.ground(p);Mat m=w.get(int(p.x*8),std::max(0,int(std::ceil(h*8))-1),int(p.z*8));
    return m==Mat::Clay||m==Mat::Grass||m==Mat::Soil||m==Mat::Sand||m==Mat::Water?surface.wet:0.f;
}
float walkingGrip(float mud,float snow){return (1.f-.39f*mud)*(1.f-.17f*snow);}
bool footSegment(const Game& g,V2 a,V2 b,bool formation=false){
    if(inside(g,a)&&inside(g,b)&&std::abs(b.x-a.x)+std::abs(b.z-a.z)<3.f&&g.world.clearWalkBox(a,b))return true;
    V2 delta=b-a;int steps=std::max(1,int(std::ceil(len(delta)/Pitch)));
    for(int j=1;j<=steps;++j)if(!footOpen(g,a+delta*(float(j)/steps),formation))return false;
    return true;
}
} // namespace
float figureSupportHeight(const World& w,V2 p){
    const float ground=w.ground(p),top=w.height(p);
    if(top>ground){float raised=w.stepHeight(p);if(raised>ground)return raised;}
    return w.terrainSupport(p);
}
namespace {
bool liveMembers(const Unit& u){
    const auto& w=u.squadState.walk;
    return w.kind==u.kind&&w.count>=u.members&&w.anchor.x==u.pos.x&&w.anchor.z==u.pos.z;
}
MemberPose restMember(const Game& g,const Unit& u,int i){
    V2 p=station(u,u.pos,u.yaw,i);
    if(g.world.size&&!footSegment(g,u.pos,p))p=u.pos;
    // travelPhase is distance, not a second seed. Both the displayed feet and
    // their imprints apply gait::memberOffset once. Adding a distance per slot
    // here put adjacent walkers almost exactly half a gait cycle apart.
    return {p,g.world.size?figureSupportHeight(g.world,p):u.y,u.yaw,u.travelPhase,u.motion,u.cover};
}
MemberPose memberNow(const Game& g,const Unit& u,int i){return liveMembers(u)?u.squadState.walk.members[i].current:restMember(g,u,i);}
bool usedSpace(V2 a,V2 b,V2 other,float margin){
    V2 d=b-a,r=other-a;float l2=dot(d,d),near=l2?sat(dot(d,r)/l2):0;
    float initial=dot(r,r),end=d2(b,other);
    // Friends can already intersect in a restored/custom deployment. Permit
    // only separating motion then; never swap sides through one another.
    if(initial<margin*margin)return near>0||end<=initial+1.e-7f;
    return d2(a+d*near,other)<margin*margin;
}
V2 crumb(const WalkingRoute& r,unsigned back){return r.trail[(r.head+unsigned(r.trail.size())-back)%r.trail.size()];}
V2 inFile(const WalkingRoute& r,V2 anchor,V2 heading,float behind){
    V2 p=anchor;
    for(unsigned i=0;i<r.count;++i){V2 q=crumb(r,i),d=q-p;float span=len(d);
        if(span>behind)return p+d*(behind/span);
        behind-=span;p=q;
    }
    return p-heading*behind;
}
}
MemberPose Game::memberPose(const Unit& u,int i) const{
    if(!liveMembers(u))return restMember(*this,u,i);
    const auto& m=u.squadState.walk.members[i];const auto &a=m.previous,&b=m.current;
    return afx::memberAt(a,b,sat(float(impl->remainder/tick)));
}
bool Game::presentMemberVisible(int viewer,const Unit& u,int i,const MemberPose& p)const{
    return players[viewer].team==players[u.owner].team||(visibleTo(viewer,memberNow(*this,u,i).pos)&&visibleTo(viewer,p.pos));
}
void Game::Impl::prepareMembers(const Game& g,Unit& u,Control& c,const std::array<V2,SquadWalk::Capacity>* stations){
    auto& w=u.squadState.walk;
    if(!c.walking)c.walking=std::make_unique<WalkingRoute>();
    if(!liveMembers(u)){
        // Spawn or explicit scenario restore. This is the only position reset;
        // a blocked path, new order or a member falling behind never snaps it.
        w={};w.anchor=u.pos;w.kind=u.kind;
        auto& route=*c.walking;route.count=route.serial=1;route.head=route.nextSearch=route.cursor=0;route.passed.fill(0);route.failures={};route.trail[0]=u.pos;
        route.idleCount=-1;
        for(int i=0;i<u.members;++i){auto& m=w.members[i];m.identity=int8_t(i);m.current=restMember(g,u,i);route.detours[i].clear();
            auto free=[&](V2 p){for(int j=0;j<i;++j)if(d2(p,w.members[j].current.pos)<personalSpace*personalSpace)return false;return true;};
            if(stations){m.current.pos=(*stations)[i];m.current.y=figureSupportHeight(g.world,m.current.pos);}
            else if(!free(m.current.pos))for(int j=0;j<48;++j){V2 p=u.pos+front(u.yaw+2*Pi*(j%12)/12)*(.37f*(1+j/12));
                if(free(p)&&footSegment(g,u.pos,p)){m.current.pos=p;m.current.y=figureSupportHeight(g.world,p);break;}}
            if(m.current.travelPhase==0)m.current.soles.fill({m.current.pos,m.current.yaw,0});
            w.spread=std::max(w.spread,len(m.current.pos-u.pos));
        }
    }
    w.count=u.members;
    for(int i=0;i<u.members;++i)w.members[i].previous=w.members[i].current;
}
// The global graph is one node per brick. A single-file passage can run
// between those nodes for several bricks. Only on graph failure search a
// small live patch at voxel pitch; no alternative path is ever a teleport.
bool Game::Impl::finePassage(const Game& g,V2 from,V2 destination,std::vector<V2>& path){
    constexpr int radius=32,width=2*radius+1,start=radius+radius*width;
    V2 delta=destination-from;float distance=len(delta);V2 forward=distance>0?delta*(1.f/distance):V2{};
    const bool exact=distance<=3.5f&&footOpen(g,destination);int best=start;float advance=0;
    if(localWalk.empty())localWalk.resize(width*width);
    V2 origin{(int(from.x*BrickEdge)+.5f-radius)*Pitch,(int(from.z*BrickEdge)+.5f-radius)*Pitch};
    auto point=[&](int k){return origin+V2{float(k%width)*Pitch,float(k/width)*Pitch};};
    ++search;heap.clear();localWalk[start]={search,0,-1};heap.push_back({0,0,start});
    auto finish=[&](int k){int step=0;while(k!=start){int parent=localWalk[k].parent;
        if(step!=k-parent)path.push_back(point(k));step=k-parent;k=parent;}};
    for(int n=0;!heap.empty()&&n<850;++n){
        std::pop_heap(heap.begin(),heap.end());auto a=heap.back();heap.pop_back();
        V2 p=a.cell==start?from:point(a.cell);
        if(exact&&d2(p,destination)<.25f*.25f&&footSegment(g,p,destination)){path.push_back(destination);finish(a.cell);return true;}
        float progress=distance-len(p-destination);
        if(progress>advance){best=a.cell;advance=progress;}
        if(advance>=3.45f){finish(best);return true;}
        for(int shift:{-width,-1,1,width}){int k=a.cell+shift;
            if(k<0||k>=width*width||std::abs(k%width-a.cell%width)>1||localWalk[k].search==search)continue;
            auto& node=localWalk[k];node={search,a.g+Pitch,a.cell};V2 q=point(k);
            if(!(a.cell==start?footSegment(g,p,q):footOpen(g,q)))continue;
            V2 ideal=distance>3.5f?from+forward*3.5f:destination;float h=len(q-ideal);
            heap.push_back({node.g+1.3f*h,node.g,k});std::push_heap(heap.begin(),heap.end());
        }
    }
    if(best!=start&&advance>.24f){finish(best);return true;}
    return false;
}
void Game::Impl::walkMembers(Game& g,Unit& u,Control& c){
    auto& w=u.squadState.walk;auto& r=*c.walking;
    V2 f=front(u.yaw),side{f.z,-f.x};const bool walking=d2(u.pos,w.anchor)>0;
    if(walking)c.holdMembers=false;
    if(d2(u.pos,crumb(r,0))>=.24f*.24f){++r.serial;r.head=(r.head+1)%r.trail.size();r.trail[r.head]=u.pos;r.count=std::min(r.count+1,unsigned(r.trail.size()));}
    // Check the whole row before it reaches a constriction. In a door, each
    // station becomes a different distance back along the already walked path.
    bool file=false;std::array<V2,SquadWalk::Capacity> goals;
    const bool holding=c.holdMembers&&c.action==Action::Stop;
    bool settled=!walking&&!u.moving&&c.action==Action::Stop&&(holding||u.cover<.05f)&&w.spread<3.f;
    uint64_t revision=settled?g.world.walkRevision(u.pos):0;
    if(settled&&r.idleCount==u.members&&revision==r.idleRevision&&r.idleYaw==u.yaw&&r.idleCover==u.cover&&holding==r.idleHold)return;
    r.idleCount=-1;
    // A virtual anchor may thread a lattice where a physical foot cannot
    // stand. Give the people clear ground past it, not its occupied centre.
    bool lattice=!holding&&!footOpen(g,u.pos)&&footOpen(g,u.pos,true);
    V2 landing=u.pos;if(lattice){V2 ahead=norm(c.point-u.pos);if(dot(ahead,ahead)<.1f)ahead=f;
        for(int k=1;k<=12;++k){V2 q=u.pos+ahead*(.25f*k);if(footOpen(g,q)){landing=q;break;}}}
    for(int i=0;i<u.members;++i){goals[i]=station(u,u.pos,u.yaw,i)-f*(walking?.055f*i:0);
        if(!holding&&!file&&(walking||d2(goals[i],w.members[i].current.pos)>.025f*.025f)&&
           !footSegment(g,u.pos,goals[i]+f*(walking?.34f:0)))file=true;}
    int safeCrumbs=-1; // evaluated at most once, only for an obstructed member
    const float broad=w.spread+2.f;bool gathered=false;
    std::array<V2,SquadWalk::Capacity> pendingGoals{};unsigned pending=0;
    w.anchor=u.pos;float maxSpread=0;
    for(int i=0;i<u.members;++i){
        auto& m=w.members[i];auto& p=m.current;const V2 a=p.pos;
        V2 goal=holding?a:file?inFile(r,u.pos,f,personalSpace*1.23f*i):goals[i];
        if(file&&!holding&&!footOpen(g,goal))goal=u.pos;
        if(lattice)goal=landing;
        // Only occupied voxels attract a walker. Read back the precise voxel,
        // so even a one-cell opening/deletion releases the pause immediately.
        auto validShelter=[&]{return m.shelter.y>0&&d2(a,xz(m.shelter))<1.65f*1.65f&&
            std::abs(m.shelter.y-p.y-.43f)<.34f&&firmStep(g.world.get(int(m.shelter.x*BrickEdge),int(m.shelter.y*BrickEdge),int(m.shelter.z*BrickEdge)));};
        if((!holding&&!walking&&u.cover<.05f)||file||!validShelter()){m.shelter={};m.pauseEnd=0;}
        if(!file&&!holding&&(walking||u.cover>.3f)&&d2(a,u.pos)<2.25f&&(frame+i+u.id)%5==0){
            float reach=1.12f;V3 eye{a.x,p.y+.43f,a.z};V3 best{};
            for(float s:{-1.f,1.f}){auto h=g.world.cast({eye,{s*side.x,0,s*side.z}},reach);
                if(!h.hit||!firmStep(h.material)||!firmStep(g.world.get(int(h.cellCenter.x*8),int(h.cellCenter.y*8)-1,int(h.cellCenter.z*8))))continue;
                V2 near=xz(h.point)-side*(s*.32f);
                if(std::abs(dot(near-goal,side))>1.f||!footSegment(g,a,near))continue;
                best=h.cellCenter;reach=h.distance;
            }
            m.shelter=best;
        }
        bool sheltered=false;
        if(m.shelter.y>0){V2 edge=xz(m.shelter);float offset=dot(edge-a,side);
            // Preserve forward progress along the wall; never cut across it.
            V2 near=goal+side*std::clamp(dot(edge-goal,side)-(offset<0?-.38f:.38f),-.65f,.65f);
            if(holding)sheltered=d2(edge,a)<.82f*.82f;
            else if(footSegment(g,u.pos,near)&&d2(near,u.pos)<2.2f){goal=near;sheltered=std::abs(offset)<.82f;}
            if(sheltered&&walking&&frame>=m.nextPause&&d2(a,u.pos)<1.4f){m.pauseEnd=frame+2+(i%2);m.nextPause=frame+26+i*3;}
        }
        p.cover=std::clamp(p.cover+(sheltered?.23f:-.32f),0.f,1.f);
        if(m.pauseEnd>frame&&d2(a,u.pos)<2.25f)goal=a;
        // A collapse can cover a previously valid planted foot. A short escape
        // is legal only along monotonically decreasing overlap to open ground;
        // a regular stride from clear ground still needs full swept clearance.
        float overlap=g.world.walkOverlap(a);bool escape=false;
        if(overlap>0&&overlap<1e4f){
            float best=1e9f;V2 preferred=goal-a;
            for(int k=0;k<12;++k){V2 dir=front(p.yaw+k*(2*Pi/12));float prev=overlap;
                for(int n=1;n<=12;++n){V2 q=a+dir*(Pitch*.75f*n);float next=g.world.walkOverlap(q);
                    if(next>prev+.0001f)break;prev=next;
                    if(next==0){if(std::abs(figureSupportHeight(g.world,q)-p.y)<=5*Pitch){float cost=n-.1f*dot(dir,norm(preferred));if(cost<best){best=cost;goal=q;escape=true;}}break;}
                }}
        }
        V2 delta=goal-a;float dist=len(delta);auto& detour=r.detours[i];
        if(!escape&&dist>.025f){
            // A local stride is cheap in open space. Around a corner rejoin
            // the nearest forward, reachable breadcrumb, not a point behind
            // the wall. Only if none helps ask the shared, cached route solver.
            auto clearLead=[&](V2 target,float lead){V2 d=target-a;float l=len(d);return footSegment(g,a,a+d*(l>lead?lead/l:1.f));};
            if(detour.empty()?clearLead(goal,std::min(1.25f,dist)):(dist<3&&footSegment(g,a,goal))){detour.clear();}
            else{
                V2 waypoint{};bool found=false;
                if(safeCrumbs<0){safeCrumbs=0;V2 prev=u.pos;
                    for(unsigned j=0;j<r.count;++j){V2 q=crumb(r,j);if(!footSegment(g,prev,q))break;++safeCrumbs;prev=q;}}
                for(unsigned j=0;j<unsigned(safeCrumbs)&&r.serial-j>r.passed[i];++j){V2 q=crumb(r,j);float rr=d2(q,a);
                    if(rr<.055f*.055f){r.passed[i]=r.serial-j;break;}
                    if(rr<4.f&&(!lattice||d2(q,goal)<d2(a,goal))&&footSegment(g,a,q)){waypoint=q;found=true;break;}}
                if(!found){while(!detour.empty()&&d2(detour.back(),a)<.055f*.055f)detour.pop_back();
                    if(!detour.empty()&&!clearLead(detour.back(),.55f))detour.clear();
                    if(detour.empty()){pending|=1u<<i;pendingGoals[i]=goal;}
                    if(!detour.empty()){waypoint=detour.back();found=true;}
                }
                if(found){delta=waypoint-a;dist=len(delta);}
            }
        }
        if(dist>.025f){
            V2 heading=delta*(1/dist),right{heading.z,-heading.x};
            auto blocked=[&](V2 b){
                // Solve in the neighbour's frame, including the path it has
                // already accepted this tick, not just its two endpoints.
                auto intersects=[&](const MemberWalk& n){return usedSpace(a,b-(n.current.pos-n.previous.pos),n.previous.pos,personalSpace);};
                for(int j=0;j<u.members;++j)if(j!=i&&intersects(w.members[j]))return true;
                if(!gathered){
                    walkNeighbours.clear();
                    for(const auto& v:g.units)if(v.id!=u.id&&v.hp>0&&!spec(v.kind).airborne){
                        float range=broad+std::max(1.f,v.squadState.walk.spread);
                        if(d2(v.pos,u.pos)<=range*range)walkNeighbours.push_back(&v);
                    }
                    gathered=true;
                }
                for(const auto* v:walkNeighbours){const Unit& other=*v;
                    if(!squad(other.kind)){if(usedSpace(a,b-(other.pos-other.previous.pos),other.previous.pos,.72f*spec(other.kind).radius+footRadius))return true;}
                    else for(int j=0;j<other.members;++j)if(intersects(other.squadState.walk.members[j]))return true;
                }
                if(!escape)return !footSegment(g,a,b);
                float prev=overlap;for(float t:{.333333f,.666667f,1.f}){float next=g.world.walkOverlap(a+(b-a)*t);if(next>prev+.0001f)return true;prev=next;}
                return false;
            };
            Surface surface=g.world.conditions(a);float traction=walkingGrip(walkingMud(g.world,a,surface),surface.snow);
            const float nominal=spec(u.kind).speed,cap=nominal*(1.16f+.037f*(i%3))*traction*tick;
            float step=std::min({dist,cap,(m.previous.speed*nominal+1.30f)*tick});
            // Conservative, continuous personal space, including during turns.
            // On a blocked approach accept a side step or a shorter stride,
            // never a push through another figure or through the door jamb.
            bool moved=false;
            for(float scale:{1.f,.49f}){
                for(V2 bias:{V2{1,0},V2{.82f,.57f},V2{.82f,-.57f},V2{.44f,.90f},V2{.44f,-.90f},V2{.08f,1},V2{.08f,-1}}){
                    V2 dir=heading*bias.x+right*(bias.z*(i%2?-1.f:1.f));V2 b=a+dir*(step*scale);
                    if(blocked(b))continue;
                    // Don't orbit an occupied final station in a dead end.
                    if(d2(b,a+delta)>=dist*dist&&(dist<.45f||escape))continue;
                    p.pos=b;moved=true;break;
                }if(moved)break;
            }
        }
        const V2 moved=p.pos-a;float distance=len(moved);
        float sole=figureSupportHeight(g.world,p.pos);if(!escape||std::abs(sole-p.y)<=5*Pitch)p.y=sole;
        p.speed=sat(distance/(spec(u.kind).speed*tick));p.travelPhase+=distance;
        if(distance>.003f)p.yaw=turn(p.yaw,bearing(moved),tick*7.5f);
        if(distance>0){
            const int identity=w.identity(i);
            gait::eachHeel(u.id,u.kind,identity,m.previous,p,[&](int k,float,SolePlant plant,float){p.soles[k]=plant;});
            g.surfaceMarks.memberStep(g.world,u.id,u.kind,identity,m.previous,p,g.time-tick,tick);
        }
        maxSpread=std::max(maxSpread,d2(p.pos,u.pos));
        settled=settled&&overlap==0&&dist<=.025f&&p.speed==0&&p.cover==m.previous.cover;
    }
    if(pending&&frame>=r.nextSearch)for(int n=0;n<u.members;++n){
        int i=(r.cursor+n)%u.members;if(!(pending&(1u<<i)))continue;
        auto& failed=r.failures[i];V2 a=w.members[i].current.pos,end=pendingGoals[i];
        uint64_t revision=g.world.walkRevision(a)^((g.world.walkRevision(end)*0x9e3779b185ebca87ull)>>1);
        auto occupancy=g.world.walkEpoch();
        if(failed.known&&failed.occupancy==occupancy&&failed.revision==revision&&d2(a,failed.start)<.25f*.25f&&d2(end,failed.end)<.35f*.35f)continue;
        auto& path=r.detours[i];V2 requested=end;findRoute(g,u.kind,a,end,path);
        failed={revision,occupancy,a,requested,path.empty()};r.nextSearch=frame+7;r.cursor=(i+1)%u.members;break;
    }
    w.spread=std::sqrt(maxSpread);
    if(settled){r.idleCount=u.members;r.idleYaw=u.yaw;r.idleCover=u.cover;r.idleHold=holding;r.idleRevision=revision;}
}
