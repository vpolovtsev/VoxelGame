// Authored in a 256-square drawing space. Each 512-square array slice packs
// four related UV charts. RGB is paint relative to instance tint; alpha is
// perceptual roughness, not opacity.
namespace vf::art {
enum class Chart : int {
    WingA,WingB,WingC,WingD, JetA,JetB,JetC,JetD, HeliA,HeliB,HeliC,HeliD,
    Deck,Apron,Turret,Cheek,House,HouseSide,TruckRoof,TruckSide,Fin,Stabilizer,
    Rotor,Skirt,Pack,Helmet,Uniform,Sleeve,Glider,Rim,Stow,Screen,CarrierDeck,
    FinB,FinC,FinD,Nacelle,Spine,Vest,Transfer,Tab,Roll,Embroidery,Count
};
namespace paint {
constexpr int edge=256;
struct RG {float r,g,b,a;};
RG ink(int rgb,float rough=.72f){return {float((rgb>>16)&255),float((rgb>>8)&255),float(rgb&255),rough*255};}
RG mix(RG a,RG b,float t){return {a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t,a.a+(b.a-a.a)*t};}
uint8_t byte(float f){return uint8_t(std::clamp(f+.5f,0.f,255.f));}
uint32_t hash(uint32_t n){n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;return n^(n>>16);}
float randAt(int x,int y,int id){return float(hash(uint32_t(x)*0x9e3779b9u+uint32_t(y)*0x85ebca77u+uint32_t(id)*0xc2b2ae35u)>>8)*(1.f/16777216.f);}
float noise(float x,float y,int id){
    int i=int(std::floor(x)),j=int(std::floor(y));float a=x-i,b=y-j;a=a*a*(3-2*a);b=b*b*(3-2*b);
    float c=randAt(i,j,id),d=randAt(i+1,j,id),e=randAt(i,j+1,id),f=randAt(i+1,j+1,id);
    return (c+(d-c)*a)*(1-b)+(e+(f-e)*a)*b;
}
struct Sheet {
    uint8_t* pixels;
    void put(int x,int y,RG color,float alpha=1) {
        if(unsigned(x)>=edge || unsigned(y)>=edge || alpha<=0) return;
        auto p=pixels+4*(y*edge+x);
        if(alpha<1)color=mix({float(p[0]),float(p[1]),float(p[2]),float(p[3])},color,alpha);
        p[0]=byte(color.r);p[1]=byte(color.g);p[2]=byte(color.b);p[3]=byte(color.a);
    }
    void rect(float x,float y,float w,float h,RG c,float opacity=1) {
        for(int j=std::max(0,int(std::floor(y)));j<std::min(edge,int(std::ceil(y+h)));++j)
            for(int i=std::max(0,int(std::floor(x)));i<std::min(edge,int(std::ceil(x+w)));++i)
                put(i,j,c,opacity*std::max(0.f,std::min(x+w,i+1.f)-std::max(x,float(i)))*std::max(0.f,std::min(y+h,j+1.f)-std::max(y,float(j))));
    }
    void line(float x,float y,float u,float v,float w,RG c,float opacity=1) {
        float dx=u-x,dy=v-y,dd=dx*dx+dy*dy,r=w*.5f;
        int l=std::max(0,int(std::floor(std::min(x,u)-r-1))),t=std::max(0,int(std::floor(std::min(y,v)-r-1)));
        int h=std::min(edge,int(std::ceil(std::max(y,v)+r+1))),b=std::min(edge,int(std::ceil(std::max(x,u)+r+1)));
        for(int j=t;j<h;++j)for(int i=l;i<b;++i){
            float a=i+.5f-x,k=j+.5f-y,q=dd?sat((a*dx+k*dy)/dd):0;
            a-=q*dx;k-=q*dy;put(i,j,c,opacity*sat(r+.5f-std::sqrt(a*a+k*k)));
        }
    }
    void oval(float x,float y,float rx,float ry,RG c,float opacity=1) {
        for(int j=std::max(0,int(y-ry-1));j<std::min(edge,int(y+ry+2));++j)for(int i=std::max(0,int(x-rx-1));i<std::min(edge,int(x+rx+2));++i){
            float a=(i+.5f-x)/rx,b=(j+.5f-y)/ry;put(i,j,c,opacity*sat((1-std::sqrt(a*a+b*b))*std::min(rx,ry)+.5f));
        }
    }
    void seam(float x,float y,float u,float v,float width=1.2f) {
        line(x+.5f,y+1.2f,u+.5f,v+1.2f,width*2.4f,ink(0x676559,.93f),.24f);
        line(x+.8f,y+1.1f,u+.8f,v+1.1f,width+.5f,ink(0xd6d2bf,.58f),.64f);
        line(x,y,u,v,width,ink(0x444e4e,.88f),.90f);
    }
    void frame(float x,float y,float w,float h,float radius=4,float weight=1.3f) {
        float r=std::min(radius,std::min(w,h)*.45f);
        float q[][2]={{x+r,y},{x+w-r,y},{x+w,y+r},{x+w,y+h-r},{x+w-r,y+h},{x+r,y+h},{x,y+h-r},{x,y+r},{x+r,y}};
        for(int i=0;i<8;++i)seam(q[i][0],q[i][1],q[i+1][0],q[i+1][1],weight);
    }
    void fix(float x,float y,float r=.9f) {oval(x+.55f,y+.68f,r,r,ink(0xd4cbbb,.48f),.78f);oval(x,y,r,r,ink(0x555b59,.69f),.97f);}
    void fasteners(float x,float y,float u,float v,int count,float r=.75f){for(int j=0;j<count;++j){float t=(j+.5f)/count;fix(x+(u-x)*t,y+(v-y)*t,r);}}
    void wear(float x,float y,float w,float h,int seed,int count){
        // Chipped top coat exposes a dark primer lip and short bright slivers.
        // Marks cluster along serviced panels; intact paint stays quiet.
        for(int i=0;i<count;++i){
            float u=x+w*randAt(i,1,seed),v=y+h*randAt(i,2,seed);
            float dx=1+randAt(i,3,seed)*5,dy=.4f+randAt(i,4,seed)*2;
            line(u,v,u+dx,v+dy,1.6f,ink(0x505851,.91f),.62f);
            line(u+.6f,v+.8f,u+dx,v+dy+.7f,.9f,ink(0xd7cbb2,.39f),.84f);
        }
    }
    void grille(float x,float y,float w,float h,int slots) {
        rect(x,y,w,h,ink(0x727976,.82f));frame(x,y,w,h,2,1.7f);
        float dy=(h-5)/slots;
        for(int j=0;j<slots;++j){float v=y+3+j*dy;rect(x+3,v,w-6,dy*.61f,ink(0x323d3c,.91f));line(x+3,v+dy*.69f,x+w-3,v+dy*.69f,.92f,ink(0xbdbbaa,.50f));}
    }
    // Small aircraft registration/stencil alphabet, cut from one set of masks.
    void text(float x,float y,const char* s,float sx,float sy,RG c) {
        constexpr const char alphabet[]="0123456789AEFGHKLNOPRSTVX-";
        constexpr uint16_t glyph[]={0x7b6f,0x2c97,0x73e7,0x73cf,0x5bc9,0x79cf,0x79ef,0x7249,0x7bef,0x7bcf,
            0x2bed,0x79a7,0x79a4,0x796f,0x5bed,0x5bad,0x4927,0x5fed,0x7b6f,0x7be4,0x7bad,0x79cf,0x7492,0x5b6a,0x5aad,0x01c0};
        for(;*s;++s,x+=4*sx)for(int k=0;alphabet[k];++k)if(*s==alphabet[k]){
            for(int j=0;j<5;++j)for(int i=0;i<3;++i)if(glyph[k]&(1u<<(14-3*j-i)))rect(x+i*sx,y+j*sy,sx,sy,c,.92f);
            break;
        }
    }
};

void groundCoat(Sheet& s,int id) {
    auto chart=Chart(id);
    bool air=id<12 || chart==Chart::Fin || chart==Chart::Stabilizer || chart==Chart::Glider ||
             (chart>=Chart::FinB && chart<=Chart::Spine);
    bool cloth=(id>=24 && id<=27) || chart==Chart::Vest || chart==Chart::Stow || chart==Chart::Roll || chart==Chart::Embroidery;
    bool darkMetal=id==22 || id==29 || id==31;
    for(int y=0;y<edge;++y)for(int x=0;x<edge;++x) {
        float u=(x+.5f)/edge,v=(y+.5f)/edge;
        float n=noise(u*3.4f+v*.94f,v*3.1f-u*.67f,id+13);
        float fine=noise(u*9.8f,v*8.5f,id+7);
        float field=.77f*n+.23f*fine;
        RG base=ink(0xb4b4a7,.80f),deep=ink(0x7d8980,.87f),umber=ink(0xa08d73,.83f);
        if(air){
            base=ink(0xb5b9bd,.65f);deep=ink(0x8e9ba8,.76f);umber=ink(0xa3a9ab,.72f);
            if(id==2 || id==6){deep=ink(0x788fa6,.74f);umber=ink(0xacbdc3,.67f);}
            if(id==3 || id==7){base=ink(0xc6b89c,.78f);deep=ink(0x768574,.83f);umber=ink(0xa28d7a,.81f);}
        } else if(cloth){base=ink(0xb7baa0,.95f);deep=ink(0x77806d,.97f);umber=ink(0xa59479,.96f);field=.43f*n+.34f*fine+.23f*noise(u*20,v*19,id+22);}
        if(darkMetal){base=ink(0xb5b6ae,.53f);deep=ink(0x929594,.62f);umber=ink(0xa7a39b,.61f);}
        float blendWidth=air?.085f:.035f;
        RG c=mix(base,deep,sat((field-.50f)/blendWidth));c=mix(c,umber,sat((.42f-field)/blendWidth));
        float scuff=(randAt(x,y,id)-.5f)*(cloth?14:7)+(fine-.5f)*9;
        if(cloth){
            bool warp=((x+(y/2)%2)%4)<2;
            scuff+=(warp?2.8f:-2.8f)+(y%3==0?-2.f:1.f);
            c.a+=warp?2.f:-2.f;
        }else c.a+=(fine-.5f)*18.f;
        c.r+=scuff;c.g+=scuff;c.b+=scuff;s.put(x,y,c);
    }
}
void roundel(Sheet& s,float x,float y,float w,float h,int family) {
    const int mid[]={0x6f8798,0x926f68,0x738a9d,0x779282};
    s.oval(x,y,w,h,ink(0x575e61));s.oval(x,y,w*.89f,h*.89f,ink(0xc4c5b8));
    s.oval(x,y,w*.70f,h*.70f,ink(mid[family]));
    if(family==0){s.line(x-w*.98f,y,x+w*.98f,y,h*.18f,ink(0xd6d4c5));s.line(x,y-h*.56f,x,y+h*.56f,w*.19f,ink(0xd6d4c5));}
    else if(family==1){s.line(x-w*.42f,y+h*.21f,x,y-h*.43f,w*.22f,ink(0xddcaa7));s.line(x,y-h*.43f,x+w*.42f,y+h*.21f,w*.22f,ink(0xddcaa7));}
    else s.oval(x,y,w*.31f,h*.31f,ink(family==2?0xaf796e:0xc7bc98));
}
// Broad original fin/wing flashes are recognizable even after the stencils
// mip away: paired rails, slash, inverted chevron and a stepped saddle.
void flightBadge(Sheet& s,int family,float x,float y,float w,float h){
    constexpr int colors[]={0x657987,0x75877c,0x6e7e93,0x957e61};
    RG deep=ink(colors[family],.56f),edgeInk=ink(0xd3c9ae,.57f);
    auto stroke=[&](float ax,float ay,float bx,float by,float weight){
        s.line(x+w*ax,y+h*ay,x+w*bx,y+h*by,weight+2,edgeInk,.91f);
        s.line(x+w*ax,y+h*ay,x+w*bx,y+h*by,weight,deep,.96f);
    };
    if(family==0){stroke(0,.12f,.82f,.70f,4);stroke(.15f,.03f,.99f,.60f,2.7f);}
    else if(family==1){stroke(0,.18f,1,.77f,8.5f);}
    else if(family==2){stroke(0,.18f,.49f,.78f,5);stroke(.49f,.78f,1,.19f,5);}
    else{stroke(0,.3f,.50f,.3f,6);stroke(.50f,.3f,.62f,.66f,6);stroke(.62f,.66f,1,.66f,6);}
}
void wing(Sheet& s,int family,bool small=false) {
    for(int side:{-1,1}) {
        auto x=[=](float r){return 128.f+side*127.f*r;};
        // Leading strip, inboard walk lane, access plates and the physically
        // stepped hinge share the same parametric chord as the airfoil mesh.
        s.seam(x(.10f),24,x(.96f),32,1.4f);s.fasteners(x(.19f),28,x(.91f),36,20);
        s.seam(x(.10f),48,x(.19f),64);s.seam(x(.19f),64,x(.89f),69,.9f);
        s.rect(std::min(x(.70f),x(.94f)),179,std::abs(x(.94f)-x(.70f)),74,ink(0x8b9499,.66f),.45f);
        s.seam(x(.12f),179,x(.977f),179,2.2f);s.fasteners(x(.16f),184,x(.96f),184,20,.71f);
        for(float r:{.20f,.54f,.78f,.96f}){s.seam(x(r),178,x(r+.013f),254,1.45f);s.rect(x(r)-1.3f,174,2.6f,9,ink(0xc1c0b6,.52f));}
        s.seam(x(.955f),18,x(.955f),171,1.5f);s.seam(x(.43f),69,x(.46f),174,.88f);
        s.line(x(.19f),42,x(.25f),159,2.6f,ink(0x7a807b));s.line(x(.25f),159,x(.40f),162,2.4f,ink(0x7a807b));
        s.frame(std::min(x(.27f),x(.40f)),75,15,55,2,.85f);
        s.oval(x(.46f),141,3.8f,9.0f,ink(0x646e72));s.oval(x(.46f),141,2.9f,7.6f,ink(0xa9aca7));
        if(!small){flightBadge(s,family,x(.69f),48,x(.94f)-x(.69f),60);s.wear(std::min(x(.22f),x(.35f)),128,13,29,19+family,18);}
        if(!small)s.text(std::min(x(.34f),x(.54f)),155,"NO STEP",.59f,1.01f,ink(0x626c6c));
    }
    if(small)return;
    roundel(s,45,107,8.4f,25.f,family);
    const char* serial[]={"FG-17","VX-32","SA-48","KR-60"};
    s.text(185,93,serial[family],1.20f,3.25f,ink(0x586165,.77f));
    s.line(184,119,207,119,1.5f,ink(0xcdc9b6));
}
void fuselage(Sheet& s,int family,bool rotor) {
    // u runs around the shell: u=64 dorsal, u=192 ventral. v runs tail to nose.
    if(!rotor){s.rect(0,206,256,50,ink(family==3?0x777872:0x8b9195,.81f),.90f);s.seam(0,206,255,206,1.6f);s.rect(0,0,256,21,ink(0x85847d,.48f),.84f);}
    for(float y:{24.f,48.f,79.f,112.f,162.f,192.f}) {
        if(rotor && y>170)continue;
        s.seam(0,y,33,y+.9f,.92f);s.seam(33,y+.9f,57,y-1.3f,.92f);s.seam(57,y-1.3f,255,y,.92f);
        s.fasteners(2,y+2.6f,251,y+2.6f,44,.68f);
    }
    for(int side:{0,1}) {
        float x=side?107.f:2.f;
        s.frame(x,82,27,37,4,1.3f);s.frame(x+4,130,19,15,3,1.05f);
        s.grille(x+3,48,20,19,5);s.text(x+1,113,"FG",1.0f,1.f,ink(0xd0cbb5));
        if(rotor){s.frame(x+1,123,34,57,5,1.65f);s.rect(x+24,151,8,2.6f,ink(0x4b524e));s.grille(x+4,69,24,20,5);}
    }
    s.frame(45,69,38,58,6,1.3f);s.rect(48,50,32,11,ink(0x898e8c),.62f);
    if(!rotor){s.seam(32,18,35,107,1.1f);s.seam(95,18,90,109,1.1f);}
    if(rotor){
        flightBadge(s,family,4,132,25,33);flightBadge(s,family,102,132,25,33);
        for(int x:{34,93}){s.line(float(x),87,float(x),144,3.7f,ink(0xb6ab8e,.51f),.85f);s.wear(x-2.f,100,4,38,x+family,10);}
    }else{flightBadge(s,family,37,30,49,40);s.wear(48,113,31,16,106+family,23);}
    s.text(51,97,"17",2.8f,2.0f,ink(0x6a7374,.76f));
}
void armored(Sheet& s,Chart chart) {
    bool top=chart==Chart::Deck || chart==Chart::CarrierDeck || chart==Chart::Turret || chart==Chart::House || chart==Chart::TruckRoof;
    if(top){
        s.frame(10,12,235,230,14,1.5f);
        s.fasteners(22,17,228,17,15,1.25f);s.fasteners(18,228,231,228,12,1.1f);
        if(chart==Chart::Deck){
            s.wear(12,96,232,8,51,57);s.wear(24,24,206,7,52,35);
            s.frame(22,30,74,51,7,2.0f);s.frame(156,29,66,51,5,1.7f);
            s.seam(22,94,230,94,1.9f);s.grille(34,174,79,42,7);s.grille(142,174,75,42,7);
            for(int x:{27,214}){s.rect(float(x),105,15,49,ink(0x939884),.9f);s.frame(float(x),105,15,49,2,1.3f);}
        }else if(chart==Chart::CarrierDeck){
            s.grille(105,24,108,64,9);s.frame(27,27,59,69,6,2.3f);s.text(39,47,"02",3.1f,4.3f,ink(0xcfc6ac));
            s.seam(13,99,240,103,2.4f);s.frame(36,125,183,91,7,1.7f);s.grille(161,138,44,46,6);
        }else if(chart==Chart::Turret){
            s.frame(36,72,55,82,4,1.8f);s.frame(137,123,63,69,6,1.7f);s.grille(49,179,59,25,5);
            s.wear(32,150,67,10,83,25);
            s.seam(17,125,108,98,1.45f);s.seam(108,98,235,109,1.45f);s.text(149,81,"GF-4",1.4f,1.6f,ink(0xcfcbb6));
        }else if(chart==Chart::House){
            s.frame(22,34,111,108,6,2);s.frame(29,40,95,95,4,.9f);s.grille(151,51,71,41,6);
            s.seam(19,160,235,160,1.7f);s.frame(34,174,82,48,4,1.7f);s.text(146,185,"S-82",2.85f,3.1f,ink(0xd7d3bd));
        }else{s.frame(33,27,120,153,7,1.8f);s.grille(168,65,52,60,8);s.grille(45,191,147,27,5);}
    }else{
        s.frame(7,17,241,221,7,2);s.seam(13,178,244,178,2);
        s.wear(12,167,214,18,67,61);
        s.fasteners(17,24,238,24,11,1.35f);s.fasteners(18,224,237,224,11,1.3f);
        if(chart==Chart::TruckSide){s.frame(20,44,114,153,5,2.5f);s.rect(109,112,19,6,ink(0x424c49));s.grille(152,54,78,73,9);s.text(163,154,"R-42",2.9f,4.2f,ink(0xd6cfb8));}
        else if(chart==Chart::HouseSide){s.frame(63,46,118,147,7,2.5f);s.rect(157,110,17,7,ink(0x3a4343));s.text(79,78,"82",5.4f,8.5f,ink(0xd3ceba));s.grille(190,65,42,67,7);}
        else if(chart==Chart::Cheek){s.seam(27,68,117,84,2.1f);s.seam(117,84,235,71,2.1f);s.text(128,98,"47",5.9f,8.2f,ink(0xd3cfbc));}
        else {for(int j=1;j<4;++j)s.seam(64.f*j,24,64.f*j-4,217,1.8f);s.text(78,95,"GF",2.8f,3.8f,ink(0xc8c8b8));}
    }
}
void bindings(Sheet& s){
    // The roll winds around U. Folded selvages run along its length;
    // compress the webbing into the same two grooves as the loft.
    for(float x:{29.f,63.f,137.f,197.f})s.seam(x,0,x+3,256,2.1f);
    for(float y:{14.f,242.f})s.seam(0,y,256,y,3.f);
    for(float y:{51.f,203.f}){
        s.rect(0,y-11,256,22,ink(0x383b34,.99f),.64f);
        s.rect(0,y-7,256,14,ink(0x656457,.93f));
        for(float d:{-5.f,5.f})for(int x=0;x<256;x+=7)
            s.rect(float(x),y+d,5,1.4f,ink(0xb4af99,.9f));
        s.rect(37,y-10,24,20,ink(0x444841,.53f));
        s.frame(37,y-10,24,20,2,2.8f);
        s.rect(41,y-6,16,12,ink(0x888272,.88f));
        s.line(49,y-8,49,y+8,3,ink(0xc0bdaa,.47f));
    }
}

void identification(Sheet& s,Chart part){
    // Multipliers over the owner's dye. The large ring is open geometry;
    // the compact stencil keeps its field of colour under minification.
    const bool sewn=part==Chart::Embroidery;
    if(part==Chart::Transfer){
        s.rect(0,0,256,256,ink(0x91948c,.74f),.63f);
        for(float x:{50.f,186.f})s.seam(x,0,x+4,256,1.6f);
        s.wear(7,5,243,247,53,440);
        return;
    }
    s.rect(0,0,256,256,ink(0x494e49,.92f),.78f);
    s.oval(128,128,112,111,ink(0xb9b8a8,.83f),.82f);
    s.oval(128,128,100,99,ink(0x696f6b,.85f),.96f);
    s.oval(128,128,90,89,ink(0x989b91,.81f),.90f);
    if(sewn){
        for(int j=0;j<64;++j){
            float a=j*(2*Pi/64),x=std::cos(a),y=std::sin(a);
            s.line(128+101*x,128+101*y,128+112*x,128+112*y,4,ink(0x61665b,.95f));
        }
        for(float y:{75.f,131.f}){
            s.line(71,y+35,128,y,22,ink(0x4a5048,.94f));
            s.line(128,y,185,y+35,22,ink(0x4a5048,.94f));
        }
    }else{
        s.oval(128,128,71,70,ink(0x525650,.79f));
        s.line(70,128,186,128,17,ink(0xc2c0ae));
        s.line(128,68,128,188,17,ink(0xc2c0ae));
        s.wear(14,10,227,234,79,300);
    }
}
void equipment(Sheet& s,Chart part) {
    if(part==Chart::Fin || (part>=Chart::FinB && part<=Chart::FinD) || part==Chart::Stabilizer || part==Chart::Glider){
        if(part==Chart::Stabilizer || part==Chart::Glider){wing(s,2,true);if(part==Chart::Glider){roundel(s,64,109,9,21,0);s.text(181,95,"SV",2.1f,3.4f,ink(0x656f72));}return;}
        int f=part==Chart::Fin?0:1+int(part)-int(Chart::FinB);
        s.rect(0,0,256,26,ink(0x647176,.68f));s.rect(0,25,256,4,ink(0xd8d0ad));
        s.seam(179,28,213,252,2.8f);s.fasteners(184,32,218,248,17,1.f);
        constexpr const char* codes[]={"FG","VX","SA","KR"},*serial[]={"0417","0632","0848","1060"};
        flightBadge(s,f,31,22,109,34);
        s.text(65,66,codes[f],5.0f,5.1f,ink(0x4d565a));s.text(65,109,serial[f],3.4f,4.8f,ink(0x60696a));
        s.frame(65,188,64,26,3,1.3f);s.seam(24,162,192,162,1.2f);
    }else if(part==Chart::Nacelle || part==Chart::Spine){
        // Lips and lap strips have different gloss from the surrounding skin.
        s.rect(0,0,256,27,ink(0x7c827b,.46f));s.rect(0,25,256,4,ink(0xcabb95,.47f));
        for(int y:{31,88,152,213}){
            s.seam(0,float(y),255,float(y),1.7f);s.fasteners(2,y+2.6f,254,y+2.6f,36,.86f);
        }
        for(int x:{5,99,160,215}){
            s.frame(float(x),97,33,39,4,1.4f);s.rect(x+9.f,107,14,4,ink(0x656b64,.59f));
            if(part==Chart::Nacelle)s.grille(float(x),46,34,26,6);
            else{s.seam(float(x),34,x+3.f,83);s.wear(float(x),138,34,8,x,13);}
        }
        s.text(43,170,"FG-17",1.5f,2.5f,ink(0xd6d0b9,.64f));
    }else if(part==Chart::Vest){
        for(int j=0;j<4;++j){
            float y=36.f+47*j;
            s.rect(0,y+4,256,18,ink(0x697567,.95f),.86f);s.rect(0,y,256,13,ink(0xa7a38c,.94f));
            for(int x=0;x<256;x+=18){
                s.line(x+1.f,y,x+1.f,y+13,1.3f,ink(0x5f6659,.97f));
                s.line(x+3.f,y+3,x+14.f,y+3,.95f,ink(0xd2c5a9,.90f));
            }
        }
        s.frame(49,54,41,24,4,2);s.text(55,59,"FG",2.1f,2.8f,ink(0xd8cfb3));
    }else if(part==Chart::Roll)bindings(s);
    else if(part==Chart::Transfer || part==Chart::Tab || part==Chart::Embroidery)identification(s,part);
    else if(part==Chart::Rotor){
        s.rect(0,0,256,38,ink(0x777d78,.43f));s.rect(0,223,256,14,ink(0xc9b98e,.74f));s.rect(0,237,256,20,ink(0x91938f));
        s.seam(0,40,255,40,2);s.seam(83,0,83,256,2);s.seam(0,201,255,201,1);
    }else if(part==Chart::Pack || part==Chart::Stow){
        for(int x:{30,98,171,224}){s.rect(float(x),0,11,256,ink(0x72786c,.96f),.87f);s.line(x+2.f,0,x+2.f,256,1,ink(0xb0b29a));}
        for(int x:{6,76,151}){s.frame(float(x),89,56,68,6,2.7f);s.rect(float(x),89,56,17,ink(0x89917f,.94f),.80f);}
        s.frame(70,19,83,39,6,2.6f);s.text(82,29,"17",3.8f,3.5f,ink(0xccc9ad));
    }else if(part==Chart::Uniform || part==Chart::Sleeve || part==Chart::Helmet){
        if(part==Chart::Helmet){s.rect(0,34,256,22,ink(0x747f70,.90f),.72f);s.line(0,31,255,31,2,ink(0x4f5b51));s.frame(166,61,36,28,4,2);}
        else {for(float x:{33.f,105.f,178.f,240.f}){s.line(x,0,x+4,256,2.6f,ink(0x747c6c),.89f);s.fasteners(x+2,3,x+6,253,31,.75f);}
            s.frame(73,86,55,48,5,2);s.line(75,98,126,98,2,ink(0x636f5e));}
    }else if(part==Chart::Rim){
        for(int j=0;j<12;++j){float a=j*(2*Pi/12);float x=128+74*std::cos(a),y=128+74*std::sin(a);
            s.oval(x,y,13,13,ink(0x535c57,.80f));s.oval(x,y,8,8,ink(0xc0b9a3,.52f));s.fix(x,y,2);}
        s.oval(128,128,28,28,ink(0x8a8c81,.56f));s.oval(126,125,20,20,ink(0xb4b09c,.51f));
    }else if(part==Chart::Screen){
        for(int j=0;j<edge;j+=10){s.line(0,float(j),255,float(j),1.5f,ink(0x626967));s.line(float(j),0,float(j),255,1.5f,ink(0xc2c1ac));}
        for(int j=0;j<8;++j){float a=j*(Pi*.25f);s.seam(128,128,128+124*std::cos(a),128+124*std::sin(a),2);}
    }else if(part==Chart::Skirt){s.frame(7,10,242,234,14,2.9f);s.seam(10,55,242,55,3);for(int x:{32,111,208}){s.fix(float(x),30,4);s.fix(float(x),220,3);}s.rect(171,89,40,15,ink(0xc4c4ab),.56f);}
}
} // namespace paint
} // namespace vf::art

