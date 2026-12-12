// Civilian roof skins: the sampled sheet and the analytic face share the
// same cut lines. Never use these free-running brushes for a construction lift.
void pitchedPanel(Painter& p,float l,float back,float r,float front,float y,float sx,float sz,float thick,Mat m) {
    p.columns(l,back,r,front,[&](int ix,int iz,float x,float z){
        float at=y+(x-l)*sx+(z-back)*sz;
        p.span(ix,iz,at,at+thick,m);
    });
    p.sheet(l,back,r,front,y,sx,sz,thick,m);
}

// A formed section with a real, sub-pitch visible gauge. Its editable
// controls follow only the section itself, never the opening it surrounds.
void formedBar(Painter& p,V3 center,V3 half,V3 gauge,Mat m,CivicInk ink=CivicInk::None) {
    p.hull(ShellShape::backedBox(gauge),center,{half.x,0,0},{0,half.y,0},{0,0,half.z},m,ink);
}

#include "scenery_roofwork.inl"

// A replaceable printed sheet in folded edge retainers, not two solid boxes
// laminated together. The front is ink, the reverse is bare substrate. The
// retainers clasp the ends and stand slightly proud on both sides. Their
// editable rows overlap the sheet only at the seam; the middle punches through.
void printTray(Painter& p,V3 center,float width,float height,StreetPrint print,Mat carrier) {
    float w=width*.5f,h=height*.5f;
    for(float s:{-1.f,1.f})
        formedBar(p,center+V3{0,s*(h+.019f),-.012f},
                  {w+.021f,.082f,.087f},{1,.375f,.4375f},carrier);
    p.hull(ShellShape::backedBox({1,1,.1875f}),center,{w,0,0},{0,h,0},{0,0,.093f},
           carrier,CivicInk::None,uint8_t(print));
}

// Projecting drip, set into masonry BELOW a pane. The outward fall leaves
// a bright nose over a shadow line instead of painting a stripe on glass.
void streetSill(Painter& p,float l,float r,float y,float z,Mat m) {
    p.hull(ShellShape::backedBox({1,.625f,1}),{(l+r)*.5f,y-.074f,z+.01f},
           {(r-l)*.5f,0,0},{0,.076f,0},{0,-.025f,.158f},m);
}

void entryFlags(Painter& p,float x,float z,float half) {
    p.box(x-half,-.21f,z,x+half,Pitch,z+.26f,Mat::Concrete);
    p.box(x-half-.07f,-.18f,z+.26f,x+half+.07f,0,z+.48f,Mat::Concrete);
}

// A folded weather hood on a particular wall. The rear hem bites into the
// lintel, the front edge falls outboard. Used only on complete elevations.
void weatherHood(const Facade& f,float u,float width,float y,float reach,float fall,Mat m) {
    float bite=f.inset+.024f;
    V3 run=f.out()*((reach+bite)*.5f)-V3{0,fall*.5f,0};
    const V3 across=f.across()*(width*.5f),back=f.point(u,y)-f.out()*bite;
    const uint8_t weave=m==Mat::Fabric && f.side==Face::Front?f.p.palette:0;
    f.p.hull(ShellShape::backedBox({1,.5f,1}),back+run,across,{0,.078f,0},run,m,CivicInk::None,weave);
    // The long warehouse hoods turn down to a folded drip. Cloth shades
    // have a deeper, weighted valance in the same weave as the sloping run.
    if(m==Mat::Fabric || (m==Mat::Steel && reach>.20f)) {
        float drop=m==Mat::Fabric?.088f:.046f;
        f.p.hull(ShellShape::backedBox({1,drop/.088f,.375f}),
                 back+run*2-f.out()*.077f-V3{0,drop-.009f,0},across,{0,.088f,0},f.out()*.077f,
                 m,m==Mat::Steel?CivicInk::Enamel:CivicInk::None,weave);
    }
}

// Hinges on the reveals; the two leaves stand off the masonry at different
// angles. Hold even the editable backing clear of the opening.
void openShutters(const Facade& f,float u,float low,float high,float width,float leaf,Mat m) {
    for(float side:{-1.f,1.f}) {
        float rise=side<0?.041f:.081f;
        f.p.hull(ShellShape::backedBox({1,1,.3125f}),
                 f.point(u+side*(width+leaf)*.5f,(low+high)*.5f)+f.out()*(rise+.018f),
                 f.across()*(leaf*.5f)+f.out()*(side*rise),{0,(high-low)*.5f,0},f.out()*.086f,m);
    }
}

