// Civilian roof skins: the sampled sheet and the analytic face share the
// same cut lines. Never use these free-running brushes for a construction lift.
void pitchedPanel(Painter& p,float l,float back,float r,float front,float y,float sx,float sz,float thick,Mat m) {
    p.columns(l,back,r,front,[&](int ix,int iz,float x,float z){
        float at=y+(x-l)*sx+(z-back)*sz;
        p.span(ix,iz,at,at+thick,m);
    });
    p.sheet(l,back,r,front,y,sx,sz,thick,m);
}

// Pressed-metal hopper, square leader and the turned-out shoe below it.
// The leader stays on the pier; no pipe runs through a window or across a door.
void rainHead(const Facade& f,float u,float top) {
    f.band(u-.083f,u+.083f,.20f,top-.16f,-.15f,.02f,Mat::Steel);
    f.band(u-.17f,u+.17f,top-.23f,top,-.21f,.06f,Mat::Steel);
    f.band(u-.095f,u+.095f,.15f,.33f,-.28f,-.02f,Mat::Steel);
}

void shopBlind(Painter& p,float l,float r,float z,float head,float reach) {
    float back=z-.06f,edge=z+reach,tip=head-.40f*(edge-back);
    pitchedPanel(p,l,back,r,edge,head,0,-.40f,.14f,Mat::Fabric);
    p.box(l,tip-.14f,edge-.14f,r,tip+.06f,edge,Mat::Fabric);
    for(float x:{l+.10f,r-.10f})p.pole({x,head-.51f,z-.06f},{x,tip,edge-.10f},.085f,Mat::Steel);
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
    float low=h+.16f,high=low+rise,slope=rise/(front-back);
    for(float u:{l,r-.20f}) {
        p.columns(u,back,u+.20f,front,[&](int ix,int iz,float,float v){p.span(ix,iz,h,low+(v-back)*slope,wall);});
        p.ramp(u,back,u+.20f,front,h,low,high,false,wall);
    }
    p.box(l,h,back,r,low+.06f,back+.17f,wall);
    Facade{p,Face::Front,front,Mat::Steel,.22f}.bay(l+.20f,r-.20f,h,high+.015f,r-l-.67f,h+.18f,high-.13f,Light::Paired);
    pitchedPanel(p,l,back,r,front+.09f,low,0,slope,.16f,Mat::RoofSheet);
}

// A ceramic cup silhouette on little steel feet, not painted letters. The
// gap in its handle is large enough to survive both the lattice and an oblique view.
void cafeSign(Painter& p,float c,float z,float y) {
    p.box(c-.17f,y-.07f,z-.11f,c+.02f,y+.31f,z+.08f,Mat::Steel);
    p.box(c-.51f,y+.23f,z-.14f,c+.48f,y+.38f,z+.10f,Mat::Plaster); // saucer
    p.box(c-.36f,y+.36f,z-.12f,c+.20f,y+.89f,z+.08f,Mat::Plaster);
    p.box(c+.18f,y+.76f,z-.10f,c+.56f,y+.91f,z+.07f,Mat::Plaster);
    p.box(c+.44f,y+.41f,z-.10f,c+.60f,y+.86f,z+.07f,Mat::Plaster);
    p.box(c+.18f,y+.38f,z-.10f,c+.49f,y+.52f,z+.07f,Mat::Plaster);
}

// The short broad barn is a hayloft, not a tall gable painted on a box.
// Four slopes change pitch at the knees. Stop the front infill over the
// upper hatch; a lifted shutter, a sill and the dark attic read from the lane.
void loftRoof(Painter& p,float x,float z,float h) {
    float knee=x*.56f;
    auto height=[&](float u){
        float a=std::abs(u);return h+(x-std::max(a,knee))*1.4f+std::max(0.f,knee-a)*.35f;
    };
    const float cuts[]={-x-.14f,-knee,0.f,knee,x+.14f};
    for(int i=0;i<4;++i) {
        float a=cuts[i],b=cuts[i+1];
        pitchedPanel(p,a,-z-.14f,b,z+.14f,height(a),(height(b)-height(a))/(b-a),0,.17f,Mat::RoofSheet);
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
}