namespace vf {
void unitMaterialTiles(uint32_t& edge,std::vector<uint8_t>& rgba) {
    using namespace art;using namespace paint;
    constexpr int layouts[16][4]={{0,4,20,21},{1,5,33,21},{2,6,34,21},{3,7,35,21},
        {8,22,31,21},{9,22,31,21},{10,22,31,21},{11,22,31,21},
        {12,13,29,23},{14,15,int(Chart::Transfer),30},{32,13,int(Chart::Tab),23},
        {16,17,int(Chart::Roll),30},{18,19,int(Chart::Embroidery),31},
        {26,27,25,24},{28,5,20,21},{36,37,38,24}};
    edge=2*paint::edge;size_t stride=size_t(edge)*edge*4;rgba.resize(stride*16);
    std::vector<uint8_t> brush(paint::edge*paint::edge*4);
    for(int i=0;i<int(Chart::Count);++i){
        Sheet s{brush.data()};groundCoat(s,i);
        if(i<4)wing(s,i);else if(i<12)fuselage(s,i%4,i>=8);
        else if(i<int(Chart::Fin) || Chart(i)==Chart::CarrierDeck)armored(s,Chart(i));else equipment(s,Chart(i));
        for(int layer=0;layer<16;++layer)for(int q=0;q<4;++q)if(layouts[layer][q]==i){
            auto dest=rgba.data()+layer*stride+4*paint::edge*((q&1)+(q>>1)*edge);
            for(int row=0;row<paint::edge;++row)
                std::copy_n(brush.data()+row*paint::edge*4,paint::edge*4,dest+size_t(row)*edge*4);
        }
    }
}
}
