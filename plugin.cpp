#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "voice.h"

using namespace juce;

class CeramicProcessor final : public AudioProcessor {
public:
    AudioParameterInt* knobs[3]{};
    AudioParameterBool* granular;
    std::atomic<int> note{-1};
    std::atomic<float> level{0};
    std::atomic<int> audition{-1};
    int clips=0;

    CeramicProcessor() : AudioProcessor(BusesProperties().withOutput("Out",AudioChannelSet::stereo(),true)) {
        const char* names[]={"Mouth","Flesh","Tongue"};
        const char* ids[]={"mouth","flesh","tongue"};
        const int defaults[]={64,51,0};
        for(int i=0;i<3;i++) {
            knobs[i]=new AudioParameterInt(ParameterID{ids[i],1},names[i],0,127,defaults[i]);
            addParameter(knobs[i]);
        }
        granular=new AudioParameterBool(ParameterID{"granular",1},"Granular",false);
        addParameter(granular);
        loadFoley();
    }

    const String getName() const override { return "Ceramic Vowel Synth"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.5; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return "Babble"; }
    void changeProgramName(int,const String&) override {}
    bool hasEditor() const override { return true; }
    AudioProcessorEditor* createEditor() override;
    bool isBusesLayoutSupported(const BusesLayout& b) const override {
        return b.getMainInputChannelSet().isDisabled() &&
               (b.getMainOutputChannelSet()==AudioChannelSet::stereo() || b.getMainOutputChannelSet()==AudioChannelSet::mono());
    }
    void getStateInformation(MemoryBlock& data) override {
        MemoryOutputStream stream(data,false);
        stream.writeInt(1);
        for(auto* p:knobs) stream.writeByte((char)p->get());
        stream.writeBool(granular->get());
    }
    void setStateInformation(const void* data,int bytes) override {
        if(bytes!=8 || !data) return;
        MemoryInputStream stream(data,(size_t)bytes,false);
        if(stream.readInt()!=1) return;
        for(auto* p:knobs) *p=stream.readByte()&127;
        *granular=stream.readBool();
    }
    void prepareToPlay(double sampleRate,int) override {
        step=ceramic::rate/std::max(1.,sampleRate);
        reset();
    }
    void releaseResources() override { reset(); }
    void reset() override {
        synth.count=0;
        synth.env=synth.accent=synth.fall=synth.dc=synth.bend=0;
        synth.speech.family=-1;
        synth.granular.ring.fill(0);
        synth.granular.tail=0;
        synth.granular.captured=0;
        synth.tongue={};
        for(auto& filter:synth.filters) filter={};
        for(auto& player:synth.foley.players) player={};
        synth.tick=0;
        phase=0;
        older=newer=0;
        note=-1;
        preview=-1;
        audition=-1;
        level=0;
    }
    void processBlock(AudioBuffer<float>& buffer,MidiBuffer& midi) override {
        ScopedNoDenormals noDenormals;
        for(int i=0;i<3;i++) synth.target[i]=knobs[i]->get()/127.f;
        synth.grains=granular->get();
        int key=audition.load();
        if(key!=preview) {
            if(preview>=0) synth.note(preview,0);
            preview=key;
            if(key>=0) synth.note(key,103);
        }
        float peak=0;
        int cursor=0;
        auto render=[&](int end) {
            while(cursor<end) {
                phase+=step;
                while(phase>=1) {
                    older=newer;
                    newer=synth.run();
                    phase-=1;
                }
                float out=step==1 ? newer : ceramic::mix(older,newer,float(phase));
                peak=std::max(peak,std::abs(out));
                for(int ch=0;ch<buffer.getNumChannels();ch++) buffer.setSample(ch,cursor,out);
                ++cursor;
            }
        };
        for(auto event:midi) {
            render(jlimit(0,buffer.getNumSamples(),event.samplePosition));
            if(event.numBytes>3) continue;
            auto msg=event.getMessage();
            if(msg.isNoteOnOrOff()) synth.note(msg.getNoteNumber(),msg.isNoteOn()?msg.getVelocity():0);
            else if(msg.isPitchWheel()) {
                synth.bend=(msg.getPitchWheelValue()-8192)/4096.f;
                synth.pitch();
            } else if(msg.isAllNotesOff() || msg.isAllSoundOff()) {
                synth.count=0;
                synth.bend=0;
                if(msg.isAllSoundOff()) reset();
            } else if(msg.isController()) {
                int cc=msg.getControllerNumber();
                int i=cc==1?1:cc-16;
                if(i>=0 && i<3) {
                    *knobs[i]=msg.getControllerValue();
                    synth.target[i]=knobs[i]->get()/127.f;
                }
            }
        }
        midi.clear();
        render(buffer.getNumSamples());
        note=synth.count?synth.notes[synth.count-1]:-1;
        level=std::max(peak,level.load()*.87f);
    }
private:
    ceramic::Voice synth;
    int preview=-1;
    double phase=0,step=1;
    float older=0,newer=0;
    void loadFoley() {
        auto dir=File::getSpecialLocation(File::currentExecutableFile).getParentDirectory();
        if(dir.getFileName().endsWithIgnoreCase("-win") && dir.getParentDirectory().getFileName()=="Contents")
            dir=dir.getParentDirectory().getParentDirectory().getParentDirectory();
        dir=dir.getChildFile("foley");
        WavAudioFormat wav;
        const char* folders[]={"lips","tongue","breath","release"};
        for(int i=0;i<4;i++) {
            auto files=dir.getChildFile(folders[i]).findChildFiles(File::findFiles,false,"*.wav");
            files.sort();
            auto& bank=synth.foley.bank[i];
            for(auto file:files) {
                if(bank.size()>=32) break;
                auto input=file.createInputStream();
                if(!input) continue;
                std::unique_ptr<AudioFormatReader> reader(wav.createReaderFor(input.release(),true));
                if(!reader || reader->sampleRate<8000 || reader->sampleRate>384000 ||
                   reader->lengthInSamples<1 || reader->lengthInSamples>2*reader->sampleRate) continue;
                int n=(int)reader->lengthInSamples;
                AudioBuffer<float> data(2,n);
                if(!reader->read(&data,0,n,0,true,true)) continue;
                double ratio=reader->sampleRate/ceramic::rate;
                std::vector<float> clip((size_t)std::ceil(n/ratio));
                auto mono=[&](int j){return .5f*(data.getSample(0,j)+data.getSample(1,j));};
                for(size_t j=0;j<clip.size();j++) {
                    double p=j*ratio;
                    int k=std::min(n-1,int(p));
                    float x=ceramic::mix(mono(k),mono(std::min(n-1,k+1)),float(p-k));
                    clip[j]=std::isfinite(x)?jlimit(-1.f,1.f,x):0.f;
                }
                bank.push_back(std::move(clip));
                ++clips;
            }
        }
    }
};

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CeramicProcessor; }

