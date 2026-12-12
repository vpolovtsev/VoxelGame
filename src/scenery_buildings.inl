// Local +Z is the public entrance. Distances describe finished faces, not textures.
namespace {
enum class Face { Front, Back, Left, Right };
enum class Light { Open, Pane, Paired, OpenDoorWithSidelight, Patched };
struct Facade {
    Painter& p;
    Face side;
    float edge; // signed local x or z of the outside face
    Mat wall;
    float depth = .34f;
    Mat panel = wall; // infill between piers, above and below the glazing
    float inset = 0;

    V3 across() const {return side==Face::Front || side==Face::Back?V3{1,0,0}:V3{0,0,1};}
    V3 out() const {
        if(side==Face::Front || side==Face::Back)return {0,0,side==Face::Front?1.f:-1.f};
        return {side==Face::Right?1.f:-1.f,0,0};
    }
    V3 point(float u,float y) const {
        return side==Face::Front || side==Face::Back?V3{u,y,edge}:V3{edge,y,u};
    }

    // u runs in x on an end wall and in z on a side wall. d goes into the room.
    void band(float left,float right,float low,float high,float d0,float d1,Mat m) const {
        switch(side) {
        case Face::Front: p.box(left,low,edge-d1,right,high,edge-d0,m); break;
        case Face::Back:  p.box(left,low,edge+d0,right,high,edge+d1,m); break;
        case Face::Right: p.box(edge-d1,low,left,edge-d0,high,right,m); break;
        case Face::Left:  p.box(edge+d0,low,left,edge+d1,high,right,m); break;
        }
    }
    void opening(float l,float r,float base,float top,float sill,float head,Light light) const {
        if(sill>base)band(l,r,base,sill,inset,depth,panel);
        if(head<top)band(l,r,head,top,inset,depth,panel);
        if(light!=Light::Open) {
            float center=(l+r)*.5f;
            float pane=light==Light::OpenDoorWithSidelight?r-.36f:light==Light::Patched?center:l;
            band(pane,r,sill,head,depth-.15f,depth,Mat::Glass);
            if(light==Light::Paired || light==Light::OpenDoorWithSidelight) {
                float jamb=light==Light::Paired?center:pane;
                band(jamb-.068f,jamb+.068f,sill,head,depth-.20f,depth,Mat::Steel);
            }
            if(light==Light::Patched) {
                // One sash is missing. Timber bridges the hole but daylight
                // remains above and below it; the other half is still glass.
                float y=sill+(head-sill)*.36f;
                band(l-.07f,center+.08f,y,y+.18f,.015f,.18f,Mat::Wood);
            }
        }
    }
    void bay(float left,float right,float base,float top,float width,float sill,float head,Light light,float offset=0) const {
        float center=(left+right)*.5f+offset, l=center-width*.5f, r=center+width*.5f;
        band(left,l,base,top,0,depth,wall);
        band(r,right,base,top,0,depth,wall);
        opening(l,r,base,top,sill,head,light);
    }
    struct Cut { float l,r; Light light; };
    template<class Layout>
    void strip(float left,float right,int bays,float base,float top,float sill,float head,Layout layout) const {
        // One real pier between lights. In plain masonry the sill and head
        // courses can also run through, rather than linking five boxes per bay.
        if(panel==wall && inset==0) {
            if(sill>base)band(left,right,base,sill,0,depth,wall);
            if(head<top)band(left,right,head,top,0,depth,wall);
            base=sill;top=head;
        }
        float pier=left;
        for(int i=0;i<bays;++i) {
            const Cut cut=layout(i);
            band(pier,cut.l,base,top,0,depth,wall);
            opening(cut.l,cut.r,base,top,sill,head,cut.light);
            pier=cut.r;
        }
        band(pier,right,base,top,0,depth,wall);
    }
    void windows(float extent,int bays,float base,float top,float fraction,float sill,float head,Light light,float offset=0) const {
        float left=offset-extent,pitch=2*extent/bays;
        strip(left,offset+extent,bays,base,top,sill,head,[&](int i){
            float center=left+(i+.5f)*pitch;
            return Cut{center-.5f*pitch*fraction,center+.5f*pitch*fraction,light};
        });
    }
};

// Walkable top faces meet the upper boundary of their last solid course.
// Under an overhang, stepHeight uses those cells rather than the roof.
void footing(Painter& p,float x,float z) { p.box(-x,-.40f,-z,x,Pitch,z,Mat::Concrete); }

void parapet(Painter& p,float x0,float z0,float x1,float z1,float h,Mat curb,float upstand) {
    float top=h+.17f+upstand;
    p.box(x0,h+.17f,z0,x1,top,z0+.18f,curb);
    p.box(x0,h+.17f,z1-.18f,x1,top,z1,curb);
    p.box(x0,h+.17f,z0+.18f,x0+.18f,top,z1-.18f,curb);
    p.box(x1-.18f,h+.17f,z0+.18f,x1,top,z1-.18f,curb);
}

void flatRoof(Painter& p,float x0,float z0,float x1,float z1,float h,Mat deck,Mat curb,float upstand) {
    p.box(x0,h,z0,x1,h+.17f,z1,deck);
    parapet(p,x0,z0,x1,z1,h,curb,upstand);
}

#include "scenery_exterior.inl"

constexpr float canvasPurlin=.92f;
// The roof is a coat over open attic space; the two triangular gable ends meet
// its underside. Only the thin occupied span of each roof column is visited.
void gableRoof(Painter& p,float a,float b,float h,float pitch,float overhang,bool alongX,Mat roof,Mat wall,bool dormer=false) {
    // In a deep cottage, one slope lifts out over a side-facing attic light.
    // It starts flush at splice and actually replaces part of the main pitch.
    constexpr float splice=.17f,back=-.45f,front=.92f,fall=.11f,cheek=.19f;
    float nose=a-.11f,join=h+(a-splice)*pitch;
    // Only the canvas between the two intermediate purlins has slack.
    // Carry the same shallow trough through the editable spans and both
    // halves of the fly-covered roof, leaving the end frames taut.
    const float slack=roof==Mat::Fabric?((p.palette&1u)?.12f:.085f):0.f;
    // On long ridges the two end strips are the solid timber bargeboards.
    // Give them their own columns: a thin board laid over the roof would
    // steal its outer controls in a staircase along the diagonal.
    const float endX=alongX?a:a+overhang;
    p.columns(-endX,-b-overhang,endX,b+overhang,[&](int ix,int iz,float x,float z){
        float across=alongX?std::abs(z):std::abs(x), end=alongX?std::abs(x):std::abs(z);
        float width=alongX?b:a,length=alongX?a:b, level=h+(width-across)*pitch;
        if(slack && end<canvasPurlin && across<b)
            level-=slack*(1-std::max(end/canvasPurlin,across/b));
        if(end>=length-.27f && end<length && across<width)p.span(ix,iz,h,level,wall);
        if(dormer && x>=splice && x<nose && z>=back && z<front) {
            float lifted=join-(x-splice)*fall;
            if(z<back+cheek || z>=front-cheek)p.span(ix,iz,level,lifted,wall);
            p.span(ix,iz,lifted,lifted+.18f,Mat::RoofSheet);
        }else p.span(ix,iz,level,level+.18f,roof);
    });
    float ridge=h+(alongX?b:a)*pitch;
    if(alongX) {
        auto taut=[&](float l,float r){
            p.sheet(l,-b-overhang,r,0,h-overhang*pitch,0,pitch,.18f,roof);
            p.sheet(l,0,r,b+overhang,ridge,0,-pitch,.18f,roof);
        };
        if(slack) {
            taut(-a,-canvasPurlin);
            taut(canvasPurlin,a);
            // Each pitch fans from the low point to three taut edges.
            // The eaves sit on the porch beam and rear wall, not through them.
            const V3 dip{0,ridge-slack,0},skin{0,.18f,0};
            for(float z:{-b,b}) {
                p.triPrism(dip,{-canvasPurlin,h,z},{canvasPurlin,h,z},skin,roof);
                for(float x:{-canvasPurlin,canvasPurlin})
                    p.triPrism(dip,{x,ridge,0},{x,h,z},skin,roof);
            }
            p.sheet(-canvasPurlin,-b-overhang,canvasPurlin,-b,h-overhang*pitch,0,pitch,.18f,roof);
            p.sheet(-canvasPurlin,b,canvasPurlin,b+overhang,h,0,-pitch,.18f,roof);
        }else taut(-a,a);
        for(float u:{-a-overhang,a}) {
            pitchedPanel(p,u,-b-overhang,u+overhang,0,h-overhang*pitch-.032f,0,pitch,.25f,Mat::Wood);
            pitchedPanel(p,u,0,u+overhang,b+overhang,ridge-.032f,0,-pitch,.25f,Mat::Wood);
        }
        for(float x:{-a,a-.27f})p.triPrism({x,h,-b},{x,h,b},{x,ridge,0},{.27f,0,0},wall);
    }else {
        p.sheet(-a-overhang,-b-overhang,0,b+overhang,h-overhang*pitch,pitch,0,.18f,roof);
        if(!dormer)p.sheet(0,-b-overhang,a+overhang,b+overhang,ridge,-pitch,0,.18f,roof);
        else {
            float sill=h+(a-nose)*pitch,head=join-(nose-splice)*fall;
            p.sheet(0,-b-overhang,a+overhang,back,ridge,-pitch,0,.18f,roof);
            p.sheet(0,front,a+overhang,b+overhang,ridge,-pitch,0,.18f,roof);
            p.sheet(0,back,splice,front,ridge,-pitch,0,.18f,roof);
            p.sheet(nose,back,a+overhang,front,sill,-pitch,0,.18f,roof);
            // Folded zinc on the shallow dormer, even on a tiled cottage.
            // The two raised side seams terminate at the splice, not the ridge.
            p.sheet(splice,back,nose,front,join,-fall,0,.18f,Mat::RoofSheet);
            const float run=(nose-splice)*.5f;
            for(float v:{back+.065f,front-.065f})
                p.hull(ShellShape::backedBox({1,.6875f,.5625f}),{splice+run,join+.215f-fall*run,v},
                       {run,-fall*run,0},{0,.079f,0},{0,0,.081f},Mat::Steel);
            for(float v:{back,front-cheek})
                p.triPrism({splice,join,v},{nose,sill,v},{nose,head,v},{0,0,cheek},wall);
            Facade{p,Face::Right,nose,wall,.22f}.bay(back+cheek,front-cheek,sill,head,
                .71f,sill+.13f,head-.13f,Light::Pane);
        }
        for(float z:{-b,b-.27f})p.triPrism({-a,h,z},{a,h,z},{0,ridge,z},{0,0,.27f},wall);
    }
}

void airHandler(Painter& p,float x,float y,float z,float w,float l) {
    p.box(x-w+.07f,y,z-l+.07f,x+w-.07f,y+.15f,z+l-.07f,Mat::Concrete);
    // Four casing returns leave the circular impeller bed recessed below
    // the guard. The clear space above it has no plate or backing cells.
    const float r=std::min(w,l)-.135f;
    p.box(x-w,y+.15f,z-l,x+w,y+.29f,z+l,Mat::Steel);
    for(float u:{x-w,x+r})p.box(u,y+.29f,z-l,u+w-r,y+.52f,z+l,Mat::Steel,CivicInk::Enamel);
    for(float v:{z-l,z+r})p.box(x-r,y+.29f,v,x+r,y+.52f,v+l-r,Mat::Steel,CivicInk::Enamel);
    roofDrum(p,x,z,y+.29f,y+.426f,r,Mat::Char);
    p.hull(ShellShape::backedBox({1,.5f,.5f}),{x,y+.46f,z},
           {r*.78f,0,r*.62f},{0,.073f,0},{-.059f,0,.077f},Mat::Steel);
    formedBar(p,{x,y+.566f,z},{w-.06f,.077f,.086f},{1,.6875f,.625f},Mat::Steel);
    // The coil is on the outside of the kerb-facing casing. Neither the
    // dark inset nor its two tilted louvers cap the fan opening above it.
    p.box(x-w+.085f,y+.16f,z+l-.075f,x+w-.085f,y+.50f,z+l+.07f,Mat::Char);
    for(float rise:{.245f,.425f})
        p.hull(ShellShape::backedBox({1,.375f,1}),{x,y+rise,z+l+.106f},
               {w-.094f,0,0},{0,.066f,0},{0,-.026f,.080f},Mat::Steel);
}

void apartment(Painter& p,Dice& rng) {
    constexpr float x=2.38f,z=2.69f,storey=1.36f;
    int floors=3+int(rng.next()*3);
    Mat brick=Mat::Brick, concrete=Mat::Concrete, steel=Mat::Steel;
    Mat deck=rng.next()<.70f?Mat::Asphalt:concrete;
    int washingFloor=1+int(rng.next()*(floors-1));
    float roofFront=floors>3?z-.85f:z;
    const bool rendered=(p.palette&1u)!=0;
    Facade back{p,Face::Back,-z,brick},right{p,Face::Right,x,brick};
    footing(p,x,z);
    entryFlags(p,0,z,.55f);
    for(int level=0;level<floors;++level) {
        float y=level*storey, top=y+storey;
        float street=(level+1==floors)?roofFront:z;
        // A rendered stair spine and a lighter recessed penthouse break up
        // the brick field without adding overlay walls across the openings.
        Facade front{p,Face::Front,street,street<z?Mat::Plaster:brick,.34f,
                     (rendered && level) || street<z?Mat::Plaster:brick,level?.078f:0.f};
        front.bay(-x,-.61f,y,top,1.22f,y+(level?.16f:.42f),top-.19f,level?Light::OpenDoorWithSidelight:Light::Paired);
        Facade{p,Face::Front,street,Mat::Plaster}.bay(-.61f,.61f,y,top,level?.62f:.91f,
            y+(level?.40f:0.f),top-.16f,level?Light::Pane:Light::Open);
        front.bay(.61f,x,y,top,1.12f,y+.42f,top-.19f,Light::Paired);
        streetSill(p,.88f,2.12f,y+.42f,street,concrete);
        if(!level)streetSill(p,-2.16f,-.83f,.42f,street,concrete);
        else {
            streetSill(p,-.373f,.373f,y+.40f,street,concrete);
            if(level==1)weatherHood(front,1.477f,1.23f,top-.115f,.395f,.198f,Mat::Fabric);
            if(level==2 && street==z)herbBox(p,1.55f,y+.415f,street+.117f);
        }
        back.windows(x,4,y,top,.57f,y+.46f,top-.25f,Light::Pane);
        // A corner ribbon of deep, framed windows or a long wall of brick
        // with discrete sun hoods. The last bay follows the terrace setback.
        float span=(z+street)*.5f;
        Facade left{p,Face::Left,-x,level && rendered?concrete:brick,.34f,brick,level && rendered?.105f:0.f};
        left.windows(span,3,y,top,.64f,y+.41f,top-.20f,Light::Paired,(street-z)*.5f);
        if(level) {
            weatherHood(back,(level&1?-.25f:.25f)*x,.86f,top-.205f,.149f,.084f,steel);
            if(!rendered)weatherHood(left,-z+span/3,span*.48f,top-.135f,.32f,.18f,Mat::Fabric);
        }
        Facade{p,Face::Right,x,Mat::Plaster}.bay(-z,-.76f,y,top,.53f,y+.53f,top-.20f,Light::Pane);
        // The paired sash and narrower return share courses and one pier
        // even where the terrace shortens the last opening.
        right.strip(-.76f,street,2,y,top,y+.41f,top-.20f,[&](int i){
            float c=(street+1.09f)*.5f,w=(street-1.09f)*.23f;
            return i?Facade::Cut{c-w,c+w,Light::Pane}:Facade::Cut{.165f-.58f,.165f+.58f,Light::Paired};
        });
        formedBar(p,{x+.026f,y+.342f,.165f},{.126f,.078f,.648f},{1,.625f,1},concrete);
        if(level==washingFloor)
            openShutters(right,.165f,y+.42f,top-.21f,1.16f,.285f,rendered?Mat::Wood:Mat::MarkGreen);
        if(level) {
            // The open return stair occupies the rear-right corner only.
            p.box(-x+.20f,y,-z+.20f,1.02f,y+.15f,z-.20f,concrete);
            p.box(1.02f,y,-.78f,x-.20f,y+.15f,z-.20f,concrete);
            // At the setback this landing runs the full width as a roof terrace.
            float l=street<z?-x:-2.28f,r=street<z?x:-.68f,edge=street<z?z:z+.46f;
            p.box(l,y,street-.28f,r,y+.16f,edge,concrete);
            const bool screened=level==(washingFloor==1?2:1);
            balconyGuard(p,l,r,y,street,edge,level==washingFloor,screened);
            if(street<z)herbBox(p,1.62f,y+.16f,edge-.355f);
        }
        // The final return flight serves the roof access housing as well.
        p.box(1.02f,y+.60f,-2.43f,x-.24f,y+.80f,-2.04f,concrete);
        for(int i=0;i<4;++i) {
            float run=i*.3275f,rise=(i+1)*storey/8;
            p.box(1.02f,y+rise-.24f,-1.10f-run,1.61f,y+rise,-.75f-run,concrete);
            p.box(1.61f,y+.67f+rise-.24f,-2.09f+run,x-.24f,y+.67f+rise,-1.74f+run,concrete);
        }
    }
    Facade{p,Face::Front,z,brick}.band(-.72f,.72f,1.20f,1.36f,-.37f,.25f,concrete);
    // Shared notice case on the ground-floor pier between the entrance and
    // the right-hand sash. Not an opaque rectangle across either opening.
    if(rng.next()<.64f)
        printTray(p,{.69f,.895f,z+.026f},.36f,.48f,StreetPrint::Market,Mat::Wood);
    float h=floors*storey;
    p.box(-x,h,-z,1.02f,h+.17f,roofFront,deck);
    p.box(1.02f,h,-.78f,x,h+.17f,roofFront,deck);
    p.box(1.02f,h,-z,x,h+.17f,-2.43f,deck);
    p.box(x-.24f,h,-2.43f,x,h+.17f,-.78f,deck);
    parapet(p,-x,-z,x,roofFront,h,brick,.24f);
    coping(p,-x,-z,x,roofFront,h+.41f,concrete);
    p.box(.84f,h,-2.55f,1.02f,h+1.27f,-.36f,brick);
    p.box(x-.24f,h,-2.55f,x-.06f,h+1.27f,-.36f,brick);
    p.box(.84f,h,-2.56f,x-.06f,h+1.27f,-2.38f,brick);
    Facade{p,Face::Front,-.36f,brick,.19f}.bay(.84f,x-.06f,h,h+1.27f,.73f,h,h+1.05f,Light::Open);
    pitchedPanel(p,.74f,-2.64f,x+.032f,-.206f,h+1.17f,0,.041f,.17f,Mat::RoofSheet);
    // Hopper on the street corner, taking runoff from the terrace rather
    // than terminating in mid-air below a set-back upper floor.
    rainHead(Facade{p,Face::Front,z,brick},x-.12f,(roofFront<z?h-storey+.15f:h+.33f));
    airHandler(p,-.93f,h+.17f,-1.37f,.48f,.38f);
    p.box(-.88f,h+.17f,-1.73f,.86f,h+.40f,-1.48f,steel);
    if(deck==concrete)roofCistern(p,-x+.72f,roofFront-.75f,h+.17f);
    else roofCollector(p,-.27f,roofFront-1.32f,h+.17f);
}

void shop(Painter& p,Dice& rng) {
    float x=1.89f+.24f*rng.next(),z=1.65f+.20f*rng.next();
    constexpr float h=1.88f;
    Mat wall=rng.next()<.56f?Mat::Plaster:Mat::Brick, steel=Mat::Steel;
    bool repairShop=rng.next()<.20f;
    footing(p,x,z);
    entryFlags(p,.04f,z,.525f);
    Facade front{p,Face::Front,z,wall,.41f};
    // Keep a full corner pier behind the end of each recess. The side walls
    // must not occupy the backing cells of the outer panes.
    front.bay(-x,-.47f,0,h,x-1.f,.25f,1.43f,Light::Paired,.12f);
    // The shop door is set back between two display reveals, not inside a
    // flat strip of glass. The recess stays open right down to the footing.
    Facade{p,Face::Front,z-.34f,wall}.bay(-.47f,.55f,0,h,.77f,0,1.46f,Light::Open);
    Mat shopfront=repairShop?steel:Mat::MarkGreen;
    for(float u:{-.49f,.42f})p.box(u,0,z-.39f,u+.14f,h,z,shopfront);
    p.box(-.47f,1.46f,z-.40f,.55f,h,z,wall);
    front.bay(.55f,x,0,h,x-1.06f,.25f,1.43f,repairShop?Light::Patched:Light::Pane,-.13f);
    streetSill(p,-x+.31f,-.57f,.25f,z,Mat::Wood);
    streetSill(p,.63f,x-.31f,.25f,z,Mat::Wood);
    for(float side:{-1.f,1.f}) {
        float u=side*(x-.296f);
        formedBar(p,{u,.862f,z+.021f},{.092f,.70f,.095f},{.75f,1,.625f},shopfront);
    }
    // Upper ventilator lights read separately from the recessed display
    // panes. Both shopfronts end at their reveals, not at the door centre.
    for(auto ends:{V2{-x+.385f,-.615f},V2{.675f,x-.385f}})
        formedBar(p,{(ends.x+ends.z)*.5f,1.19f,z-.209f},
                  {(ends.z-ends.x)*.5f,.071f,.081f},{1,.5f,.8125f},steel);
    Facade service{p,Face::Left,-x,wall,.34f,repairShop?Mat::Brick:Mat::Plaster};
    service.windows(z,2,0,h,.54f,.60f,1.46f,Light::Paired);
    weatherHood(service,-z*.5f,z*.66f,1.53f,.14f,.075f,Mat::RoofSheet);
    Facade{p,Face::Right,x,wall}.windows(z,2,0,h,.43f,.75f,1.49f,Light::Pane);
    for(float v:{-z*.5f,z*.5f})
        formedBar(p,{x+.032f,.68f,v},{.137f,.079f,z*.25f},{1,.625f,1},Mat::Concrete);
    Facade back{p,Face::Back,-z,wall};
    back.bay(-x,.24f,0,h,.9f,0,1.38f,Light::Open);
    back.bay(.24f,x,0,h,.90f,.88f,1.48f,Light::Paired);
    weatherHood(back,(-x+.24f)*.5f,1.14f,1.62f,.39f,.154f,Mat::RoofSheet);
    // Rear stockroom; front sales floor remains clear from door to counter.
    p.box(.33f,.12f,-1.59f,.51f,1.88f,-.14f,wall);
    p.box(.43f,.12f,-.33f,1.52f,.73f,-.08f,Mat::Wood);
    Mat deck=rng.next()<.62f?Mat::Asphalt:Mat::Concrete;
    // Finish the roof before fitting anything to its front edge. At an
    // aligned frontage the thin sign and the parapet share their outer row
    // of control cells; the mounted stock must own that row, not the brick.
    if(repairShop) {
        flatRoof(p,-x,-z,x,z,h,deck,wall,.20f);
        coping(p,-x,-z,x,z-.062f,h+.37f,Mat::Concrete);
        airHandler(p,-.98f,h+.17f,-.83f,.56f,.40f);
        p.box(-1.04f,h+.17f,-.95f,-.79f,h+.37f,.99f,steel);
        front.band(-x+.14f,x-.14f,1.47f,1.67f,-.18f,.08f,steel);
        pitchedPanel(p,-x+.08f,z+.02f,-.47f,z+.46f,1.60f,0,-.37f,.14f,Mat::RoofSheet);
        printTray(p,{x-.79f,1.90f,z+.026f},.99f,.66f,StreetPrint::Cycles,Mat::Wood);
    }else {
        shopLantern(p,x,z,h,wall,deck);
        herbBox(p,1.22f,-.052f,z+.28f);
        roofDrum(p,-x+.62f,-z+.544f,h+.17f,h+.57f,.142f,steel);
        roofDrum(p,-x+.62f,-z+.544f,h+.57f,h+.706f,.204f,Mat::RoofSheet);
        shopBlind(p,-x+.08f,x-.08f,z,1.72f,.72f);
        printTray(p,{.51f,2.155f,z+.026f},1.86f,.62f,StreetPrint::Coffee,Mat::Wood);
        p.hull(ShellShape::backedBox({1,.625f,1}),{.51f,2.537f,z+.039f},
               {1.04f,0,0},{0,.078f,0},{0,-.014f,.096f},Mat::RoofSheet);
        shopBlade(p,-x+.20f,h+.16f,z);
    }
    rainHead(back,x-.17f,h+.36f);
}

void house(Painter& p,Dice& rng) {
    bool wing=rng.next()<.44f,timber=rng.next()<.58f;
    float x=wing?1.67f:1.30f+.20f*rng.next(),z=wing?1.15f:1.64f+.16f*rng.next(),h=wing?1.74f:1.60f;
    Mat wall=timber?Mat::Wood:(rng.next()<.44f?Mat::Plaster:Mat::Brick);
    Mat roof=timber?Mat::TileRoof:Mat::RoofSheet;
    bool dryLot=p.w.get(cell(p.f.c.x),cell(p.floor)-1,cell(p.f.c.z))==Mat::Sand;
    if(dryLot)wall=Mat::Plaster;
    bool boarded=rng.next()<.23f;
    footing(p,x,z);
    Facade front{p,Face::Front,z,wall};
    front.bay(-x,-.43f,0,h,.64f,.51f,1.25f,Light::Pane);
    front.bay(-.43f,.44f,0,h,.66f,0,1.30f,Light::Open);
    front.bay(.44f,x,0,h,.68f,.51f,1.25f,boarded?Light::Patched:Light::Pane);
    const float sash=(x+.44f)*.5f;
    streetSill(p,sash-.39f,sash+.39f,.51f,z,Mat::Concrete);
    if(wing && !boarded)openShutters(front,sash,.51f,1.25f,.68f,.22f,Mat::MarkGreen);
    Facade back{p,Face::Back,-z,wall};
    if(wing) {
        // Accreted washhouse in the back corner, below the main house eaves.
        float l=.18f,r=x,rear=-2.14f;
        back.bay(-x,l,0,h,1.03f,.48f,1.25f,Light::Paired);
        back.bay(l,r,0,h,.76f,0,1.26f,Light::Open);
        p.box(l,-.32f,rear,r,Pitch,-z+.12f,Mat::Concrete);
        Facade{p,Face::Back,rear,wall,.23f}.bay(l,r,0,1.30f,.67f,.52f,1.11f,Light::Pane);
        p.box(l,0,rear,l+.23f,1.30f,-z,wall);
        p.box(r-.23f,0,rear,r,1.30f,-z,wall);
        if(p.palette&2u) {
            // A cross-gabled kitchen rather than another continuous lean-to.
            // The ridge tucks into the back wall below the main eave.
            const float mid=(l+r)*.5f,peak=1.545f,slope=(peak-1.30f)/(r-mid);
            p.columns(l,rear,r,rear+.23f,[&](int ix,int iz,float u,float){
                p.span(ix,iz,1.30f,peak-slope*std::abs(u-mid),wall);
            });
            p.triPrism({l,1.30f,rear},{r,1.30f,rear},{mid,peak,rear},{0,0,.23f},wall);
            pitchedPanel(p,l-.13f,rear-.14f,mid,-z,1.30f-.13f*slope,slope,0,.16f,roof);
            pitchedPanel(p,mid,rear-.14f,r+.14f,-z,peak,-slope,0,.16f,roof);
            formedBar(p,{mid,peak+.19f,(rear-.14f-z)*.5f},{.092f,.075f,(.14f-z-rear)*.5f},
                      {1,.625f,1},Mat::Steel);
        }else {
            auto height=[&](float v){return 1.29f+.27f*(v-rear);};
            p.columns(l,rear,r,-z,[&](int ix,int iz,float u,float v){
                if(u<l+.23f || u>r-.23f || v<rear+.23f)p.span(ix,iz,1.30f,height(v),wall);
            });
            pitchedPanel(p,l-.13f,rear-.14f,r+.14f,-z+.22f,height(rear-.14f),0,.27f,.17f,Mat::RoofSheet);
            p.ramp(l,rear,r,rear+.23f,1.30f,height(rear),height(rear+.23f),false,wall);
            for(float u:{l,r-.23f})p.ramp(u,rear+.23f,u+.23f,-z,1.30f,height(rear+.23f),height(-z),false,wall);
        }
        weatherHood(back,(l-x)*.5f,1.18f,1.565f,.203f,.092f,Mat::RoofSheet);
    }else back.windows(x,2,0,h,.55f,.48f,1.24f,Light::Paired);
    Mat trim=timber?Mat::Wood:Mat::Concrete;
    for(int dir:{-1,1}) {
        Facade side{p,dir>0?Face::Right:Face::Left,dir*x,wall};
        side.windows(z,2,0,h,.52f,.51f,1.28f,Light::Paired);
        if(dir<0 && !boarded) {
            // A pair of pivoted ventilator slats sit in one reveal. Neither
            // they nor the tie beam occupy a new column in the side lane.
            Facade reveal{p,Face::Left,-x+.165f,wall};
            for(float y:{1.116f,1.272f})
                weatherHood(reveal,(p.palette&4u?-.5f:.5f)*z,z*.52f,y,.165f,.079f,
                            wall==Mat::Wood?Mat::MarkGreen:Mat::Wood);
        }
        if(wing || dryLot)side.band(-z,z,1.29f,1.438f,0,.165f,trim);
    }
    for(float v:{-z*.5f,z*.5f})
        formedBar(p,{x+.03f,.44f,v},{.138f,.075f,z*.26f+.057f},{1,.6875f,1},Mat::Concrete);
    if(dryLot) {
        // Low rendered roof with a screened parapet on the exposed side;
        // the shady veranda and washhouse do not have to change footprint.
        flatRoof(p,-x,-z,x,z,h,Mat::Concrete,wall,.25f);
        coping(p,-x,-z,x,z,h+.42f,Mat::Steel);
        roofCistern(p,-x+.71f,-z+.73f,h+.17f);
        back.band(-x,-.11f,h+.40f,h+.63f,0,.19f,wall);
        rainHead(back,-x+.14f,h+.40f);
        roofCollector(p,.65f,-z+.38f,h+.17f);
    }else {
        const bool hip=wing && !boarded && (p.palette&5u)!=0;
        const float pitch=wing?(.48f+.055f*(p.palette&3u)):.64f;
        if(hip)hippedWing(p,x,z,h,pitch,roof);
        else gableRoof(p,x,z,h,pitch,.20f,wing,roof,wall,!wing && !boarded);
        const float run=hip?x-z*pitch/.67f:(wing?x:z)+.20f;
        barrel(p,{0,h+(wing?z:x)*pitch+.153f,0},wing?V3{1,0,0}:V3{0,0,1},run,.104f,Mat::Steel);
        eaveDrain(p,x,z,h-.20f*pitch,wing);
        potStack(p,.68f,-z+.65f,1.40f,h+1.03f,wing);
        if(!hip) {
            // One exposed king-post frame under the gable overhang.
            Face end=wing?Face::Right:Face::Front;
            Facade rake{p,end,wing?x:z,wall};
            float half=wing?z:x;
            rake.band(-half,half,h-.14f,h,-.154f,0,Mat::Wood);
            rake.band(-.08f,.08f,h,h+(half-.05f)*pitch,-.154f,0,Mat::Wood);
            float span=half*.5f,rise=span*pitch-.053f;
            for(float d:{-1.f,1.f})
                p.hull(ShellShape::backedBox({1,.625f,1}),rake.point(d*(span+.06f)*.5f,h+rise*.5f)+rake.out()*.078f,
                       rake.across()*(d*(span-.06f)*.5f)+V3{0,rise*.5f,0},{0,.078f,0},rake.out()*.076f,Mat::Wood);
        }
    }
    float l=wing?-1.58f:-1.26f,r=wing?1.47f:.68f,edge=z+.63f;
    // Recess the tread into the deck rather than growing the cottage lot.
    constexpr float deck=2*Pitch;
    p.box(l,-.26f,z-.13f,r,deck,edge-.19f,Mat::Wood);
    p.box(l,-.26f,edge-.19f,-.44f,deck,edge,Mat::Wood);
    p.box(.44f,-.26f,edge-.19f,r,deck,edge,Mat::Wood);
    p.box(-.44f,-.21f,edge-.19f,.44f,Pitch,edge+.055f,Mat::Concrete);
    for(float u:{l+.13f,r-.13f}) {
        formedBar(p,{u,.741f,edge-.14f},{.091f,.56f,.091f},{.6875f,1,.6875f},Mat::Wood);
        float arm=u<0?.115f:-.115f;
        p.hull(ShellShape::backedBox({1,.625f,.5f}),{u+arm,1.088f,edge-.14f},
               {arm,.125f,0},{0,.081f,0},{0,0,.086f},Mat::Wood);
    }
    formedBar(p,{(l+r)*.5f,1.226f,edge-.14f},{(r-l)*.5f,.082f,.09f},{1,.8125f,1},Mat::Wood);
    pitchedPanel(p,l-.08f,z-.19f,r+.08f,edge+.05f,1.49f,0,-.28f,.16f,Mat::RoofSheet);
    formedBar(p,{(l+r)*.5f,1.249f,edge+.014f},{(r-l)*.5f+.08f,.08f,.08f},{1,.75f,.8125f},Mat::Steel);
    if(!boarded) {
        // A bench against the end post, outside the central approach.
        for(float v:{z+.07f,edge-.16f})p.box(l+.08f,deck,v,l+.34f,.41f,v+.13f,Mat::Wood);
        p.box(l+.04f,.40f,z+.05f,l+.38f,.55f,edge-.03f,Mat::Wood);
    }
}

void shed(Painter& p,Dice& rng) {
    if(rng.next()<.27f) {
        // Narrow masonry store and a later open cart bay. The two roof
        // planes have different setbacks; stay inside the normal shed lot.
        constexpr float a=.70f,b=1.62f,h=1.47f;
        footing(p,a,b);
        p.box(-a,0,-b,a,h,-b+.24f,Mat::Brick);
        p.box(-a,0,-b+.24f,-a+.22f,h,b,Mat::Brick);
        Facade{p,Face::Right,a,Mat::Brick,.22f}.windows(b,2,0,h,.50f,.64f,h-.21f,Light::Open);
        Facade{p,Face::Front,b,Mat::Brick,.22f}.bay(-a,a,0,h,.88f,.12f,1.18f,Light::Open);
        gableRoof(p,a,b,h,.57f,.13f,false,Mat::TileRoof,Mat::Brick);
        formedBar(p,{0,h+a*.57f+.19f,0},{.09f,.074f,b+.134f},{1,.875f,1},Mat::Steel);
        streetSill(p,-.59f,.59f,1.41f,b,Mat::Wood);
        for(float z:{-.91f,.77f}) p.box(-1.38f,-.37f,z-.09f,-1.19f,1.04f,z+.09f,Mat::Wood);
        p.box(-1.38f,.96f,-1.10f,-1.19f,1.11f,.97f,Mat::Wood);
        pitchedPanel(p,-1.46f,-1.16f,-.68f,1.02f,1.02f,.31f,0,.15f,Mat::RoofSheet);
        for(float v:{-.91f,.77f})
            p.hull(ShellShape::backedBox({1,.625f,.5f}),{-1.123f,.893f,v},
                   {.184f,.236f,0},{0,.084f,0},{0,0,.092f},Mat::Wood);
        return;
    }
    float bay=rng.next();
    bool longBay=bay<.55f;
    float x=longBay?.92f:1.28f,z=longBay?1.76f:1.43f,h=1.29f;
    footing(p,x,z);
    Facade front{p,Face::Front,z,Mat::Wood};
    float opening=longBay?1.10f:1.44f;
    front.bay(-x,x,0,h,opening,0,1.10f,Light::Open);
    front.band(-x+.06f,-opening*.5f,0,1.09f,-.14f,.06f,Mat::Wood);
    front.band(-x+.05f,x-.04f,1.08f,1.24f,-.12f,.12f,Mat::Steel);
    const float cut=-opening*.5f;
    p.hull(ShellShape::backedBox({1,.8125f,.4375f}),{(cut-x+.06f)*.5f,.594f,z+.16f},
           {(cut+x-.09f)*.5f,.37f,0},{0,.098f,0},{0,0,.084f},Mat::Steel);
    Facade{p,Face::Left,-x,Mat::Wood}.bay(-z,z,0,h,1.01f,.51f,1.04f,Light::Paired);
    p.box(x-.23f,0,-z,x,h,z,Mat::Wood);
    p.box(-x,0,-z,x,h,-z+.23f,Mat::Wood);
    if(longBay) {
        // Shallow single-pitch field shelter, distinct from the gabled workshop.
        auto height=[&](float u){return h+(x-u)*.27f;};
        p.columns(-x,-z,x,z,[&](int ix,int iz,float u,float v){
            if(std::abs(v)>z-.23f || std::abs(u)>x-.23f)p.span(ix,iz,h,height(u),Mat::Wood);
        });
        float high=height(-x-.14f);
        if(bay<.32f) {
            pitchedPanel(p,-x-.14f,-z-.14f,x+.14f,-1.12f,high,-.27f,0,.17f,Mat::RoofSheet);
            roofLight(p,-x-.14f,-1.12f,x+.14f,.42f,high,-.27f,.17f,-.61f,-.035f);
            pitchedPanel(p,-x-.14f,.42f,x+.14f,z+.14f,high,-.27f,0,.17f,Mat::RoofSheet);
        }else pitchedPanel(p,-x-.14f,-z-.14f,x+.14f,z+.14f,high,-.27f,0,.17f,Mat::RoofSheet);
        formedBar(p,{x+.123f,h-.025f,0},{.093f,.08f,z+.13f},{.75f,.625f,1},Mat::Steel);
        // A turned-up high verge and two pressed seams frame the unlit
        // shelter; on the glazed version the kerb itself breaks up the slope.
        formedBar(p,{-x-.052f,high+.155f,0},{.086f,.102f,z+.14f},{.75f,1,1},Mat::Steel);
        if(bay>=.32f)for(float v:{-.77f,.77f})
            p.hull(ShellShape::backedBox({1,.625f,.5f}),{0,height(0)+.199f,v},
                   {x+.14f,-.27f*(x+.14f),0},{0,.078f,0},{0,0,.087f},Mat::Steel);
        for(float v:{-z,z-.23f})p.ramp(-x,v,x,v+.23f,h,height(-x),h,true,Mat::Wood);
        for(float u:{-x,x-.23f})p.ramp(u,-z+.23f,u+.23f,z-.23f,h,height(u),height(u+.23f),true,Mat::Wood);
        rainHead(Facade{p,Face::Right,x,Mat::Wood},-z+.21f,h+.12f);
    }else loftRoof(p,x,z,h,bay<.80f);
    // Flush iron straps let into the blind barn wall. A diagonal crosses
    // only one bay; the rest stays exposed siding.
    const float center=bay<.50f?-.50f*z:.50f*z;
    for(float v:{center-.43f*z,center+.43f*z})
        p.box(x-.152f,.11f,v-.085f,x,1.29f,v+.085f,Mat::Steel);
    p.hull(ShellShape::backedBox({1,1,1}),{x-.076f,.70f,center},
           {.076f,0,0},{0,.51f,-.417f*z},{0,0,.094f},Mat::Steel);
    p.box(x-.91f,.10f,-z+.16f,x-.18f,.61f,-z+.44f,Mat::Wood);
}
} // namespace
