// Included inside Ui::Impl. Leave the optical center open on the caller's actual field.
void graphicsLink(Box b){
 button(b,Glyph::Sliders,"Graphics options",UiCmd::Graphics,0,"F5: display pixels, lighting, detail and frame rate");
 fill({b.x,b.y,3,b.h},teal);
 Box shortcut{b.x+b.w-43,b.y+(b.h-22)*.5f,32,22};outline(shortcut,edge);
 text(shortcut,"F5",Code,teal,1);
}
void graphicsSwitch(Box b,S title,UiCmd cmd,bool on,S hint,S shortcut={}){
 key(b);
 text({b.x+12,b.y,b.w-133,b.h},title,Bold);
 text({b.x+b.w-116,b.y,32,b.h},shortcut,Code,secondary,1);
 text({b.x+b.w-80,b.y,34,b.h},on?"ON":"OFF",Code,on?teal:secondary,1);
 const Box track{b.x+b.w-41,b.y+(b.h-14)*.5f,29,14};
 fill(track,on?activeKey:deep);outline(track,on?teal:edge);
 fill({track.x+(on?16:3),track.y+3,10,8},on?teal:secondary);
 area(b,cmd,0,hint);
}
void graphics(const View& v){
 constexpr float lw=376,rw=320,ph=506,w=lw-36,r=rw-36;
 const float x=std::max(m,(W-1340)*.5f),rx=W-x-rw,a=x+18,b=rx+18,top=(H-ph-76)*.5f,y=top+76;
 const bool native=v.sampling==0,setup=v.screen==Screen::Setup;
 area({0,0,W,H});
 shadeEdge(x+lw+72);shadeEdge(x+rw+72,true);
 Box image{x+lw+14,y,rx-x-lw-28,ph};
 brackets(image,18,shadow,4,.5f);brackets(image,17,paper,1.5f,.8f);
 panel({x,top,lw,66});insignia(a+19,top+33,20);
 text({a+55,top+7,w-55,18},setup?"FIELDGLASS   /   SKIRMISH ATLAS":"FIELDGLASS   /   MATCH PAUSED",Code,setup?teal:amber);
 text({a+54,top+23,w-54,37},"Graphics options",Title);
 panel({rx,top,rw,66});
 text({b,top+9,151,18},v.fullscreen?"FULLSCREEN":"WINDOWED",Code,secondary);
 text({b,top+27,151,29},print("%d × %d",v.width,v.height),Lead);
 line(b+154,top+12,b+154,top+54,rule);
 text({b+161,top+9,r-161,18},native?"DISPLAY PIXELS":v.sampling<0?"RECONSTRUCTED":"SUPERSAMPLED",Code,secondary,2);
 text({b+161,top+27,r-161,29},native?"Native 1:1":samplingLabel(v.sampling),Bold,teal,2);

 panel({x,y,lw,ph});
 text({a,y+12,168,18},"PIXEL SAMPLING",Code,teal);
 text({a+168,y+12,w-168,18},v.nativeOnly?"NATIVE ONLY":"F4   CYCLE",Code,secondary,2);
 const Box direct{a,y+36,w,36};key(direct,native);
 glyph(Glyph::Frame,a+11,y+44,20,native?teal:secondary);
 text({a+41,y+35,124,36},"Native 1:1",Bold,native?teal:paper);
 text({a+167,y+35,w-179,36},"No reconstruction",Small,secondary,2);
 area(direct,UiCmd::PixelMode,0,"Draw every world pixel at display resolution");
 text({a,y+78,w,17},"RECONSTRUCTED TERRAIN",Code,secondary);
 constexpr int presets[]={-2,-1,-3,1,2};
 text({a,y+136,w,17},"SUPERSAMPLING",Code,secondary);
 for(int i=0;i<5;++i){
  const int mode=presets[i];const bool low=mode<0;
  const float step=(w+4)/(low?3:2);
  chip({a+step*(low?i:i-3),y+(low?97:155),step-4,32},samplingLabel(mode),UiCmd::PixelMode,mode,v.sampling==mode,
       v.nativeOnly?"Software rendering supports native pixels only":low?"Reconstruct terrain from fewer samples. Units and HUD stay at display resolution.":"Render above display resolution and downsample for finer edges.",!v.nativeOnly);
 }
 line(a,y+201,a+w,y+201,rule);
 text({a,y+211,w,18},"NATIVE LIGHTING",Code,native?teal:secondary);
 constexpr const char* lighting[]={"Fast","High","Cinematic"};
 constexpr const char* description[]={"Fastest lighting at full resolution.","High detail for real-time play.","Full trace per pixel. Highest GPU cost."};
 const float lightStep=(w+4)/3;
 for(int i=0;i<3;++i)
  chip({a+i*lightStep,y+235,lightStep-4,32},lighting[i],UiCmd::NativeLighting,i,native&&v.nativeLighting==i,
       native?description[i]:"Select Native 1:1 to adjust lighting",native);
 text({a,y+271,w,23},native?description[v.nativeLighting]:"Select Native 1:1 to adjust lighting.",Body,native?secondary:amber);
 line(a,y+303,a+w,y+303,rule);
 text({a,y+313,w,18},"FIELD DETAIL",Code,teal);
 auto detail=[&](float dy,S name,UiCmd cmd,int current,S hint){
  text({a,y+dy,145,32},name,Bold);
  constexpr const char* steps[]={"Off","Reduced","Full"};
  constexpr float step=(w-146+4)/3;
  for(int i=0;i<3;++i)chip({a+146+i*step,y+dy,step-4,32},steps[i],cmd,i,current==i,hint);
 };
 detail(337,"Ground vegetation",UiCmd::Vegetation,v.vegetation,"Change the density of low foliage without affecting cover");
 detail(377,"Precipitation",UiCmd::Precipitation,v.precipitation,"Change visible rain and snow, not the weather or ground conditions");
 graphicsSwitch({a,y+417,w,32},"Shadows",UiCmd::Shadows,v.shadows,"Toggle terrain and structure shadows");
 graphicsSwitch({a,y+457,w,32},"Contact shading",UiCmd::ContactShadows,v.contactShadows,"Shade nearby surfaces where objects meet");

 panel({rx,y,rw,ph});
 text({b,y+12,r,18},"PRESENTATION",Code,teal);
 graphicsSwitch({b,y+36,r,37},"Fullscreen",UiCmd::Fullscreen,v.fullscreen,"Use borderless fullscreen on this monitor or restore the window","F11");
 graphicsSwitch({b,y+81,r,37},"VSync",UiCmd::SyncDisplay,v.verticalSync,"Synchronize gameplay to the display refresh rate","F6");
 graphicsSwitch({b,y+126,r,37},"FPS counter",UiCmd::ShowFps,v.showFps,"Show live frame rate and frame time on the battle HUD");
 line(b,y+178,b+r,y+178,rule);
 text({b,y+189,r,18},"GAMEPLAY FRAME LIMIT   /   FPS",Code,teal);
 constexpr float capStep=(r+4)/4;
 for(int i=0;i<int(FrameLimits.size());++i){
  const int cap=FrameLimits[i];
  chip({b+i%4*capStep,y+214+i/4*38,capStep-4,32},cap?print("%d",cap):"Unlocked",UiCmd::FrameLimit,cap,v.frameLimit==cap);
 }
 text({b,y+294,r,21},v.verticalSync?"VSync can limit FPS to display refresh.":v.frameLimit?"The limiter caps active gameplay.":"No frame cap during active play.",Body,secondary);
 text({b,y+315,r,21},"Menus always sync to the display.",Body,secondary);
 line(b,y+348,b+r,y+348,rule);
 if(v.graphicsSaveFailed){
  text({b,y+355,r,21},"Cannot save beside the game.",Body,danger);
  text({b,y+376,r,21},"Changes apply this session only.",Body,paper);
 }else{
  text({b,y+355,r,21},"Changes apply immediately.",Body,paper);
  text({b,y+376,r,21},"F5 or Esc returns to the previous view.",Small,secondary);
 }
 button({b,y+405,r,36},Glyph::Reset,"Restore defaults",UiCmd::GraphicsDefaults,0,"Restore Native 1:1, High lighting and default window and display settings");
 button({b,y+449,r,40},setup?Glyph::Atlas:v.screen==Screen::Pause?Glyph::Pause:Glyph::Play,
        setup?"Back to setup":v.screen==Screen::Pause?"Back to pause":"Resume field",UiCmd::Graphics,0,{},true);
 Box esc{b+r-53,y+458,41,22};outline(esc,deep,1,.6f);text(esc,"ESC",Code,deep,1);
}
