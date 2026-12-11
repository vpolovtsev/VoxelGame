// Projected ground photographs. Tile widths are metres, including the second
// stock in a mixed cover. Nothing here changes the ray contact or a land ID.
static const float PhotoMeters[18]={2.10,2.,1.50,1.80,3.,1.805,1.44,1.80,2.,2.,2.2,1.50,2.51,1.5,2.,2.16,2.,1.8};
struct GroundStock {uint other;float share;};
GroundStock groundStock(uint slice,bool exposed){
    GroundStock g;g.other=slice;g.share=0;
    if(!exposed && slice==12){
        // Urban turf exposes dead stems over fine earth, not the screened
        // aggregate bed reserved for an actual road shoulder or drive.
        g.other=bounds.z==0?14u:bounds.z==3?15u:0u;
        g.share=bounds.z==0?.29:bounds.z==3?.52:.36;
    }
    if(!exposed && bounds.z==2 && slice==0){g.other=13;g.share=.48;}       // litter around moss hummocks
    if(slice==13){g.other=1;g.share=.24;}                                   // openings through leaves to humus
    if(slice==15 && bounds.z==1){g.other=2;g.share=.31;}                    // sand pockets in an alluvial bar
    if(slice==14 && bounds.z==4 && !exposed){g.other=1;g.share=.19;}        // earth between cut straw
    return g;
}
float3 turfPigment(float3 graded){
    // The packaged meadow plate is cool-season graded. Only its live blades
    // should stay green: restore warm earth and straw where the underlying
    // scan actually has less chlorophyll. Ratio is in the source's linear RGB.
    float green=graded.g*(.58/1.20)/max(.012,graded.r);
    float blade=smoothstep(.682,.816,green);
    if(bounds.z==0){
        // Worn urban sward: recover the photographed straw in the dry leaves
        // (undo the cool-season pack gains), not a green dye over bare ground.
        return graded*lerp(float3(1/.58,1/1.20,1/1.44),float3(1.15,.97,.80),blade);
    }
    float3 field=graded*lerp(float3(1.31,.78,.69),float3(.94,.96,.83),blade);
    return lerp(dot(field,float3(.24,.65,.11)).xxx,field,.84);
}
SurfaceResponse companionPhoto(uint stock,float2 uv,float2 gx,float2 gy,float3 u,float3 v,float macro,float var){
    // Continuously offset the second capture, independently of the quilt.
    // Propagate the warp Jacobian to the mip ellipse AND the tangent slopes.
    const float2x2 r=float2x2(.831,.556,-.556,.831);
    float2 q=mul(r,uv),sn,cs;sincos(1.47*q.yx+4.3*float2(macro,var),sn,cs);
    float2x2 warp=float2x2(1,.34*cs.x,.34*cs.y,1);
    float2x2 J=mul(warp,r);
    return samplePlane(stock,q+.231*sn+float2(.31,.67),mul(J,gx),mul(J,gy),J[0].x*u+J[0].y*v,J[1].x*u+J[1].y*v);
}
SurfaceResponse groundPhoto(uint slice,GroundStock g,float2 uv,float2 gx,float2 gy,float3 u,float3 v,float macro,float var){
    // Skew triangles provide three possible scan origins. The smoothly bent
    // cell boundaries affect ONLY their weights, never the scan's texel size.
    // Rotation and scale belong to the shared lattice vertex, not to this
    // pixel/triangle. Never pick a different plant community per triangle:
    // its outline would still be visible as a large polygon in a normal view.
    float pixel=max(dot(gx,gx),dot(gy,gy));
    float distant=smoothstep(.20*.20,.55*.55,pixel);
    SurfaceResponse s=(SurfaceResponse)0;
    float blend=0;
    bool wornSward=slice==12 && g.other==14;
    [branch] if(g.share>0){
        // Meter-scale breaks in the cover, with wide rather than hexagonal
        // transitions. In close views the companion's own cavity/colour
        // breaks the margin around leaf litter, moss or a protruding stone.
        blend=g.share;
        if(wornSward)blend+=.18*(macro-.5)+.14*(var-.5);
        else [branch] if(distant<1){
            float pocket=noise2(uv*.72+float2(2.9*macro,-3.1*var));
            blend=saturate(blend+(1-distant)*(.90*(pocket-.5)+.49*(var-.5)+.41*(macro-.5)));
        }
        [branch] if(blend>0){
            float k=PhotoMeters[slice]/PhotoMeters[g.other];
            s=companionPhoto(g.other,uv*k,gx*k,gy*k,u,v,macro,var);
            float growth=s.ao-.78;
            if(slice==12 && g.other==0){
                float moss=smoothstep(.79,1.04,s.base.g/max(.02,s.base.r));
                growth+=.48*(moss-.5);
                s.base*=lerp(float3(.55,.40,.38),float3(.32,.67,.49),moss);
                s.rough=.54+.43*s.rough;
            }else if(wornSward){
                // The withered-grass capture contains both thin stalks and
                // exposed earth. Keep its aligned relief and shadowed grains;
                // fit its bright stalks to the surrounding meadow reflectance.
                float grain=dot(s.base,float3(.2126,.7152,.0722));
                float stems=smoothstep(.16,.43,grain)*smoothstep(.62,.89,s.ao);
                float3 dust=(.025+.49*grain)*float3(1.04,.99,.81);
                s.base=lerp(dust,s.base*float3(.58,.60,.56),stems);
                s.rough=max(.76,s.rough);
                growth+=.50*(stems-.5);
            }else if(slice==13)s.base*=float3(1.15,1.12,1.06);
            blend=saturate(blend+blend*(1-blend)*growth);
        }
    }
    SurfaceResponse base=(SurfaceResponse)0;
    [branch] if(distant<1 && (blend<1 || slice==14)){
        float2 chart=.88*uv+.32*sin(1.9*uv.yx+3*float2(var,macro));
        float2 xy=float2(chart.x-.57735*chart.y,1.15470*chart.y);
        int2 cell=(int2)floor(xy);float2 f=frac(xy);bool low=f.x+f.y<1;
        float3 w=low?float3(1-f.x-f.y,f):float3(f.x+f.y-1,1-f.x,1-f.y);
        float peak=max(w.x,max(w.y,w.z));
        w=smoothstep(0,1,1+(w-peak)/.23); // exactly zero outside the overlap
        float mass=0;
        [loop] for(int j=0;j<3;++j){
            [branch] if(w[j]>0){
                int2 corner=int2(j==1,j==2);int2 seed=cell+(low?corner:1-corner);
                uint h=scramble(asuint(seed.x)*1597334677u^asuint(seed.y)*3812015801u^slice*2654435761u);
                float sn,cs;sincos((h&1023u)*.006135923,sn,cs);
                float2x2 turn=float2x2(cs,sn,-sn,cs);
                float pitch=.89+.22*((h>>10)&63u)/63.;
                float2 shift=float2((h>>16)&255u,(h>>8)&255u)/256.;
                SurfaceResponse t=samplePlane(slice,mul(turn,uv)*pitch+shift,mul(turn,gx)*pitch,mul(turn,gy)*pitch,cs*u+sn*v,-sn*u+cs*v);
                if(slice==12)t.base=turfPigment(t.base);
                // Let protruding clods, leaf edges and stones survive a mix
                // rather than averaging their normals into a cloudy crossfade.
                float a=w[j]*(.48+.52*t.ao);mass+=a;
                base.base+=a*t.base;base.bump+=a*t.bump;base.rough+=a*t.rough;base.ao+=a*t.ao;
            }
        }
        base.base/=mass;base.bump/=mass;base.rough/=mass;base.ao/=mass;
    }
    // Integrate out an unresolved patch origin, not the actual substrate.
    [branch] if(distant>0 && (blend<1 || slice==14)){
        SurfaceResponse mean=samplePlane(slice,uv,gx,gy,u,v);
        if(slice==12)mean.base=turfPigment(mean.base);
        base=mixResponse(base,mean,distant);
    }
    if(wornSward){
        // Let live blades break through the litter on their photographed
        // contours. No stock-coverage threshold on the world noise lattice.
        float live=smoothstep(-.053,.052,base.base.g-base.base.r);
        blend*=lerp(1.20,.59,live);
    }
    if(slice==14)blend*=.88-.60*smoothstep(.23,.41,dot(base.base,float3(.21,.72,.07)));
    return mixResponse(base,s,blend);
}
void repairedPavement(inout SurfaceResponse s,float3 p,Footprint f,float macro,float var){
    // Individual saw-cut utility reinstatements, not a tiling crack overlay.
    // Each fit stays inside its staggered service cell. The photographed old
    // road is replaced by rolled, bitumen-rich aggregate inside the cut.
    const float2 axis=float2(.9798,-.2000),crossAxis=float2(-axis.y,axis.x);
    float2 meters=3.25*float2(dot(p.xz,axis),dot(p.xz,crossAxis));
    float2 q=meters/9.;q.x+=.43*floor(q.y);
    int2 cell=(int2)floor(q);uint h=scramble(asuint(cell.x)*1597334677u^asuint(cell.y)*3812015801u);
    if((h&7u)>1u)return;
    float2 center=9*(frac(q)-.5)-1.95*(float2((h>>8)&15u,(h>>12)&15u)/15.-.5);
    if(h&8u)center=center.yx;
    float cant=((h>>3)&63u)/63.*.32-.16;center=float2(center.x+cant*center.y,center.y-cant*center.x);
    float2 halfSize=float2(.48+1.67*((h>>16)&31u)/31.,.27+.55*((h>>22)&31u)/31.);
    float aa=max(.009,1.625*(length(f.dx.xz)+length(f.dy.xz)));
    float2 d=abs(center)-halfSize+.10;
    float edge=length(max(d,0))+min(max(d.x,d.y),0)-.10+.10*(var-.5);
    if(edge>.055+aa)return;
    float cap=saturate(.5-edge/(2*aa));
    float seal=saturate(.5-(edge-.055)/(2*aa))-saturate(.5-(edge+.025)/(2*aa));
    // Chips are in the scan: keep their light flecks while filling the old
    // pavement's dark open cracks. Sealant is a finite, smoother outer bead.
    float chip=dot(s.base,float3(.21,.72,.07));
    float old=.28+.49*((h>>6)&31u)/31.;
    float3 binder=lerp(float3(.94,.95,.94)*(.031+.51*max(chip-.032,0)),s.base,old)*(.93+.13*macro);
    s.base=lerp(s.base,binder,cap);s.base*=1-(.47-.26*old)*seal;
    s.bump*=1-.38*cap;s.rough=lerp(s.rough,.66+.15*old,cap);s.rough=lerp(s.rough,.50+.13*old,seal);s.ao=lerp(s.ao,1,.38*cap);
}
void windRipples(inout SurfaceResponse s,float3 p,float3 n,Footprint f,float macro,float var){
    // Fixed depositional wind, aligned to Ochre Caravan's large dune field;
    // blowing weather may change without making yesterday's sand slide.
    const float2 wind=float2(.904,.428),crest=float2(-wind.y,wind.x);
    float2 m=p.xz*3.25;float across=dot(m,wind),along=dot(m,crest);
    const float pitch=.38;
    float footprint=3.25*(abs(dot(f.dx.xz,wind))+abs(dot(f.dy.xz,wind)))/pitch;
    float response=1-smoothstep(.19,.82,footprint);
    float bed=smoothstep(.31,.67,.49*macro+.51*var+.42*dot(n.xz,wind));
    [branch] if(response*bed>.002){
        float sn,cs;sincos(across*(6.283185/pitch)+1.35*sin(.76*along+2.8*var)+7.2*macro,sn,cs);
        float harmonic=1-smoothstep(.16,.42,footprint);
        float gain=bed*response;
        float lip=sn+.48*sn*cs*harmonic;
        float slope=cs+.48*(cs*cs-sn*sn)*harmonic;
        float3 tangent=float3(wind.x,0,wind.y);tangent-=n*dot(tangent,n);
        s.bump-=tangent*(.19*gain*slope);s.base*=1+.095*gain*lip;s.rough=clamp(s.rough-.045*gain*lip,.58,.98);
    }
}
