namespace {
// A pale offset reflector and the dark circular rear mounting stand clear
// of both the stair light and the plant. Its bracket comes off the low rim.
void roofAerial(Painter& p,float deck,Mat mark) {
    constexpr Mat steel=Mat::Steel;
    const V3 face=norm(V3{-.48f,.78f,.54f}),across=norm(cross({0,1,0},face)),up=cross(face,across);
    const V3 center{-.275f,deck+.72f,1.111f},pivot=center-face*.187f;
    roofDrum(p,pivot.x,pivot.z,deck,deck+.156f,.253f,steel);
    roofDrum(p,pivot.x,pivot.z,deck+.156f,pivot.y,.117f,steel);
    barrel(p,pivot,face,.114f,.279f,steel);
    barrel(p,center,face,.084f,.578f,steel,CivicInk::Enamel);
    const V3 rim=center-up*.477f+face*.058f,tip=center+face*.422f;
    p.hull(ShellShape::backedBox({.375f,1,.375f}),(rim+tip)*.5f,
           across*.092f,(tip-rim)*.5f,face*.099f,steel);
    barrel(p,tip,face,.108f,.108f,mark,CivicInk::Enamel);
}

// The command house is installed complete. Its stair light, plant and mast
// can use continuous sections; on the other sites these belong to p.cap only.
void commandRoof(Painter& p,float x,float back,float right,float front,float h) {
    constexpr Mat slab=Mat::Concrete,steel=Mat::Steel;
    constexpr float l=-2.02f,r=-.98f,b=-.38f,f=1.29f;
    float deck=h+.17f,lip=deck+.18f;
    // Four pours leave a real opening above the return of the stair.
    p.box(-x,h,back,right,deck,b,slab);
    p.box(-x,h,f,right,deck,front,slab);
    p.box(-x,h,b,l,deck,f,slab);
    p.box(r,h,b,right,deck,f,slab);
    parapet(p,-x,back,right,front,h,slab,.18f);
    for(float v:{back+.10f,front-.10f})
        formedBar(p,{(right-x)*.5f,lip+.02f,v},{(x+right)*.5f,.074f,.10f},{1,.375f,1},steel);
    for(float u:{-x+.10f,right-.10f})
        formedBar(p,{u,lip+.02f,(back+front)*.5f},{.10f,.074f,(front-back)*.5f-.20f},{1,.375f,1},steel);

    // Raked wire-glass lights, with a stepped steel curb on the high side.
    float low=deck+.15f,high=deck+.54f,slope=(high-low)/(r-l);
    p.box(l,h,b,l+.15f,low+.02f,f,steel);
    p.box(r-.15f,h,b,r,high,f,steel);
    for(float v:{b,f-.15f}) {
        p.columns(l,v,r,v+.15f,[&](int ix,int iz,float u,float){
            p.span(ix,iz,h,low+(u-l)*slope,steel);
        });
        p.ramp(l,v,r,v+.15f,h,low,high,true,steel);
    }
    pitchedPanel(p,l,b,r,f,low,slope,0,.15f,Mat::Glass);
    for(float v:{b+.08f,(b+f)*.5f,f-.08f})
        p.hull(ShellShape::backedBox({1,.5f,.5f}),{(l+r)*.5f,(low+high)*.5f+.17f,v},
               {(r-l)*.5f,(high-low)*.5f,0},{0,.076f,0},{0,0,.080f},steel);
    formedBar(p,{r-.06f,high+.142f,(b+f)*.5f},{.096f,.086f,(f-b)*.5f},
              {1,.875f,1},steel);

    // Take the duct off the side, clear of the front coil. Two bright
    // joint sleeves pick out the elbow and the drop back through the deck.
    airHandler(p,-1.45f,deck,-1.18f,.45f,.38f);
    p.box(-1.01f,deck,-1.31f,-.21f,deck+.24f,-1.05f,steel);
    p.box(-.48f,deck,-1.05f,-.21f,deck+.24f,.18f,steel);
    p.box(-.56f,deck,.14f,-.13f,deck+.31f,.53f,steel);
    for(float v:{-.92f,-.12f})
        p.box(-.505f,deck,v,-.185f,deck+.27f,v+.14f,steel,CivicInk::Enamel);
}

void relayMast(Painter& p,V3 foot) {
    // Three feet and a narrowing, open web. The editable section is wider
    // than the visible angle iron, so even a diagonal has continuous backing.
    constexpr Mat steel=Mat::Steel;
    auto member=[&](V3 a,V3 b,float gauge){
        p.hull(ShellShape::backedBox({gauge,1,gauge}),foot+(a+b)*.5f,
               {.094f,0,0},(b-a)*.5f,{0,0,.094f},steel);
    };
    auto leg=[](float side,float y){return V3{side*(.34f-.145f*y),y,.20f-.077f*y};};
    for(float side:{-1.f,1.f})member(leg(side,0),leg(side,1.59f),.375f);
    member({0,0,-.35f},{0,1.59f,-.09f},.375f);
    for(int i=0;i<3;++i) {
        float side=i%2?-1.f:1.f;
        member(leg(side,.53f*i),leg(-side,.53f*(i+1)),.25f);
    }
    member({0,0,-.35f},leg(1,.80f),.25f);
    member(leg(1,.80f),{0,1.59f,-.09f},.25f);
    formedBar(p,foot+V3{0,1.57f,0},{.24f,.078f,.17f},{1,.625f,1},steel);
    // Offset vertical panel on the yoke, with a separate, taller whip.
    formedBar(p,foot+V3{-.105f,1.93f,0},{.09f,.375f,.09f},{.25f,1,.25f},steel);
    p.hull(ShellShape::backedBox({.5f,1,1}),foot+V3{.20f,1.77f,0},
           {.083f,0,0},{.028f,.36f,0},{0,0,.145f},steel,CivicInk::Enamel);
}

void commandHouse(Painter& p,float x,float z,Mat mark) {
    // A two-storey masonry operations wing shares a party wall with the lower
    // radio workshop. The entry overhang and all service plant remain on-site.
    constexpr float split=.54f,upper=1.48f,h=2.93f,annex=1.75f;
    Mat concrete=Mat::Concrete,brick=Mat::Brick,steel=Mat::Steel;
    footing(p,x,z);
    Facade front{p,Face::Front,z-.28f,concrete},back{p,Face::Back,-z,brick};
    for(int floor=0;floor<2;++floor) {
        float y=floor*upper,top=floor?h:upper;
        Facade office{p,Face::Front,front.edge,concrete,.34f,brick,floor?.10f:0.f};
        office.bay(-x,-.71f,y,top,1.04f,y+.46f,top-.21f,Light::Paired);
        front.bay(-.71f,split,y,top,floor?.78f:.92f,y+(floor?.35f:0.f),top-.16f,floor?Light::Pane:Light::Open);
        back.bay(-x,-.78f,y,top,.96f,y+.43f,top-.21f,Light::Paired);
        Facade{p,Face::Back,-z,concrete,.34f,brick,floor?.104f:0.f}.bay(
            -.78f,split,y,top,.56f,y+.54f,top-.22f,Light::Pane);
        Facade stair{p,Face::Left,-x,concrete,.34f,brick,floor?.113f:0.f};
        stair.windows(z-.28f,3,y,top,.63f,y+.43f,top-.20f,Light::Paired);
        p.box(-x,y,-z,-x+.34f,top,-z+.31f,brick);
        if(floor) {
            streetSill(p,-2.16f,-.94f,y+.46f,z-.28f,steel);
            // Concrete ribs carry short pressed sun-breaks, set back inside
            // the wall plane. Nothing overhangs the side or rear of the pad.
            float pitch=2*(z-.28f)/3;
            Facade reveal{p,Face::Left,-x+.164f,brick};
            for(float u:{-pitch,0.f,pitch}) {
                weatherHood(reveal,u,.63f*pitch,top-.155f,.164f,.084f,steel);
                stair.band(u-.43f,u+.43f,y+.285f,y+.43f,0,.193f,concrete);
            }
            weatherHood(office,-1.555f,1.21f,top-.118f,.265f,.095f,Mat::RoofSheet);
        }
        else front.band(-2.16f,-.94f,.31f,.46f,0,.23f,steel);
        back.band(-2.16f,-1.02f,y+.28f,y+.43f,0,.23f,concrete);
        back.band(-.48f,.24f,y+.39f,y+.54f,0,.23f,concrete);
    }
    p.box(-x+1.09f,upper,-z+.20f,split,upper+.16f,z-.42f,concrete);
    p.box(-x+.20f,upper,-z+.20f,-x+1.09f,upper+.16f,-1.32f,concrete);
    p.box(-x+.20f,upper,.60f,-x+1.09f,upper+.16f,z-.42f,concrete);
    back.band(-x,split,upper,upper+.16f,0,.23f,concrete);
    Facade{p,Face::Left,-x,brick}.band(-z,z-.28f,upper,upper+.16f,0,.23f,concrete);
    for(int i=0;i<8;++i) {
        float y=upper*(i+1)/8,v=.60f-i*.24f;
        p.box(-x+.21f,y-.26f,v-.26f,-x+1.09f,y,v,concrete);
    }
    // Step in section: clerestory slots look out over the workshop roof.
    Facade upperSide{p,Face::Right,split,brick};
    upperSide.windows(z-.28f,3,annex,h,.57f,2.12f,2.68f,Light::Pane);
    p.box(split-.34f,annex,-z,split,h,-z+.31f,brick);
    commandRoof(p,x,-z,split,z-.26f,h);
    roofAerial(p,h+.17f,mark);
    flatRoof(p,split-.17f,-z,x,z-.26f,annex,Mat::RoofSheet,concrete,.15f);
    // Two blades shade the high windows over the lower roof. The brackets
    // land on the two intermediate masonry piers and stop short of the mast.
    for(int i=0;i<2;++i)
        p.hull(ShellShape::backedBox({1,.4375f,1}),{split+.068f+i*.197f,2.79f-i*.061f,-.04f},
               {.085f,-.061f,0},{0,.078f,0},{0,0,z-.36f},steel,CivicInk::Enamel);
    for(float v:{-(z-.28f)/3,(z-.28f)/3})
        p.hull(ShellShape::backedBox({1,.625f,.5f}),{split+.14f,2.58f,v},
               {.151f,.119f,0},{0,.08f,0},{0,0,.084f},steel);
    Facade workshop{p,Face::Right,x,concrete,.34f,brick};
    workshop.windows(z-.28f,2,0,annex,.67f,.65f,1.37f,Light::Paired);
    workshop.band(-z+.28f,z-.28f,.51f,.65f,0,.19f,concrete);
    p.box(x-.34f,0,-z,x,annex,-z+.31f,brick);
    // The annex has a recessed dispatch hatch facing the public porch. Its
    // open half looks into the room; the other half can still shed glazing.
    front.bay(split,x,0,annex,1.17f,.65f,1.40f,Light::OpenDoorWithSidelight);
    front.band(split+.23f,x-.22f,.51f,.67f,-.25f,.32f,Mat::Wood);
    // A single shallow fall over the counter and the door, with the darker
    // underside of the original door head visible below the folded fascia.
    p.hull(ShellShape::backedBox({1,.5f,1}),{.685f,1.53f,z-.18f},
           {1.505f,0,0},{0,.08f,0},{0,-.047f,.18f},Mat::RoofSheet);
    formedBar(p,{.685f,1.465f,z-.08f},{1.505f,.073f,.08f},{1,.75f,.5f},steel,CivicInk::Enamel);
    // Folded cheeks pick up the counter canopy at the two jambs, never
    // across the serving opening. A short lifted shutter hangs behind it.
    for(float u:{.738f,2.17f})
        p.hull(ShellShape::backedBox({.5f,.5f,1}),{u,1.30f,z-.158f},
               {.081f,0,0},{0,.086f,0},{0,.14f,.133f},steel);
    barrel(p,{1.45f,1.376f,z-.385f},{1,0,0},.593f,.102f,steel);
    back.bay(split,x,0,annex,.78f,0,1.35f,Light::Open);
    back.band(split+.27f,x-.27f,1.35f,1.53f,0,.21f,steel);
    // Masonry partition supports the upper facade. Its opening connects both wings.
    upperSide.bay(-z,z-.28f,0,annex,.89f,0,1.32f,Light::Open);
    front.band(-.82f,.65f,1.31f,1.48f,-.28f,.24f,steel);
    // Enamel plates beside the primary doorway and on the radio workshop.
    front.band(.39f,.70f,.86f,1.16f,-.07f,.11f,mark);
    Facade{p,Face::Left,-x,brick}.band(-.807f,-.434f,.83f,1.13f,0,.16f,mark);
    // The service door is folded back against the pier; both reinforcing
    // straps and the leaf sit flush in the reveal, clear of the exit.
    back.band(split+.03f,split+.487f,.15f,1.33f,0,.157f,Mat::Wood);
    for(float y:{.255f,1.045f})back.band(split+.03f,split+.487f,y,y+.135f,0,.149f,steel);
    rainHead(front,-x+.18f,h+.31f);
    float deck=annex+.17f;
    p.box(.87f,deck,-1.34f,1.81f,deck+.15f,-.52f,concrete);
    relayMast(p,{1.34f,deck+.15f,-.90f});
    // Boardwalk from the access cover to the mast, raised clear of the folds.
    for(float v:{-.40f,.53f})p.box(.98f,deck,v,1.70f,deck+.13f,v+.15f,steel);
    for(float u:{1.10f,1.34f,1.58f})
        formedBar(p,{u,deck+.163f,.13f},{.108f,.07f,.64f},{1,.5625f,1},Mat::Wood);
    p.box(.91f,deck,.77f,1.77f,deck+.20f,1.49f,steel);
    formedBar(p,{1.34f,deck+.23f,1.13f},{.365f,.069f,.30f},{1,.5f,1},Mat::RoofSheet);
}

void barracks(Painter& p,float x,float z,Mat mark) {
    float a=x-.16f,b=z-.16f;
    constexpr float h=1.37f,pitch=.40f;
    Mat brick=Mat::Brick,steel=Mat::Steel;
    footing(p,a,b);
    // Gable/back wall stock is unchanged. Pull the entrance into its span
    // so the eave covers a dry boot porch, entirely within the reserved pad.
    Facade front{p,Face::Front,b-.43f,brick};
    front.bay(-a,-.58f,0,h,.72f,.46f,1.12f,Light::Paired);
    front.bay(-.58f,.58f,0,h,.87f,0,1.15f,Light::Open);
    front.bay(.58f,a,0,h,.72f,.46f,1.12f,Light::Paired);
    Facade back{p,Face::Back,-b,brick,.34f,Mat::Wood};
    back.windows(a,3,0,h,.58f,.47f,1.11f,Light::Pane);
    for(float u:{-a*2/3,0.f,a*2/3})back.band(u-.42f,u+.42f,.32f,.47f,0,.20f,Mat::Wood);
    for(int dir:{-1,1}) {
        Facade end{p,dir>0?Face::Right:Face::Left,dir*a,brick};
        end.windows(b,2,0,h,.57f,.44f,1.12f,Light::Pane);
        end.band(-b,b,1.13f,1.29f,0,.18f,Mat::Wood);
    }
    Facade lip{p,Face::Front,b,brick};
    lip.band(-a+.13f,a-.13f,1.19f,h,-.06f,.13f,Mat::Wood);
    for(float u:{-a+.33f,a-.33f})lip.band(u-.09f,u+.09f,.12f,1.24f,-.05f,.13f,Mat::Wood);
    front.band(-a+.24f,-.60f,.36f,.52f,-.35f,.04f,Mat::Wood);
    for(float u:{-a+.36f,-.75f})front.band(u-.08f,u+.08f,.12f,.40f,-.30f,-.09f,steel);
    // Canvas stretched over purlins on a brick knee wall; retains the weaker,
    // combustible roof fabric distinct from the masonry or steel facilities.
    if(p.cap) {
        gableRoof(p,a,b,h,pitch,.16f,true,Mat::Fabric,brick);
        float ridge=h+b*pitch;
        for(float u:{-canvasPurlin,canvasPurlin}) {
            p.pole({u,h-.05f,-b+.09f},{u,ridge,0},.105f,steel);
            p.pole({u,ridge,0},{u,h-.05f,b-.09f},.105f,steel);
        }
        // A raised canvas fly over the ridge. Its hems stand off the main
        // pitch on two battens, leaving a shadow gap along both long edges.
        for(float side:{-1.f,1.f}) {
            formedBar(p,{side*canvasPurlin,ridge+.24f,0},{.085f,.087f,.23f},{.6875f,1,1},Mat::Wood);
            p.hull(ShellShape::backedBox({1,.5625f,1}),{0,ridge+.278f,side*.18f},
                   {a,0,0},{0,.076f,0},{0,-.072f,side*.18f},Mat::Fabric);
            // Two raised felled seams continue down the canvas from the fly
            // to the eaves, on the same axes as the purlins under the cover.
            for(float u:{-canvasPurlin,canvasPurlin}) {
                float run=(z-.36f)*.5f,v=.36f+run;
                p.hull(ShellShape::backedBox({.625f,.6875f,1}),{u,ridge+.23f-pitch*v,side*v},
                       {.085f,0,0},{0,.074f,0},{0,-pitch*run,side*run},Mat::Fabric);
            }
            // Recessed gable grille with blades falling away from the brick.
            Facade end{p,side>0?Face::Right:Face::Left,side*a,brick};
            end.band(-.38f,.38f,1.40f,1.73f,0,.18f,Mat::Char);
            for(float y:{1.48f,1.66f})
                p.hull(ShellShape::backedBox({1,.375f,1}),{side*(a+.066f),y,0},
                       {side*.085f,-.025f,0},{0,.073f,0},{0,0,.32f},steel);
        }
        // Pressed boot follows the back pitch; round flue and rain cowl.
        p.hull(ShellShape::backedBox({1,.5625f,1}),{-1.28f,ridge+.204f-.73f*pitch,-.73f},
               {.265f,0,0},{0,.076f,0},{0,.24f*pitch,.24f},steel);
        roofDrum(p,-1.28f,-.73f,h+.06f,2.256f,.113f,steel);
        roofDrum(p,-1.28f,-.73f,2.256f,2.395f,.189f,Mat::RoofSheet);
        // A rolled-up canvas front, split at the door. The short hanging
        // tails are above the last masonry course and inside the eaves.
        for(float side:{-1.f,1.f}) {
            float u=side*(a+.515f)*.5f;
            barrel(p,{u,1.233f,b+.051f},{1,0,0},(a-.735f)*.5f,.098f,Mat::Fabric);
            formedBar(p,{side*canvasPurlin,1.255f,b+.073f},{.083f,.115f,.085f},
                      {.625f,1,1},Mat::Wood);
        }
    }
    front.band(.40f,.76f,.87f,1.12f,-.07f,.11f,mark);
    front.band(-.59f,.59f,1.15f,1.32f,-.03f,.13f,steel);
}

void motorPool(Painter& p,float x,float z,Mat mark) {
    constexpr float h=1.88f,rise=.58f;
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
    for(float u:{-1.81f,.71f})inset.band(u-.072f,u+.072f,.13f,1.64f,0,.18f,steel);
    front.band(1.09f,x-.075f,1.58f,1.76f,0,.20f,steel);
    front.band(1.05f,1.37f,1.28f,1.55f,0,.17f,mark);
    back.windows(x,3,0,h,.62f,.88f,1.54f,Light::Paired);
    for(int dir:{-1,1}) {
        Facade side{p,dir>0?Face::Right:Face::Left,dir*x,Mat::Concrete,.34f,brick};
        side.windows(z,2,0,h,.66f,.71f,1.48f,Light::Paired);
        side.band(-z,z,.55f,.71f,0,.19f,Mat::Concrete);
    }
    back.band(-x,x,.72f,.88f,0,.19f,Mat::Concrete);
    // Two asymmetric north-light bays over an open clear-span workshop.
    if(p.cap) {
        // Raised shutter lips behind the front beam; work lights set flush
        // into the beam, clear of the roll.
        for(float y:{1.49f,1.68f})
            formedBar(p,{-.55f,y,z-.294f},{1.28f,.074f,.076f},{1,.4375f,.375f},steel);
        for(float u:{-1.68f,.57f})
            p.box(u-.16f,1.67f,z-.16f,u+.16f,1.82f,z,Mat::Glass,CivicInk::Lens);
        // Folded triangular brackets live inside the shutter recess. They
        // carry the outer beam beyond the roll but stop above the opening.
        for(float u:{-1.873f,.71f})
            p.hull(ShellShape::backedBox({.75f,.625f,1}),{u,1.533f,z-.178f},
                   {.082f,0,0},{0,.086f,0},{0,.171f,.167f},steel);
        for(float side:{-1.f,1.f}) {
            // The tie is behind the side glass, spanning along the beam.
            float at=side*(x-.394f);
            formedBar(p,{at,1.632f,0},{.088f,.079f,z-.23f},{1,.75f,1},steel);
            // Tilted vents sit at the heads of the two side lights, wholly
            // recessed in the concrete frame and above the last masonry lift.
            Facade reveal{p,side>0?Face::Right:Face::Left,side*(x-.17f),brick};
            for(float v:{-z*.5f,z*.5f})weatherHood(reveal,v,z*.66f,1.469f,.17f,.088f,steel);
        }

        float slope=rise/x;
        for(float l:{-x,0.f}) {
            float r=l+x,lo=r-1.065f,hi=r-.31f;
            constexpr float start=-.76f,end=1.40f;
            // Actual glass in the high part of each slope, not glazing laid
            // over a metal roof. Leave the rear bay solid for the extraction.
            p.columns(l,-z,r,z,[&](int ix,int iz,float u,float v){
                float deck=h+slope*(u-l);
                if(std::abs(v)>z-.27f || u>x-.20f)p.span(ix,iz,h,deck,brick);
                else if(u>-.20f && u<0)p.span(ix,iz,h,deck,Mat::Glass);
                bool light=u>=lo && u<hi && v>=start && v<end;
                if(!light)p.span(ix,iz,deck,deck+.18f,Mat::RoofSheet);
            });
            p.sheet(l,-z,lo,z,h,slope,0,.18f,Mat::RoofSheet);
            p.sheet(hi,-z,r,z,h+slope*(hi-l),slope,0,.18f,Mat::RoofSheet);
            float base=h+slope*(lo-l);
            p.sheet(lo,-z,hi,start,base,slope,0,.18f,Mat::RoofSheet);
            p.sheet(lo,end,hi,z,base,slope,0,.18f,Mat::RoofSheet);
            raisedLight(p,lo,start,hi,end,base,slope,.18f,3);
            // Cap the exposed cut across both gables, not just the ridge.
            // All returns finish inside the reserved workshop footprint.
            p.hull(ShellShape::backedBox({1,1,1}),{l+x*.5f,h+rise*.5f+.137f,z-.084f},
                   {x*.5f,rise*.5f,0},{0,.105f,0},{0,0,.084f},steel,CivicInk::Enamel);
            formedBar(p,{r-.10f,h+rise+.20f,0},{.10f,.075f,z},{1,.5f,1},steel);
            constexpr float seam=.442f;
            p.hull(ShellShape::backedBox({.625f,.625f,1}),{l+seam,h+slope*seam+.222f,0},
                   {.077f,slope*.077f,0},{0,.078f,0},{0,0,z},steel);
            for(float v:{-z,z-.27f})p.ramp(l,v,r,v+.27f,h,h,h+rise,true,brick);
        }
        p.ramp(-.20f,-z+.27f,0,z-.27f,h,h+rise-.20f*slope,h+rise,true,Mat::Glass);
        p.ramp(x-.20f,-z+.27f,x,z-.27f,h,h+rise-.20f*slope,h+rise,true,brick);
        for(float v:{-1.04f,0.f,1.04f})
            formedBar(p,{-.06f,h+rise*.5f,v},{.13f,rise*.5f,.078f},{1,1,.625f},steel);
    }
    p.box(1.15f,.12f,-1.45f,x-.19f,.68f,-.96f,steel);
    // A suspended extraction hood connects the stack to the work surface.
    // Boxes are clipped by each fabric lift; none of this is a prop overlay.
    p.box(x-.71f,1.23f,-1.50f,x-.16f,1.40f,-.91f,steel);
    p.box(x-.54f,1.40f,-1.32f,x-.27f,h,-1.03f,steel);
    if(p.cap) {
        // Galvanised round stack and a wider suspended rain cap. Cast the
        // square kerb up through the rear strip, not through either light.
        float u=x-.405f,v=-1.175f;
        p.box(x-.54f,h-.02f,-1.32f,x-.27f,2.625f,-1.03f,steel);
        p.box(x-.61f,2.552f,-1.39f,x-.20f,2.692f,-.96f,steel,CivicInk::Enamel);
        roofDrum(p,u,v,2.692f,2.99f,.146f,steel);
        roofDrum(p,u,v,2.99f,3.13f,.19f,Mat::Char);
        roofDrum(p,u,v,3.13f,3.27f,.253f,Mat::RoofSheet);
    }
}

void airfield(Painter& p,float x,float z,Mat mark) {
    Mat steel=Mat::Steel,concrete=Mat::Concrete;
    // Cast surround and a flush inset of dark deck plate. The pale H is
    // inlaid in the last floor cell, not a step in the aircraft approach.
    constexpr float center=.63f,edge=1.42f,depth=1.54f;
    p.box(-x,-.29f,-z,x,0,z,concrete);
    p.box(-x,0,-z,center-edge,Pitch,z,concrete);
    p.box(center+edge,0,-z,x,Pitch,z,concrete);
    for(float v:{-z,depth})p.box(center-edge,0,v,center+edge,Pitch,v+z-depth,concrete);
    p.box(center-edge,0,-depth,center+edge,Pitch,depth,steel);
    for(float u:{center-.37f,center+.37f})p.box(u-.096f,0,-.64f,u+.096f,Pitch,.64f,concrete);
    p.box(center-.28f,0,-.09f,center+.28f,Pitch,.09f,concrete);
    // Interrupted paint boxes on the apron, only one cell deep. No barriers
    // around the deck: the middle and its entire east approach stay clear.
    for(int sx:{-1,1})for(int sz:{-1,1}) {
        float u=center+sx*.97f,v=sz*1.18f;
        p.box(u-.075f+(sx<0?0.f:-.37f),Pitch,v-.07f,u+.075f+(sx<0?.37f:0.f),2*Pitch,v+.07f,Mat::MarkGold);
        p.box(u-.075f,Pitch,v-.07f+(sz<0?0.f:-.36f),u+.075f,2*Pitch,v+.07f+(sz<0?.36f:0.f),Mat::MarkGold);
    }
    // Slim operations cabin along one edge. The cantilever shading the strip
    // of control-room glass is neutral sheet metal, not a team-coloured roof.
    float l=-x+.14f,r=-x+1.39f,near=-z+.20f,far=.48f;
    p.box(l,Pitch,near,r,1.55f,near+.23f,concrete);
    p.box(l,Pitch,near,l+.22f,1.55f,far,steel);
    Facade{p,Face::Front,far,steel,.24f}.bay(l,r,Pitch,1.55f,.69f,Pitch,1.32f,Light::Open);
    Facade{p,Face::Right,r,steel,.26f}.bay(near,far,Pitch,1.55f,1.68f,.72f,1.39f,Light::Paired);
    p.box(l-.09f,1.52f,near-.08f,r+.20f,1.70f,far+.16f,Mat::RoofSheet);
    if(p.cap) {
        // Deep fascia and a narrow transom on the apron side. All the
        // fittings, including the weather staff, stay over the cabin.
        formedBar(p,{r+.126f,1.535f,(near+far)*.5f},{.073f,.107f,(far-near)*.5f+.08f},
                  {.5f,1,1},steel);
        formedBar(p,{r-.076f,1.237f,(near+far)*.5f},{.08f,.075f,.85f},{1,.4375f,1},steel);
        p.box(l+.21f,1.70f,near+.25f,r-.21f,1.89f,near+.81f,steel);
        p.box(l+.27f,1.89f,near+.30f,r-.27f,2.02f,near+.76f,Mat::Char);
        for(float v:{near+.32f,near+.53f,near+.74f})
            p.hull(ShellShape::backedBox({1,.375f,1}),{(l+r)*.5f,2.04f,v},
                   {.385f,0,0},{0,.073f,0},{0,-.045f,.089f},steel,CivicInk::Enamel);
        formedBar(p,{l+.35f,2.04f,far-.22f},{.09f,.35f,.09f},{.375f,1,.375f},steel);
        p.box(l+.23f,1.70f,far-.34f,l+.47f,1.85f,far-.10f,steel);
        p.ellipse({l+.35f,2.39f,far-.22f},{.106f,.104f,.106f},Mat::Glass,CivicInk::Lens);
        // A short striped fabric sleeve sags back over the cabin roof.
        // Both the mast and the far tip are clear of the landing square.
        V3 eye{l+.35f,2.29f,far-.31f},step{.046f,-.056f,-.278f};
        for(int i=0;i<3;++i) {
            barrel(p,eye+step*.5f,step,len(step)*.5f,.166f-.03f*i,
                   i==1?Mat::Fabric:Mat::MarkRed);
            eye=eye+step;step.y-=.046f;
        }
    }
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
    front.band(-.52f,.52f,.95f,1.10f,0,.21f,Mat::Steel);
    p.box(-x,1.06f,-z,x,1.25f,z,wall);
    if(p.cap) {
        // Four short falls meet the flat centre of the precast lid. Only
        // the cap course carries the folds; the earlier lintel is untouched.
        constexpr float base=1.125f,slope=.48f;
        Painter::RoofPlane planes[]={{1.24f,0,0},{base+slope*x,slope,0},{base+slope*x,-slope,0},
                                    {base+slope*z,0,slope},{base+slope*z,0,-slope}};
        p.columns(-x,-z,x,z,[&](int ix,int iz,float u,float v){
            float y=std::min(1.24f,base+slope*std::min(x-std::abs(u),z-std::abs(v)));
            p.span(ix,iz,y,y+.16f,wall);
        });
        p.foldedSheet(-x,-z,x,z,.16f,wall,planes);
        // Service cover, clasped edge and a separate slotted intake.
        p.box(-.66f,1.40f,-.49f,.18f,1.54f,.27f,Mat::Steel);
        for(float u:{-.52f,.04f})
            formedBar(p,{u,1.56f,-.42f},{.078f,.073f,.155f},{.625f,.625f,1},Mat::Steel);
        p.box(.39f,1.40f,-.49f,.84f,1.54f,.27f,Mat::Char);
        for(float v:{-.36f,-.11f,.14f})
            p.hull(ShellShape::backedBox({1,.4375f,1}),{.615f,1.565f,v},
                   {.26f,0,0},{0,.07f,0},{0,-.037f,.092f},Mat::Steel);
    }
    front.band(x-.49f,x-.15f,.32f,.58f,0,.19f,mark);
}
} // namespace
