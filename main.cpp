#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <string>
#include <cwctype>
#include <miniaudio.h>
#include "voice.h"

using namespace ceramic;
namespace fs=std::filesystem;
Voice synth;
ma_device device;
HMIDIIN port;
std::wstring portName=L"Choisir une entree MIDI";
std::atomic<int> controls[3]={64,51,0};
// MOUTH: 0 VOWELS, 1 WORDS, 2 CHEW, 3 WARP | FLESH: 0 FLESH, 1 CHOKE, 2 MELT, 3 FRACTURE
std::atomic<int> mouthMode{1},voiceMode{0};
std::atomic<int> playing{-1},meter{0};
std::atomic<bool> grains{false};
std::atomic<unsigned> head{0},tail{0};
std::atomic<bool> panic{false};
unsigned messages[512];
int clips=0,rejected=0,hoverLabel=-1;
const wchar_t *names[]={L"MOUTH",L"FLESH",L"TONGUE"};
const int centres[]={127,333,539};
const wchar_t *keys=L"QZSEDFTGYHUJKOLP";

void enqueue(unsigned msg) {
    unsigned h=head.load();
    if(h-tail.load()>=512) { panic=true; return; }
    messages[h%512]=msg;
    head=h+1;
}

void CALLBACK midi(HMIDIIN,UINT kind,DWORD_PTR window,DWORD_PTR data,DWORD_PTR) {
    if(kind==MIM_DATA || kind==MIM_MOREDATA)
        PostMessageW((HWND)window,WM_APP,WPARAM(data),0);
}

void receive(unsigned msg) {
    int type=msg&240, n=(msg>>8)&127, v=(msg>>16)&127;
    if(type==176) {
        if(n>=16 && n<=18) controls[n-16]=v;
        if(n==1) controls[1]=v;
        if(n==120 || n==123) panic=true;
    } else if(type==128 || type==144 || type==224) enqueue(msg);
}

void resetSynth() {
    synth.count=0;
    synth.bend=0;
    synth.gate=synth.pop=synth.env=synth.accent=synth.fall=synth.dc=0;
    synth.gesture={};
    synth.speech={};
    synth.speech.family=-1;
    synth.granular.ring.fill(0);
    synth.granular.tail=0;
    synth.granular.captured=0;
    synth.tongue={};
    for(auto &filter:synth.filters) filter={};
    for(auto &player:synth.foley.players) player={};
    synth.tick=0;
}

void audio(ma_device*,void *buffer,const void*,ma_uint32 frames) {
    auto out=static_cast<float*>(buffer);
    unsigned end=head.load(), pos=tail.load();
    if(panic.exchange(false)) {
        resetSynth();
        pos=end;
    }
    int mm=mouthMode.load(), vm=std::clamp(voiceMode.load(),0,3);
    bool words=mm==1;
    synth.vowelsOnly=!words;
    synth.gesture.mouthMode=mm==2?Performance::Chew:mm==3?Performance::Warp:Performance::Vowels;
    synth.gesture.voiceMode=static_cast<Performance::VoiceMode>(vm);
    synth.grains=grains.load();
    for(int i=0;i<3;i++) synth.target[i]=controls[i].load()/127.f;
    while(pos!=end) {
        unsigned msg=messages[pos++%512];
        int type=msg&240, n=(msg>>8)&127, v=(msg>>16)&127;
        if(type==224) {
            synth.bend=(n+128*v-8192)/4096.f;
            synth.pitch();
        } else synth.note(n,type==144?v:0);
    }
    tail=pos;
    playing=synth.count?synth.notes[synth.count-1]:-1;
    float peak=0;
    for(ma_uint32 i=0;i<frames;i++) {
        float s=synth.run();
        out[2*i]=out[2*i+1]=s;
        peak=std::max(peak,std::abs(s));
    }
    meter=std::max(int(peak*160),meter.load()-2);
}

