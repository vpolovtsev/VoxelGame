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

// Keep the panel seams and their editable controls in the same plane on
// grades. Only the coachwork tilts; each wheel sits at its own contact.
struct CarBody {
    Painter& painter;
    float lift,roll,rake;
    V3 axis(V3 v) const {return {v.x,v.y+roll*v.x+rake*v.z,v.z};}
};
template<bool corner=false>
void civilPanel(const CarBody& body,V3 c,V3 a,V3 b,V3 d,Mat m,CivicInk ink,V3 visible={1,1,1},uint8_t stock=0) {
    civilPanel<corner>(body.painter,body.axis(c)+V3{0,body.lift,0},body.axis(a),body.axis(b),body.axis(d),
                       m,ink,visible,stock);
}

// The bonnet and the tail share a stamping, but not a pitch or a depth.
// The middle closes the luggage bay; only the two shoulders pass over tyres.
void coachEnd(const CarBody& p,Mat paint,float width,float axle,int end) {
    constexpr auto finish=CivicInk::Enamel;
    constexpr float run=.306f,wing=.125f;
    const float slope=end>0?-.147f:-.039f,depth=end>0?.081f:.150f,taper=end>0?.034f:.027f;
    const float inner=width-.214f,outer=width-taper,bank=-.034f/(outer-inner);
    const float crown=.537f+slope*run;
    civilPanel(p,{0,crown-depth,axle},{inner+.026f,0,0},{0,depth,0},{0,end*slope*run,run},paint,finish);
    for(int s:{-1,1}){
        // Evaluate the shoulder height at the actual X of the narrowing
        // strip so the swage meets the centre pressing all the way along.
        float x=outer-wing;
        civilPanel(p,{s*x,crown+bank*(x-inner)-.043f,axle},{s*wing,bank*wing,0},{0,.074f,0},
                   {-s*end*taper,end*(slope*run-bank*taper),run},paint,finish,{1,.625f,1});
        // Two triangular returns and the underside of the shoulder bound
        // a real wheel opening. The hems end inside the sill and bumper.
        for(int d:{-1,1}){
            float edge=outer-d*taper;
            V3 corner{s*(edge-.153f),crown+d*slope*run+bank*(edge-inner)-.044f,axle+end*d*run};
            V3 reach{s*d*taper*(.247f/run),-d*slope*.247f,-end*d*.247f},wall{s*.153f,0,0},drop{0,.185f-corner.y,0};
            civilPanel<true>(p,corner+(reach+wall+drop)*.5f,reach*.5f,wall*.5f,drop*.5f,paint,finish);
        }
    }
}

void parkedWheel(Painter& p,int side,float width,float axle,float contact) {
    const float track=width-.112f,y=contact-p.floor+.175f;
    // Separate circular contact patch and flat, slightly proud wheel face.
    // The tread and dish use the same radial coordinates as their finishes.
    auto barrel=[&](float x,float depth,float radius,Mat m){
        V3 c{side*x,y,axle},r{depth,radius,radius};
        p.volume(c-r,c+r,[=](float,float h,float z){
            return (h-y)*(h-y)+(z-axle)*(z-axle)<=radius*radius?m:Mat::Air;
        });
        p.hull(4,c,{depth,0,0},{0,radius,0},{0,0,radius},m,CivicInk::Wheel);
    };
    barrel(track,.098f,.200f,Mat::Char);
    barrel(width-.060f,.066f,.107f,Mat::Steel);
}

