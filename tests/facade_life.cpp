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
    void clear(Mat land=Mat::Grass) {w.reset(12);w.fillTerrain(std::vector<Tile>(144,{floor,land}));}
    V3 at(float x,float y,float z) const {
        float c=std::cos(yaw),s=std::sin(yaw);
        return {center.x+c*x+s*z,floor+y,center.z-s*x+c*z};
    }
    Ray in(float x,float y,float z) const {return {at(x,y,z),{-std::sin(yaw),0,-std::cos(yaw)}};}
    Ray down(float x,float y,float z) const {return {at(x,y,z),{0,-1,0}};}
    Hit view(Ray r,float distance,bool old=false) const {return w.castView(r,distance,old,{},Biome::Village,0);}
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
    Hit roof=p.view({p.at(.65f,1.63f,.32f),{0,1,0}},2);
    check(roof.material==Mat::RoofSheet && roof.point.y>p.floor+2.43f,
          "a ray from the cafe floor must enter the roof light, not hit a second closed deck");
    check(p.view(p.in(-1.29f,2.85f,2.85f),1.5f).material==Mat::Plaster &&
          !p.view(p.in(-.91f,2.85f,2.85f),1.5f).hit,
          "the cafe's projecting sign must read as a cup with a hole in the handle, not a filled signboard");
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
          "a shuttered shop must have a real gap above the repair board and a surviving pane beside it");

    p.clear();p.w.prop(Prop::Shed,p.center,p.yaw,2);
    Hit inner=p.view(p.down(.16f,4,.13f),4),knee=p.view(p.down(.66f,4,.13f),4),eave=p.view(p.down(1.16f,4,.13f),4);
    check(inner.material==Mat::RoofSheet && knee.material==Mat::RoofSheet && eave.material==Mat::RoofSheet &&
          inner.point.y>knee.point.y+.09f && knee.point.y-eave.point.y>2*(inner.point.y-knee.point.y),
          "the broad farm loft must have two different pitches, not a single gabled box");
    check(!p.w.cast(p.in(0,1.77f,2.4f),2.6f).hit && !p.w.cast(p.in(0,.73f,2.4f),2.6f).hit &&
          p.view(p.in(.54f,1.77f,2.4f),1.5f).material==Mat::Wood,
          "upper loading hatch and cart door must open into separate storeys beside the parked shutter");

    p.clear();p.w.prop(Prop::House,p.center,p.yaw,13);
    Ray side{p.at(3,1.96f,.24f),{-std::cos(p.yaw),0,std::sin(p.yaw)}};
    Hit attic=p.view(side,2.8f),pitched=p.view(p.down(.70f,4,.24f),4);
    p.clear(Mat::Sand);p.w.prop(Prop::House,p.center,p.yaw,13);
    Hit dry=p.view(p.down(.70f,4,.24f),4);
    check(attic.material==Mat::Glass && pitched.hit && dry.material==Mat::Concrete && pitched.point.y>dry.point.y+.44f,
          "the inhabited cottage has a recessed dormer; the same sandy plot instead has a low rendered roof");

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
    if(ok)out<<"Facade: glass setback "<<pane.distance-sill.distance<<", open cafe roof light underside "<<roof.point.y-p.floor
        <<", cottage / dry roof heights "<<pitched.point.y-p.floor<<" / "<<dry.point.y-p.floor
        <<"; local canvas cut, survey, hayloft, boarded sash and staged porch passed.\n";
    return ok;
}
}
