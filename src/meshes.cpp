#include "unit_shapes.hpp"
#include "roster_contract.hpp"
#include <limits>
#include <optional>
#include <initializer_list>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include "mesh_livery.inl"
#include <windows.h>
#include "mesh_import.inl"

namespace vf {
namespace {
using art::Shape;
struct Vertex { V3 p,n; float u,v,ao; };
struct Builder {
    std::vector<MeshVertex>& vertices;
    std::vector<uint32_t>& indices;
    std::vector<MeshRange>& ranges;
    Shape current=Shape::Box;
    void begin(Shape id) { current=id; ranges[size_t(id)].first=uint32_t(indices.size()); }
    uint32_t vertex(Vertex a) {
        // Adjacent charts share an array slice, never an unpadded edge. Flat
        // armored faces select a chart as a whole; curved shells keep their seam.
        int q=0;
        auto grouped=[&](Shape first,Shape last){return current>=first && current<=last;};
        if(grouped(Shape::TurretA,Shape::HouseD) || current==Shape::Cheek || current==Shape::Shelter){
            bool top=a.n.y>.33f || current==Shape::TurretC;
            if(top){a.u=.5f+.5f*a.p.x;a.v=.5f-.5f*a.p.z;}
            else{q=1;a.u=.5f+.5f*(std::abs(a.n.x)>std::abs(a.n.z)?(a.n.x>0?-a.p.z:a.p.z):a.p.x);a.v=.5f-.5f*a.p.y;}
        }else if(current==Shape::Spine || current==Shape::Pod ||
                 current==Shape::Blade || current==Shape::Sleeve || current==Shape::Trouser)q=1;
        else if(current==Shape::Hub || current==Shape::Sprocket){q=2;a.u=.5f+.5f*a.p.z;a.v=.5f-.5f*a.p.y;}
        else if(current==Shape::Fin || current==Shape::Tailfin || current==Shape::Jerkin || current==Shape::Helmet || grouped(Shape::HelmetB,Shape::HelmetD))q=2;
        else if(current==Shape::Roundel || current==Shape::SleevePatch){q=2;a.u=.5f+.5f*a.p.x;a.v=.5f-.5f*a.p.z;}
        else if(current==Shape::Bedroll){q=2;a.v=.5f+.5f*a.p.x;} // keep the end spirals out of the straps
        else if(current==Shape::Pack || current==Shape::Stow || current==Shape::Tailplane || current==Shape::Droop || current==Shape::Canard || current==Shape::Strake)q=3;
        else if(current==Shape::SkirtPanel){q=3;a.u=.5f+.5f*a.p.z;a.v=.5f-.5f*a.p.y;}
        else if(current==Shape::Dish || current==Shape::ArrayPanel){q=3;a.u=.5f+.5f*a.p.x;a.v=.5f-.5f*a.p.y;}
        a.u=((q&1)+.012f+.976f*sat(a.u))*.5f;a.v=((q>>1)+.012f+.976f*sat(a.v))*.5f;
        auto i=uint32_t(vertices.size());
        vertices.push_back({a.p,a.n,a.u,a.v,a.ao}); return i;
    }
    void triangle(uint32_t a,uint32_t b,uint32_t c,V3 expected) {
        const V3 p=vertices[a].pos;
        auto n=cross(vertices[b].pos-p,vertices[c].pos-p);
        if (dot(n,n)<1.e-14f) return;
        if (dot(n,expected)<0) std::swap(b,c);
        indices.push_back(a); indices.push_back(b); indices.push_back(c);
        ranges[size_t(current)].count+=3;
    }
    static float occlusion(V3 p) { return .83f+.13f*p.y; }
    void quad(V3 a,V3 b,V3 c,V3 d,V3 toward,float shade=1.f) {
        auto n=norm(cross(b-a,c-a)); if (dot(n,toward)<0) n=n*(-1.f);
        uint32_t i=vertex({a,n,0,0,occlusion(a)*shade});
        vertex({b,n,1,0,occlusion(b)*shade}); vertex({c,n,1,1,occlusion(c)*shade}); vertex({d,n,0,1,occlusion(d)*shade});
        triangle(i,i+1,i+2,toward); triangle(i,i+2,i+3,toward);
    }
    void cap(V3 mid,V3 a,V3 b,V3 n,float shade=1.f) {
        auto uv=[&](V3 p){return V2{(std::abs(n.x)>.5f?p.z:p.x)*.5f+.5f,(std::abs(n.y)>.5f?p.z:p.y)*.5f+.5f};};
        V2 m=uv(mid),s=uv(a),t=uv(b);
        uint32_t i=vertex({mid,n,m.x,m.z,occlusion(mid)*shade});
        vertex({a,n,s.x,s.z,occlusion(a)*shade}); vertex({b,n,t.x,t.z,occlusion(b)*shade}); triangle(i,i+1,i+2,n);
    }
};

enum class Axis { Z,Y,X };
V3 along(V3 p,Axis ax) {
    return ax==Axis::Z ? p : ax==Axis::Y ? V3{p.x,p.z,-p.y} : V3{p.z,p.y,-p.x};
}
struct Ring { float z,x,y,offset; };
// Cross sections sampled independently along the fuselage: nose, belly and
// spine have distinct curves. Squared sections still have continuous normals.
template<size_t N>
void loft(Builder& b,Shape shape,const Ring (&rows)[N],int sides=20,float power=1,Axis axis=Axis::Z) {
    b.begin(shape);
    std::array<Ring,2*N-1> skin;const Ring* r=rows;int count=int(N);
    // Intermediate elliptical formers follow the tangent of each authored
    // station. Limit each tangent at crests to avoid bulging through the skin.
    if((shape>=Shape::JetA && shape<=Shape::JetD) || (shape>=Shape::HeliA && shape<=Shape::HeliD) ||
       shape==Shape::Bubble || shape==Shape::Nacelle || shape==Shape::Spine){
        for(size_t k=0;k+1<N;++k){
            const auto &a=rows[k],&d=rows[k+1];float dz=d.z-a.z;
            auto mid=[&](float Ring::*field){
                float slope=(d.*field-a.*field)/dz;
                auto join=[](float x,float y){return x*y>0?2*x*y/(x+y):0.f;};
                float start=k?join((a.*field-rows[k-1].*field)/(a.z-rows[k-1].z),slope):slope;
                float end=k+2<N?join((rows[k+2].*field-d.*field)/(rows[k+2].z-d.z),slope):slope;
                return (a.*field+d.*field)*.5f+dz*(start-end)*.125f;
            };
            skin[k*2]=a;skin[k*2+1]={(a.z+d.z)*.5f,mid(&Ring::x),mid(&Ring::y),mid(&Ring::offset)};
        }
        skin.back()=rows[N-1];r=skin.data();count=int(skin.size());
    }
    auto point=[&](int k,int j){
        float a=float(j)*2.f*Pi/sides,c=std::cos(a),s=std::sin(a);
        if(power!=1) {c=std::copysign(std::pow(std::abs(c),power),c);s=std::copysign(std::pow(std::abs(s),power),s);}
        return along({r[k].x*c,r[k].offset+r[k].y*s,r[k].z},axis);
    };
    uint32_t base=uint32_t(b.vertices.size());
    for(int k=0;k<count;++k) for(int j=0;j<=sides;++j) {
        V3 p=point(k,j), around=point(k,j+1)-point(k,j-1);
        V3 axial=point(std::min(count-1,k+1),j)-point(std::max(0,k-1),j);
        b.vertex({p,norm(cross(around,axial)),float(j)/sides,.5f+.5f*r[k].z,Builder::occlusion(p)});
    }
    for(int k=0;k<count-1;++k) for(int j=0;j<sides;++j) {
        uint32_t a=base+k*(sides+1)+j,d=a+sides+1;
        V3 n=b.vertices[a].normal+b.vertices[a+1].normal+b.vertices[d].normal;
        b.triangle(a,a+1,d+1,n); b.triangle(a,d+1,d,n);
    }
    for(int end : {0,count-1}) {
        V3 n=along({0,0,end ? 1.f:-1.f},axis),p=along({0,r[end].offset,r[end].z},axis);
        for(int j=0;j<sides;++j) b.cap(p,point(end,j),point(end,j+1),n);
    }
}

struct Deck { float y,x,z,shift,front,rear,cut; };
std::array<V3,8> corners(Deck a) {
    float n=a.shift+a.z,t=a.shift-a.z;
    return {{{a.x*a.front,a.y,n},{a.x,a.y,n-a.z*a.cut},{a.x,a.y,t+a.z*.20f},{a.x*a.rear,a.y,t},
             {-a.x*a.rear,a.y,t},{-a.x,a.y,t+a.z*.20f},{-a.x,a.y,n-a.z*a.cut},{-a.x*a.front,a.y,n}}};
}
std::array<V3,32> roundedCorners(Deck row){
    auto p=corners(row);std::array<V3,32> ring;
    for(int j=0;j<8;++j){
        V3 c=p[j],a=p[(j+7)%8]-c,d=p[(j+1)%8]-c;
        float trim=.19f*std::min(len(a),len(d));
        a=norm(a)*trim;d=norm(d)*trim;
        for(int k=0;k<4;++k){float t=k/3.f;ring[4*j+k]=c+a*((1-t)*(1-t))+d*(t*t);}
    }
    return ring;
}
void deck(Builder& b,Shape shape,std::initializer_list<Deck> rings) {
    b.begin(shape); auto r=rings.begin();
    auto shell=[&](auto outline){
        auto a=outline(r[0]);
        for(size_t k=0;k<rings.size();++k){
            V3 mid{0,r[k].y,r[k].shift};
            if(!k || k+1==rings.size())for(size_t j=0;j<a.size();++j)b.cap(mid,a[j],a[(j+1)%a.size()],{0,k?1.f:-1.f,0});
            if(k+1==rings.size())break;
            auto c=outline(r[k+1]);
            for(size_t j=0;j<a.size();++j){
                auto n=(j+1)%a.size();
                b.quad(a[j],a[n],c[n],c[j],(a[j]+a[n])*.5f-mid);
            }
            a=c;
        }
    };
    if((shape>=Shape::HullA && shape<=Shape::HouseD) || shape==Shape::Carrier || shape==Shape::TandemGlass)shell(roundedCorners);
    else shell(corners);
}
struct Turn { float z,r,shade=1; };
// Revolved cutaways include an actual recessed bore, recessed wheel dishes and
// rolled intake lips. Reverse-moving profile segments face the cavity.
void turn(Builder& b,Shape shape,std::initializer_list<Turn> profile,int sides,Axis ax=Axis::Z,float square=1) {
    b.begin(shape); const Turn* r=profile.begin();
    auto p=[&](size_t j,int i){
        float a=2*Pi*i/sides,c=std::cos(a),s=std::sin(a);
        return along({r[j].r*std::copysign(std::pow(std::abs(c),square),c),r[j].r*std::copysign(std::pow(std::abs(s),square),s),r[j].z},ax);
    };
    for(size_t j=0;j+1<profile.size();++j) {
        // Duplicate only at profile breaks and the UV seam. The circular
        // highlight turns continuously; rim flanges keep their machined edge.
        uint32_t base=uint32_t(b.vertices.size());
        for(int i=0;i<=sides;++i){
            V3 a=p(j,i),c=p(j+1,i),around=p(j,i+1)-p(j,i-1),n=norm(cross(around,c-a));
            b.vertex({a,n,float(i)/sides,r[j].z*.5f+.5f,Builder::occlusion(a)*r[j].shade});
            b.vertex({c,n,float(i)/sides,r[j+1].z*.5f+.5f,Builder::occlusion(c)*r[j].shade});
        }
        for(int i=0;i<sides;++i){uint32_t a=base+2*i;
            V3 n=b.vertices[a].normal+b.vertices[a+2].normal;
            b.triangle(a,a+2,a+3,n);b.triangle(a,a+3,a+1,n);
        }
    }
    for(size_t j : {size_t(0),profile.size()-1}) for(int i=0;i<sides;++i)
        b.cap(along({0,0,r[j].z},ax),p(j,i),p(j,i+1),along({0,0,j?1.f:-1.f},ax),r[j].shade);
}
void sprocket(Builder& b) {
    turn(b,Shape::Sprocket,{{-1,.46f},{-.75f,.77f},{-.45f,.79f},{.47f,.79f},{.65f,.72f},{.49f,.51f,.72f},{.77f,.35f},{1,.27f}},20,Axis::X);
    constexpr int teeth=12,n=teeth*4;
    auto pt=[n](int j,float x,float r){float a=2*Pi*j/n;return V3{x,r*std::sin(a),r*std::cos(a)};};
    for(int j=0;j<n;++j) {
        auto radius=[](int i){return (i%4==1 || i%4==2) ? 1.f : .84f;};
        int k=(j+1)%n;float r=radius(j),s=radius(k);
        b.quad(pt(j,-.56f,r),pt(j,.56f,r),pt(k,.56f,s),pt(k,-.56f,s),pt(j,0,1));
        for(int side:{-1,1}) {
            float x=side*.56f;
            b.quad(pt(j,x,r),pt(k,x,s),pt(k,x,.72f),pt(j,x,.72f),{float(side),0,0});
        }
    }
}
void belt(Builder& b) {
    b.begin(Shape::Track);
    auto section=[&](V2 a,V2 c){
        V3 n{0,c.x-a.x,a.z-c.z};
        auto p=[](V2 v,float side,bool inner){return V3{side,v.z*(inner?.74f:1.f),v.x*(inner?.976f:1.f)};};
        b.quad(p(a,-1,false),p(a,1,false),p(c,1,false),p(c,-1,false),n);
        b.quad(p(a,-1,true),p(a,1,true),p(c,1,true),p(c,-1,true),n*(-1.f),.67f);
        for(int side:{-1,1})b.quad(p(a,float(side),false),p(c,float(side),false),p(c,float(side),true),p(a,float(side),true),{float(side),0,0});
    };
    section({-.805f,.968f},{.805f,.968f});section({.805f,-.968f},{-.805f,-.968f});
    for(int side:{-1,1}){
        auto wrap=[&](float t){return V2{side*(.805f+.171f*std::sin(t)),side*.968f*std::cos(t)};};
        for(int i=0;i<12;++i)section(wrap(i*Pi/12),wrap((i+1)*Pi/12));
    }
}

struct Station {float x,y,lead,trail,thick;};
// A tapered airfoil, not a flat extruded planform. The shoulder, sweep break,
// camber and outer panel dihedral can each vary along a real wing.
void wings(Builder& b,Shape shape,std::initializer_list<Station> stations,bool vertical=false) {
    b.begin(shape);auto st=stations.begin();int count=int(stations.size());
    // The narrow fold at 70% chord separates the control surface physically.
    // Keep the other normals continuous across the camber of the skin.
    constexpr float chord[]={0,.055f,.18f,.40f,.675f,.692f,.705f,.82f,1,.80f,.50f,.18f,.042f};
    constexpr float thick[]={0,.54f,.92f,.84f,.51f,.27f,.35f,.23f,.01f,-.28f,-.58f,-.67f,-.34f};
    constexpr int n=int(sizeof(chord)/sizeof(*chord));
    auto point=[&](int k,int j,int side){
        auto t=st[k];float y=t.y+thick[j]*t.thick,z=t.lead+(t.trail-t.lead)*chord[j];
        return vertical?V3{y,t.x*2.f-1.f,z}:V3{side*t.x,y,z};
    };
    for(int side:{-1,1}){
        if(vertical && side<0)continue;
        uint32_t base=uint32_t(b.vertices.size());
        for(int k=0;k<count;++k)for(int j=0;j<n;++j){
            V3 p=point(k,j,side),span=point(std::min(count-1,k+1),j,side)-point(std::max(0,k-1),j,side);
            V3 ring=point(k,(j+1)%n,side)-point(k,(j+n-1)%n,side);
            V3 normal=norm(cross(span,ring))*(vertical?-1.f:float(side));
            float u=vertical?chord[j]:.5f+.5f*p.x, v=vertical?1.f-st[k].x:chord[j];
            b.vertex({p,normal,u,v,Builder::occlusion(p)*(j==5?.71f:1.f)});
        }
        for(int k=0;k+1<count;++k)for(int j=0;j<n;++j){
            int h=(j+1)%n;uint32_t a=base+k*n+j,c=base+k*n+h;
            b.triangle(a,a+n,c+n,b.vertices[a].normal+b.vertices[a+n].normal+b.vertices[c+n].normal);
            b.triangle(a,c+n,c,b.vertices[a].normal+b.vertices[c+n].normal+b.vertices[c].normal);
        }
        for(int k:{0,count-1}){
            if(!vertical && !k)continue;
            V3 mid{};for(int j=0;j<n;++j)mid=mid+point(k,j,side)*(1.f/n);
            V3 normal=vertical?V3{0,k?1.f:-1.f,0}:V3{float(side),0,0};
            for(int j=0;j<n;++j)b.cap(mid,point(k,j,side),point(k,(j+1)%n,side),normal);
        }
    }
}
#include "mesh_fittings.inl"
#include "mesh_atelier.inl"

void armor(Builder& b) {
    // Long rear bustle / cut-back cheeks; arrowhead; low cast cup; faceted hybrid.
    deck(b,Shape::TurretA,{{-1,.69f,.83f,-.10f,.54f,.83f,.60f},{-.43f,1,1,0,.42f,.93f,.62f},{.12f,.99f,.98f,-.01f,.46f,.94f,.65f},{1,.75f,.72f,-.16f,.54f,.88f,.59f}});
    deck(b,Shape::TurretB,{{-1,.71f,.83f,-.10f,.39f,.82f,.76f},{-.12f,1,1,0,.25f,.86f,.81f},{.28f,.95f,.94f,-.03f,.26f,.88f,.82f},{1,.64f,.62f,-.19f,.53f,.82f,.68f}});
    loft(b,Shape::TurretC,{{-1,.70f,.71f,0},{-.75f,.90f,.87f,0},{-.32f,1,.98f,0},{.16f,.97f,1,0},{.58f,.81f,.85f,.02f},{.87f,.59f,.64f,.06f},{1,.43f,.49f,.08f}},24,.84f,Axis::Y);
    deck(b,Shape::TurretD,{{-1,.68f,.81f,-.11f,.48f,.81f,.61f},{-.30f,.91f,.94f,-.02f,.34f,.89f,.72f},{.08f,1,1,0,.32f,.85f,.72f},{.76f,.73f,.75f,-.12f,.45f,.84f,.56f},{1,.61f,.62f,-.18f,.51f,.79f,.53f}});
    deck(b,Shape::HouseA,{{-1,.79f,.85f,-.06f,.71f,.95f,.40f},{-.59f,.98f,.98f,-.01f,.70f,.96f,.46f},{.68f,1,1,0,.73f,.97f,.42f},{1,.91f,.92f,-.04f,.76f,.96f,.38f}});
    deck(b,Shape::HouseB,{{-1,.73f,.77f,-.10f,.45f,.82f,.53f},{-.43f,1,1,0,.48f,.91f,.60f},{1,.72f,.74f,-.15f,.55f,.83f,.58f}});
    loft(b,Shape::HouseC,{{-1,.73f,.78f,.05f},{-.76f,.87f,.86f,.03f},{-.39f,.98f,.95f,0},{.12f,1,.98f,.01f},{.54f,.95f,.94f,.02f},{.79f,.87f,.85f,.05f},{1,.73f,.72f,.08f}},24,.52f,Axis::Y);
    deck(b,Shape::HouseD,{{-1,.73f,.81f,0,.61f,.83f,.49f},{-.22f,1,1,0,.59f,.82f,.48f},{.46f,.93f,.87f,-.07f,.62f,.80f,.46f},{1,.72f,.72f,-.13f,.68f,.78f,.43f}});
    loft(b,Shape::Cheek,{{-1,.61f,.57f,-.18f},{-.76f,.92f,.83f,-.06f},{-.30f,1,.97f,0},{.09f,.98f,.93f,0},{.52f,.80f,.73f,-.09f},{.83f,.53f,.56f,-.22f},{1,.21f,.33f,-.34f}},16,.54f);
}

void aviation(Builder& b) {
    wings(b,Shape::WingA,{{0,0,.99f,-.90f,.92f},{.24f,0,.82f,-.79f,.67f},{.89f,.15f,-.17f,-.88f,.25f},{1,.19f,-.36f,-.93f,.12f}});
    wings(b,Shape::WingB,{{0,0,1,-1,.97f},{.18f,0,.87f,-.99f,.76f},{.96f,.08f,-.70f,-.95f,.20f},{1,.10f,-.81f,-.96f,.11f}});
    wings(b,Shape::WingC,{{0,0,1,-.83f,.97f},{.23f,.01f,.91f,-.87f,.76f},{.45f,0,.23f,-.81f,.54f},{.93f,-.12f,-.44f,-.92f,.16f},{1,-.12f,-.54f,-.95f,.10f}});
    wings(b,Shape::WingD,{{0,0,1,-.65f,.44f},{.36f,0,.55f,-.84f,.31f},{.63f,.02f,.06f,-.86f,.22f},{.67f,.08f,.12f,-.78f,.19f},{1,.81f,-.66f,-.98f,.08f}});
    wings(b,Shape::Tailplane,{{0,0,.98f,-.80f,.92f},{.34f,0,.78f,-.77f,.68f},{1,.31f,-.24f,-.98f,.17f}});
    wings(b,Shape::Droop,{{0,0,.98f,-.83f,.46f},{.26f,-.13f,.66f,-.81f,.35f},{1,-.81f,-.29f,-.98f,.11f}});
    wings(b,Shape::Canard,{{0,0,1,-.65f,.88f},{.32f,.03f,.72f,-.79f,.60f},{1,.21f,-.47f,-.95f,.18f}});
    wings(b,Shape::Fin,{{0,0,1,-.96f,1},{.34f,0,.42f,-.88f,.78f},{.87f,0,-.20f,-.95f,.33f},{1,0,-.33f,-.96f,.18f}},true);
    wings(b,Shape::Tailfin,{{0,0,.84f,-.71f,.97f},{.34f,0,.73f,-.68f,.68f},{1,0,-.04f,-.98f,.23f}},true);
}
} // namespace

void unitMeshAtlas(std::vector<MeshVertex>& outVertices,std::vector<uint32_t>& outIndices,std::vector<MeshRange>& outRanges) {
    std::vector<MeshVertex> vertices;std::vector<uint32_t> indices;std::vector<MeshRange> ranges(static_cast<size_t>(Shape::Count));
    vertices.reserve(18000); indices.reserve(36000);
    uint32_t layers;auto rig=readUnitPieces(vertices,indices,ranges,layers);
    Builder b{vertices,indices,ranges};
    b.begin(Shape::Box);
    for(int s : {-1,1}) {
        float v=float(s);
        b.quad({v,-1,-1},{v,1,-1},{v,1,1},{v,-1,1},{v,0,0});
        b.quad({-1,v,-1},{1,v,-1},{1,v,1},{-1,v,1},{0,v,0});
        b.quad({-1,-1,v},{1,-1,v},{1,1,v},{-1,1,v},{0,0,v});
    }
    deck(b,Shape::Plate,{{-1,.88f,.92f,0,.80f,.86f,.28f},{-.35f,1,1,0,.79f,.83f,.29f},{1,.86f,.89f,-.03f,.77f,.83f,.28f}});
    deck(b,Shape::Stow,{{-1,.86f,.87f,0,.85f,.85f,.20f},{-.71f,1,1,0,.86f,.86f,.18f},{.66f,1,1,0,.86f,.86f,.18f},{1,.84f,.86f,0,.81f,.81f,.22f}});
    loft(b,Shape::Pod,{{-1,.13f,.15f,0},{-.83f,.64f,.68f,0},{-.42f,.96f,.95f,0},{.27f,1,1,0},{.68f,.82f,.80f,0},{.93f,.43f,.40f,0},{1,.12f,.12f,0}},16);
    loft(b,Shape::Bubble,{{-1,.11f,.08f,-.78f},{-.79f,.67f,.54f,-.35f},{-.40f,.92f,.88f,.03f},{-.04f,1,.94f,.06f},{.38f,.88f,.73f,-.06f},{.76f,.55f,.45f,-.33f},{1,.10f,.08f,-.72f}},20,.88f);
    deck(b,Shape::TandemGlass,{{-1,.88f,.92f,-.02f,.69f,.77f,.41f},{-.63f,1,1,0,.68f,.76f,.42f},{.74f,.77f,.69f,-.17f,.69f,.76f,.39f},{1,.64f,.56f,-.19f,.71f,.78f,.38f}});
    turn(b,Shape::Mast,{{-1,.82f},{-.88f,1},{.87f,1},{1,.80f}},12);
    turn(b,Shape::Tube,{{-1,.86f},{-.86f,1},{-.63f,1},{-.57f,.78f},{.82f,.68f},{.87f,.76f},{1,.76f},{1,.50f,.52f},{.86f,.48f,.32f}},16);
    turn(b,Shape::Bell,{{-1,.67f},{-.72f,.93f},{.60f,.87f},{.85f,1},{1,.95f},{1,.72f,.58f},{.30f,.58f,.38f}},20);
    turn(b,Shape::Wheel,{{-1,.72f},{-.91f,.90f},{-.73f,.98f},{-.56f,1},{-.13f,1},{-.08f,.96f},{.08f,.96f},{.13f,1},{.59f,1},{.80f,.96f},{.93f,.87f},{1,.73f},{.84f,.66f,.65f}},24,Axis::X);
    hubFace(b);belt(b);trackRail(b);sprocket(b);
    deck(b,Shape::Fender,{{-1,.87f,.87f,0,.85f,.88f,.19f},{.24f,1,1,0,.86f,.90f,.21f},{1,.90f,.94f,-.02f,.84f,.89f,.21f}});
    armor(b); aviation(b);
    turn(b,Shape::Intake,{{-1,.68f},{-.69f,.89f},{.63f,1},{.97f,.91f},{1,.78f,.67f},{.42f,.65f,.33f}},24,Axis::Z,.59f);
    flightFittings(b);
    loft(b,Shape::Boom,{{-1,.23f,.25f,.29f},{-.52f,.49f,.49f,.17f},{.27f,.78f,.77f,.05f},{1,1,1,0}},12,.82f);
    deck(b,Shape::Windscreen,{{-1,1,.99f,-.01f,.77f,.90f,.26f},{1,.87f,.72f,-.24f,.74f,.87f,.26f}});
    deck(b,Shape::Shelter,{{-1,.87f,.91f,0,.9f,.9f,.13f},{-.74f,1,1,0,.92f,.92f,.11f},{.60f,1,1,0,.92f,.92f,.11f},{1,.77f,.91f,0,.83f,.84f,.16f}});
    turn(b,Shape::Dish,{{-1,.10f},{-.84f,.35f},{-.37f,.67f},{.26f,.88f},{.82f,1},{1,.98f},{.33f,.81f},{-.23f,.56f},{-.61f,.17f}},24);
    loft(b,Shape::Pack,{{-1,.71f,.79f,0},{-.72f,.95f,.98f,0},{.39f,1,.96f,0},{.78f,.91f,.85f,-.03f},{1,.68f,.66f,-.04f}},12,.60f,Axis::Y);
    fittings(b);garments(b);bedroll(b);
    std::unique_ptr<RosterLibrary> roster;
    if(!atlasOnlyAudition())roster=readRoster(vertices,indices,ranges,layers);
    outVertices.swap(vertices);outIndices.swap(indices);outRanges.swap(ranges);
    publishRig(std::move(rig));
    if(roster){publishRoster(std::move(roster));bakeRestingRoster(outVertices,outIndices,outRanges);}
}
} // namespace vf