void herbBox(Painter& p,float x,float y,float z,float depth=.18f) {
    const float rim=y+depth;
    p.box(x-.33f,y,z-.117f,x+.33f,rim,z+.117f,Mat::Wood);
    formedBar(p,{x,rim-.02f,z},{.363f,.073f,.142f},{1,.4375f,1},Mat::Wood);
    p.ellipse({x-.15f,rim+.075f,z+.034f},{.191f,.145f,.16f},Mat::Leaf);
    p.ellipse({x+.105f,rim+.12f,z-.036f},{.168f,.202f,.143f},Mat::Leaf);
    p.ellipse({x+.245f,rim+.057f,z+.067f},{.129f,.116f,.135f},Mat::Leaf);
}

void balconyGuard(Painter& p,float l,float r,float y,float wall,float edge,bool laundry,bool screened=false) {
    // One household has fitted two windbreaks inside the rail. They replace
    // the mid-rail and an intermediate post, leaving air above and below.
    const int spans=screened?2:int(std::ceil((r-l)/.68f));
    const float rail=edge-.093f,step=(r-l-.166f)/spans,mid=(l+r)*.5f;
    for(int i=0;i<=spans;++i) {
        float u=l+.083f+step*i;
        formedBar(p,{u,y+.368f,rail},{.09f,.228f,.09f},{.3125f,1,.375f},Mat::Steel);
        // A clip flares to the full backing width only at the joint, so
        // the panels meet the slim post without taking its control cells.
        if(screened)formedBar(p,{u,y+.359f,rail},{.09f,.078f,.09f},{1,.5f,.5f},Mat::Steel);
        if(screened && i) {
            const bool timber=(p.palette&2u)!=0;
            formedBar(p,{u-step*.5f,y+.359f,rail},{step*.5f-.09f,.143f,.078f},{1,1,.3125f},
                      timber?Mat::Wood:Mat::MarkGreen,timber?CivicInk::None:CivicInk::Enamel);
        }
    }
    if(!screened)formedBar(p,{mid,y+.32f,rail},{(r-l)*.5f,.076f,.09f},{1,.25f,.5f},Mat::Steel);
    formedBar(p,{mid,y+.58f,rail},{(r-l)*.5f,.076f,.09f},{1,.4375f,.5f},Mat::Steel);
    for(float u:{l+.083f,r-.083f})
        formedBar(p,{u,y+.58f,(wall+rail)*.5f},{.09f,.076f,(rail-wall)*.5f+.03f},{.5f,.4375f,1},Mat::Steel);
    if(laundry) {
        // A runner folded over the rail, with a short return and one longer,
        // slightly flared fall on the street side.
        for(float side:{-1.f,1.f}) {
            float drop=side<0?.14f:.205f;
            p.hull(ShellShape::backedBox({1,1,.1875f}),{l+.52f,y+.64f-drop,rail+side*.084f},
                   {.296f,0,0},{0,drop,-side*.026f},{0,0,.08f},Mat::Fabric);
        }
        formedBar(p,{l+.52f,y+.638f,rail},{.296f,.08f,.084f},{1,.3125f,1},Mat::Fabric);
    }
}

// Pressed-metal hopper, square leader and the turned-out shoe below it.
// The leader stays on the pier; no pipe runs through a window or across a door.
void rainHead(const Facade& f,float u,float top) {
    f.band(u-.083f,u+.083f,.20f,top-.16f,-.15f,.02f,Mat::Steel);
    f.band(u-.17f,u+.17f,top-.23f,top,-.21f,.06f,Mat::Steel);
    for(float y=.81f;y<top-.40f;y+=1.76f)
        f.band(u-.112f,u+.112f,y,y+.115f,-.193f,.015f,Mat::Steel);
    f.band(u-.095f,u+.095f,.15f,.33f,-.28f,-.02f,Mat::Steel);
}