void loadFoley() {
    wchar_t file[32768]{};
    GetModuleFileNameW(nullptr,file,32768);
    auto dir=fs::path(file).parent_path()/L"foley";
    const wchar_t* groups[]={L"lips",L"tongue",L"breath",L"release"};
    for(int i=0;i<4;i++) {
        std::error_code ec;
        fs::directory_iterator it(dir/groups[i],ec);
        for(;!ec && it!=fs::directory_iterator();it.increment(ec)) {
            auto path=it->path();
            if(_wcsicmp(path.extension().c_str(),L".wav")) continue;
            auto cfg=ma_decoder_config_init(ma_format_f32,1,rate);
            ma_decoder d;
            if(ma_decoder_init_file_w(path.c_str(),&cfg,&d)!=MA_SUCCESS) { rejected++; continue; }
            std::vector<float> sample(2*rate+1);
            ma_uint64 frames=0;
            ma_decoder_read_pcm_frames(&d,sample.data(),sample.size(),&frames);
            ma_decoder_uninit(&d);
            auto &bank=synth.foley.bank[i];
            if(!frames || frames>2*rate || bank.size()>=32) { rejected++; continue; }
            sample.resize(frames);
            for(auto &x:sample) x=std::isfinite(x)?std::clamp(x,-1.f,1.f):0.f;
            bank.push_back(std::move(sample));
            clips++;
        }
    }
}

void disconnect() {
    if(port) {
        midiInStop(port);
        midiInReset(port);
        midiInClose(port);
        port=nullptr;
    }
    panic=true;
}

void connect(HWND w,int id) {
    disconnect();
    MIDIINCAPSW cap{};
    if(id<0 || midiInGetDevCapsW(id,&cap,sizeof(cap))!=0) {
        portName=L"Choisir une entree MIDI";
        return;
    }
    if(midiInOpen(&port,id,(DWORD_PTR)midi,(DWORD_PTR)w,CALLBACK_FUNCTION)!=0 ||
       midiInStart(port)!=0) {
        disconnect();
        portName=L"Port indisponible : "+std::wstring(cap.szPname);
    } else portName=cap.szPname;
}

void choose(HWND w,bool automatic) {
    HMENU menu=CreatePopupMenu();
    int best=-1;
    for(UINT i=0;i<midiInGetNumDevs();i++) {
        MIDIINCAPSW cap{};
        if(midiInGetDevCapsW(i,&cap,sizeof(cap))) continue;
        AppendMenuW(menu,MF_STRING,i+1,cap.szPname);
        std::wstring s=cap.szPname;
        std::transform(s.begin(),s.end(),s.begin(),::towlower);
        if(s.find(L"amen")!=s.npos || s.find(L"teensy")!=s.npos) best=i;
    }
    if(automatic) {
        if(best>=0) connect(w,best);
    } else {
        AppendMenuW(menu,MF_STRING,10000,L"Deconnecter");
        POINT p{24,85};
        ClientToScreen(w,&p);
        int id=TrackPopupMenu(menu,TPM_RETURNCMD,p.x,p.y,0,w,nullptr);
        if(id) connect(w,id==10000?-1:id-1);
    }
    DestroyMenu(menu);
}

int labelHit(int x,int y) {
    if(y<102 || y>133) return -1;
    for(int i=0;i<3;i++)
        if(x>=centres[i]-92 && x<=centres[i]+92) return i;
    return -1;
}