// A lowered window leaves a complete, open frame on the swung leaf.
void openCarDoor(const CarBody& p,Mat paint,float width,float rear,float front,float topFront,float high) {
    constexpr auto finish=CivicInk::Enamel;
    constexpr V3 along{-.56f,0,.82849f},out{.82849f,0,.56f};
    const V3 hinge{width-.051f,.366f,front},latch=hinge-along*(front-rear);
    civilPanel(p,(latch+hinge)*.5f,out*.074f,V3{0,.162f,0}+out*.012f,(hinge-latch)*.5f,
               paint,finish,{.625f,1,1});
    // The inner card is inset on the cabin side, not another coat on the
    // outside of the door. Its upper lip stops below the open window.
    civilPanel(p,(latch+hinge)*.5f-out*.083f,out*.073f,V3{0,.104f,0}+out*.008f,
               along*((front-rear)*.42f),Mat::Char,CivicInk::None,{.5f,1,1});
    V3 foot=latch+V3{0,.140f,0}+out*.012f,head=latch+V3{0,high-.394f,0}+along*.012f-out*.024f;
    V3 tip=head+along*(topFront-rear-.062f)-V3{0,.012f,0},lip=hinge+V3{0,.151f,0};
    civilPanel(p,(foot+head)*.5f,out*.075f,(head-foot)*.5f,along*.077f,paint,finish,{.375f,1,.375f});
    civilPanel(p,(head+tip)*.5f,out*.075f,{0,.076f,0},(tip-head)*.57f,paint,finish,{.375f,.3125f,1});
    civilPanel(p,(tip+lip)*.5f,out*.075f,(tip-lip)*.5f,along*.086f,paint,finish,{.375f,1,.375f});
}

#include "scenery_wreck.inl"

