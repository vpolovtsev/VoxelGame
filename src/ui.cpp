#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <dwrite_1.h>
#include <wrl/client.h>
#include "front.hpp"
#include "freight_pose.hpp"
#include "unit_display.hpp"
#include "solar.hpp"
#include <cstdio>
#include <functional>
#include <initializer_list>
#include <string_view>
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "d2d1.lib")

namespace vf {
namespace {
using Microsoft::WRL::ComPtr;
using S = std::string_view;
using Color = uint32_t;
constexpr Color ink=0x081320, ink2=0x101e2f, card=0x192e45, rule=0x36526c,
 paper=0xeff8ff, secondary=0xadc3da, teal=0x68e1ff, amber=0xffbf61, danger=0xff907c,
 deep=0x06101e, shadow=0x01060e, edge=0x55748e, activeKey=0x144762;
struct Box {
 float x,y,w,h;
 bool has(float a,float b) const {return a>=x && b>=y && a<x+w && b<y+h;}
};
Box inset(Box r,float a){return {r.x+a,r.y+a,r.w-a*2,r.h-a*2};}
template<class... T> std::string print(const char* pattern,T... args){char b[256];int n=std::snprintf(b,sizeof b,pattern,args...);return n<0?std::string():std::string(b,std::min<size_t>(size_t(n),sizeof(b)-1));}
std::string clockText(float time){int t=std::max(0,int(time));return t>=3600?print("%d:%02d:%02d",t/3600,t/60%60,t%60):print("%02d:%02d",t/60,t%60);}
enum Face {Micro,Code,Small,Body,Bold,Lead,Title,Display,Notice,FaceCount};
enum class Glyph {Atlas,Frame,Pointer,Orbit,Engineer,Dice,Next,Help,Exit,Pause,Play,Sound,Shade,Clock,Rifle,Anti,Tank,Arty,Eye,Wing,FPV,Plane,Rotor,Radio,HQ,Tent,Motor,Hangar,Bunker,Trench,Mine,Wire,Trap,Stop,Attack,Ground,Fit,Link,Rally,Sliders,Reset};
Glyph symbol(Kind k){static constexpr Glyph a[]={Glyph::Rifle,Glyph::Anti,Glyph::Tank,Glyph::Arty,Glyph::Eye,Glyph::Wing,Glyph::FPV,Glyph::Plane,Glyph::Rotor,Glyph::Radio};return a[int(k)];}
Glyph symbol(Build k){static constexpr Glyph a[]={Glyph::HQ,Glyph::Tent,Glyph::Motor,Glyph::Hangar,Glyph::Bunker,Glyph::Trench,Glyph::Mine,Glyph::Wire,Glyph::Trap};return a[int(k)];}
const char* role(Kind k){static constexpr const char* a[]={"Rifle squad","Anti-armor squad","Armor","Artillery","Recon drone","Loiter drone","FPV drone","Fixed wing","Helicopter","Signal jammer"};return a[int(k)];}
struct Region {Box rect{};Intent intent{};std::string hint;};
struct Setting {const wchar_t* family;float size;DWRITE_FONT_WEIGHT weight;};
constexpr Setting types[]={
 {L"Consolas",11.5f,DWRITE_FONT_WEIGHT_NORMAL},{L"Consolas",12.5f,DWRITE_FONT_WEIGHT_BOLD},
 {L"Segoe UI",12.5f,DWRITE_FONT_WEIGHT_SEMI_BOLD},{L"Segoe UI",14,DWRITE_FONT_WEIGHT_NORMAL},
 {L"Bahnschrift",16,DWRITE_FONT_WEIGHT_SEMI_BOLD},{L"Bahnschrift",20,DWRITE_FONT_WEIGHT_SEMI_BOLD},
 {L"Bahnschrift",30,DWRITE_FONT_WEIGHT_SEMI_BOLD},
 {L"Bahnschrift",41,DWRITE_FONT_WEIGHT_BOLD},{L"Segoe UI",13.5f,DWRITE_FONT_WEIGHT_SEMI_BOLD}};
struct Layout {std::string text;int font=-1,w=0,h=0,align=0;uint64_t used=0;ComPtr<IDWriteTextLayout> value;};
}

struct Ui::Impl {
 ComPtr<IDWriteFactory> dw;
 std::array<ComPtr<IDWriteTextFormat>,FaceCount> formats;
 std::array<Layout,640> layouts{};uint64_t frame=0;
 ID2D1RenderTarget* rt=nullptr;ComPtr<ID2D1SolidColorBrush> pigment;
 ComPtr<ID2D1Bitmap> chartImage;
 ComPtr<ID2D1LinearGradientBrush> glass,falloff;
 struct Bezel {Box b{};uint64_t used=0;ComPtr<ID2D1PathGeometry> shape;};
 std::array<Bezel,24> bezels{};
 bool lost=false;
 HRESULT targetResult(HRESULT hr){if(hr==D2DERR_RECREATE_TARGET)lost=true;return hr;}
 Color lastColor=~0u;float lastAlpha=-1,scale=1,W=0,H=0,m=14,cx=0,cy=0;
 std::vector<Region> regions;size_t used=0;Box lastHover{};float hoverSince=0;
 Impl(){
  regions.reserve(100);
  if(FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(dw.GetAddressOf()))))return;
  for(int i=0;i<FaceCount;++i){auto& f=formats[i];auto& v=types[i];
   if(FAILED(dw->CreateTextFormat(v.family,nullptr,v.weight,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,v.size,L"en-US",f.GetAddressOf())))continue;
   f->SetWordWrapping(i==Notice?DWRITE_WORD_WRAPPING_WRAP:DWRITE_WORD_WRAPPING_NO_WRAP);
   f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
   DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};ComPtr<IDWriteInlineObject> dots;
   if(SUCCEEDED(dw->CreateEllipsisTrimmingSign(f.Get(),dots.GetAddressOf())))f->SetTrimming(&trim,dots.Get());
  }
 }
 ID2D1Brush* color(Color c,float a=1){if(c!=lastColor||a!=lastAlpha){pigment->SetColor(D2D1::ColorF(c,a));lastColor=c;lastAlpha=a;}return pigment.Get();}
 D2D1_RECT_F rect(Box r){return D2D1::RectF(r.x,r.y,r.x+r.w,r.y+r.h);}
 void fill(Box r,Color c,float a=1){if(r.w>0 && r.h>0)rt->FillRectangle(rect(r),color(c,a));}
 void outline(Box r,Color c,float width=1,float a=1){rt->DrawRectangle(rect(r),color(c,a),width);}
 void line(float x,float y,float X,float Y,Color c,float thick=1,float a=1){rt->DrawLine(D2D1::Point2F(x,y),D2D1::Point2F(X,Y),color(c,a),thick);}
 void ellipse(float x,float y,float rx,float ry,Color c,float thick=1,float a=1){rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(x,y),rx,ry),color(c,a),thick);}
 void dotAt(float x,float y,float rad,Color c){rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x,y),rad,rad),color(c));}
 void diamond(float x,float y,float r,Color c,float t=1){line(x,y-r,x+r,y,c,t);line(x+r,y,x,y+r,c,t);line(x,y+r,x-r,y,c,t);line(x-r,y,x,y-r,c,t);}
 IDWriteTextLayout* layout(Box r,S s,Face f,int align){
  if(s.empty()||r.w<=0||r.h<=0||!formats[f])return nullptr;
  int w=int(std::round(r.w*4)),h=int(std::round(r.h*4));size_t hash=std::hash<S>{}(s)^(size_t(w)*173u+size_t(h)*233u+unsigned(f)*71u+unsigned(align));
  Layout* row=layouts.data()+(hash%(layouts.size()/4))*4;Layout* e=row;
  for(int i=0;i<4;i++){auto& a=row[i];if(a.font==f && a.align==align && a.w==w && a.h==h && a.text==s){e=&a;break;}if(a.used<e->used)e=&a;}
  if(e->font!=f||e->align!=align||e->w!=w||e->h!=h||e->text!=s){
   wchar_t local[512];int n=MultiByteToWideChar(CP_UTF8,0,s.data(),int(std::min(s.size(),size_t(500))),local,512);if(n<=0)return nullptr;
   e->value.Reset();if(FAILED(dw->CreateTextLayout(local,UINT32(n),formats[f].Get(),w*.25f,h*.25f,e->value.GetAddressOf())))return nullptr;
   if(f==Display){
    ComPtr<IDWriteTextLayout1> spaced;
    if(SUCCEEDED(e->value.As(&spaced)))spaced->SetCharacterSpacing(0,2.f,0,{0,UINT32(n)});
   }
   e->value->SetTextAlignment(align==1?DWRITE_TEXT_ALIGNMENT_CENTER:align==2?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_LEADING);
   e->text.assign(s.data(),s.size());e->w=w;e->h=h;e->font=f;e->align=align;
  }
  e->used=frame;return e->value.Get();
 }
 void text(Box r,S s,Face f=Body,Color c=paper,int align=0){
  if(auto lineLayout=layout(r,s,f,align))rt->DrawTextLayout(D2D1::Point2F(r.x,r.y),lineLayout,color(c),D2D1_DRAW_TEXT_OPTIONS_CLIP);
 }
 Box noticeSize(S s,float maxWidth){
  DWRITE_TEXT_METRICS metrics{};
  if(auto note=layout({0,0,maxWidth-24,140},s,Notice,0))note->GetMetrics(&metrics);
  return {0,0,std::min(maxWidth,std::ceil(metrics.width)+26),std::ceil(metrics.height)+12};
 }
 void brackets(Box b,float len,Color c,float thick=1.5f,float alpha=1){
  for(int i:{-1,1})for(int j:{-1,1}){
   const float x=b.x+(i<0?0:b.w),y=b.y+(j<0?0:b.h);
   line(x,y,x-i*len,y,c,thick,alpha);line(x,y,x,y-j*len,c,thick,alpha);
  }
 }
 // A split horizon surrounds a clear optical center, also legible at HUD scale.
 void insignia(float x,float y,float r){
  const float t=std::max(1.4f,r*.095f);
  ellipse(x,y,r*.58f,r*.58f,teal,t);
  line(x-r*.68f,y,x+r*.68f,y,ink,r*.28f);
  for(int side:{-1,1}){
   line(x+side*r*.28f,y,x+side*r,y,paper,t);
   line(x+side*r*.61f,y+r*.18f,x+side*r*.84f,y+r*.18f,teal,t);
  }
  line(x,y-r*.91f,x,y-r*.4f,paper,t);
  line(x,y+r*.39f,x,y+r*.91f,paper,t);
  diamond(x,y,r*.17f,teal,t);dotAt(x,y,r*.07f,teal);
 }
 void glyph(Glyph g,float x,float y,float size,Color c){
  float k=size/16.f,t=std::max(1.f,k*1.42f);
  auto l=[&](float a,float b,float d,float e){line(x+a*k,y+b*k,x+d*k,y+e*k,c,t);};
  auto path=[&](std::initializer_list<Pixel> pts){auto p=pts.begin();for(auto q=p+1;q!=pts.end();++q,++p)l(p->x,p->y,q->x,q->y);};
  auto box=[&](float a,float b,float w,float h){outline({x+a*k,y+b*k,w*k,h*k},c,t);};
  auto ring=[&](float a,float b,float r){ellipse(x+a*k,y+b*k,r*k,r*k,c,t);};
  switch(g){
   case Glyph::Atlas:path({{1,4},{6,2},{10,4},{15,2},{15,12},{10,14},{6,12},{1,14},{1,4}});l(6,2,6,12);l(10,4,10,14);break;
   case Glyph::Frame:brackets({x+1.5f*k,y+2.5f*k,13*k,11*k},4*k,c,t);break;
   case Glyph::Pointer:path({{3,1},{14,8},{9,9},{6,14},{3,1}});l(9,9,14,15);break;
   case Glyph::Orbit:ring(8,8,4);path({{5,7},{1,11},{1,13},{4,13},{11,9},{15,5},{15,3},{12,3}});dotAt(x+13*k,y+7*k,1.4f*k,c);break;
   case Glyph::Engineer:path({{8,1},{15,5},{15,11},{8,15},{1,11},{1,5},{8,1}});path({{1,5},{8,9},{15,5}});l(8,9,8,15);break;
   case Glyph::Dice:box(2,2,12,12);for(int i:{5,8,11})dotAt(x+i*k,y+i*k,k,c);break;
   case Glyph::Next:l(2,8,14,8);path({{9,3},{14,8},{9,13}});break;
   case Glyph::Help:ring(8,8,6.5f);path({{6,6},{7,4.7f},{9.4f,4.7f},{10,6.6f},{8,8.5f},{8,9.5f}});l(8,11,8,12);break;
   case Glyph::Exit:case Glyph::Stop:if(g==Glyph::Stop){box(3,3,10,10);}else{l(3,3,13,13);l(3,13,13,3);}break;
   case Glyph::Pause:for(float a:{3.f,10.f})fill({x+a*k,y+2*k,3*k,12*k},c);break;
   case Glyph::Play:path({{4,2},{14,8},{4,14},{4,2}});break;
   case Glyph::Sound:path({{1,6},{4,6},{8,2},{8,14},{4,10},{1,10},{1,6}});path({{10,5},{12,8},{10,11}});path({{12,2},{15,8},{12,14}});break;
   case Glyph::Shade:box(2,2,12,12);l(3,12,12,3);l(6,13,13,6);l(10,13,13,10);break;
   case Glyph::Rally:l(3,2,3,15);path({{3,3},{13,3},{11,6},{13,9},{3,9}});break;
   case Glyph::Clock:ring(8,8,6);path({{8,4},{8,8},{11,10}});break;
   case Glyph::Sliders:for(int j=0;j<3;++j){float h=3+j*5.f,p=j==1?11.f:5.f;l(1,h,p-2,h);l(p+2,h,15,h);ring(p,h,1.8f);}break;
   case Glyph::Reset:path({{2,6},{4,3},{7,2},{10,2},{13,4},{14,7},{14,10},{12,13},{9,14},{6,14},{3,12}});path({{2,1},{2,6},{7,6}});break;
   case Glyph::Rifle:case Glyph::Anti:path({{2,8},{8,3},{14,8}});path({{2,12},{8,7},{14,12}});if(g==Glyph::Anti)l(8,10,8,15);break;
   case Glyph::Tank:case Glyph::Arty:box(1.5f,9,12,4);box(4,6,5,3);if(g==Glyph::Arty)l(8,6,14,1);else l(9,7,15,7);break;
   case Glyph::Eye:path({{1,8},{5,4},{11,4},{15,8},{11,12},{5,12},{1,8}});ring(8,8,2);break;
   case Glyph::Wing:path({{1,12},{8,3},{15,12},{8,9},{1,12}});break;
   case Glyph::FPV:l(4,4,12,12);l(4,12,12,4);for(int a:{3,13})for(int b:{3,13})ring(float(a),float(b),2);break;
   case Glyph::Plane:path({{8,1},{10,7},{15,10},{15,12},{9,10},{8,15},{7,10},{1,12},{1,10},{6,7},{8,1}});break;
   case Glyph::Rotor:l(1,3,15,3);l(8,3,8,7);path({{1,6},{4,9},{6,7},{11,7},{14,11},{6,11},{4,9}});l(5,14,14,14);l(9,11,9,14);break;
   case Glyph::Radio:case Glyph::Link:l(8,7,8,14);l(5,14,11,14);ring(8,6,2);path({{4,2},{2,6},{4,10}});path({{12,2},{14,6},{12,10}});break;
   case Glyph::HQ:path({{2,14},{2,7},{8,2},{14,7},{14,14},{2,14}});box(6,9,4,5);break;
   case Glyph::Tent:path({{1,13},{8,3},{15,13},{1,13}});path({{6,13},{8,9},{10,13}});break;
   case Glyph::Motor:box(2,5,12,9);l(4,8,12,8);l(4,11,12,11);break;
   case Glyph::Hangar:path({{1,14},{1,7},{5,3},{11,3},{15,7},{15,14},{1,14}});box(4,8,8,6);break;
   case Glyph::Bunker:path({{1,13},{3,6},{6,4},{11,4},{14,7},{15,13},{1,13}});l(5,8,11,8);break;
   case Glyph::Trench:path({{1,4},{5,4},{5,10},{11,10},{11,4},{15,4}});path({{1,8},{2,8},{2,14},{14,14},{14,8},{15,8}});break;
   case Glyph::Mine:path({{2,12},{4,7},{12,7},{14,12},{2,12}});l(8,3,8,6);l(2,4,4,6);l(14,4,12,6);break;
   case Glyph::Wire:l(1,8,15,8);for(int i:{4,10}){l(float(i-2),4,float(i+2),12);l(float(i-1),11,float(i+2),5);}break;
   case Glyph::Trap:path({{1,14},{6,3},{11,14},{1,14}});path({{9,8},{11,4},{15,14},{11,14}});break;
   case Glyph::Attack:diamond(x+8*k,y+8*k,6*k,c,t);l(8,4,8,12);l(4,8,12,8);break;
   case Glyph::Ground:ring(8,8,4);l(8,1,8,5);l(8,11,8,15);l(1,8,5,8);l(11,8,15,8);break;
   case Glyph::Fit:path({{3,13},{7,9},{6,6},{8,3},{9,6},{12,7},{14,4},{14,8},{11,11},{8,10},{5,14},{3,13}});break;
  }
 }
 void area(Box b,UiCmd c=UiCmd::Consume,int value=0,S hint={}){if(used==regions.size())regions.emplace_back();auto& a=regions[used++];a.rect=b;a.intent={c,value,{}};if(hint.empty())a.hint.clear();else a.hint.assign(hint.data(),hint.size());}
 const Region* region(float x,float y)const{for(size_t i=used;i>0;--i)if(regions[i-1].rect.has(x,y))return &regions[i-1];return nullptr;}
 Intent hit(float px,float py)const{auto a=region(px/scale,py/scale);if(!a)return {};auto i=a->intent;if(i.cmd==UiCmd::MapJump)i.point={sat((px/scale-a->rect.x)/a->rect.w),sat((py/scale-a->rect.y)/a->rect.h)};return i;}
 void gradient(ComPtr<ID2D1LinearGradientBrush>& brush,Color top,float a,Color base,float b){
  D2D1_GRADIENT_STOP stops[]={{0,D2D1::ColorF(top,a)},{1,D2D1::ColorF(base,b)}};
  ComPtr<ID2D1GradientStopCollection> ramp;
  if(SUCCEEDED(targetResult(rt->CreateGradientStopCollection(stops,2,ramp.GetAddressOf()))))
   targetResult(rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0,0},{0,1}),ramp.Get(),brush.GetAddressOf()));
 }
 void shadeEdge(float reach,bool right=false){
  if(!falloff)gradient(falloff,shadow,.93f,shadow,0);
  if(!falloff)return;
  falloff->SetStartPoint({right?W:0,0});falloff->SetEndPoint({right?W-reach:reach,0});
  rt->FillRectangle(rect({right?W-reach:0,0,reach,H}),falloff.Get());
 }
 // Retain the native paths: panels stay put while labels and gauges change.
 ID2D1PathGeometry* bezel(Box b){
  Bezel* slot=bezels.data();
  for(auto& item:bezels){
   if(item.shape&&item.b.x==b.x&&item.b.y==b.y&&item.b.w==b.w&&item.b.h==b.h){
    item.used=frame;return item.shape.Get();
   }
   if(item.used<slot->used)slot=&item;
  }
  ComPtr<ID2D1Factory> factory;rt->GetFactory(factory.GetAddressOf());
  ComPtr<ID2D1PathGeometry> path;ComPtr<ID2D1GeometrySink> pen;
  if(FAILED(factory->CreatePathGeometry(path.GetAddressOf()))||FAILED(path->Open(pen.GetAddressOf())))return nullptr;
  const float x=b.x+.5f,y=b.y+.5f,r=b.x+b.w-.5f,d=b.y+b.h-.5f,cut=std::min(10.f,b.h*.18f);
  D2D1_POINT_2F corners[]={{r-cut,y},{r,y+cut},{r,d},{x+cut,d},{x,d-cut}};
  pen->BeginFigure({x,y},D2D1_FIGURE_BEGIN_FILLED);pen->AddLines(corners,5);
  pen->EndFigure(D2D1_FIGURE_END_CLOSED);
  if(FAILED(pen->Close()))return nullptr;
  slot->b=b;slot->used=frame;slot->shape=std::move(path);return slot->shape.Get();
 }
 void panel(Box b,Color accent=teal){
  if(!glass)gradient(glass,0x102237,.975f,0x050e1b,.965f);
  if(auto shape=bezel(b)){
   rt->DrawGeometry(shape,color(shadow,.41f),4);
   if(glass){glass->SetStartPoint({b.x,b.y});glass->SetEndPoint({b.x,b.y+b.h});}
   rt->FillGeometry(shape,glass?static_cast<ID2D1Brush*>(glass.Get()):color(ink));
   rt->DrawGeometry(shape,color(edge),1);
  }else fill(b,ink);
  const float tab=std::min(54.f,b.w*.18f);
  fill({b.x,b.y,tab,2},accent);fill({b.x,b.y,2,std::min(b.h*.33f,18.f)},accent);
  fill({b.x+tab+3,b.y,5,2},accent,.65f);
  area(b);
 }
 void key(Box b,bool on=false,bool enabled=true){
  const bool over=enabled&&b.has(cx,cy);
  fill(b,!enabled?ink2:over?rule:on?activeKey:card);
  if(over||on)outline(inset(b,.5f),teal);
  else if(enabled)fill({b.x,b.y,b.w,1},edge,.42f);
  if(on)fill({b.x,b.y+b.h-3,b.w,3},teal);
 }
 void chip(Box b,S title,UiCmd cmd,int val,bool on,S hint={},bool enabled=true){
  key(b,on,enabled);
  const Face face=cmd==UiCmd::Side||cmd==UiCmd::Speed||cmd==UiCmd::Help?Code:Small;
  text({b.x+1,b.y-(on?1.f:0.f),b.w-2,b.h},title,face,!enabled?secondary:on?teal:paper,1);
  area(b,enabled?cmd:UiCmd::Consume,val,hint);
 }
 void button(Box b,Glyph g,S title,UiCmd cmd,int val=0,S hint={},bool primary=false){
  if(primary){
   fill(b,b.has(cx,cy)?0xffd497:amber);
   fill({b.x,b.y,b.w,1},paper,.7f);fill({b.x,b.y+b.h-2,b.w,2},deep,.24f);
  }else key(b);
  const float z=b.h>=34?19.f:15.f,dx=b.h>=34?12.f:8.f;
  glyph(g,b.x+dx,b.y+(b.h-z)*.5f,z,primary?deep:teal);
  text({b.x+z+dx+7,b.y,b.w-z-dx-11,b.h},title,b.h>=34?Bold:Small,primary?deep:paper);
  area(b,cmd,val,hint);
 }
 void mast(float x,float y,S sub){
  insignia(x+31,y+31,30);
  text({x+74,y-2,282,48},"FIELDGLASS",Display);
  text({x+76,y+42,278,18},sub,Code,teal);
 }
 void options(float x,float y,float w,const View& v){
  const float a=(w-6)*.5f;
  text({x,y,a,16},"SOUND BANK",Code,secondary);text({x+a+6,y,a,16},"LIGHTING",Code,secondary);
  button({x,y+19,a,31},Glyph::Sound,v.audio==AudioMode::Generated?"Generated":"Library",UiCmd::Audio,0,"Switch between generated and library sound");
  button({x+a+6,y+19,a,31},Glyph::Shade,v.shadows?"Shadows on":"Shadows off",UiCmd::Shadows,0,"Toggle terrain and structure shadows");
 }
 void climates(float x,float y,float w,Climate current){
  const float step=(w+3)/4;
  for(int i=0;i<4;++i)chip({x+step*i,y,step-3,29},label(Climate(i)),UiCmd::Climate,i,i==int(current),"Choose weather override; Regional follows the map");
 }
 void notice(Box b,S message,Color c=teal){
  panel(b,c);text({b.x+12,b.y,b.w-24,b.h},message,Notice,paper,1);
 }
 void hover(const View& v){
  auto a=region(cx,cy);if(!a||a->hint.empty()){lastHover={};hoverSince=v.realTime;return;}
  Box b=a->rect;
  if(b.x!=lastHover.x||b.y!=lastHover.y||b.w!=lastHover.w||b.h!=lastHover.h||hoverSince>v.realTime){lastHover=b;hoverSince=v.realTime;}
  if(v.realTime-hoverSince<.32f)return;
  Box r=noticeSize(a->hint,440);
  r.x=std::clamp(cx+12.f,8.f,W-r.w-8.f);
  r.y=b.y+b.h+r.h+16<H?b.y+b.h+7:b.y-r.h-7;
  fill(r,deep);outline(inset(r,.5f),teal);
  text({r.x+12,r.y,r.w-24,r.h},a->hint,Notice,paper,1);
 }
