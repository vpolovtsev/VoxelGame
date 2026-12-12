#include "world.hpp"
#include <ostream>

namespace fgcheck {
namespace {
using namespace vf;
struct Parcel {
    World w;
    V2 center{6.04f,6.02f};
    float yaw=.31f;
    const float floor=2.f;
    Biome biome=Biome::Village;
    void clear(Mat land=Mat::Grass) {w.reset(12);w.fillTerrain(std::vector<Tile>(144,{floor,land}));}
    V3 at(float x,float y,float z) const {
        float c=std::cos(yaw),s=std::sin(yaw);
        return {center.x+c*x+s*z,floor+y,center.z-s*x+c*z};
    }
    Ray in(float x,float y,float z) const {return {at(x,y,z),{-std::sin(yaw),0,-std::cos(yaw)}};}
    Ray down(float x,float y,float z) const {return {at(x,y,z),{0,-1,0}};}
    Hit view(Ray r,float distance,bool old=false) const {return w.castView(r,distance,old,{},biome,0);}
    bool reads(Ray r,StreetPrint print,float aspect,bool old=false) const {
        Hit hit=view(r,2.5f,old);if(!hit.hit)return false;
        for(const ShellShape& s:w.shellShapes)if(s.streetPrint()==print && Mat(int(s.axisXMat[3]))==hit.material) {
            V3 x{s.axisXMat[0],s.axisXMat[1],s.axisXMat[2]},y{s.axisYSurvey[0],s.axisYSurvey[1],s.axisYSurvey[2]};
            V3 z{s.axisZ[0],s.axisZ[1],s.axisZ[2]},d=hit.point-V3{s.centerKind[0],s.centerKind[1],s.centerKind[2]};
            V3 forward=norm(z),right=norm(x);
            V3 eye=norm(forward+right*.62f+V3{0,.81f,0});
            Hit streetView=view({hit.point+eye*2.f,eye*(-1)},2.1f,old);
            if(streetView.material!=hit.material || len(streetView.point-hit.point)>.012f)continue;
            if(dot(hit.normal,forward)>.999f && dot(forward,r.dir)<-.999f &&
               std::abs(dot(d,forward)-len(z)*s.boxExtent().z)<.008f && std::abs(dot(d,right))<len(x) &&
               std::abs(dot(d,norm(y)))<len(y) && std::abs(len(x)/len(y)-aspect)<.001f)return true;
        }
        return false;
    }
};
}

bool facadeLife(std::ostream& out) {
    using namespace vf;
    bool ok=true;
    auto check=[&](bool result,const char* label) {if(!result){out<<"Facade: "<<label<<'\n';ok=false;}};
    Parcel p;p.clear();p.w.prop(Prop::Shop,p.center,p.yaw,2);p.w.freezeSurvey();
    Hit pane=p.view(p.in(-1.43f,.90f,3),2),sill=p.view(p.in(-1.43f,.19f,3),2);
    check(pane.material==Mat::Glass && sill.hit && pane.distance>sill.distance+.17f &&
          !p.w.cast(p.in(0,.85f,3),3.1f).hit,"display glass must sit back from the sill, beside an open doorway");
    check(p.reads(p.in(.54f,2.13f,3),StreetPrint::Coffee,3.f) &&
          p.view(p.in(-1.48f,1.19f,3),2).material==Mat::Steel,
          "the cafe fascia must face the street above the blind, with a transom in the display, not the doorway");
    Hit roof=p.view({p.at(.65f,1.63f,.32f),{0,1,0}},2);
    check(roof.material==Mat::RoofSheet && roof.point.y>p.floor+2.43f,
          "a ray from the cafe floor must enter the roof light, not hit a second closed deck");
    // Along the kerb rather than straight at the wall: the thin blade has
    // two finished faces, but the gap between the cleats has no backing.
    V3 across{std::cos(p.yaw),0,-std::sin(p.yaw)};
    auto alongKerb=[&](float side,float y,float z){
        return Ray{p.at(-1.84f+side,y,z),across*(-side)};
    };
    Ray nearBlade=alongKerb(1,2.04f,2.30f),farBlade=alongKerb(-1,2.04f,2.30f);
    Ray cleat=alongKerb(1,2.143f,1.93f),gapAtWall=alongKerb(1,2.04f,1.93f);
    Hit nearFace=p.view(nearBlade,1.3f),farFace=p.view(farBlade,1.3f);
    check(nearFace.material==Mat::MarkGreen && farFace.material==nearFace.material &&
          dot(nearFace.normal,farFace.normal)<-.99f && len(nearFace.point-farFace.point)<.10f &&
          p.view(cleat,1.3f).material==Mat::Steel && !p.view(gapAtWall,1.3f).hit &&
          p.view(p.in(-1.84f,2.04f,1.92f),.26f).material==Mat::Steel,
          "the two kerb approaches must see a thin blade, a bolted plate and daylight between its cleats");
    if(nearFace.material==Mat::MarkGreen){
        int cx=int(nearFace.cellCenter.x*BrickEdge),cy=int(nearFace.cellCenter.y*BrickEdge),cz=int(nearFace.cellCenter.z*BrickEdge);
        for(int z=cz-4;z<=cz+4;++z)for(int x=cx-4;x<=cx+4;++x)for(int y=cy-2;y<=cy+2;++y)
            if(p.w.get(x,y,z)==Mat::MarkGreen)p.w.set(x,y,z,Mat::Air);
        Hit surveyBlade=p.view(farBlade,1.3f,true);
        check(!p.view(nearBlade,1.3f).hit && !p.view(farBlade,1.3f).hit &&
              surveyBlade.material==Mat::MarkGreen && std::abs(surveyBlade.distance-farFace.distance)<.008f &&
              p.view(cleat,1.3f).material==Mat::Steel && p.reads(p.in(.54f,2.13f,3),StreetPrint::Coffee,3.f),
              "removing the shop blade must clear both faces without removing the cleats, larger fascia or survey");
    }
    Ray blind=p.down(0,4,2.20f);Hit fabric=p.view(blind,5);
    check(fabric.material==Mat::Fabric,"the cantilevered blind must have its own removable canvas");
    if(fabric.material==Mat::Fabric) {
        int cx=int(fabric.cellCenter.x*BrickEdge),cy=int(fabric.cellCenter.y*BrickEdge),cz=int(fabric.cellCenter.z*BrickEdge);
        for(int z=cz-2;z<=cz+2;++z)for(int x=cx-2;x<=cx+2;++x)for(int y=cy-3;y<=cy+3;++y)
            if(p.w.get(x,y,z)==Mat::Fabric)p.w.set(x,y,z,Mat::Air);
        Hit cut=p.view(blind,5),survey=p.view(blind,5,true),next=p.view(p.down(1.03f,4,2.20f),5);
        check(cut.hit && cut.point.y<p.floor+.15f && survey.material==Mat::Fabric &&
              std::abs(fabric.distance-survey.distance)<.006f && next.material==Mat::Fabric,
              "cutting a canvas panel must reveal ground locally without altering the adjacent span or the survey");
    }
    p.clear();p.w.prop(Prop::Shop,p.center,p.yaw,4);
    auto gap=p.view(p.in(.97f,1.09f,3),2.35f),remaining=p.view(p.in(1.36f,1.09f,3),2),board=p.view(p.in(.97f,.77f,3),2);
    if(gap.hit || remaining.material!=Mat::Glass || board.material!=Mat::Wood)
        out<<"  gap / glass / board materials "<<int(gap.material)<<" / "<<int(remaining.material)<<" / "<<int(board.material)<<'\n';
    check(!gap.hit && remaining.material==Mat::Glass && board.material==Mat::Wood,
          "a repair shop must have a real gap above the repair board and a surviving pane beside it");
    check(p.reads(p.in(1.10f,1.95f,3),StreetPrint::Cycles,1.5f) &&
          !p.w.cast(p.in(0,.86f,3),3.1f).hit,
          "the cycle tenant's sign must fit above its repaired bay without obstructing its recessed entrance");

    // Align the actual front pier just past a cell centre. In this phase
    // there is NO second row outside the parapet to carry the printed face.
    for(bool cafe:{false,true}){
        Parcel city;city.yaw=0;city.biome=Biome::City;
        const unsigned seed=cafe?2u:4u;
        auto build=[&]{city.clear();city.w.prop(Prop::Shop,city.center,city.yaw,seed);};
        build();Hit pier=city.view(city.in(-1.84f,.82f,3),2);
        check(pier.hit,"missing street-corner pier for the aligned shop");
        if(!pier.hit)continue;
        city.center.z+=(std::floor(pier.point.z*BrickEdge)+.5f)*Pitch+.001f-pier.point.z;
        build();city.w.freezeSurvey();
        StreetPrint edition=cafe?StreetPrint::Coffee:StreetPrint::Cycles;
        float aspect=cafe?3.f:1.5f,u=cafe?.54f:1.10f;
        Ray center=city.in(u,2.11f,3),beside=city.in(u+.34f,2.11f,3);
        check(city.reads(center,edition,aspect) && city.reads(center,edition,aspect,true),
              "the roof course overpainted the street print before the opening survey");
        Hit before=city.view(center,2);
        if(before.material!=Mat::Wood)continue;
        int x=int(before.cellCenter.x*BrickEdge),y=int(before.cellCenter.y*BrickEdge),z=int(before.cellCenter.z*BrickEdge);
        for(int j=y-1;j<=y+1;++j)for(int k=z-1;k<=z+1;++k)for(int i=x-1;i<=x+1;++i)
            if(city.w.get(i,j,k)==Mat::Wood)city.w.set(i,j,k,Mat::Air);
        Hit cut=city.view(center,2);
        check((!cut.hit || cut.distance>before.distance+.02f) &&
              city.reads(beside,edition,aspect) && city.reads(center,edition,aspect,true),
              "a local cut through the aligned fascia must spare the adjacent print and its surveyed face");
    }

    p.clear();p.yaw=-.83f;p.w.prop(Prop::Apartment,p.center,p.yaw,913);
    auto pipe=p.view(p.in(2.26f,.61f,3.5f),1.6f),socket=p.view(p.in(2.26f,.867f,3.5f),1.6f);
    auto light=p.view(p.in(1.22f,.82f,3.5f),1.6f),ledge=p.view(p.in(1.22f,.33f,3.5f),1.6f);
    check(pipe.material==Mat::Steel && socket.material==Mat::Steel && socket.distance+.025f<pipe.distance &&
          light.material==Mat::Glass && ledge.material==Mat::Concrete && ledge.distance+.2f<light.distance &&
          !p.w.cast(p.in(0,.86f,3.5f),2.4f).hit,
          "street pier must carry the jointed leader beside a separately silled sash and an open apartment entry");
    constexpr float unitBase=4*1.36f+.17f;
    auto fin=p.view(p.in(-.94f,unitBase+.225f,-.45f),1),coil=p.view(p.in(-.94f,unitBase+.329f,-.45f),1);
    check(fin.material==Mat::Steel && coil.material==Mat::Char && fin.distance+.05f<coil.distance,
          "the roof condenser must have spaced projecting louvers over a recessed coil");
    p.yaw=.31f;

    p.clear();p.w.prop(Prop::Shed,p.center,p.yaw,2);
    Hit inner=p.view(p.down(.16f,4,.13f),4),knee=p.view(p.down(.66f,4,.13f),4),eave=p.view(p.down(1.16f,4,.13f),4);
    check(inner.material==Mat::RoofSheet && knee.material==Mat::RoofSheet && eave.material==Mat::RoofSheet &&
          inner.point.y>knee.point.y+.09f && knee.point.y-eave.point.y>2*(inner.point.y-knee.point.y),
          "the broad farm loft must have two different pitches, not a single gabled box");
    check(!p.w.cast(p.in(0,1.77f,2.4f),2.6f).hit && !p.w.cast(p.in(0,.73f,2.4f),2.6f).hit &&
          p.view(p.in(.54f,1.77f,2.4f),1.5f).material==Mat::Wood,
          "upper loading hatch and cart door must open into separate storeys beside the parked shutter");
    Hit jack=p.view({p.at(.046f,1.77f,-.73f),{0,1,0}},1.5f);
    check(jack.material==Mat::RoofSheet && jack.point.y>p.floor+2.76f &&
          !p.w.cast(p.in(0,2.646f,2),3.6f).hit,
          "the hayloft ridge vent needs a clear throat to the high cover and daylight through its ends");

    p.clear();p.w.prop(Prop::House,p.center,p.yaw,13);
    Ray side{p.at(3,1.96f,.24f),{-std::cos(p.yaw),0,std::sin(p.yaw)}};
    Hit attic=p.view(side,2.8f),pitched=p.view(p.down(.70f,4,.24f),4);
    p.clear(Mat::Sand);p.w.prop(Prop::House,p.center,p.yaw,13);
    Hit dry=p.view(p.down(.70f,4,.24f),4);
    check(attic.material==Mat::Glass && pitched.hit && dry.material==Mat::Concrete && pitched.point.y>dry.point.y+.44f,
          "the inhabited cottage has a recessed dormer; the same sandy plot instead has a low rendered roof");

    // The sloped light in the clipped hip is not glass laid over intact tin.
    // Remove its middle on a skew parcel and look out from the room below.
    p.clear();p.w.prop(Prop::House,p.center,p.yaw,721);p.w.freezeSurvey();
    Ray sky{p.at(.76f,2.69f,.03f),{0,1,0}},beside{p.at(.20f,2.69f,.03f),{0,1,0}};
    Hit skylight=p.view(sky,1.8f),surround=p.view(beside,1.8f);
    check(skylight.material==Mat::Glass && skylight.normal.y<-.75f && surround.material==Mat::RoofSheet,
          "the pitched cottage light must face the attic, framed by a separate opaque slope");
    if(skylight.material==Mat::Glass) {
        int cx=int(skylight.cellCenter.x*BrickEdge),cy=int(skylight.cellCenter.y*BrickEdge),cz=int(skylight.cellCenter.z*BrickEdge);
        for(int z=cz-2;z<=cz+2;++z)for(int x=cx-2;x<=cx+2;++x)for(int y=cy-3;y<=cy+3;++y)
            if(p.w.get(x,y,z)==Mat::Glass)p.w.set(x,y,z,Mat::Air);
        Hit old=p.view(sky,1.8f,true);
        check(!p.view(sky,1.8f).hit && !p.w.cast(sky,1.8f).hit &&
              old.material==Mat::Glass && std::abs(old.distance-skylight.distance)<.006f &&
              p.view(beside,1.8f).material==Mat::RoofSheet,
              "removing a roof light must open the actual slope and spare the roof alongside and in survey");
    }

    p.clear();p.w.freezeSurvey();Stamp s=p.w.stamp(Build::Barracks,p.center,p.yaw,0,false);
    Ray bench=p.down(-1.02f,.84f,1.09f);
    p.w.buildTo(s,.22f);Hit pour=p.view(bench,1.2f);p.w.buildTo(s,.52f);Hit seat=p.view(bench,1.2f);
    check(pour.hit && pour.point.y<p.floor+.17f && seat.material==Mat::Wood && p.w.belongs(s,seat.cellCenter),
          "the inset porch seat must arrive as owned fabric after the first pours");
    if(seat.material==Mat::Wood){
        int x=int(seat.cellCenter.x*BrickEdge),y=int(seat.cellCenter.y*BrickEdge),z=int(seat.cellCenter.z*BrickEdge);
        p.w.set(x,y,z,Mat::Air);p.w.buildTo(s,1);
        check(p.w.get(x,y,z)==Mat::Air && !p.w.belongs(s,seat.cellCenter) && p.w.integrity(s)<1,
              "the final fabric lift must not put an earlier damaged seat back");
    }
    check(!p.w.cast(p.in(0,.83f,2.8f),3.25f).hit && p.view(p.down(0,4,0),5).material==Mat::Fabric &&
          p.view(p.down(0,4,0),5,true).material==Mat::Grass,
          "the finished porch must open into the barracks without publishing the canopy to the survey");
    p.clear();s=p.w.stamp(Build::MotorPool,p.center,p.yaw,1,false);
    Ray shutter=p.in(-.78f,1.54f,3),header=p.in(-.78f,1.78f,3);
    p.w.buildTo(s,.83f);bool empty=!p.view(shutter,2.1f).hit;
    p.w.buildTo(s,1);Hit roll=p.view(shutter,2.1f),lintel=p.view(header,2.1f);
    check(empty && roll.material==Mat::Steel && p.w.belongs(s,roll.cellCenter) && lintel.material==Mat::Steel &&
          roll.distance>lintel.distance+.21f && !p.w.cast(p.in(-.78f,.85f,3),3.2f).hit,
          "the motor pool's shutter must be inset under its header on the last lift, leaving the bay open below");
    // On this grid phase a single editable row carries each of the narrow
    // edges. Probe the finished faces between cell centres before any edits.
    p.center={6,6};p.yaw=0;p.clear();
    s=p.w.stamp(Build::MotorPool,p.center,0,1,false);p.w.buildTo(s,1);
    Hit glassEdge=p.view({p.at(-.5625f,2,-.66f),{0,1,0}},1);
    check(glassEdge.material==Mat::Glass && glassEdge.normal.y<-.9f && p.w.belongs(s,glassEdge.cellCenter),
          "the workshop pane must reach the inside of its raised rear return");
    p.clear();s=p.w.stamp(Build::Barracks,p.center,0,0);
    Hit beam=p.view({p.at(.0625f,.80f,1.3125f),{0,1,0}},1);
    Hit rear=p.view({p.at(.0625f,1.25f,-2),{0,0,1}},1);
    check(beam.material==Mat::Wood && p.w.belongs(s,beam.cellCenter) && rear.material==Mat::Wood,
          "the slack canvas must leave the porch beam and rear timber head intact");
    p.clear();p.w.prop(Prop::Shop,p.center,0,2);
    Hit lip=p.view(p.down(0,4,.80f),2);
    check(lip.material==Mat::RoofSheet && lip.normal.y>.9f,
          "the cafe lantern sheet must cover its fascia out to the eave");
    p.clear();p.w.prop(Prop::Apartment,p.center,0,913);
    bool joined=true;
    for(float u:{-1.60f,-1.54f,-1.48f,-1.42f,-1.36f})
        joined&=p.view(p.in(u,1.36f+.359f,3.5f),.65f).hit;
    check(joined,"the balcony windbreaks must meet the centre post on both sides");
    if(ok)out<<"Facade: glass setback "<<pane.distance-sill.distance<<", open cafe roof light underside "<<roof.point.y-p.floor
        <<", cottage / dry roof heights "<<pitched.point.y-p.floor<<" / "<<dry.point.y-p.floor
        <<"; local canvas cut, survey, hayloft, boarded sash and staged porch passed.\n";
    return ok;
}
}