void roadsideCar(Painter& painter,bool wreck,uint32_t seed) {
    if(wreck){burntRoadsideShell(painter,seed);return;}
    const int model=seed%3u; // short hatch, long estate, high-roof courier
    const bool van=model==2,ajar=seed&4u;
    const float tail=model==0?-1.08f:-1.27f,nose=van?1.24f:1.18f;
    const float width=van?.54f:.49f,rearAxle=tail+.39f,frontAxle=nose-.39f;
    constexpr Mat steel=Mat::Steel,rubber=Mat::Char;
    constexpr Mat enamels[]={Mat::MarkBlue,Mat::RoofSheet,Mat::MarkGreen,Mat::MarkRed,Mat::Steel};
    Mat paint=enamels[(seed/3u)%std::size(enamels)];
    constexpr auto finish=CivicInk::Enamel;
    constexpr uint8_t glazing=12,tailLens=13;
    constexpr float belt=.518f,split=-.175f,splitHead=split-.025f;
    const float back=tail+(van?.113f:.158f),front=van?.741f:.556f;
    const float topBack=back+(model==0?.214f:van?.061f:.143f),topFront=van?.469f:.284f;
    const float high=van?1.139f:model==1?.807f:.795f,mid=(belt+high)*.5f,rise=(high-belt)*.5f;

    // Fit the two axle midpoints and the mean crossfall. A twisted
    // four-point footprint leaves opposite corners high by the same
    // amount: lift the shell clear of them and deepen the pan by that
    // amount to keep the lower pair attached.
    const float track=width-.112f;
    auto contact=[&](float x,float z){return painter.w.ground(painter.f.world(x,z));};
    const float rearL=contact(-track,rearAxle),rearR=contact(track,rearAxle);
    const float frontL=contact(-track,frontAxle),frontR=contact(track,frontAxle);
    const float rear=(rearL+rearR)*.5f,frontGrade=(frontL+frontR)*.5f;
    const float rake=(frontGrade-rear)/(frontAxle-rearAxle);
    const float roll=((rearR-rearL)+(frontR-frontL))/(4*track);
    const float twist=std::abs((rearR-rearL)-(frontR-frontL))*.25f;
    const CarBody p{painter,rear-painter.floor-rearAxle*rake+twist,roll,rake};

    // Two raked seat backs rise separately above the belt. Leave a sight
    // line between them, a low cushion on the pan and a clear footwell
    // under the deep dash return, visible through the open door.
    civilPanel(p,{0,.217f-.5f*twist,(nose+tail)*.5f},{width-.154f,0,0},{0,.078f+.5f*twist,0},
               {0,0,(nose-tail)*.5f-.060f},steel,CivicInk::None);
    civilPanel(p,{0,.329f,.094f},{.306f,0,0},{0,.074f,0},{0,.016f,.176f},
               Mat::Fabric,CivicInk::None,{1,.625f,1});
    const float seatRise=van?.216f:.159f;
    for(int s:{-1,1})
        civilPanel(p,{s*.166f,.310f+seatRise,-.071f},{.134f,0,0},{0,seatRise,-.055f},{0,0,.081f},
                   Mat::Fabric,CivicInk::None,{1,1,.625f});
    civilPanel(p,{0,.453f,front-.068f},{width-.158f,0,0},{0,.080f,.033f},{0,.026f,.134f},
               rubber,CivicInk::None,{1,.75f,1});
    civilPanel(p,{0,.193f,(frontAxle+rearAxle)*.5f},{width-.008f,0,0},{0,.070f,0},
               {0,0,(frontAxle-rearAxle)*.5f-.214f},rubber,CivicInk::None,{1,.625f,1});
    for(int s:{-1,1}){
        auto door=[&](float a,float b){
            civilPanel(p,{s*(width-.081f),.365f,(a+b)*.5f},{.075f,0,0},{s*.014f,.162f,0},
                       {0,0,(b-a)*.5f},paint,finish);
        };
        door(rearAxle+.249f,split-.007f);
        if(ajar&&s>0)openCarDoor(p,paint,width,split+.007f,frontAxle-.248f,topFront,high);
        else{
            door(split+.007f,frontAxle-.248f);
            civilPanel(p,{s*(width+.011f),.442f,split+.107f},{.076f,0,0},{-s*.029f,.072f,0},
                       {0,0,.074f},paint,finish,{.1875f,.1875f,1});
        }
    }
    // The last stamp owns shared controls: keep the arch returns on top
    // of the tyre shoulders where a control straddles both surfaces.
    parkedWheel(painter,-1,width,rearAxle,rearL);
    parkedWheel(painter,1,width,rearAxle,rearR);
    parkedWheel(painter,-1,width,frontAxle,frontL);
    parkedWheel(painter,1,width,frontAxle,frontR);
    coachEnd(p,paint,width,rearAxle,-1);
    coachEnd(p,paint,width,frontAxle,1);

    for(int s:{-1,1}){
        // Follow the mean rake of BOTH jambs. Take the mean of the two
        // clear spans too: the small difference at each corner is hidden
        // within its post rather than a pane crossing the centre stile.
        constexpr float reveal=.037f;
        const bool open=ajar&&s>0;
        auto light=[&](float a,float b,float c,float d,bool solid){
            const float foot=(a+b)*.5f,head=(c+d)*.5f;
            civilPanel(p,{s*(width-.097f),mid,(foot+head)*.5f},{.074f,0,0},
                       {-s*.024f,rise,(head-foot)*.5f},{0,0,(b-a+d-c)*.25f},
                       solid?paint:Mat::Glass,solid?finish:CivicInk::None,{.5f,1,1},solid?0:glazing);
        };
        if(!open)light(split,front-reveal,splitHead,topFront-reveal,false);
        light(back+reveal,split,topBack+reveal,splitHead,van);
        auto pillar=[&](float foot,float head,float depth,float gauge,Mat m,CivicInk ink){
            const float face=m==rubber?.5625f:.875f;
            civilPanel(p,{s*(width-.095f),mid,(foot+head)*.5f},{.076f,0,0},
                       {-s*.024f,rise,(head-foot)*.5f},{0,0,depth},m,ink,{face,1,gauge});
        };
        pillar(back+reveal,topBack+reveal,.096f,.875f,paint,finish);
        pillar(split,splitHead,.074f,1,rubber,CivicInk::None);
        pillar(front-reveal,topFront-reveal,.096f,.875f,paint,finish);
        if(!open)civilPanel(p,{s*(width+.037f),belt-.003f,front-.091f},{.080f,.013f*s,-s*.028f},
                            {0,.074f,0},{0,0,.075f},paint,finish,{1,.5f,.6875f});
    }
    auto screen=[&](float foot,float head){
        civilPanel(p,{0,mid,(foot+head)*.5f},{width-.135f,0,0},{0,rise,(head-foot)*.5f},{0,0,.104f},
                   Mat::Glass,CivicInk::None,{1,1,.4375f},glazing);
    };
    if(!van)screen(back-.008f,topBack-.008f);
    screen(front+.008f,topFront+.008f);

    const float roof=(topFront+topBack)*.5f,run=(topFront-topBack)*.5f+.051f,eave=width-.081f;
    civilPanel(p,{0,high+.022f,roof},{eave-.112f,0,0},{0,.071f,0},{0,-.006f,run},paint,finish,{1,.625f,1});
    for(int s:{-1,1}){
        civilPanel(p,{s*(eave-.068f),high+.001f,roof},{s*.072f,-.026f,0},{0,.071f,0},
                   {-s*.014f,-.002f,run},paint,finish,{1,.625f,1});
        if(model==1)civilPanel(p,{s*.306f,high+.085f,roof},{.072f,0,0},{0,.071f,0},{0,0,run-.083f},
                               steel,CivicInk::None,{.3125f,.5f,1});
        if(van){
            // Shallow pressed beads run the length of the cargo roof. At
            // the rear each loading leaf sweeps back to its own jamb;
            // the meeting edges stand proud of the recessed centre joint.
            civilPanel(p,{s*.186f,high+.062f,roof-.078f},{.072f,0,0},{0,.073f,0},{0,0,run-.182f},
                       paint,finish,{.6875f,.4375f,1});
            const float half=(width-.135f)*.5f;
            civilPanel(p,{s*(half+.008f),mid,(back+topBack)*.5f-.041f},{s*half,0,.034f},
                       {0,rise,(topBack-back)*.5f},{0,0,.081f},paint,finish,{1,1,.5625f});
            civilPanel(p,{s*(width-.047f),.711f,-.663f},{.076f,0,0},{-s*.006f,.079f,0},{0,0,.376f},
                       paint,finish,{.375f,.5f,1});
        }
    }
    if(model==0){
        civilPanel(p,{0,high+.035f,topBack-.065f},{eave-.031f,0,0},{0,.069f,0},{0,-.024f,.097f},
                   paint,finish,{1,.25f,1});
        civilPanel(p,{0,.395f,tail+.076f},{.125f,0,0},{0,.076f,-.032f},{0,0,.074f},paint,finish,{1,.25f,.3125f});
    }else if(van){
        civilPanel(p,{0,mid,(back+topBack)*.5f-.040f},{.075f,0,0},{0,rise,(topBack-back)*.5f},
                   {0,0,.081f},paint,finish,{.3125f,1,.5625f});
    }

    // The lamp faces and both halves of the bumper sweep back towards
    // the wheel wells. Seat the enamel blade and plate on the dark carrier
    // itself so cutting either opens the backing instead of leaving a decal.
    civilPanel(p,{0,.340f,nose-.059f},{width-.285f,0,0},{0,.081f,-.012f},{0,0,.077f},
               rubber,CivicInk::None,{1,1,.75f});
    civilPanel(p,{0,.214f,tail+.063f},{width-.040f,0,0},{0,.080f,-.017f},{0,0,.081f},
               rubber,CivicInk::None,{1,.875f,1});
    for(int s:{-1,1}){
        float half=(width-.039f)*.5f;
        civilPanel(p,{s*half,.222f,nose-.096f},{half,0,-s*.039f},{0,.073f,.014f},{0,0,.087f},
                   rubber,CivicInk::None,{1,.875f,1});
        civilPanel(p,{s*(width-.177f),.353f,nose-.084f},{.122f,s*(van?.005f:.016f),-s*.036f},{0,.074f,-.036f},
                   {0,0,.077f},Mat::Glass,CivicInk::Lens,{1,.875f,.75f});
        civilPanel(p,{s*(width-.131f),.372f,tail+.089f},{.090f,.008f*s,.043f*s},{0,.099f,.004f},
                   {0,0,.076f},Mat::MarkRed,CivicInk::None,{1,1,.75f},tailLens);
    }
    civilPanel(p,{0,.221f,nose+.005f},{.123f,0,0},{0,.071f,0},{0,0,.065f},rubber,finish,{1,.4375f,.5f});
    civilPanel(p,{0,.355f,nose+.002f},{width-.30f,0,0},{0,.072f,-.011f},{0,0,.067f},rubber,finish,{1,.125f,.1875f});
}

