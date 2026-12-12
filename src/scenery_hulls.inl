// Painter members: send the original local-space surface to the presentation
// index AFTER its editable material has been stamped. No secondary raster or
// distance samples; changes of occupancy still clip every hull in the renderer.
V3 turn(V3 a) const {return {f.k*a.x+f.s*a.z,a.y,-f.s*a.x+f.k*a.z};}
static std::array<float,4> packed(V3 a,float fourth=0) {return {{a.x,a.y,a.z,fourth}};}
using Ink=CivicInk;
// Eighths name the finish; the low 8 bits of the binary fraction carry an
// optional stock code. Rounding to the nearest eighth always recovers the
// finish and the integer still recovers the editable material exactly.
void hull(float kind,V3 c,V3 x,V3 y,V3 z,Mat material,Ink ink=Ink::None,uint8_t stock=0) {
    if(material==Mat::Air || material==Mat::Leaf || earth(material) || material==Mat::Water || material==Mat::Ice)return;
    // Stock 1..4 is the original print run, 12..13 coach glass and lenses,
    // 16..31 building finishes, 128..255 frame paint, orientation and room.
    // Keep plain print retainers neutral, but dress the backed shop valance.
    if(palette && !stock && ink==Ink::None &&
       ((storefront && material==Mat::Fabric) ||
        (kind<5 && (material==Mat::Brick || material==Mat::Concrete || material==Mat::Plaster ||
                    material==Mat::Wood || material==Mat::TileRoof || material==Mat::RoofSheet))))stock=palette;
    V3 origin={f.c.x,floor,f.c.z};
    ShellShape s{packed(origin+turn(c),kind),packed(turn(x),float(material)+float(ink)*.125f+float(stock)/4096.f),packed(turn(y)),packed(turn(z))};
    if(int(kind)==5)w.stampBackedPanel(s,yawCode);else w.addShellShape(s);
}
void boxHull(float x0,float y0,float z0,float x1,float y1,float z1,Mat m,Ink ink=Ink::None,uint8_t stock=0,float boxCode=0) {
    if(x1<=x0 || y1<=y0 || z1<=z0)return;
    hull(boxCode,{(x0+x1)*.5f,(y0+y1)*.5f,(z0+z1)*.5f},{(x1-x0)*.5f,0,0},{0,(y1-y0)*.5f,0},{0,0,(z1-z0)*.5f},m,ink,stock);
}
void capsuleHull(V3 a,V3 b,float radius,Mat m,Ink ink=Ink::None) {
    V3 axis=b-a;float length=len(axis);
    if(length<1.e-6f){hull(1,a,{radius,0,0},{0,radius,0},{0,0,radius},m,ink);return;}
    V3 up=axis*(1.f/length),across=norm(cross(up,std::abs(up.z)<.9f?V3{0,0,1}:V3{0,1,0}));
    hull(2,(a+b)*.5f,across*radius,axis*.5f,cross(across,up)*radius,m,ink);
}
// A finite planar sheet, y=base at (x0,z0); thickness is vertical, exactly
// as in the centre-sampled occupancy. A pitched roof is NOT a rotated box:
// the end and fascia planes are vertical cuts, hence the sheared half axes.
void sheet(float x0,float z0,float x1,float z1,float base,float slopeX,float slopeZ,float thick,Mat m) {
    if(x1<=x0 || z1<=z0 || thick<=0)return;
    V3 x{(x1-x0)*.5f,(x1-x0)*slopeX*.5f,0},z{0,(z1-z0)*slopeZ*.5f,(z1-z0)*.5f},y{0,thick*.5f,0};
    hull(0,V3{x0,base,z0}+x+y+z,x,y,z,m);
}
// A,B,C are the three corners of one face. In the canonical basis they are
// (-1,-1), (+1,-1), (-1,+1) in X/Z; extrusion follows local Y. No hull
// crosses the cut-away corner of a hip or extends across an attic opening.
void triPrism(V3 a,V3 b,V3 c,V3 extrusion,Mat m) {
    V3 x=(b-a)*.5f,z=(c-a)*.5f,y=extrusion*.5f;
    if(std::abs(dot(x,cross(y,z)))>1.e-10f)hull(3,a+x+y+z,x,y,z,m);
}
// Solid spandrel under one roof pitch. flat is the base; lo/hi are the
// absolute heights at the two ends of the run, not sorted heights.
void ramp(float x0,float z0,float x1,float z1,float flat,float lo,float hi,bool runX,Mat m) {
    if(x0>=x1 || z0>=z1 || std::max(lo,hi)<=flat)return;
    // Clip where the sloping plane crosses the base (the wall can stop at an eave).
    if(lo<flat || hi<flat) {
        float t=(flat-lo)/(hi-lo);
        if(lo<flat){if(runX)x0+=(x1-x0)*t;else z0+=(z1-z0)*t;lo=flat;}
        else{if(runX)x1=x0+(x1-x0)*t;else z1=z0+(z1-z0)*t;hi=flat;}
    }
    float low=std::min(lo,hi);
    boxHull(x0,flat,z0,x1,low,z1,m);
    if(lo==hi)return;
    if(runX)triPrism({x0,low,z0},{x1,low,z0},{lo>hi?x0:x1,std::max(lo,hi),z0},{0,0,z1-z0},m);
    else triPrism({x0,low,z0},{x0,low,z1},{x0,std::max(lo,hi),lo>hi?z0:z1},{x1-x0,0,0},m);
}
struct RoofPlane {float intercept,sx,sz;float at(float x,float z)const{return intercept+sx*x+sz*z;}};
// The lower envelope of the authored planes gives the hip/valley exactly.
// Clip each planar facet in plan before extrusion. Only a handful of corners
// are needed; nothing here depends on the voxel resolution or scans a band.
template<size_t N>
void foldedSheet(float x0,float z0,float x1,float z1,float thick,Mat m,const RoofPlane (&planes)[N]) {
    for(size_t i=0;i<N;++i) {
        std::array<V2,N+4> pa{},pb{};
        V2* src=pa.data();V2* dst=pb.data();
        src[0]={x0,z0};src[1]={x1,z0};src[2]={x1,z1};src[3]={x0,z1};
        int n=4;bool clipped=false;
        for(size_t j=0;j<N && n>=3;++j)if(i!=j) {
            auto gap=[&](V2 v){return planes[i].at(v.x,v.z)-planes[j].at(v.x,v.z);};
            V2 a=src[n-1];float da=gap(a);int count=0;
            for(int k=0;k<n;++k) {
                V2 b=src[k];float db=gap(b);
                if((da<0 && db>0)||(da>0 && db<0))dst[count++]=a+(b-a)*(da/(da-db));
                if(db<=0)dst[count++]=b;else clipped=true;
                a=b;da=db;
            }
            std::swap(src,dst);n=count;
        }
        if(n<3)continue;
        auto point=[&](V2 v){return V3{v.x,planes[i].at(v.x,v.z),v.z};};
        if(!clipped)sheet(x0,z0,x1,z1,planes[i].at(x0,z0),planes[i].sx,planes[i].sz,thick,m);
        else for(int k=1;k+1<n;++k)triPrism(point(src[0]),point(src[k]),point(src[k+1]),{0,thick,0},m);
    }
}
