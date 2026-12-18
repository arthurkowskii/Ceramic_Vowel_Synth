#pragma once
#include "voice.h"
#include "phrases.h"
#include <BinaryData.h>
#include <cstring>

namespace ceramic {

struct Larynx {
    enum Control { Singer, Size, Drift, Air, Split, Glaze, Glide, Bite, Total };
    using Controls=std::array<float,Total>;
    static constexpr Controls defaults={0,.5f,.45f,.065f,0,0,.30f,.32f};
    Controls target=defaults, p=defaults;
    Tongue tongue;
    Granular granular;
    Resonator shell[3], wind[2];

    struct Epoch {
        int centre[3]{3,3,3};
        float rateScale[3]{1,1,1};
        float upper=0;
        float amplitude=1;

        static int frames(int singer) { return singer?384:192; }
        static int base(int singer,int vowel) {
            constexpr int starts[]={0,5*192,5*(192+384)};
            return (starts[singer]+vowel*frames(singer))*129;
        }
        static int16_t read(int i) {
            static_assert(BinaryData::larynx_binSize==5*(192+384+384)*129*2);
            int16_t v;
            std::memcpy(&v,BinaryData::larynx_bin+2*i,2);
            return v;
        }
        float sample(int singer,int vowel,float offset) const {
            float pos=128*(centre[singer]+offset*rateScale[singer]);
            int i=int(pos);
            int at=base(singer,vowel)+frames(singer)+i;
            return mix(read(at),read(at+1),pos-i)/32768.f;
        }
        float render(float offset,int vowel,float mixVowel,float singer) const {
            auto voice=[&](int bank) {
                return mix(sample(bank,vowel,offset),sample(bank,vowel+1,offset),mixVowel);
            };
            float bass=upper==1?voice(2):voice(0);
            if(upper>0 && upper<1) bass=mix(bass,voice(2),upper)*(1+upper*(1-upper));
            return amplitude*mix(bass,voice(1),singer);
        }
    } old,current;

    float phase=0, hz=220, env=0, mouth=.5f, flesh=.4f, amount=0;
    float scan=0, travel=1, impulse=0, attack=0, velocity=0, sway=0;
    float noiseLP=0, low=0, dc=0, sign=1, period=1, movement=0, wet=0;
    float drive=0, depth=0, brightness=0, growl=0;
    int clock=0;
    uint32_t seed=0x6cb487;
    float noise() {
        seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
        return (seed>>8)*(1.f/8388608)-1;
    }
    struct Diction {
        int bank=-1,word=0,offset=0;
        float anchor=0,nucleus=0,start=0,age=0,opening=0,duration=0;
        float murmur=0,stress=1;
        bool stop=false,nasal=false,voiced=false,friction=false;
        char consonant=0;
        Resonator jet;