void shopBlind(Painter& p,float l,float r,float z,float head,float reach) {
    const float back=z-.06f,edge=z+reach,run=edge-back,fold=back+.55f*run;
    const float crown=head+.065f,knuckle=crown-.105f*run,tip=crown-.40f*run;
    // A taut upper run and a steeper drop over the bow. Only the end tapes
    // and the two side arms are reinforced; the whole centre cuts as canvas.
    auto roll=[&](float a,float b,Mat m) {
        auto panel=[&](float v0,float v1,float y0,float y1) {
            p.hull(ShellShape::backedBox({1,.375f,1}),{(a+b)*.5f,(y0+y1)*.5f,(v0+v1)*.5f},
                   {(b-a)*.5f,0,0},{0,.079f,0},{0,(y1-y0)*.5f,(v1-v0)*.5f},m);
        };
        panel(back,fold,crown,knuckle);
        panel(fold,edge,knuckle,tip);
    };
    constexpr float tape=.19f;
    roll(l,l+tape,Mat::MarkGreen);
    roll(l+tape,r-tape,Mat::Fabric);
    roll(r-tape,r,Mat::MarkGreen);
    const int count=int(std::ceil((r-l)/.58f));
    const float width=(r-l)/count;
    for(int i=0;i<count;++i) {
        float drop=(i&1)?.098f:.114f;
        p.hull(ShellShape::backedBox({.9375f,1,.25f}),{l+(i+.5f)*width,tip+.026f-drop,edge-.009f},
               {width*.5f,0,0},{0,drop,-.021f},{0,0,.083f},Mat::Fabric);
    }
    for(float x:{l+.095f,r-.095f}) {
        V3 start{x,head-.51f,back},end{x,tip-.036f,edge-.058f};
        p.hull(ShellShape::backedBox({.4375f,.5f,1}),(start+end)*.5f,
               {.09f,0,0},{0,.078f,0},(end-start)*.5f,Mat::Steel);
    }
}

// A single street-facing roof light over the public room. Four pieces of deck
// meet its curb; looking up into it from inside does not hit another roof.
void shopLantern(Painter& p,float x,float z,float h,Mat wall,Mat deck) {
    float l=-x+.47f,r=x-.47f;
    constexpr float back=-.61f,front=.68f,rise=.72f;
    p.box(-x,h,-z,x,h+.17f,back,deck);
    p.box(-x,h,front,x,h+.17f,z,deck);
    p.box(-x,h,back,l,h+.17f,front,deck);
    p.box(r,h,back,x,h+.17f,front,deck);
    parapet(p,-x,-z,x,z,h,wall,.20f);
    coping(p,-x,-z,x,z-.062f,h+.37f,Mat::Concrete);
    const float low=h+.16f,high=low+rise,peak=high+.164f,breakAt=.15f;
    auto slope=[&](float a,float b,float lo,float hi,float lip) {
        float fall=(hi-lo)/(b-a);
        for(float u:{l,r-.20f}) {
            p.columns(u,a,u+.20f,b,[&](int ix,int iz,float,float v){p.span(ix,iz,h,lo+(v-a)*fall,wall);});
            p.ramp(u,a,u+.20f,b,h,lo,hi,false,wall);
        }
        pitchedPanel(p,l-.063f,a,r+.063f,b+lip,lo,0,fall,.16f,Mat::RoofSheet);
    };
    slope(back,breakAt,low,peak,0);
    slope(breakAt,front,peak,high,.13f);
    // A rolled ridge, standing seams over the two outer glazing bars and
    // a returned enamel fascia. Leave the eave cantilevered over the glass.
    barrel(p,{0,peak+.14f,breakAt},{1,0,0},r+.063f,.103f,Mat::Steel);
    p.box(l,h,back,r,low+.06f,back+.17f,wall);
    const float width=r-l-.67f;
    Facade{p,Face::Front,front,Mat::Steel,.22f}.bay(l+.20f,r-.20f,h,high+.015f,width,h+.18f,high-.13f,Light::Paired);
    float run=(front+.13f-breakAt)*.5f,rake=(high-peak)/(front-breakAt),fall=run*rake;
    for(float u:{-.25f*width,.25f*width}) {
        formedBar(p,{u,(h+high+.05f)*.5f,front+.008f},{.082f,(high-h-.31f)*.5f,.092f},{.4375f,1,.75f},Mat::Steel,CivicInk::Enamel);
        p.hull(ShellShape::backedBox({.5625f,.625f,1}),{u,peak+.191f+fall,breakAt+run},
               {.08f,0,0},{0,.077f,0},{0,fall,run},Mat::Steel);
    }
    // The backing meets the underside along the rake, leaving even the
    // last single row of corrugated sheet in possession of its controls.
    p.hull(ShellShape::backedBox({1,1,.6875f}),{0,high+.05f*rake-.088f,front+.05f},
           {r+.063f,0,0},{0,.088f,0},{0,.08f*rake,.08f},Mat::Steel,CivicInk::Enamel);
    streetSill(p,l+.24f,r-.24f,h+.18f,front,Mat::Steel);
}

