namespace {
void commandHouse(Painter& p,float x,float z,Mat mark) {
    // A two-storey masonry operations wing shares a party wall with the lower
    // radio workshop. The entry overhang and all service plant remain on-site.
    constexpr float split=.54f,upper=1.48f,h=2.93f,annex=1.75f;
    Mat concrete=Mat::Concrete,brick=Mat::Brick,steel=Mat::Steel;
    footing(p,x,z);
    Facade front{p,Face::Front,z-.28f,concrete},back{p,Face::Back,-z,brick};
    for(int floor=0;floor<2;++floor) {
        float y=floor*upper,top=floor?h:upper;
        front.bay(-x,-.71f,y,top,1.04f,y+.46f,top-.21f,Light::Paired);
        front.bay(-.71f,split,y,top,floor?.78f:.92f,y+(floor?.35f:0.f),top-.16f,floor?Light::Pane:Light::Open);
        back.bay(-x,-.78f,y,top,.96f,y+.43f,top-.21f,Light::Paired);
        back.bay(-.78f,split,y,top,.56f,y+.54f,top-.22f,Light::Pane);
        Facade{p,Face::Left,-x,brick}.windows(z-.28f,3,y,top,.63f,y+.43f,top-.20f,Light::Paired);
        p.box(-x,y,-z,-x+.34f,top,-z+.31f,brick);
    }
    p.box(-x+1.09f,upper,-z+.20f,split,upper+.16f,z-.42f,concrete);
    p.box(-x+.20f,upper,-z+.20f,-x+1.09f,upper+.16f,-1.32f,concrete);
    p.box(-x+.20f,upper,.60f,-x+1.09f,upper+.16f,z-.42f,concrete);
    for(int i=0;i<8;++i) {
        float y=upper*(i+1)/8,v=.60f-i*.24f;
        p.box(-x+.21f,y-.26f,v-.26f,-x+1.09f,y,v,concrete);
    }
    // Step in section: clerestory slots look out over the workshop roof.
    Facade upperSide{p,Face::Right,split,brick};
    upperSide.windows(z-.28f,3,annex,h,.57f,2.12f,2.68f,Light::Pane);
    p.box(split-.34f,annex,-z,split,h,-z+.31f,brick);
    flatRoof(p,-x,-z,split,z-.26f,h,concrete,concrete,.18f);
    flatRoof(p,split-.17f,-z,x,z-.26f,annex,Mat::RoofSheet,concrete,.15f);
    Facade{p,Face::Right,x,brick}.windows(z-.28f,2,0,annex,.67f,.65f,1.37f,Light::Paired);
    p.box(x-.34f,0,-z,x,annex,-z+.31f,brick);
    // The annex has a recessed dispatch hatch facing the public porch. Its
    // open half looks into the room; the other half can still shed glazing.
    front.bay(split,x,0,annex,1.17f,.65f,1.40f,Light::OpenDoorWithSidelight);
    front.band(split+.23f,x-.22f,.51f,.67f,-.25f,.32f,Mat::Wood);
    front.band(split+.18f,x-.15f,1.42f,1.58f,-.24f,.16f,Mat::RoofSheet);
    back.bay(split,x,0,annex,.78f,0,1.35f,Light::Open);
    // Masonry partition supports the upper facade. Its opening connects both wings.
    upperSide.bay(-z,z-.28f,0,annex,.89f,0,1.32f,Light::Open);
    front.band(-.82f,.65f,1.31f,1.48f,-.28f,.24f,steel);
    // Enamel plates beside the primary doorway and on the radio workshop.
    front.band(.39f,.70f,.86f,1.16f,-.07f,.11f,mark);
    Facade{p,Face::Left,-x,brick}.band(-1.06f,-.65f,1.10f,1.35f,0,.16f,mark);
    rainHead(front,-x+.14f,h+.31f);
    airHandler(p,-1.45f,h+.17f,-1.18f,.45f,.38f);
    p.box(-1.54f,h+.17f,-1.12f,-1.28f,h+.35f,.62f,steel);
    p.box(split+.22f,annex+.17f,-1.15f,split+.62f,annex+.46f,-.74f,concrete);
    V3 mast{split+.41f,annex+.36f,-.96f};
    p.pole(mast,mast+V3{0,2.17f,0},.103f,steel);
    p.pole(mast+V3{-.36f,1.91f,0},mast+V3{.36f,1.91f,0},.097f,steel);
    p.pole(mast+V3{0,1.85f,-.25f},mast+V3{0,1.85f,.25f},.096f,steel);
}

void barracks(Painter& p,float x,float z,Mat mark) {
    float a=x-.16f,b=z-.16f;
    constexpr float h=1.37f;
    Mat brick=Mat::Brick,steel=Mat::Steel;
    footing(p,a,b);
    // Gable/back wall stock is unchanged. Pull the entrance into its span
    // so the eave covers a dry boot porch, entirely within the reserved pad.
    Facade front{p,Face::Front,b-.43f,brick};
    front.bay(-a,-.58f,0,h,.72f,.46f,1.12f,Light::Paired);
    front.bay(-.58f,.58f,0,h,.87f,0,1.15f,Light::Open);
    front.bay(.58f,a,0,h,.72f,.46f,1.12f,Light::Paired);
    Facade{p,Face::Back,-b,brick}.windows(a,3,0,h,.58f,.47f,1.11f,Light::Pane);
    for(int dir:{-1,1})Facade{p,dir>0?Face::Right:Face::Left,dir*a,brick}.windows(b,2,0,h,.57f,.44f,1.12f,Light::Pane);
    Facade lip{p,Face::Front,b,brick};
    lip.band(-a+.13f,a-.13f,1.19f,h,-.06f,.13f,Mat::Wood);
    for(float u:{-a+.33f,a-.33f})lip.band(u-.09f,u+.09f,.12f,1.24f,-.05f,.13f,Mat::Wood);
    front.band(-a+.24f,-.60f,.36f,.52f,-.35f,.04f,Mat::Wood);
    for(float u:{-a+.36f,-.75f})front.band(u-.08f,u+.08f,.12f,.40f,-.30f,-.09f,steel);
    // Canvas stretched over purlins on a brick knee wall; retains the weaker,
    // combustible roof fabric distinct from the masonry or steel facilities.
    if(p.cap){
    gableRoof(p,a,b,h,.40f,.16f,true,Mat::Fabric,brick);
    for(float u:{-.92f,.92f}) {
        p.pole({u,h-.05f,-b+.09f},{u,h+b*.40f,0},.105f,steel);
        p.pole({u,h+b*.40f,0},{u,h-.05f,b-.09f},.105f,steel);
    }
    }
    p.box(-1.42f,h-.05f,-.88f,-1.15f,2.21f,-.59f,steel);
    p.box(-1.45f,2.16f,-.92f,-1.11f,2.34f,-.55f,steel);
    front.band(.40f,.76f,.87f,1.12f,-.07f,.11f,mark);
    front.band(-.59f,.59f,1.15f,1.32f,-.03f,.13f,steel);
}

void motorPool(Painter& p,float x,float z,Mat mark) {
    constexpr float h=1.88f,rise=.46f;
    Mat brick=Mat::Brick,steel=Mat::Steel;
    footing(p,x,z);
    Facade front{p,Face::Front,z,brick},back{p,Face::Back,-z,brick};
    Facade inset{p,Face::Front,z-.41f,brick};
    inset.bay(-x,1.02f,0,h,2.34f,0,1.51f,Light::Open);
    // Steel-framed recess under the roof, with the door coiled up inside it.
    // The flush personnel entrance stays separate from the vehicle opening.
    p.box(.82f,.12f,z-.42f,1.02f,h,z,brick);
    front.band(-x,1.02f,1.64f,h,0,.21f,steel);
    front.bay(1.02f,x,0,h,.62f,0,1.26f,Light::Open);
    inset.band(-x+.16f,.87f,1.44f,1.76f,-.10f,.19f,steel);
    front.band(1.05f,1.37f,1.28f,1.55f,0,.17f,mark);
    back.windows(x,3,0,h,.62f,.88f,1.54f,Light::Paired);
    for(int dir:{-1,1})Facade{p,dir>0?Face::Right:Face::Left,dir*x,brick}.windows(z,2,0,h,.66f,.71f,1.48f,Light::Paired);
    // Two asymmetric north-light bays over an open clear-span workshop.
    if(p.cap){
    p.columns(-x,-z,x,z,[&](int ix,int iz,float u,float v){
        float t=(u<0?u+x:u)/x,deck=h+rise*t;
        if(std::abs(v)>z-.27f || u>x-.20f)p.span(ix,iz,h,deck,brick);
        else if(u>-.20f && u<0)p.span(ix,iz,h,deck,Mat::Glass);
        p.span(ix,iz,deck,deck+.18f,Mat::RoofSheet);
    });
    float slope=rise/x;
    for(float l:{-x,0.f}) {
        p.sheet(l,-z,l+x,z,h,slope,0,.18f,Mat::RoofSheet);
        for(float v:{-z,z-.27f})p.ramp(l,v,l+x,v+.27f,h,h,h+rise,true,brick);
    }
    p.ramp(-.20f,-z+.27f,0,z-.27f,h,h+rise-.20f*slope,h+rise,true,Mat::Glass);
    p.ramp(x-.20f,-z+.27f,x,z-.27f,h,h+rise-.20f*slope,h+rise,true,brick);
    }
    for(float v:{-1.04f,0.f,1.04f})p.box(-.19f,h-.01f,v-.075f,.07f,h+rise+.12f,v+.075f,steel);
    p.box(1.15f,.12f,-1.45f,x-.19f,.68f,-.96f,steel);
    // A suspended extraction hood connects the stack to the work surface.
    // Boxes are clipped by each fabric lift; none of this is a prop overlay.
    p.box(x-.71f,1.23f,-1.50f,x-.16f,1.40f,-.91f,steel);
    p.box(x-.54f,1.40f,-1.32f,x-.27f,h,-1.03f,steel);
    p.box(x-.54f,h-.02f,-1.32f,x-.27f,2.82f,-1.03f,steel);
}

void airfield(Painter& p,float x,float z,Mat mark) {
    Mat steel=Mat::Steel,concrete=Mat::Concrete;
    p.box(-x,-.29f,-z,x,.14f,z,concrete);
    // Interrupted paint boxes on the apron, only one cell deep. No barriers
    // around the deck: the middle and its entire east approach stay clear.
    for(int sx:{-1,1})for(int sz:{-1,1}) {
        float u=.63f+sx*.97f,v=sz*1.18f;
        p.box(u-.075f+(sx<0?0.f:-.37f),.12f,v-.07f,u+.075f+(sx<0?.37f:0.f),.22f,v+.07f,Mat::MarkGold);
        p.box(u-.075f,.12f,v-.07f+(sz<0?0.f:-.36f),u+.075f,.22f,v+.07f+(sz<0?.36f:0.f),Mat::MarkGold);
    }
    // Slim operations cabin along one edge. The cantilever shading the strip
    // of control-room glass is neutral sheet metal, not a team-coloured roof.
    float l=-x+.14f,r=-x+1.39f,near=-z+.20f,far=.48f;
    p.box(l,.14f,near,r,1.55f,near+.23f,concrete);
    p.box(l,.14f,near,l+.22f,1.55f,far,steel);
    Facade{p,Face::Front,far,steel,.24f}.bay(l,r,.14f,1.55f,.69f,.14f,1.32f,Light::Open);
    Facade{p,Face::Right,r,steel,.26f}.bay(near,far,.14f,1.55f,1.68f,.72f,1.39f,Light::Paired);
    p.box(l-.09f,1.52f,near-.08f,r+.20f,1.70f,far+.16f,Mat::RoofSheet);
    p.box(l+.17f,1.69f,near+.23f,l+.53f,1.95f,near+.62f,steel);
    if(p.cap)p.pole({l+.35f,1.69f,far-.22f},{l+.35f,2.39f,far-.22f},.099f,steel);
    p.box(l+.06f,.85f,far-.12f,l+.34f,1.10f,far+.06f,mark);
}

void bunker(Painter& p,float x,float z,Mat mark) {
    Mat wall=Mat::Concrete;
    footing(p,x,z);
    Facade front{p,Face::Front,z,wall};
    front.bay(-x,-.52f,0,1.06f,.41f,.65f,.91f,Light::Open);
    front.bay(-.52f,.52f,0,1.06f,.77f,0,.95f,Light::Open);
    front.bay(.52f,x,0,1.06f,.41f,.65f,.91f,Light::Open);
    Facade{p,Face::Back,-z,wall}.windows(x,2,0,1.06f,.64f,.65f,.91f,Light::Open);
    for(int dir:{-1,1})Facade{p,dir>0?Face::Right:Face::Left,dir*x,wall}.windows(z,2,0,1.06f,.62f,.65f,.91f,Light::Open);
    p.box(-x,1.06f,-z,x,1.25f,z,wall);
    p.box(-x+.18f,1.24f,-z+.18f,x-.18f,1.40f,z-.18f,wall);
    p.box(-.47f,1.39f,-.43f,.31f,1.54f,.19f,Mat::Steel);
    front.band(x-.49f,x-.15f,.32f,.58f,0,.19f,mark);
}
} // namespace
