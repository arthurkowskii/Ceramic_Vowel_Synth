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
    char consonant=0;
    void word(char onset,float vowel,float stress,float anchor) {
        consonant=onset;
        attackMouth=anchor;
        family=-1;
        spread*=.23f;
        Onset type=Glide;
        switch(onset) {
            case 'M': case 'N': type=M; break;
            case 'B': case 'P': type=B; break;
            case 'G': case 'K': type=K; break;
            case 'D': case 'T': type=T; break;
            case 'L': type=L; break;
            case 'R': type=R; break;
            case 'S': case 'Z': case 'F': type=Aspirate; break;
        }
        float target=2+4*vowel;
        syllable={type,target,target,180,stress};
    }
    void trigger(float mouth,float dice,float variation) {
        consonant=0;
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
        if(consonant) {
            bool soft=consonant=='B'||consonant=='G'||consonant=='D';
            float initial=consonant=='N'?5.4f:consonant=='F'?3.6f:
                          s.onset==Aspirate?6.f:closed[s.onset];
            if(stop) {
                pop=age-(soft?10:17);
                burst=ramp(pop,0,2)*(1-ramp(pop,2,soft?10:21))*(soft?.6f:1.f);
                opening=ramp(pop,0,soft?15:23);
            } else if(s.onset==Aspirate) {
                opening=ramp(age,28,58);
                burst=(consonant=='S'?.62f:consonant=='F'?.38f:.24f)*(1-opening);
            } else opening=ramp(age,s.onset==M?18:0,s.onset==Glide?76:49);
            position=mix(initial,s.end+spread,opening);
            float closedGain=stop?(soft?.16f:0.f):s.onset==M?.65f:consonant=='Z'?.48f:.14f;
            gate=s.stress*mix(closedGain,1,opening);
            if(s.onset==R) gate*=1-.68f*std::abs(std::sin(age*.15f))*(1-opening);
            inflection=.052f*s.stress*(1-ramp(age,12,100));
            pull=(1-opening)*.78f+.52f*burst-.42f*path;
            age=std::min(s.ms,age+dt*(1+.55f*tongue));
            return;
        }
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

struct Performance {
    enum MouthMode { Vowels, Chew, Warp };
    enum VoiceMode { Flesh, Choke, Melt, Fracture };
    int mouthMode=Vowels,voiceMode=Flesh;
    struct Motion {
        float fast=0,slow=0;
        float sample(float x,bool start) {
            if(start) fast=slow=x;
            fast+=.047f*(x-fast);
            slow+=.007f*(x-slow);
            float delta=fast-slow;
            return std::copysign(ramp(std::abs(delta),.046f,.235f),delta);
        }
    } left,right,tip;
    bool start=true,active=false;
    float chew=0,warp=0,choke=0,melt=0,fracture=0;
    float sweep=0,turn=0,flick=0,jaw=1,pressure=0,release=0,crush=0;
    float seal=0,opening=0,closing=0,bend=0,slip=0,speed=0,split=0;
    float chaos=.3721f,skip=0,held=0,grit=0,drip=0,delay=85,delayTarget=85,wave=0;
    float lag[4]{};
    std::array<float,4096> trail{};
    int write=0,steps=0;

    void tune(const float* target,float m,float f,bool playing) {
        auto fade=[&](float& x,bool on) {
            x=start?float(on):x+.032f*(float(on)-x);
            if(x<.0001f) x=0;
            if(x>.9999f) x=1;
        };
        fade(chew,mouthMode==Chew);
        fade(warp,mouthMode==Warp);
        fade(choke,voiceMode==Choke);
        fade(melt,voiceMode==Melt);
        fade(fracture,voiceMode==Fracture);
        active=chew+warp+choke+melt+fracture>0;
        sweep=left.sample(target[0],start || !playing);
        turn=right.sample(target[1],start || !playing);
        flick=tip.sample(target[2],start || !playing);
        start=false;
        if(!active) {
            pressure=release=crush=seal=split=skip=slip=speed=drip=0;
            steps=0;
            return;
        }
        jaw=.5f-.5f*std::cos(3*pi*m);
        float movement=sweep*std::sin(3*pi*m);
        opening=chew*std::max(0.f,movement);
        closing=chew*std::max(0.f,-movement);
        float clamp=choke*ramp(f,.14f,1);
        pressure+=((playing?clamp*clamp:0)-pressure)*(playing?.0036f:.025f);
        release=std::max(release*.994f,pressure*std::max(0.f,-turn)*choke);
        crush=std::max(crush*.985f,choke*std::max(0.f,turn));
        seal=sat(clamp+.24f*crush+.18f*chew*(1-jaw)*clamp-.84f*release);
        float drag=melt*f;
        float force=drag*(.74f*sweep+.86f*turn+.52f*flick+chew*(.5f-jaw));
        speed+=.00029f*(force-slip)-.014f*speed;
        slip=std::clamp(slip+speed,-1.f,1.f);
        wave+=.0034f;
        if(wave>=2*pi) wave-=2*pi;
        delayTarget=85+drag*(1030+674*slip+183*std::sin(wave)+84*chew*(1-jaw));
        split=fracture*sat(f+.26f*turn+.23f*closing+.14f*std::abs(flick));
        bend=.075f*opening-.067f*closing+.14f*release-.11f*crush
             -.22f*drag*slip+.09f*warp*sweep+.052f*split*turn;
    }
    float shape(float m,float mouth) const {
        float bite=1.6f+2.7f*jaw+1.6f*m+.38f*(opening-closing)-.68f*melt*slip;
        return std::clamp(mouth+chew*(bite-mouth)+warp*(1.15f*std::sin(2*pi*m)+.53f*sweep),0.f,8.f);
    }
    void band(int j,float m,float f,float& hz,float& width,float& gain) {
        if(!active) { lag[j]=hz; return; }
        float pinch=chew*(1-jaw);
        float liquid=melt*f;
        float angle=pi*(m*(1.5f+.31f*j)+.55f*j);
        float shift=warp*(1.12f*std::sin(angle)+.35f*sweep*(j%2?1:-1));
        shift+=pinch*(j==0?-.75f:.23f)+seal*(j==0?-.91f:.39f)
               +liquid*(.35f*std::sin(angle+slip*2)-.43f-.41f*slip)
               +split*(j%2?.46f:-.36f)+release*.32f;
        hz=std::clamp(hz*std::exp2(shift),100.f,9300.f);
        if(!lag[j]) lag[j]=hz;
        lag[j]+=(hz-lag[j])/(1+liquid*liquid*(95+183*j));
        hz=mix(hz,lag[j],liquid);
        width*=std::max(.32f,1-.56f*warp+.65f*pinch+.62f*seal-.48f*split+.42f*liquid);
        gain*=std::max(.12f,1+warp*(.34f*std::cos(angle)+.18f)
                         -(j?.48f:.13f)*pinch-(j?.53f:.12f)*seal+.34f*split);
    }
    void cycle() {
        chaos=3.96f*chaos*(1-chaos);
        skip=split*ramp(chaos,.3f,.84f);
    }
    float excite(float source,float low,float rough,float sub,float f) const {
        float lock=seal*(.64f+.36f*rough);
        source=mix(source,.72f*low+.36f*source*(1+sub),lock);
        source*=(1-.83f*seal*seal)*(1-.54f*chew*(1-jaw));
        source=mix(source,.65f*low+.66f*source*(1+.62f*sub),split);
        source*=1-.87f*skip;
        return source*(1+.42f*release+.24f*opening-.21f*melt*f);
    }
    float process(float x,float air,float f) {
        float bite=chew*(1-jaw);
        float snap=closing*(1+.9f*split)+crush+split*std::abs(turn);
        x+=air*(.21f*release+.14f*opening+.11f*snap);
        x=mix(x,.55f*std::tanh(x*(2+5*bite+6*seal)),sat(.8f*bite+.67f*seal));
        x*=(1-.78f*seal*seal)*(1-.42f*bite);
        if(split>0) {
            if(--steps<=0) {
                steps=1+int(split*split*(3+11*skip+5*bite));
                held=std::sin((2.3f+7*split+2*snap)*x);
            }
            grit+=.45f*(held-grit);
            x=mix(x,.49f*grit,split*.8f);
        }
        float wet=melt*f;
        delay+=.006f*(delayTarget-delay);
        float pos=write+4096-delay;
        int i=int(pos);
        float echo=mix(trail[i&4095],trail[(i+1)&4095],pos-i);
        drip+=(echo-drip)*(.4f-.25f*wet);
        trail[write]=std::tanh(x+drip*wet*(.66f+.18f*bite));
        write=(write+1)&4095;
        return mix(x,drip+.32f*x,wet*.85f);
    }
};

struct Voice {
    Performance gesture;
    Foley foley;
    Tongue tongue;
    Granular granular;
    Speech speech;
    bool grains=false,vowelsOnly=false;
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
            if(!vowelsOnly) {
                float dice=random();
                speech.trigger(target[0],dice,random());
            }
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
        gesture.tune(target,m,f,count>0);
        float flesh=f*(1-gesture.choke-gesture.melt-gesture.fracture);
        growl=ramp(flesh,.40f,.56f)*(1-.96f*ramp(flesh,.69f,.86f));
        cry=ramp(flesh,.64f,.87f);
        strain=ramp(flesh,.85f,1);
        metal=ramp(flesh,.84f,.99f);
        float travel=0,mouth=2+4*m;
        if(vowelsOnly || (count && speech.syllable.ms==0)) {
            speech={};
            speech.gate=1;
        } else {
            if(count) speech.step(grains?0:t);
            travel=m-speech.attackMouth;
            mouth=speech.consonant?std::clamp(speech.position+4*travel,0.f,8.f):
                  mix(speech.position,8*m,sat(7*std::abs(travel)));
        }
        if(gesture.active) mouth=gesture.shape(m,mouth);
        trill=ramp(mouth,7,8);
        float pos=std::clamp(mouth-.45f*cry*accent+.26f*growl*std::sin(roughPhase),0.f,8.f);
        int i=std::min(7,int(pos));
        auto &a=mouths[i], &b=mouths[i+1];
        auto lerp=[&](float x,float y){return mix(x,y,pos-i);};
        breath=lerp(a.air,b.air)+.045f*strain;
        rasp=lerp(a.rasp,b.rasp);
        body=lerp(a.body,b.body);
        if(gesture.active) {
            body*=1-.68f*gesture.warp-.56f*gesture.seal;
            rasp+=.38f*gesture.closing+.48f*gesture.split;
            breath*=1-.8f*gesture.seal;
        }
        constexpr float open[]={990,1580,2780,3480};
        constexpr float screamGain[]={1,.88f,.68f,.32f};
        for(int j=0;j<4;j++) {
            float freq=lerp(a.hz[j],b.hz[j])*(.98f-.24f*growl+.045f*lip*trill);
            float opening=cry*(.48f+.3f*fall)*(1-.65f*trill)*(1-.6f*sat(7*std::abs(travel)));
            freq=mix(freq,open[j],opening)*(1+.09f*cry+.055f*strain*std::sin(roughPhase+j));
            freq*=1+.19f*std::tanh(6*travel);
            float width=(85+45*j+.18f*hz)*lerp(a.width,b.width)*(1+.48f*cry);
            float gain=mix(lerp(a.gain[j],b.gain[j]),screamGain[j],opening);
            gesture.band(j,m,f,freq,width,gain);
            filters[j].tune(freq,width,gain*std::sqrt(freq/550));
        }
        tick=16;
    }
    float run() { return run(foley.run()); }
    float run(float clip) {
        if(!tick) tune();
        --tick;
        float air=random();
        hz+=(goal-hz)*(.0019f/(1+19*gesture.melt*f*f));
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
        if(gesture.active) dt=std::clamp(dt*(1+gesture.bend+.28f*gesture.skip*sub
                               +.044f*gesture.melt*f*std::sin(flutter)),.00001f,.45f);
        phase+=dt;
        if(phase>=1) {
            phase-=1;
            sub=-sub;
            if(gesture.active) gesture.cycle();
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
        if(gesture.active) voiced=gesture.excite(voiced,low,rough,sub,f);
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
        if(gesture.active) s=gesture.process(count || env>.001f?s:0,wind-windLow,f);
        else {
            gesture.trail[gesture.write]=0;
            gesture.write=(gesture.write+1)&4095;
        }
        env+=((count?(.34f+.66f*vel):0)-env)*(count?.004f:.00048f);
        accent*=.9986f;
        fall*=.99973f;
        s=env*s+clip;
        dc+=.002f*(s-dc);
        float elastic=tongue.run(s-dc,t,hz,count?speech.pull+(gesture.active?.76f*gesture.flick:0):0);
        float grain=granular.run(s-dc,t,air,count || env>.005f);
        blend+=.003f*((grains?1.f:0.f)-blend);
        return .62f*std::tanh(1.42f*mix(elastic,grain,blend));
    }
};
}