// A two-sided enamel blade at the corner of the shopfront. Two short cleats
// stand it off the masonry; daylight shows between them. Its raked end is
// folded sheet, not a deep lightbox. The scale stays below the parapet cap.
void shopBlade(Painter& p,float x,float y,float z) {
    formedBar(p,{x,y,z+.023f},{.096f,.168f,.094f},{1,1,.375f},Mat::Steel);
    for(float dy:{-.103f,.103f})
        formedBar(p,{x,y+dy,z+.180f},{.085f,.072f,.145f},{.625f,.5f,1},Mat::Steel);
    p.hull(ShellShape::backedBox({.375f,1,1}),{x,y,z+.505f},
           {.093f,0,0},{0,.161f,.038f},{0,0,.244f},Mat::MarkGreen);
}

// The short broad barn is a hayloft, not a tall gable painted on a box.
// Four slopes change pitch at the knees. Stop the front infill over the
// upper hatch; a lifted shutter, a sill and the dark attic read from the lane.
void loftRoof(Painter& p,float x,float z,float h,bool vent) {
    float knee=x*.56f;
    auto height=[&](float u){
        float a=std::abs(u);return h+(x-std::max(a,knee))*1.4f+std::max(0.f,knee-a)*.35f;
    };
    const float cuts[]={-x-.14f,-knee,0.f,knee,x+.14f};
    constexpr float rear=-1.06f,front=-.41f,throat=.193f;
    auto roof=[&](float a,float b,float v0,float v1) {
        pitchedPanel(p,a,v0,b,v1,height(a),(height(b)-height(a))/(b-a),0,.17f,Mat::RoofSheet);
    };
    for(int i=0;i<4;++i) {
        float a=cuts[i],b=cuts[i+1];
        if(!vent || i==0 || i==3)roof(a,b,-z-.14f,z+.14f);
        else {
            roof(a,b,-z-.14f,rear);
            roof(i==1?a:throat,i==1?-throat:b,rear,front);
            roof(a,b,front,z+.14f);
        }
    }
    if(vent) {
        // Continuous air path up from the hay and out both ends of the jack.
        float head=height(0)+.45f;
        for(float u:{-throat-.15f,throat})p.box(u,height(u)-.06f,rear,u+.15f,head+.067f,front,Mat::Wood);
        pitchedPanel(p,-.43f,rear-.11f,0,front+.11f,head-.03f,.37f,0,.15f,Mat::RoofSheet);
        pitchedPanel(p,0,rear-.11f,.43f,front+.11f,head-.03f+.43f*.37f,-.37f,0,.15f,Mat::RoofSheet);
    }
    auto infill=[&](float a,float b,float v,float bottom){
        p.columns(a,v,b,v+.22f,[&](int ix,int iz,float u,float){p.span(ix,iz,bottom,height(u),Mat::Wood);});
        p.ramp(a,v,b,v+.22f,bottom,height(a),height(b),true,Mat::Wood);
    };
    const float joints[]={-x,-knee,-.44f,0.f,.44f,knee,x};
    for(int i=0;i<6;++i) {
        infill(joints[i],joints[i+1],-z,h);
        infill(joints[i],joints[i+1],z-.22f,(i==2 || i==3)?h+.72f:h);
    }
    p.box(-x+.18f,h-.03f,-z+.22f,x-.18f,h+.15f,z,Mat::Wood);
    p.box(.31f,h+.12f,z-.04f,.69f,h+.75f,z+.12f,Mat::Wood);
    p.box(-.54f,h+.72f,z-.06f,.72f,h+.88f,z+.14f,Mat::Steel);
    pitchedPanel(p,-.55f,z+.06f,.55f,z+.38f,h+.87f,0,-.29f,.14f,Mat::RoofSheet);
    for(float u:{-.54f,.53f})
        p.hull(ShellShape::backedBox({.625f,.75f,1}),{u,h+.648f,z+.148f},
               {.082f,0,0},{0,.082f,0},{0,.153f,.172f},Mat::Wood);
}
