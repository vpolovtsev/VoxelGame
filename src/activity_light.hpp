#pragma once
#include "front.hpp"

namespace vf {
#include "../assets/shaders/pulse_timing.hlsli"
// Packed as two float4[4] arrays at the tail of the shader Frame cbuffer.
struct ActivityLamp { V3 value{}; float strength=0; };
struct ActivityLights {
    std::array<ActivityLamp,4> position{}, color{};
};
static_assert(sizeof(ActivityLights)==128);

// Consume the same, already aged and view-culled emitter list as the particles.
// Cluster overlapping blast/fire events instead of lighting the ground twice.
template<class Emitters>
ActivityLights collectActivityLights(const Game& g,const View& v,const Emitters& emitters) {
    ActivityLights lights{};std::array<float,4> priority{};unsigned count=0;
    const auto right=v.camera.right(),up=v.camera.up();
    const float invSpan=1.f/std::max(v.camera.span,1.f);
    for(const auto& e:emitters){
        const float age=e.originAge.w,power=e.velocityStrength.w;
        if(power<=0)continue;
        float reach,energy,rise=0;V3 tint;
        if(e.kind==11u){ // continuous surface flame from the renderer, age is the world clock
            if(power<.11f)continue;
            reach=1.1f+2.3f*power;rise=.19f+.23f*power;
            energy=1.6f*power*(.88f+.12f*std::sin(9.1f*age+float(e.seed&63u)));tint={1,.35f,.085f};
        }else{
            float life,peak,phaseAge=age;
            switch(static_cast<FxKind>(e.kind)){
            case FxKind::Flash: life=.145f;reach=3.1f;peak=2.3f;tint={1,.61f,.32f};break;
            case FxKind::RoofPulse:life=BurstLife;reach=1.8f;peak=1.30f;tint={1,.64f,.33f};break;
            case FxKind::Burst:
            case FxKind::Exhaust: {
                const bool plume=e.kind==unsigned(FxKind::Exhaust);
                const float interval=plume?ExhaustInterval:BurstInterval;
                const int pulses=plume?ExhaustPulses:BurstPulses;
                life=plume?ExhaustLife:BurstLife;
                if(age<0 || age>=(pulses-1)*interval+life)continue;
                phaseAge=age-std::min(int(age/interval),pulses-1)*interval;
                reach=plume?2.55f:1.8f;peak=plume?1.8f:1.30f;
                tint=plume?V3{1,.42f,.18f}:V3{1,.64f,.33f};break;
            }
            case FxKind::Blast: life=.46f;reach=4.3f;peak=3.85f;rise=.36f;tint={1,.38f,.105f};break;
            case FxKind::Flame: life=.76f;reach=2.1f;peak=1.6f;rise=.18f;tint={1,.29f,.065f};break;
            case FxKind::Fuel:
                life=FuelHotLife+FuelHotDelay;reach=3.4f;peak=2.8f;
                rise=std::sqrt(power)*(.15f+.54f*std::clamp(age,0.f,life));tint={1,.43f,.12f};break;
            default:continue; // smoke, pressure, dust and metal fragments do not emit light
            }
            if(phaseAge<0 || phaseAge>=life)continue;
            float remaining=1.f-phaseAge/life;
            energy=peak*std::min(power,3.f)*remaining*remaining;
            reach*=std::clamp(.57f+.47f*power,.63f,1.80f);
        }
        if(energy<.015f)continue;
        const V3 p{e.originAge.x,e.originAge.y+rise,e.originAge.z};
        if(v.screen!=Screen::Setup && !g.visibleTo(0,xz(p)))continue;
        const V3 d=p-v.camera.center;float sx=dot(d,right)*invSpan,sy=dot(d,up)*invSpan;
        const float score=reach*energy/(1+sx*sx+sy*sy);
        unsigned slot=count;
        for(unsigned j=0;j<count;++j){const V3 gap=p-lights.position[j].value;if(dot(gap,gap)<.25f){slot=j;break;}}
        if(slot==count && count==priority.size())slot=unsigned(std::min_element(priority.begin(),priority.end())-priority.begin());
        if(slot<count && score<=priority[slot])continue;
        if(slot==count)++count;
        priority[slot]=score;lights.position[slot]={p,1.f/(reach*reach)};lights.color[slot]={tint,energy};
    }
    return lights;
}
} // namespace vf
