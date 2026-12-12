#include "native_driver.hpp"
#include <ostream>

namespace fgcheck {
namespace {
Order command(Action action,Id id,V2 at={}) {
    Order o;o.action=action;o.units={id};o.point=at;return o;
}

// A saved encounter along the eastern map edge. Keep the real command slots,
// fog grid, fixed ticks and command validation. Only the initial terrain and actors are staged.
void easternFront(std::ostream& out) {
    Game g;Config c;c.climate=Climate::Clear;g.start(c);
    const int n=g.world.size;
    g.world.fillTerrain(std::vector<Tile>(size_t(n)*n,{2,Mat::Clay}));g.world.freezeSurvey();
    const V2 home{n-9.5f,24.5f},gun{n-60.5f,31.5f},wall=gun+V2{20,0};
    // From this post the clipped eastern center is just inside optics, the full-width
    // center beyond the map is outside. Clamping too far inward would reveal the next row.
    int rimCell=(n-1)/3;float rimCenter=(n+3*rimCell)*.5f;
    const V2 post{rimCenter-(spec(Kind::Rifle).sight-.375f),71.5f},rim{n-.5625f,70.5625f};
    g.map.starts={home,{11.5f,n-11.5f}};g.sectors.clear();g.players[1].credits=0;
    for(auto& b:g.buildings) {
        b.pos=g.map.starts[b.owner]+V2{b.kind==Build::HQ?0.f:-6.f,0};
        b.yaw=0;b.rally=b.pos+V2{0,5};b.stamp=g.world.stamp(b.kind,b.pos,0,b.owner);
    }
    Id squad=0,tank=0;
    for(auto& u:g.units) {
        if(u.owner==0 && u.kind==Kind::Rifle){squad=u.id;u.pos=post;}
        else if(u.owner==0){tank=u.id;u.pos=gun;}
        else u.pos=g.map.starts[1]+V2{u.kind==Kind::Rifle?-4.f:4.f,-4.f};
        u.y=g.world.ground(u.pos);u.yaw=u.turret=Pi*.5f;
        require(g.issue(u.owner,command(Action::Stop,u.id)).ok,"Could not restore deployment controls");
    }
    require(tank&&squad,"Missing starter force at eastern post");
    auto tick=[&]{g.world.effects.clear();g.step(SimulationStep);g.world.acknowledge();};
    const Ray down{{rim.x,WorldHeight-.1f,rim.z},{0,-1,0}};
    tick();
    require(g.unit(squad)->linked&&g.visibleTo(0,rim)&&!g.visibleTo(0,{rim.x,rim.z-3})&&
            !g.visibleTo(0,{float(n),rim.z}),"Eastern sight fringe did not match the clipped chart cell");
    require(g.issue(0,command(Action::Move,squad,post+V2{7,0})).ok,"Clear remote post rejected movement");

    // Cut the radio path, not the line between the observer and the chart cell.
    int zCut=int((post.z+home.z)*.5f/Pitch);
    for(int x=int((std::min(home.x,post.x)-1)/Pitch);x<n*BrickEdge;++x)for(int y=16;y<72;++y)
        g.world.set(x,y,zCut,Mat::Concrete);
    for(int i=0;i<6;++i)tick();
    require(!g.unit(squad)->linked&&!g.visibleTo(0,rim)&&!g.issue(0,command(Action::Stop,squad)).ok&&
            g.unit(squad)->pos.x>post.x+.5f,"Obstructed post still reported sight or abandoned its local order");
    int cx=int(rim.x/Pitch),cz=int(rim.z/Pitch);
    for(int x=cx-2;x<=cx+2;++x)for(int z=cz-2;z<=cz+2;++z)for(int y=16;y<33;++y)
        g.world.set(x,y,z,Mat::Brick);
    auto hidden=pickField(g,down);
    require(hidden.hit&&hidden.material==Mat::Clay&&std::abs(hidden.point.y-2)<Pitch,
            "Shrouded last chart cell disclosed a live edit");

    Order radio=command(Action::Upgrade,squad);radio.upgrade=Upgrade::Radio;
    require(g.issue(0,radio).ok&&g.issue(0,command(Action::Stop,squad)).ok,
            "Radio refit failed to reconnect the forward squad");
    V2 stop=g.unit(squad)->pos;
    for(int i=0;i<6;++i)tick();
    auto revealed=pickField(g,down);
    require(g.visibleTo(0,rim)&&revealed.hit&&revealed.material==Mat::Brick&&revealed.point.y>hidden.point.y+1&&
            len(g.unit(squad)->pos-stop)<.05f,"Reconnected edge post failed to halt or reveal actual surviving cover");

    // Restore the same upgraded squad far down the eastern boundary, without a relay or satellite.
    for(auto& u:g.units)if(u.id==squad) {u.pos={post.x,n-3.5f};u.y=g.world.ground(u.pos);}
    tick();
    require(!g.unit(squad)->linked&&!g.issue(0,command(Action::Move,squad,post)).ok,
            "Upgraded ordinary radio provided theater-wide command");

    // This wall is outside the old ready-to-fire envelope. Check a shot from
    // the stopped hull, not just acceptance of an order that walks into range.
    int wx=int(wall.x/Pitch),wz=int(wall.z/Pitch);
    auto panel=[&](bool place) {
        int solid=0;for(int x=wx;x<wx+2;++x)for(int z=wz-8;z<=wz+8;++z)for(int y=16;y<46;++y) {
            if(place)g.world.set(x,y,z,Mat::Brick);solid+=g.world.get(x,y,z)==Mat::Brick;
        }
        return solid;
    };
    int before=panel(true);require(g.issue(0,command(Action::FireGround,tank,wall)).ok,"Stopped hull rejected mark");
    tick();
    require(len(g.unit(tank)->pos-gun)<.01f&&std::any_of(g.shots.begin(),g.shots.end(),[&](const Shot& s){
        return s.owner==0&&s.source==Kind::Tank;
    }),"Hull had to close on the distant mark or skipped projectile travel");
    for(int i=0;i<8&&!g.shots.empty();++i)tick();
    require(panel(false)<before,"Shot failed to break the marked wall");
    out<<"  Eastern post on "<<n<<"-unit field: local route during outage, physical edit hidden then reacquired, "
          "far post out of contact. Stopped hull opened the distant brick panel.\n";
}

void graphicsSetup(Driver& d) {
    const auto& v=d.app.view();const auto& g=d.app.match();
    const auto generation=g.world.generation;
    const auto climate=g.config.climate;
    require(v.sampling==0&&v.nativeLighting==1,"A fresh application did not open in real-time Native 1:1");
    d.button(UiCmd::Graphics);
    const auto window=d.app.window();
    RECT original{},compact{0,0,960,600};
    require(GetWindowRect(window,&original)&&AdjustWindowRectExForDpi(&compact,DWORD(GetWindowLongPtrW(window,GWL_STYLE)),
            FALSE,DWORD(GetWindowLongPtrW(window,GWL_EXSTYLE)),GetDpiForWindow(window)),"Cannot measure the compact graphics client");
    auto resize=[&](RECT r) {
        require(SetWindowPos(window,nullptr,0,0,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOMOVE|SWP_NOACTIVATE),
                "Cannot resize the graphics client");
        d.draw();
    };
    resize(compact);d.press(VK_RETURN);
    require(v.width==960&&v.height==600&&v.graphics&&v.screen==Screen::Setup&&g.time==0,
            "Graphics did not hold the compact briefing or swallowed Enter deployed the field");
    d.capture(L"00-graphics-compact.bmp");
    d.button(UiCmd::NativeLighting,0);
    if(d.app.maxSampling()) {
        d.button(UiCmd::PixelMode,1);
        Pixel hidden{};
        require(v.sampling==1&&!d.find(UiCmd::NativeLighting,-1,hidden),"Supersampling exposed native-only lighting");
        d.press(VK_F4);d.press(VK_F4);
        require(v.sampling<0&&!d.find(UiCmd::NativeLighting,-1,hidden),"Reconstruction exposed native-only lighting");
        d.button(UiCmd::PixelMode,0);
    }
    require(v.sampling==0&&v.nativeLighting==0,"Reselecting Native 1:1 lost the chosen lighting");
    d.button(UiCmd::NativeLighting,2);d.button(UiCmd::Vegetation,0);d.button(UiCmd::Precipitation,1);
    d.button(UiCmd::ContactShadows);d.button(UiCmd::Shadows);
    d.button(UiCmd::FrameLimit,120);d.button(UiCmd::ShowFps);d.press(VK_F6);
    d.press(VK_ESCAPE);
    require(!v.graphics&&v.screen==Screen::Setup&&v.nativeLighting==2&&!v.vegetation&&v.precipitation==1&&
            !v.shadows&&!v.contactShadows&&v.frameLimit==120&&v.showFps&&v.verticalSync&&
            g.world.generation==generation&&g.config.climate==climate&&g.time==0,
            "Esc lost the live display choices, changed weather, or replaced the briefing");
    d.press(VK_F5);d.button(UiCmd::GraphicsDefaults);d.button(UiCmd::Graphics);
    require(!v.graphics&&v.screen==Screen::Setup&&v.nativeLighting==1&&v.sampling==0&&v.vegetation==2&&
            v.precipitation==2&&v.shadows&&v.contactShadows&&!v.frameLimit&&!v.showFps&&!v.verticalSync,
            "Restoring graphics defaults did not return to real-time native play");
    resize(original);
}

void graphicsInPlay(Driver& d) {
    const auto& v=d.app.view();const auto& g=d.app.match();auto window=d.app.window();
    const float held=g.time,poseTime=g.presentationTime();
    const auto camera=v.camera;
    const Pixel middle{v.width*.5f,v.height*.5f};
    SendMessageW(window,WM_KEYDOWN,'E',0);
    d.mouse(WM_MBUTTONDOWN,middle,MK_MBUTTON|MK_CONTROL);
    d.press(VK_F5);
    d.mouse(WM_MOUSEMOVE,{middle.x+48,middle.y+16},MK_MBUTTON|MK_CONTROL);
    d.mouse(WM_MBUTTONUP,middle);
    SendMessageW(window,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0);
    d.click(middle);d.click(middle,true);
    d.press('P');d.press('B');d.press(VK_F1);
    SendMessageW(window,WM_KEYDOWN,'W',0);
    d.app.advance(.125f);
    require(v.graphics&&!v.help&&v.screen==Screen::Battle&&GetCapture()!=window&&g.time==held&&
            g.presentationTime()==poseTime&&v.aiming==Action::None&&!d.exposed(middle),
            "Graphics leaked a gesture, a game shortcut or simulation time through its preview");
    d.button(UiCmd::ShowFps);d.button(UiCmd::FrameLimit,60);d.press(VK_ESCAPE);
    SendMessageW(window,WM_KEYDOWN,'W',LPARAM(1)<<30);
    // At half speed one 125 ms render interval is only 62.5 ms of the
    // 100 ms simulation tick. Hold the swallowed repeat across a full tick.
    d.app.advance(.125f);d.app.advance(.125f);
    SendMessageW(window,WM_KEYUP,'W',0);SendMessageW(window,WM_KEYUP,'E',0);
    require(v.playing()&&v.showFps&&v.frameLimit==60&&g.time>held&&v.camera.yaw==camera.yaw&&
            v.camera.elevation==camera.elevation&&v.camera.span==camera.span&&len(v.camera.center-camera.center)<.001f,
            "Closing graphics left play paused or replayed held keys, pan or zoom");
    d.press('P');const float paused=g.time;
    d.button(UiCmd::Graphics);d.button(UiCmd::FrameLimit,0);d.button(UiCmd::ShowFps);
    d.press(VK_F5);d.app.advance(.125f);
    require(!v.graphics&&v.screen==Screen::Pause&&g.time==paused&&!v.showFps&&!v.frameLimit,
            "Closing pause-menu graphics resumed the match or failed to unlock the frame rate");
    d.button(UiCmd::Resume);
}

void groupGestures(Driver& d,Pixel tank,Id id) {
    const auto& g=d.app.match();const auto& v=d.app.view();
    auto squad=std::find_if(g.units.begin(),g.units.end(),[](const Unit& u){return !u.owner&&u.members>1;});
    require(squad!=g.units.end(),"Starter formation missing from the yard");
    auto member=g.memberPose(*squad,0);
    const auto foot=d.screen(member.pos,member.y+.32f);
    const Pixel lo{std::min(tank.x,foot.x)-12,std::min(tank.y,foot.y)-12};
    const Pixel hi{std::max(tank.x,foot.x)+12,std::max(tank.y,foot.y)+12};
    require(d.exposed(lo),"Starting selection drag lies under the HUD");
    // The final mouse position may arrive on button-up without an
    // intermediate WM_MOUSEMOVE (a fast drag on a busy message queue).
    d.mouse(WM_LBUTTONDOWN,lo,MK_LBUTTON);d.mouse(WM_LBUTTONUP,hi);d.draw();
    auto has=[&](Id unit){return std::find(v.selected.begin(),v.selected.end(),unit)!=v.selected.end();};
    require(has(id)&&has(squad->id),"A fast box-select became a click at the release point");
    d.mouse(WM_LBUTTONDOWN,tank,MK_LBUTTON|MK_SHIFT);d.mouse(WM_LBUTTONUP,tank,MK_SHIFT);
    require(!has(id)&&has(squad->id),"Shift-click did not toggle just the chosen unit");
    d.mouse(WM_LBUTTONDBLCLK,tank,MK_LBUTTON|MK_SHIFT);d.mouse(WM_LBUTTONUP,tank,MK_SHIFT);d.draw();
    require(has(id)&&has(squad->id),"Shift-double-click replaced rather than extended a mixed group");
}

// Select and inspect a live unit with the shipping HUD, orbit controls and wheel.
void portrait(Driver& d,const Unit& u,const wchar_t* filename) {
    const auto& g=d.app.match();const auto& v=d.app.view();
    const Pose pose=g.pose(u);const V3 body{pose.pos.x,pose.y+spec(u.kind).radius*.6f,pose.pos.z};
    const Pixel middle{float(v.width/2),float(v.height/2)};
    d.mapCenter(pose.pos*(1.f/g.world.size));
    // Read from the front quarter first. Orbit away if another physical object occludes the actor.
    auto orbit=[&](float angle,float tilt) {
        Pixel end{middle.x+std::round(angle/.0075f),middle.y-std::round(tilt/.005f)};
        d.mouse(WM_MBUTTONDOWN,middle,MK_MBUTTON|MK_CONTROL);d.mouse(WM_MOUSEMOVE,end,MK_MBUTTON|MK_CONTROL);
        d.mouse(WM_MBUTTONUP,end);d.draw();
    };
    orbit(std::remainder(pose.yaw+.68f-v.camera.yaw,2*Pi),.66f-v.camera.elevation);
    bool selected=false;
    for(int view=0;view<8;++view) {
        Pixel p=v.camera.project(body,v.width,v.height);p={std::round(p.x),std::round(p.y)};
        if(d.exposed(p)&&pickObject(g,v,p,PickScope::Player).unit==u.id) {
            if(u.kind==Kind::Tank)groupGestures(d,p,u.id);
            d.click(p);selected=true;break;
        }
        if(view<7)orbit(Pi/4,0);
    }
    require(selected&&v.selected.size()==1&&v.selected.front()==u.id,"Actor could not be selected in the tactical view");
    d.press(VK_SPACE);
    auto wheel=[&](int detents) {
        POINT p{v.width/2,v.height/2};
        require(ClientToScreen(d.app.window(),&p)!=FALSE,"Cannot anchor wheel over the selected unit");
        SendMessageW(d.app.window(),WM_MOUSEWHEEL,MAKEWPARAM(0,detents*WHEEL_DELTA),MAKELPARAM(p.x,p.y));d.draw();
    };
    wheel(32);
    Pixel p=v.camera.project(body,v.width,v.height);
    require(std::abs(v.camera.span-2.7f)<.001f&&std::abs(p.x-middle.x)<12&&std::abs(p.y-middle.y)<12&&
            std::abs(v.camera.center.y-body.y)<.002f&&!v.cleanView,"Portrait lost its subject, altitude, or command HUD");
    d.mouse(WM_MOUSEMOVE,{middle.x,v.height*.21f});d.capture(filename);
    // A detail pan must not snap an airborne focus down to the soil; Space restores the subject.
    d.mouse(WM_MBUTTONDOWN,middle,MK_MBUTTON);Pixel end{middle.x+44,middle.y};
    d.mouse(WM_MOUSEMOVE,end,MK_MBUTTON);d.mouse(WM_MBUTTONUP,end);d.draw();
    require(std::abs(v.camera.center.y-body.y)<.002f&&len(xz(v.camera.center)-pose.pos)>.06f,
            "Detail pan failed to move on the inspected plane");
    d.press(VK_SPACE);require(len(v.camera.center-body)<.002f,"Space failed to restore the inspected unit");
    wheel(-15);d.press('H');
    require(v.camera.span>32&&v.camera.span<48&&v.selected.empty()&&g.building(v.building)&&
            g.building(v.building)->kind==Build::HQ&&len(xz(v.camera.center)-g.map.starts.front())<.01f&&
            std::abs(v.camera.center.y-g.world.ground(g.map.starts.front())-.6f)<.01f,
            "Cannot return from portrait to the tactical HQ view");
}

void playerPortraits(Driver& d) {
    const auto& g=d.app.match();const auto& v=d.app.view();
    auto actor=[&](Kind k) -> const Unit* {
        for(const auto& u:g.units)if(u.owner==0&&u.hp>0&&u.kind==k)return &u;
        return nullptr;
    };
    const Unit* tank=actor(Kind::Tank);require(tank,"No friendly tank for the deployment portrait");
    portrait(d,*tank,L"01-armor-portrait.bmp");

    // Fund, place and operate a real flight deck rather than inserting a camera-only aircraft.
    d.press('P');d.speed(4);d.button(UiCmd::Resume);d.button(UiCmd::Build,int(Build::Airfield));
    bool placed=false;
    for(float r:{6.f,8.f,10.f,12.f}) {
        for(int i=0;i<24&&!placed;++i) {
            float a=2*Pi*i/24;V2 at=g.map.starts.front()+V2{std::cos(a)*r,std::sin(a)*r};
            Pixel p=d.screen(at,g.world.ground(at));p={std::round(p.x),std::round(p.y)};
            if(!d.exposed(p))continue;
            auto ray=v.camera.ray(p.x,p.y,v.width,v.height);auto hit=pickField(g,ray);
            if(hit.hit&&g.canBuild(0,Build::Airfield,xz(hit.point+ray.dir*(Pitch*.03f)),v.buildYaw)) {
                d.click(p);placed=v.aiming!=Action::Build;
            }
        }
        if(placed)break;
    }
    require(placed,"No player-accessible flight-deck site near headquarters");
    auto elapsed=[&](float seconds){int frames=int(std::ceil((seconds+.2f)/(.125f*BattlePaces[v.pace].rate)));
        for(int i=0;i<frames;++i)d.app.advance(.125f);d.draw();};
    elapsed(spec(Build::Airfield).seconds);
    auto deck=std::find_if(g.buildings.begin(),g.buildings.end(),[](const Building& b){return b.owner==0&&b.kind==Build::Airfield;});
    require(deck!=g.buildings.end()&&deck->progress>=1,"Paid flight deck did not open");
    d.mapCenter(deck->pos*(1.f/g.world.size));
    for(float z:{0.f,1.f,-1.f})for(float x:{0.f,1.f,-1.f})if(v.building!=deck->id){
        V2 at=deck->pos+V2{x,z};Pixel p=d.screen(at,g.world.height(at));p={std::round(p.x),std::round(p.y)};
        if(d.exposed(p)&&pickObject(g,v,p,PickScope::Player).building==deck->id)d.click(p);
    }
    require(v.building==deck->id,"Cannot open the flight deck's order panel");
    d.button(UiCmd::Train,int(Kind::Heli));elapsed(spec(Kind::Heli).seconds);
    const Unit* heli=actor(Kind::Heli);require(heli&&g.pose(*heli).y>g.world.ground(heli->pos)+4,
            "Player's helicopter did not deploy above the field");
    portrait(d,*heli,L"02-helicopter-portrait.bmp");
    d.speed(.5f);
}

void theaterOverview(Driver& d,std::ostream& out) {
    const auto& g=d.app.match();const auto& v=d.app.view();
    const float edge=float(g.world.size);
    auto fitted=[&]{
        float left=float(v.width),right=0,top=float(v.height),bottom=0;
        for(float x:{0.f,edge})for(float z:{0.f,edge})for(float y:{0.f,float(WorldHeight)}) {
            Pixel p=v.camera.project({x,y,z},v.width,v.height);
            left=std::min(left,p.x);right=std::max(right,p.x);top=std::min(top,p.y);bottom=std::max(bottom,p.y);
        }
        require(left>=0&&top>=0&&right<=v.width&&bottom<=v.height,"Full-theater camera cropped the field rim");
        require(std::max((right-left)/v.width,(bottom-top)/v.height)>.85f,"Theater became a distant thumbnail after reframing");
        int bases=0;
        for(const auto& b:g.buildings)if(b.kind==Build::HQ) {
            Pixel p=d.screen(b.pos,g.world.height(b.pos));++bases;
            require(p.x>0&&p.y>0&&p.x<v.width&&p.y<v.height,"An actual headquarters is outside the overview");
        }
        require(bases==int(g.players.size()),"Missing headquarters in the ten-commander field");
    };
    auto outward=[&]{
        POINT p{v.width*3/4,v.height/4};
        require(ClientToScreen(d.app.window(),&p)!=FALSE,"Cannot locate the overview wheel anchor");
        SendMessageW(d.app.window(),WM_MOUSEWHEEL,MAKEWPARAM(0,-64*WHEEL_DELTA),MAKELPARAM(p.x,p.y));
        d.draw();
    };
    auto orbit=[&](float yaw,float elevation) {
        Pixel at{v.width*.5f,v.height*.5f};
        Pixel to{at.x+std::round(std::remainder(yaw-v.camera.yaw,2*Pi)/.0075f),
                 at.y-std::round((elevation-v.camera.elevation)/.005f)};
        d.mouse(WM_MBUTTONDOWN,at,MK_MBUTTON|MK_CONTROL);d.mouse(WM_MOUSEMOVE,to,MK_MBUTTON|MK_CONTROL);
        d.mouse(WM_MBUTTONUP,to);d.draw();
    };

    // From the tactical HQ, zoom out at an off-center pointer. Rotate a
    // fitted field, then resize the real HWND without another wheel tick.
    outward();fitted();
    orbit(0,.48f);fitted();
    RECT original{};
    require(GetWindowRect(d.app.window(),&original)!=FALSE,"Cannot read overview window placement");
    RECT portrait{0,0,960,1120};
    auto window=d.app.window();
    require(AdjustWindowRectExForDpi(&portrait,DWORD(GetWindowLongPtrW(window,GWL_STYLE)),FALSE,
                                    DWORD(GetWindowLongPtrW(window,GWL_EXSTYLE)),GetDpiForWindow(window))!=FALSE,
            "Cannot size a portrait game client");
    auto resize=[&](int w,int h) {
        require(SetWindowPos(window,nullptr,0,0,w,h,SWP_NOZORDER|SWP_NOMOVE|SWP_NOACTIVATE)!=FALSE,
                "Cannot resize the game window for the overview");d.draw();
    };
    resize(portrait.right-portrait.left,portrait.bottom-portrait.top);
    require(v.width<v.height,"Overview did not acquire the portrait client");fitted();
    orbit(Pi/4,1.565f);fitted();
    require(std::abs(v.camera.yaw-Pi/4)<.005f&&v.camera.elevation>1.56f,"Could not reach diagonal overhead view");
    d.press('H');
    require(v.camera.span<48 && g.building(v.building) && g.building(v.building)->kind==Build::HQ,
            "Headquarters stayed a tiny dot at overview scale");
    // Scrub the chart while planning. Releasing in the field must neither
    // confirm the plan nor leak the drag into a new selection.
    d.press('B');
    Pixel start{};require(d.find(UiCmd::MapJump,-1,start),"Chart disappeared after the portrait resize");
    const Pixel to{start.x+63,start.y+49};
    const auto mark=d.app.interface().hit(to.x,to.y);
    require(mark.cmd==UiCmd::MapJump,"The compact chart has no interior to drag across");
    const Id hq=v.building;
    d.mouse(WM_LBUTTONDOWN,start,MK_LBUTTON);d.mouse(WM_MOUSEMOVE,to,MK_LBUTTON);
    require(len(xz(v.camera.center)-mark.point*edge)<.02f,"Camera did not follow a chart drag before mouse-up");
    d.mouse(WM_LBUTTONUP,{v.width*.5f,v.height*.5f});d.mouse(WM_MOUSEMOVE,start);d.draw();
    require(v.building==hq && v.aiming==Action::Build && !v.dragging &&
            len(xz(v.camera.center)-mark.point*edge)<.02f,"Chart release escaped into the field or kept dragging");
    d.press(VK_ESCAPE);
    d.press('H');outward();fitted(); // revisiting the rim and zooming out restores the overview
    d.mapCenter({.5f,.5f});fitted();
    d.capture(L"03-full-theater.bmp");
    out<<"  Ten HQs and all terrain corners inside "<<v.width<<'x'<<v.height
       <<" diagonal overview at span "<<v.camera.span<<".\n";
    resize(original.right-original.left,original.bottom-original.top);fitted();
}

void playerClock(const fs::path& dir,std::ostream& out) {
    Driver d(dir/"scalepace");
    // The first displayed frame must pair the chosen region with its own landscape, even at dt=0.
    const auto initialTerrain=d.app.match().world.generation;
    d.choose(UiCmd::Biome,int(Biome::Desert));
    const auto& g=d.app.match();const auto& v=d.app.view();
    require(v.draft.biome==Biome::Desert&&g.config.biome==v.draft.biome&&g.time==0&&g.world.generation!=initialTerrain,
            "Desert briefing still showed the previous region");
    graphicsSetup(d);
    const V2 yard=g.map.starts.front();
    require(d.exposed(d.screen(yard,g.world.height(yard))),"Deployment preview hid the player's starting yard");
    const bool initialSync=v.verticalSync;
    d.button(UiCmd::SyncDisplay);
    require(v.verticalSync!=initialSync&&g.time==0,"Display control failed before deployment");
    d.button(UiCmd::SyncDisplay);
    d.button(UiCmd::Start);
    require(g.config.biome==Biome::Desert&&g.time==0,"Immediate deployment used the previous survey");
    auto rival=std::find_if(g.units.begin(),g.units.end(),[](const Unit& u){return u.owner==1&&u.kind==Kind::Tank;});
    require(rival!=g.units.end(),"No rival deployment on the selected field");
    const Id rivalId=rival->id;const V2 rivalStart=rival->pos;
    require(std::abs(v.camera.span-39)<.01f,"Deployment did not open at tactical scale");
    require(BattlePaces[v.pace].rate==.5f,"Fresh skirmish did not start at half speed");
    playerPortraits(d);
    auto wallSecond=[&]{for(int i=0;i<8;++i)d.app.advance(.125f);};
    auto measure=[&](float expected) {
        const float start=g.time,yaw=v.camera.yaw;
        SendMessageW(d.app.window(),WM_KEYDOWN,'E',0);wallSecond();SendMessageW(d.app.window(),WM_KEYUP,'E',0);
        require(std::abs(g.time-start-expected)<.002f,"Match clock disagrees with selected rate");
        return std::remainder(v.camera.yaw-yaw,2*Pi);
    };
    float turn=measure(.5f);require(turn>.5f,"Camera did not respond at deployment speed");
    d.speed(.8f);require(std::abs(measure(.8f)-turn)<.002f,"0.8x changed camera orbit speed");
    d.speed(1);require(std::abs(measure(1)-turn)<.002f,"Original clock also sped up camera input");
    d.speed(2);measure(2);
    d.press('P');float frozen=g.time,frame=g.presentationTime();
    d.speed(4);wallSecond();
    require(v.screen==Screen::Pause&&g.time==frozen&&g.presentationTime()==frame,"Rate change stepped a paused match");
    d.button(UiCmd::Resume);require(std::abs(measure(4)-turn)<.002f,"Fast forward changed the camera rate");
    d.speed(.5f);measure(.5f);
    graphicsInPlay(d);
    const float held=g.time,poseTime=g.presentationTime(),yaw=v.camera.yaw;
    d.press(VK_F1);SendMessageW(d.app.window(),WM_KEYDOWN,'E',0);wallSecond();
    require(v.help&&g.time==held&&g.presentationTime()==poseTime,"A match advanced behind the modal manual");
    d.press(VK_ESCAPE);wallSecond();SendMessageW(d.app.window(),WM_KEYUP,'E',0);
    require(!v.help&&v.screen==Screen::Battle&&g.time>held&&v.camera.yaw==yaw,
            "Closing the manual left the clock paused or replayed a swallowed camera gesture");
    d.press('P');d.speed(4);d.button(UiCmd::Climate,int(Climate::Snow));
    require(g.air.weather==Weather::Snow&&g.time>0,"Abandoned field had no distinct weather or clock");
    const auto abandoned=g.world.generation;
    d.button(UiCmd::Setup); // The very first briefing frame; no elapsed time to run a delayed reset.
    const auto* freshRival=g.unit(rivalId);
    require(v.screen==Screen::Setup&&g.world.generation!=abandoned&&g.time==0&&g.presentationTime()==0&&
            g.config.biome==Biome::Desert&&g.config.climate==v.draft.climate&&g.air.weather!=Weather::Snow&&
            freshRival&&freshRival->owner==1&&len(freshRival->pos-rivalStart)<.001f,
            "First unrestricted briefing frame displayed the abandoned battlefield");
    const auto smaller=g.world.generation;
    d.choose(UiCmd::Side,5);
    require(g.config.side==5&&g.world.size==1280&&g.players.size()==10&&g.world.generation!=smaller,
            "Selecting five commanders per side retained the smaller field");
    const auto preview=g.world.generation;
    const Id tank=g.units.back().id,house=g.buildings.front().id;
    const V2 station=g.unit(tank)->pos;
    const auto stamp=g.building(house)->stamp.token,intel=g.visionRevision;
    d.choose(UiCmd::Faction,int(Faction::Russia));
    require(g.world.generation==preview&&g.config.faction==v.draft.faction&&g.visionRevision!=intel&&
            g.config.faction==Faction::Russia&&g.visibleTo(0,g.map.starts.front()),
            "Changing force rerolled the survey or left stale command intelligence");
    for(int i=0;i<10;++i)
        require(g.players[i].faction==Faction((int(Faction::Russia)+i)%int(Faction::Count))&&g.players[i].team==i/5,
                "Briefing faction choice did not rotate the prepared team rosters");
    d.choose(UiCmd::Climate,int(Climate::Rain));
    require(g.world.generation==preview&&g.config.climate==Climate::Rain&&g.air.weather==Weather::Rain&&
            g.time==0&&g.presentationTime()==0&&g.unit(tank)&&len(g.unit(tank)->pos-station)<.001f&&
            g.building(house)&&g.building(house)->stamp.token==stamp,
            "Changing weather rebuilt the field, lost a starter or advanced time");
    d.button(UiCmd::StartHour,6);d.draw(.18f);
    require(g.config.startHour==6&&g.time==0&&g.world.generation==preview,"Dawn briefing rerolled the pristine survey");
    d.button(UiCmd::Start);
    require(g.time==0&&v.screen==Screen::Battle&&g.world.generation==preview&&g.config.startHour==6&&
            g.players.front().faction==Faction::Russia&&g.air.weather==Weather::Rain&&v.camera.span==39.f,
            "Redeployment changed settings, retained the old clock or discarded the prepared survey");
    theaterOverview(d,out);measure(.5f);
    out<<"  Eight 125 ms inputs per speed: 0.5, 0.8, 1, 2, 4 and back to 0.5 match seconds. "
           "Pause held both clocks; redeployment reset the fast setting.\n";
}
}

bool scalePace(const fs::path& output,std::ostream& out) {
    easternFront(out);playerClock(output,out);return true;
}
}
