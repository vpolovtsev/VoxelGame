// Surveyed civic infrastructure. All glass, shutters, platforms and truss members
// occupy the same destructible lattice as the other map props. Local -X is the yard.
namespace {
void payloadHall(Painter& p) {
    constexpr float x=2.04f,z=2.66f,eave=2.62f;
    constexpr Mat frame=Mat::Steel, skin=Mat::Plaster, roof=Mat::RoofSheet;
    footing(p,x,z);
    Facade yard{p,Face::Left,-x,skin,.21f}, east{p,Face::Right,x,skin,.23f};
    east.windows(z,4,0,eave,.80f,.62f,2.32f,Light::Paired);
    for(int end:{-1,1}) {
        Facade gable{p,end>0?Face::Front:Face::Back,end*z,skin,.23f};
        gable.bay(-x,-.27f,0,eave,1.46f,.59f,2.30f,Light::Paired);
        gable.bay(-.27f,.82f,0,eave,.80f,.13f,1.65f,Light::OpenDoorWithSidelight);
        gable.bay(.82f,x,0,eave,.84f,.59f,2.30f,Light::Pane);
        gable.band(-x,x,1.68f,1.83f,.02f,.17f,frame);
    }
    yard.bay(-z,-1.15f,0,eave,1.13f,.63f,2.28f,Light::Paired);
    yard.bay(1.02f,z,0,eave,1.24f,.63f,2.28f,Light::Paired);
    // The pickup looks through the two striped jambs to the clean bench.
    yard.band(-1.15f,1.02f,2.06f,eave,.125f,.28f,frame);
    for(float j:{-1.11f,.85f}) {
        yard.band(j,j+.16f,.13f,2.12f,.02f,.22f,Mat::MarkGold);
        civilPanel(p,{-x+.067f,.732f,j+.08f},{.082f,0,0},{0,.102f,0},{0,.073f,.08f},frame);
    }
    // The wound sheet sits inside the header pocket, between the jambs.
    barrel(p,{-x+.13f,2.24f,-.05f},{0,0,1},.927f,.18f,roof);
    formedBar(p,{-x+.053f,2.472f,-.05f},{.092f,.092f,1.105f},{1,.6875f,1},Mat::MarkGold);
    // Louver bank recessed into the solid sill below the western glass.
    // The shadow between discrete blades reads from the dolly; no slat
    // extends into the pickup lane or through the actual window aperture.
    yard.band(1.30f,2.39f,.16f,.58f,-.015f,.11f,Mat::Steel);
    for(float sill:{.19f,.38f})yard.band(1.37f,2.32f,sill,sill+.105f,-.052f,.02f,roof);
    p.box(-x,.64f,-.78f,-.44f,.81f,.42f,frame);
    for(float v:{-.68f,.26f})p.box(-1.67f,.13f,v,-.66f,.64f,v+.16f,frame);
    p.box(.58f,.13f,-z+.42f,1.65f,1.10f,-z+.83f,frame);
    // A long strip light over the workbench and a high, glazed monitor.
    // The cap drains to the service side. Its folded ribs and the tops of
    // the glazing follow the same slope, including on the two end frames.
    constexpr float stripLeft=-1.758f,stripRight=-.948f;
    p.box(-x,eave,-z,stripLeft,eave+.19f,z,roof);
    p.box(stripLeft,eave+.027f,-z,stripRight,eave+.217f,z,Mat::Glass);
    p.box(stripRight,eave,-z,-.65f,eave+.19f,z,roof);
    for(float u:{stripLeft,stripRight})
        formedBar(p,{u,eave+.225f,0},{.083f,.078f,z},{1,.5f,1},frame);
    p.box(.65f,eave,-z,x,eave+.19f,z,roof);
    auto level=[](float u){return eave+.57f-.128f*u;};
    for(int side:{-1,1}) {
        float u=side*.64f;
        p.box(u-.075f,eave,-z,u+.075f,level(u)+.013f,z,Mat::Glass);
        float v=side*(z-.08f);
        civilPanel(p,{0,eave+.25f,v},{.65f,-.0832f,0},{0,.335f,0},{0,0,.08f},skin);
    }
    pitchedPanel(p,-.73f,-z,.73f,z,level(-.73f),-.128f,0,.161f,roof);
    for(float v:{-2.56f,-.86f,.86f,2.56f}) {
        civilPanel(p,{0,level(0)+.195f,v},{.75f,-.096f,0},{0,.078f,0},{0,0,.081f},
                   frame,CivicInk::None,{1,.5f,.625f});
        for(int side:{-1,1}){
            float u=side*.66f;
            p.box(u-.085f,eave,v-.075f,u+.085f,level(u)+.165f,v+.075f,frame);
            formedBar(p,{side*1.38f,eave+.237f,v},{.64f,.079f,.078f},{1,.6875f,.5625f},frame);
        }
    }
    p.box(1.11f,eave+.19f,-1.04f,1.45f,eave+.44f,.83f,frame);
    p.box(.71f,eave+.19f,.62f,1.45f,eave+.44f,.89f,roof);
    airHandler(p,1.32f,eave+.19f,-1.53f,.44f,.58f);
}

void launchTower(Painter& p) {
    constexpr Mat beam=Mat::Steel, stripe=Mat::MarkGold, cap=Mat::RoofSheet;
    // The taper, hollow sides and paired projecting light cradles read from
    // the normal command camera even when there is no vehicle at the pad.
    auto leg=[](int x,int z,float h){return V3{x*(.60f-.039f*h),h,z*(.88f-.047f*h)};};
    for(int i:{-1,1})for(int j:{-1,1}) {
        V3 foot=leg(i,j,0);
        p.box(foot.x-.25f,-.34f,foot.z-.25f,foot.x+.25f,.28f,foot.z+.25f,Mat::Concrete);
        p.pole(foot,leg(i,j,5.96f),.123f,beam);
    }
    // A single vertical service riser behind the open lattice. At the
    // landings the deck itself ties the four legs; don't bury a second
    // perimeter of crossbars in the sheet.
    roofDrum(p,.176f,.298f,-.16f,5.89f,.149f,cap);
    for(int n=0;n<4;++n) {
        float a=.28f+1.36f*n,b=a+1.36f;
        const bool landing=(n&1)!=0;
        const int slope=landing?1:-1;
        for(int side:{-1,1}) {
            // Flat web faces catch a separate highlight on each run of
            // the zigzag; their full-width backing follows the taper.
            V3 foot=leg(side,slope,a),head=leg(side,-slope,b);
            civilPanel(p,(foot+head)*.5f,{.091f,0,0},{0,.112f,0},(head-foot)*.5f,
                       beam,CivicInk::None,{.625f,.8125f,1});
            foot=leg(slope,side,a);head=leg(-slope,side,b);
            civilPanel(p,(foot+head)*.5f,(head-foot)*.5f,{0,.125f,0},{0,0,.091f},
                       beam,CivicInk::None,{1,.8125f,.625f});
            if(!landing){
                p.pole(leg(side,1,b),leg(side,-1,b),.095f,beam);
                p.pole(leg(1,side,b),leg(-1,side,b),.095f,beam);
            }
        }
        if(landing) {
            p.box(-.94f,b-.13f,-.95f,.67f,b+.04f,.95f,cap);
            for(int j:{-1,1}) {
                float v=j*.77f;
                p.pole({-.39f,b-.58f,v},{-.85f,b,v},.095f,beam);
                // The glazed mouths of the pair rake down towards the yard.
                civilPanel(p,{-.725f,b+.197f,v},{.132f,0,0},{-.033f,.163f,0},{0,0,.15f},stripe);
                civilPanel(p,{-.874f,b+.197f,v},{.07f,0,0},{-.025f,.121f,0},{0,0,.118f},
                           Mat::Glass,CivicInk::None,{.5f,1,1});
                V3 start{-.67f,b+.31f,v},end=leg(1,j,b+.31f);
                civilPanel(p,(start+end)*.5f,(end-start)*.5f,{0,.079f,0},{0,0,.085f},
                           stripe,CivicInk::None,{1,.5f,.5f});
            }
            formedBar(p,{-.666f,b+.31f,0},{.082f,.079f,.704f},{.5f,.5f,1},stripe);
        }
    }
    p.box(-.34f,5.75f,-.43f,.34f,6.03f,.43f,beam);
    roofDrum(p,0,0,6.02f,6.32f,.204f,stripe);
    formedBar(p,{0,6.355f,0},{.255f,.076f,.255f},{1,.5625f,1},beam);
}
} // namespace
