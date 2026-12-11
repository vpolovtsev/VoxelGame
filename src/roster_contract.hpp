#pragma once
#include "mesh.hpp"

namespace vf::roster_detail {
// These are full dimensions: modelVS divides by the squared half extent.
inline bool fittedSize(V3 size) noexcept {
    auto safe=[](float a){return a>=1.e-4f&&a<=64.f;};
    return safe(size.x)&&safe(size.y)&&safe(size.z);
}

// figure_pose dereferences all four center sockets and both three-link chains
// on each side. Several pieces may ride a joint (e.g. chest + rucksack), but
// must agree on its rest pivot. Reject incoherent rigs before publication.
inline bool fittedFigure(const RosterRig& rig) noexcept {
    using J=RosterJoint;
    std::array<const V3*,16> sockets{};
    for(const auto& m:rig.mounts){
        size_t index;
        if(m.joint>=J::UpperArm&&m.joint<=J::Foot){
            if(m.side!=-1&&m.side!=1)return false;
            index=4+2*(size_t(m.joint)-size_t(J::UpperArm))+(m.side>0);
        }else{
            if(m.side)return false;
            switch(m.joint){case J::Pelvis:index=0;break;case J::Spine:index=1;break;
                case J::Head:index=2;break;case J::Gear:index=3;break;default:return false;}
        }
        if(sockets[index]&&len(*sockets[index]-m.pivot)>1.e-5f)return false;
        sockets[index]=&m.pivot;
    }
    for(const auto* socket:sockets)if(!socket)return false;
    for(size_t first:{4u,10u})for(size_t side=0;side<2;++side)for(size_t joint=0;joint<2;++joint){
        size_t k=first+2*joint+side;
        if(len(*sockets[k]-*sockets[k+2])<=.0001f)return false;
    }
    return true;
}
} // namespace vf::roster_detail
