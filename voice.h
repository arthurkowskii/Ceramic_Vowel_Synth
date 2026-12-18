#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ceramic {
constexpr int rate = 48000;
constexpr float pi = 3.14159265f;
inline float mix(float a,float b,float x) { return a+(b-a)*x; }
inline float sat(float x) { return std::clamp(x,0.f,1.f); }
inline float ramp(float x,float a,float b) { return sat((x-a)/(b-a)); }

struct Mouth {
    float hz[4], gain[4], air, rasp, width, body;
};
constexpr Mouth mouths[] = {
    {{260, 900,2100,3200},{1,.13,.06,.02},.02,.08,.8,.50},
    {{400, 780,1840,2600},{1,.62,.34,.15},.15,.85,1.4,.34},
    {{310, 830,2240,3150},{1,.48,.13,.06},.05,.12,.8,.29},
    {{480, 930,2430,3300},{1,.72,.24,.14},.04,.18,1,.25},
    {{750,1190,2600,3500},{1,.87,.51,.22},.06,.22,1,.24},
    {{560,1830,2520,3470},{1,.88,.59,.22},.05,.28,.85,.25},
    {{310,2240,3030,3700},{1,.95,.56,.23},.04,.12,.85,.28},
    {{880,1760,2910,3650},{.94,.76,.46,.17},.07,.56,1.25,.19},
    {{370, 760,1620,2390},{1,.82,.39,.12},.06,.74,1.05,.34}
};

struct Resonator {
    float g=0,k=0,a=0,x=0,y=0,gain=0;
    void tune(float hz,float bw,float level) {
        g=std::tan(pi*hz/rate);
        k=bw/hz;
        a=1/(1+g*(g+k));
        gain=k*level;
    }
    float run(float in) {
        float band=(x+g*(in-y))*a;
        float low=y+g*band;
        x=2*band-x;
        y=2*low-y;
        return gain*band;
    }
};

struct Granular {
    static constexpr int size=131072;
    std::array<float,size> ring{};
    struct Grain { float pos=0, step=1, phase=1, speed=0; };
    Grain grains[4]{};
    int write=0, clock=0, next=0, captured=0;
    float delay=0, wet=0, tail=0;
    float run(float input,float t,float noise,bool active) {
        if(!active && tail<.02f) captured=0;
        if(t<.78f || captured<12000) {
            ring[write]=input;
            write=(write+1)&(size-1);
            if(active) captured=std::min(120000,captured+1);
            delay=active ? std::min(78000.f,delay+std::min(.99f,t*1.35f)) : delay*.997f;
            if(t<.05f) delay*=.997f;
        }
        if(--clock<=0) {
            auto &v=grains[next];
            next=(next+1)&3;
            clock=int(540+1180*t);
            float scatter=ramp(t,.35f,1);
            float back=std::min(delay,std::max(0.f,(captured-9500)*.65f));
            v.pos=write+size-6200-back+noise*(420*t+1450*scatter+back*.35f*scatter);
            v.step=(t>.82f && noise<0 ? -1.f : 1.f)*std::exp2(noise*scatter*scatter*1.45f);
            v.phase=0;
            v.speed=.3333333f/clock;
        }
        float sum=0, weight=0;
        for(auto &v:grains) if(v.phase<1) {
            int i=int(v.pos);
            float w=4*v.phase*(1-v.phase);
            w*=w;
            sum+=w*mix(ring[i&(size-1)],ring[(i+1)&(size-1)],v.pos-i);
            weight+=w;
            v.pos+=v.step;
            v.phase+=v.speed;
        }
        tail+=((active?1.f:0.f)-tail)*(active?.006f:.00012f);
        wet+=(ramp(t,0,.71f)*ramp(float(captured),6800,11000)-wet)*.004f;
        return mix(input,tail*sum/std::max(.35f,weight),wet);
    }
};