class Face final : public AudioProcessorEditor, private Timer {
    CeramicProcessor& proc;
    const Colour ink{0xff241c26}, paper{0xfff4e9d8}, rose{0xffe49192}, red{0xffae344a}, blue{0xff367d88};
    int drag=-1,initial=0,hover=-1;
    bool track=false;
    float energy=0;
    const Point<float> centres[3]={{309,177},{451,161},{380,342}};
    static Rectangle<float> scale(int i) {
        return {i==1?584.f:44.f,i==2?348.f:194.f,132.f,20.f};
    }
    void setTrack(float x) {
        auto bounds=scale(drag);
        *proc.knobs[drag]=jlimit(0,127,roundToInt(127*(x-bounds.getX())/bounds.getWidth()));
    }

    void timerCallback() override {
        energy+=.33f*(proc.level.load()-energy);
        repaint();
    }
    int hit(Point<float> p) const {
        for(int i=0;i<3;i++)
            if(p.getDistanceFrom(centres[i])<(i==2?51:62) || scale(i).contains(p)) return i;
        if(Rectangle<float>(288,395,184,32).contains(p)) return 3;
        if(Rectangle<float>(32,450,696,49).contains(p)) return 4;
        return -1;
    }
    void mouseMove(const MouseEvent& e) override {
        hover=hit(e.position);
        setMouseCursor(hover<0?MouseCursor::NormalCursor:MouseCursor::PointingHandCursor);
    }
    void mouseExit(const MouseEvent&) override { hover=-1; }
    void mouseDown(const MouseEvent& e) override {
        int i=hit(e.position);
        if(i==3) {
            proc.granular->beginChangeGesture();
            *proc.granular=e.x>=380;
            proc.granular->endChangeGesture();
        } else if(i==4) {
            proc.audition=48+(e.x-32)/58;
        } else if(i>=0) {
            AudioProcessorParameter* p=proc.knobs[i];
            p->beginChangeGesture();
            if(e.mods.isPopupMenu() || e.getNumberOfClicks()>1) {
                p->setValueNotifyingHost(p->getDefaultValue());
                p->endChangeGesture();
            } else {
                drag=i;
                initial=proc.knobs[i]->get();
                track=scale(i).contains(e.position);
                if(track) setTrack(e.position.x);
            }
        }
    }
    void mouseDrag(const MouseEvent& e) override {
        if(drag>=0) {
            if(track) { setTrack(e.position.x); return; }
            float delta=(drag==2?1.f:-1.f)*e.getDistanceFromDragStartY();
            *proc.knobs[drag]=jlimit(0,127,initial+roundToInt(delta*(e.mods.isShiftDown()?.18f:1.f)));
        } else if(proc.audition>=0 && hit(e.position)==4) proc.audition=48+(e.x-32)/58;
    }
    void mouseUp(const MouseEvent&) override {
        if(drag>=0) proc.knobs[drag]->endChangeGesture();
        drag=-1;
        proc.audition=-1;
    }
public:
    explicit Face(CeramicProcessor& p) : AudioProcessorEditor(p),proc(p) {
        setSize(760,526);
        startTimerHz(30);
    }
    ~Face() override {
        stopTimer();
        proc.audition=-1;
        if(drag>=0) proc.knobs[drag]->endChangeGesture();
    }
    void paint(Graphics& g) override {
        g.fillAll(paper);
        auto text=[&](String s,float x,float y,float w,float h,float size,Colour colour,bool mono=false) {
            g.setColour(colour);
            g.setFont(Font(FontOptions(mono?"Consolas":"Georgia",size,Font::bold)));
            g.drawText(s,Rectangle<float>(x,y,w,h),Justification::centred,false);
        };
        auto oval=[&](float x,float y,float w,float h,Colour c) {
            g.setColour(c);
            g.fillEllipse(x-w*.5f,y-h*.5f,w,h);
        };
        auto shape=[&](Path& path,Colour c,float width) {
            g.setColour(c);
            g.fillPath(path);
            g.setColour(ink);
            g.strokePath(path,PathStrokeType(width,PathStrokeType::curved));
        };
        int v[3]={proc.knobs[0]->get(),proc.knobs[1]->get(),proc.knobs[2]->get()};
        const char* words[]={"MOM","BOULA","KATIKU","WARIM","MAKIBO","LIBULET","RAHAK","TIKRAB","RANDOM"};
        bool grain=proc.granular->get();
        int key=proc.note.load();
        text("Ceramic",25,12,164,45,41,ink);
        text("V O W E L   S Y N T H",28,56,158,17,13,red,true);
        text("BABBLE  /  05",584,26,144,20,16,ink,true);
        text("FOLEY  "+String(proc.clips),584,48,144,17,13,red,true);
        oval(380,380,278,18,ink.withAlpha(.12f));
        for(int side:{-1,1}) {
            oval(380+side*154,218,58,87,ink);
            oval(380+side*154,218,52,81,rose);
            oval(380+side*158,220,25,48,red);
        }
        Path skull;
        skull.startNewSubPath(231,221);
        skull.cubicTo(201,85,294,34,374,39);
        skull.cubicTo(485,24,551,112,529,236);
        skull.cubicTo(514,347,477,381,380,381);
        skull.cubicTo(277,381,246,337,231,221);
        skull.closeSubPath();
        shape(skull,rose,3.8f);
        oval(374,60,78,9,paper.withAlpha(.36f));
        for(int i=0;i<2;i++) {
            float x=centres[i].x,y=centres[i].y;
            float angle=(v[i]/127.f-.5f)*4.65f;
            float dx=std::sin(angle),dy=-std::cos(angle);
            oval(x,y+5,118,123,red);
            oval(x,y,116,118,ink);
            oval(x,y,110,112,paper);
            for(int j=0;j<=16;j++) {
                float a=(j/16.f-.5f)*4.65f;
                oval(x+64*std::sin(a),y-64*std::cos(a),j%4?3:5,j%4?3:5,ink);
            }
            float px=x+dx*28,py=y+dy*28;
            oval(px,py,50,50,ink);
            oval(px,py,45,45,(drag==i || hover==i)?red:blue);
            oval(px,py,25+energy*14,25+energy*14,ink);
            oval(px-7,py-7,10,10,paper);
            oval(px+4,py-12,4,4,paper);
        }
        Path nose;
        nose.startNewSubPath(381,172);
        nose.quadraticTo(374,207,359,224);
        nose.quadraticTo(368,242,400,225);
        g.setColour(ink);
        g.strokePath(nose,PathStrokeType(3.2f,PathStrokeType::curved,PathStrokeType::rounded));
        oval(387,226,11,6,ink);
        float jaw=energy*35;
        oval(380,304,189,116+jaw,ink);
        oval(380,304,182,109+jaw,red);
        oval(380,305,155,83+jaw,ink);
        for(int j=-3;j<=3;j++) {
            g.setColour(paper);
            g.fillRoundedRectangle(371.f+j*18.6f,261+j*j*1.6f-jaw*.43f,16.7f,17.f+(j%2?0:4),4);
        }
        float tip=336+v[2]*.408f+energy*9;
        Path tongue;
        tongue.startNewSubPath(334,321);
        tongue.cubicTo(343,295,415,291,426,321);
        tongue.cubicTo(428,tip+10,400,tip,382,tip);
        tongue.cubicTo(358,tip,332,tip+7,334,321);
        shape(tongue,(hover==2 || drag==2)?Colour(0xffff9aab):Colour(0xffed657e),3);
        g.setColour(red);
        g.drawLine(381,308,380,tip-13,2.4f);
        oval(356,315,14,6,paper.withAlpha(.66f));
        const char* names[]={"MOUTH","FLESH","TONGUE"};
        String modes[]={words[(v[0]*8+63)/127],
            v[1]<59?"VOICE":v[1]<95?"GROWL":v[1]<116?"SCREAM":"METAL",
            grain?(v[2]==0?"DRY":v[2]<60?"STRETCH":v[2]<100?"SMEAR":"FREEZE"):
                  (v[2]==0?"DRY":v[2]<60?"PLUCK":v[2]<100?"RUBBER":"SPLIT")};
        for(int i=0;i<3;i++) {
            float x=i==1?570:30, y=i==2?279:125;
            text(names[i],x,y,160,20,16,ink,true);
            text(modes[i],x,y+21,160,31,26,ink);
            text(String(v[i]).paddedLeft('0',3),x,y+55,160,18,17,red,true);
            g.setColour(ink.withAlpha(.28f));
            auto bounds=scale(i);
            g.drawHorizontalLine(int(bounds.getCentreY()),bounds.getX(),bounds.getRight());
            oval(bounds.getX()+bounds.getWidth()*v[i]/127.f,bounds.getCentreY(),7,7,red);
        }
        text(key<0?"--":MidiMessage::getMidiNoteName(key,true,true,4),570,282,160,49,38,ink);
        text("MONO   /   MIDI",570,331,160,20,14,red,true);
        g.setColour(ink);
        g.drawRoundedRectangle(288,395,184,32,15,1.5f);
        g.fillRoundedRectangle(grain?380.f:288.f,395,92,32,15);
        text("ELASTIC",288,395,92,32,15,grain?ink:paper,true);
        text("GRAIN",380,395,92,32,15,grain?paper:ink,true);
        for(int i=0;i<12;i++) {
            bool dark=MidiMessage::isMidiNoteBlack(48+i);
            bool lit=key>=0 && key%12==i;
            float x=32.f+58*i;
            g.setColour(lit?red:dark?ink:paper);
            g.fillRoundedRectangle(x,450,54,49,6);
            g.setColour(ink);
            g.drawRoundedRectangle(x,450,54,49,6,1.4f);
            text(MidiMessage::getMidiNoteName(48+i,true,false,4),x,450,54,49,16,lit||dark?paper:ink,true);
        }
    }
};

AudioProcessorEditor* CeramicProcessor::createEditor() { return new Face(*this); }
