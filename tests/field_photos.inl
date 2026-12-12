// Included beside the street study: same civilian props and shipping renderer.
namespace fgcheck {
bool fieldPhotos(const std::filesystem::path& output,std::ostream& out){
    CameraRig rig(output,out,"field-photos");
    rig.format(1280,720);rig.view.sampling=0;
    Game g;corner(g);g.config.startHour=14;
    constexpr float wreckYaw=-Pi*.5f-.12f;
    const V2 vehicles[]={{18.8f,18.18f},{24.3f,18.18f},{29.8f,18.18f}};
    for(unsigned i=1;i<std::size(vehicles);++i)g.world.prop(Prop::Wreck,vehicles[i],wreckYaw,711+i);
    g.world.freezeSurvey();
    auto& c=rig.view.camera;
    for(unsigned i=0;i<std::size(vehicles);++i){
        const V2 p=vehicles[i];c.center={p.x,g.world.ground(p)+.41f,p.z};
        c.span=2.8f;c.elevation=.50f;c.yaw=wreckYaw+.98f;
        rig.shoot(g,"wreck-"+std::to_string(711+i));
        if(i==0){c.yaw+=Pi;rig.shoot(g,"wreck-reverse");}
    }
    c.center={21.f,3.70f,17.f};c.yaw=.16f;c.elevation=.63f;c.span=12.f;rig.shoot(g,"curb");
    // A short controlled block, not a 1v1 theater. The production deploy and
    // Move order create the people, paths and contact; no test pose is injected.
    Config cfg;cfg.biome=Biome::City;cfg.climate=Climate::Clear;cfg.startHour=14;
    g.deploy(cfg,{"Street photographic study",{{4.1f,22.9f},{31.5f,3.9f}},{{15,25},{27,5}},{27,5},{25,5}});
    const auto it=std::find_if(g.units.begin(),g.units.end(),[](const Unit& u){return !u.owner && u.kind==Kind::Rifle;});
    if(it==g.units.end())throw std::runtime_error("No deployed rifle section at the starting yard");
    const Id id=it->id;
    auto member=[&](){const Unit* s=g.unit(id);if(!s || !s->members)throw std::runtime_error("Lost tracking subject");return g.memberPose(*s,0);};
    Order move;move.action=Action::Move;move.units={id};move.point={27.f,20.8f};
    auto ordered=g.issue(0,move);if(!ordered.ok)throw std::runtime_error(ordered.message);
    // Walk onto the field of view first, using the regular fixed ticks. Do
    // not select an unusually good pose or move the unit past an obstruction.
    for(int i=0;i<220 && member().pos.x<13.5f;++i)g.step(SimulationStep);
    if(member().pos.x<13.5f)throw std::runtime_error("Section could not approach the camera by Move order");
    g.world.effects.clear();g.sounds.clear();
    auto& v=rig.view;v.screen=Screen::Battle;v.cleanView=true;c.span=2.7f;c.yaw=.31f;c.elevation=.49f;
    wchar_t value[32768];DWORD n=GetEnvironmentVariableW(L"FIELDGLASS_PHOTO_FRAMES",value,DWORD(std::size(value)));
    if(n>=std::size(value))throw std::runtime_error("Frame directory path too long");
    fs::path frames=n?fs::path(value):fs::path{};if(n)fs::create_directories(frames);
    std::ofstream csv(rig.dir/"track.csv");csv.exceptions(std::ios::badbit|std::ios::failbit);
    csv<<"frame,game_s,person_x,person_y,person_z,heading,distance_phase,speed,cover\n"<<std::fixed<<std::setprecision(5);
    constexpr float wall=1.f/24,step=wall*.5f;const auto start=member();float walked=0;auto prior=start.pos;
    for(int frame=0;frame<144;++frame){
        g.step(step);v.realTime+=wall;auto m=member();walked+=len(m.pos-prior);prior=m.pos;
        c.center={m.pos.x+.20f,m.y+.49f,m.pos.z};
        csv<<frame<<','<<g.presentationTime()<<','<<m.pos.x<<','<<m.y<<','<<m.pos.z<<','<<m.yaw<<','<<m.travelPhase<<','<<m.speed<<','<<m.cover<<'\n';
        const bool still=frame==18||frame==69||frame==114;
        rig.renderer.draw(g,v,wall);
        if(n){wchar_t name[24];swprintf_s(name,L"%04d.bmp",frame);if(!rig.renderer.capture((frames/name).wstring()))throw std::runtime_error("Native motion readback failed");}
        if(still){const auto p=rig.dir/("stride-"+std::to_string(frame)+".bmp");if(!rig.renderer.capture(p.wstring()))throw std::runtime_error("Native stride photo readback failed");}
        rig.renderer.present(false);g.world.acknowledge();g.world.effects.clear();g.sounds.clear();
    }
    if(walked<1.5f)throw std::runtime_error("No sustained member travel in the motion study");
    c.span=16;c.elevation=.82f;rig.shoot(g,"section-at-play-distance");
    // Final paired exposure: same light, backing and camera. Remove one
    // patch through normal damage; no art swap or cinematic particle layer.
    // This shell has lost the sheet above the front seats. Verify the
    // opening, then cut the surviving bay behind the centre pillar.
    const V2 front=vehicles[0]+V2{std::cos(wreckYaw),-std::sin(wreckYaw)}*.16f;
    auto& w=g.world;
    Ray down{{front.x,WorldHeight-.1f,front.z},{0,-1,0}};
    const auto peeled=w.cast(down,WorldHeight);
    if(!peeled.hit||peeled.point.y>=w.ground(front)+.60f)throw std::runtime_error("Wreck roof opening has invisible backing");
    const V2 target=front-V2{std::sin(wreckYaw),std::cos(wreckYaw)}*.425f;
    down.origin={target.x,WorldHeight-.1f,target.z};
    const auto intact=w.cast(down,WorldHeight);
    if(!intact.hit||intact.point.y<w.ground(target)+.60f)throw std::runtime_error("No roof backing at the study cut");
    v.screen=Screen::Setup;c.center={vehicles[0].x,w.ground(vehicles[0])+.41f,vehicles[0].z};
    c.span=2.8f;c.elevation=.50f;c.yaw=wreckYaw+.98f;rig.shoot(g,"roof-before-cut");
    w.impact(intact.cellCenter,{0,-1,0},1.45f,Blow::Blast,1741);w.effects.clear();
    const auto known=w.castSurvey(down,WorldHeight),open=w.cast(down,WorldHeight);
    if(!known.hit||std::abs(known.point.y-intact.point.y)>.001f||(open.hit&&open.point.y>=intact.point.y-.05f))
        throw std::runtime_error("The wreck cut failed to open its live sheet independently of the frozen survey");
    rig.shoot(g,"roof-after-cut");
    out<<"  Controlled city curb, seed 17091, wreck seeds 711/712/713. Section #"<<id<<", member 0, walked "<<walked
       <<" units under one accepted Move order. Tracked through 144 presentations at 24/s, 0.5x; live contacts, full-color native 1280x720, no grading or motion interpolation.\n";
    return true;
}
} // namespace fgcheck