struct Tongue {
    std::array<float,4096> ring{};
    int write=0;
    float delay=180, damp=0, dc=0, swing=0, speed=0;
    float tap(float length) const {
        float p=write+4096-length;
        int i=int(p);
        return mix(ring[i&4095],ring[(i+1)&4095],p-i);
    }
    float run(float input,float t,float hz,float pull) {
        speed+=.000028f*(pull-swing)-.0027f*speed;
        swing+=speed;
        float stretch=ramp(t,.08f,.86f);
        float split=ramp(t,.56f,1);
        float length=rate/std::max(hz,38.f);
        delay+=.003f*(length-delay);
        float d=std::clamp(delay*(1+stretch*.76f*swing),6.f,2200.f);
        float a=tap(d), b=tap(d*(.5f+.31f*split));
        float echo=mix(a,b,.49f*split);
        damp+=(echo-damp)*(.24f+.46f*t);
        dc+=.003f*(damp-dc);
        float spring=damp-dc;
        ring[write]=std::tanh(input*(.84f-.47f*t)+spring*(.49f+.49f*t));
        write=(write+1)&4095;
        float wet=spring+.48f*split*std::sin(5.5f*(a-b));
        return mix(input,wet,ramp(t,0,.91f)*.9f);
    }
};

enum Onset { M, B, K, L, T, Glide, R, Aspirate };
struct Syllable {
    Onset onset;
    float start,end,ms,stress;
};
constexpr Syllable lexicon[][4]={
    {{M,3,2,430,1},{M,2,0,290,.68f}},
    {{B,2,4,185,1},{L,5,2,350,.82f}},
    {{K,4,3,145,1},{T,6,6,95,.62f},{K,2,1,310,.91f}},
    {{Glide,2,7,310,1},{R,4,6,190,.72f},{M,3,0,230,.58f}},
    {{M,4,5,205,.86f},{K,6,4,130,.65f},{B,3,2,320,1}},
    {{L,6,4,145,.76f},{B,2,3,105,.6f},{L,5,6,185,1},{T,4,1,155,.7f}},
    {{R,1,7,260,1},{Aspirate,7,4,125,.65f},{K,4,0,220,.94f}},
    {{T,6,5,80,.72f},{K,2,3,90,.9f},{R,8,4,245,1},{B,2,0,170,.7f}}
};

struct Speech {
    Syllable syllable{};
    int family=-1,index=0;
    float age=0,spread=0,gate=0,burst=0,pull=0,inflection=0,position=0;
    float attackMouth=0;
    void trigger(float mouth,float dice,float variation) {
        attackMouth=mouth;
        int selected=std::min(8,int(mouth*8+.5f));
        if(selected!=family) index=0;
        family=selected;
        age=0;
        if(family==8) {
            int row=std::min(7,int(4*(variation+1)));
            int slot=std::min(3,int(2*(dice+1)));
            syllable=lexicon[row][lexicon[row][slot].ms>0?slot:0];
        } else {
            syllable=lexicon[family][index];
            index=index<3 && lexicon[family][index+1].ms>0 ? index+1 : 0;
        }
        spread=variation*(family==8?.85f:.16f);
    }
    void step(float tongue) {
        constexpr float dt=16000.f/rate;
        auto &s=syllable;
        float u=age/s.ms;
        float closure=5.f;
        bool stop=s.onset==B || s.onset==K || s.onset==T;
        float opening=ramp(age,stop?closure:0,closure+(stop?9:30));
        float pop=age-closure;
        burst=stop?ramp(pop,0,1.3f)*(1-ramp(pop,1.3f,s.onset==B?7:17)):
              s.onset==Aspirate?.51f*(1-ramp(age,0,80)):0;
        float path=ramp(u,.28f,.92f);
        path=path*path*(3-2*path);
        constexpr float closed[]={0,1,3,5,6,2,1,4};
        position=mix(closed[s.onset],mix(s.start,s.end,path)+spread,opening);
        float buzz=s.onset==R?mix(.67f+.33f*std::sin(age*.156f),1,ramp(age,30,85)):1.f;
        gate=s.stress*buzz*mix(stop?0.f:s.onset==M?.66f:.22f,1,opening);
        inflection=(.09f*s.stress+.055f*spread)*(1-ramp(u,.18f,.6f));
        pull=(1-opening)*.78f+.52f*burst-.42f*path+.18f*spread;
        age=std::min(s.ms,age+dt*(1+.55f*tongue+1.65f*ramp(tongue,.74f,1)));
    }
};

