#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#include "larynx.h"
#include "clay.h"

using namespace juce;

class CeramicProcessor final : public AudioProcessor {
public:
    AudioParameterInt* knobs[3]{};
    AudioParameterBool* granular;
    AudioParameterBool* engine;
    AudioParameterBool* phrases;
    AudioParameterBool* babbleWords;
    AudioParameterChoice *mouthMode,*voiceMode;
    AudioParameterBool *clayMode,*clayWords;
    AudioParameterFloat* anatomy[ceramic::Clay::Total];
    AudioParameterBool* wordMode() const {
        return clayMode->get()?clayWords:engine->get()?phrases:babbleWords;
    }
    std::atomic<int> cursorWord{-1};
    AudioParameterFloat* lab[ceramic::Larynx::Total];
    struct Lfo {
        AudioParameterBool* enabled;
        AudioParameterFloat *speed,*depth;
        double phase=0;
        std::atomic<float> value{0};
    } lfo[3];
    std::atomic<int> note{-1};
    std::atomic<float> level{0};
    std::atomic<int> audition{-1};
    MidiKeyboardState computer;
    std::atomic<bool> panic{false};
    int clips=0;
    MemoryBlock initialState;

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
        engine=new AudioParameterBool(ParameterID{"larynx",2},"Larynx",false);
        addParameter(engine);
        const char* controls[]={"Singer","Size","Drift","Air","Split","Glaze","Glide","Bite"};
        for(int i=0;i<ceramic::Larynx::Total;i++) {
            lab[i]=new AudioParameterFloat(ParameterID{String(controls[i]).toLowerCase(),2},
                controls[i],0.f,1.f,ceramic::Larynx::defaults[i]);
            addParameter(lab[i]);
        }
        constexpr float rates[]={.25f,.37f,.55f};
        for(int i=0;i<3;i++) {
            auto& l=lfo[i];
            String id=String(ids[i])+"Lfo",name=String(names[i])+" LFO";
            l.enabled=new AudioParameterBool(ParameterID{id,3},name,false);
            l.speed=new AudioParameterFloat(ParameterID{id+"Rate",3},name+" Rate",
                NormalisableRange<float>(.02f,12.f,.01f,.32f),rates[i]);
            l.depth=new AudioParameterFloat(ParameterID{id+"Depth",3},name+" Depth",0.f,1.f,i==0?1.f:.6f);
            addParameter(l.enabled);
            addParameter(l.speed);
            addParameter(l.depth);
        }
        phrases=new AudioParameterBool(ParameterID{"phrases",4},"Larynx Words",true);
        addParameter(phrases);
        babbleWords=new AudioParameterBool(ParameterID{"babbleWords",5},"Babble Words",true);
        addParameter(babbleWords);
        clayMode=new AudioParameterBool(ParameterID{"clay",6},"Clay",false);
        clayWords=new AudioParameterBool(ParameterID{"clayWords",6},"Clay Words",true);
        addParameter(clayMode);
        addParameter(clayWords);
        const char* parts[]={"Pressure","Tension","Contact","Coupling","Cavity","Damping","Shell","Flex"};
        for(int i=0;i<ceramic::Clay::Total;i++) {
            anatomy[i]=new AudioParameterFloat(ParameterID{"clay"+String(parts[i]),6},
                "Clay "+String(parts[i]),0.f,1.f,ceramic::Clay::defaults[i]);
            addParameter(anatomy[i]);
        }
        mouthMode=new AudioParameterChoice(ParameterID{"babbleMouthMode",7},"Babble Mouth Mode",
                                           StringArray{"Vowels","Chew","Warp"},0);
        voiceMode=new AudioParameterChoice(ParameterID{"babbleVoiceMode",7},"Babble Voice Mode",
                                           StringArray{"Flesh","Choke","Melt","Fracture"},0);
        addParameter(mouthMode);
        addParameter(voiceMode);
        getStateInformation(initialState);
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
    const String getProgramName(int) override { return "Ceramic"; }
    void changeProgramName(int,const String&) override {}
    bool hasEditor() const override { return true; }
    AudioProcessorEditor* createEditor() override;
    bool isBusesLayoutSupported(const BusesLayout& b) const override {
        return b.getMainInputChannelSet().isDisabled() &&
               (b.getMainOutputChannelSet()==AudioChannelSet::stereo() || b.getMainOutputChannelSet()==AudioChannelSet::mono());
    }
    void getStateInformation(MemoryBlock& data) override {
        MemoryOutputStream stream(data,false);
        stream.writeInt(7);
        for(auto* p:knobs) stream.writeByte((char)p->get());
        stream.writeBool(granular->get());
        stream.writeBool(engine->get());
        for(auto* p:lab) stream.writeFloat(p->get());
        for(auto& l:lfo) {
            stream.writeBool(l.enabled->get());
            stream.writeFloat(l.speed->get());
            stream.writeFloat(l.depth->get());
        }
        stream.writeBool(phrases->get());
        stream.writeBool(babbleWords->get());
        stream.writeBool(clayMode->get());
        stream.writeBool(clayWords->get());
        for(auto* param:anatomy) stream.writeFloat(param->get());
        stream.writeByte((char)mouthMode->getIndex());
        stream.writeByte((char)voiceMode->getIndex());
    }
    static int stateSize(int version) {
        constexpr int sizes[]={0,8,41,68,69,70,72+4*ceramic::Clay::Total,74+4*ceramic::Clay::Total};
        return version>=1 && version<=7?sizes[version]:0;
    }
    void setStateInformation(const void* data,int bytes) override {
        if(bytes<8 || !data) return;
        MemoryInputStream stream(data,(size_t)bytes,false);
        int version=stream.readInt();
        if(!stateSize(version) || bytes<stateSize(version)) return;
        for(auto* p:knobs) *p=stream.readByte()&127;
        *granular=stream.readBool();
        *engine=version>=2 && stream.readBool();
        for(int i=0;i<ceramic::Larynx::Total;i++) {
            float fallback=ceramic::Larynx::defaults[i];
            float value=version>=2?stream.readFloat():fallback;
            *lab[i]=std::isfinite(value)?jlimit(0.f,1.f,value):fallback;
        }
        for(auto& l:lfo) {
            *l.enabled=version>=3 && stream.readBool();
            for(auto* p:{l.speed,l.depth}) {
                float value=version>=3?stream.readFloat():NAN;
                if(std::isfinite(value)) *p=p->range.snapToLegalValue(value);
                else p->setValueNotifyingHost(static_cast<AudioProcessorParameter*>(p)->getDefaultValue());
            }
        }
        *phrases=version>=4 && stream.readBool();
        *babbleWords=version>=5 && stream.readBool();
        *clayMode=version>=6 && stream.readBool();
        *clayWords=version<6 || stream.readBool();
        for(int i=0;i<ceramic::Clay::Total;i++) {
            float fallback=ceramic::Clay::defaults[i];
            float value=version>=6?stream.readFloat():fallback;
            *anatomy[i]=std::isfinite(value)?jlimit(0.f,1.f,value):fallback;
        }
        *mouthMode=version>=7?jlimit(0,2,int(stream.readByte())):0;
        *voiceMode=version>=7?jlimit(0,3,int(stream.readByte())):0;
    }
    void prepareToPlay(double sampleRate,int) override {
        step=ceramic::rate/std::max(1.,sampleRate);
        reset();
    }
    void releaseResources() override { reset(); }
    void reset() override {
        larynx.~Larynx();
        new (&larynx) ceramic::Larynx();
        clay.~Clay();
        new (&clay) ceramic::Clay();
        clayMix=clayMode->get()?1.f:0.f;
        blend=engine->get()?1.f:0.f;
        synth.count=0;
        synth.gesture={};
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
        for(auto& l:lfo) l.phase=0;
        modClock=0;
        older=newer=0;
        note=-1;
        cursorWord=-1;
        preview=-1;
        audition=-1;
        level=0;
    }
    void processBlock(AudioBuffer<float>& buffer,MidiBuffer& midi) override {
        ScopedNoDenormals noDenormals;
        if(wrapperType==wrapperType_Standalone) {
            if(panic.exchange(false)) {
                computer.reset();
                reset();
            }
            computer.processNextMidiBuffer(midi,0,buffer.getNumSamples(),true);
        }
        float base[3],depth[3];
        double speed[3];
        for(int i=0;i<3;i++) {
            base[i]=knobs[i]->get()/127.f;
            depth[i]=lfo[i].enabled->get()?lfo[i].depth->get():0.f;
            speed[i]=lfo[i].speed->get()/ceramic::rate;
        }
        auto modulate=[&] {
            for(int i=0;i<3;i++) {
                float wave=depth[i]>0?std::sin(float(lfo[i].phase)*2*ceramic::pi):0.f;
                synth.target[i]=ceramic::sat(base[i]+.5f*depth[i]*wave);
            }
        };
        modulate();
        synth.grains=granular->get();
        for(int i=0;i<ceramic::Larynx::Total;i++) larynx.target[i]=lab[i]->get();
        for(int i=0;i<ceramic::Clay::Total;i++) clay.target[i]=anatomy[i]->get();
        float increment=engine->get()?.002f:-.002f;
        float clayIncrement=clayMode->get()?.002f:-.002f;
        bool words=wordMode()->get();
        bool babble=increment<0 && clayIncrement<0;
        synth.vowelsOnly=!words && babble;
        synth.gesture.mouthMode=synth.vowelsOnly?mouthMode->getIndex():0;
        synth.gesture.voiceMode=babble?voiceMode->getIndex():0;
        if(!words && larynx.diction.bank>=0) {
            larynx.diction.bank=-1;
            cursorWord=-1;
        }
        auto play=[&](int n,int velocity) {
            bool detached=!synth.count;
            synth.note(n,velocity);
            if(velocity) {
                larynx.begin(synth,detached,base[0],words);
                clay.begin(synth);
                auto& d=larynx.diction;
                if(words) {
                    synth.speech.word(d.consonant,d.nucleus,d.stress,d.anchor);
                    cursorWord=d.bank*15+d.word*3+d.offset/2;
                }
            }
        };
        int key=audition.load();
        if(key!=preview) {
            if(preview>=0) synth.note(preview,0);
            preview=key;
            if(key>=0) play(key,103);
        }
        float peak=0;
        int cursor=0;
        auto render=[&](int end) {
            while(cursor<end) {
                phase+=step;
                while(phase>=1) {
                    if(!modClock) modulate();
                    modClock=(modClock+1)&15;
                    for(int i=0;i<3;i++) {
                        auto& pos=lfo[i].phase;
                        if(depth[i]>0) pos+=speed[i]; else pos=0;
                        if(pos>=1) pos-=1;
                    }
                    older=newer;
                    float clip=synth.foley.run();
                    float a=synth.run(clip);
                    float b=larynx.run(synth,clip);
                    float c=clay.run(synth,clip,words);
                    blend=ceramic::sat(blend+increment);
                    clayMix=ceramic::sat(clayMix+clayIncrement);
                    newer=blend==1?b:ceramic::mix(a,b,blend);
                    if(clayMix>0) newer=clayMix==1?c:ceramic::mix(newer,c,clayMix);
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
            if(msg.isNoteOnOrOff()) play(msg.getNoteNumber(),msg.isNoteOn()?msg.getVelocity():0);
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
                    base[i]=knobs[i]->get()/127.f;
                    modulate();
                }
            }
        }
        midi.clear();
        render(buffer.getNumSamples());
        note=synth.count?synth.notes[synth.count-1]:-1;
        for(int i=0;i<3;i++) lfo[i].value=synth.target[i];
        level=std::max(peak,level.load()*.87f);
    }
private:
    ceramic::Voice synth;
    ceramic::Larynx larynx;
    ceramic::Clay clay;
    float clayMix=1;
    float blend=1;
    int preview=-1;
    int modClock=0;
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
    const bool standalone=proc.wrapperType==AudioProcessor::wrapperType_Standalone;
    static constexpr char keys[]="QZSEDFTGYHUJKOLP";
    bool down[16]{},space=false;
    std::unique_ptr<FileChooser> chooser;
    const File presetDir=File::getSpecialLocation(File::userApplicationDataDirectory)
        .getChildFile("Ceramic Vowel Synth/Presets");
    const MemoryBlock bubblegum{BinaryData::Bubblegum_ceramic,BinaryData::Bubblegum_ceramicSize};
    MemoryBlock selected,current;
    String presetName;
    static Rectangle<int> presetBox() { return {30,392,160,34}; }
    Array<File> presets() const {
        auto files=presetDir.findChildFiles(File::findFiles,false,"*.ceramic");
        files.sort();
        return files;
    }
    bool readPreset(const File& file,MemoryBlock& data) const {
        FileInputStream stream(file);
        if(!stream.openedOk()) return false;
        auto bytes=stream.getTotalLength();
        if(bytes<8 || bytes>int64(proc.initialState.getSize())) return false;
        if(CeramicProcessor::stateSize(stream.readInt())!=bytes || !stream.setPosition(0)) return false;
        data.setSize((size_t)bytes);
        return stream.read(data.getData(),(int)bytes)==bytes;
    }
    void selectPreset(const String& name,const MemoryBlock& data) {
        proc.setStateInformation(data.getData(),(int)data.getSize());
        proc.getStateInformation(selected);
        presetName=name;
        proc.updateHostDisplay(AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
    }
    void presetError(const String& message) {
        AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon,"Ceramic Presets",message,"OK",this);
    }
    void loadPreset(const File& file) {
        MemoryBlock data;
        if(readPreset(file,data)) selectPreset(file.getFileNameWithoutExtension(),data);
        else presetError("Invalid or unreadable preset: "+file.getFileName());
    }
    void choosePreset(bool save) {
        if(save && presetDir.createDirectory().failed()) {
            presetError("Cannot create "+presetDir.getFullPathName());
            return;
        }
        chooser=std::make_unique<FileChooser>(save?"Save preset as":"Load preset",
            save?presetDir.getChildFile("Untitled.ceramic"):presetDir,"*.ceramic",true,false,this);
        using Browser=FileBrowserComponent;
        int flags=Browser::canSelectFiles | (save?Browser::saveMode|Browser::warnAboutOverwriting:Browser::openMode);
        chooser->launchAsync(flags,[safe=Component::SafePointer<Face>(this),save](const FileChooser& dialog) {
            auto file=dialog.getResult();
            if(!safe || file==File()) return;
            if(!save) { safe->loadPreset(file); return; }
            if(!file.hasFileExtension(".ceramic")) {
                safe->presetError("Use the .ceramic extension.");
                return;
            }
            MemoryBlock data;
            safe->proc.getStateInformation(data);
            if(!file.replaceWithData(data.getData(),data.getSize())) {
                safe->presetError("Could not save "+file.getFullPathName());
                return;
            }
            safe->selected=data;
            safe->presetName=file.getFileNameWithoutExtension();
        });
    }
    void presetMenu() {
        PopupMenu menu;
        menu.addItem(1,"Bubblegum",true,current==bubblegum);
        menu.addItem(2,"Init",true,current==proc.initialState);
        auto files=presets();
        if(!files.isEmpty()) menu.addSectionHeader("User");
        for(int i=0;i<files.size();i++) menu.addItem(5+i,files[i].getFileNameWithoutExtension());
        menu.addSeparator();
        menu.addItem(3,"Save as...");
        menu.addItem(4,"Load file...");
        menu.showMenuAsync(PopupMenu::Options().withTargetComponent(this)
            .withTargetScreenArea(localAreaToGlobal(presetBox())).withMinimumWidth(160)
            .withDeletionCheck(*this),[safe=Component::SafePointer<Face>(this),files](int id) {
                if(!safe || !id) return;
                if(id==1) safe->selectPreset("Bubblegum",safe->bubblegum);
                else if(id==2) safe->selectPreset("Init",safe->proc.initialState);
                else if(id>=5) safe->loadPreset(files[id-5]);
                else safe->choosePreset(id==3);
            });
    }
    void releaseKeys(bool all) {
        for(int i=0;i<16;i++) if(down[i] && (all || !KeyPress::isKeyCurrentlyDown(keys[i]))) {
            proc.computer.noteOff(1,48+i,0);
            down[i]=false;
        }
        if(all || !KeyPress::isKeyCurrentlyDown(KeyPress::spaceKey)) space=false;
    }
    bool keyStateChanged(bool pressed) override {
        if(standalone && !pressed) releaseKeys(false);
        return false;
    }
    void focusLost(FocusChangeType) override {
        if(standalone) releaseKeys(true);
    }
    bool keyPressed(const KeyPress& key) override {
        if(!standalone || key.getModifiers().isCtrlDown() || key.getModifiers().isAltDown()) return false;
        int code=key.getKeyCode();
        if(code==KeyPress::escapeKey) {
            releaseKeys(true);
            proc.panic=true;
            return true;
        }
        if(code==KeyPress::spaceKey) {
            if(!space) {
                proc.granular->beginChangeGesture();
                *proc.granular=!proc.granular->get();
                proc.granular->endChangeGesture();
                space=true;
            }
            return true;
        }
        for(int i=0;i<16;i++) if(code==keys[i]) {
            if(!down[i]) proc.computer.noteOn(1,48+i,98.f/127);
            down[i]=true;
            return true;
        }
        return false;
    }
    static constexpr int labCount=ceramic::Larynx::Total;
    static constexpr int lfoStart=labCount+ceramic::Clay::Total;
    int panel=0;
    Slider sliders[lfoStart+6];
    std::unique_ptr<SliderParameterAttachment> links[lfoStart+6];
    const Point<float> centres[3]={{309,177},{451,161},{380,342}};
    static Rectangle<float> scale(int i) {
        return {i==1?584.f:44.f,i==2?348.f:194.f,132.f,20.f};
    }
    void setTrack(float x) {
        auto bounds=scale(drag);
        *proc.knobs[drag]=jlimit(0,127,roundToInt(127*(x-bounds.getX())/bounds.getWidth()));
    }

