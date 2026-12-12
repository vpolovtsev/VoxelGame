// Both lighting tiers use the same first occupied cell. High sends
// possible spline intersections to the narrow phase. Fast keeps physical
// depth on those residuals, rounding only the normal. Fitted panels, open
// windows, editable survey and wind-blown leaves are never approximated.
Contact quickTrace(float3 o,float3 d,float maximum,out float3 source,out uint mode,out uint printed){
    Contact skin=authoredTrace(o,d,maximum,false,source,printed);
    mode=skin.mat?3:0;
    int3 stepDir=(int3)sign(d);float3 inv=rcp(d+float3(d==0));
    float t=0;
    [loop] while(t<skin.distance){
        Contact raw=traceWorldScene(o+d*t,d,skin.distance-t,false);
        if(!raw.mat)break;
        raw.distance+=t;
        float3 p=mad(d,raw.distance,o);
        int3 cell=entryCell(o,d,inv,stepDir,raw.distance,.125);
        bool owned;
        if(useResidual(cell,raw.mat,p,false,true,owned)){
            bool bank=!owned && all(p.xz>=.0001) && all(p.xz<=bounds.x-.0001) && cutBank(raw.mat,cell,false);
            mode=bank?2:owned || rigidCell(raw.mat,cell,false)?1:0;
            if(mode){
                // Shade a rounded edge from the surviving 3x3x3 support,
                // but keep physical depth rather than searching for another
                // implicit root over the next several control cells.
                uint bits=shellBits(cell,false,bank,owned?raw.mat:0,0,0);
                float3 edge=-shellField(bits,saturate(p*8-cell)).xyz;
                if(dot(edge,edge)>.002 && dot(edge,raw.n)>0)raw.n=normalize(edge);
            }
            source=(cell+.5)*.125;printed=0;
            return raw;
        }
        t=max(raw.distance,least(nextPlane(cell,.125,o,inv,stepDir)))+.00012;
    }
    return skin;
}
