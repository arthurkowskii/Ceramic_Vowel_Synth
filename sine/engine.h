#pragma once
#include <array>
#include <cmath>

class SineEngine
{
    static constexpr int size = 512, hop = 120, rate = 12000;
    static constexpr float bin = float(rate)/size;
    struct Tone { float hz=0, amp=0; };
    struct Voice
    {
        Tone now, delta;
        double phase=0;
        float sample(double step)
        {
            now.hz += delta.hz;
            now.amp += delta.amp;
            if (now.amp <= 0.f) return 0.f;
            phase += step * now.hz;
            if (phase >= 1.) phase -= 1.;
            return now.amp * float(std::sin(phase * juce::MathConstants<double>::twoPi));
        }
    };
    using Bank = std::array<Tone,16>;
    std::array<Voice,16> voices{};
    Bank target{};
    std::array<float,16> tracked{};
    juce::dsp::FFT fft{9};
    std::array<float,2*size> work{};
    std::array<float,size> x{}, window{};
    std::array<float,4> filter{};
    double step=0, clock=0;
    float pole=0, pitch=0, previous=0, age=0, note=0, attack=0;
    int count=0, remaining=0, mode=-1;

    float detectPitch() const
    {
        std::array<float,258> r{};
        float best=0;
        for (int lag=10; lag<=256; ++lag)
        {
            float xy=0, power=1.e-12f;
            for (int j=256; j<size; j+=2)
            {
                const float a=x[j], b=x[j-lag];
                xy+=a*b;
                power+=a*a+b*b;
            }
            r[lag]=2*xy/power;
            if (lag>11 && r[lag-1]>r[lag] && r[lag-1]>=r[lag-2])
                best=std::max(best,r[lag-1]);
        }
        for (int i=11;i<256;++i)
            if (r[i]>=std::max(.68f,best*.94f) && r[i]>r[i+1] && r[i]>=r[i-1])
            {
                const float d=.5f*(r[i+1]-r[i-1])/std::max(1.e-8f,2*r[i]-r[i-1]-r[i+1]);
                return rate/(i+d);
            }
        return 0;
    }

    void speech(float art)
    {
        constexpr int order=12;
        double r[order+1]{}, a[order+1]{1};
        for (int j=0;j<300;++j)
            work[j]=(x[j+212]-.96f*x[j+211])*window[j*511/299];
        for (int i=0;i<=order;++i)
            for (int j=i;j<300;++j) r[i]+=double(work[j])*work[j-i];
        double error=r[0]*1.0001+1.e-12;
        for (int i=1;i<=order;++i)
        {
            double sum=r[i];
            for (int k=1;k<i;++k) sum+=a[k]*r[i-k];
            const double reflection=std::clamp(-sum/error,-.999,.999);
            for (int k=1;k<=(i-1)/2;++k)
            {
                const double saved=a[k];
                a[k]+=reflection*a[i-k];
                a[i-k]+=reflection*saved;
            }
            if (i%2==0) a[i/2]*=1+reflection;
            a[i]=reflection;
            error*=1-reflection*reflection;
        }
        work.fill(0);
        for (int j=0;j<=order;++j) work[j]=float(a[j]);
        fft.performFrequencyOnlyForwardTransform(work.data(),true);
        constexpr float centre[]{500,1500,2600}, low[]{160,650,1600}, high[]{1050,2500,3900};
        int last=4;
        for (int i=0;i<3;++i)
        {
            float score=0;
            int peak=0;
            for (int k=last+3;k*bin<high[i];++k)
            {
                if (k*bin<low[i] || work[k]>=work[k-1] || work[k]>work[k+1]) continue;
                const float distance=std::abs(k*bin-centre[i])/centre[i];
                const float weight=1.f/((.001f+work[k])*(1.f+3*distance*distance));
                if (weight>score) { peak=k; score=weight; }
            }
            if (!peak) continue;
            last=peak;
            const float p=work[peak-1], q=work[peak], s=work[peak+1];
            const float hz=bin*(peak+.5f*(p-s)/std::max(1.e-8f,p+s-2*q));
            target[i]={centre[i]+(hz-centre[i])*art,1.f/(.002f+q)/std::sqrt(hz)};
        }
    }

    void spectral(float art)
    {
        for (int j=0;j<size;++j) work[j]=x[j]*window[j];
        fft.performFrequencyOnlyForwardTransform(work.data(),true);
        Bank peaks{};
        for (int k=2;k<220;++k)
        {
            const float p=work[k-1], q=work[k], s=work[k+1];
            if (q<=p || q<=s || q<=peaks.back().amp) continue;
            Tone t{bin*(k+.5f*(s-p)/(2*q-p-s)),q};
            for (auto& b: peaks) if (t.amp>b.amp) std::swap(b,t);
        }
        for (auto t: peaks)
        {
            if (t.amp<=peaks[0].amp*.02f) break;
            int slot=-1;
            float distance=1.e9f;
            for (int i=0;i<16;++i)
                if (!target[i].amp && std::abs(t.hz-tracked[i])<distance)
                {
                    slot=i;
                    distance=std::abs(t.hz-tracked[i]);
                }
            if (slot>=0)
            {
                tracked[slot]=t.hz;
                const float base=pitch>0 ? pitch : peaks[0].hz;
                t.hz=std::max(40.f,base+(t.hz-base)*art);
                target[slot]=t;
            }
        }
    }

