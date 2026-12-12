namespace {
// A branch carries several flattened, curling sprays. Their cores touch the
// branch, with scalloped, tapering outer edges and sky gaps between the forks.
void leafSpray(Painter& p,V3 a,V3 b,float width,float depth,float hook,float bend) {
    V2 d=xz(b-a);float length=len(d);d=d*(1.f/length);
    float extent=width+std::abs(bend);
    p.columns(std::min(a.x,b.x)-extent,std::min(a.z,b.z)-extent,
              std::max(a.x,b.x)+extent,std::max(a.z,b.z)+extent,[&](int ix,int iz,float x,float z){
        float dx=x-a.x,dz=z-a.z,t=(d.x*dx+d.z*dz)/length;
        if(t<0 || t>=1)return;
        float arch=4*t*(1-t),across=dz*d.x-dx*d.z-bend*arch;
        float teeth=std::abs((t*3.5f+.18f)-std::floor(t*3.5f+.68f));
        float reach=width*(.15f*(1-t)+arch*(1.02f-.72f*teeth));
        if(std::abs(across)>=reach)return;
        float rib=1.f-std::abs(across)/reach;
        float y=a.y+(b.y-a.y)*t+hook*arch+depth*(rib-.55f);
        float thick=depth*(.24f+.76f*rib)*(.45f+.55f*arch);
        p.span(ix,iz,y-thick,y+thick,Mat::Leaf);
    });
}

V3 outward(float angle,float distance,float rise) {return {std::cos(angle)*distance,rise,std::sin(angle)*distance};}

// Each lobe is a deep, occupied crown volume, not a billboard at the tip of
// a twig. Scalloping follows branch coordinates rather than the world grid.
// Overlapping lobes let the leaf shader resolve several metres of leaflets
// before a ray sees wood. Never fill over a neighbouring wall or a branch.
float crownWave(float x) {
    float t=std::abs(x-std::floor(x+.5f))*2.f;
    return 1.f-2.f*t*t*(3.f-2.f*t);
}
void crownLobe(Painter& p,V3 center,float angle,float length,float width,float depth,float tilt,float phase) {
    float dx=std::cos(angle),dz=std::sin(angle);
    float ex=std::sqrt(dx*dx*length*length+dz*dz*width*width);
    float ez=std::sqrt(dz*dz*length*length+dx*dx*width*width);
    p.columns(center.x-ex,center.z-ez,center.x+ex,center.z+ez,[&](int ix,int iz,float x,float z){
        x-=center.x;z-=center.z;
        float u=(x*dx+z*dz)/length,v=(z*dx-x*dz)/width;
        float r2=u*u+v*v;
        if(r2>=1.f)return;
        float fold=crownWave(phase+u*1.26f+.37f*v),breakup=crownWave(v*1.83f-u*.76f+phase*.57f);
        float envelope=.84f+.10f*fold+.06f*breakup;
        if(r2>=envelope)return;
        float bulge=std::sqrt(envelope-r2),mid=center.y+u*tilt+depth*(.16f*fold+.09f*breakup);
        int first=std::max(0,p.firstY(mid-depth*bulge)),last=std::min(ceiling,p.firstY(mid+depth*bulge));
        for(int y=first;y<last;++y)if(p.w.get(ix,y,iz)==Mat::Air)p.w.set(ix,y,iz,Mat::Leaf);
    });
}

void pine(Painter& p,Dice& rng,float scale) {
    float h=(6.0f+1.45f*rng.next())*(.70f+.30f*scale);
    float radius=(2.17f+.43f*rng.next())*scale,az=2*Pi*rng.next();
    V3 root{0,-.39f,0}, fork{rng.sym()*.08f,h*.41f,rng.sym()*.08f},tip{rng.sym()*.14f,h-.34f,rng.sym()*.14f};
    p.pole(root,fork,.173f,Mat::Wood);
    p.pole(fork,tip,.111f,Mat::Wood);
    for(int level=0;level<6;++level) {
        float t=level/6.f, y=h*(.30f+.66f*t);
        float reach=radius*(1.f-.85f*t);
        int limbs=level<3?5:4;
        V3 trunk=y<fork.y?root+(fork-root)*((y-root.y)/(fork.y-root.y)):
                             fork+(tip-fork)*((y-fork.y)/(tip.y-fork.y));
        float turn=az+level*1.74f;
        for(int j=0;j<limbs;++j) {
            float angle=turn+j*(2*Pi/limbs)+.21f*rng.sym();
            float r=reach*(.87f+.13f*rng.next());
            V3 knee=trunk+outward(angle,r*.58f,-.25f*(1-t));
            p.pole(trunk,knee,.107f,Mat::Wood);
            V3 c=trunk+outward(angle,r*.42f,.19f+.12f*rng.sym());
            crownLobe(p,c,angle,r*.58f,r*(.40f+.08f*rng.next()),.89f-.38f*t,-.38f*(1-t),rng.next());
        }
    }
    // Uneven, upright leader closes the silhouette without capping it in wood.
    crownLobe(p,tip+V3{0,-.12f,0},az,.49f,.42f,.87f,.16f,rng.next());
}

void broadleaf(Painter& p,Dice& rng,float scale) {
    float h=(5.45f+1.10f*rng.next())*(.78f+.22f*scale);
    float radius=(3.28f+.45f*rng.next())*(.85f+.15f*scale),az=2*Pi*rng.next();
    V3 crotch{rng.sym()*.13f,1.08f+.21f*rng.next(),rng.sym()*.13f};
    p.pole({0,-.42f,0},crotch,.204f*scale,Mat::Wood);
    int limbs=7+int(rng.next()*2);
    for(int i=0;i<limbs;++i) {
        float angle=az+i*2.39996f+.24f*rng.sym();
        float spread=radius*(.35f+.105f*rng.next());
        V3 elbow=crotch+outward(angle,spread*.48f,.64f+.27f*rng.next());
        V3 c=outward(angle,spread,h*(.52f+.11f*rng.next()));
        V3 joint=c-V3{0,.28f,0};
        p.pole(crotch,elbow,.142f,Mat::Wood);
        p.pole(elbow,joint,.112f,Mat::Wood);
        p.pole(joint,joint+outward(angle+.63f,.56f,.39f),.10f,Mat::Wood);
        // A long lateral crown with a hanging outer shoulder and a tilted
        // underside. Its inner third joins the high crown over the crotch.
        crownLobe(p,c,angle,radius*(.49f+.053f*rng.next()),radius*(.34f+.08f*rng.next()),
                  h*(.22f+.036f*rng.next()),-.33f+.21f*rng.sym(),rng.next());
    }
    for(int i=0;i<3;++i) {
        float angle=az+i*2.06f+.26f*rng.sym();
        V3 c=outward(angle,radius*(.15f+.07f*rng.next()),h*(.75f+.07f*rng.next()));
        crownLobe(p,c,angle,radius*.53f,radius*.42f,h*.23f,.24f,rng.next());
    }
}

void scrub(Painter& p,Dice& rng,float s) {
    float az=rng.next()*2*Pi;
    for(int i=0;i<7;++i) {
        float angle=az+i*2.39996f+.29f*rng.sym(),reach=(.60f+.23f*rng.next())*s;
        V3 elbow=outward(angle,reach*.39f,.20f+.09f*rng.next());
        V3 tip=outward(angle,reach,.46f+.32f*rng.next());
        p.pole({0,-.21f,0},elbow,.105f,Mat::Wood);
        leafSpray(p,elbow,tip,.25f,.18f,.06f,.08f);
        if((i&1)==0)crownLobe(p,(elbow+tip)*.5f,angle,.48f*s,.34f*s,.31f*s,.09f,rng.next());
        leafSpray(p,elbow,elbow+outward(angle+.77f,reach*.56f,.27f),.20f,.16f,.03f,-.04f);
    }
}

void stump(Painter& p,Dice& rng,float s) {
    float az=rng.next()*2*Pi, h=.47f+.17f*rng.next();
    for(int i=0;i<5;++i){
        auto end=outward(az+1.28f*i+.21f*rng.sym(),(.46f+.13f*rng.next())*s,-.05f);
        p.pole(end,{0,.27f,0},.159f,Mat::Wood);
    }
    p.columns(-.36f,-.37f,.36f,.37f,[&](int ix,int iz,float x,float z){
        if(x*x+z*z*.87f<.105f*s*s)p.span(ix,iz,-.27f,h+x*.39f-z*.16f,Mat::Wood);
    });
    p.pole({.12f,.18f,-.04f},{.34f,h+.13f,-.10f},.13f,Mat::Wood);
}

void boulder(Painter& p,Dice& rng,float s) {
    // Jointed outcrop: intersect three tilted planes with a buried ovoid.
    float rx=(.98f+.19f*rng.next())*s,rz=(.81f+.14f*rng.next())*s,h=(.91f+.34f*rng.next())*s;
    p.columns(-rx,-rz,rx,rz,[&](int ix,int iz,float x,float z){
        float a=x/rx,b=z/rz,sq=1-a*a-b*b;
        if(sq<=0)return;
        float crest=std::min({std::sqrt(sq),.76f-.32f*a+.16f*b,.94f+.23f*a-.48f*b});
        p.span(ix,iz,-.37f,h*crest-.03f,Mat::Rock);
    });
    p.ellipse({-.71f,.07f,.39f},{.55f,.38f,.40f},Mat::Rock);
}

void cactus(Painter& p,Dice& rng,float s) {
    constexpr Mat skin=Mat::Succulent;
    float h=(2.02f+.51f*rng.next())*s;
    V3 waist{-.045f,h*.40f,.020f},shoulder{-.055f,h*.77f,.045f};
    // Overlapping solid sections taper into a rounded growing tip; there is
    // no detached leaf volume at the joints or on the surface of the stem.
    p.pole({0,-.28f,0},waist,.205f,skin);
    p.pole(waist,shoulder,.222f,skin);
    p.pole(shoulder,{.035f,h,.085f},.177f,skin);
    for(int side:{-1,1}) {
        float y=h*(.31f+.24f*rng.next()),span=.40f+.20f*rng.next(),z=.11f*rng.sym();
        V3 heel{side*span*.72f,y+.06f,z*.75f},knee{side*span,y+.24f,z};
        p.pole({-.035f,y,.025f},heel,.163f,skin);
        p.pole(heel,knee,.158f,skin);
        p.pole(knee,{knee.x+side*.065f,y+.59f+.35f*rng.next(),z+.035f},.145f,skin);
    }
}

void tower(Painter& p) {
    Mat steel=Mat::Steel,wood=Mat::Wood;
    for(int a:{-1,1})for(int b:{-1,1}) {
        p.box(a*.86f-.19f,-.30f,b*.83f-.19f,a*.86f+.19f,.18f,b*.83f+.19f,Mat::Concrete);
        p.pole({a*.86f,.13f,b*.83f},{a*.61f,3.17f,b*.59f},.125f,steel);
        p.pole({a*.84f,.34f,b*.81f},{-a*.72f,1.69f,b*.70f},.098f,steel);
        p.pole({a*.73f,1.61f,b*.70f},{a*.61f,3.12f,-b*.59f},.098f,steel);
    }
    // Access ladder leans from the rear pad into the deck opening.
    for(float u:{-.29f,.29f})p.pole({u,-.12f,-1.12f},{u,3.22f,-.68f},.10f,steel);
    for(int i=0;i<9;++i){float y=.22f+i*.34f,z=-1.10f+y*.132f;p.box(-.31f,y,z-.08f,.31f,y+.14f,z+.08f,steel);}
    p.box(-1.03f,3.04f,-.36f,1.03f,3.25f,.96f,wood);
    for(int i:{-1,1}) {
        float l=i>0?.30f:-1.03f,r=i>0?1.03f:-.30f;
        p.box(l,3.04f,-.94f,r,3.25f,-.36f,wood);
        p.box(i*.92f-.075f,3.25f,-.83f,i*.92f+.075f,3.78f,-.68f,steel);
        p.box(i*.92f-.075f,3.65f,-.86f,i*.92f+.075f,3.80f,.09f,steel);
    }
    p.box(-.84f,3.24f,.68f,.84f,3.73f,.87f,wood);
    for(int side:{-1,1}) {
        float u=side*.75f;
        p.box(u-.09f,3.24f,-.14f,u+.09f,3.73f,.84f,wood);
        for(float v:{-.13f,.74f})p.box(u-.09f,3.69f,v,u+.09f,4.47f,v+.16f,wood);
    }
    p.box(-.74f,3.73f,.72f,.74f,4.30f,.86f,Mat::Glass);
    p.columns(-1.02f,-.40f,1.02f,1.02f,[&](int ix,int iz,float x,float z){
        float y=4.28f+.48f*std::min(1.02f-std::abs(x),.71f-std::abs(z-.31f));
        p.span(ix,iz,y,y+.17f,Mat::RoofSheet);
    });
    Painter::RoofPlane cap[]={{4.28f+.48f*1.02f,.48f,0},{4.28f+.48f*1.02f,-.48f,0},
                              {4.28f+.48f*.40f,0,.48f},{4.28f+.48f*1.02f,0,-.48f}};
    p.foldedSheet(-1.02f,-.40f,1.02f,1.02f,.17f,Mat::RoofSheet,cap);
    p.pole({-.60f,4.22f,.29f},{-.60f,5.19f,.29f},.097f,steel);
}

float localGrade(const Painter& p,float x,float z) {return p.w.ground(p.f.world(x,z))-p.floor;}

void streetLamp(Painter& p) {
    constexpr Mat steel=Mat::Steel;
    // The heavy socket dies into a much slimmer column. The two folds of
    // the outreach meet the underside of a sloping, overhanging shade.
    p.box(-.21f,-.33f,-.21f,.21f,.155f,.21f,Mat::Concrete);
    roofDrum(p,0,0,.14f,.49f,.123f,steel);
    formedBar(p,{0,1.54f,0},{.10f,1.14f,.10f},{.5625f,1,.5625f},steel);
    auto arm=[&](V3 a,V3 b){
        p.hull(ShellShape::backedBox({.5f,.625f,1}),(a+b)*.5f,
               {.095f,0,0},{0,.094f,0},(b-a)*.5f,steel);
    };
    constexpr V3 bend{0,2.893f,.335f};
    arm({0,2.605f,0},bend);
    arm(bend,{0,2.942f,.734f});
    p.ellipse({0,2.839f,.867f},{.138f,.109f,.184f},Mat::Glass);
    p.hull(ShellShape::backedBox({1,.625f,1}),{0,2.937f,.839f},
           {.16f,0,0},{0,.078f,0},{0,-.027f,.241f},steel);
}

void utilityBox(Painter& p) {
    constexpr Mat steel=Mat::Steel;
    p.box(-.46f,-.22f,-.28f,.46f,.14f,.28f,Mat::Concrete);
    p.box(-.39f,.125f,-.22f,.39f,.83f,.18f,steel);
    // A dark reveal between two flush enamel leaves, with the catch on
    // one leaf and downward-facing louvres on the other.
    for(float x:{-.202f,.202f})
        p.hull(ShellShape::backedBox({1,1,.6875f}),{x,.503f,.217f},
               {.188f,0,0},{0,.302f,0},{0,0,.082f},steel,CivicInk::Enamel);
    pitchedPanel(p,-.46f,-.27f,.46f,.31f,.757f,0,.105f,.132f,steel);
    formedBar(p,{.100f,.54f,.294f},{.075f,.113f,.075f},{.375f,1,.625f},steel);
    for(float h:{.352f,.51f})
        p.hull(ShellShape::backedBox({1,.375f,1}),{-.201f,h,.286f},
               {.141f,0,0},{0,.074f,0},{0,-.041f,.084f},steel);
}

void fence(Painter& p) {
    // Each run lands on its own pair of posts, even across a bank.
    float g=localGrade(p,-1.77f,0);
    for(int i=-1;i<=1;++i) {
        float x=i*1.77f,next=i<0?g:localGrade(p,x,0);
        p.box(x-.105f,next-.31f,-.11f,x+.105f,next+.68f,.11f,Mat::Wood);
        if(i>=0)for(float y:{.275f,.555f})
            p.hull(ShellShape::backedBox({1,.6875f,.5625f}),{x-.885f,(g+next)*.5f+y,i?-.119f:.119f},
                   {.885f,(next-g)*.5f,0},{0,.075f,0},{0,0,.081f},Mat::Wood);
        g=next;
    }
}

void hayBale(Painter& p,float s) {
    // Compressed ground contact, two narrow twine wraps. Larger cuttings
    // leave a second roll alongside rather than one overscaled straw barrel.
    float l=.36f*s,r=.37f*s;
    int rolls=s>.93f?2:1;
    for(int i=0;i<rolls;++i) {
        float cx=i?.16f:-.07f,cz=rolls==1?0.f:(i?.38f:-.38f);
        p.volume({cx-l,-.12f,cz-r},{cx+l,r*1.88f,cz+r},[=](float x,float y,float z){
            x-=cx;z-=cz;
            float rim=r-.17f*std::max(0.f,std::abs(x)-l*.72f),v=y-r*.86f;
            float d=z*z+v*v;
            if(d>=rim*rim)return Mat::Air;
            bool twine=std::abs(std::abs(x)-l*.55f)<.048f && d>(rim-.10f)*(rim-.10f);
            return twine?Mat::Wood:Mat::Fabric;
        });
    }
}

} // namespace
#include "scenery_civil.inl"
