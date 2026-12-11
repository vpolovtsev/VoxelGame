// FGA1 is the 19-piece base atlas; FGA2 adds the optional studio assembly.
// Bounded geometry records precede contiguous paint and linear detail arrays.
// No GLB/image codec, interchange scene graph, or per-frame file access ships.
namespace vf {
namespace {
using art::Shape;
struct PieceKey { const char* name; Shape shape; };
constexpr PieceKey keys[]={
    {"HullA",Shape::HullA},{"HullB",Shape::HullB},{"HullC",Shape::HullC},{"HullD",Shape::HullD},
    {"JetA",Shape::JetA},{"JetB",Shape::JetB},{"JetC",Shape::JetC},{"JetD",Shape::JetD},
    {"HeliA",Shape::HeliA},{"HeliB",Shape::HeliB},{"HeliC",Shape::HeliC},{"HeliD",Shape::HeliD},
    {"Carrier",Shape::Carrier},{"Cab",Shape::Cab},{"Body",Shape::Body},{"Head",Shape::Head},{"Boot",Shape::Boot},
    {"Glider",Shape::Glider},{"Crank",Shape::Crank}
};
struct DiskHeader { char magic[4]; uint32_t pieces,edge,texOffset; };
struct DiskPiece { char name[12]; uint32_t vertices,indices; };
struct DiskVertex { int16_t p[3],n[3]; uint16_t uv[2]; };
static_assert(sizeof(DiskHeader)==16 && sizeof(DiskPiece)==20 && sizeof(DiskVertex)==16);
struct DiskRig {uint32_t layers,mounts;V3 turret,tip,mark;float markSize;};
struct DiskMount {uint16_t extra,joint;V3 center,size,pivot;float yaw,spin;int32_t side;uint16_t frame,frames;float cycle;};
static_assert(sizeof(DiskRig)==48 && sizeof(DiskMount)==60);
std::atomic<const StudioTankRig*> publishedRig{};
void publishRig(std::unique_ptr<const StudioTankRig> next){
    static const auto immutable=std::move(next);
    publishedRig.store(immutable.get(),std::memory_order_release);
}
[[noreturn]] void badAtlas(const char* why){throw std::runtime_error(std::string("assets/models/atlas.fga: ")+why);}
struct ModelFile {
    const char* name;
    std::ifstream file;
    [[noreturn]] void bad(const char* why)const{throw std::runtime_error(std::string("assets/models/")+name+": "+why);}
    void read(void* out,size_t bytes){if(!file.read(static_cast<char*>(out),std::streamsize(bytes)))bad("short read");}
    explicit ModelFile(const char* path):name(path){
        std::wstring filename(32768,L'\0');
        const DWORD n=GetModuleFileNameW(nullptr,filename.data(),DWORD(filename.size()));
        if(!n||n>=filename.size())bad("cannot resolve executable directory");
        filename.resize(n);
        file.open(std::filesystem::path(filename).parent_path()/L"assets/models"/path,std::ios::binary|std::ios::ate);
        if(!file)bad("missing unit geometry and paint library");
    }
};
struct AtlasFile:ModelFile {
    DiskHeader header{};
    DiskRig studio{};
    bool extended=false;
    size_t rgbaBytes=0;
    AtlasFile():ModelFile("atlas.fga"){
        auto bytes=std::streamoff(file.tellg());file.seekg(0);read(&header,sizeof(header));
        extended=!std::memcmp(header.magic,"FGA2",4);
        if(extended){
            read(&studio,sizeof(studio));
            if(header.pieces<=std::size(keys) || header.pieces>128 || studio.layers<=std::size(keys) || studio.layers>64 ||
               !studio.mounts || studio.mounts>160)badAtlas("invalid studio assembly sizes");
        }else if(std::memcmp(header.magic,"FGA1",4) || header.pieces!=std::size(keys))badAtlas("invalid base atlas");
        if(header.edge!=512 || header.texOffset<sizeof(header) || header.texOffset>32*1024*1024)badAtlas("invalid format or dimensions");
        rgbaBytes=size_t(header.edge)*header.edge*4*(extended?studio.layers:header.pieces);
        if(bytes!=std::streamoff(header.texOffset+2*rgbaBytes))badAtlas("invalid geometry or material length");
    }
};
struct PieceScratch {std::vector<DiskVertex> vertices;std::vector<uint16_t> indices;};
void readPiece(ModelFile& file,const DiskPiece& piece,uint16_t layer,std::vector<MeshVertex>& v,
               std::vector<uint32_t>& i,MeshRange& range,PieceScratch& scratch){
    if(!piece.vertices||piece.vertices>65535||!piece.indices||piece.indices%3||piece.indices>196605)file.bad("invalid mesh sizes");
    scratch.vertices.resize(piece.vertices);scratch.indices.resize(piece.indices);
    file.read(scratch.vertices.data(),scratch.vertices.size()*sizeof(DiskVertex));
    file.read(scratch.indices.data(),scratch.indices.size()*sizeof(uint16_t));
    auto base=uint32_t(v.size());range={uint32_t(i.size()),piece.indices,layer};
    for(const auto& a:scratch.vertices){
        constexpr float sn=1.f/32767.f,un=1.f/65535.f;
        V3 pos{a.p[0]*sn,a.p[1]*sn,a.p[2]*sn},normal{a.n[0]*sn,a.n[1]*sn,a.n[2]*sn};
        if(std::abs(dot(normal,normal)-1.f)>.002f||std::min({a.p[0],a.p[1],a.p[2]})< -32767)file.bad("invalid normals or bounds");
        v.push_back({pos,normal,a.uv[0]*un,a.uv[1]*un,1.f});
    }
    for(auto index:scratch.indices){if(index>=piece.vertices)file.bad("index outside its rigid piece");i.push_back(base+index);}
}
bool atlasOnlyAudition(){
    // Only the isolated authoring check executable may opt out. A missing
    // production roster remains a load error, never an automatic fallback.
    static const bool selected=[]{
        wchar_t flag[2]{};
        if(GetEnvironmentVariableW(L"FIELDGLASS_ATLAS_AUDITION",flag,2)!=1||flag[0]!=L'1')return false;
        std::wstring path(32768,L'\0');const DWORD n=GetModuleFileNameW(nullptr,path.data(),DWORD(path.size()));
        if(!n||n>=path.size())badAtlas("cannot resolve audition executable");
        path.resize(n);return _wcsicmp(std::filesystem::path(path).filename().c_str(),L"FieldglassCheck.exe")==0;
    }();
    return selected;
}
#include "roster_import.inl"
std::unique_ptr<StudioTankRig> readUnitPieces(std::vector<MeshVertex>& v,std::vector<uint32_t>& i,std::vector<MeshRange>& r,uint32_t& layers){
    AtlasFile atlas;
    layers=atlas.extended?atlas.studio.layers:atlas.header.pieces;
    std::unique_ptr<StudioTankRig> rig;
    if(atlas.extended){
        auto valid=[](V3 a){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z);};
        const auto& s=atlas.studio;
        if(!valid(s.turret)||!valid(s.tip)||!valid(s.mark)||!(s.markSize>0 && s.markSize<1))badAtlas("invalid studio sockets");
        rig=std::make_unique<StudioTankRig>();rig->turretPivot=s.turret;rig->barrelTip=s.tip;rig->markPoint=s.mark;rig->markSize=s.markSize;
        rig->mounts.reserve(s.mounts);unsigned joints=0;
        const size_t extras=atlas.header.pieces-std::size(keys);r.resize(r.size()+extras);
        for(uint32_t j=0;j<s.mounts;++j){
            DiskMount m{};atlas.read(&m,sizeof(m));
            if(m.extra>=extras || m.joint>uint16_t(StudioJoint::Aerial) || !valid(m.center)||!valid(m.pivot)||!roster_detail::fittedSize(m.size)||
               !std::isfinite(m.yaw) || std::abs(m.spin)!=1.f || m.side< -1 || m.side>1 ||
               !m.frames || m.frame>=m.frames || !std::isfinite(m.cycle) || (m.frames>1 && (m.joint!=uint16_t(StudioJoint::Belt)||m.cycle<=0)))
                badAtlas("invalid studio mount");
            joints|=1u<<m.joint;
            rig->mounts.push_back({uint16_t(size_t(Shape::Count)+m.extra),StudioJoint(m.joint),m.center,m.size,m.pivot,m.yaw,m.spin,
                m.side,m.frame,m.frames,m.cycle});
        }
        if((joints&7u)!=7u)badAtlas("studio kit lacks a hull, turret or recoiling gun");
    }
    std::array<bool,std::size(keys)> seen{};
    PieceScratch scratch;
    for(uint32_t row=0;row<atlas.header.pieces;++row){
        DiskPiece piece{};atlas.read(&piece,sizeof(piece));
        uint32_t layer=row+1;
        if(atlas.extended){atlas.read(&layer,sizeof(layer));if(!layer || layer>atlas.studio.layers)badAtlas("invalid studio material index");}
        size_t slot;
        if(row<std::size(keys)){
            auto key=std::find_if(std::begin(keys),std::end(keys),[&](PieceKey k){return !std::strncmp(piece.name,k.name,sizeof(piece.name));});
            if(key==std::end(keys) || seen[size_t(key-keys)])badAtlas("unknown or duplicate base shape record");
            seen[size_t(key-keys)]=true;slot=size_t(key->shape);
        }else slot=size_t(Shape::Count)+row-std::size(keys);
        readPiece(atlas,piece,uint16_t(layer),v,i,r[slot],scratch);
    }
    if(std::streamoff(atlas.file.tellg())!=atlas.header.texOffset)
        badAtlas("incomplete geometry stream");
    return rig;
}
void readUnitSheets(uint32_t& edge,std::vector<uint8_t>& rgba,bool detail){
    AtlasFile atlas;std::optional<RosterFile> roster;
    if(!atlasOnlyAudition())roster.emplace();
    rgba.resize(atlas.rgbaBytes+(roster?roster->rgbaBytes:0));
    atlas.file.seekg(std::streamoff(atlas.header.texOffset+(detail?atlas.rgbaBytes:0)));atlas.read(rgba.data(),atlas.rgbaBytes);
    if(roster){
        roster->file.seekg(std::streamoff(roster->header.texOffset+(detail?roster->rgbaBytes:0)));
        roster->read(rgba.data()+atlas.rgbaBytes,roster->rgbaBytes);
    }
    edge=atlas.header.edge;
}
} // namespace
const StudioTankRig* studioTankRig() noexcept{return publishedRig.load(std::memory_order_acquire);}
const RosterRig* rosterRig(Kind kind,Faction faction) noexcept{
    const auto* library=publishedRoster.load(std::memory_order_acquire);
    if(!library||size_t(kind)>=rosterKinds||size_t(faction)>=rosterFactions)return nullptr;
    const auto index=library->slots[size_t(kind)*rosterFactions+size_t(faction)];
    return index==studioSlot?nullptr:&library->rigs[index];
}

void unitMeshMaterials(uint32_t& edge,std::vector<uint8_t>& rgba){
    readUnitSheets(edge,rgba,false);
}
void unitMeshDetails(uint32_t& edge,std::vector<uint8_t>& rgba){
    readUnitSheets(edge,rgba,true);
}
} // namespace vf