void busStop(Painter& p,uint32_t seed) {
    constexpr Mat steel=Mat::Steel,blue=Mat::MarkBlue;
    for(float x:{-1.025f,1.025f}) {
        const float g=localGrade(p,x,-.395f);
        p.box(x-.145f,g-.25f,-.55f,x+.145f,g+Pitch,-.24f,Mat::Concrete);
        formedBar(p,{x,.87f+.5f*g,-.395f},{.10f,.79f-.5f*g,.10f},{.5f,1,.5f},steel);
        civilPanel(p,{x,1.52f,-.0075f},{.092f,0,0},{0,.080f,0},{0,.21f,.3875f},
                   steel,CivicInk::None,{.5625f,.625f,1});
    }
    p.box(-1.015f,.36f,-.49f,.98f,1.53f,-.33f,Mat::Glass);
    p.box(-1.11f,.38f,-.38f,-.95f,1.49f,.26f,Mat::Glass);
    formedBar(p,{0,.358f,-.405f},{1.10f,.079f,.108f},{1,.625f,.625f},steel);
    formedBar(p,{0,1.50f,-.397f},{1.085f,.081f,.088f},{1,.5625f,.625f},steel);
    // Sloping sheet drains behind the bench. Header and separate route flag
    // face the kerb; leave enough headroom and a genuinely open boarding side.
    // Refurbished stops have a pair of wired glass lights in place of
    // part of the corrugation. The drain, fascia and boarding opening stay
    // in the same place on either canopy.
    auto roof=[&](float l,float r,Mat m){
        civilPanel(p,{(l+r)*.5f,1.72f,-.005f},{(r-l)*.5f,0,0},{0,.078f,0},{0,.085f,.60f},
                   m,CivicInk::None,{1,.6875f,1});
    };
    if(mix(seed+5)&1u) {
        roof(-1.17f,-.805f,Mat::RoofSheet);
        roof(-.805f,.805f,Mat::Glass);
        roof(.805f,1.17f,Mat::RoofSheet);
        for(float u:{-.805f,0.f,.805f})
            civilPanel(p,{u,1.798f,-.005f},{.083f,0,0},{0,.078f,0},{0,.085f,.60f},
                       steel,CivicInk::None,{.625f,.5f,1});
    }else roof(-1.17f,1.17f,Mat::RoofSheet);
    // Folded rear gutter; runoff is behind the bench, not over the reader.
    formedBar(p,{0,1.625f,-.603f},{1.17f,.085f,.082f},{1,.8125f,.8125f},steel);
    p.hull(ShellShape::backedBox({1,1,.25f}),{0,1.71f,.602f},{1.17f,0,0},
           {0,.084f,0},{0,0,.089f},blue,Painter::Ink::Transit);
    // The raked legs continue up behind the two back slats. Each carries
    // one cross-arm below the seat. No pedestal or full seat-width plinth.
    for(float x:{-.58f,.48f}){
        const float g=localGrade(p,x,-.165f);
        formedBar(p,{x,g+.020f,-.165f},{.119f,.078f,.113f},{1,.3125f,1},steel);
        p.hull(ShellShape::backedBox({.5f,1,.5f}),{x,.352f+.5f*g,-.232f},{.087f,0,0},
               {0,.393f-.5f*g,-.071f},{0,0,.088f},steel);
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
    const float corner=localGrade(p,-1.025f,.207f)-.12f;
    formedBar(p,{-1.025f,(1.695f+corner)*.5f,.207f},{.093f,(1.695f-corner)*.5f,.093f},{.5f,1,.5f},steel);
    for(float h:{.358f,1.50f})
        formedBar(p,{-1.025f,h,-.09f},{.088f,.078f,.315f},{.625f,.5625f,1},steel);
    printTray(p,{-.836f,1.015f,.266f},.624f,.832f,
              (mix(seed)&1u)?StreetPrint::Market:StreetPrint::Ferry,steel);
    // Enamel flag and timetable are single slim plates on the same mast.
    // Keep the pictogram, not a second block attached to the flag's face.
    const float socket=localGrade(p,1.52f,.146f)-.20f;
    formedBar(p,{1.52f,(1.614f+socket)*.5f,.146f},{.094f,(1.614f-socket)*.5f,.094f},{.3125f,1,.3125f},steel);
    p.hull(ShellShape::backedBox({1,1,.1875f}),{1.52f,1.57f,.186f},{.182f,0,0},
           {0,.125f,0},{0,0,.089f},Mat::MarkGold,Painter::Ink::Bus);
    p.hull(ShellShape::backedBox({1,1,.25f}),{1.52f,.945f,.186f},{.16f,0,0},
           {0,.210f,0},{0,0,.089f},steel,Painter::Ink::Timetable);
}

void refuse(Painter& p,Dice& rng) {
    Mat bin=rng.next()<.55f?Mat::MarkGreen:Mat::Steel;
    // A drawn tub with a recessed toe, exposed wheels and a sprung lid.
    // Keep the lid, its two stiffeners and rolled hinge on the same fall.
    constexpr float x=-.232f;
    const float g=localGrade(p,x,0);
    civilPanel(p,{x,g+.319f,0},{.228f,0,0},{0,.261f,.038f},{0,0,.189f},bin,CivicInk::Enamel);
    civilPanel(p,{x,g+.549f,.009f},{.268f,0,0},{0,.100f,.014f},{0,0,.232f},bin,CivicInk::Enamel);
    formedBar(p,{x,g+.059f,.126f},{.181f,.078f,.092f},{1,.875f,.625f},bin);
    for(float u:{-.455f,-.009f})
        barrel(p,{u,g+.098f,-.139f},{1,0,0},.071f,.115f,Mat::Char);
    civilPanel(p,{x,g+.685f,.006f},{.306f,0,0},{0,.069f,0},{0,-.039f,.274f},Mat::Char);
    for(float u:{-.421f,-.043f})
        civilPanel(p,{u,g+.752f,.059f},{.077f,0,0},{0,.073f,0},{0,-.025f,.176f},
                   Mat::Char,CivicInk::None,{.5f,.5f,1});
    barrel(p,{x,g+.754f,-.18f},{1,0,0},.265f,.084f,bin,CivicInk::Enamel);
    civilPanel(p,{x,g+.425f,.229f},{.118f,0,0},{0,.086f,.012f},{0,0,.076f},
               Mat::Steel,CivicInk::None,{1,.75f,.25f});
    // A flattened load and a smaller shoulder pull up to a pinched neck.
    // The bags are on their own patches of pavement, not the bin's base.
    const bool bundle=rng.next()<.52f;
    const float h=bundle?.257f:.301f,lean=.036f*rng.sym(),base=localGrade(p,.345f,.075f);
    p.ellipse({.345f,base+h-.111f,.075f},{.31f,h*.83f,.265f},Mat::Char);
    p.ellipse({.384f+lean,base+1.44f*h-.111f,.062f},{.221f,.161f,.198f},Mat::Char);
    civilPanel(p,{.392f+lean,base+1.44f*h+.062f,.062f},{.089f,-.026f,0},{.034f,.082f,0},{0,0,.088f},
               Mat::Fabric,CivicInk::None,{.875f,.6875f,.6875f});
    if(bundle)p.ellipse({.17f,localGrade(p,.17f,-.245f)+.095f,-.245f},{.235f,.205f,.207f},Mat::Fabric);
}
void crateStack(Painter& p,Dice& rng) {
    // Open produce crate, carried on skids. A second, smaller box is set down
    // against the end, under the rim, leaving the top unmistakably hollow.
    for(float z:{-.23f,.22f})p.box(-.62f,-.20f,z-.08f,.23f,.125f,z+.08f,Mat::Wood);
    p.box(-.61f,.105f,-.33f,.22f,.24f,.33f,Mat::Wood);
    for(float z:{-.265f,.255f})for(float y:{.307f,.478f})
        formedBar(p,{-.195f,y,z},{.415f,.079f,.075f},{1,.8125f,.5625f},Mat::Wood);
    for(float x:{-.55f,.16f})formedBar(p,{x,.387f,0},{.078f,.159f,.241f},{.6875f,1,1},Mat::Wood);
    const float h=.30f+.13f*rng.next(),g=localGrade(p,.465f,-.035f);
    civilPanel(p,{.465f,g+h*.5f-.036f,-.035f},{.217f,.032f,0},{.008f,h*.5f+.036f,0},
               {0,-.019f,.245f},Mat::Fabric);
    civilPanel(p,{.476f,g+h+.014f,-.035f},{.078f,.0115f,0},{0,.073f,0},{0,-.019f,.254f},
               Mat::Wood,CivicInk::None,{.5625f,.375f,1});
    if(rng.next()<.5f) {
        // Two bundled rolls on the crate floor, one standing a little proud.
        for(float x:{-.348f,-.089f})
            roofDrum(p,x,-.01f,.24f,x<-.2f?.607f:.49f,.123f,Mat::Fabric);
    }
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
