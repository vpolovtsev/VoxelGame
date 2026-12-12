// One live top-down framebuffer, unchanged physical soil on both sides of
// each A/B. Captures are read and removed immediately on the executable drive.
void receiverProof(std::ostream& out){
 Game g;auto& w=g.world;constexpr int n=40;w.reset(n);w.fillTerrain(std::vector<Tile>(n*n,{2,Mat::Clay}));
 const V2 lip{11.9375f,13.0625f},ramp{14.0625f,13.0625f},shore{12.482f,16.008f};
 for(int z=100;z<112;++z)for(int x=109;x<122;++x)w.terrainColumn(x,z,2.f+.1875f*std::clamp(z-104,-2,2),Mat::Clay);
 for(int z=124;z<137;++z)for(int x=100;x<109;++x)w.terrainColumn(x,z,2,Mat::Water);
 w.freezeSurvey();Config c;c.climate=Climate::Clear;MapInfo info;info.starts={{6,6},{34,34}};info.nodes={{20,21}};info.launchPad={24,21};info.satelliteWorks={21,25};g.deploy(c,std::move(info));
 // Real excavated two-course face beside the surviving upper cap.
 for(int z=100;z<111;++z)for(int x=96;x<101;++x){w.set(x,15,z,Mat::Air);w.set(x,14,z,Mat::Air);}
 auto pair=[&](V2 p){Wheelpaths roll{};V2 start=p+V2{.353f,.556f-.175f};g.surfaceMarks.vehicleStep(w,Kind::Tank,Faction::NATO,roll,start,start+V2{0,.18f},0,0,-1,.1f);};
 auto local=[&](V2 p){int count=0;g.surfaceMarks.visit(w,p-V2{.004f,.004f},p+V2{.004f,.004f},[&](const auto&){++count;});return count;};
 for(V2 p:{lip,ramp,shore}){pair(p);need(g.visibleTo(0,p)&&local(p)==1,"Missing observed real track on controlled ramp/lip/water margin");}
 out<<"  Native receiver fixture: driven pads grounded on the bank, ramp, and dry shoreline.\n";
 w.effects.clear();g.units.clear();g.buildings.clear();
 int width=192,height=160;struct Window{HWND h;~Window(){if(h)DestroyWindow(h);}} win{CreateWindowExW(0,L"STATIC",L"Fine terrain receivers",WS_OVERLAPPEDWINDOW,0,0,width,height,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr)};
 need(win.h!=nullptr,"Cannot create receiver-proof window");Renderer renderer;std::string err;if(!renderer.init(win.h,width,height,err))throw std::runtime_error(err);
 out<<"  192x160 receiver A/B on "<<renderer.adapter()<<".\n";
 View v;v.width=width;v.height=height;v.sampling=0;v.shadows=false;v.screen=Screen::Battle;v.cleanView=true;auto& cam=v.camera;cam.yaw=0;cam.elevation=Pi*.5f;
 struct Temp{std::filesystem::path file;~Temp(){std::error_code e;std::filesystem::remove(file,e);}} tmp{std::filesystem::current_path()/(".receiver-proof-"+std::to_string(GetCurrentProcessId())+".bmp")};
 auto frame=[&](){renderer.draw(g,v,0);need(renderer.capture(tmp.file.wstring()),"Cannot read receiver framebuffer");w.acknowledge();std::ifstream f(tmp.file,std::ios::binary);BITMAPFILEHEADER b{};f.read(reinterpret_cast<char*>(&b),sizeof(b));f.seekg(b.bfOffBits);std::vector<uint32_t> image(width*height);f.read(reinterpret_cast<char*>(image.data()),image.size()*4);need(bool(f),"Incomplete receiver framebuffer");return image;};
 auto difference=[&](V2 p,float pitch,auto&& sample){cam.center={p.x,w.terrainSupport(p),p.z};cam.span=pitch*height;auto marked=frame();auto saved=std::move(g.surfaceMarks);g.surfaceMarks={};auto control=frame();g.surfaceMarks=std::move(saved);
  for(int y=0,i=0;y<height;++y)for(int x=0;x<width;++x,++i){auto ray=cam.ray(x+.5f,y+.5f,width,height);V2 q=xz(ray.origin+ray.dir*((2-ray.origin.y)/ray.dir.y));auto a=marked[i],b=control[i];int d=0;for(int k=0;k<3;++k){d=std::max(d,std::abs(int(a&255)-int(b&255)));a>>=8;b>>=8;}sample(q,d);}
 };
 int bank=0,highToe=0,dry=0,water=0,roof=0;
 difference(lip,.002f,[&](V2 q,int d){if(q.x>11.90f&&q.x<11.985f&&std::abs(q.z-lip.z)<.075f&&d>=3)++bank;});
 int face=0,faceSamples=0;cam.yaw=Pi*.5f;cam.elevation=.38f;
 difference({12.03f,lip.z},.003f,[&](V2 q,int d){
  if(std::abs(q.z-lip.z)>.067f)return;V3 back=cam.back();
  auto h=w.castView({V3{q.x,2,q.z}+back*.65f,back*(-1)},1.6f,false,g.air,g.config.biome,0);
  if(h.hit&&h.point.x>11.96f&&h.point.x<12.04f&&h.point.y>1.82f&&h.point.y<1.94f&&std::abs(h.normal.y)<.19f){++faceSamples;if(d)++face;}
 });
 cam.yaw=0;cam.elevation=Pi*.5f;
 difference(ramp,.0017f,[&](V2 q,int d){if(std::abs(q.x-ramp.x)<.05f&&q.z>ramp.z&&w.terrainSupport(q)>w.terrainSupport(ramp)+.108f&&d>=3)++highToe;});
 // Slab covers only the southern end. It is not the soil receiving this pad.
 for(int z=125;z<128;++z)for(int x=97;x<=101;++x)w.set(x,19,z,Mat::Wood);
 int roofSamples=0;
 difference(shore,.0018f,[&](V2 q,int d){
  if(std::abs(q.z-shore.z)>.082f||std::abs(q.x-shore.x)>.066f)return;
  // The rounded slab's silhouette is not the edge of its voxel box. Count
  // only rays landing fully on the board; exposed soil at the edge is valid.
  if(q.z<15.978f){auto hit=w.castView({{q.x,3,q.z},{0,-1,0}},2,false,g.air,g.config.biome,0);
   if(hit.hit&&hit.material==Mat::Wood&&hit.normal.y>.7f){++roofSamples;if(d)++roof;}}
  if(q.z>16.006f){if(q.x>12.503f&&d)++water;else if(q.x<12.497f&&d>=3)++dry;}
 });
 // Filtering must fade a boot narrower than half a pixel regardless of pixel
 // phase, but preserve the same actual boot when it has a few pixels to span.
 g.surfaceMarks={};MemberPose a{{15,15},2,0,0,1,0},b=a;b.pos.z+=.80f;b.travelPhase+=.80f;g.surfaceMarks.memberStep(w,7,Kind::Rifle,0,a,b,-1,.1f);V2 heel{};int boots=0;
 g.surfaceMarks.visit(w,{14,14},{17,17},[&](const SurfaceMark& m){heel=m.pos;++boots;});need(boots>0,"Missing moving boot for pixel-pitch proof");
 int nearPixels=0,farPeak=0;difference(heel,.010f,[&](V2 q,int d){if(len(q-heel)<.085f&&d>=3)++nearPixels;});
 for(float phase:{-.096f,0.f,.091f})difference(heel+V2{phase,phase},.20f,[&](V2 q,int d){if(len(q-heel)<1.5f)farPeak=std::max(farPeak,d);});
 out<<"  Live mark A/B pixels: two-course bank="<<bank<<", vertical face="<<face<<'/'<<faceSamples<<", ramp toe >.108 above centre="<<highToe<<", dry shore="<<dry<<", water="<<water<<", roof="<<roof<<'/'<<roofSamples<<", resolved boot="<<nearPixels<<", subpixel boot peak delta="<<farPeak<<".\n";
 need(bank>=12&&faceSamples>=40&&!face&&highToe>=5&&dry>=12&&!water&&roofSamples>64&&!roof&&nearPixels>=8&&!farPeak,"Receiver mismatch on bank, inclined pad, wet/roof margin or projected sole size");
 // A single live pixel in the bottom-right compute tile. Move the same
 // boot onto that ray: a dropped lane or a stale dispatch extent misses it.
 v.width=++width;v.height=++height;
 if(!renderer.resize(width,height,err))throw std::runtime_error(err);
 constexpr float pitch=.006f;
 cam.center={heel.x,2,heel.z};cam.span=pitch*height;
 auto edge=cam.ray(width-.5f,height-.5f,width,height);
 V2 corner=xz(edge.origin+edge.dir*((2-edge.origin.y)/edge.dir.y));
 for(int lighting:{0,1}){
  v.nativeLighting=lighting;bool printed=false;
  difference(heel+(heel-corner),pitch,[&](V2 q,int delta){if(len(q-heel)<pitch*.25f&&delta>=3)printed=true;});
  need(printed,"Last pixel lost its boot impression after an odd-size native resize");
 }
 out<<"  Native Fast and High: live boot at the last pixel of "<<width<<'x'<<height<<" after resize.\n";
 // Press another hundred times; coarser material and height may change, the
 // one original shoe must neither disappear nor multiply. Then re-pave its
 // actual fine column to identical material/altitude. Only its print goes.
 int before=local(heel);V2 other{};g.surfaceMarks.visit(w,{14,14},{17,17},[&](const auto& m){if(len(m.pos-heel)>.25f)other=m.pos;});need(other.x>0,"Missing neighbouring control shoe");
 for(int i=0;i<100;++i)w.pressContact(heel,0,.073f,.091f,true);need(local(heel)==before&&local(other)==1,"Repeated tread pressure erased or duplicated existing footprints");
 int x=int(heel.x*8),z=int(heel.z*8),y=int(w.ground(heel)*8)-1;Mat coat=w.get(x,y,z);float h=w.terrainSupport(heel);w.set(x,y,z,Mat::Air);w.set(x,y,z,coat);
 need(w.terrainSupport(heel)==h&&w.get(x,y,z)==coat&&!local(heel)&&local(other)==1,"Same-height, same-material re-paving resurrected a contact or cleared a neighbouring print");
 w.impact({other.x,w.terrainSupport(other),other.z},{0,-1,0},1.5f,Blow::Blast,73);need(!local(other),"Excavated substrate retained its old shoe");
 out<<"  100 later pressures: exactly one original shoe; same-height/material repaving removed only that shoe; crater removed its neighbour.\n";
}