    void ceramic(float art)
    {
        float change=0;
        for (int j=size-hop;j<size;++j) change+=std::abs(x[j]-x[j-1]);
        const float bright=std::clamp(change/(hop*level)*2.f,0.f,1.f);
        if (level>previous*1.65f || (pitch && note && std::abs(std::log2(pitch/note))>.095f))
        {
            age=0;
            attack=std::clamp(level/(previous+.005f),1.f,3.f)*.33f;
        }
        if (pitch) note=pitch;
        const float front=std::clamp(.5f*bright+(note ? .25f*std::log2(note/110.f) : .15f),0.f,1.f);
        const float gesture=attack*age*22.f*std::exp(-age*9.f);
        const float open=std::clamp(.2f+level+gesture-.25f*front,0.f,1.f);
        const float slide=std::exp(-age*24.f);
        target[0]={500+art*(540*open-240),.75f+.25f*open};
        target[1]={1500+art*(1200*front-510+300*gesture-320*slide),.24f+.32f*front+.16f*gesture};
        target[2]={2600+art*(480*front-140-220*gesture),.10f+.19f*bright+.1f*slide};
        if (mode==3 && pitch) target[3]={pitch,.85f};
        age=std::min(1.f,age+.01f);
    }

    void analyse(int selected,float articulation,float harmonicity)
    {
        float power=0;
        for (int j=size-hop;j<size;++j) power+=x[j]*x[j];
        level=std::sqrt(power/hop);
        target={};
        pitch=0;
        if (mode!=selected)
        {
            mode=selected;
            tracked={};
            previous=note=0;
        }
        else if (level>1.e-5f)
        {
            pitch=detectPitch();
            const float art=articulation<=.5f ? articulation*2 : .5f+articulation;
            if (mode==0) speech(art);
            else if (mode==1) spectral(art);
            else ceramic(art);
            previous=level;
        }
        else previous=note=0;
        float energy=0, sum=0;
        for (auto& t:target)
        {
            t.hz=std::clamp(t.hz,45.f,8500.f);
            if (pitch && t.amp)
                t.hz+=harmonicity*(pitch*std::max(1.f,std::round(t.hz/pitch))-t.hz);
            energy+=t.amp*t.amp;
            sum+=t.amp;
        }
        const float gain=std::min(.94f/(sum+1.e-12f),1.25f*level/std::sqrt(energy+1.e-20f));
        remaining=std::max(1,int(std::ceil((hop-clock)/(rate*step))));
        for (int i=0;i<16;++i)
        {
            auto& v=voices[i];
            auto& t=target[i];
            t.amp*=gain;
            if (!t.amp) t.hz=v.now.hz;
            if (!v.now.amp) v.now.hz=t.hz;
            v.delta={(t.hz-v.now.hz)/remaining,(t.amp-v.now.amp)/remaining};
        }
    }
public:
    float level=0;
    void prepare(double sr)
    {
        step=1./sr;
        pole=float(1.-std::exp(-2.*juce::MathConstants<double>::pi*5200./sr));
        voices={}; target={}; filter={}; x={}; tracked={};
        count=remaining=0; clock=0; mode=-1;
        level=previous=note=pitch=age=attack=0;
        for (int i=0;i<size;++i)
            window[i]=.5f-.5f*std::cos(juce::MathConstants<float>::twoPi*i/(size-1));
    }
    void process(float* audio,int n,int selected,float art,float harm)
    {
        if (mode<0) mode=selected;
        for (int j=0;j<n;++j)
        {
            float sample=std::isfinite(audio[j]) ? std::clamp(audio[j],-8.f,8.f) : 0.f;
            const float last=filter.back();
            for (auto& f:filter) { f+=pole*(sample-f); sample=f; }
            clock+=rate*step;
            if (clock>=1.)
            {
                clock-=1.;
                x[size-hop+count++]=sample+float(clock/(rate*step))*(last-sample);
                if (count==hop)
                {
                    count=0;
                    if (remaining)
                        for (int i=0;i<16;++i) voices[i].now=target[i];
                    analyse(selected,art,harm);
                    std::move(x.begin()+hop,x.end(),x.begin());
                }
            }
            float result=0;
            for (auto& v:voices) result+=v.sample(step);
            audio[j]=result;
            if (remaining && --remaining==0)
                for (int i=0;i<16;++i) { voices[i].now=target[i]; voices[i].delta={}; }
        }
    }
    void publish(SineMeter& meter) const
    {
        meter.input=level; meter.pitch=pitch;
        for (int i=0;i<16;++i)
        {
            meter.hz[i]=voices[i].now.hz;
            meter.amp[i]=voices[i].now.amp;
        }
    }
};
