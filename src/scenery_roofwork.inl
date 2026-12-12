// These trims are fitted to completed civilian roofs. The deck and upstand
// builders also serve player construction; they must not grow extra courses.
void coping(Painter& p,float l,float rear,float r,float front,float top,Mat m) {
    const float y=top+.042f;
    for(float v:{rear+.09f,front-.09f})
        formedBar(p,{(l+r)*.5f,y,v},{(r-l)*.5f+.054f,.078f,.144f},{1,.625f,1},m);
    for(float u:{l+.09f,r-.09f})
        formedBar(p,{u,y,(rear+front)*.5f},{.144f,.078f,(front-rear)*.5f-.234f},{1,.625f,1},m);
}

// Flat-ended thrown pots and rolled drums. The cylinder's axial coordinate
// is local X, so turn it upright and rasterize the identical circular section.
void roofDrum(Painter& p,float x,float z,float bottom,float top,float radius,Mat m) {
    p.columns(x-radius,z-radius,x+radius,z+radius,[&](int ix,int iz,float u,float v){
        if((u-x)*(u-x)+(v-z)*(v-z)<=radius*radius)p.span(ix,iz,bottom,top,m);
    });
    p.hull(4,{x,(bottom+top)*.5f,z},{0,(top-bottom)*.5f,0},{0,0,radius},{radius,0,0},m);
}
// A flat-ended rolled section on an arbitrary axis. The radial test and
// both cap cuts are those of the same finite cylinder sent to the index.
void barrel(Painter& p,V3 c,V3 axis,float half,float radius,Mat m,CivicInk ink=CivicInk::None) {
    V3 n=norm(axis),u=norm(cross(n,std::abs(n.y)<.9f?V3{0,1,0}:V3{0,0,1}));
    auto extent=[&](float a){return half*std::abs(a)+radius*std::sqrt(std::max(0.f,1-a*a));};
    V3 r{extent(n.x),extent(n.y),extent(n.z)};
    p.volume(c-r,c+r,[&](float x,float y,float z){
        V3 d=V3{x,y,z}-c;
        float t=dot(d,n);
        return t>=-half && t<half && dot(d,d)-t*t<=radius*radius?m:Mat::Air;
    });
    p.hull(4,c,n*half,u*radius,cross(n,u)*radius,m,ink);
}

void potStack(Painter& p,float x,float z,float base,float crown,bool pair) {
    p.box(x-.19f,base,z-.20f,x+.19f,crown,z+.20f,Mat::Brick);
    formedBar(p,{x,crown+.05f,z},{.245f,.078f,.254f},{1,.6875f,1},Mat::Concrete);
    roofDrum(p,x-(pair?.104f:0.f),z,crown+.10f,crown+.39f,pair?.098f:.122f,Mat::Brick);
    if(pair)roofDrum(p,x+.104f,z,crown+.10f,crown+.29f,.098f,Mat::Brick);
}

void roofCistern(Painter& p,float x,float z,float deck) {
    roofDrum(p,x,z,deck,deck+.16f,.40f,Mat::Concrete);
    roofDrum(p,x,z,deck+.16f,deck+.72f,.355f,Mat::Steel);
    roofDrum(p,x,z,deck+.72f,deck+.855f,.382f,Mat::RoofSheet);
    roofDrum(p,x+.15f,z,deck+.855f,deck+.99f,.115f,Mat::Steel);
}

// Small passive roof heater. A tilted glazed collector hangs from the
// header saddle; its lower end rests on the front rail, leaving air below.
void roofCollector(Painter& p,float x,float z,float deck) {
    constexpr Mat frame=Mat::Steel;
    p.box(x-.48f,deck,z,x+.48f,deck+.46f,z+.18f,frame);
    p.box(x-.48f,deck,z+.80f,x+.48f,deck+.16f,z+.96f,frame);
    pitchedPanel(p,x-.43f,z+.09f,x+.43f,z+.90f,deck+.46f,0,-.40f,.146f,Mat::Glass);
    for(float u:{x-.51f,x+.51f})
        p.hull(ShellShape::backedBox({.625f,1,1}),{u,deck+.374f,z+.495f},
               {.08f,0,0},{0,.095f,0},{0,-.162f,.405f},frame);
    barrel(p,{x,deck+.61f,z+.068f},{1,0,0},.612f,.162f,frame,CivicInk::Enamel);
}

