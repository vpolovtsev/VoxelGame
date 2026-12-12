// Roster extension to the FGA2 immutable geometry/paint atlas. Included inside
// mesh_import.inl's private namespace; all binary structs use little-endian
// scalar fields. The cooker uses the same DiskPiece/DiskVertex records.
constexpr size_t rosterKinds=size_t(Kind::Count),rosterFactions=size_t(Faction::Count);
constexpr size_t rosterSlots=rosterKinds*rosterFactions;
constexpr uint16_t studioSlot=0xffff;
struct RosterHeader {
    char magic[4];uint32_t edge,layers,pieces,vertices,indices,rigs,mounts,texOffset;
};
struct RosterRecord {uint32_t mounts; V3 lo,hi,mark,turret,tip,nose,wing,markNormal; float markSize;};
struct RosterPartRecord {uint16_t piece,joint;int8_t side;uint8_t parent;uint16_t reserved;V3 center,size,pivot,axis;uint16_t frame,frames;float cycle,radius;};
static_assert(sizeof(RosterHeader)==36 && sizeof(RosterRecord)==104 && sizeof(RosterPartRecord)==68);
struct RosterFile:ModelFile {
    RosterHeader header{};size_t rgbaBytes=0;
    RosterFile():ModelFile("roster.fga") {
        const auto bytes=std::streamoff(file.tellg());file.seekg(0);read(&header,sizeof(header));const auto& h=header;
        if(std::memcmp(h.magic,"FGR2",4)||h.edge!=512||!h.layers||h.layers>26||!h.pieces||h.pieces>1024||
           !h.rigs||h.rigs>=rosterSlots||h.mounts<h.rigs||h.mounts>2048||h.vertices<3||h.vertices>550000||
           h.indices<3||h.indices>1200000||h.indices%3)bad("invalid roster sizes");
        const size_t tex=sizeof(h)+rosterSlots*sizeof(uint16_t)+h.rigs*sizeof(RosterRecord)+h.mounts*sizeof(RosterPartRecord)+
            h.pieces*(sizeof(DiskPiece)+sizeof(uint32_t))+h.vertices*sizeof(DiskVertex)+h.indices*sizeof(uint16_t);
        rgbaBytes=size_t(h.edge)*h.edge*4*h.layers;
        if(h.texOffset!=tex||bytes!=std::streamoff(tex+2*rgbaBytes))bad("invalid geometry or material length");
    }
};
struct RosterLibrary {
    std::vector<RosterRig> rigs;std::array<uint16_t,rosterSlots> slots;
    struct Boot {uint32_t first;float height,length;std::unique_ptr<RosterSole> sole;};
    std::vector<Boot> boots;
};
std::atomic<const RosterLibrary*> publishedRoster{};
void publishRoster(std::unique_ptr<const RosterLibrary> next){
    static const auto immutable=std::move(next);publishedRoster.store(immutable.get(),std::memory_order_release);
}
const RosterSole* cacheRosterSole(RosterLibrary& lib,const RosterMount& m,const MeshRange& r,
                                  const std::vector<MeshVertex>& vertices,const std::vector<uint32_t>& indices){
    // Paint aliases reuse an index range. A different fitted scale changes
    // edge lengths, but the ankle socket and the livery don't.
    for(const auto& b:lib.boots)
        if(b.first==r.first&&b.height==m.size.y&&b.length==m.size.z)return b.sole.get();
    struct Sample {float y,z;};
    std::vector<Sample> points;points.reserve(r.count);
    const V3 half=m.size*.5f;
    for(size_t k=r.first;k<size_t(r.first)+r.count;++k){
        const V3 p=vertices[indices[k]].pos;
        points.push_back({p.y*half.y,p.z*half.z});
    }
    // Heel to toe, lowest first at each Z. Only increasing slopes can
    // support the pitched boot; seams and repeated triangle corners drop out.
    std::sort(points.begin(),points.end(),[](Sample a,Sample b){return a.z==b.z?a.y<b.y:a.z<b.z;});
    auto sole=std::make_unique<RosterSole>();auto& hull=sole->hull;
    for(auto p:points){
        if(!hull.empty()&&hull.back().z==p.z)continue;
        while(hull.size()>1){
            const auto& a=hull[hull.size()-2];const auto& b=hull.back();
            if((b.z-a.z)*(p.y-b.y)>(b.y-a.y)*(p.z-b.z))break;
            hull.pop_back();
        }
        hull.push_back({p.y,p.z,0});
    }
    // Unroll the leather onto the ground without moving its flat print.
    size_t flat=0;
    for(size_t j=1;j<hull.size();++j){
        const auto& a=hull[j-1];auto& b=hull[j];
        b.run=a.run+len(V2{b.y-a.y,b.z-a.z});
        if(b.y<hull[flat].y)flat=j;
    }
    sole->bottom=hull[flat].y;
    const float shift=hull[flat].z-hull[flat].run;
    for(auto& p:hull)p.run+=shift;
    lib.boots.push_back({r.first,m.size.y,m.size.z,std::move(sole)});
    return lib.boots.back().sole.get();
}
void cacheRosterSupport(RosterLibrary& lib,RosterRig& rig,const std::vector<MeshVertex>& vertices,const std::vector<uint32_t>& indices,
                        const std::vector<MeshRange>& ranges){
    bool found=false;
    auto contact=[&](float x,float z){
        if(!found){rig.supportMin=rig.supportMax=V2{x,z};found=true;return;}
        rig.supportMin={std::min(rig.supportMin.x,x),std::min(rig.supportMin.z,z)};
        rig.supportMax={std::max(rig.supportMax.x,x),std::max(rig.supportMax.z,z)};
    };
    auto wheel=[](RosterJoint j){return j==RosterJoint::Wheel||j==RosterJoint::Steer;};
    float floor=std::numeric_limits<float>::max();
    for(auto& m:rig.mounts){
        if(m.joint==RosterJoint::Foot)m.sole=cacheRosterSole(lib,m,ranges[m.mesh],vertices,indices);
        rig.tracked|=m.joint==RosterJoint::Track;
        if(wheel(m.joint))floor=std::min(floor,m.center.y-.5f*m.size.y);
    }
    for(const auto& m:rig.mounts)if(wheel(m.joint)){
        // Road wheels carry the lower run. Return rollers, raised end wheels
        // and drive sprockets are real animated pieces, not terrain probes.
        if(!rig.tracked||m.center.y-.5f*m.size.y<=floor+.1f*m.radius)contact(m.pivot.x,m.pivot.z);
    }
    if(found||!rig.tracked)return;
    // A track-only donor has no axle metadata: use its actual near-floor
    // vertices, not a fraction of an AABB that includes the rising end arcs.
    for(const auto& m:rig.mounts)if(!m.frame&&m.joint==RosterJoint::Track){
        const auto& r=ranges[m.mesh];
        for(size_t k=r.first;k<size_t(r.first)+r.count;++k){
            const V3 p=vertices[indices[k]].pos;
            if(p.y<=-.96f)contact(m.center.x,m.center.z+p.z*.5f*m.size.z);
        }
    }
}
std::unique_ptr<RosterLibrary> readRoster(std::vector<MeshVertex>& v,std::vector<uint32_t>& i,std::vector<MeshRange>& ranges,uint32_t baseLayers){
    RosterFile file;const auto& h=file.header;auto lib=std::make_unique<RosterLibrary>();
    file.read(lib->slots.data(),sizeof(lib->slots));std::array<bool,rosterSlots> usedRigs{},figureRigs{};
    for(size_t slot=0;slot<rosterSlots;++slot){
        const auto id=lib->slots[slot];
        if(slot==size_t(Kind::Tank)*rosterFactions+size_t(Faction::NATO)){
            if(id!=studioSlot)file.bad("reserved studio tank slot");
        }else{
            if(id>=h.rigs)file.bad("missing roster slot");usedRigs[id]=true;
            const size_t kind=slot/rosterFactions;figureRigs[id]|=kind==size_t(Kind::Rifle)||kind==size_t(Kind::AntiTank);
        }
    }
    auto valid=[](V3 a){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z)&&
        std::max({std::abs(a.x),std::abs(a.y),std::abs(a.z)})<=64.f;};
    auto positive=[&](V3 a){return valid(a)&&std::min({a.x,a.y,a.z})>0;};
    uint32_t mounts=0;std::vector<bool> used(h.pieces);const auto base=ranges.size();
    lib->rigs.reserve(h.rigs);
    for(uint32_t k=0;k<h.rigs;++k){
        RosterRecord rec{};file.read(&rec,sizeof(rec));
        if(!usedRigs[k]||!rec.mounts||rec.mounts>160||rec.mounts>h.mounts-mounts||!valid(rec.lo)||!valid(rec.hi)||!positive(rec.hi-rec.lo)||
           !valid(rec.mark)||!valid(rec.tip)||!valid(rec.turret)||!valid(rec.nose)||!valid(rec.wing)||
           !valid(rec.markNormal)||std::abs(dot(rec.markNormal,rec.markNormal)-1.f)>.001f||rec.markNormal.y<=0||
           !(rec.markSize>=0&&rec.markSize<=4)||(rec.markSize==0)!=figureRigs[k])file.bad("invalid rig sockets or bounds");
        mounts+=rec.mounts;auto& rig=lib->rigs.emplace_back();rig.lo=rec.lo;rig.hi=rec.hi;rig.markPoint=rec.mark;
        rig.markSize=rec.markSize;rig.turretPivot=rec.turret;rig.barrelTip=rec.tip;rig.mounts.reserve(rec.mounts);
        rig.markNormal=rec.markNormal;rig.markAcross=norm(cross(rec.markNormal,{0,0,1}));
        rig.noseCue=rec.nose;rig.wingCue=rec.wing;
        for(uint32_t p=0;p<rec.mounts;++p){
            RosterPartRecord m{};file.read(&m,sizeof(m));
            if(m.piece>=h.pieces||m.joint>=uint16_t(RosterJoint::Count)||m.side< -1||m.side>1||m.parent>1||m.reserved||!valid(m.center)||!roster_detail::fittedSize(m.size)||
               !valid(m.pivot)||!valid(m.axis)||std::abs(dot(m.axis,m.axis)-1.f)>.001f||!m.frames||m.frame>=m.frames||
               !(m.radius>=0&&m.radius<=64)||((m.joint==uint16_t(RosterJoint::Wheel)||m.joint==uint16_t(RosterJoint::Steer))!=(m.radius>0))||
               !std::isfinite(m.cycle)||(m.frames==1?m.cycle!=0:(m.joint!=uint16_t(RosterJoint::Track)||m.cycle<=0)))file.bad("invalid rig mount");
            used[m.piece]=true;
            rig.mounts.push_back({uint16_t(base+m.piece),RosterJoint(m.joint),m.center,m.size,m.pivot,m.axis,m.side,m.frame,m.frames,m.cycle,m.radius,m.parent!=0});
        }
        if(figureRigs[k]&&!roster_detail::fittedFigure(rig))file.bad("incomplete or incoherent figure sockets");
    }
    if(mounts!=h.mounts||std::find(used.begin(),used.end(),false)!=used.end())file.bad("unbound rig geometry");
    const size_t nv=v.size()+h.vertices,ni=i.size()+h.indices;v.reserve(nv);i.reserve(ni);ranges.resize(base+h.pieces);
    PieceScratch scratch;
    for(uint32_t k=0;k<h.pieces;++k){
        DiskPiece p{};uint32_t layer;file.read(&p,sizeof(p));file.read(&layer,sizeof(layer));
        if(!layer||layer>h.layers)file.bad("invalid roster material");
        if(!p.vertices){
            // Re-liveried range: no duplicate vertices or indices on disk/GPU.
            if(p.indices>=k)file.bad("invalid geometry alias");
            ranges[base+k]=ranges[base+p.indices];ranges[base+k].importTile=uint16_t(baseLayers+layer);
        }else{
            if(p.vertices>nv-v.size()||p.indices>ni-i.size())file.bad("invalid roster piece");
            readPiece(file,p,uint16_t(baseLayers+layer),v,i,ranges[base+k],scratch);
        }
        ranges[base+k].rosterPaint=true;
    }
    if(v.size()!=nv||i.size()!=ni||std::streamoff(file.file.tellg())!=h.texOffset)file.bad("incomplete roster geometry");
    for(auto& rig:lib->rigs)cacheRosterSupport(*lib,rig,v,i,ranges);
    return lib;
}
