#include "../src/unit_shapes.hpp"
#include "../src/roster_contract.hpp"
#include <limits>
#include <ostream>

namespace vf {
namespace {
using S=art::Shape;
// Measurements of the *extracted source GLBs*, before quantization. Compare
// integrated area and centroid in Part space, and texture sampled on the actual
// triangles, not a thumbnail, an unread texture blob, or a renderer flag.
// Tolerances allow retriangulation and filtering; a swapped material, lost UVs,
// whole untrimmed truck/airframe or procedural replacement is not equivalent.
struct Reference { S shape; const char* name; float area,cz,cy; int rgb[3]; };
constexpr Reference sources[]={
    {S::HullA,"HullA",33.14f,-.140f,.048f,{103,103,77}}, {S::HullB,"HullB",21.93f,-.164f,.014f,{72,85,72}},
    {S::HullC,"HullC",24.63f,-.019f,.079f,{104,100,67}}, {S::HullD,"HullD",34.93f,-.044f,-.085f,{98,89,66}},
    {S::JetA,"JetA",12.46f,.050f,-.137f,{87,113,127}}, {S::JetB,"JetB",12.09f,.109f,-.089f,{101,103,103}},
    {S::JetC,"JetC",12.47f,.060f,-.023f,{115,127,134}}, {S::JetD,"JetD",11.54f,.222f,-.120f,{116,108,97}},
    {S::HeliA,"HeliA",16.02f,.037f,-.126f,{82,81,61}}, {S::HeliB,"HeliB",11.94f,.003f,.008f,{76,84,85}},
    {S::HeliC,"HeliC",14.88f,-.038f,-.064f,{84,76,49}}, {S::HeliD,"HeliD",16.39f,-.086f,-.085f,{94,85,64}},
    {S::Carrier,"Carrier",27.68f,.065f,-.302f,{73,76,63}}, {S::Cab,"Cab",18.18f,-.073f,-.026f,{98,102,86}},
    {S::Body,"Body",17.04f,-.054f,-.088f,{49,50,35}}, {S::Head,"Head",13.00f,-.061f,-.072f,{117,87,67}},
    {S::Boot,"Boot",16.27f,-.174f,-.194f,{75,61,52}}, {S::Glider,"Glider",11.13f,-.001f,-.336f,{184,187,187}},
    {S::Crank,"Crank",8.81f,-.247f,-.003f,{138,138,135}}
};
bool studioSurface(const StudioTankRig& rig,const std::vector<MeshVertex>& v,const std::vector<uint32_t>& indices,
                   const std::vector<MeshRange>& ranges,const std::vector<uint8_t>& rgba,const std::vector<uint8_t>& pbr,uint32_t edge,std::ostream& out){
    auto fail=[&](const char* reason){out<<"Studio tank: "<<reason<<'\n';return false;};
    size_t layers=rgba.size()/(size_t(edge)*edge*4);
    bool roof=false;float gunNose=-1.e6f,minTip=1.e6f;
    // Measured on Goyko's original surface maps and body-rest triangles before
    // UV packing. A similarly colored procedural hull is not the selected asset.
    struct Match { double area,cy,cz,r,g,b,rough,occlusion; };
    constexpr Match expected[]={{9.1645,.2853,-.0823,79,69,59,178,168},{3.8304,.4914,-.1132,86,75,64,186,140},{.5106,.4672,.766,72,61,52,190,169}};
    Match moments[3]{};
    size_t counts[3]{};uint32_t minInk=765,maxInk=0;
    for(const auto& m:rig.mounts){
        if(m.mesh<size_t(S::Count) || m.mesh>=ranges.size())return fail("mount not attached to its studio geometry");
        const auto& r=ranges[m.mesh];
        if(r.importTile<=std::size(sources) || r.importTile>layers || !r.count || r.count%3 ||
           size_t(r.first)+r.count>indices.size())return fail("missing source surface");
        if(m.frame)continue;
        auto rest=[&](V3 pos){
            V3 q{pos.x*m.size.x*.5f,pos.y*m.size.y*.5f,pos.z*m.size.z*.5f};
            float s=std::sin(m.yaw),c=std::cos(m.yaw);return m.center+V3{c*q.x+s*q.z,q.y,-s*q.x+c*q.z};
        };
        for(size_t i=r.first;i<size_t(r.first)+r.count;i+=3){
            if(std::max({indices[i],indices[i+1],indices[i+2]})>=v.size())return fail("unaddressable studio triangle");
            const auto &a=v[indices[i]],&b=v[indices[i+1]],&c=v[indices[i+2]];
            if(dot(cross(b.pos-a.pos,c.pos-a.pos),a.normal+b.normal+c.normal)<=0)return fail("inside-out studio detail");
            if(m.joint>StudioJoint::Gun)continue;
            ++counts[uint16_t(m.joint)];auto p=rest(a.pos),q=rest(b.pos),s=rest(c.pos);
            if(m.joint==StudioJoint::Gun)for(V3 w:{p,q,s}){
                gunNose=std::max(gunNose,w.z);minTip=std::min(minTip,len(w-rig.barrelTip));
            }
            if(m.joint==StudioJoint::Turret){
                V3 u=q-p,t=s-p,d=rig.markPoint-p;float det=u.x*t.z-u.z*t.x;
                if(std::abs(det)>1.e-10f){
                    float x=(d.x*t.z-d.z*t.x)/det,y=(u.x*d.z-u.z*d.x)/det;
                    roof|=x>=-.002f && y>=-.002f && x+y<=1.002f && std::abs(d.y-u.y*x-t.y*y)<.028f;
                }
            }
            auto coord=[&](float sum){return std::min(edge-1,uint32_t(edge*sat(sum/3)));};
            size_t off=((size_t(r.importTile-1)*edge+coord(a.v+b.v+c.v))*edge+coord(a.u+b.u+c.u))*4;
            uint32_t ink=rgba[off]+rgba[off+1]+rgba[off+2];minInk=std::min(minInk,ink);maxInk=std::max(maxInk,ink);
            double w=.5*len(cross(q-p,s-p));auto& t=moments[uint16_t(m.joint)];t.area+=w;t.cy+=w*(p.y+q.y+s.y)/3;t.cz+=w*(p.z+q.z+s.z)/3;
            t.r+=w*rgba[off];t.g+=w*rgba[off+1];t.b+=w*rgba[off+2];
            t.rough+=w*rgba[off+3];t.occlusion+=w*pbr[off+3];
        }
    }
    if(std::min({counts[0],counts[1],counts[2]})==0)
        return fail("missing articulated studio subtree");
    for(int k=0;k<3;++k){
        auto t=moments[k],ref=expected[k];double w=t.area;
        if(std::abs(w-ref.area)>ref.area*.035 || std::abs(t.cy/w-ref.cy)>.02 || std::abs(t.cz/w-ref.cz)>.025)
            return fail("bound assembly differs from inspected source geometry");
        if(std::abs(t.r/w-ref.r)>5 || std::abs(t.g/w-ref.g)>5 || std::abs(t.b/w-ref.b)>5)
            return fail("source base color or UV registration changed");
        if(std::abs(t.rough/w-ref.rough)>10 || std::abs(t.occlusion/w-ref.occlusion)>12)
            return fail("authored linear roughness or occlusion map missing");
    }
    if(!roof || std::abs(gunNose-rig.barrelTip.z)>.035f || minTip>.075f)return fail("identification or flash socket misses the visible surface");
    if(maxInk-minInk<70)return fail("paint charts uniform on the hull/turret/gun");
    out<<"Studio tank: articulated source surfaces, painted UVs, roof and barrel-tip sockets passed\n";return true;
}
bool rosterSurfaces(const StudioTankRig& studio,const std::vector<MeshVertex>& vertices,const std::vector<uint32_t>& indices,
                    const std::vector<MeshRange>& ranges,size_t layers,std::ostream& out){
    const size_t first=size_t(S::Count);std::vector<bool> used(ranges.size());
    for(auto& m:studio.mounts)used.at(m.mesh)=true;
    size_t slots=0;std::vector<const RosterRig*> seen;
    for(size_t k=0;k<size_t(Kind::Count);++k)for(size_t f=0;f<size_t(Faction::Count);++f){
        auto rig=rosterRig(Kind(k),Faction(f));
        if(Kind(k)==Kind::Tank&&Faction(f)==Faction::NATO){
            if(rig){out<<"Licensed roster replaced the studio tank\n";return false;}continue;
        }
        auto fail=[&](const char* why){out<<"Roster "<<k<<"/"<<label(Faction(f))<<": "<<why<<'\n';return false;};
        if(!rig||rig->mounts.empty())return fail("unrepresented playable slot");
        ++slots;if(std::find(seen.begin(),seen.end(),rig)!=seen.end())continue;seen.push_back(rig);
        const bool figure=Kind(k)==Kind::Rifle||Kind(k)==Kind::AntiTank;
        if((rig->markSize>0)==figure||std::abs(dot(rig->markNormal,rig->markNormal)-1.f)>.001f)
            return fail("missing exterior paint socket or invalid surface normal");
        size_t restTris=0;bool root=false,mark=figure;
        const bool aircraft=Kind(k)==Kind::Plane||Kind(k)==Kind::Heli;
        bool nose=!aircraft,wing=!aircraft;
        if(aircraft&&(rig->wingCue.x<=0||len(rig->wingCue-rig->noseCue)<.05f))return fail("missing independent wing and nose cue sockets");
        float frontRoad=-64.f,rearRoad=64.f,frontRaised=-64.f;
        const bool studyContacts=Kind(k)==Kind::Tank&&Faction(f)==Faction::China;
        for(const auto& m:rig->mounts){
            if(m.mesh<first||m.mesh>=ranges.size())return fail("unmapped exterior part");
            used[m.mesh]=true;const auto& r=ranges[m.mesh];
            if(!r.rosterPaint||!r.importTile||r.importTile>layers||!r.count||r.count%3||r.first+r.count>indices.size())return fail("missing isolated roster paint or geometry");
            if(m.frame)continue;
            restTris+=r.count/3;root|=m.joint==RosterJoint::Body||m.joint==RosterJoint::Pelvis||m.joint==RosterJoint::Spine;
            auto pos=[&](const MeshVertex& v){return m.center+V3{m.size.x*v.pos.x,m.size.y*v.pos.y,m.size.z*v.pos.z}*.5f;};
            float measuredRadius=0,bottom=64.f;
            for(size_t t=r.first;t<size_t(r.first)+r.count;t+=3){
                if(std::max({indices[t],indices[t+1],indices[t+2]})>=vertices.size())return fail("unaddressable triangle");
                const auto &a=vertices[indices[t]],&b=vertices[indices[t+1]],&c=vertices[indices[t+2]];
                if(!(dot(cross(b.pos-a.pos,c.pos-a.pos),a.normal+b.normal+c.normal)>0))return fail("inside-out rigid part");
                V3 p=pos(a),q=pos(b),s=pos(c);
                for(V3 w:{p,q,s}){
                    bottom=std::min(bottom,w.y);
                    auto low=w-rig->lo,high=rig->hi-w;
                    if(std::min({low.x,low.y,low.z,high.x,high.y,high.z})<-.0001f)return fail("rest vertex outside fitted assembly");
                    if(m.radius>0){auto d=w-m.pivot;measuredRadius=std::max(measuredRadius,len(d-m.axis*dot(m.axis,d)));}
                }
                if((!nose||!wing)&&m.joint==RosterJoint::Body){
                    const V3 u=q-p,v=s-p,normal=cross(u,v);const float den=dot(normal,normal);
                    auto attached=[&](V3 point){
                        if(den<1e-20f)return false;V3 d=point-p;
                        const float x=dot(cross(d,v),normal)/den,y=dot(cross(u,d),normal)/den;
                        return x>=-.002f&&y>=-.002f&&x+y<=1.002f&&std::abs(dot(d,normal))<=.002f*std::sqrt(den);
                    };
                    nose|=attached(rig->noseCue);wing|=attached(rig->wingCue);
                }
                if(!mark&&m.joint==RosterJoint::Body&&!m.turretChild){
                    // Follow the fitted face instead of treating an inclined
                    // canopy/cheek as a horizontal roof. Allow only the cook's
                    // few millimetres of clearance over a slightly curved skin.
                    V3 u=q-p,v=s-p,n=cross(u,v),w=rig->markPoint-p;const float nn=dot(n,n);
                    if(nn>1.e-16f&&dot(n,rig->markNormal)>.89f*std::sqrt(nn)){
                        float x=dot(cross(w,v),n)/nn,y=dot(cross(u,w),n)/nn;
                        mark=x>=-.003f&&y>=-.003f&&x+y<=1.003f&&std::abs(dot(w,n))<.0045f*std::sqrt(nn);
                    }
                }
            }
            if(measuredRadius>m.radius+.0001f)return fail("wheel travel radius clips moving rim");
            if(studyContacts&&m.joint==RosterJoint::Wheel){
                if(bottom-rig->lo.y<.05f*(rig->hi.y-rig->lo.y)){
                    frontRoad=std::max(frontRoad,m.pivot.z);rearRoad=std::min(rearRoad,m.pivot.z);
                }else frontRaised=std::max(frontRaised,m.pivot.z);
            }
        }
        if(studyContacts&&(!rig->tracked||frontRaised<=frontRoad||std::abs(rig->supportMax.z-frontRoad)>.005f||
                          std::abs(rig->supportMin.z-rearRoad)>.005f))return fail("elevated end wheel, not a road wheel, sets a grade probe");
        if(!nose||!wing)return fail("flight cue detached from fixed airframe");
        if(!root||!mark||!restTris||restTris>22500)return fail("missing body, off-surface team marking, or invalid detail budget");
    }
    // Resting LODs are appended after all serialized pieces; their rendering
    // coverage lives in roster-pose. No gaps are allowed inside the imported run.
    const auto end=std::find(used.rbegin(),used.rend(),true).base();
    if(std::find(used.begin()+first,end,false)!=end){out<<"Unbound imported mesh range\n";return false;}
    const auto& figure=*rosterRig(Kind::Rifle,Faction::NATO);RosterRig damaged=figure;
    damaged.mounts.erase(std::remove_if(damaged.mounts.begin(),damaged.mounts.end(),[](const auto& m){return m.joint==RosterJoint::Gear;}),damaged.mounts.end());
    if(roster_detail::fittedFigure(damaged)){out<<"Missing carried-object pivot accepted\n";return false;}
    damaged=figure;
    for(auto& m:damaged.mounts)if(m.joint==RosterJoint::Shin&&m.side<0)m.side=1;
    if(roster_detail::fittedFigure(damaged)){out<<"Two right shins accepted as a bilateral rig\n";return false;}
    if(roster_detail::fittedSize({1.f,std::numeric_limits<float>::min(),1.f})){out<<"Underflowing normal scale accepted\n";return false;}
    out<<"Roster: "<<slots<<" playable slots, "<<seen.size()<<" shared assemblies, painted surfaces and articulated fits passed\n";return true;
}
}

bool testMeshImports(std::ostream& out){
    std::vector<MeshVertex> v;std::vector<uint32_t> index;std::vector<MeshRange> ranges;
    std::vector<uint8_t> paint,pbr;uint32_t edge=0,other=0;
    unitMeshAtlas(v,index,ranges);unitMeshMaterials(edge,paint);unitMeshDetails(other,pbr);
    size_t stride=size_t(edge)*edge*4;
    auto studio=studioTankRig();bool extra=ranges.size()>size_t(S::Count);
    if(ranges.size()<size_t(S::Count) || extra!=(studio!=nullptr) || edge!=other || !edge || paint.size()%stride ||
       (extra ? paint.size()<=std::size(sources)*stride : paint.size()!=std::size(sources)*stride) || pbr.size()!=paint.size()){
        out<<"Imported pieces: geometry and PBR array dimensions do not agree\n";return false;
    }
    std::array<bool,std::size(sources)> used{};
    for(const auto& ref:sources){
        const auto& mesh=ranges[size_t(ref.shape)];
        auto fail=[&](const char* what){out<<"Imported "<<ref.name<<": "<<what<<'\n';return false;};
        if(!mesh.importTile || mesh.importTile>used.size() || used[mesh.importTile-1])return fail("missing independent source surface");
        used[mesh.importTile-1]=true;
        if(!mesh.count || mesh.count%3 || size_t(mesh.first)+mesh.count>index.size())return fail("invalid geometry range");
        size_t offset=stride*(mesh.importTile-1);double area=0,cy=0,cz=0,rgb[3]{};int dark=765,light=0,maxBump=0;
        for(size_t j=mesh.first;j<size_t(mesh.first)+mesh.count;j+=3){
            if(std::max({index[j],index[j+1],index[j+2]})>=v.size())return fail("unaddressable triangle");
            const auto &a=v[index[j]],&b=v[index[j+1]],&c=v[index[j+2]];
            auto face=cross(b.pos-a.pos,c.pos-a.pos);if(!(dot(face,a.normal+b.normal+c.normal)>0))return fail("unlit or backwards surface");
            double weight=.5*len(face);area+=weight;cz+=weight*(a.pos.z+b.pos.z+c.pos.z)/3;cy+=weight*(a.pos.y+b.pos.y+c.pos.y)/3;
            auto texel=[&](float avg){return std::min(edge-1,uint32_t(sat(avg/3)*edge));};
            size_t at=offset+4*(size_t(texel(a.v+b.v+c.v))*edge+texel(a.u+b.u+c.u));
            int sum=0;for(int k=0;k<3;++k){rgb[k]+=weight*paint[at+k];sum+=paint[at+k];}
            dark=std::min(dark,sum);light=std::max(light,sum);
            maxBump=std::max({maxBump,std::abs(int(pbr[at])-128),std::abs(int(pbr[at+1])-128)});
        }
        if(std::abs(area-ref.area)>.06*ref.area || std::abs(cy/area-ref.cy)>.04 || std::abs(cz/area-ref.cz)>.04)
            return fail("attachment silhouette or front/up fit differs from source");
        for(int k=0;k<3;++k)if(std::abs(rgb[k]/area-ref.rgb[k])>6)return fail("visible UV paint differs from source");
        if(light-dark<20 || maxBump<2)return fail("blank paint or missing authored normal detail");
    }
    out<<"Imported pieces: 19 GLB surfaces, source fits, UV paint and normal detail passed\n";
    if(!studio || !std::any_of(studio->mounts.begin(),studio->mounts.end(),[](const StudioMount& m){return m.joint==StudioJoint::Wheel;})){
        out<<"Studio tank: selected artist assembly is not installed (alternatives are audition packages)\n";return false;
    }
    return studioSurface(*studio,v,index,ranges,paint,pbr,edge,out)&&rosterSurfaces(*studio,v,index,ranges,paint.size()/stride,out);
}
} // namespace vf
