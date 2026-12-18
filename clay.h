#pragma once
#include "voice.h"

namespace ceramic {
struct Clay {
    enum Control { Pressure, Tension, Contact, Coupling, Volume, Damping, Shell, Flex, Total };
    using Controls=std::array<float,Total>;
    static constexpr Controls defaults={.5f,.28f,.42f,.44f,.5f,.48f,.33f,.5f};
    Controls target=defaults,p=defaults;
    struct Membrane {
        float x=0,v=0,s=0,c=1;
        void tune(float freq) {
            float angle=pi*std::min(15000.f,freq)/rate;
            s=std::sin(angle);
            c=std::cos(angle);
        }
        void step(float energy,float drive,float force) {
            float gain=1+std::min(.06f,drive*s)*std::clamp(energy-x*x-v*v,-2.f,1.f);
            v+=s*force;
            float nx=c*x+s*v;
            v=(c*v-s*x)*gain;
            x=nx*gain;
        }
    } skin,flap;
    struct Cavity {
        std::array<float,256> pipe{};
        int head=0;
        float length=32,goal=32,returning=0;
        void tune(float hz,float loss) {
            goal=std::clamp(rate/(2*hz)-loss/(1-loss),2.f,253.f);
        }
        float reflect(float loss) {
            length+=.004f*(goal-length);
            float tap=256+head-length;
            int i=int(tap);
            float y=mix(pipe[i&255],pipe[(i+1)&255],tap-i);
            returning=mix(y,returning,loss);
            return returning;
        }
        void push(float x) {
            pipe[head]=std::tanh(x);
            head=(head+1)&255;
        }
    } throat,mouth;
    Resonator porcelain[4];
    Tongue tongue;
    Granular granular;
    uint32_t seed=0x5ab710c;
    int clock=0;
    float puff=0,pressure=0,brake=0,drag=0,tip=0,tipSpeed=0;
    float loss=0,reflection=0,cross=0,straight=1,contact=0,feedback=0;
    float dc=0,flow=0,wall=0,hiss=0,wet=0,shape=.5f,travel=0,fracture=0;
    float prevJet=0,radiation=0,level=1,lipFlow=0,soft=0;
    void begin(const Voice& v) {
        puff=.32f+.68f*v.vel;
        clock=0;
        if(v.env<.003f) {
            p=target;
            skin.x=.08f; skin.v=.32f*puff;
            flap.x=-.14f; flap.v=.08f;
            shape=v.target[0];
        }
        tipSpeed+=.0018f*puff;
    }
    void tune(const Voice& v,bool words) {
        for(int i=0;i<Total;i++) p[i]+=.036f*(target[i]-p[i]);
        float u=v.target[0];
        if(words && v.speech.consonant)
            u=sat(.25f*(v.speech.position-2)+u-v.speech.attackMouth);
        travel+=.08f*(std::tanh(7*(u-shape))-travel);
        shape+=(u-shape)*(.075f-.052f*p[Flex]);
        float pos=shape*4;
        int index=std::min(3,int(pos));
        auto interp=[&](const float* a) { return mix(a[index],a[index+1],pos-index); };
        constexpr float rear[]={285,462,808,515,312};
        constexpr float front[]={795,1010,1350,1910,2480};
        float size=std::exp2(1.48f*(.5f-p[Volume]));
        float flex=p[Flex]*(.12f*travel+.17f*tip+.09f*puff);
        float t=v.t;
        fracture=ramp(v.f,.56f,1);
        float pull=std::clamp(t+.21f*tip,0.f,1.f);
        loss=.16f+.57f*p[Damping];
        reflection=.978f-.19f*p[Damping];
        float angle=.05f+.48f*p[Coupling]+.22f*pull;
        cross=std::sin(angle);
        straight=std::cos(angle);
        throat.tune(size*interp(rear)*(1+flex-.28f*pull),loss);
        mouth.tune(size*interp(front)*(1-.57f*flex+.36f*pull),loss);
        constexpr float modes[]={684,1169,1943,3217};
        for(int i=0;i<4;i++) porcelain[i].tune(modes[i]*size,8+60*p[Damping]+7*i,1);
        contact=sat(p[Contact]*.74f+.43f*pull+.32f*fracture);
        feedback=p[Coupling]*(.16f+.5f*fracture+.21f*pull);
        float pitch=v.hz*(.9975f+p[Flex]*(.082f*puff+.022f*(tip-.4f*v.t)+.021f*travel));
        level+=.055f*(std::clamp(170.f/pitch,.38f,2.1f)-level);
        skin.tune(pitch);
        float ratio=.5f*std::exp2(3.35f*(p[Tension]-.28f)+1.08f*pull+1.57f*fracture);
        flap.tune(pitch*ratio);
        clock=16;
    }
    float run(const Voice& v,float clip,bool words) {
        if(!clock) tune(v,words);
        --clock;
        seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
        float air=(seed>>8)*(1.f/8388608)-1;
        hiss+=.32f*(air-hiss);
        float gate=words && v.speech.consonant?v.gate:1.f;
        float burst=words && v.speech.consonant?v.pop:0.f;
        float aim=(.26f+.92f*v.f+.65f*p[Pressure])*(.55f+.45f*v.vel);
        pressure+=.004f*((v.count?aim:0)-pressure);
        puff*=.99913f;
        float a=throat.reflect(loss), b=mouth.reflect(loss);
        float back=std::tanh(a-.72f*b+.44f*wall);
        float push=.4f*v.t+.35f*travel+.31f*puff+.23f*back;
        tipSpeed+=.000014f*(push-tip)-.0018f*tipSpeed;
        tip=std::clamp(tip+tipSpeed,-1.f,1.f);
        float load=pressure*(.74f+.26f*gate);
        float twist=.06f+.32f*contact+.6f*fracture;
        float stream=0,impact=0;
        for(int sub=0;sub<2;sub++) {
            float gap=.64f-.84f*contact+.18f*tip+skin.x-twist*flap.x;
            float hit=std::max(0.f,-gap);
            float force=std::tanh(hit*hit*(.3f+contact));
            skin.step(load,.14f,.085f*force+feedback*back+.004f*puff*air);
            flap.step(load*(.1f+.67f*contact+.45f*fracture),.21f,
                      -.28f*force+.17f*back+.12f*skin.x*flap.x);
            float opening=.5f*(gap+std::sqrt(gap*gap+.003f));
            stream+=.5f*std::tanh(opening*(1.15f+load+1.7f*fracture));
            impact+=.5f*force;
        }
        float jet=stream*load;
        dc+=.003f*(jet-dc);
        float edge=jet-flow;
        flow=jet;
        float tap=impact-brake;
        brake=impact;
        drag+=.36f*((edge-.5f*tap)-drag);
        float articulation=burst*(.43f*hiss+.22f)+.10f*puff*hiss;
        float breath=(.012f+.032f*fracture)*hiss*stream;
        float excitation=v.env*(gate*(.13f*(jet-dc)+5.4f*drag+breath)+articulation);
        throat.push(excitation-reflection*(straight*a+cross*b));
        lipFlow+=.43f*(excitation-lipFlow);
        float lips=(.55f+.46f*shape)*lipFlow+(.68f+2.6f*shape)*(lipFlow-prevJet);
        prevJet=lipFlow;
        mouth.push(lips-reflection*(straight*b-cross*a));
        float ceramic=0;
        float knock=excitation+v.env*(tap*6+.4f*burst*air+.28f*puff*hiss);
        for(auto& mode:porcelain) ceramic+=mode.run(knock);
        wall=ceramic;
        float body=.69f*a+.87f*b-.28f*excitation-.23f*lips;
        float out=level*mix(body,4.2f*ceramic,.88f*p[Shell])*(1+.49f*v.t)/(1+1.24f*fracture)+clip;
        float elastic=tongue.run(out,.72f*v.t,v.hz,tip+travel*.52f);
        float grain=granular.run(out,v.t,air,v.count || v.env>.005f);
        wet+=.003f*((v.grains?1.f:0.f)-wet);
        float sound=.72f*std::tanh(3.65f*mix(elastic,grain,wet));
        soft+=.51f*(sound-soft);
        radiation+=.002f*(soft-radiation);
        return soft-radiation;
    }
};
}
