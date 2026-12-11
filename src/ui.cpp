#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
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
constexpr Color ink=0x111e20, ink2=0x1b2c2d, card=0x213335, rule=0x41585a,
 paper=0xf1eddb, secondary=0xb4c6bc, teal=0x8fdbc4, amber=0xeac486, danger=0xf5a897,
 deep=0x111c1c, shadow=0x081113;
struct Box {
 float x,y,w,h;
 bool has(float a,float b) const {return a>=x && b>=y && a<x+w && b<y+h;}
};
Box inset(Box r,float a){return {r.x+a,r.y+a,r.w-a*2,r.h-a*2};}
template<class... T> std::string print(const char* pattern,T... args){char b[256];int n=std::snprintf(b,sizeof b,pattern,args...);return n<0?std::string():std::string(b,std::min<size_t>(size_t(n),sizeof(b)-1));}
std::string clockText(float time){int t=std::max(0,int(time));return t>=3600?print("%d:%02d:%02d",t/3600,t/60%60,t%60):print("%02d:%02d",t/60,t%60);}
enum Face {Micro,Code,Small,Body,Bold,Lead,Head,Title,Display,FaceCount};
enum class Glyph {Atlas,Peak,Dice,Next,Help,Exit,Pause,Play,Sound,Shade,Flag,Clock,Wind,Credit,Pin,Rifle,Anti,Tank,Arty,Eye,Wing,FPV,Plane,Rotor,Radio,HQ,Tent,Motor,Hangar,Bunker,Trench,Mine,Wire,Trap,Stop,Attack,Ground,Fit,Link,Rally};
Glyph symbol(Kind k){static constexpr Glyph a[]={Glyph::Rifle,Glyph::Anti,Glyph::Tank,Glyph::Arty,Glyph::Eye,Glyph::Wing,Glyph::FPV,Glyph::Plane,Glyph::Rotor,Glyph::Radio};return a[int(k)];}
Glyph symbol(Build k){static constexpr Glyph a[]={Glyph::HQ,Glyph::Tent,Glyph::Motor,Glyph::Hangar,Glyph::Bunker,Glyph::Trench,Glyph::Mine,Glyph::Wire,Glyph::Trap};return a[int(k)];}
const char* role(Kind k){static constexpr const char* a[]={"Rifle squad","Anti-armor squad","Armor","Artillery","Recon drone","Loiter drone","FPV drone","Fixed wing","Helicopter","Signal jammer"};return a[int(k)];}
struct Region {Box rect{};Intent intent{};std::string hint;};
struct Setting {const wchar_t* family;float size;DWRITE_FONT_WEIGHT weight;};
constexpr Setting types[]={
 {L"Consolas",10.5f,DWRITE_FONT_WEIGHT_NORMAL},{L"Consolas",12,DWRITE_FONT_WEIGHT_BOLD},
 {L"Segoe UI",12,DWRITE_FONT_WEIGHT_NORMAL},{L"Segoe UI",14,DWRITE_FONT_WEIGHT_NORMAL},
 {L"Bahnschrift",15,DWRITE_FONT_WEIGHT_SEMI_BOLD},{L"Bahnschrift",19,DWRITE_FONT_WEIGHT_SEMI_BOLD},
 {L"Bahnschrift",23,DWRITE_FONT_WEIGHT_SEMI_BOLD},{L"Georgia",31,DWRITE_FONT_WEIGHT_NORMAL},
 {L"Georgia",40,DWRITE_FONT_WEIGHT_NORMAL}};
struct Layout {std::string text;int font=-1,w=0,h=0,align=0;uint64_t used=0;ComPtr<IDWriteTextLayout> value;};
}

