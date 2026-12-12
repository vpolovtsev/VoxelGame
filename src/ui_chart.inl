static constexpr int N=128;
std::array<Color,N*N> chartLand{},chartPixels{};std::array<uint8_t,N*N> chartSeen{};
uint64_t chartGeneration=~uint64_t(0);int chartSize=0;float chartAt=-1,chartTime=-1;
static Color tint(Color col,float v){auto c=[&](int shift){return uint32_t(std::clamp(float((col>>shift)&255)*v,0.f,255.f))<<shift;};return c(16)|c(8)|c(0);}
static Color chartMat(Mat mat){
 switch(mat){
 case Mat::Air:return 0x2d3b3c;case Mat::Water:return 0x497984;case Mat::Ice:return 0xb3c9c2;
 case Mat::Grass:return 0x829273;case Mat::Leaf:return 0x435f50;case Mat::Wood:return 0x8e7759;
 case Mat::Sand:return 0xc8b18b;case Mat::Soil:return 0x9a8e6c;case Mat::Clay:return 0xab9276;
 case Mat::Asphalt:return 0x4c5556;case Mat::Brick:return 0xaf8d79;case Mat::Concrete:return 0xb6b3a5;
 case Mat::Glass:case Mat::Steel:return 0x91a5a5;case Mat::Bedrock:case Mat::Rock:return 0x969e92;
 case Mat::Char:return 0x554c44;default:return 0x8e9484;
 }
}
static Color surveyInk(Color land){
 unsigned lum=(54*((land>>16)&255)+183*((land>>8)&255)+19*(land&255))>>8;
 return ((6+(lum*55>>7))<<16)|((13+(lum*60>>7))<<8)|(17+(lum*54>>7));
}
// Row zero is north (-Z): camera yaw zero looks down this map with +X on the right.
static V2 chartSample(int i,int j,int size){return {(i+.5f)*size/N,(j+.5f)*size/N};}
bool updateChart(const Game& g,const View& v){
 int n=g.world.size;bool newSheet=chartSize!=n||chartGeneration!=g.world.generation;
 bool reset=newSheet||g.time<chartTime;if(reset)chartSeen.fill(0);
 if(newSheet){
  chartSize=n;chartGeneration=g.world.generation;std::array<int,N> north{};
  // A chart pixel now covers a city block. Filter four points from the
  // immutable survey once; individual roofs don't turn into giant squares.
  const float quarter=.25f*float(n)/N;
  for(int j=0;j<N;++j){int west=0;for(int i=0;i<N;++i){
   V2 p=chartSample(i,j,n);int sum=0,red=0,green=0,blue=0;
   for(float dz:{-quarter,quarter})for(float dx:{-quarter,quarter}){
    auto hit=g.world.castSurvey({{p.x+dx,WorldHeight+1.f,p.z+dz},{0,-1,0}},WorldHeight+2.f);
    Color c=chartMat(hit.material);red+=(c>>16)&255;green+=(c>>8)&255;blue+=c&255;
    sum+=int(std::lround(hit.point.y/Pitch));
   }
   int h=(sum+2)/4,prev=i?west:h,back=j?north[i]:h;
   float slope=std::clamp((h-prev+h-back)*.021f,-.25f,.18f);float contour=prev/6!=h/6||back/6!=h/6?-.09f:0.f;
   chartLand[j*N+i]=tint(((red/4)<<16)|((green/4)<<8)|(blue/4),.92f+slope+contour);west=north[i]=h;
  }}
 }
 chartTime=g.time;if(!reset&&v.realTime>=chartAt&&v.realTime-chartAt<.35f)return false;chartAt=v.realTime;bool changed=false;
 for(int j=0;j<N;++j)for(int i=0;i<N;++i){V2 p=chartSample(i,j,n);int k=j*N+i;bool visible=g.visibleTo(0,p);
  if(visible)chartSeen[k]=1;else if(!chartSeen[k]&&!reset)continue;
  Color col=visible?chartLand[k]:(chartSeen[k]?tint(chartLand[k],.69f):surveyInk(chartLand[k]));
  if(visible&&g.world.surface.size()==size_t(n*n)){auto& surf=g.world.surface[int(p.z)*n+int(p.x)];if(surf.fire>.20f)col=0xcb9169;else if(surf.snow>.45f)col=0xb9c7bc;}
  col|=0xff000000u;if(chartPixels[k]!=col){chartPixels[k]=col;changed=true;}
 }
 return changed;
}
void chart(const Game& g,const View& v,Box box){
 panel(box,teal);Box chart{box.x+8,box.y+27,box.w-16,box.w-16};text({chart.x,box.y+5,box.w-48,17},"FIELD CHART",Code,teal);text({box.x+box.w-33,box.y+4,16,18},"N",Code,secondary);float nx=box.x+box.w-13,ny=box.y+12;line(nx,ny+4,nx,ny-4,secondary);line(nx-2,ny-1,nx,ny-4,secondary);line(nx+2,ny-1,nx,ny-4,secondary);
 fill(chart,card);int n=g.world.size;
 if(n>0){bool changed=updateChart(g,v);constexpr UINT32 pitch=UINT32(N*sizeof(Color));
  if(!chartImage){auto bp=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE));
   targetResult(rt->CreateBitmap(D2D1::SizeU(N,N),chartPixels.data(),pitch,bp,chartImage.GetAddressOf()));
  }else if(changed&&FAILED(targetResult(chartImage->CopyFromMemory(nullptr,chartPixels.data(),pitch))))chartImage.Reset();
  if(chartImage)rt->DrawBitmap(chartImage.Get(),rect(chart),1.f,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
  rt->PushAxisAlignedClip(rect(chart),D2D1_ANTIALIAS_MODE_ALIASED);
  auto locate=[&](V2 p){return Pixel{chart.x+chart.w*p.x/n,chart.y+chart.h*p.z/n};};
  for(int i=1;i<4;++i){line(chart.x+chart.w*i*.25f,chart.y,chart.x+chart.w*i*.25f,chart.y+chart.h,paper,.7f,.16f);line(chart.x,chart.y+chart.h*i*.25f,chart.x+chart.w,chart.y+chart.h*i*.25f,paper,.7f,.16f);}
  for(const auto& site:g.sectors){auto p=locate(site.pos);bool seen=g.visibleTo(0,site.pos);Color c=site.team==myTeam(g)?teal:(seen&&site.team>=0?amber:paper);ellipse(p.x,p.y,4.3f,4.3f,shadow,2.8f);ellipse(p.x,p.y,4.3f,4.3f,c,1.1f);}
  auto pad=locate(g.map.launchPad),works=locate(g.map.satelliteWorks);
  line(pad.x,pad.y,works.x,works.y,amber,1);outline({works.x-2.4f,works.y-2.4f,4.8f,4.8f},amber,1.5f);
  line(pad.x,pad.y-4,pad.x,pad.y+4,amber,1.3f);line(pad.x-4,pad.y,pad.x+4,pad.y,amber,1.3f);
  if(cargoExposed(g.orbit)){
   auto s=freight::sample(g,g.presentationTime());if(freight::visible(g,0,s)){auto p=locate(s.cargo);diamond(p.x,p.y,3,ownerColor(g,g.orbit.owner),1.5f);}
  }
  for(const auto& b:g.buildings)if(b.health>0&&(friendly(g,b.owner)||g.visibleTo(0,b.pos))){auto p=locate(b.pos);ownership(p.x,p.y,g,b.owner,b.kind==Build::HQ?3.f:2.3f);line(p.x-3,p.y+4,p.x+3,p.y+4,ownerColor(g,b.owner),1.2f);}
  for(const auto& u:g.units){
   if(u.hp<=0)continue;
   const auto pose=g.pose(u);if(!g.presentVisible(0,u,pose))continue;
   auto p=locate(pose.pos);ownership(p.x,p.y,g,u.owner,1.7f);
  }
  std::array<Pixel,4> loop{};for(int i=0;i<4;++i){auto ray=v.camera.ray(i==0||i==3?0.f:float(v.width),i<2?0.f:float(v.height),v.width,v.height);float t=(v.camera.center.y-ray.origin.y)/ray.dir.y;loop[i]=locate(xz(ray.origin+ray.dir*t));}
  for(int i=0;i<4;++i){auto a=loop[i],b=loop[(i+1)%4];line(a.x,a.y,b.x,b.y,shadow,2.3f,.8f);line(a.x,a.y,b.x,b.y,paper,1,.95f);}rt->PopAxisAlignedClip();area(chart,UiCmd::MapJump,0,"Click or drag on the chart to move the camera");
 }
 outline(inset(chart,.5f),rule);
 const int minute=int(solarHour(g.presentationTime(),g.config.startHour)*60.f)%1440;
 text({chart.x,chart.y+chart.h+3,77,17},print("LOCAL  %02d:%02d",minute/60,minute%60),Micro,paper);
 text({chart.x+79,chart.y+chart.h+3,chart.w-79,17},"DRAG TO PAN",Micro,secondary,2);
}