constexpr int W=666,H=398;
constexpr COLORREF ink=RGB(32,27,34),paper=RGB(247,237,221),pink=RGB(255,131,152);
void paint(HWND w) {
    PAINTSTRUCT ps;
    HDC screen=BeginPaint(w,&ps),dc=CreateCompatibleDC(screen);
    HBITMAP image=CreateCompatibleBitmap(screen,W,H);
    auto old=SelectObject(dc,image);
    SetBkMode(dc,TRANSPARENT);
    auto rect=[&](int x,int y,int a,int b,COLORREF c) {
        RECT r{x,y,x+a,y+b};
        SetDCBrushColor(dc,c);
        FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    };
    auto text=[&](int x,int y,std::wstring s,int size,COLORREF c,bool center=false) {
        HFONT font=CreateFontW(-size,0,0,0,600,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Consolas");
        auto prev=SelectObject(dc,font);
        SetTextAlign(dc,center?TA_CENTER:TA_LEFT);
        SetTextColor(dc,c);
        TextOutW(dc,x,y,s.c_str(),int(s.size()));
        SelectObject(dc,prev);
        DeleteObject(font);
    };
    rect(0,0,W,H,ink);
    text(24,16,L"CERAMIC   /   VOCAL SYNTH",25,paper);
    text(502,22,L"FOLEY  "+std::to_wstring(clips)+(rejected?L"  !"+std::to_wstring(rejected):L""),15,pink);
    rect(24,57,618,32,RGB(61,50,59));
    text(34,63,L"MIDI  >  "+portName,17,paper);
    const wchar_t* words[]={L"MOM",L"BOULA",L"KATIKU",L"WARIM",L"MAKIBO",L"LIBULET",L"RAHAK",L"TIKRAB",L"RANDOM"};
    const wchar_t* vowels[]={L"U",L"U-O",L"O",L"O-A",L"A",L"A-E",L"E",L"E-I",L"I"};
    const wchar_t* voices[]={L"FLESH",L"CHOKE",L"MELT",L"FRACTURE"};
    int v[3]={controls[0],controls[1],controls[2]};
    int mm=mouthMode.load(), vm=std::clamp(voiceMode.load(),0,3);
    bool grain=grains.load();
    int slot=std::min(8,(v[0]*8+63)/127);
    std::wstring lines[3];
    if(mm==0) lines[0]=std::wstring(L"VOWELS  ")+vowels[slot]+L"  "+std::to_wstring(v[0]);
    else if(mm==1) lines[0]=std::wstring(L"WORDS  ")+words[slot]+L"  "+std::to_wstring(v[0]);
    else lines[0]=std::wstring(mm==2?L"CHEW  ":L"WARP  ")+std::to_wstring(v[0]);
    lines[1]=std::wstring(voices[vm])+L"  "+std::to_wstring(v[1]);
    lines[2]=std::wstring(grain?L"GRAIN  ":L"ELASTIC  ")+std::to_wstring(v[2]);
    for(int i=0;i<3;i++) {
        int x=centres[i], val=v[i];
        text(x,109,names[i],20,pink,true);
        if(hoverLabel==i) rect(x-42,133,84,2,pink);
        SelectObject(dc,GetStockObject(NULL_PEN));
        SelectObject(dc,GetStockObject(DC_BRUSH));
        SetDCBrushColor(dc,paper);
        Ellipse(dc,x-48,142,x+48,238);
        float angle=(val/127.f-.5f)*4.75f;
        int a=x+int(30*std::sin(angle)),b=190-int(30*std::cos(angle));
        SetDCBrushColor(dc,ink);
        Ellipse(dc,a-12,b-12,a+12,b+12);
        text(x,251,lines[i],17,paper,true);
    }
    rect(24,287,618,3,RGB(70,60,67));
    rect(24,287,std::clamp(meter.load(),0,100)*6,3,pink);
    for(int i=0;keys[i];i++) {
        int x=24+i*39;
        rect(x,309,33,34,playing==48+i?pink:paper);
        text(x+16,315,std::wstring(1,keys[i]),18,ink,true);
    }
    text(24,361,L"Glisser : regler / Nom : mode / Espace : grain / Droit : reset / Echap : stop",12,pink);
    BitBlt(screen,0,0,W,H,dc,0,0,SRCCOPY);
    SelectObject(dc,old);
    DeleteObject(image);
    DeleteDC(dc);
    EndPaint(w,&ps);
}

LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    static int drag=-1,origin=0,value=0,mouse=-1;
    int x=short(LOWORD(lp)),y=short(HIWORD(lp));
    switch(msg) {
    case WM_APP: receive(unsigned(wp)); return 0;
    case WM_TIMER: InvalidateRect(w,nullptr,FALSE); return 0;
    case WM_PAINT: paint(w); return 0;
    case WM_MOUSEMOVE:
        if(drag>=0) controls[drag]=std::clamp(value+origin-y,0,127);
        else {
            int hover=labelHit(x,y);
            if(hover!=hoverLabel) { hoverLabel=hover; InvalidateRect(w,nullptr,FALSE); }
            if(hover>=0) {
                TRACKMOUSEEVENT leave{sizeof(leave),TME_LEAVE,w,0};
                TrackMouseEvent(&leave);
            }
        }
        SetCursor(LoadCursor(nullptr,drag>=0?IDC_SIZENS:hoverLabel>=0?IDC_HAND:IDC_ARROW));
        return 0;
    case WM_MOUSELEAVE:
        if(hoverLabel>=0) { hoverLabel=-1; InvalidateRect(w,nullptr,FALSE); }
        return 0;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN:
        if(y>=57 && y<=90) choose(w,false);
        else {
            int label=labelHit(x,y);
            if(msg==WM_LBUTTONDOWN && label>=0) {
                if(label==0) mouthMode=(mouthMode.load()+1)%4;
                else if(label==1) voiceMode=(voiceMode.load()+1)%4;
                else grains=!grains.load();
                InvalidateRect(w,nullptr,FALSE);
            } else if(y>=104 && y<277 && x>=24 && x<642) {
                int i=(x-24)/206;
                if(msg==WM_RBUTTONDOWN) controls[i]=i==0?64:i==1?51:0;
                else { drag=i; origin=y; value=controls[i]; SetCapture(w); SetCursor(LoadCursor(nullptr,IDC_SIZENS)); }
            } else if(y>=309 && y<343 && x>=24 && x<642) {
                mouse=48+(x-24)/39;
                enqueue(144|(mouse<<8)|(99<<16));
                SetCapture(w);
            }
        }
        return 0;
    case WM_LBUTTONUP: case WM_RBUTTONUP: ReleaseCapture(); return 0;
    case WM_CAPTURECHANGED:
        if(mouse>=0) enqueue(128|(mouse<<8));
        mouse=drag=-1;
        if(hoverLabel>=0) { hoverLabel=-1; InvalidateRect(w,nullptr,FALSE); }
        return 0;
    case WM_KEYDOWN: case WM_KEYUP: {
        if(wp==VK_ESCAPE) { panic=true; return 0; }
        if(msg==WM_KEYDOWN && (lp&(1<<30))) return 0;
        if(wp==VK_SPACE && msg==WM_KEYDOWN) { grains=!grains.load(); InvalidateRect(w,nullptr,FALSE); return 0; }
        auto k=wcschr(keys,wchar_t(wp));
        if(k && *k) enqueue((msg==WM_KEYDOWN?144:128)|((48+int(k-keys))<<8)|(98<<16));
        return 0;
    }
    case WM_KILLFOCUS: panic=true; return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}

int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int) {
    loadFoley();
    auto cfg=ma_device_config_init(ma_device_type_playback);
    cfg.playback.format=ma_format_f32;
    cfg.playback.channels=2;
    cfg.sampleRate=rate;
    cfg.periodSizeInFrames=256;
    cfg.dataCallback=audio;
    if(ma_device_init(nullptr,&cfg,&device)!=MA_SUCCESS || ma_device_start(&device)!=MA_SUCCESS) {
        MessageBoxW(nullptr,L"Sortie audio Windows indisponible",L"Ceramic",MB_ICONERROR);
        return 1;
    }
    WNDCLASSW cls{};
    cls.hInstance=instance;
    cls.lpfnWndProc=proc;
    cls.lpszClassName=L"CeramicVoice";
    cls.hCursor=LoadCursor(nullptr,IDC_ARROW);
    RegisterClassW(&cls);
    DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    RECT r{0,0,W,H};
    AdjustWindowRect(&r,style,FALSE);
    HWND w=CreateWindowW(cls.lpszClassName,L"Ceramic Vowel Synth",style,CW_USEDEFAULT,CW_USEDEFAULT,
        r.right-r.left,r.bottom-r.top,nullptr,nullptr,instance,nullptr);
    if(!w) return 2;
    choose(w,true);
    SetTimer(w,1,33,nullptr);
    ShowWindow(w,SW_SHOW);
    MSG message;
    while(GetMessageW(&message,nullptr,0,0)>0) DispatchMessageW(&message);
    disconnect();
    ma_device_uninit(&device);
    return 0;
}
