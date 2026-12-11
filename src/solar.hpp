#pragma once
#include "core.hpp"

namespace vf {
// An eight-minute simulated day, starting at 14:00. No frame accumulation:
// seeking, pausing, changing speed and rendering between ticks share one clock.
inline constexpr float SolarDaySeconds = 480.f;
struct SolarLight {
    float hours, intensifier;
    V3 direction, key, sky; // toward dominant luminary; clear-sky linear RGB multipliers
};
inline float solarHour(float seconds,float startHour=14.f) {
    return std::fmod(startHour+std::fmod(seconds,SolarDaySeconds)*(24.f/SolarDaySeconds),24.f);
}
inline SolarLight solarAt(float presentationSeconds,float startHour=14.f) {
    const float hours=solarHour(presentationSeconds,startHour);
    const float hourAngle=(hours-12.f)*(Pi/12.f), c=std::cos(hourAngle), elevation=.922f*c;
    auto ramp=[](float lo,float hi,float v){float a=sat((v-lo)/(hi-lo));return a*a*(3.f-2.f*a);};
    auto mix=[](V3 a,V3 b,float t){return a+(b-a)*t;};
    const float moon=1-ramp(-.20f,-.035f,elevation), high=ramp(.025f,.64f,elevation);
    // The dominant shadow camera hands off to the rising opposite moon during
    // civil twilight. Rotate in azimuth rather than normalizing opposite vectors.
    const float az=std::atan2(.387f*c,-std::sin(hourAngle))+Pi*moon;
    const float y=std::max(.14f,std::abs(elevation)*(1-.20f*moon));
    const float horizontal=std::sqrt(1-y*y);
    const V3 dir={horizontal*std::cos(az),y,horizontal*std::sin(az)};
    V3 sunlight=mix({1.46f,.48f,.16f},{1.07f,.97f,.81f},high)*ramp(-.045f,.15f,elevation);
    V3 moonlight=V3{.048f,.083f,.145f}*(moon*(.60f+.4f*y));
    V3 sky=mix({.025f,.043f,.081f},{.44f,.29f,.34f},ramp(-.28f,.065f,elevation));
    sky=mix(sky,{1,1,1},ramp(.025f,.56f,elevation));
    return {hours,1-ramp(-.39f,-.14f,elevation),dir,sunlight+moonlight,sky};
}
}
