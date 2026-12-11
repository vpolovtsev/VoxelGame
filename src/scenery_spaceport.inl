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
    // A pair of pocket shutters flank the open hatch; the clean bench and
    // the charging rails behind them are visible from the pickup vehicle.
    yard.band(-1.15f,1.02f,2.06f,eave,0,.24f,frame);
    for(float j:{-1.11f,.85f}) {
        yard.band(j,j+.16f,.13f,2.10f,.02f,.22f,Mat::MarkGold);
        yard.band(j,j+.16f,.62f,.83f,-.015f,.09f,frame);
    }
    for(int i=0;i<3;++i)yard.band(-.95f,.85f,2.02f+.15f*i,2.13f+.15f*i,-.035f,.18f,roof);
    // Louver bank recessed into the solid sill below the western glass.
    // The shadow between discrete blades reads from the dolly; no slat
    // extends into the pickup lane or through the actual window aperture.
    yard.band(1.30f,2.39f,.16f,.58f,-.015f,.11f,Mat::Steel);
    for(float sill:{.19f,.38f})yard.band(1.37f,2.32f,sill,sill+.105f,-.052f,.02f,roof);
    p.box(-x,.64f,-.78f,-.44f,.81f,.42f,frame);
    for(float v:{-.68f,.26f})p.box(-1.67f,.13f,v,-.66f,.64f,v+.16f,frame);
    p.box(.58f,.13f,-z+.42f,1.65f,1.10f,-z+.83f,frame);
    // Clear roof lantern rather than a painted skylight. The ribs cross both
    // panes and the low sheet-metal roofs on either side of the monitor.
    p.box(-x,eave,-z,-.65f,eave+.19f,z,roof);
    p.box(.65f,eave,-z,x,eave+.19f,z,roof);
    for(int side:{-1,1}) {
        float u=side*.64f;
        p.box(u-.075f,eave,-z,u+.075f,eave+.60f,z,Mat::Glass);
    }
    p.box(-.65f,eave,-z,.65f,eave+.60f,-z+.16f,skin);
    p.box(-.65f,eave,z-.16f,.65f,eave+.60f,z,skin);
    p.box(-.73f,eave+.60f,-z,.73f,eave+.78f,z,roof);
    for(float v:{-2.56f,-1.30f,0.f,1.30f,2.56f}) {
        p.box(-.75f,eave+.77f,v-.075f,.75f,eave+.91f,v+.075f,frame);
        for(int side:{-1,1}){float u=side*.66f;p.box(u-.085f,eave,v-.075f,u+.085f,eave+.78f,v+.075f,frame);}
    }
    // Folded standing seams on the lower roof sheets and a shallow duct
    // connecting the return box to the monitor on the service side.
    for(int side:{-1,1})for(float z0:{-1.91f,-.64f,.64f,1.91f}){
        float lo=side<0?-2.02f:.75f,hi=side<0?-.75f:2.02f;
        p.box(lo,eave+.16f,z0-.064f,hi,eave+.27f,z0+.064f,frame);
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
        p.pole(foot,leg(i,j,5.84f),.123f,beam);
    }
    for(int n=0;n<4;++n) {
        float a=.28f+1.36f*n,b=a+1.36f;
        for(int side:{-1,1}) {
            int slope=(n%2)?1:-1;
            p.pole(leg(side,slope,a),leg(side,-slope,b),.090f,beam);
            p.pole(leg(slope,side,a),leg(-slope,side,b),.090f,beam);
            p.pole(leg(side,1,b),leg(side,-1,b),.095f,beam);
            p.pole(leg(1,side,b),leg(-1,side,b),.095f,beam);
        }
        if(n==1 || n==3) {
            p.box(-.94f,b-.13f,-.95f,.67f,b+.04f,.95f,cap);
            for(int j:{-1,1}) {
                float v=j*.77f;
                p.pole({-.39f,b-.58f,v},{-.85f,b,v},.095f,beam);
                p.box(-.92f,b+.04f,v-.15f,-.57f,b+.36f,v+.15f,stripe);
                p.box(-.97f,b+.10f,v-.12f,-.86f,b+.30f,v+.12f,Mat::Glass);
            }
        }
    }
    p.box(-.34f,5.75f,-.43f,.34f,6.03f,.43f,beam);
    p.ellipse({0,6.15f,0},{.22f,.27f,.22f},stripe);
}
} // namespace
