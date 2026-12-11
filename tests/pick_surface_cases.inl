// Included inside namespace vf by world_cases.cpp. Rasterize independent reference
// solids; cast() still sees that edit lattice, whereas castView() sees its shell.
void checkSurfacePicks(std::ostream& out,bool& ok) {
    auto require=[&](bool condition,const char* message) {
        if(!condition){out<<"Surface pick: "<<message<<'\n';ok=false;}
    };
    auto registerShape=[](World& w,int kind,Mat m,V3 c,V3 x,V3 y,V3 z,bool survey=true) {
        w.addShellShape({{c.x,c.y,c.z,float(kind)},{x.x,x.y,x.z,float(m)},
                         {y.x,y.y,y.z,survey?1.f:0.f},{z.x,z.y,z.z,0}});
    };
    auto raster=[](World& w,Mat m,auto inside) {
        for(int y=8;y<27;++y)for(int z=7;z<41;++z)for(int x=7;x<41;++x)
            if(inside(V3{(x+.5f)*Pitch,(y+.5f)*Pitch,(z+.5f)*Pitch}))w.set(x,y,z,m);
    };
    auto view=[](const World& w,Ray ray,float distance,bool survey=false) {
        return w.castView(ray,distance,survey,{},Biome::Village,0);
    };
    {
        World w;w.reset(6);
        const V3 c{3,2,3},along=norm(V3{1,0,1}),face=norm(V3{-1,0,1});
        raster(w,Mat::Brick,[&](V3 p){V3 d=p-c;return std::abs(dot(d,along))<1.4f &&
            std::abs(dot(d,face))<.22f && std::abs(d.y)<.48f;});
        registerShape(w,0,Mat::Brick,c,along*1.4f,{0,.48f,0},face*.22f);
        // Parallel to (and outside) the oblique plane, inside its axial steps.
        Ray skim{c-along+face*.235f,along};
        require(w.cast(skim,1.7f).hit&&!view(w,skim,1.7f).hit,
                "a ray along the air side of a diagonal wall cannot select its voxel corners");
        V3 target=c-along*.31f+face*.22f,dir=norm(along-face*.13f);
        Hit h=view(w,{target-dir*.8f,dir*7.f},1.3f);
        require(h.material==Mat::Brick && std::abs(h.distance-.8f)<.001f && dot(h.normal,face)>.999f &&
                w.get(int(h.cellCenter.x*8),int(h.cellCenter.y*8),int(h.cellCenter.z*8))==Mat::Brick,
                "an oblique grazing pick lands on the authored plane and returns its retained support cell");
        // This short segment crosses the real wall while staying entirely in
        // one empty collision cell; an algorithm seeded only by cast() misses.
        V3 exposed{2.72f,2.05f,2.72f+.22f*std::sqrt(2.f)};
        Ray shortRay{exposed+face*.008f,face*(-1)};
        Hit silhouette=view(w,shortRay,.016f);
        require(!w.cast(shortRay,.016f).hit&&silhouette.material==Mat::Brick&&
                len(silhouette.point-exposed)<.001f,"an authored silhouette can be selected outside its stair-stepped collision hull");
    }
    {
        World w;w.reset(6);
        auto panel=[&](float c,float half,Mat m,bool survey){
            raster(w,m,[=](V3 p){return std::abs(p.x-c)<half && std::abs(p.y-2)<.5f && std::abs(p.z-2)<.75f;});
            registerShape(w,0,m,{c,2,2},{half,0,0},{0,.5f,0},{0,0,.75f},survey);
        };
        panel(2.13f,.14f,Mat::Plaster,true);panel(3.21f,.17f,Mat::Steel,true);w.freezeSurvey();
        // Just one column wide. The neighbors still have the right paint; they
        // must not take over selection when the nearest original cell is gone.
        for(int y=12;y<20;++y)for(int x=15;x<=18;++x)w.set(x,y,16,Mat::Air);
        Ray slit{{1,2.0625f,16.5f*Pitch},{1,0,0}};
        Hit open=view(w,slit,3),old=view(w,slit,3,true);
        require(open.material==Mat::Steel && std::abs(open.point.x-3.04f)<.001f &&
                old.material==Mat::Plaster && std::abs(old.point.x-1.99f)<.001f,
                "erasing a fine column reveals the steel behind the wall only in the live view");
        // Same support and material in BOTH snapshots. Loading a live frame
        // with survey voxels would still leak its new, closer sub-voxel lip.
        registerShape(w,0,Mat::Plaster,{2.10f,2,2},{.15f,0,0},{0,.5f,0},{0,0,.75f},false);
        Ray lip{{1,2.0625f,18.5f*Pitch},{1,0,0}};
        Hit newLip=view(w,lip,3),oldLip=view(w,lip,3,true);
        require(newLip.material==Mat::Plaster&&std::abs(newLip.point.x-1.95f)<.001f&&
                oldLip.material==Mat::Plaster&&std::abs(oldLip.point.x-1.99f)<.001f,
                "a later shell cannot use matching predeployment voxels to impersonate survey geometry");
        panel(1.54f,.16f,Mat::Brick,false);
        require(view(w,slit,3).material==Mat::Brick && view(w,slit,3,true).material==Mat::Plaster,
                "a post-deployment panel in front of the survey is selectable only by a live ray");
    }
    {
        // Left 3x3 sector visible, right sector hidden. The panel's lip hangs
        // just into the visible sector, but its only sampled controls are hidden.
        World w;w.reset(6);constexpr uint16_t eye=4;
        const std::array<uint16_t,4> mask{eye,0,eye,0};
        raster(w,Mat::Plaster,[](V3 p){return p.x>2.98f&&p.x<3.11f&&p.y>1.5f&&p.y<2.46f&&std::abs(p.z-2)<.61f;});
        registerShape(w,0,Mat::Plaster,{3.045f,1.98f,2},{.065f,0,0},{0,.48f,0},{0,0,.61f});w.freezeSurvey();
        registerShape(w,0,Mat::Plaster,{3.045f,1.995f,2},{.065f,0,0},{0,.495f,0},{0,0,.61f},false);
        for(int y=12;y<20;++y)for(int z=11;z<21;++z)w.set(24,y,z,Mat::Air);
        Ray lip{{2.99f,3,2},{0,-1,0}};
        Hit hidden=w.castView(lip,2,false,{},Biome::Village,0,mask.data(),eye);
        require(!view(w,lip,2).hit&&hidden.material==Mat::Plaster&&std::abs(hidden.point.y-2.46f)<.001f&&
                hidden.cellCenter.x==24.5f*Pitch,
                "a visible lip uses its hidden survey supports, without letting a later frame borrow them");
    }
    {
        World w;w.reset(6);w.fillTerrain(std::vector<Tile>(36,{2.03125f,Mat::Grass}));w.freezeSurvey();
        for(int z=0;z<48;++z)w.set(24,15,z,Mat::Air);
        Ray ray{{2.99f,3,2},{0,-1,0}};const std::array<uint16_t,4> mask{1,0,1,0};
        Hit known=w.castView(ray,2,false,{},Biome::Village,0,mask.data(),1),all=view(w,ray,2);
        require(known.material==Mat::Grass&&std::abs(known.point.y-2.03125f)<.0015f&&
                all.material==Mat::Grass&&all.point.y<1.99f,
                "hidden excavations cannot lower the bilinear terrain cap picked on the visible side of the boundary");
    }
    {
        World w;w.reset(5);
        auto plaster=[](V3 p){return p.x>1.945f&&p.x<2.545f&&std::abs(p.y-2)<.5f&&std::abs(p.z-2)<.5f;};
        raster(w,Mat::Plaster,plaster);
        registerShape(w,0,Mat::Plaster,{2.245f,2,2},{.30f,0,0},{0,.5f,0},{0,0,.5f});
        // Restore identical lattice materials without authoring another hull.
        // They are loose matter now: the original plane neither wins the ray
        // nor suppresses the new occupancy surface as if it were still owned.
        auto fillBand=[&](int z0,int z1){
            for(int y=12;y<20;++y)for(int z=z0;z<z1;++z)for(int x=16;x<20;++x){
                w.set(x,y,z,Mat::Air);w.set(x,y,z,Mat::Plaster);
            }
        };
        fillBand(16,20);w.freezeSurvey();fillBand(12,16);
        Ray refill{{1.25f,2,13.5f*Pitch},{1,0,0}};Hit fresh=view(w,refill,2),survey=view(w,refill,2,true);
        float loose=(15+std::sqrt(2.f*.385f))*Pitch;
        require(fresh.material==Mat::Plaster&&std::abs(fresh.point.x-loose)<.003f&&fresh.cellCenter.x==16.5f*Pitch&&
                survey.material==Mat::Plaster&&std::abs(survey.point.x-1.945f)<.001f,
                "same-material loose refill has its own pick surface and cannot resurrect the old authored face");
        refill.origin.z=18.5f*Pitch;Hit recorded=view(w,refill,2,true);
        require(recorded.material==Mat::Plaster&&std::abs(recorded.point.x-loose)<.003f,
                "a pre-survey refill stays loose in the recorded scene instead of restoring an older authored frame");
    }
    {
        World w;w.reset(5);
        raster(w,Mat::Wood,[](V3 p){return p.x>=2&&p.x<3&&p.y>=1.5f&&p.y<2.5f&&p.z>=1.5f&&p.z<2.5f;});
        registerShape(w,0,Mat::Wood,{2.5f,2,2},{.5f,0,0},{0,.5f,0},{0,0,.5f});
        for(int y=12;y<20;++y)for(int z=12;z<20;++z)for(int x=16;x<20;++x)w.set(x,y,z,Mat::Air);
        Ray breach{{1.5f,2,2},{1,0,0}};Hit h=view(w,breach,2);
        // For a planar half-space the first retained row contributes f²/2.
        float cut=(19+std::sqrt(2.f*.385f))*Pitch;
        require(w.cast(breach,2).point.x==2.5f&&h.material==Mat::Wood&&std::abs(h.point.x-cut)<.003f&&
                h.normal.x<-.999f&&h.cellCenter.x==20.5f*Pitch,
                "removing the original face exposes a continuous cut inside the frame with the surviving wood as source");
    }
    {
        World w;w.reset(6);const V3 c{2.8f,2.1f,3.07f},r{.91f,.61f,.74f};
        raster(w,Mat::Rock,[=](V3 p){p=p-c;return p.x*p.x/(r.x*r.x)+p.y*p.y/(r.y*r.y)+p.z*p.z/(r.z*r.z)<1;});
        registerShape(w,1,Mat::Rock,c,{r.x,0,0},{0,r.y,0},{0,0,r.z});
        const V3 parameter=norm(V3{.62f,.73f,-.28f});
        V3 point=c+V3{r.x*parameter.x,r.y*parameter.y,r.z*parameter.z};
        V3 normal=norm(V3{parameter.x/r.x,parameter.y/r.y,parameter.z/r.z});
        Hit h=view(w,{point+normal*.8f,normal*(-4.f)},1.2f);
        require(h.material==Mat::Rock && len(h.point-point)<.001f && dot(h.normal,normal)>.999f,
                "curved rock selection uses ellipsoid depth and its anisotropic normal");
    }
    {
        World w;w.reset(6);const V3 c{3,2,3},half{.72f,.4f,.56f};
        raster(w,Mat::TileRoof,[&](V3 p){p=p-c;return std::abs(p.x)<half.x&&std::abs(p.y)<half.y&&
            std::abs(p.z)<half.z&&p.x/half.x+p.z/half.z<=0;});
        registerShape(w,3,Mat::TileRoof,c,{half.x,0,0},{0,half.y,0},{0,0,half.z});
        V3 n=norm(V3{1/half.x,0,1/half.z});Hit h=view(w,{c+n*.8f,n*(-1)},2);
        require(h.material==Mat::TileRoof&&len(h.point-c)<.001f&&dot(h.normal,n)>.999f,
                "the slanting face clips a triangular roof panel before the enclosing box");
    }
    {
        World w;w.reset(6);const V3 c{3,2,3},end{.61f,.28f,-.19f};const float radius=.23f;
        raster(w,Mat::Steel,[&](V3 p){V3 d=p-c;float f=std::clamp(dot(d,end)/dot(end,end),-1.f,1.f);
            return dot(d-end*f,d-end*f)<radius*radius;});
        registerShape(w,2,Mat::Steel,c,{radius,0,0},end,{});
        V3 n=norm(end),tip=c+end+n*radius;Hit h=view(w,{tip+n*.5f,n*(-1)},1);
        require(h.material==Mat::Steel&&len(h.point-tip)<.001f&&dot(h.normal,n)>.999f,
                "looking along a sloping capsule selects its spherical end rather than a flat cap");
    }
    {
        World w;w.reset(4);w.fillTerrain(std::vector<Tile>(16,{2.f,Mat::Sand}));
        for(int z=6;z<=11;++z)for(int x=8;x<=10;++x)
            w.terrainColumn(x,z,x==8?2.020f:x==9?2.060f:1.959f,Mat::Sand);
        w.freezeSurvey();
        // At minimum gameplay tilt, this short camera segment skims a
        // rounded ridge. Both endpoints are above the surface and every
        // point stays clear of the uppermost solid course at Y=2.
        Ray ray{{8.5f*Pitch,2.12f,8.5f*Pitch},{1,-.52f,0}};
        float extent=.175f*len(ray.dir);Hit lip=view(w,ray,extent);
        require(!w.cast(ray,extent).hit&&lip.material==Mat::Sand&&lip.distance>0&&lip.distance<extent&&
                std::abs(lip.point.y-w.terrainSupport(xz(lip.point)))<.0001f&&lip.normal.y>.8f,
                "a grazing cursor segment must select the first sub-voxel lip without a voxel hit");
        // A wall, not a single lattice corner whose rounded presentation
        // silhouette can legitimately miss this ray.
        auto wall=[&](Mat m){for(int x=9;x<=11;++x)for(int z=7;z<=10;++z)for(int y=16;y<=18;++y)w.set(x,y,z,m);};
        wall(Mat::Steel);Hit front=view(w,ray,extent);
        require(front.material==Mat::Steel&&front.distance<lip.distance,"a foreground wall must beat the nearby smooth terrain cap");
        wall(Mat::Air);
        w.pressContact({9.5f*Pitch,8.5f*Pitch},0,.18f,.25f,true);
        uint16_t mask[4]{};auto hidden=w.castView(ray,extent,false,{},Biome::Village,0,mask,1);
        require(!view(w,ray,extent).hit&&hidden.material==Mat::Sand&&std::abs(hidden.distance-lip.distance)<.0001f,
                "pressing a visible ridge must not move its hidden surveyed silhouette");
        for(int x=0;x<=12;++x)w.set(x,13,8,Mat::Air);
        auto cave=view(w,{{9.5f*Pitch,13.5f*Pitch,8.5f*Pitch},{0,1,0}},.6f);
        require(cave.hit&&cave.normal.y<-.5f&&cave.point.y<1.9f,"an upward pick in a cave must hit the surviving underside, not its distant top");
    }
    {
        World w;w.reset(4);w.fillTerrain(std::vector<Tile>(16,{2.03125f,Mat::Grass}));
        Hit h=view(w,{{2,3,2},{0,-1,0}},2);
        require(h.material==Mat::Grass && std::abs(h.point.y-2.03125f)<.0015f && h.cellCenter.y<2,
                "gentle terrain selection uses its fractional visible cap, not the quantized collision plane");
    }
}