#include "ui_graphics.inl"
#include "ui_atlas.inl"
#include "ui_battle.inl"
#include "ui_chart.inl"
#include "ui_desk.inl"
#include "ui_orbital.inl"
 void releaseTarget(){
  glass.Reset();falloff.Reset();for(auto& b:bezels)b.shape.Reset();
  chartImage.Reset();pigment.Reset();rt=nullptr;lastAlpha=-1;used=0;lastHover={};
 }
 void draw(ID2D1RenderTarget* target,const Game& g,const View& v){
  used=0;if(rt!=target){releaseTarget();rt=target;}
  if(!rt||v.width<1||v.height<1)return;
  lost=false;
  if(v.playing()&&v.cleanView){lastHover={};return;}
  ++frame;rt->BeginDraw();float dx,dy;rt->GetDpi(&dx,&dy);D2D1_MATRIX_3X2_F old;rt->GetTransform(&old);auto aa=rt->GetTextAntialiasMode();
  rt->SetDpi(96,96);scale=std::min({v.width/880.f,v.height/620.f,std::max(.86f,std::min(v.width/1280.f,v.height/800.f))*1.055f});
  W=v.width/scale;H=v.height/scale;cx=v.cursor.x/scale;cy=v.cursor.y/scale;rt->SetTransform(D2D1::Matrix3x2F::Scale(scale,scale));rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  if(pigment||SUCCEEDED(targetResult(rt->CreateSolidColorBrush(D2D1::ColorF(0.f,0.f,0.f),pigment.GetAddressOf())))){
   if(v.graphics)graphics(v);
   else if(v.help)manual(v);
   else{
    if(v.screen==Screen::Setup)setup(g,v);else if(v.screen==Screen::Battle)battle(g,v);else if(v.screen==Screen::Pause)pause(g,v);else result(g,v);
    if(v.screen!=Screen::Battle&&v.toastUntil>v.realTime&&!v.toast.empty()){
     Box note=noticeSize(v.toast,v.screen==Screen::Setup?std::min(420.f,W-656.f):420.f);
     note.x=v.screen==Screen::Setup?std::clamp((W-note.w)*.5f,390.f,W-264.f-note.w):W-m-note.w;
     note.y=H-m-note.h;notice(note,v.toast,amber);
    }
   }
   hover(v);
  }
  rt->SetTransform(old);rt->SetDpi(dx,dy);rt->SetTextAntialiasMode(aa);
  targetResult(rt->EndDraw());if(lost)releaseTarget();
 }
};
Ui::Ui():p(std::make_unique<Impl>()){}Ui::~Ui()=default;
void Ui::draw(ID2D1RenderTarget* rt,const Game& g,const View& v){p->draw(rt,g,v);}
void Ui::releaseTarget(){p->releaseTarget();}
bool Ui::targetLost()const{return p->lost;}
Intent Ui::hit(float x,float y)const{return p->hit(x,y);}
} // namespace vf