// Wired glass carried above the sheet on folded metal returns. The bars
// across the light follow the rake too; only those bars divide the panes.
void raisedLight(Painter& p,float l,float back,float r,float front,float y,float slope,float thick,int panes) {
    constexpr float lift=.113f,lip=.081f;
    const float u=(l+r)*.5f,v=(back+front)*.5f;
    // Stop both the pane and its controls at the inner faces. Counting the
    // steel row as missing glass would punch holes in an intact edge.
    pitchedPanel(p,l+lip,back+lip,r-lip,front-lip,y+lift+lip*slope,slope,0,thick,Mat::Glass);
    auto rail=[&](float x,float z,float half,float depth,bool edge){
        float top=y+(x-l)*slope+thick+lift;
        // Carry the deep outside return down into the sheet. A shallow
        // bead alone would leave a gap on the steep cottage pitch.
        p.hull(ShellShape::backedBox({1,edge?1.f:.5f,1}),{x,top+(edge?-.073f:.028f),z},
               {half,slope*half,0},{0,edge?.133f:.073f,0},{0,0,depth},
               Mat::Steel,edge?CivicInk::Enamel:CivicInk::None);
    };
    for(float x:{l,r})rail(x,v,lip,(front-back)*.5f,true);
    for(float z:{back,front})rail(u,z,(r-l)*.5f+lip,lip,true);
    for(int i=1;i<panes;++i)rail(u,back+(front-back)*i/panes,(r-l)*.5f,.073f,false);
}

// A complete strip of a slope, with the centre sheet replaced by glass.
// Neither the control spans nor the metal sheets continue under the light.
void roofLight(Painter& p,float l,float back,float r,float front,float y,float slope,float thick,
               float a,float b) {
    pitchedPanel(p,l,back,a,front,y,slope,0,thick,Mat::RoofSheet);
    pitchedPanel(p,b,back,r,front,y+(b-l)*slope,slope,0,thick,Mat::RoofSheet);
    raisedLight(p,a,back,b,front,y+(a-l)*slope,slope,thick,front-back>1.f?2:1);
}

// Fix the fall pipe to an end pier. Across the back of a wide cottage the
// trough runs in X; on a deep plan it follows the right-hand eave in Z.
void eaveDrain(Painter& p,float x,float z,float y,bool across) {
    const float u=across?-x+.15f:x+.113f,v=across?-z-.113f:-z+.15f;
    if(across)formedBar(p,{0,y,-z-.207f},{x+.15f,.077f,.105f},{1,.625f,.6875f},Mat::Steel);
    else formedBar(p,{x+.187f,y,0},{.104f,.077f,z+.15f},{.6875f,.625f,1},Mat::Steel);
    formedBar(p,{u,(y+.16f)*.5f,v},{.093f,(y-.16f)*.5f,.093f},{.5f,1,.5f},Mat::Steel);
    for(float h:{y-.09f,.20f}) {
        const float offset=h>.20f?-.025f:.051f;
        formedBar(p,{u+(across?0:offset),h,v-(across?offset:0)},
                  {across?.091f:.14f,.084f,across?.14f:.091f},{.75f,.875f,.75f},Mat::Steel);
    }
}

void hippedWing(Painter& p,float x,float z,float h,float pitch,Mat roof) {
    const Painter::RoofPlane planes[]={{h+pitch*z,0,pitch},{h+pitch*z,0,-pitch},
                                       {h+.67f*x,.67f,0},{h+.67f*x,-.67f,0}};
    p.columns(-x-.20f,-z-.20f,x+.20f,z+.20f,[&](int ix,int iz,float u,float v){
        float y=h+std::min(pitch*(z-std::abs(v)),.67f*(x-std::abs(u)));
        p.span(ix,iz,y,y+.18f,roof);
    });
    p.foldedSheet(-x-.20f,-z-.20f,x+.20f,z+.20f,.18f,roof,planes);
    // The four folded hip caps follow the actual intersection of the long
    // and short pitches. Their ends stop inside the existing eave cuts.
    const float ratio=pitch/.67f,tip=x-z*ratio,run=(z+.122f)*.5f;
    for(float sx:{-1.f,1.f})for(float sz:{-1.f,1.f})
        p.hull(ShellShape::backedBox({.875f,.8125f,1}),
               {sx*(tip+run*ratio),h+pitch*(z-run)+.18f,sz*run},
               {sx*.079f,0,-sz*.079f*ratio},{0,.081f,0},{sx*run*ratio,-pitch*run,sz*run},Mat::Steel);
}
