// Original fittings, kept in the mesh atlas rather than emitted as one part
// per stitch, buckle, wheel fastener or rib. All dimensions are local [-1,1].
void garments(Builder& b){
    auto hat=[&](Shape id,float width,float lip,float cut,float tilt){
        // Low ear line at both temples; the two end rings roll the rim back
        // into the crown. Front visor and occipital skirt are not symmetric.
        constexpr float levels[]={-.77f,-.63f,-.49f,-.31f,.12f,.53f,.81f,.94f,.985f};
        constexpr float radius[]={.80f,.96f,1,.92f,.93f,.79f,.55f,.33f,.10f};
        constexpr int sides=22,rings=9;
        auto point=[&](int j,int k){
            float a=k*(2*Pi/sides),x=std::cos(a),z=std::sin(a),r=radius[j];
            float edge=(j<4?1.f-j*.19f:0);
            return V3{width*r*x,levels[j]+edge*(tilt*z-cut*x*x+.035f),
                      r*z*(.90f+lip*edge*std::max(z,0.f))};
        };
        b.begin(id);auto base=uint32_t(b.vertices.size());
        for(int j=0;j<rings;++j)for(int k=0;k<=sides;++k){
            V3 p=point(j,k),arc=point(j,k+1)-point(j,k-1),rise=point(std::min(j+1,rings-1),k)-point(std::max(j-1,0),k);
            b.vertex({p,norm(cross(rise,arc)),float(k)/sides,float(j)/(rings-1),Builder::occlusion(p)*(j==1?.72f:1.f)});
        }
        for(int j=0;j+1<rings;++j)for(int k=0;k<sides;++k){
            uint32_t a=base+j*(sides+1)+k,c=a+sides+1;
            b.triangle(a,c,a+1,b.vertices[a].normal+b.vertices[c].normal+b.vertices[a+1].normal);
            b.triangle(c,c+1,a+1,b.vertices[c].normal+b.vertices[c+1].normal+b.vertices[a+1].normal);
        }
        for(int k=0;k<sides;++k){b.cap({0,-.77f,0},point(0,k),point(0,k+1),{0,-1,0});b.cap({0,.985f,0},point(8,k),point(8,k+1),{0,1,0});}
    };
    hat(Shape::Helmet, .98f,.10f,.072f,.12f);hat(Shape::HelmetB,.87f,.06f,.19f,.18f);
    hat(Shape::HelmetC,1.f,.09f,.025f,.04f);hat(Shape::HelmetD,.94f,.10f,.11f,.14f);
    loft(b,Shape::Knee,{{-1,.43f,.45f,0},{-.75f,.74f,.65f,0},{-.31f,.95f,.90f,0},{.12f,.98f,.99f,0},{.55f,.88f,.89f,0},{.86f,.65f,.67f,0},{1,.42f,.36f,0}},12,.79f,Axis::Y);
    loft(b,Shape::Glove,{{-1,.56f,.48f,0},{-.64f,.82f,.66f,-.12f},{-.19f,.96f,.94f,-.05f},{.28f,.91f,.97f,0},{.72f,.77f,.68f,.08f},{1,.60f,.51f,.07f}},12,.68f);
    loft(b,Shape::Visor,{{-1,.14f,.28f,-.30f},{-.69f,.47f,.67f,-.30f},{-.28f,.77f,.83f,-.15f},{.22f,.97f,.95f,.01f},{.65f,.82f,.88f,-.02f},{1,.18f,.50f,-.06f}},18,.70f,Axis::X);
    loft(b,Shape::SleevePatch,{{-1,.52f,.62f,0},{-.75f,.81f,.83f,0},{-.43f,.96f,.95f,0},{.32f,1,.95f,0},{.76f,.78f,.82f,0},{1,.45f,.60f,0}},12,.67f,Axis::Y);
    loft(b,Shape::Jerkin,{{-1,.64f,.54f,0},{-.73f,.83f,.72f,-.05f},{-.29f,.92f,.91f,-.03f},{.10f,.96f,.96f,0},{.46f,.90f,.82f,0},{.77f,.80f,.57f,-.04f},{1,.49f,.41f,0}},16,.68f,Axis::Y);
    for(int s:{-1,1}){
        rail(b,{s*.47f,.83f,.34f},{s*.61f,.39f,.67f},.115f);
        rail(b,{s*.61f,.39f,.67f},{s*.54f,-.36f,.80f},.094f);
    }
}
void bedroll(Builder& b){
    // Two compressed strap channels, a sagging central fold, and a spiral
    // selvage across both ends. The side straps belong to the UV chart.
    loft(b,Shape::Bedroll,{{-.984f,.69f,.72f,0},{-.94f,.90f,.93f,0},{-.78f,.98f,.96f,0},{-.66f,.80f,.82f,.03f},{-.57f,.79f,.81f,.03f},{-.49f,.93f,.94f,0},{-.09f,.98f,.93f,-.04f},{.28f,.96f,.88f,-.05f},{.48f,.94f,.92f,0},{.56f,.79f,.80f,.04f},{.65f,.79f,.81f,.04f},{.77f,.95f,.96f,0},{.93f,.89f,.92f,0},{.984f,.68f,.73f,0}},16,.80f,Axis::X);
    for(int s:{-1,1}){
        auto p=[&](int i,float off,float h){float a=i*(3.80f*Pi/32),r=.065f+i*.0171f+off;return V3{s*h,std::sin(a)*r,std::cos(a)*r};};
        for(int i=0;i<32;++i)b.quad(p(i,-.027f,.989f),p(i,.027f,.999f),p(i+1,.027f,.999f),p(i+1,-.027f,.989f),{float(s),0,0},.58f);
    }
}
void hubFace(Builder& b){
    turn(b,Shape::Hub,{{-.94f,.68f},{-.78f,.94f},{.20f,.98f},{.39f,.89f},{.21f,.74f,.79f},{.02f,.57f,.65f},{.57f,.36f},{.76f,.29f},{.91f,.23f}},24,Axis::X);
    // Petalled wheel web: visible openings between raised ribs, not dots on a flat disk.
    for(int k=0;k<7;++k){
        float a=(k+.16f)*(2*Pi/7),dy=std::sin(a),dz=std::cos(a);
        auto p=[&](float r,float w,float x){return V3{x,r*dy+w*dz,r*dz-w*dy};};
        V3 h=p(.37f,-.075f,.56f),j=p(.36f,.062f,.57f),m=p(.77f,.16f,.29f),n=p(.77f,-.019f,.29f),rib=p(.60f,.03f,.54f);
        b.cap(rib,h,j,{1,0,0});b.cap(rib,j,m,{1,0,0});b.cap(rib,m,n,{1,0,0});b.cap(rib,n,h,{1,0,0});
        rail(b,p(.50f,.025f,.35f),p(.50f,.025f,.59f),.051f,6);
    }
}
void trackRail(Builder& b){
    b.begin(Shape::TrackRail);
    // A full straight run in one instance. Each end overlaps the rolled end
    // casting by half a pitch, so wrapping never teleports an isolated shoe.
    for(int k=0;k<18;++k){
        float mid=-1.f+(k+.5f)*(2.f/18),back=mid-.047f,fore=mid+.047f;
        for(int s:{-1,1}){
            float outer=s*.98f,inner=s*.032f;
            V3 a{outer,-.73f,back},c{inner,-.73f,back+.012f},d{inner,.63f,fore+.003f},e{outer,.69f,fore-.015f};
            b.quad(a,c,d,e,{0,1,0});b.quad(a,e,{outer,-.98f,fore},{outer,-.98f,back},{float(s),0,0},.72f);
            b.quad(e,d,{inner,-.97f,fore+.004f},{outer,-.98f,fore},{0,.1f,1},.64f);
        }
    }
}
void shroud(Builder& b){
    b.begin(Shape::Shroud);
    // Rolled annular lip with genuine daylight through the fan.
    constexpr V2 ring[]={{-.95f,.73f},{-.78f,.85f},{-.13f,.99f},{.51f,.94f},{.92f,.81f},{.98f,.75f},{.71f,.69f},{.09f,.68f},{-.70f,.69f}};
    auto p=[](V2 q,float a){return V3{q.x,q.z*std::cos(a),q.z*std::sin(a)};};
    for(int j=0;j<9;++j){auto u=ring[j],v=ring[(j+1)%9];
        for(int k=0;k<32;++k){float a=k*(2*Pi/32),c=(k+1)*(2*Pi/32),m=(a+c)*.5f;
            b.quad(p(u,a),p(v,a),p(v,c),p(u,c),{u.z-v.z,(v.x-u.x)*std::cos(m),(v.x-u.x)*std::sin(m)},j>=6?.62f:1.f);}
    }
}
void flightFittings(Builder& b){
    loft(b,Shape::Nacelle,{{-1,.44f,.51f,.10f},{-.86f,.67f,.69f,.09f},{-.58f,.88f,.80f,.05f},{-.30f,.91f,.93f,.03f},{.04f,.98f,.99f,0},{.31f,.92f,.90f,-.07f},{.58f,.73f,.71f,-.16f},{.82f,.48f,.49f,-.26f},{1,.09f,.12f,-.31f}},24,.82f);
    loft(b,Shape::Spine,{{-1,.05f,.09f,-.68f},{-.83f,.49f,.36f,-.46f},{-.58f,.83f,.62f,-.26f},{-.22f,1,.84f,-.10f},{.14f,.95f,1,0},{.49f,.76f,.90f,-.05f},{.75f,.43f,.55f,-.27f},{1,.09f,.13f,-.65f}},22,.82f);
    // Swept cambered rotor paddle with a wider cuff, twisting from the root
    // into a distinctly raised, clipped tip. The texture follows span, not Y.
    b.begin(Shape::Blade);
    struct BladeRow{float z,center,width,lift,twist;};
    constexpr BladeRow rows[]={{-1,-.18f,.27f,-.35f,.45f},{-.86f,-.22f,.39f,-.22f,.39f},{-.69f,-.17f,.70f,-.14f,.35f},{-.47f,-.10f,.79f,-.04f,.27f},{.59f,-.07f,.78f,.03f,.14f},{.77f,.06f,.76f,.13f,.08f},{.94f,.27f,.63f,.29f,-.04f},{1,.43f,.41f,.34f,-.09f}};
    constexpr int sides=10,count=8;
    auto point=[&](int k,int j){auto r=rows[k];float a=2*Pi*j/sides,x=std::cos(a),y=std::sin(a);return V3{r.center+r.width*x,r.lift-.11f*x*x+(y*.47f+r.twist*x)*r.width,r.z};};
    uint32_t base=uint32_t(b.vertices.size());
    for(int k=0;k<count;++k)for(int j=0;j<=sides;++j){V3 p=point(k,j),n=norm(cross(point(k,j+1)-point(k,j-1),point(std::min(count-1,k+1),j)-point(std::max(0,k-1),j)));
        b.vertex({p,n,.5f+p.x*.5f,.5f+p.z*.5f,Builder::occlusion(p)});}
    for(int k=0;k<count-1;++k)for(int j=0;j<sides;++j){uint32_t a=base+k*(sides+1)+j,c=a+sides+1;
        b.triangle(a,a+1,c+1,b.vertices[a].normal+b.vertices[a+1].normal+b.vertices[c+1].normal);b.triangle(a,c+1,c,b.vertices[a].normal+b.vertices[c+1].normal+b.vertices[c].normal);}
    for(int k:{0,count-1}){auto r=rows[k];for(int j=0;j<sides;++j)b.cap({r.center,r.lift,r.z},point(k,j),point(k,j+1),{0,0,k?1.f:-1.f});}
    shroud(b);
}
