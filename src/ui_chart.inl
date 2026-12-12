static constexpr int N=128;
std::array<Color,N*N> chartLand{},chartPixels{};std::array<uint8_t,N*N> chartSeen{};
uint64_t chartGeneration=~uint64_t(0);int chartSize=0;float chartAt=-1,chartTime=-1;
const World* chartSource=nullptr;bool chartPreview=false;
static Color tint(Color col,float v){auto c=[&](int shift){return uint32_t(std::clamp(float((col>>shift)&255)*v,0.f,255.f))<<shift;};return c(16)|c(8)|c(0);}
static Color chartMat(Mat mat){
 switch(mat){
 case Mat::Air:return 0x233944;case Mat::Water:return 0x277fa9;case Mat::Ice:return 0xc0dfe6;
 case Mat::Grass:return 0x719c94;case Mat::Leaf:return 0x476e70;case Mat::Wood:return 0x927c65;
 case Mat::Sand:return 0xc6bfa4;case Mat::Soil:return 0x9f9177;case Mat::Clay:return 0xb29d84;
 case Mat::Asphalt:return 0x405362;case Mat::Brick:return 0xa69385;case Mat::Concrete:return 0xb5baba;
 case Mat::Glass:case Mat::Steel:return 0x91a5ac;case Mat::Bedrock:case Mat::Rock:return 0x89959d;
 case Mat::Char:return 0x544b4d;default:return 0x879198;
 }
}
static Color surveyInk(Color land){
 unsigned lum=(54*((land>>16)&255)+183*((land>>8)&255)+19*(land&255))>>8;
 return ((3+(lum*32>>7))<<16)|((13+(lum*51>>7))<<8)|(25+(lum*69>>7));
}
// Row zero is north (-Z): camera yaw zero looks down this map with +X on the right.
static V2 chartSample(int i,int j,int size){return {(i+.5f)*size/N,(j+.5f)*size/N};}
bool updateChart(const Game& g,const View& v){
 const int n=g.world.size;
 const bool newSheet=chartSource!=&g.world||chartSize!=n||chartGeneration!=g.world.generation;
 const bool preview=v.screen==Screen::Setup;
 const bool reset=newSheet||g.time<chartTime||preview!=chartPreview;
 if(reset){chartSeen.fill(0);chartSource=&g.world;chartPreview=preview;}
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
 chartTime=g.time;
 // The briefing shows the immutable civilian survey, not the live visibility layer.
 if(preview){
  if(!reset)return false;
  for(int k=0;k<N*N;++k)chartPixels[k]=surveyInk(chartLand[k])|0xff000000u;
  return true;
 }
 if(!reset&&v.realTime>=chartAt&&v.realTime-chartAt<.35f)return false;
 chartAt=v.realTime;bool changed=false;
 for(int j=0;j<N;++j)for(int i=0;i<N;++i){V2 p=chartSample(i,j,n);int k=j*N+i;bool visible=g.visibleTo(0,p);
  if(visible)chartSeen[k]=1;else if(!chartSeen[k]&&!reset)continue;
  Color col=visible?chartLand[k]:(chartSeen[k]?tint(chartLand[k],.69f):surveyInk(chartLand[k]));
  if(visible&&g.world.surface.size()==size_t(n*n)){auto& surf=g.world.surface[int(p.z)*n+int(p.x)];if(surf.fire>.20f)col=0xcb9169;else if(surf.snow>.45f)col=0xb9c7bc;}
  col|=0xff000000u;if(chartPixels[k]!=col){chartPixels[k]=col;changed=true;}
 }
 return changed;
}
void mapBackdrop(const Game& g,const View& v,Box chart){
 const bool changed=updateChart(g,v);constexpr UINT32 pitch=UINT32(N*sizeof(Color));
 if(!chartImage){
  auto bp=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE));
  targetResult(rt->CreateBitmap(D2D1::SizeU(N,N),chartPixels.data(),pitch,bp,chartImage.GetAddressOf()));
 }else if(changed&&FAILED(targetResult(chartImage->CopyFromMemory(nullptr,chartPixels.data(),pitch))))chartImage.Reset();
 if(chartImage)rt->DrawBitmap(chartImage.Get(),rect(chart),1.f,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
 for(int i=1;i<8;++i){
  const float dx=chart.w*i/8,dy=chart.h*i/8;
  if(i%2==0){
   line(chart.x+dx,chart.y,chart.x+dx,chart.y+chart.h,teal,1,.21f);
   line(chart.x,chart.y+dy,chart.x+chart.w,chart.y+dy,teal,1,.21f);
  }
  const float tick=i%2?2.f:4.f;
  for(int side:{0,1}){
   const float x=chart.x+chart.w*side,y=chart.y+chart.h*side,d=side?-tick:tick;
   line(chart.x+dx,y,chart.x+dx,y+d,paper,1,.66f);
   line(x,chart.y+dy,x+d,chart.y+dy,paper,1,.66f);
  }
 }
 outline(inset(chart,-.5f),rule);
 brackets(inset(chart,-1.f),6,teal,1.5f);
}
void spaceportMarks(Pixel pad,Pixel works){
 line(pad.x,pad.y,works.x,works.y,shadow,3);
 line(pad.x,pad.y,works.x,works.y,amber,1.5f);
 outline({works.x-2.4f,works.y-2.4f,4.8f,4.8f},amber,1.5f);
 line(pad.x,pad.y-4,pad.x,pad.y+4,amber,1.3f);line(pad.x-4,pad.y,pad.x+4,pad.y,amber,1.3f);
}
void chart(const Game& g,const View& v,Box box){
 panel(box);
 const Box chart{box.x+9,box.y+28,box.w-18,box.w-18};
 glyph(Glyph::Atlas,chart.x,box.y+7,14,teal);
 text({chart.x+20,box.y+5,box.w-64,19},"FIELD CHART",Code,paper);
 const float nx=chart.x+chart.w-5,ny=box.y+14;
 text({nx-19,ny-9,12,18},"N",Code,teal);
 line(nx,ny+5,nx,ny-5,teal,1.5f);line(nx-4,ny,nx,ny-5,teal,1.5f);line(nx+4,ny,nx,ny-5,teal,1.5f);
 int n=g.world.size;
 if(n>0){
  mapBackdrop(g,v,chart);
  rt->PushAxisAlignedClip(rect(chart),D2D1_ANTIALIAS_MODE_ALIASED);
  auto locate=[&](V2 p){return Pixel{chart.x+chart.w*p.x/n,chart.y+chart.h*p.z/n};};
  for(const auto& site:g.sectors){auto p=locate(site.pos);bool seen=g.visibleTo(0,site.pos);Color c=site.team==myTeam(g)?teal:(seen&&site.team>=0?amber:paper);ellipse(p.x,p.y,4.3f,4.3f,shadow,2.8f);ellipse(p.x,p.y,4.3f,4.3f,c,1.1f);}
  spaceportMarks(locate(g.map.launchPad),locate(g.map.satelliteWorks));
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
  for(int i=0;i<4;++i){
   auto a=loop[i],b=loop[(i+1)%4];
   line(a.x,a.y,b.x,b.y,shadow,3,.95f);line(a.x,a.y,b.x,b.y,paper,1.25f);
  }
  // At portrait zoom the footprint can be subpixel. Keep a visible nose on
  // its forward edge, derived from the same basis as the camera projection.
  const Pixel mid=locate(xz(v.camera.center));
  const V2 nose=norm(xz(v.camera.up())),wing=xz(v.camera.right());
  const float arm=std::max(5.f,chart.h*v.camera.span/(2*n*std::sin(v.camera.elevation)));
  // Translate only the chevron at a boundary; leave the footprint registered.
  const V2 edgePoint=V2{mid.x,mid.y}+nose*arm;
  const V2 base{std::clamp(edgePoint.x,chart.x+6,chart.x+chart.w-6),
                std::clamp(edgePoint.z,chart.y+6,chart.y+chart.h-6)};
  const V2 tip=base+nose*4.f;
  for(float sign:{-1.f,1.f}){
   const auto tail=base+wing*(sign*3.5f);
   line(tail.x,tail.z,tip.x,tip.z,shadow,3.5f);line(tail.x,tail.z,tip.x,tip.z,teal,1.8f);
  }
  rt->PopAxisAlignedClip();
  area(chart,UiCmd::MapJump,0,"Click or drag on the chart to move the camera");
 }
 if(chart.has(cx,cy))brackets(inset(chart,-1.f),10,paper,2);
 const int minute=int(solarHour(g.presentationTime(),g.config.startHour)*60.f)%1440;
 text({chart.x,chart.y+chart.h+4,80,17},print("LOCAL %02d:%02d",minute/60,minute%60),Micro,paper);
 text({chart.x+80,chart.y+chart.h+4,chart.w-80,17},"DRAG TO PAN",Micro,secondary,2);
}
