#pragma once
#include "../src/game.hpp"
#include <utility>

namespace fgcheck {
// Restore a saved exercise without generating a theater. Ordinary north/south
// deployment still creates the same IDs, controllers, facing and producer jobs.
// Its opening pads are separate from the saved posts, walls and firing lanes.
template<class Survey>
void deployClayEncounter(vf::Game& g,const vf::Config& cfg,vf::MapInfo map,int edge,Survey survey){
    using namespace vf;
    auto& w=g.world;w.reset(edge);w.fillTerrain(std::vector<Tile>(size_t(edge)*edge,{2,Mat::Clay}));
    survey(w);
    std::vector<V2> slots;slots.reserve(map.starts.size());
    for(int team=0;team<2;++team)for(int i=0;i<cfg.side;++i){
        float x=edge*(i+.5f)/cfg.side;
        slots.push_back(team?V2{edge-x,16}:V2{x,edge-16.f});
    }
    slots.swap(map.starts);g.deploy(cfg,std::move(map));g.map.starts=std::move(slots);
    // Each exercise reinstates its own facility stamps (or has no facilities).
    // Restore just the opening footprints from an untouched clay column. Ruin
    // would scatter rubble; retiring alone would leave walls and footings.
    for(const auto& b:g.buildings){const auto& s=b.stamp;
        for(int y=s.y0;y<s.y1;++y){const Mat bed=w.get(0,y,0);
            for(int z=s.z0;z<s.z1;++z)for(int x=s.x0;x<s.x1;++x)w.set(x,y,z,bed);
        }
        for(int z=s.z0;z<s.z1;++z)for(int x=s.x0;x<s.x1;++x)w.setColumnFrame(x,z,0);
    }
}
inline void deployClayEncounter(vf::Game& g,const vf::Config& cfg,vf::MapInfo map){
    deployClayEncounter(g,cfg,std::move(map),160,[](vf::World& w){w.freezeSurvey();});
}
} // namespace fgcheck
