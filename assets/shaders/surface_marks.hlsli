// Unit contact frames, not a tiled track texture. A mark shades only its live
// natural surface, never a structure, a later crater floor, or a hidden sector.
cbuffer ImprintWindow:register(b4){int2 imprintOrigin;uint2 imprintSize;}
struct MarkPixel{float4 contact,axes;};
Buffer<uint> imprintOffset:register(t25);
StructuredBuffer<MarkPixel> imprintMarks:register(t26);
float roundedPrint(float2 q,float2 halfExtent,float radius){float2 d=abs(q)-halfExtent+radius;return length(max(0,d))+min(max(d.x,d.y),0)-radius;}
void contactRelief(inout SurfaceResponse r,inout Skin deposit,float3 p,float3 n,Footprint f,uint mode,float3 src){
    int2 tile=(int2)floor(p.xz)-imprintOrigin;
    if(any((uint2)tile>=imprintSize)||n.y<.44)return;
    uint i=tile.x+imprintSize.x*tile.y,begin=imprintOffset[i],end=imprintOffset[i+1];
    if(begin==end)return;
    // Blended landscape colour is not a receiving material. The other half
    // of a bank-side shoe may project over an actual water or empty column.
    uint cap=landMat(landAt((int2)floor(p.xz*8),false));if(cap==0 || cap==14)return;
    if(mode==2){
        // Rounded excavated banks use the voxel shell, not refineLand. Only
        // its exposed top course is support, never a cave wall/underside.
        float bed=landHeight(landAt((int2)floor(src.xz*8),false));
        if(abs(src.y+.0625-bed)>.063)return;
    }
    float strongest=0,rough=0;float2 pressed=0;
    [loop] for(uint k=begin;k<end;++k){
        MarkPixel m=imprintMarks[k];
        float2 side=m.axes.xy,along=float2(-side.y,side.x),d=p.xz-m.contact.xy;
        // Normal distance to the receiver's local tangent. A valid toe at
        // the uphill end of a print need not share the heel's world height.
        if(abs(dot(n.xz,d)+n.y*(p.y-m.contact.z))>.091)continue;
        float2 q=float2(dot(d,side),dot(d,along))*m.axes.zw;
        float2 aa=max(.012,float2(abs(dot(f.dx.xz,side))+abs(dot(f.dy.xz,side)),abs(dot(f.dx.xz,along))+abs(dot(f.dy.xz,along)))*m.axes.zw);
        float span=max(aa.x,aa.y);if(span>=4 || any(abs(q)>1+.5*aa))continue;
        uint kind=(uint)m.contact.w;float sd,groove,drag;
        if(kind<2){
            // Toe / forefoot, a narrower inside waist, then a separate heel.
            float handed=kind==0?-1:1;
            float heel=roundedPrint(q-float2(.05*handed,-.67),float2(.74,.31),.24);
            float ball=length((q-float2(-.04*handed,.44))/float2(.98,.56))-1;
            float waist=length((q-float2(-.22*handed,-.08))/float2(.61,.43))-1;
            sd=min(heel,min(ball*.62,waist*.46));
            drag=11*q.y+2.4*abs(q.x+.09*handed);groove=.26;
        }else{
            // Open cleats of a continuous track vs. offset tread blocks on a tire.
            sd=roundedPrint(q,float2(.97,.98),kind==2?.16:.33);
            drag=(kind==2?7:9)*q.y+(kind==2?3.2:-4.1)*abs(q.x);groove=kind==2?.37:.28;
        }
        // Integrate the broad pad over the ray/pixel footprint once the sole
        // edge and cleats are smaller than a sample. Fade out below half a
        // pixel across: a lone centre sample must never flash a full boot.
        float2 overlap=saturate((min(q+.5*aa,1)-max(q-.5*aa,-1))/aa);
        float fine=saturate(.5-sd/max(.035,span)),broad=overlap.x*overlap.y*(kind<2?.76:.94);
        float cover=lerp(fine,broad,smoothstep(.45,1.5,span))*(1-smoothstep(2,4,span));
        float detail=1-smoothstep(.19,.72,aa.y+.36*aa.x);float sn,cs;sincos(drag,sn,cs);
        float mass=cover*2*frac(m.contact.w)*(1-groove*detail*(.5-.5*sn));
        if(mass<=strongest)continue;
        strongest=mass;rough=kind<2?.60:.48;
        float rim=.23*(1-smoothstep(.03,.32,abs(sd)))*detail;
        pressed=side*(-q.x*rim)+along*(-q.y*rim-.092*cs*detail);
    }
    if(strongest<=0)return;
    float wet=saturate(deposit.deposit.x);r.base*=lerp(1,lerp(float3(.69,.62,.52),float3(.47,.42,.36),wet),strongest);
    r.rough=lerp(r.rough,rough,strongest*.76);r.bump=lerp(r.bump,.62*r.bump+float3(pressed.x,0,pressed.y),strongest);
    // Snow in a sole cavity is compressed, not a brown stencil on its upper skin.
    deposit.deposit.y*=1-.90*strongest;
}
