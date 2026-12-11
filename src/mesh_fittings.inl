// Reusable manufactured fittings. Beads, handles and rack rails are baked into
// their parent mesh; they don't become a forest of little instance boxes.
void rail(Builder& b,V3 a,V3 d,float radius,int sides=6) {
    V3 axis=norm(d-a),v=norm(cross(std::abs(axis.y)<.84f?V3{0,1,0}:V3{1,0,0},axis)),w=cross(axis,v);
    for(int i=0;i<sides;++i){float t=i*2*Pi/sides,s=(i+1)*2*Pi/sides;
        V3 e=(v*std::cos(t)+w*std::sin(t))*radius,h=(v*std::cos(s)+w*std::sin(s))*radius;
        b.quad(a+e,d+e,d+h,a+h,e+h);b.cap(a,a+e,a+h,axis*(-1.f));b.cap(d,d+e,d+h,axis);
    }
}
void fittings(Builder& b){
    b.begin(Shape::Basket);
    for(float y:{-.67f,.70f}){
        V3 c[]={{-.85f,y,.90f},{-.92f,y,-.48f},{-.73f,y,-.91f},{.73f,y,-.91f},{.92f,y,-.48f},{.85f,y,.90f}};
        for(int i=0;i<5;++i)rail(b,c[i],c[i+1],.042f);
    }
    for(float x:{-.73f,-.37f,0.f,.37f,.73f}){
        rail(b,{x,-.67f,-.91f},{x,.70f,-.91f},.040f);rail(b,{x,-.67f,-.90f},{x,-.67f,.87f},.036f);
    }
    for(int s:{-1,1})for(float z:{-.46f,.21f,.84f})rail(b,{s*.87f,-.67f,z},{s*.87f,.70f,z},.040f);
    b.begin(Shape::Grating);
    b.quad({-1,-.85f,-1},{1,-.85f,-1},{1,-.85f,1},{-1,-.85f,1},{0,1,0},.42f);
    for(int s:{-1,1}){
        rail(b,{s*.96f,-.02f,-.95f},{s*.96f,-.02f,.95f},.038f);
        rail(b,{-.95f,-.02f,s*.96f},{.95f,-.02f,s*.96f},.038f);
    }
    for(int j=0;j<9;++j){float z=-.85f+j*.209f;
        b.quad({-.90f,-.42f,z-.077f},{.90f,-.42f,z-.077f},{.90f,.52f,z+.049f},{-.90f,.52f,z+.049f},{0,1,-.4f});
        b.quad({-.90f,.52f,z+.049f},{.90f,.52f,z+.049f},{.90f,-.56f,z+.062f},{-.90f,-.56f,z+.062f},{0,0,1},.57f);
    }
    rail(b,{0,-.13f,-.93f},{0,-.13f,.93f},.022f);
    turn(b,Shape::Hatch,{{-1,.74f},{-.63f,.96f},{-.33f,1},{-.13f,.98f},{-.08f,.88f},{.18f,.86f},{.33f,.82f}},24,Axis::Y);
    rail(b,{-.32f,.32f,.09f},{-.32f,.81f,.09f},.055f);
    rail(b,{-.32f,.81f,.09f},{.33f,.81f,.09f},.055f);rail(b,{.33f,.81f,.09f},{.33f,.32f,.09f},.055f);
    turn(b,Shape::Jacket,{{-1,.71f},{-.94f,.92f},{-.80f,.95f},{-.74f,.82f},{-.40f,.83f},{-.36f,1},{-.08f,.99f},{-.04f,.76f},{.64f,.70f},{.67f,.77f},{.77f,.76f},{.80f,.66f},{1,.55f}},20);
    turn(b,Shape::Nozzle,{{-1,.74f},{-.66f,.94f},{-.16f,.98f},{.68f,.84f},{1,.76f},{1,.63f,.49f},{.30f,.61f,.43f},{-.37f,.36f,.27f}},28);
    for(int j=0;j<16;++j){float a=j*2*Pi/16,s=(j+.91f)*2*Pi/16;
        auto c=[](float t,float r,float z){return V3{r*std::cos(t),r*std::sin(t),z};};
        b.quad(c(a,.978f,-.28f),c(s,.978f,-.28f),c(s-.025f,.796f,.89f),c(a+.025f,.796f,.89f),c((a+s)*.5f,1,0),j%2?.87f:1.f);
    }
    b.begin(Shape::ArrayPanel);
    constexpr V2 outline[]={{-.83f,1},{.83f,1},{1,.70f},{1,-.72f},{.83f,-1},{-.83f,-1},{-1,-.72f},{-1,.70f}};
    for(int i=0;i<8;++i){
        V2 u=outline[i],v=outline[(i+1)%8];
        V3 a{u.x,u.z,.70f},d{v.x,v.z,.70f},c{v.x*.93f,v.z*.93f,-.38f},e{u.x*.93f,u.z*.93f,-.38f};
        b.cap({0,0,.70f},a,d,{0,0,1});b.cap({0,0,-.38f},c,e,{0,0,-1});
        b.quad(a,d,c,e,{u.x+v.x,u.z+v.z,0});
    }
    for(int s:{-1,1}){
        rail(b,{s*.85f,-.68f,-.46f},{0,.07f,-.85f},.042f);
        rail(b,{0,.07f,-.85f},{s*.85f,.68f,-.46f},.042f);
    }
    b.begin(Shape::CanopyBow);
    for(int j=0;j<18;++j){float a=j*Pi/18,t=(j+1)*Pi/18;
        auto p=[](float a,float r,float z){return V3{std::cos(a)*r,std::sin(a)*r,z};};
        b.quad(p(a,1,-1),p(a,1,1),p(t,1,1),p(t,1,-1),p((a+t)*.5f,1,0));
        for(int z:{-1,1})b.quad(p(a,.88f,float(z)),p(a,1,float(z)),p(t,1,float(z)),p(t,.88f,float(z)),{0,0,float(z)});
    }
    b.begin(Shape::Roundel);
    for(int j=0;j<28;++j){float a=j*2*Pi/28,t=(j+1)*2*Pi/28;
        auto p=[](float a,float r){return V3{r*std::cos(a),0,r*std::sin(a)};};
        b.quad(p(a,.71f),p(a,1),p(t,1),p(t,.71f),{0,1,0});
    }
    b.quad({-.55f,0,0},{0,0,.17f},{.55f,0,0},{0,0,-.17f},{0,1,0});
    b.quad({-.15f,0,0},{0,0,.58f},{.15f,0,0},{0,0,-.54f},{0,1,0});
    deck(b,Shape::SkirtPanel,{{-1,.74f,.87f,.015f,.89f,.89f,.12f},{-.77f,.95f,.96f,0,.91f,.91f,.12f},{.48f,1,1,0,.92f,.92f,.10f},{.80f,.89f,1,0,.91f,.92f,.10f},{1,.78f,.94f,0,.90f,.92f,.10f}});
    wings(b,Shape::Strake,{{0,0,1,-.98f,.88f},{.48f,.03f,.75f,-.92f,.72f},{.76f,-.07f,.06f,-.83f,.33f},{1,-.12f,-.47f,-.71f,.12f}});
    loft(b,Shape::Sleeve,{{-1,.59f,.54f,0},{-.84f,.78f,.77f,0},{-.35f,.84f,.90f,.03f},{-.11f,.95f,.92f,0},{.02f,.90f,.91f,-.03f},{.49f,1,.97f,0},{.78f,.89f,.86f,.04f},{1,.67f,.60f,0}},14,.83f);
    loft(b,Shape::Trouser,{{-1,.63f,.62f,0},{-.81f,.78f,.71f,.01f},{-.58f,.84f,.76f,.04f},{-.32f,.80f,.83f,0},{-.12f,.94f,.89f,-.05f},{.29f,.97f,.97f,0},{.70f,1,.96f,.02f},{1,.86f,.83f,0}},14,.76f);
}
