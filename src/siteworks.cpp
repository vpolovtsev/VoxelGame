#include "siteworks.hpp"
#include "unit_shapes.hpp"

namespace vf {
namespace {
using S=art::Shape;
using F=Finish;
using Ink=uint32_t;
constexpr Ink enamel=0xd9a13b,highlight=0xf2cb6b,iron=0x444d50,rail=0xacc2bf,
              timber=0xbd9466,boot=0x393e3d,vest=0xea8341,cloth=0x476373;
float smooth(float u){u=sat(u);return u*u*(3.f-2.f*u);}
V3 between(V3 a,V3 b,float t){return a+(b-a)*t;}

// A cab, sling or long plank may cross a sight boundary even when its site
// center does not. Most sites take the all-clear path exactly once per frame.
bool surveyedClear(const Game& g,V3 p,float r){
    if(p.x-r<0||p.z-r<0||p.x+r>=g.world.size||p.z+r>=g.world.size)return false;
    int n=(g.world.size+2)/3;auto bit=1u<<g.players.front().team;const auto& mask=g.visionMask();
    for(int z=int((p.z-r)/3);z<=int((p.z+r)/3);++z)for(int x=int((p.x-r)/3);x<=int((p.x+r)/3);++x)
        if(!(mask[x+n*z]&bit))return false;
    return true;
}
struct Frame {
    const Game& g;std::vector<Part>& out;V3 o;float yaw,s,c;bool clear,active=true;
    V3 point(V3 p)const{return {o.x+c*p.x+s*p.z,o.y+p.y,o.z-s*p.x+c*p.z};}
    Frame at(V3 p,float turn=0)const{
        float a=yaw+turn;return {g,out,point(p),a,turn?std::sin(a):s,turn?std::cos(a):c,clear,active};
    }
    Frame grounded(float x,float z,float turn=0)const{
        Frame f=at({x,0,z},turn);f.active=active&&(clear||g.visibleTo(0,xz(f.o)));
        if(f.active)f.o.y=g.world.ground(xz(f.o));return f;
    }
    void put(S shape,V3 p,V3 half,Ink color,F finish=F::Paint,float turn=0,float pitch=0,uint16_t tile=0)const{
        if(!active)return;
        V3 q=point(p);if(clear||surveyedClear(g,q,len(half)))out.push_back({q,half,yaw+turn,pitch,0,color,uint16_t(shape),finish,tile});
    }
    void link(V3 a,V3 b,float w,float h,Ink color,S shape=S::Mast,F finish=F::Metal)const{
        V3 d=b-a;float flat=std::hypot(d.x,d.z);
        put(shape,(a+b)*.5f,{w,h,len(d)*.5f},color,finish,std::atan2(d.x,d.z),-std::atan2(d.y,flat));
    }
};
// Miniature spotter: planted boots, separately bent knees and working arms;
// the free hand signals the operator, the other strikes with a short mallet.
void fitter(const Frame& f,float phase){
    float stroke=.5f+.5f*std::sin(phase),dip=.046f*stroke;
    for(int i:{-1,1}){
        float x=.060f*i,z=.049f*i;V3 ankle{x,.068f,z},knee{x,.22f-dip,z+.052f},hip{x,.34f-dip,0};
        f.put(S::Boot,{x,.035f,z+.022f},{.043f,.039f,.072f},boot,F::Rubber);
        f.link(ankle,knee,.042f,.045f,cloth,S::Trouser,F::Cloth);
        f.link(knee,hip,.052f,.050f,cloth,S::Trouser,F::Cloth);
    }
    f.put(S::Body,{0,.455f-dip,.026f},{.116f,.151f,.080f},vest,F::Cloth,0,.16f);
    f.put(S::Plate,{0,.452f-dip,-.051f},{.102f,.015f,.010f},0xe5d88e,F::Cloth);
    f.put(S::Head,{0,.644f-dip,.05f},{.056f,.068f,.055f},0xaf8569,F::Skin);
    f.put(S::Helmet,{0,.692f-dip,.044f},{.081f,.043f,.078f},highlight);
    for(int i:{-1,1}){
        V3 shoulder{i*.095f,.53f-dip,.030f},elbow{i*.134f,.45f-dip,.071f};
        V3 hand{i*.093f,.48f-dip+(i>0?.17f*stroke:0),.172f+(i>0?.032f:.055f)};
        f.link(shoulder,elbow,.040f,.043f,cloth,S::Sleeve,F::Cloth);
        f.link(elbow,hand,.033f,.033f,i>0?0xb08b6d:cloth,S::Sleeve,i>0?F::Skin:F::Cloth);
        f.put(S::Glove,hand,{.034f,.027f,.037f},boot,F::Rubber);
        if(i>0){V3 hammer=hand+V3{.010f,.018f+.14f*stroke,.15f-.10f*stroke};
            f.link(hand,hammer,.014f,.014f,timber);f.put(S::Stow,hammer,{.063f,.027f,.035f},iron,F::Metal);}
    }
}
void undercarriage(const Frame& f){
    for(int side:{-1,1}){
        f.put(S::Track,{side*.31f,.18f,0},{.095f,.17f,.64f},boot,F::Rubber);
        for(float z:{-.41f,0.f,.41f})f.put(S::Hub,{side*.398f,.18f,z},{.021f,.102f,.102f},0x8a8470,F::Metal);
    }
    f.put(S::Carrier,{0,.30f,0},{.32f,.095f,.54f},iron);
    f.put(S::Hatch,{0,.427f,.015f},{.235f,.060f,.235f},rail,F::Metal);
}
void upper(const Frame& f){
    f.put(S::Carrier,{0,.52f,0},{.355f,.10f,.43f},enamel);
    f.put(S::Stow,{0,.655f,-.29f},{.325f,.145f,.15f},enamel);
    f.put(S::Grating,{0,.81f,-.29f},{.22f,.013f,.096f},iron,F::Metal);
    f.put(S::Cab,{-.166f,.824f,.107f},{.17f,.245f,.244f},highlight,F::Paint,0,0,13);
    f.put(S::Windscreen,{-.164f,.866f,.29f},{.15f,.12f,.066f},0x476a74,F::Glass);
    f.put(S::Plate,{-.17f,1.066f,.11f},{.186f,.027f,.24f},enamel);
}
void ram(const Frame& f,V3 a,V3 b,float w){
    V3 mid=between(a,b,.57f);f.link(a,mid,w,w,iron);f.link(mid,b,w*.63f,w*.63f,0xc1cbc5);
}
void crane(const Frame& base,float t,float p,bool low){
    undercarriage(base);auto f=base.at({},.55f*std::sin(t));upper(f);
    // Slewing, luffing and winching are independent joints. Cable stays
    // vertical and the two strops share the moving hook's actual position.
    V3 pivot{.17f,.68f,.23f};float angle=.84f+.15f*std::cos(t),reach=(low?1.35f:1.85f)+.38f*p;
    V3 direction{0,std::sin(angle),std::cos(angle)},heel=pivot+direction*(reach*.68f),head=pivot+direction*reach;
    f.link(pivot,heel,.096f,.110f,enamel,S::Plate,F::Paint);
    f.link(heel,head,.064f,.066f,rail,S::Plate);
    ram(f,{.19f,.55f,.39f},between(pivot,heel,.68f),.049f);
    f.put(S::Wheel,head,{.058f,.085f,.085f},iron,F::Metal);
    float cable=.23f+(.5f+.5f*std::sin(t*1.43f))*(low?.41f:.62f);
    V3 hook=head-V3{0,cable,0};f.link(head,hook,.014f,.014f,iron);
    f.put(S::Pod,hook,{.037f,.066f,.037f},highlight);
    for(int i:{-1,1})f.link(hook,hook+V3{i*.27f,-.24f,0},.013f,.013f,iron);
    V3 load=hook+V3{0,-.31f,0};f.put(S::Plate,load,{.35f,.04f,.133f},timber);
    for(int i:{-1,1})f.put(S::Plate,load+V3{0,.087f,i*.069f},{.31f,.049f,.058f},low?0xa6a59a:0x899d9d,F::Metal);
}
void excavator(const Frame& base,float t){
    undercarriage(base);auto f=base.at({},.42f*std::cos(t));upper(f);
    float dig=.5f+.5f*std::sin(t);
    V3 a{.16f,.68f,.20f},joint{.16f,1.32f+.26f*dig,.75f+.15f*dig};
    V3 tip{.16f,.14f+.62f*dig,1.28f-.31f*dig};
    f.link(a,joint,.086f,.105f,enamel,S::Plate,F::Paint);f.link(joint,tip,.06f,.080f,enamel,S::Plate,F::Paint);
    ram(f,{.17f,.55f,.33f},between(a,joint,.7f),.045f);
    ram(f,between(a,joint,.55f)+V3{0,.076f,0},between(joint,tip,.23f),.032f);
    f.put(S::Intake,tip,{.16f,.14f,.155f},iron,F::Metal,0,-.5f+.8f*dig);
    for(int j=-1;j<=1;++j)f.put(S::Plate,tip+V3{.105f*j,-.115f,.095f},{.019f,.037f,.075f},rail,F::Metal);
}
// Three scaffold bays, each erected in a different time window, then a
// second working lift. Guardrails arrive after decking, not all at placement.
void scaffold(const Frame& f,float width,float p,bool low){
    float bay=2*width/3;
    for(int row=0;row<(low?1:2);++row)for(int i=0;i<3;++i){
        float u=smooth((p-(.025f+.075f*i+.35f*row))/.14f);if(u<=.008f)continue;
        float x=-width+i*bay,y=row*.84f,h=.84f*u,deck=y+h;
        for(int j=0;j<=(i==2?1:0);++j){float post=x+j*bay;
            for(float z:{0.f,.31f}){
                f.link({post,y,z},{post,deck+.245f*u,z},.023f,.023f,rail);
                if(!row)f.put(S::Plate,{post,.029f,z},{.077f,.030f,.072f},iron,F::Metal);
            }
        }
        // The leading end of a partly assembled run needs its own standard.
        if(i<2&&p<.025f+.075f*(i+1)+.35f*row+.14f){for(float z:{0.f,.31f})f.link({x+bay,y,z},{x+bay,deck,z},.023f,.023f,rail);}
        f.link({x,y+.065f,.31f},{x+bay,deck,.31f},.022f,.022f,0xa3a790);
        float board=bay*smooth((u-.35f)/.65f);if(board>.03f){
            f.put(S::Plate,{x+board*.5f,deck,.16f},{board*.5f,.035f,.181f},timber);
            f.link({x,deck+.24f*u,.31f},{x+board,deck+.24f*u,.31f},.019f,.019f,highlight);
        }
    }
    if(p>.32f){float high=low?.86f:std::min(1.68f,.85f+1.3f*(p-.32f));float x=-width+.17f;
        for(int j:{-1,1})f.link({x+j*.12f,.02f,.62f},{x+j*.12f,high,.30f},.021f,.021f,rail);
        for(float y=.17f;y<high;y+=.20f){float z=.62f-.32f*y/high;f.link({x-.12f,y,z},{x+.12f,y,z},.014f,.014f,rail);}
    }
}
}
void siteworks::appendRig(const Game& g,const Building& b,V3 o,float radius,float time,std::vector<Part>& out){
        V2 h=spec(b.kind).half;bool low=b.kind==Build::Bunker;
        Frame site{g,out,o,b.yaw,std::sin(b.yaw),std::cos(b.yaw),surveyedClear(g,o,radius)};
        float p=sat(b.progress+(time-g.time)/spec(b.kind).seconds),t=time*1.85f+(b.id%29)*.61f;
        if(b.kind==Build::Trench){
            float x=-h.x+(2*h.x)*p;auto machine=site.grounded(x,h.z+.74f,Pi);
            excavator(machine,t*1.35f);fitter(site.grounded(x-.46f,-h.z-.31f),t*3.f);
            auto pile=site.grounded(h.x*.44f,-h.z-.62f);for(int j=0;j<3;++j)
                pile.put(S::Plate,{0,.045f+.076f*j,.02f*(j%2)},{.46f,.036f,.092f},timber);
        }else if(b.kind==Build::Wire||b.kind==Build::Mine||b.kind==Build::TankTrap){
            auto bench=site.grounded(0,0);bench.put(S::Stow,{0,.13f,0},{.22f,.125f,.16f},iron);
            if(b.kind==Build::Wire)bench.put(S::Wheel,{0,.36f,0},{.19f,.21f,.21f},rail,F::Metal,0,t);
            else bench.put(S::Plate,{0,.29f,0},{.19f,.046f,.13f},enamel);
            fitter(site.grounded(.18f,.37f,Pi),t*3.2f);
        }else{
            float width=b.kind==Build::Airfield?.75f:h.x;
            float cx=b.kind==Build::Airfield?-h.x+.75f:0.f;
            auto staging=site.grounded(cx,b.kind==Build::Airfield?.62f:h.z+.14f);
            scaffold(staging,width,p,low);
            auto machine=site.grounded(b.kind==Build::Airfield?-.25f:h.x+.66f,b.kind==Build::Airfield?-h.z+.86f:h.z*.22f,-Pi*.5f);
            crane(machine,t,p,low);
            auto crew=staging.at({-width+.36f,p>.36f?.84f:0.f,p>.36f?.15f:.47f},Pi);
            fitter(crew,t*3.6f);
        }
}
} // namespace vf