struct Foley {
    using Clip=std::vector<float>;
    std::array<std::vector<Clip>,4> bank;
    struct Player { const Clip* clip=nullptr; size_t pos=0; float gain=0; };
    Player players[8]{};
    unsigned next=0, take[4]{};
    void play(int group,float gain) {
        auto &b=bank[group];
        if(!b.empty()) players[next++%8]={&b[take[group]++%b.size()],0,gain};
    }
    float run() {
        float s=0;
        for(auto &p:players) if(p.clip && p.pos<p.clip->size()) s+=(*p.clip)[p.pos++]*p.gain;
        return s;
    }
};

struct Voice {
    Foley foley;
    Tongue tongue;
    Granular granular;
    Speech speech;
    bool grains=false;
    float blend=0,gate=0,pop=0,inflection=0;
    Resonator filters[4];
    int notes[128]{}, velocity[128]{}, count=0, tick=0;
    uint32_t seed=78191;
    float target[3]={64/127.f,51/127.f,0},m=.504f,f=.402f,t=0;
    float hz=220,goal=220,bend=0,phase=0,sub=1,flutter=0,jitter=0,shimmer=1;
    float env=0,accent=0,vel=.7f,breath=0,rasp=0,body=0,lp=0,dc=0;
    float growl=0,cry=0,trill=0,strain=0,fall=0;
    float metal=0,wind=0,windLow=0;
    float highPhase=0,roughPhase=0,lipPhase=0,lip=0,rumble=0;
    float random() {
        seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
        return (seed>>8)*(1.f/8388608)-1;
    }
    void pitch() {
        if(!count) return;
        int n=notes[count-1];
        goal=440*std::exp2((n-69+bend)/12);
        vel=velocity[n]/127.f;
    }
    void note(int n,int v) {
        int before=count;
        for(int i=0;i<count;i++) if(notes[i]==n) {
            std::move(notes+i+1,notes+count,notes+i);
            --count;
            break;
        }
        if(v) {
            notes[count++]=n;
            velocity[n]=v;
            pitch();
            float dice=random();
            speech.trigger(target[0],dice,random());
            m=target[0];
            tick=0;
            if(!before || (count==before && notes[count-1]==n)) {
                if(env<.02f) hz=goal;
                accent=vel;
                fall=vel;
                lipPhase=0;
                roughPhase=0;
                foley.play(0,.24f*vel);
                foley.play(v>94?1:2,.16f);
            }
        } else if(before && !count) foley.play(3,.19f*vel);
        else pitch();
    }
    void tune() {
        m+=.028f*(target[0]-m);
        f+=.034f*(target[1]-f);
        t+=.048f*(target[2]-t);
        growl=ramp(f,.40f,.56f)*(1-.96f*ramp(f,.69f,.86f));
        cry=ramp(f,.64f,.87f);
        strain=ramp(f,.85f,1);
        metal=ramp(f,.84f,.99f);
        if(count) speech.step(grains?0:t);
        float travel=m-speech.attackMouth;
        float mouth=mix(speech.position,8*m,sat(7*std::abs(travel)));
        trill=ramp(mouth,7,8);
        float pos=std::clamp(mouth-.45f*cry*accent+.26f*growl*std::sin(roughPhase),0.f,8.f);
        int i=std::min(7,int(pos));
        auto &a=mouths[i], &b=mouths[i+1];
        auto lerp=[&](float x,float y){return mix(x,y,pos-i);};
        breath=lerp(a.air,b.air)+.045f*strain;
        rasp=lerp(a.rasp,b.rasp);
        body=lerp(a.body,b.body);
        constexpr float open[]={990,1580,2780,3480};
        constexpr float screamGain[]={1,.88f,.68f,.32f};
        for(int j=0;j<4;j++) {
            float freq=lerp(a.hz[j],b.hz[j])*(.98f-.24f*growl+.045f*lip*trill);
            float opening=cry*(.48f+.3f*fall)*(1-.65f*trill)*(1-.6f*sat(7*std::abs(travel)));
            freq=mix(freq,open[j],opening)*(1+.09f*cry+.055f*strain*std::sin(roughPhase+j));
            freq*=1+.19f*std::tanh(6*travel);
            float width=(85+45*j+.18f*hz)*lerp(a.width,b.width)*(1+.48f*cry);
            float gain=mix(lerp(a.gain[j],b.gain[j]),screamGain[j],opening);
            filters[j].tune(freq,width,gain*std::sqrt(freq/550));
        }
        tick=16;
    }
    float run() {
        if(!tick) tune();
        --tick;
        float air=random();
        hz+=(goal-hz)*.0019f;
        flutter+=.00069f;
        if(flutter>2*pi) flutter-=2*pi;
        roughPhase+=2*pi/rate*(31+21*m+29*cry+6*std::sin(flutter));
        if(roughPhase>=2*pi) roughPhase-=2*pi;
        float rough=std::sin(roughPhase);
        lipPhase+=2*pi/rate*(12+24*f+14*fall+3*std::sin(flutter));
        if(lipPhase>=2*pi) lipPhase-=2*pi;
        lip=std::tanh(3.2f*std::sin(lipPhase));
        inflection+=.004f*(speech.inflection-inflection);
        float dt=hz/rate*(1+inflection+jitter+(.0035f+.026f*cry)*std::sin(flutter)+.06f*accent
                          +.042f*growl*rough+.084f*trill*lip);
        phase+=dt;
        if(phase>=1) {
            phase-=1;
            sub=-sub;
            jitter=random()*(.001f+.004f*rasp+.026f*growl+.055f*strain);
            shimmer=1+random()*(.017f+.21f*growl+.23f*strain);
        }
        float saw=2*phase-1;
        if(phase<dt) saw+=std::pow(1-phase/dt,2.f);
        else if(phase>1-dt) saw-=std::pow(1+(phase-1)/dt,2.f);
        lp+=(saw-lp)*(.07f+.56f*f);
        float source=mix(lp,saw,.18f+.65f*f)*shimmer;
        float low=sub*std::sin(pi*phase);
        rumble+=.028f*(air-rumble);
        float throat=std::tanh(3.8f*low+1.6f*source+3*rumble);
        source=std::tanh(source*(1+2*f+rasp));
        source=mix(source,.77f*throat+.53f*source*(1+.91f*sub),growl);
        source*=1+.34f*growl*rough;
        float leap=1+.64f*fall-.92f*accent+.084f*rough+.035f*std::sin(flutter);
        float highDt=std::min(.28f,dt*(2+strain*.87f+sat((210-hz)/145))*leap);
        highPhase+=highDt;
        if(highPhase>=1) highPhase-=1;
        float fold=2*pi*highPhase;
        float wail=std::tanh(3.9f*std::sin(fold+(.68f+.25f*strain)*std::sin(fold)+strain*.6f*rough));
        source=mix(source,(.39f*source+.88f*wail)*(.81f+.38f*rough),cry);
        wind+=.32f*(air-wind);
        windLow+=.07f*(wind-windLow);
        float torn=std::tanh(2.6f*(.58f*wail+.45f*throat+.25f*low+1.85f*(wind-windLow)));
        float voiced=mix(source,torn*(.77f+.32f*rough+.21f*sub),metal);
        gate+=.011f*(speech.gate-gate);
        pop+=.052f*((count?speech.burst:0.f)-pop);
        float input=gate*(voiced+air*(breath+.28f*accent+.14f*growl*std::abs(throat)))
                    +pop*(air*.61f+.26f);
        float s=gate*(body*voiced+.16f*growl*low);
        for(auto &filter:filters) s+=filter.run(input);
        s=mix(s,.71f*std::tanh(2.7f*s)+.14f*gate*throat,metal);
        s*=1+trill*(.55f*lip-.32f);
        s=mix(s,.83f*std::tanh(2.1f*s),.62f*growl+.65f*cry);
        s*=1-.39f*growl-.13f*cry;
        env+=((count?(.34f+.66f*vel):0)-env)*(count?.004f:.00048f);
        accent*=.9986f;
        fall*=.99973f;
        s=env*s+foley.run();
        dc+=.002f*(s-dc);
        float elastic=tongue.run(s-dc,t,hz,count?speech.pull:0);
        float grain=granular.run(s-dc,t,air,count || env>.005f);
        blend+=.003f*((grains?1.f:0.f)-blend);
        return .62f*std::tanh(1.42f*mix(elastic,grain,blend));
    }
};
}
