#include "native_driver.hpp"
#include "solar.hpp"
#include <fstream>
#include <iomanip>
#include <ostream>

namespace fgcheck {
namespace {
// Compare only the unobstructed battlefield; don't count the clock or control panels as a light change.
struct Interior { std::vector<std::array<uint8_t,3>> rgb; };
Interior sampleField(const fs::path& file) {
    std::ifstream in(file,std::ios::binary); BITMAPFILEHEADER f{}; BITMAPINFOHEADER h{};
    in.read(reinterpret_cast<char*>(&f),sizeof(f)); in.read(reinterpret_cast<char*>(&h),sizeof(h));
    require(in && f.bfType==0x4d42 && h.biBitCount==32 && h.biWidth>0 && h.biHeight<0,"Expected native top-down framebuffer capture");
    const int width=h.biWidth,height=-h.biHeight,left=width/4,right=width*3/4;
    std::vector<uint8_t> row(4u*(right-left)); Interior result;
    for(int y=height/4;y<height*2/3;y+=6) {
        in.seekg(std::streamoff(f.bfOffBits)+4LL*(width*y+left));
        in.read(reinterpret_cast<char*>(row.data()),std::streamsize(row.size()));
        require(bool(in),"Field image ended inside comparison region");
        for(int i=0;i<right-left;i+=6)result.rgb.push_back({row[i*4+2],row[i*4+1],row[i*4]});
    }
    return result;
}
float change(const Interior& a,const Interior& b) {
    require(!a.rgb.empty() && a.rgb.size()==b.rgb.size(),"Light comparisons must have the same viewport");
    double sum=0;for(size_t i=0;i<a.rgb.size();++i)for(int c=0;c<3;++c)sum+=std::abs(int(a.rgb[i][c])-int(b.rgb[i][c]));
    return float(sum/(3*a.rgb.size()));
}
int readableRange(const Interior& a) {
    std::array<unsigned,256> hist{};for(const auto& p:a.rgb)++hist[(54*p[0]+183*p[1]+19*p[2])>>8];
    auto quantile=[&](unsigned percent){size_t sum=0;for(int i=0;i<256;++i){sum+=hist[i];if(sum*100>=percent*a.rgb.size())return i;}return 255;};
    return quantile(90)-quantile(10);
}
}

bool deploymentLight(const fs::path& output,std::ostream& out) {
    Driver d(output/"deployment-light");const auto& g=d.app.match(); const auto& v=d.app.view();
    d.choose(UiCmd::Climate,int(Climate::Clear));
    const auto seed=v.draft.seed;
    auto chooseHour=[&](int hour){
        auto generation=g.world.generation;
        d.button(UiCmd::StartHour,hour);
        require(v.draft.startHour==hour && g.config.startHour==hour && v.draft.seed==seed && g.world.generation==generation,
                "Selecting deployment light rerolled the world or failed to update the preview");
    };
    auto deploy=[&](int hour){chooseHour(hour);d.button(UiCmd::Start);
        require(v.screen==Screen::Battle && g.config.startHour==hour && g.config.seed==seed && g.time==0,"Wrong map or time on deployment");
        d.press('H'); require(v.building && g.building(v.building)->kind==Build::HQ,"Cannot command headquarters under the selected light");
        d.draw(); d.draw(); // fill both temporal sample phases at the identical camera and sim time
    };
    auto back=[&](){d.press('P');d.button(UiCmd::Setup);require(v.screen==Screen::Setup,"Could not reopen the briefing");};
    chooseHour(6);d.capture(L"01-dawn-briefing.bmp");
    deploy(14);d.capture(L"02-daylight.bmp");auto day=sampleField(d.dir/L"02-daylight.bmp"); back();
    deploy(0);d.capture(L"03-midnight.bmp");auto night=sampleField(d.dir/L"03-midnight.bmp");back();
    const float delta=change(day,night);const int contrast=readableRange(night);
    out<<"  Same seed/camera/units: mean daylight-midnight RGB change "<<delta<<"/255; midnight P90-P10 luminance "<<contrast<<"/255.\n";
    require(delta>8 && contrast>12,"Deployment light did not visibly change the field, or midnight lost readable contrast");
    deploy(18);d.capture(L"04-sunset.bmp");const auto sunset=sampleField(d.dir/L"04-sunset.bmp");
    auto light=[&](){return solarAt(g.presentationTime(),g.config.startHour);};
    require(light().intensifier<.05f,"Intensifier came on before sunset");
    d.press('P');d.speed(4);d.button(UiCmd::Resume);
    for(int i=0;i<95 && light().intensifier<.99f && v.screen==Screen::Battle;++i)d.app.advance(.18f);
    require(v.screen==Screen::Battle && light().intensifier>=.99f,"Player never reached full night after a sunset deployment");
    d.draw();d.draw();d.capture(L"05-after-sunset.bmp");
    const auto after=sampleField(d.dir/L"05-after-sunset.bmp");float duskChange=change(sunset,after);
    require(duskChange>6 && readableRange(after)>12,"Natural night transition did not reach the framebuffer");
    d.press('P');const float held=g.presentationTime();d.draw(.18f);d.draw(.18f);
    require(g.presentationTime()==held,"The world clock kept turning while the player paused");
    out<<"  Sunset deployment transitioned through dusk to full intensification at "<<std::fixed<<std::setprecision(2)<<light().hours
       <<" local hours / "<<g.presentationTime()<<" game seconds. Mean RGB change "<<duskChange<<"/255. Pause held the clock.\n";
    return true;
}
} // namespace fgcheck