struct Ui::Impl {
 ComPtr<IDWriteFactory> dw;
 std::array<ComPtr<IDWriteTextFormat>,FaceCount> formats;
 std::array<Layout,640> layouts{};uint64_t frame=0;
 ID2D1RenderTarget* rt=nullptr;ComPtr<ID2D1SolidColorBrush> pigment;
 ComPtr<ID2D1Bitmap> chartImage;
 bool lost=false;
 HRESULT targetResult(HRESULT hr){if(hr==D2DERR_RECREATE_TARGET)lost=true;return hr;}
 Color lastColor=~0u;float lastAlpha=-1,scale=1,W=0,H=0,m=14,cx=0,cy=0;
 std::vector<Region> regions;size_t used=0;Box lastHover{};float hoverSince=0;
 Impl(){
  regions.reserve(100);
  if(FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(dw.GetAddressOf()))))return;
  for(int i=0;i<FaceCount;++i){auto& f=formats[i];auto& v=types[i];
   if(FAILED(dw->CreateTextFormat(v.family,nullptr,v.weight,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,v.size,L"en-US",f.GetAddressOf())))continue;
   f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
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
 void text(Box r,S s,Face f=Body,Color c=paper,int align=0){
  if(s.empty()||r.w<=0||r.h<=0||!formats[f])return;
  int w=int(std::round(r.w*4)),h=int(std::round(r.h*4));size_t key=std::hash<S>{}(s)^(size_t(w)*173u+size_t(h)*233u+unsigned(f)*71u+unsigned(align));
  Layout* row=layouts.data()+(key%(layouts.size()/4))*4;Layout* e=row;
  for(int i=0;i<4;i++){auto& a=row[i];if(a.font==f && a.align==align && a.w==w && a.h==h && a.text==s){e=&a;break;}if(a.used<e->used)e=&a;}
  if(e->font!=f||e->align!=align||e->w!=w||e->h!=h||e->text!=s){
   wchar_t local[512];int n=MultiByteToWideChar(CP_UTF8,0,s.data(),int(std::min(s.size(),size_t(500))),local,512);if(n<=0)return;
   e->value.Reset();if(FAILED(dw->CreateTextLayout(local,UINT32(n),formats[f].Get(),w*.25f,h*.25f,e->value.GetAddressOf())))return;
   e->value->SetTextAlignment(align==1?DWRITE_TEXT_ALIGNMENT_CENTER:align==2?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_LEADING);
   e->text.assign(s.data(),s.size());e->w=w;e->h=h;e->font=f;e->align=align;
  }
  e->used=frame;if(e->value)rt->DrawTextLayout(D2D1::Point2F(r.x,r.y),e->value.Get(),color(c),D2D1_DRAW_TEXT_OPTIONS_CLIP);
 }
 void glyph(Glyph g,float x,float y,float size,Color c){
  float k=size/16.f,t=std::max(1.f,k*1.42f);
  auto l=[&](float a,float b,float d,float e){line(x+a*k,y+b*k,x+d*k,y+e*k,c,t);};
  auto path=[&](std::initializer_list<Pixel> pts){auto p=pts.begin();for(auto q=p+1;q!=pts.end();++q,++p)l(p->x,p->y,q->x,q->y);};
  auto box=[&](float a,float b,float w,float h){outline({x+a*k,y+b*k,w*k,h*k},c,t);};
  auto ring=[&](float a,float b,float r){ellipse(x+a*k,y+b*k,r*k,r*k,c,t);};
  switch(g){
   case Glyph::Atlas:path({{1,13},{1,6},{8,2},{15,6},{15,13},{8,9},{1,13}});l(8,2,8,9);path({{3,14},{8,11},{13,14}});break;
   case Glyph::Peak:path({{1,13},{6,3},{10,10},{12,6},{15,13},{1,13}});break;
   case Glyph::Dice:box(2,2,12,12);for(int i:{5,8,11})dotAt(x+i*k,y+i*k,k,c);break;
   case Glyph::Next:l(2,8,14,8);path({{9,3},{14,8},{9,13}});break;
   case Glyph::Help:ring(8,8,6.5f);path({{6,6},{7,4.7f},{9.4f,4.7f},{10,6.6f},{8,8.5f},{8,9.5f}});l(8,11,8,12);break;
   case Glyph::Exit:case Glyph::Stop:if(g==Glyph::Stop){box(3,3,10,10);}else{l(3,3,13,13);l(3,13,13,3);}break;
   case Glyph::Pause:box(3,3,2,10);box(10,3,2,10);break;
   case Glyph::Play:path({{4,2},{14,8},{4,14},{4,2}});break;
   case Glyph::Sound:path({{1,6},{4,6},{8,2},{8,14},{4,10},{1,10},{1,6}});path({{10,5},{12,8},{10,11}});path({{12,2},{15,8},{12,14}});break;
   case Glyph::Shade:box(2,2,12,12);l(3,12,12,3);l(6,13,13,6);l(10,13,13,10);break;
   case Glyph::Flag:case Glyph::Rally:l(3,2,3,15);path({{3,3},{13,3},{11,6},{13,9},{3,9}});break;
   case Glyph::Clock:ring(8,8,6);path({{8,4},{8,8},{11,10}});break;
   case Glyph::Wind:l(1,5,11,5);path({{3,8},{15,8},{12,5}});l(6,11,11,11);break;
   case Glyph::Credit:box(2,4,12,8);l(6,6,6,10);l(10,6,10,10);break;
   case Glyph::Pin:diamond(x+8*k,y+8*k,6*k,c,t);ring(8,8,1.5f);break;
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
 void panel(Box b,Color accent=rule){fill({b.x+2,b.y+3,b.w,b.h},shadow,.48f);fill(b,ink,.97f);outline(inset(b,.5f),rule);fill({b.x,b.y,24,2},accent);area(b);}
 void chip(Box b,S title,UiCmd cmd,int val,bool on,S hint={}){bool over=b.has(cx,cy);fill(b,on?teal:(over?rule:card));if(over&&!on)outline(inset(b,.5f),secondary);text(inset(b,1),title,title.size()>8?Small:Code,on?deep:paper,1);area(b,cmd,val,hint);}
 void button(Box b,Glyph g,S title,UiCmd cmd,int val=0,S hint={},bool primary=false){bool over=b.has(cx,cy);fill(b,primary?(over?paper:amber):(over?rule:card));Color c=primary?deep:paper;float z=std::min(16.f,b.h-8);glyph(g,b.x+8,b.y+(b.h-z)*.5f,z,primary?deep:teal);text({b.x+z+15,b.y,b.w-z-19,b.h},title,b.h>=34?Bold:Small,c);area(b,cmd,val,hint);}
 void brand(float x,float y,S sub){glyph(Glyph::Atlas,x,y+2,31,teal);text({x+41,y-4,154,27},"FIELDGLASS",Head);text({x+42,y+20,230,16},sub,Micro,secondary);}
 void options(float x,float y,float w,const View& v){float a=w*.53f-3;text({x,y,a,16},"SOUND BANK",Micro,secondary);text({x+a+6,y,w-a-6,16},"LIGHTING",Micro,secondary);button({x,y+18,a,31},Glyph::Sound,v.audio==AudioMode::Generated?"Generated":"Library",UiCmd::Audio,0,"Switch between generated and library sound");button({x+a+6,y+18,w-a-6,31},Glyph::Shade,v.shadows?"Shadows on":"Shadows off",UiCmd::Shadows,0,"Toggle terrain and structure shadows");}
 void climates(float x,float y,float w,Climate current){float step=(w+3)/4;for(int i=0;i<4;++i)chip({x+step*i,y,step-3,28},label(Climate(i)),UiCmd::Climate,i,i==int(current),"Choose weather override; Regional follows the map");}
 void hover(const View& v){auto a=region(cx,cy);if(!a||a->hint.empty()){lastHover={};hoverSince=v.realTime;return;}Box b=a->rect;if(b.x!=lastHover.x||b.y!=lastHover.y||b.w!=lastHover.w||b.h!=lastHover.h||hoverSince>v.realTime){lastHover=b;hoverSince=v.realTime;}if(v.realTime-hoverSince<.32f)return;float w=std::min(W-16.f,23.f+float(a->hint.size())*7.15f);float x=std::clamp(cx+12.f,8.f,W-w-8.f),y=cy>H-50?cy-33:cy+18;Box r{x,y,w,26};fill(r,deep);outline(inset(r,.5f),teal);text(inset(r,4),a->hint,Small,paper,1);}
#include "ui_atlas.inl"
#include "ui_battle.inl"
#include "ui_chart.inl"
#include "ui_desk.inl"
#include "ui_orbital.inl"
 void releaseTarget(){
  chartImage.Reset();pigment.Reset();rt=nullptr;lastAlpha=-1;used=0;lastHover={};
 }
 void draw(ID2D1RenderTarget* target,const Game& g,const View& v){
  used=0;if(rt!=target){releaseTarget();rt=target;}
  if(!rt||v.width<1||v.height<1)return;
  lost=false;
  if(v.screen==Screen::Battle&&v.cleanView&&!v.help){lastHover={};return;}
  ++frame;rt->BeginDraw();float dx,dy;rt->GetDpi(&dx,&dy);D2D1_MATRIX_3X2_F old;rt->GetTransform(&old);auto aa=rt->GetTextAntialiasMode();
  rt->SetDpi(96,96);scale=std::min({v.width/880.f,v.height/620.f,std::max(.86f,std::min(v.width/1280.f,v.height/800.f))*1.055f});
  W=v.width/scale;H=v.height/scale;cx=v.cursor.x/scale;cy=v.cursor.y/scale;rt->SetTransform(D2D1::Matrix3x2F::Scale(scale,scale));rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  if(pigment||SUCCEEDED(targetResult(rt->CreateSolidColorBrush(D2D1::ColorF(0.f,0.f,0.f),pigment.GetAddressOf())))){
   if(v.screen==Screen::Setup)setup(g,v);else if(v.screen==Screen::Battle)battle(g,v);else if(v.screen==Screen::Pause)pause(g,v);else result(g,v);
   if(v.screen!=Screen::Battle&&v.toastUntil>v.realTime&&!v.toast.empty()){float w=std::min(366.f,W-393.f);Box r{W-m-w,H-m-38,w,38};panel(r,amber);text(inset(r,6),v.toast,Small,paper,1);}
   if(v.help)manual(v);hover(v);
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
