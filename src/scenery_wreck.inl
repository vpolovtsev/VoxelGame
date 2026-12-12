// Included with the civilian pressings. The running gear rests on the four
// local contacts; the unibody follows their mean fore/aft and crossfall. Sheet
// axes are shared by the analytic skin and its editable material, even at yaw.
uint8_t wreckStock(uint32_t seed,float localZ,bool hardware=false) {
    const unsigned exposure=(seed%3u+(seed>>5)%3u)%3u;
    const unsigned station=unsigned(std::clamp(std::lround((localZ+1.5f)*10.f),0L,31L));
    return uint8_t(exposure|(station<<2)|(hardware?128u:0u));
}

struct WreckPress {
    Painter& p; float base,roll,rake;uint32_t seed;
    V3 axis(V3 v) const {return {v.x,v.y+roll*v.x+rake*v.z,v.z};}
    template<bool corner=false>
    void panel(V3 c,V3 x,V3 y,V3 z,Mat m,V3 visible={1,1,1}) const {
        civilPanel<corner>(p,axis(c)+V3{0,base,0},axis(x),axis(y),axis(z),m,CivicInk::Oxidized,visible,wreckStock(seed,c.z));
    }
    void box(V3 a,V3 b,Mat m,V3 visible={1,1,1}) const {
        V3 r=(b-a)*.5f;
        panel((a+b)*.5f,{r.x,0,0},{0,r.y,0},{0,0,r.z},m,visible);
    }
    void post(V3 foot,V3 head,float halfWidth,float halfFore,Mat m,V3 visible) const {
        panel((foot+head)*.5f,{halfWidth,0,0},(head-foot)*.5f,{0,0,halfFore},m,visible);
    }
    // One folded roof rather than three long planks. Each transverse panel
    // spans from gutter to gutter. Both meet on the same cross-car crease.
    void roofBay(float z0,float z1,float y0,float y1,float width,float bank) const {
        panel({0,(y0+y1)*.5f-.017f,(z0+z1)*.5f},{width,bank*width,0},
              {0,.068f,0},{0,(y1-y0)*.5f,(z1-z0)*.5f},Mat::Steel,{1,.25f,1});
    }
    // A continuously backed bonnet/boot skin. The shoulder strips shear
    // with the narrowing perimeter. Their incline is evaluated at the
    // actual X of every edge, so the upper surfaces meet at the swage.
    void deck(float z0,float z1,float w0,float w1,float y0,float y1,float crown,float bank) const {
        const float w=(w0+w1)*.5f,midZ=(z0+z1)*.5f,run=(z1-z0)*.5f;
        const float y=(y0+y1)*.5f-.017f,rise=(y1-y0)*.5f,inner=.68f*std::min(w0,w1);
        panel({0,y,midZ},{inner+.023f,(inner+.023f)*bank,0},{0,.085f,0},{0,rise,run},Mat::Steel,{1,.1875f,1});
        const float half=(std::max(w0,w1)-inner)*.5f+.027f,dw=(w1-w0)*.5f;
        const float slope=-crown/(w-inner);
        for(int s:{-1,1}){
            float x=s*(w-half),crossfall=bank+s*slope;
            panel({x,y+bank*x+slope*(s*x-inner),midZ},{s*half,s*half*crossfall,0},
                  {0,.085f,0},{s*dw,rise+s*dw*crossfall,run},Mat::Steel,{1,.1875f,1});
        }
    }
    // The plastic cover has gone. The steel beam returns around the lamp
    // pockets; the damaged end has pulled back off its mount.
    void bumper(float z,float direction,int bent) const {
        const float y=.199f;
        panel({0,y,z},{.270f,0,0},{0,.068f,.010f*direction},{0,0,.081f},
              Mat::Steel,{1,.5625f,.50f});
        for(int s:{-1,1}){
            V3 root{s*.265f,y,z},tip{s*.432f,y+(s==bent?.041f:-.006f),z-direction*(s==bent?.138f:.072f)};
            panel((root+tip)*.5f,(tip-root)*.5f,{0,.068f,.010f*direction},{0,0,.081f},Mat::Steel,{1,.5f,.5f});
        }
    }
};