        void next(float knob) {
            int row=int(knob*100+.5f);
            if(row!=bank) {
                bank=row;
                word=offset=0;
            } else if(phrases[bank][word][offset+2]) offset+=2;
            else { word=(word+1)%5; offset=0; }
            auto* syllable=phrases[bank][word]+offset;
            anchor=knob;
            consonant=syllable[0];
            constexpr char vowels[]="UOAEI";
            nucleus=float(std::strchr(vowels,syllable[1])-vowels)*.25f;
            age=0;
            stress=offset==0?1.06f:syllable[2]?.84f:.94f;
            stop=std::strchr("PBKGTD",consonant)!=nullptr;
            nasal=consonant=='M'||consonant=='N';
            voiced=std::strchr("BDGZ",consonant)!=nullptr;
            friction=std::strchr("FSZ",consonant)!=nullptr;
            bool lip=std::strchr("MBPW",consonant)!=nullptr;
            bool back=consonant=='K'||consonant=='G';
            start=lip?.025f:back?.40f:consonant=='R'?.54f:consonant=='L'?.68f:.91f;
            opening=stop?(voiced?12:19):nasal?26:friction?30:0;
            duration=stop?(voiced?18:24):nasal?31:friction?23:consonant=='W'?78:45;
            float centre=lip?950:back?1950+850*nucleus:consonant=='F'?2900:consonant=='S'?5650:4100;
            jet.tune(centre,lip?710:back?850:1560,1);
        }
        float position(float knob) const {
            float t=ramp(age,opening,opening+duration);
            return sat(mix(start,nucleus,t*t*(3-2*t))+knob-anchor);
        }
        float articulate(float source,float air,float bite) {
            float t=ramp(age,opening,opening+duration);
            float release=age-opening;
            float burst=ramp(release,0,1.4f)*(1-ramp(release,1.4f,voiced?10:21));
            float noise=jet.run(air);
            murmur+=(source-murmur)*(consonant=='M'?.041f:.074f);
            float initial=source*.48f;
            if(stop) initial=voiced?.25f*murmur:0;
            if(nasal) initial=.88f*murmur;
            if(friction) initial=(voiced?.44f*murmur:0)+noise*(consonant=='F'?.23f:.32f);
            if(consonant=='R') initial=source*(.52f+.44f*std::cos(.29f*age));
            if(consonant=='L') initial=mix(murmur,source,.31f);
            float sound=mix(initial,source,t);
            if(stop) sound+=burst*noise*(voiced?.23f:.45f);
            float fadeIn=ramp(age,0,4);
            age=std::min(250.f,age+1000.f/rate);
            return mix(source,sound,fadeIn*(.65f+.35f*bite))*mix(1,stress,fadeIn*(1-ramp(age,90,240)));
        }
    } diction;
    void begin(const Voice& v,bool detached,float knob,bool words) {
        if(words) diction.next(knob);
        else diction.bank=-1;
        velocity=v.vel;
        impulse=velocity;
        if(detached) {
            scan=0; travel=1; attack=1;
            if(env<.005f) {
                hz=v.goal; phase=0; sign=1; clock=0;
                mouth=words?diction.position(v.target[0]):v.target[0];
                flesh=v.target[1]; amount=v.target[2];
                p=target;
                epoch();
                old=current;
            }
        }
    }
    void epoch() {
        old=current;
        sign=-sign;
        float drift=0;
        float formant=std::exp2((.5f-p[Size])*1.8f+.17f*(flesh-.4f)+.045f*movement);
        float u=ramp(hz,151,226);
        current.upper=u*u*(3-2*u);
        constexpr float reference[]={130,267,261};
        for(int s=0;s<3;s++) {
            int n=Epoch::frames(s);
            int centre=3+int(scan*(n-7));
            current.centre[s]=centre;
            int v=std::min(3,int(mouth*4));
            float freq=.01f*mix(Epoch::read(Epoch::base(s,v)+centre),
                                Epoch::read(Epoch::base(s,v+1)+centre),mouth*4-v);
            float weight=s==1?p[Singer]:(1-p[Singer])*(s==2?current.upper:1-current.upper);
            drift+=(freq/reference[s]-1)*weight;
            float ratio=freq*formant/hz;
            current.rateScale[s]=.50f+.94f*sat((ratio-.50f)/.94f);
        }
        float rough=sat(p[Split]+.85f*ramp(flesh,.68f,1));
        current.amplitude=1+sign*rough*.76f+noise()*(.033f*p[Drift]+rough*.11f);
        period=1+drift*p[Drift]*1.7f+noise()*(.0028f*p[Drift]+.024f*rough)
               +sign*rough*.088f;
    }
    void tune(const Voice& v) {
        for(int i=0;i<Total;i++) p[i]+=.036f*(target[i]-p[i]);
        float change=(diction.bank>=0?diction.position(v.target[0]):v.target[0])-mouth;
        movement+=.085f*(std::tanh(change*12)-movement);
        mouth+=change*(1-std::exp(-1.f/(3+600*p[Glide]*p[Glide])));
        flesh+=.04f*(v.target[1]-flesh);
        amount+=.05f*(v.target[2]-amount);
        growl=ramp(flesh,.62f,1);
        drive=.78f+flesh*.86f+growl*1.9f;
        brightness=1.6f*(flesh-.40f)+p[Bite]*.13f;
        depth=p[Air]*.58f+.23f*sat(1-3*flesh)+.13f*growl;
        float aperture=1-std::abs(2*mouth-1);
        float tract=std::exp2((.5f-p[Size])*1.55f);
        wind[0].tune(tract*(270+530*aperture),160,1);
        wind[1].tune(tract*(790+1620*mouth*mouth),260,.77f);
        constexpr float ratios[]={1,1.63f,2.78f};
        for(int i=0;i<3;i++) {
            float centre=(585+140*aperture+105*movement)*ratios[i]*tract;
            shell[i].tune(centre,15+63*(1-p[Glaze]),1.2f+.25f*i);
        }
        clock=16;
    }
    float run(const Voice& v,float foley) {
        if(!clock) tune(v);
        --clock;
        bool held=v.count>0;
        if(held) velocity=v.vel;
        env+=((held?(.26f+.74f*velocity):0)-env)*(held?.0036f:.00062f);
        hz+=.002f*(v.goal-hz);
        sway+=.00069f;
        if(sway>=2*pi) sway-=2*pi;
        float intonation=1-.058f*attack+.022f*impulse+.012f*p[Drift]*std::sin(sway);
        phase+=hz/rate*period*intonation;
        scan+=travel*(.36f+1.32f*p[Drift])/(rate*1.44f);
        if(scan>=1 || scan<0) { scan=sat(scan); travel=-travel; }
        if(phase>=1) { phase-=1; epoch(); }
        int vowel=std::min(3,int(4*mouth));
        float fraction=mouth*4-vowel;
        float left=old.render(phase,vowel,fraction,p[Singer]);
        float right=current.render(phase-1,vowel,fraction,p[Singer]);
        float voiced=mix(left,right,phase*phase*(3-2*phase));
        voiced*=1+.36f*(fraction*(1-fraction)+p[Singer]*(1-p[Singer]));
        low+=.085f*(voiced-low);
        voiced+=brightness*(voiced-low);
        float air=noise();
        noiseLP+=.36f*(air-noiseLP);
        float hiss=wind[0].run(noiseLP)+wind[1].run(noiseLP);
        float pressure=depth*(.72f+.27f*std::cos(2*pi*phase))+.43f*attack+.3f*std::abs(movement);
        float closure=held?1-sat(v.speech.age/46.f):0;
        float source=voiced*(1-.64f*attack)*(1-.72f*sat(1-4*flesh))+pressure*hiss;
        if(diction.bank>=0) source=diction.articulate(source,air,p[Bite]);
        else {
            if(held) source+=p[Bite]*(closure*(v.speech.gate-1)*source+v.speech.burst*(.6f*hiss+.12f*noiseLP));
            source+=p[Bite]*impulse*(.29f*noiseLP+.42f*voiced);
        }
        float dry=mix(source*drive,std::tanh(source*drive),.12f+.88f*growl)*(1-.33f*growl);
        float ceramic=0;
        for(auto& r:shell) ceramic+=r.run(dry+.32f*movement*noiseLP);
        float out=env*mix(dry,1.55f*ceramic,p[Glaze]*.85f)+foley;
        attack*=.99927f;
        impulse*=.9981f;
        dc+=.002f*(out-dc);
        float elastic=tongue.run(out-dc,amount,hz,held?impulse+.63f*movement:0);
        float grain=granular.run(out-dc,amount,air,held || env>.005f);
        wet+=.003f*((v.grains?1.f:0.f)-wet);
        float result=1.27f*mix(elastic,grain,wet);
        return std::abs(result)<.48f?result:std::copysign(.48f+.31f*std::tanh((std::abs(result)-.48f)/.31f),result);
    }
};
}
