namespace {
// A pressed panel with parallel edges, such as a raked windscreen or a door
// on its hinge. Use the same three half axes for the cells and the shell.
template<bool corner=false>
void civilPanel(Painter& p,V3 c,V3 a,V3 b,V3 d,Mat m,CivicInk ink=CivicInk::None,V3 visible={1,1,1},uint8_t stock=0) {
    if(!corner&&(visible.x!=1||visible.y!=1||visible.z!=1)){
        p.hull(ShellShape::backedBox(visible),c,a,b,d,m,ink,stock);return;
    }
    V3 u=cross(b,d),v=cross(d,a),n=cross(a,b);float signedDet=dot(a,u),det=std::abs(signedDet);
    V3 r{std::abs(a.x)+std::abs(b.x)+std::abs(d.x),std::abs(a.y)+std::abs(b.y)+std::abs(d.y),std::abs(a.z)+std::abs(b.z)+std::abs(d.z)};
    p.volume(c-r,c+r,[=](float x,float y,float z){
        V3 q=V3{x,y,z}-c;
        float qa=dot(q,u),qc=dot(q,n);
        return std::abs(qa)<=det && std::abs(dot(q,v))<=det && std::abs(qc)<=det &&
               (!corner || (qa+qc)*signedDet<=0)?m:Mat::Air;
    });
    p.hull(corner?3.f:0.f,c,a,b,d,m,ink,stock);
}
float localGrade(const Painter& p,float x,float z) {return p.w.ground(p.f.world(x,z))-p.floor;}

// Stamped steel is crowned across its width and narrows towards the valances.
// Each shoulder is one sheared, pressed strip. Full-width backing under the
// centre seam keeps the crease continuous without a triangle-only support gap.
void coachSkin(Painter& p,float z0,float z1,float w0,float w1,float y0,float y1,
               float thick,float crown,Mat m,CivicInk finish) {
    const float shoulder=.40f*std::min(w0,w1),flat=std::max(w0,w1)-shoulder+.015f;
    auto strip=[&](float x0,float x1,float halfWidth,float incline,float lift){
        civilPanel(p,{(x0+x1)*.5f,(y0+y1-thick)*.5f+lift,(z0+z1)*.5f},
                   {halfWidth,incline,0},{0,thick*.5f,0},{(x1-x0)*.5f,(y1-y0)*.5f,(z1-z0)*.5f},m,finish);
    };
    for(int s:{-1,1}){
        strip(s*(w0-shoulder-.5f*flat),s*(w1-shoulder-.5f*flat),.5f*flat,0,crown);
        strip(s*(w0-.5f*shoulder),s*(w1-.5f*shoulder),.5f*shoulder,-s*.5f*crown,.5f*crown);
    }
}

#include "scenery_wreck.inl"

void roadsideCar(Painter& p,bool wreck,uint32_t seed) {
    if(wreck){burntRoadsideShell(p,seed);return;}
    const int model=seed%3u; // short hatch, long estate, high-roof courier
    bool van=model==2,ajar=seed&4u;
    float tail=model==0?-1.08f:-1.27f,nose=van?1.24f:1.18f;
    float width=van?.54f:.49f, rearAxle=tail+.39f,frontAxle=nose-.39f;
    constexpr Mat steel=Mat::Steel,soot=Mat::Char;
    constexpr Mat enamels[]={Mat::MarkBlue,Mat::RoofSheet,Mat::MarkGreen,Mat::MarkRed,Mat::Steel};
    Mat paint=enamels[(seed/3u)%std::size(enamels)];
    constexpr auto finish=CivicInk::Enamel;
    float belt=.48f,back=tail+.20f,front=van?.78f:.55f;
    // The pan is set between the tyres. Occupancy behind a missing wheel or
    // an open door is the narrow sill/floor, not a solid silhouette box.
    p.box(-width+.18f,.14f,tail+.06f,width-.18f,.32f,nose-.05f,steel);
    for(float axle:{rearAxle,frontAxle})
        p.box(-width+.05f,.12f,axle-.10f,width-.05f,.26f,axle+.10f,steel);
    for(int s:{-1,1}) {
        float x=s*(width-.09f), wheelX=s*(width-.055f);
        for(float axle:{rearAxle,frontAxle}) {
            float y=localGrade(p,wheelX,axle)+.172f;
            p.ellipse({wheelX,y,axle},{.099f,.194f,.201f},soot,CivicInk::Wheel);
            // The bearing extends inward into the wheel. Keep its visible outer
            // face fixed, while giving the recessed steel a real axial backing.
            p.ellipse({wheelX+s*.025f,y,axle},{.105f,.112f,.112f},steel,CivicInk::Wheel);
        }
        p.box(x-.09f,.22f,rearAxle+.23f,x+.09f,.35f,frontAxle-.23f,steel);
    }
    // Continuous shoulders bridge the wheel arches; the front door leaf is
    // built off-axis when open. Sloping hood reflects the nose-down silhouette.
    coachSkin(p,tail,back+.14f,width-.075f,width,.403f,belt,.147f,.037f,paint,finish);
    const float hoodStart=front-.04f,crease=nose-.245f;
    coachSkin(p,hoodStart,crease,width,width-.032f,belt+.02f,.427f,.145f,.046f,paint,finish);
    coachSkin(p,crease,nose-.025f,width-.032f,width-.081f,.427f,.362f,.133f,.033f,paint,finish);
    for(int s:{-1,1}) {
        float x=s*(width-.075f);
        p.box(x-.075f,.31f,back,x+.075f,belt+.012f,-.24f,paint,finish);
        if(ajar && s>0) {
            V3 half={-.22f,0,.39f},hinge={width-.035f,.412f,front-.08f};
            V3 latch=hinge-half*2.f,side={.079f,0,.045f};
            civilPanel(p,(latch+hinge)*.5f,half,{0,.14f,0},side,paint,finish);
            p.pole(latch+V3{0,.12f,0},latch+V3{0,.46f,0},.103f,steel);
            p.pole(latch+V3{0,.46f,0},hinge+V3{0,.37f,-.08f},.103f,steel);
        } else p.box(x-.075f,.29f,-.228f,x+.075f,belt,front,paint,finish);
        if(!(ajar&&s>0)){
            p.box(x+s*.022f-.055f,.418f,-.166f,x+s*.022f+.055f,.478f,-.024f,steel);
            p.ellipse({s*(width+.025f),belt+.064f,front-.114f},{.120f,.067f,.099f},paint,finish);
        }
    }
    float high=van?1.15f:model==1?.845f:.79f;
    float topFront=front-(van?.31f:.33f),topBack=back+(model==0?.28f:.15f),w=width-.085f;
    for(int s:{-1,1}) {
        // The end of a pressed glazing pillar terminates under the roof
        // flange; a capsule end here leaves four round knobs on an intact car.
        auto pillar=[&](float z0,float z1){
            V3 foot={s*(width-.067f),belt-.024f,z0};
            V3 tip={s*(w-.054f),high+.008f,z1};
            civilPanel(p,(foot+tip)*.5f,{.071f,0,0},(tip-foot)*.5f,{0,0,.075f},paint,finish);
        };
        pillar(back+.05f,topBack+.054f);
        pillar(front-.04f,topFront-.049f);
        float split=-.235f,rise=(high-belt)*.5f;
        auto bay=[&](float a,float b,Mat m,CivicInk ink=CivicInk::None){
            civilPanel(p,{s*(width-.074f),(belt+high)*.5f,(a+b)*.5f},{s*.073f,0,0},
                       {-s*.023f,rise,0},{0,0,(b-a)*.5f},m,ink);
        };
        bay(topBack+.035f,split-.077f,van?paint:Mat::Glass,van?finish:CivicInk::None);
        bay(split-.077f,split+.077f,steel);
        if(!(ajar && s>0))bay(split+.077f,topFront-.025f,Mat::Glass);
    }
    auto screen=[&](float lo,float hi,Mat m,CivicInk ink=CivicInk::None) {
        civilPanel(p,{0,(belt+high)*.5f,(lo+hi)*.5f},{w-.027f,0,0},
                   {0,(high-belt)*.5f,(hi-lo)*.5f},{0,0,.114f},m,ink);
    };
    screen(front,topFront,Mat::Glass);screen(back,topBack,van?paint:Mat::Glass,van?finish:CivicInk::None);
    coachSkin(p,topBack-.036f,topFront+.045f,w-.012f,w-.035f,high+.028f,high+.018f,.135f,.048f,paint,finish);
    // Seat backs remain behind the glazing even if both sides get shot out.
    for(float x:{-.20f,.20f})p.box(x-.14f,.30f,-.18f,x+.14f,belt+.07f,-.015f,Mat::Fabric);
    if(van)civilPanel(p,{0,(belt+high)*.5f,(back+topBack)*.5f-.065f},{.077f,0,0},
                      {0,(high-belt)*.5f,(topBack-back)*.5f},{0,0,.096f},steel);
    else if(model==1)for(int s:{-1,1})p.box(s*.31f-.069f,high+.09f,topBack+.07f,s*.31f+.069f,high+.23f,topFront-.09f,steel);
    for(int s:{-1,1}) {
        float x=s*(width-.16f);
        civilPanel(p,{x,.365f,nose-.058f},{.128f,0,-s*.033f},{0,.066f,-.025f},{0,0,.075f},Mat::Glass,CivicInk::Lens);
        p.box(x-.084f,.37f,tail-.015f,x+.084f,.51f,tail+.13f,Mat::MarkRed);
    }
    p.box(-.205f,.231f,nose-.141f,.205f,.346f,nose+.009f,soot);
    p.box(-.115f,.248f,nose-.054f,.115f,.325f,nose+.036f,Mat::Steel);
    p.box(-width+.096f,.165f,nose-.126f,width-.096f,.282f,nose+.02f,soot);
}

void busStop(Painter& p,uint32_t seed) {
    constexpr Mat steel=Mat::Steel,blue=Mat::MarkBlue;
    for(float x:{-1.025f,1.025f}) {
        p.box(x-.145f,-.25f,-.55f,x+.145f,.12f,-.24f,Mat::Concrete);
        formedBar(p,{x,.87f,-.395f},{.10f,.79f,.10f},{.5f,1,.5f},steel);
        civilPanel(p,{x,1.52f,-.0075f},{.092f,0,0},{0,.080f,0},{0,.21f,.3875f},
                   steel,CivicInk::None,{.5625f,.625f,1});
    }
    p.box(-1.015f,.36f,-.49f,.98f,1.53f,-.33f,Mat::Glass);
    p.box(-1.11f,.38f,-.38f,-.95f,1.49f,.26f,Mat::Glass);
    formedBar(p,{0,.358f,-.405f},{1.10f,.079f,.108f},{1,.625f,.625f},steel);
    formedBar(p,{0,1.50f,-.397f},{1.085f,.081f,.088f},{1,.5625f,.625f},steel);
    // Sloping sheet drains behind the bench. Header and separate route flag
    // face the kerb; leave enough headroom and a genuinely open boarding side.
    civilPanel(p,{0,1.72f,-.005f},{1.17f,0,0},{0,.078f,0},{0,.085f,.60f},Mat::RoofSheet,
               CivicInk::None,{1,.6875f,1});
    // Folded rear gutter; runoff is behind the bench, not over the reader.
    formedBar(p,{0,1.625f,-.603f},{1.17f,.085f,.082f},{1,.8125f,.8125f},steel);
    p.hull(ShellShape::backedBox({1,1,.25f}),{0,1.71f,.602f},{1.17f,0,0},
           {0,.084f,0},{0,0,.089f},blue,Painter::Ink::Transit);
    // The raked legs continue up behind the two back slats. Each carries
    // one cross-arm below the seat. No pedestal or full seat-width plinth.
    for(float x:{-.58f,.48f}){
        formedBar(p,{x,.020f,-.165f},{.119f,.078f,.113f},{1,.3125f,1},steel);
        p.hull(ShellShape::backedBox({.5f,1,.5f}),{x,.31f,-.232f},{.087f,0,0},
               {0,.435f,-.071f},{0,0,.088f},steel);
        formedBar(p,{x,.352f,-.045f},{.084f,.078f,.224f},{.5625f,.375f,1},steel);
    }
    for(float z:{-.186f,-.025f,.136f})
        formedBar(p,{-.045f,.398f,z},{.785f,.074f,.079f},{1,.25f,.6875f},Mat::Wood);
    for(float y:{.550f,.709f})
        p.hull(ShellShape::backedBox({1,.6875f,.25f}),{-.045f,y,-.236f-.16f*(y-.55f)},
               {.785f,0,0},{0,.080f,-.013f},{0,0,.085f},Mat::Wood);
    // Short return facing the kerb, clamped to the nose of the windscreen.
    // A standing reader is out of the boarding gap and the pole timetable
    // is still visible on the opposite end. No support across that gap.
    formedBar(p,{-1.025f,.87f,.207f},{.093f,.825f,.093f},{.5f,1,.5f},steel);
    printTray(p,{-.836f,1.015f,.266f},.624f,.832f,
              (mix(seed)&1u)?StreetPrint::Market:StreetPrint::Ferry,steel);
    // Enamel flag and timetable are single slim plates on the same mast.
    // Keep the pictogram, not a second block attached to the flag's face.
    formedBar(p,{1.52f,.707f,.146f},{.094f,.907f,.094f},{.3125f,1,.3125f},steel);
    p.hull(ShellShape::backedBox({1,1,.1875f}),{1.52f,1.57f,.186f},{.182f,0,0},
           {0,.125f,0},{0,0,.089f},Mat::MarkGold,Painter::Ink::Bus);
    p.hull(ShellShape::backedBox({1,1,.25f}),{1.52f,.945f,.186f},{.16f,0,0},
           {0,.210f,0},{0,0,.089f},steel,Painter::Ink::Timetable);
}

void refuse(Painter& p,Dice& rng) {
    Mat bin=rng.next()<.55f?Mat::MarkGreen:Mat::Steel;
    // A wheeled bin with overhanging lid and a recessed toe; knotted sacks
    // slump against it rather than being scattered uniformly down a street.
    for(float x:{-.40f,-.07f})p.ellipse({x,.085f,-.16f},{.09f,.125f,.12f},Mat::Char);
    p.box(-.46f,-.13f,-.18f,-.015f,.52f,.22f,bin);
    p.box(-.51f,.23f,-.235f,.04f,.64f,.255f,bin);
    p.box(-.54f,.61f,-.27f,.075f,.76f,.285f,Mat::Char);
    p.ellipse({.345f,.178f,.075f},{.31f,.30f,.265f},Mat::Char);
    p.ellipse({.40f,.428f,.10f},{.135f,.10f,.112f},Mat::Fabric);
    if(rng.next()<.52f)p.ellipse({.17f,.095f,-.245f},{.235f,.205f,.207f},Mat::Fabric);
}
void crateStack(Painter& p,Dice& rng) {
    // Open produce crate, carried on skids. A second, smaller box is set down
    // against the end, under the rim, leaving the top unmistakably hollow.
    for(float z:{-.23f,.22f})p.box(-.62f,-.20f,z-.08f,.23f,.125f,z+.08f,Mat::Wood);
    p.box(-.61f,.105f,-.33f,.22f,.24f,.33f,Mat::Wood);
    for(float z:{-.27f,.27f})p.box(-.61f,.235f,z-.07f,.22f,.54f,z+.07f,Mat::Wood);
    for(float x:{-.55f,.16f})p.box(x-.072f,.235f,-.20f,x+.072f,.49f,.20f,Mat::Wood);
    float h=.30f+.13f*rng.next();p.box(.24f,-.13f,-.28f,.69f,h,.21f,Mat::Fabric);
    p.box(.41f,h-.04f,-.29f,.55f,h+.091f,.22f,Mat::Wood);
}

// A live twig is much thinner than the cells which let it burn, snap and
// support leaves. Keep the wood controls but show the actual shoot in them;
// thick round poles made low heath look like logs next to a person's boots.
void brushShoot(Painter& p,V3 root,V3 tip,float gauge){
    const V3 run=tip-root,across=norm(cross(run,{0,1,0})),depth=norm(cross(across,run));
    constexpr float backing=.085f;
    civilPanel(p,(root+tip)*.5f,across*backing,run*.5f,depth*backing,Mat::Wood,
               CivicInk::None,{gauge,1,gauge});
}

void vergeBush(Painter& p,Dice& rng,Prop k) {
    // Several shoots rise from each stool at grade. No elevated tree canopy
    // or single pole trunk: flail-cut hedgerow, prostrate heath, saltbush fan.
    bool hedge=k==Prop::Hedge,dry=k==Prop::Saltbush;
    int stools=hedge?4:2;float phase=rng.next()*2*Pi;
    for(int i=0;i<stools;++i) {
        float x=hedge?-.99f+.66f*i:-.31f+.61f*i,z=.105f*rng.sym();
        float g=localGrade(p,x,z);V3 foot{x,g-.15f,z};
        for(int j=0;j<3;++j) {
            float a=phase+2.10f*j+1.48f*i+.21f*rng.sym();
            float r=hedge?.25f:dry?.37f:.40f,h=(hedge?.61f:dry?.31f:.25f)+.13f*rng.next();
            V3 bud=V3{x,g,z}+outward(a,r,h);
            brushShoot(p,foot,bud,hedge?.375f:.25f);
            V3 fork=foot+(bud-foot)*(.57f+.06f*j);
            V3 tip=bud+outward(a+(j%2?.85f:-.85f),dry?.20f:.145f,dry?.13f:.072f);
            brushShoot(p,fork,tip,.125f);
            if(dry && j==0) {
                brushShoot(p,bud,bud+outward(a,.17f,.26f),.1875f);
                p.ellipse(bud+outward(a+.77f,.13f,.035f),{.235f,.17f,.20f},Mat::Leaf);
            } else crownLobe(p,bud,a,hedge?.52f:.45f,hedge?.42f:.28f,hedge?.45f:.248f,hedge?.02f:-.065f,rng.next());
        }
    }
}
} // namespace