// The tyreless wheel does not fill its arch. There is actual depth between
// the inset drum, the bead lip, and the bearing nose. Where a wheel melted
// away only a smaller rotor and an off-centre caliper remain.
void wreckWheel(Painter& p,int side,float y,float z,float radius,bool rotor,uint32_t seed) {
    const float x=side*(rotor?.328f:.343f),halfDepth=rotor?.081f:.090f;
    V3 c{x,y,z},r{halfDepth,radius,radius};float r2=radius*radius;
    p.volume(c-r,c+r,[=](float,float h,float v){
        return (h-y)*(h-y)+(v-z)*(v-z)<=r2?Mat::Steel:Mat::Air;
    });
    const auto ink=CivicInk::Oxidized;
    const uint8_t stock=wreckStock(seed,z,true);
    const float face=x+side*halfDepth;
    p.hull(4,c,{halfDepth,0,0},{0,radius,0},{0,0,radius},Mat::Steel,ink,stock);
    if(rotor){
        // The caliper clamps the edge from behind the rotor. Only its outer
        // jaw peeks past the circular silhouette; it doesn't cover the face.
        civilPanel(p,{face-side*.036f,y+.017f,z-.086f},{.082f,0,0},{0,.085f,-.023f},{0,0,.069f},
                   Mat::Steel,ink,{.3125f,.625f,.375f},stock);
    }else{
        // The cylinder supplies the complete circular bead. Only a short
        // section of bent lip stands proud of it where the flange has torn.
        constexpr float u=.70710678f;
        V3 radial{0,u,side*u},along{side*.012f,-side*u*.087f,u*.087f};
        civilPanel(p,{face+side*.004f,y+u*(radius-.006f),z+side*u*(radius-.006f)},
                   {.076f,0,0},radial*.084f,along,Mat::Steel,ink,{.1875f,.125f,.375f},stock);
    }
    // A stud-sized spindle end, seated against the dish rather than a second
    // hubcap. Its control footprint is shared with the editable bearing.
    civilPanel(p,{face+side*.003f,y,z},{.075f,0,0},{0,.071f,.036f},{0,-.036f,.071f},Mat::Steel,ink,
               {.1875f,.1875f,.1875f},stock);
}

