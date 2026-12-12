#pragma once
#include "squad_state.hpp"
#include "world.hpp"
#include <unordered_map>

namespace vf {
namespace gait {
// Shoe coordinates are relative to the strike station. The fixed tick
// uses fitted dimensions even without an atlas. Presentation supplies
// the actual garment bounds and the rotation about its curved outsole.
struct Shoe {V3 pivot,center,half;float bottom;};
struct Roll {float c=1,s=0,dy=0,dz=0;};
struct Footing {
    V3 ankle,x{1,0,0},y{0,1,0},z{0,0,1};
    float level=0;
    V3 dir(V3 p)const{return x*p.x+y*p.y+z*p.z;}
};
Footing constrainedStrike(const World*,V3 station,V2 forward,const Shoe&,V3 shift,float splay,Roll);
}
enum class ContactKind : uint8_t { LeftBoot, RightBoot, Tread, Tire };
struct SurfaceMark {
    V2 pos;
    float supportY,yaw,halfWidth,halfLength,born; // +Z forward, born on the simulation clock
    float expires; // integrated exposure clock, not presentation time
    uint32_t substrate;
    ContactKind kind;
    uint8_t impression;
};
static_assert(sizeof(SurfaceMark)==40);

// Distance travelled along each actual contact line, modulo its stamp spacing.
// Kept by the vehicle controller, not by the camera or the shared ground tile.
using Wheelpaths=std::array<float,2>;
class SurfaceMarks {
    static constexpr int BinEdge=8;
    struct Bin {std::vector<SurfaceMark> marks;unsigned oldest=0;};
    std::unordered_map<uint32_t,Bin> bins;
    const World* source=nullptr;uint64_t generation=0;
    float exposure=0,nextSweep=8;
    static uint32_t key(int x,int z){return unsigned(x)|(unsigned(z)<<16);}
    static float lifetime(ContactKind kind){return kind==ContactKind::Tread?480.f:kind==ContactKind::Tire?300.f:140.f;}
    void press(World&,ContactKind,V2,float yaw,float halfWidth,float halfLength,float loadY,float born);
public:
    void step(float dt,const Atmos& air);
    void memberStep(World&,Id,Kind,int identity,const MemberPose& from,const MemberPose& to,float start,float dt);
    void vehicleStep(World&,Kind,Faction,Wheelpaths&,V2 from,V2 to,float fromYaw,float toYaw,float start,float dt);
    bool empty()const{return bins.empty();}
    float strength(const SurfaceMark& m)const{return (m.impression/255.f)*sat((m.expires-exposure)/lifetime(m.kind));}
    // Stamp centres in the requested rectangle. Caller expands its view by the
    // mark radius (< .25), clips against LIVE sight, and samples the live bed.
    template<class F> void visit(const World& w,V2 lo,V2 hi,F&& fn)const {
        if(source!=&w||generation!=w.generation||bins.empty()||hi.x<lo.x||hi.z<lo.z||hi.x<0||hi.z<0)return;
        auto emit=[&](const Bin& b){for(const auto& m:b.marks)if(m.expires>exposure&&m.pos.x>=lo.x&&m.pos.z>=lo.z&&m.pos.x<=hi.x&&m.pos.z<=hi.z&&w.substrateIntact(m.substrate,m.pos,m.yaw,m.halfWidth,m.halfLength))fn(m);};
        const int x0=std::max(0,int(lo.x/BinEdge)),x1=int(hi.x/BinEdge),z0=std::max(0,int(lo.z/BinEdge)),z1=int(hi.z/BinEdge);
        if(size_t(x1-x0+1)*size_t(z1-z0+1)>bins.size()){
            for(const auto& item:bins){int x=item.first&65535,z=item.first>>16;if(x>=x0&&x<=x1&&z>=z0&&z<=z1)emit(item.second);}
        }else for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x){auto it=bins.find(key(x,z));if(it!=bins.end())emit(it->second);}
    }
};
} // namespace vf
