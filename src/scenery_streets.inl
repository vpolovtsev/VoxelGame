// Whole parcel types, not small decorations applied to the same roof slab.
namespace {
constexpr float stairBack=-1.42f,stairFront=.53f;
void stairSlab(Painter& p,float l,float r,float back,float front,float y,float a,float b) {
    // Floor and landing wrap a real opening in the slab.
    p.box(l,y,back,a,y+.155f,front,Mat::Concrete);
    p.box(b,y,back,r,y+.155f,front,Mat::Concrete);
    p.box(a,y,back,b,y+.155f,stairBack,Mat::Concrete);
    p.box(a,y,stairFront,b,y+.155f,front,Mat::Concrete);
}
void flight(Painter& p,float a,float b,float base,float rise,bool turn) {
    for(int i=0;i<8;++i) {
        int tread=turn?7-i:i;float pitch=(stairFront-stairBack)/8;
        float y=base+rise*(i+1)/8, z=stairBack+tread*pitch;
        p.box(a,y-.25f,z-.018f,b,y+.03f,z+pitch+.018f,Mat::Concrete);
    }
}

void rowhouses(Painter& p,Dice& rng) {
    // Three attached, deep lots; roof ridges, stepped party walls and chimney
    // stacks identify individual addresses even when the rear faces the camera.
    constexpr float w=1.81f,story=1.36f;
    int raised=int(rng.next()*3),rendered=(raised+1+int(rng.next()*2))%3;
    for(int i=0;i<3;++i) {
        float c=(i-1)*w,l=c-w*.5f,r=c+w*.5f;
        float back=i==1?-2.69f:-2.18f-.47f*rng.next(),front=2.35f+.17f*rng.next();
        int floors=i==raised?3:2;float h=story*floors;
        Mat finish=i==rendered?Mat::Plaster:Mat::Brick;
        p.box(l,-.39f,back,r,.13f,front,Mat::Concrete);
        Facade street{p,Face::Front,front,finish,.30f},rear{p,Face::Back,back,Mat::Brick,.32f};
        for(int j=0;j<floors;++j) {
            float y=j*story,top=y+story;
            if(j==0 && i==1)street.bay(l,r,y,top,.87f,y,top-.20f,Light::Open);
            else if(j==0) {
                street.bay(l,c-.09f,y,top,.58f,y,top-.22f,Light::Open);
                street.bay(c-.09f,r,y,top,.67f,y+.36f,top-.22f,Light::Pane);
            }else {
                street.bay(l,c,y,top,.52f,y+.32f,top-.20f,Light::Pane);
                street.bay(c,r,y,top,.52f,y+.32f,top-.20f,
                    j==1 && i!=raised && i!=rendered?Light::Patched:Light::Pane);
                street.band(l+.08f,r-.08f,y+.19f,y+.32f,-.13f,.15f,Mat::Concrete);
            }
            rear.bay(l,c,y,top,.51f,y+.42f,top-.23f,Light::Pane);
            rear.bay(c,r,y,top,.52f,y+.42f,top-.23f,Light::Pane);
            for(int side:{-1,1}) {
                bool outside=(i==0&&side==-1)||(i==2&&side==1);
                Facade end{p,side==-1?Face::Left:Face::Right,side==-1?l:r,Mat::Brick,.17f};
                if(outside) {
                    float mid=(back+front)*.5f;
                    end.bay(back,mid,y,top,.77f,y+.47f,top-.24f,Light::Pane);
                    end.bay(mid,front,y,top,.77f,y+.47f,top-.24f,Light::Pane);
                }else end.band(back,front,y,top,0,.17f,Mat::Brick);
            }
            float a=l+.18f,b=l+.78f;
            if(j)stairSlab(p,l,r,back,front,y,a,b);
            if(j+1<floors)flight(p,a,b,y,story,(j&1)!=0);
        }
        street.band(l,r,h-.18f,h+.06f,-.12f,.24f,Mat::Concrete);
        if(i==raised) {
            rainHead(street,r-.08f,h+.33f);
            float door=i==1?c:(l+c-.09f)*.5f;
            street.band(door-.43f,door+.43f,1.15f,1.32f,-.36f,.12f,Mat::RoofSheet);
        }
        // One address has a low membrane and coping; its neighbours have
        // steep slated front and rear pitches and a narrow flat upper deck.
        if(i==raised)flatRoof(p,l,back,r,front,h,Mat::Asphalt,Mat::Brick,.21f);
        else {
            p.columns(l,back-.08f,r,front+.08f,[&](int ix,int iz,float u,float v){
                float hip=std::clamp(std::min(v-back,front-v)*.99f,0.f,.86f),level=h+hip;
                if((u<l+.17f||u>r-.17f)&&v>=back&&v<front)p.span(ix,iz,h,level+.25f,Mat::Brick);
                else p.span(ix,iz,level,level+.18f,hip<.855f?Mat::TileRoof:Mat::Asphalt);
            });
            p.sheet(l,back-.08f,r,back,h,0,0,.18f,Mat::TileRoof);
            p.sheet(l,front,r,front+.08f,h,0,0,.18f,Mat::TileRoof);
            auto segment=[&](float a,float b,float low,float high,Mat skin){
                for(float u:{l,r-.17f})p.ramp(u,a,u+.17f,b,h,low+.25f,high+.25f,false,Mat::Brick);
                p.sheet(l+.17f,a,r-.17f,b,low,0,(high-low)/(b-a),.18f,skin);
            };
            constexpr float endTile=.855f/.99f,endPitch=.86f/.99f;
            segment(back,back+endTile,h,h+.855f,Mat::TileRoof);
            segment(back+endTile,back+endPitch,h+.855f,h+.86f,Mat::Asphalt);
            segment(back+endPitch,front-endPitch,h+.86f,h+.86f,Mat::Asphalt);
            segment(front-endPitch,front-endTile,h+.86f,h+.855f,Mat::Asphalt);
            segment(front-endTile,front,h+.855f,h,Mat::TileRoof);
        }
        float z=back+.92f+.43f*rng.next(),flue=h+(i==raised?.58f:1.46f);
        p.box(l+.19f,h-.08f,z,l+.53f,flue,z+.37f,Mat::Brick);
        p.box(l+.17f,flue,z-.025f,l+.56f,flue+.14f,z+.40f,Mat::Concrete);
        p.box(l+.25f,flue+.12f,z+.07f,l+.47f,flue+.36f,z+.31f,Mat::Brick);
    }
}

void streetFlats(Painter& p,Dice& rng,bool retail) {
    // Rendered corner building over a band of shop glass. A lower side wing
    // and an inset loggia break up both the footprint and the cornice line.
    float x=retail?1.92f+.18f*rng.next():2.28f+.15f*rng.next(),z=retail?1.78f:2.69f;
    float story=retail?1.48f:1.36f,split=.63f,upperFront=z-.60f;
    int floors=retail?2:3+int(rng.next()*2);
    Mat skin=Mat::Plaster,masonry=Mat::Brick,steel=Mat::Steel;
    footing(p,x,z);
    Facade street{p,Face::Front,z,masonry,.39f},back{p,Face::Back,-z,masonry};
    street.bay(-x,-.52f,0,story,x-.84f,.19f,story-.18f,Light::Paired);
    street.bay(-.52f,.52f,0,story,.84f,0,story-.18f,Light::Open);
    street.bay(.52f,x,0,story,x-.84f,.19f,story-.18f,Light::Paired);
    back.windows(x,4,0,story,.56f,.39f,story-.21f,Light::Pane);
    for(int d:{-1,1})Facade{p,d<0?Face::Left:Face::Right,d*x,masonry}.windows(z,2,0,story,.72f,.27f,story-.18f,Light::Paired);
    street.band(-x,x,story-.21f,story+.04f,-.17f,.22f,steel);
    // A single tenant has put out its canvas. The other shop and the stair
    // entrance retain their own frontage instead of a repeated ribbon of props.
    if(retail)shopBlind(p,-x+.09f,-.53f,z,story+.07f,.59f);
    for(int j=1;j<floors;++j) {
        float y=story*j,top=story*(j+1),r=(j==floors-1)?split:x;
        // Complete floor below the terrace. The central circulation aisle is
        // clear at street level; the stairs are against the left-hand wall.
        float a=-x+.20f,b=-x+.88f;
        stairSlab(p,-x,x,-z,j==1?z:upperFront,y,a,b);
        flight(p,a,b,y-story,story,(j&1)==0);
        Facade upper{p,Face::Front,upperFront,skin},rear{p,Face::Back,-z,skin};
        float mid=(-x+r)*.5f;
        upper.bay(-x,mid,y,top,(mid+x)*.73f,y+.16f,top-.22f,Light::OpenDoorWithSidelight);
        upper.bay(mid,r,y,top,(r-mid)*.71f,y+.37f,top-.22f,Light::Paired);
        rear.bay(-x,mid,y,top,(mid+x)*.69f,y+.40f,top-.24f,Light::Paired);
        rear.bay(mid,r,y,top,(r-mid)*.69f,y+.40f,top-.24f,Light::Paired);
        for(int d:{-1,1}) {
            Facade side{p,d<0?Face::Left:Face::Right,d<0?-x:r,skin};
            float at=-z+1.46f;
            side.bay(-z,at,y,top,.68f,y+.47f,top-.23f,Light::Pane);
            side.bay(at,upperFront,y,top,(upperFront-at)*.76f,y+.36f,top-.23f,Light::Paired);
        }
        if(j==1) {
            // Balcony guard, separated from the glazing and anchored in the deck.
            Facade rail{p,Face::Front,z,steel};
            rail.band(-x,x,y+.51f,y+.65f,0,.16f,steel);
            for(int k=0;k<5;++k){float u=-x+.09f+k*(2*x-.18f)/4;rail.band(u-.08f,u+.08f,y+.13f,y+.56f,0,.16f,steel);}
        }
        if(r==split) {
            float far=j==1?z:upperFront;
            p.box(split,y+.15f,-z,x,y+.29f,far,Mat::Asphalt);
            parapet(p,split,-z,x,far,y+.11f,skin,.20f);
            // Two low utility lockers stand against the step wall, not on a
            // second roof skin. The rest of this terrace is exposed membrane.
            if(!retail) {
                p.box(split+.04f,y+.28f,-z+.39f,split+.45f,y+.90f,-z+1.30f,steel);
                p.box(split+.04f,y+.28f,-z+1.30f,split+.40f,y+.65f,-z+1.80f,steel);
            }
        }
    }
    float h=floors*story;
    flatRoof(p,-x,-z,split,upperFront,h,Mat::Asphalt,skin,.17f);
    p.box(-x-.08f,h-.10f,-z-.04f,-x+.14f,h+.09f,upperFront+.09f,Mat::Concrete);
    p.box(-x-.08f,h-.10f,upperFront-.10f,split+.08f,h+.09f,upperFront+.09f,Mat::Concrete);
    p.box(-x+.36f,h+.13f,-z+.57f,-x+.84f,h+.55f,-z+1.12f,masonry);
    p.box(-x+.30f,h+.53f,-z+.51f,-x+.90f,h+.69f,-z+1.18f,Mat::Concrete);
}

void warehouse(Painter& p,Dice& rng) {
    float x=1.51f+.21f*rng.next(),z=2.38f+.12f*rng.next(),h=1.98f+.17f*rng.next();
    Mat brick=Mat::Brick,steel=Mat::Steel;
    footing(p,x,z);
    Facade front{p,Face::Front,z,brick},back{p,Face::Back,-z,brick};
    front.bay(-x,.52f,0,h,1.55f,0,h-.51f,Light::Open);
    front.bay(.52f,x,0,h,.65f,0,1.23f,Light::Open);
    pitchedPanel(p,-x+.03f,z-.08f,.53f,z+.36f,h-.23f,0,-.28f,.15f,Mat::RoofSheet);
    front.band(-x+.03f,.53f,h-.51f,h-.31f,-.065f,.16f,steel); // shutter housing
    // The receiving shelf is around the corner inside the bay. Nothing
    // narrows either the cart entrance or the adjacent pedestrian door.
    p.box(-x+.20f,.13f,-z+.24f,-.20f,.49f,-z+1.01f,Mat::Wood);
    back.windows(x,2,0,h,.64f,.85f,h-.27f,Light::Paired);
    int spans=3;float pitch=2*z/spans;
    for(int i=0;i<spans;++i) {
        float rear=-z+i*pitch,street=rear+pitch;
        for(int d:{-1,1})Facade{p,d>0?Face::Right:Face::Left,d*x,brick}.bay(rear,street,0,h,pitch-.38f,.59f,h-.24f,Light::Paired);
        // The deep vertical northlight is visible from above as a dark line
        // between roof slopes. Each tooth has brick end walls and a steel sill.
        p.columns(-x-.06f,rear,x+.06f,street,[&](int ix,int iz,float u,float v){
            float t=(v-rear)/pitch,roof=h+.67f*t;
            if(std::abs(u)>x-.23f)p.span(ix,iz,h,roof,brick);
            else if(v>street-.20f) {
                p.span(ix,iz,h,h+.17f,steel);
                bool post=std::abs(u)<.08f || std::abs(std::abs(u)-x*.52f)<.075f;
                p.span(ix,iz,h+.17f,roof,post?steel:Mat::Glass);
            }
            p.span(ix,iz,roof,roof+.17f,Mat::RoofSheet);
        });
        float slope=.67f/pitch,face=street-.20f,atFace=h+.67f-.20f*slope;
        p.sheet(-x-.06f,rear,x+.06f,street,h,0,slope,.17f,Mat::RoofSheet);
        for(float u:{-x-.06f,x-.23f})p.ramp(u,rear,u+.29f,street,h,h,h+.67f,false,brick);
        p.boxHull(-x+.23f,h,face,x-.23f,h+.17f,street,steel);
        float posts[]={-x+.23f,-x*.52f-.075f,-x*.52f+.075f,-.08f,.08f,x*.52f-.075f,x*.52f+.075f,x-.23f};
        for(int j=0;j<7;++j)p.ramp(posts[j],face,posts[j+1],street,h+.17f,atFace,h+.67f,false,(j&1)?steel:Mat::Glass);
    }
    p.box(x-.54f,h-.09f,-z+.28f,x-.24f,h+.94f,-z+.58f,steel);
    rainHead(Facade{p,Face::Left,-x,brick},-z+.11f,h+.13f);
}

void urbanResidence(Painter& p,Dice& rng) {
    float type=rng.next();
    if(type<.44f)rowhouses(p,rng);
    else if(type<.72f)streetFlats(p,rng,false);
    else apartment(p,rng);
}
void urbanBusiness(Painter& p,Dice& rng) {
    float type=rng.next();
    if(type<.38f)warehouse(p,rng);
    else if(type<.72f)streetFlats(p,rng,true);
    else shop(p,rng);
}

void villageHome(Painter& p,Dice& rng) {
    if(rng.next()>=.31f){house(p,rng);return;}
    // Taller field-edge dwelling with a half-hipped roof and a veranda that
    // turns the corner. The lower cottages use a different plan and roof line.
    float x=1.28f+.18f*rng.next(),z=1.54f+.12f*rng.next(),story=1.34f,h=2*story;
    Mat siding=rng.next()<.51f?Mat::Plaster:Mat::Wood;
    footing(p,x,z);
    for(int level=0;level<2;++level) {
        float y=level*story,top=y+story;
        Facade front{p,Face::Front,z,siding},back{p,Face::Back,-z,siding};
        front.bay(-x,-.17f,y,top,.78f,y+.38f,top-.20f,Light::Paired);
        front.bay(-.17f,x,y,top,.75f,y+(level?.38f:0.f),top-.19f,level?Light::Pane:Light::Open);
        back.windows(x,2,y,top,.61f,y+.41f,top-.20f,Light::Pane);
        for(int side:{-1,1})Facade{p,side>0?Face::Right:Face::Left,side*x,siding}.windows(z,2,y,top,.58f,y+.42f,top-.24f,Light::Paired);
    }
    stairSlab(p,-x,x,-z,z,story,-x+.19f,-x+.79f);
    flight(p,-x+.19f,-x+.79f,0,story,false);
    Mat tile=rng.next()<.70f?Mat::TileRoof:Mat::RoofSheet;
    p.columns(-x-.16f,-z-.16f,x+.16f,z+.16f,[&](int ix,int iz,float u,float v){
        float rise=std::min(x-std::abs(u),z-std::abs(v)+.48f)*.73f,roof=h+rise;
        if(std::abs(v)>z-.23f && std::abs(v)<z && std::abs(u)<x)p.span(ix,iz,h,roof,siding);
        p.span(ix,iz,roof,roof+.18f,tile);
    });
    constexpr float pitch=.73f,clip=.48f;
    Painter::RoofPlane hip[]={{h+x*pitch,pitch,0},{h+x*pitch,-pitch,0},{h+(z+clip)*pitch,0,pitch},{h+(z+clip)*pitch,0,-pitch}};
    p.foldedSheet(-x-.16f,-z-.16f,x+.16f,z+.16f,.18f,tile,hip);
    // End elevation under the clipped gable; the horizontal part is the
    // bottom edge of the hip. Neither the door nor the attic is filled.
    for(float v:{-z,z-.23f}) {
        p.ramp(-x,v,-x+clip,v+.23f,h,h,h+clip*pitch,true,siding);
        p.boxHull(-x+clip,h,v,x-clip,h+clip*pitch,v+.23f,siding);
        p.ramp(x-clip,v,x,v+.23f,h,h+clip*pitch,h,true,siding);
    }
    p.box(-.81f,h-.11f,-.64f,-.44f,h+1.12f,-.27f,Mat::Brick);
    p.box(-.86f,h+1.10f,-.70f,-.39f,h+1.26f,-.22f,Mat::Concrete);
    float edge=z+.55f;
    p.box(-x,-.22f,z-.08f,x+.40f,.17f,edge,Mat::Wood);
    p.box(x-.09f,-.22f,-.57f,x+.40f,.17f,z,Mat::Wood);
    for(float u:{-x+.11f,.12f,x+.24f})p.box(u-.08f,.15f,edge-.19f,u+.08f,1.34f,edge-.03f,Mat::Wood);
    p.box(x+.15f,.15f,-.54f,x+.32f,1.34f,-.36f,Mat::Wood);
    p.columns(-x-.08f,-.60f,x+.46f,edge+.06f,[&](int ix,int iz,float u,float v){
        if(v<z-.17f && u<x-.14f)return;
        float roof=1.46f-.32f*std::max(v-z,u-x);
        p.span(ix,iz,roof,roof+.16f,Mat::RoofSheet);
    });
    Painter::RoofPlane veranda[]={{1.46f+.32f*z,0,-.32f},{1.46f+.32f*x,-.32f,0}};
    p.foldedSheet(-x-.08f,z-.17f,x+.46f,edge+.06f,.16f,Mat::RoofSheet,veranda);
    p.foldedSheet(x-.14f,-.60f,x+.46f,z-.17f,.16f,Mat::RoofSheet,veranda);
    // Rain off the return veranda empties into a wash tub, on the side deck
    // rather than in the doorway. A visible empty basin, not a capped barrel.
    float a=x-.04f,b=x+.37f,v=-.31f;
    p.box(a,.17f,v,b,.30f,v+.69f,Mat::Steel);
    for(float u:{a,b-.13f})p.box(u,.29f,v,u+.13f,.58f,v+.69f,Mat::Steel);
    for(float t:{v,v+.55f})p.box(a+.13f,.29f,t,b-.13f,.58f,t+.14f,Mat::Steel);
}
} // namespace