void burntRoadsideShell(Painter& p,uint32_t seed) {
    // Hatch, estate, three-box saloon. These use the curb reservation of the
    // parked family. The fire removes glazing, tyres, lamp plastics and trim;
    // it does not by itself make all four roof pillars disappear.
    const unsigned model=seed%3u;
    constexpr Mat steel=Mat::Steel,charred=Mat::Char;
    constexpr float w=.49f,wheelX=.399f,nose=1.18f;
    const float tail=model==0?-1.08f:-1.27f,rear=tail+.38f,front=nose-.39f;
    const float heel=model==2?-.85f:tail+.13f,scuttle=model==0?.49f:.53f;
    const float roofRear=model==0?-.70f:model==1?-1.00f:-.50f;
    const float roofFront=model==2?.105f:.155f,peak=model==0?.823f:model==1?.869f:.807f;
    const float bank=((seed>>3)&1u)?.048f:-.036f;
    const bool peeled=(seed&4u)!=0;
    const float roof0=roofRear-.035f,roof1=roofFront+.044f,crease=roof0+(peeled?.49f:.58f)*(roof1-roof0);
    const float tailY=peak-.036f,crownY=peak-(peeled?.080f:model==1?.068f:.007f),headerY=peak-.053f;
    auto roofY=[&](float z){return z<crease?
        tailY+(crownY-tailY)*(z-roof0)/(crease-roof0):crownY+(headerY-crownY)*(z-crease)/(roof1-crease);};
    float contact[2][2],radius[2][2];bool rotor[2][2];
    for(int axle=0;axle<2;++axle)for(int side=0;side<2;++side){
        rotor[axle][side]=side==int(((seed>>2)+axle)&1u) && (axle || model!=1);
        radius[axle][side]=rotor[axle][side]?.104f:.138f;
        contact[axle][side]=localGrade(p,(2*side-1)*wheelX,axle?front:rear)+radius[axle][side]-.008f;
    }
    const float aft=(contact[0][0]+contact[0][1])*.5f,fore=(contact[1][0]+contact[1][1])*.5f;
    const float rake=(fore-aft)/(front-rear),roll=((contact[0][1]-contact[0][0])+(contact[1][1]-contact[1][0]))/(4*wheelX);
    WreckPress b{p,aft-.136f-rake*rear,roll,rake,seed};
    // The floor pan, wheel tubs and crossmembers occupy different planes.
    // Leave actual air in front of each tub above the rim and behind the beam.
    b.box({-.337f,.092f,tail+.11f},{.337f,.235f,nose-.15f},charred);
    b.box({-.075f,.192f,heel+.04f},{.075f,.317f,scuttle},charred);
    b.box({-.243f,.174f,nose-.246f},{.243f,.368f,nose-.102f},charred);
    // Partitions register into the floor, *below* the overlapping bonnet,
    // not through its upper face. Their cut edges are steel, not roofing.
    b.panel({0,.348f,scuttle-.012f},{.361f,0,0},{0,.151f,-.018f},{0,.005f,.081f},steel,{1,1,.5625f});
    b.box({-.386f,.156f,-.134f},{.386f,.286f,.036f},steel,{1,.75f,1});
    for(int axle=0;axle<2;++axle){
        const float z=axle?front:rear;
        b.box({-.40f,.083f,z-.087f},{.40f,.222f,z+.087f},steel);
        for(int side=0;side<2;++side){
            const int s=2*side-1;
            // Folded spandrels make the *lower* edge of the fender octagonal
            // over the wheel. The bay is not a dark impression on a solid side.
            const float taper=axle?-.109f:.075f,outer=axle?.456f:.469f,slope=axle?-.129f:.062f;
            const float top=axle?.475f:.486f,depth=.079f,crown=top-depth;
            b.panel({s*(outer-.027f),top-depth*.5f,z},{.083f,0,0},{-s*.009f,.070f,0},
                    {s*taper*.308f,slope*.308f,.308f},steel,{.375f,.5625f,1});
            for(int end:{-1,1}){
                V3 corner{s*(outer-.153f+taper*end*.306f),crown+.036f+slope*end*.306f,z+end*.306f};
                V3 run{-s*taper*end*.249f,-slope*end*.249f,-end*.249f},fall{0,-.284f,0},wall{s*.153f,0,0};
                b.panel<true>(corner+(run+wall+fall)*.5f,run*.5f,wall*.5f,fall*.5f,steel);
            }
            wreckWheel(p,s,contact[axle][side],z,radius[axle][side],rotor[axle][side],seed);
        }
    }
    constexpr float belt=.486f;
    const float split=model==2?-.145f:-.19f;
    for(int side=0;side<2;++side){
        const int s=2*side-1;const float x=s*(w-.081f);
        b.box({x-.078f,.113f,rear+.26f},{x+.078f,.255f,front-.26f},steel);
        // One loose skin hangs from the front jamb. Turn the thickness as
        // well as the face, leaving a wedge of daylight above the rocker.
        auto door=[&](float z0,float z1,bool loose){
            const float swing=loose?.326f:0.f,run=loose?.9454f:1.f;
            const V3 hinge{s*(w-.044f),.3405f,z1},leaf=V3{s*swing,0,-run}*(z1-z0);
            const V3 latch=hinge+leaf-V3{0,loose?.045f:0.f,0};
            b.panel((hinge+latch)*.5f,{.074f*run,0,s*.074f*swing},{s*.025f,.1455f,0},
                    (hinge-latch)*.5f,steel,{.3125f,1,1});
        };
        door(rear+.287f,split-.010f,false);
        door(split+.010f,front-.284f,side==int(seed&1u) && (seed&4u));
        auto pillar=[&](float a,float z,float depth,float gauge){
            b.post({s*(w-.046f),belt-.028f,a},{s*.333f,roofY(z)+s*.333f*bank-.009f,z},
                   .072f,depth,steel,{.4375f,1,gauge});
        };
        pillar(scuttle,roofFront-.010f,.071f,.4375f);
        pillar(heel,roofRear+.013f,.079f,.625f);
        pillar(split,split-.021f,.068f,.4375f);
    }
    // A sagging estate roof or, on a peeled shell, a turned-up lip with
    // open sky over the front seats. The gutters still land on the header.
    b.roofBay(roof0,crease,tailY,crownY,.377f,bank);
    if(peeled) {
        b.roofBay(crease,crease+.133f,crownY,peak-.011f,.377f,bank);
        b.panel({0,headerY-.016f,roof1-.038f},{.377f,.377f*bank,0},{0,.078f,0},
                {0,0,.081f},steel,{1,.3125f,.5f});
        for(int s:{-1,1})
            b.panel({s*.334f,(crownY+headerY)*.5f+s*.334f*bank-.014f,(crease+roof1)*.5f},
                    {.079f,0,0},{0,.076f,0},{0,(headerY-crownY)*.5f,(roof1-crease)*.5f},
                    steel,{.5f,.3125f,1});
    }else b.roofBay(crease,roof1,crownY,headerY,.377f,bank);
    b.deck(tail,heel+.085f,.421f,.470f,.414f,.510f,.018f,0);
    // A recessed stamping across the boot, with lamp boxes set back into the
    // corners. The far lamp and the underside of the deck are visible through
    // the hole left by a lens; the entire rear isn't a solid vertical valance.
    b.panel({0,.314f,tail+.055f},{.243f,0,0},{0,.094f,-.012f},{0,0,.077f},steel,{1,1,.5f});
    for(int s:{-1,1})
        b.panel({s*.345f,.322f,tail+.136f},{.096f,0,s*.036f},{0,.088f,0},{0,0,.071f},steel,{1,1,.375f});
    b.bumper(tail+.016f,-1,(seed&8u)?1:-1);
    // The lip can be turned up without lifting the whole bonnet. Below it
    // the recessed radiator, empty lamp pockets and exposed crash bar are
    // separate targets. No shining grille or glass left in the sockets.
    const bool lifted=(seed&2u)!=0;const float fold=nose-.191f,foldY=.466f;
    b.deck(scuttle-.052f,fold,w-.009f,.434f,.536f,foldY,.018f,.013f);
    b.deck(fold-.014f,nose-.014f,.434f,.405f,foldY,lifted?.511f:.426f,.018f,lifted?.038f:.013f);
    b.bumper(nose-.048f,1,(seed&1u)?-1:1);
    // Two stripped seat frames, raked back from the pressed pan. The top
    // member is shared by the two ears; no fabric cuboids in the windscreen.
    for(int s:{-1,1}){
        const float x=s*.188f,z=s*.037f-.052f,h=s<0?.574f:.521f;
        const float lean=s<0?.058f:.133f;
        b.panel({x,.246f,z+.086f},{.143f,0,0},{0,.072f,0},{0,.019f,.128f},steel,{1,.375f,1});
        for(int e:{-1,1})b.post({x+e*.110f,.198f,z+.061f},{x+e*.087f,h-.021f,z-lean},
                                .069f,.072f,steel,{.375f,1,.375f});
        b.panel({x,h-.038f,z-lean},{.118f,s*.023f,0},{0,.074f,0},{0,0,.076f},steel,{1,.3125f,.4375f});
    }
}
