// Binary pipe companion to import_atlas.py. No network/npm install; only the
// vendored MIT meshoptimizer 1.3.0 simplifier runs, and only at authoring time.
import fs from 'node:fs';
import {MeshoptSimplifier} from './import_vendor/meshopt_simplifier.mjs';
const input=fs.readFileSync(0), data=input.buffer, [nv,nt,edge,target]=new Uint32Array(data,input.byteOffset,4);
let at=input.byteOffset+16;
function take(type,n){const a=new type(data,at,n);at+=a.byteLength;return a;}
const pos=take(Float32Array,3*nv), nrm=take(Float32Array,3*nv), uv=take(Float32Array,2*nv), tri=take(Uint32Array,3*nt);
if(process.argv[2]==='simplify'){
    await MeshoptSimplifier.ready;
    const attrs=new Float32Array(5*nv);
    for(let i=0;i<nv;i++){
        for(let j=0;j<3;j++)attrs[5*i+j]=nrm[3*i+j];
        attrs[5*i+3]=uv[2*i];attrs[5*i+4]=uv[2*i+1];
    }
    const [indices]=MeshoptSimplifier.simplifyWithAttributes(tri,pos,3,attrs,5,[.04,.04,.04,.7,.7],null,3*target,1,['Permissive']);
    fs.writeFileSync(1,new Uint8Array(indices.buffer,indices.byteOffset,indices.byteLength));
}else if(process.argv[2]==='render'){
    const texture=take(Uint8Array,edge*edge*4);
    const side=target, dirs=[[0,0,1],[1,0,0],[0,0,-1],[0,1,0],[.68,.58,.78]];
    const unit=a=>{let l=Math.hypot(...a);return a.map(x=>x/l);};
    const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
    const dot=(a,b)=>a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
    const sun=unit([-.4,.83,.51]);
    for(const dir of dirs){
        const back=unit(dir), right=unit(cross(dir[1]===1?[0,0,-1]:[0,1,0],back)), up=cross(back,right);
        const point=new Float32Array(3*nv), light=new Float32Array(nv);
        let loX=Infinity,loY=Infinity,hiX=-Infinity,hiY=-Infinity;
        for(let i=0;i<nv;i++){
            const p=pos.subarray(3*i,3*i+3);let x=dot(p,right),y=dot(p,up);
            point[3*i]=x;point[3*i+1]=y;point[3*i+2]=dot(p,back);
            loX=Math.min(loX,x);hiX=Math.max(hiX,x);loY=Math.min(loY,y);hiY=Math.max(hiY,y);
            light[i]=.62+.38*Math.max(0,dot(nrm.subarray(3*i,3*i+3),sun));
        }
        const scale=.89*side/Math.max(hiX-loX,hiY-loY), hw=side*.5;
        for(let i=0;i<nv;i++){
            point[3*i]=hw+(point[3*i]-(hiX+loX)*.5)*scale;
            point[3*i+1]=hw-(point[3*i+1]-(hiY+loY)*.5)*scale;
        }
        const depth=new Float32Array(side*side).fill(-Infinity), rgb=Buffer.alloc(side*side*3,47);
        for(let t=0;t<tri.length;t+=3){
            const a=tri[t],b=tri[t+1],c=tri[t+2],ax=point[3*a],ay=point[3*a+1],bx=point[3*b],by=point[3*b+1],cx=point[3*c],cy=point[3*c+1];
            const den=(by-cy)*(ax-cx)+(cx-bx)*(ay-cy); if(den>=-1e-9)continue;
            const minX=Math.max(0,Math.ceil(Math.min(ax,bx,cx)-.5)),maxX=Math.min(side-1,Math.floor(Math.max(ax,bx,cx)-.5));
            const minY=Math.max(0,Math.ceil(Math.min(ay,by,cy)-.5)),maxY=Math.min(side-1,Math.floor(Math.max(ay,by,cy)-.5));
            for(let y=minY;y<=maxY;y++)for(let x=minX;x<=maxX;x++){
                let wa=((by-cy)*(x+.5-cx)+(cx-bx)*(y+.5-cy))/den,wb=((cy-ay)*(x+.5-cx)+(ax-cx)*(y+.5-cy))/den,wc=1-wa-wb;
                if(Math.min(wa,wb,wc)<0)continue;
                const k=y*side+x,z=wa*point[3*a+2]+wb*point[3*b+2]+wc*point[3*c+2];if(z<=depth[k])continue;
                depth[k]=z;const u=Math.max(0,Math.min(edge-1,Math.floor((wa*uv[2*a]+wb*uv[2*b]+wc*uv[2*c])*edge)));
                const v=Math.max(0,Math.min(edge-1,Math.floor((wa*uv[2*a+1]+wb*uv[2*b+1]+wc*uv[2*c+1])*edge)));
                const texel=4*(v*edge+u),diffuse=wa*light[a]+wb*light[b]+wc*light[c];
                for(let j=0;j<3;j++)rgb[3*k+j]=Math.round(texture[texel+j]*diffuse);
            }
        }
        fs.writeFileSync(1,rgb);
    }
}else throw Error('expected simplify or render');