    void showControls() {
        bool clay=proc.clayMode->get();
        for(int i=0;i<lfoStart+6;i++)
            sliders[i].setVisible(i>=lfoStart?panel==7:panel==6 && (i>=labCount)==clay && (clay || proc.engine->get()));
    }
    void timerCallback() override {
        proc.getStateInformation(current);
        if(panel==6 && babble()) {
            panel=0;
            showControls();
            setSize(760,526);
        }
        if(panel==6) showControls();
        energy+=.33f*(proc.level.load()-energy);
        repaint();
    }
    bool babble() const { return !proc.clayMode->get() && !proc.engine->get(); }
    static Rectangle<float> modeButton(int i) {
        return {(i<4?25.f:565.f)+87*(i%2),75.f+25*((i/2)%2),83,22};
    }
    int hit(Point<float> p) const {
        if(presetBox().toFloat().contains(p)) return 20;
        for(int i=0;i<3;i++)
            if(p.getDistanceFrom(centres[i])<(i==2?51:62) || scale(i).contains(p)) return i;
        if(Rectangle<float>(288,395,184,32).contains(p)) return 3;
        if(Rectangle<float>(32,450,696,49).contains(p)) return 4;
        if(Rectangle<float>(518,23,216,30).contains(p)) return 5;
        if(babble()) {
            for(int i=0;i<8;i++) if(modeButton(i).contains(p)) return 12+i;
        } else {
            if(Rectangle<float>(570,65,160,30).contains(p)) return 6;
            if(Rectangle<float>(30,84,160,30).contains(p)) return 11;
        }
        if(Rectangle<float>(570,392,160,34).contains(p)) return 7;
        if(panel==7) for(int i=0;i<3;i++)
            if(Rectangle<float>(778,54.f+154*i,210,32).contains(p)) return 8+i;
        return -1;
    }
    void mouseMove(const MouseEvent& e) override {
        hover=hit(e.position);
        setMouseCursor(hover<0?MouseCursor::NormalCursor:MouseCursor::PointingHandCursor);
    }
    void mouseExit(const MouseEvent&) override { hover=-1; }
    void mouseDown(const MouseEvent& e) override {
        int i=hit(e.position);
        if(i==20) presetMenu();
        else if(i==5) {
            auto set=[](AudioParameterBool* flag,bool state) {
                if(flag->get()==state) return;
                flag->beginChangeGesture();
                *flag=state;
                flag->endChangeGesture();
            };
            if(e.x<662) set(proc.engine,e.x>=590);
            set(proc.clayMode,e.x>=662);
            showControls();
        } else if(i==6 || i==7) {
            panel=panel==i?0:i;
            showControls();
            setSize(panel?1010:760,526);
            repaint();
        } else if(i>=12) {
            int button=i-12;
            if(button!=1) {
                auto* param=button<4?proc.mouthMode:proc.voiceMode;
                param->beginChangeGesture();
                *param=button<4?std::max(0,button-1):button-4;
                param->endChangeGesture();
            }
            if(button<4) {
                proc.babbleWords->beginChangeGesture();
                *proc.babbleWords=button==1;
                proc.babbleWords->endChangeGesture();
            }
        } else if(i==11) {
            auto* mode=proc.wordMode();
            mode->beginChangeGesture();
            *mode=e.x>=110;
            mode->endChangeGesture();
        } else if(i>=8) {
            auto* on=proc.lfo[i-8].enabled;
            on->beginChangeGesture();
            *on=!on->get();
            on->endChangeGesture();
        } else if(i==3) {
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
        proc.getStateInformation(current);
        selected=current;
        if(current==bubblegum) presetName="Bubblegum";
        else if(current==proc.initialState) presetName="Init";
        else for(auto file:presets()) {
            MemoryBlock data;
            if(readPreset(file,data) && data==current) {
                presetName=file.getFileNameWithoutExtension();
                break;
            }
        }
        if(standalone) {
            setWantsKeyboardFocus(true);
            MessageManager::callAsync([safe=Component::SafePointer<Face>(this)] {
                if(!safe) return;
                if(safe->isShowing()) safe->grabKeyboardFocus();
                if(auto* holder=StandalonePluginHolder::getInstance())
                    for(auto device:MidiInput::getAvailableDevices())
                        if(device.name.containsIgnoreCase("AMEN") || device.name.containsIgnoreCase("Teensy"))
                            holder->deviceManager.setMidiInputDeviceEnabled(device.identifier,true);
            });
        }
        for(int i=0;i<lfoStart+6;i++) {
            auto& s=sliders[i];
            int j=i-lfoStart;
            auto* param=i<labCount?proc.lab[i]:j<0?proc.anatomy[i-labCount]:
                        (j%2?proc.lfo[j/2].depth:proc.lfo[j/2].speed);
            s.setSliderStyle(Slider::LinearHorizontal);
            s.setTextBoxStyle(Slider::NoTextBox,false,0,0);
            s.setName(param->getName(32));
            s.setBounds(778,j<0?86+51*(i<labCount?i:i-labCount):107+154*(j/2)+45*(j%2),210,23);
            s.setMouseClickGrabsKeyboardFocus(false);
            s.setColour(Slider::thumbColourId,rose);
            s.setColour(Slider::trackColourId,paper);
            s.setColour(Slider::backgroundColourId,blue);
            addChildComponent(s);
            links[i]=std::make_unique<SliderParameterAttachment>(*param,s);
        }
        setSize(760,526);
        startTimerHz(30);
    }
    ~Face() override {
        stopTimer();
        if(standalone) releaseKeys(true);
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
        bool moving=false;
        for(int i=0;i<3;i++) if(proc.lfo[i].enabled->get()) {
            moving=true;
            v[i]=roundToInt(proc.lfo[i].value.load()*127);
        }
        bool grain=proc.granular->get();
        int key=proc.note.load();
        text("Ceramic",25,12,164,45,41,ink);
        text("V O W E L   S Y N T H",28,56,158,17,13,red,true);
        bool clay=proc.clayMode->get();
        bool live=clay || proc.engine->get();
        bool speaking=proc.wordMode()->get();
        int left=live || speaking?0:proc.mouthMode->getIndex();
        int right=live?0:proc.voiceMode->getIndex();
        const char* buttons[]={"VOWELS","WORDS","CHEW","WARP","FLESH","CHOKE","MELT","FRACTURE"};
        if(!live) {
            int selected=speaking?1:left==0?0:left+1;
            for(int i=0;i<8;i++) {
                auto box=modeButton(i);
                bool on=i==selected || i==4+right;
                g.setColour(on?ink:hover==12+i?rose:paper);
                g.fillRoundedRectangle(box,10);
                g.setColour(ink);
                g.drawRoundedRectangle(box,10,1.3f);
                text(buttons[i],box.getX(),box.getY(),box.getWidth(),box.getHeight(),14,on?paper:ink,true);
            }
        } else {
            g.setColour(ink);
            g.drawRoundedRectangle(30,84,160,30,14,1.5f);
            g.fillRoundedRectangle(speaking?110.f:30.f,84,80,30,14);
            text("VOWELS",30,84,80,30,15,speaking?ink:paper,true);
            text("WORDS",110,84,80,30,15,speaking?paper:ink,true);
        }
        g.setColour(ink);
        g.drawRoundedRectangle(518,23,216,30,14,1.5f);
        g.fillRoundedRectangle(clay?662.f:live?590.f:518.f,23,72,30,14);
        text("BABBLE",518,23,72,30,15,live?ink:paper,true);
        text("LARYNX",590,23,72,30,15,live && !clay?paper:ink,true);
        text("CLAY",662,23,72,30,15,clay?paper:ink,true);
        if(live) text(panel==6?"CLOSE LAB  -":"OPEN LAB  +",570,65,160,30,16,hover==6?blue:red,true);
        g.setColour(moving?blue:ink);
        g.drawRoundedRectangle(570,392,160,34,16,1.5f);
        text(panel==7?"CLOSE LFO  -":moving?"LFO  ON  +":"OPEN LFO  +",570,392,160,34,16,moving||hover==7?blue:ink,true);
        text("08  /  FOLEY  "+String(proc.clips),570,357,160,18,13,ink,true);
        text("PRESETS",30,369,160,18,13,ink,true);
        g.setColour(hover==20?blue:ink);
        g.drawRoundedRectangle(presetBox().toFloat(),16,1.5f);
        Path arrow;
        arrow.addTriangle(164,407,174,407,169,413);
        g.fillPath(arrow);
        String title=presetName.isEmpty()?"Custom":presetName;
        if(title.length()>15) title=title.substring(0,12)+"...";
        if(selected!=current) title+=" *";
        text(title,36,392,124,34,15,hover==20?blue:ink,true);
        if(panel==7) {
            g.setColour(ink);
            g.fillRect(760,0,250,526);
            text("LFO",760,7,250,40,26,paper);
            for(int i=0;i<3;i++) {
                auto& l=proc.lfo[i];
                float y=54.f+154*i;
                bool on=l.enabled->get();
                g.setColour(on?rose:blue);
                g.fillRoundedRectangle(778,y,210,32,14);
                text(proc.knobs[i]->getName(20).toUpperCase(),786,y,114,32,17,on?ink:paper,true);
                text(on?"ON":"OFF",910,y,68,32,16,on?ink:paper,true);
                text("RATE",778,y+34,80,20,14,paper,true);
                text(String(l.speed->get(),2)+" Hz",890,y+34,98,20,14,rose,true);
                text("DEPTH",778,y+79,80,20,14,paper,true);
                text(String(roundToInt(100*l.depth->get()))+"%",890,y+79,98,20,14,rose,true);
            }
        } else if(panel==6) {
            g.setColour(ink);
            g.fillRect(760,0,250,526);
            text(clay?"Clay":live?"Larynx":"Select Clay or Larynx",760,12,250,40,live?26:19,paper);
            const char* labels[]={"BASS / MEZZO","TRACT SIZE","PITCH DRIFT","BREATH","SPLIT","GLAZE","VOWEL GLIDE","BITE"};
            const char* parts[]={"PRESSURE","TENSION","CONTACT","COUPLING","CAVITY SIZE","DAMPING","SHELL","FLEX"};
            for(int i=0;live && i<(clay?int(ceramic::Clay::Total):labCount);i++) {
                text(clay?parts[i]:labels[i],775,64+51*i,147,22,15,paper,true);
                auto* param=clay?proc.anatomy[i]:proc.lab[i];
                text(String(roundToInt(100*param->get()))+"%",925,64+51*i,60,22,15,rose,true);
            }
            if(live) text(clay?"MEMBRANE  /  CERAMIC":"VOCALSET  /  CC BY 4.0",760,488,250,20,13,rose,true);
        }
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
        if(left==ceramic::Performance::Chew) jaw-=21*std::cos(3*ceramic::pi*v[0]/127);
        if(right==ceramic::Performance::Choke) jaw-=17*v[1]/127.f;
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
        const char* names[]={"MOUTH",buttons[4+right],"TONGUE"};
        const char* vowels[]={"U","U - O","O","O - A","A","A - E","E","E - I","I"};
        String modes[]={vowels[(v[0]*8+63)/127],
            v[1]<59?"VOICE":v[1]<95?"GROWL":v[1]<116?"SCREAM":"METAL",
            grain?(v[2]==0?"DRY":v[2]<60?"STRETCH":v[2]<100?"SMEAR":"FREEZE"):
                  (v[2]==0?"DRY":v[2]<60?"PLUCK":v[2]<100?"RUBBER":"SPLIT")};
        if(left==ceramic::Performance::Chew)
            modes[0]=v[0]<14?"BITE":v[0]<33?"PULL":v[0]<53?"OPEN":v[0]<72?"PRESS":v[0]<98?"BITE":"OPEN";
        if(left==ceramic::Performance::Warp)
            modes[0]=v[0]<32?"BEND":v[0]<64?"CROSS":v[0]<96?"FOLD":"INVERT";
        if(right==ceramic::Performance::Choke)
            modes[1]=v[1]<24?"OPEN":v[1]<70?"TIGHT":v[1]<106?"GRIP":"SEAL";
        if(right==ceramic::Performance::Melt)
            modes[1]=v[1]<24?"FIRM":v[1]<70?"SOFT":v[1]<106?"DRIP":"LIQUID";
        if(right==ceramic::Performance::Fracture)
            modes[1]=v[1]<24?"WHOLE":v[1]<70?"CRACK":v[1]<106?"SPLIT":"SHATTER";
        if(live) {
            modes[1]=v[1]<26?"SOFT":v[1]<79?"VOICE":v[1]<108?"PRESS":"SPLIT";
            if(clay) {
                modes[1]=v[1]<32?"SOFT":v[1]<72?"PULSE":v[1]<104?"BUCKLE":"TEAR";
                if(!grain) modes[2]=v[2]<12?"REST":v[2]<65?"PULL":v[2]<104?"PINCH":"CRUSH";
            }
        }
        int bank=roundToInt(proc.knobs[0]->get()*100.f/127);
        if(speaking) {
            int cursor=proc.cursorWord.load();
            int pos=cursor>=0 && cursor/15==bank?cursor%15:0;
            int word=pos/3;
            const auto& row=ceramic::phrases[bank];
            modes[0]=row[word];
            text("MOUTH  "+String(bank)+"%",30,125,160,20,16,ink,true);
            text(String(word+1)+"/5   "+modes[0].substring(2*(pos%3),2*(pos%3)+2),30,179,160,18,17,red,true);
            for(int j=0;j<4;j++)
                text(row[(word+j+1)%5],28+82*(j%2),217+21*(j/2),82,20,15,j?ink:blue,true);
        }
        for(int i=0;i<3;i++) {
            float x=i==1?570:30, y=i==2?279:125;
            if(i!=0 || !speaking) {
                text(names[i],x,y,160,20,16,ink,true);
                text(String(v[i]).paddedLeft('0',3),x,y+55,160,18,17,red,true);
            }
            text(modes[i],x,y+21,160,31,26,ink);
            g.setColour(ink.withAlpha(.28f));
            auto bounds=scale(i);
            g.drawHorizontalLine(int(bounds.getCentreY()),bounds.getX(),bounds.getRight());
            if(proc.lfo[i].enabled->get())
                oval(bounds.getX()+bounds.getWidth()*proc.knobs[i]->get()/127.f,bounds.getCentreY(),10,10,blue);
            oval(bounds.getX()+bounds.getWidth()*v[i]/127.f,bounds.getCentreY(),7,7,red);
        }
        text(key<0?"--":MidiMessage::getMidiNoteName(key,true,true,4),570,282,160,49,38,ink);
        text("MONO   /   MIDI",570,331,160,20,14,red,true);
        g.setColour(ink);
        g.drawRoundedRectangle(288,395,184,32,15,1.5f);
        g.fillRoundedRectangle(grain?380.f:288.f,395,92,32,15);
        text("ELASTIC",288,395,92,32,15,grain?ink:paper,true);
        text("GRAIN",380,395,92,32,15,grain?paper:ink,true);
        if(standalone) text("AZERTY   /   Q Z S E D F T G Y H U J K O L P",170,429,420,18,13,red,true);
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
