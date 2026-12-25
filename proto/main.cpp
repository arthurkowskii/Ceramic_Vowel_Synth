#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <string>
#include <cwctype>
#include <vector>
#include <miniaudio.h>
#include "engine.h"

using namespace proto;
namespace fs = std::filesystem;

Engine engine;
ma_device device;
HMIDIIN port;
std::wstring portName = L"Choisir une entree MIDI";
std::atomic<int> controls[3] = { 64, 64, 64 };
std::atomic<bool> useMidiClock{ true }, panic{ false };
std::atomic<int> playing{ -1 }, meter{ 0 };
unsigned messages[512];
std::atomic<unsigned> head{ 0 }, tail{ 0 };

constexpr int W = 666, H = 424;
constexpr COLORREF ink = RGB(28, 24, 31), paper = RGB(247, 237, 221), pink = RGB(255, 131, 152), dim = RGB(92, 80, 90);
const wchar_t* keys = L"QZSEDFTGYHUJKOLP";
const wchar_t* modes[] = { L"GATE + VOWEL", L"ALTERNATE", L"SWAP EYES" };
const float tempos[] = { 100.f, 120.f, 128.f, 132.f, 140.f, 150.f };
int tempoIndex = 2;
int hover = -1;

void enqueue(unsigned msg) {
    unsigned h = head.load();
    if (h - tail.load() >= 512) { panic = true; return; }
    messages[h % 512] = msg;
    head = h + 1;
}

void CALLBACK midi(HMIDIIN, UINT kind, DWORD_PTR window, DWORD_PTR data, DWORD_PTR) {
    if (kind == MIM_DATA || kind == MIM_MOREDATA)
        PostMessageW((HWND)window, WM_APP, WPARAM(data), 0);
}

void receive(unsigned msg) {
    int status = msg & 0xFF;
    if (status == 0xF8 || status == 0xFA || status == 0xFC) {
        if (useMidiClock.load()) engine.midiClock(status);
        return;
    }
    int type = msg & 240, n = (msg >> 8) & 127, v = (msg >> 16) & 127;
    if (type == 176) {
        if (n >= 16 && n <= 18) controls[n - 16] = v;
        if (n == 1) controls[1] = v;
        if (n == 120 || n == 123) panic = true;
    } else if (type == 128 || type == 144 || type == 224) enqueue(msg);
}

void audio(ma_device*, void* buffer, const void*, ma_uint32 frames) {
    auto out = static_cast<float*>(buffer);
    unsigned end = head.load(), pos = tail.load();
    if (panic.exchange(false)) {
        engine = Engine();
        pos = end;
    }
    engine.eye[0] = controls[0].load() / 127.f;
    engine.eye[1] = controls[1].load() / 127.f;
    engine.tongue = controls[2].load() / 127.f;
    engine.bpm = tempos[tempoIndex];
    while (pos != end) {
        unsigned msg = messages[pos++ % 512];
        int type = msg & 240, n = (msg >> 8) & 127, v = (msg >> 16) & 127;
        if (type == 224) { engine.bend = (n + 128 * v - 8192) / 4096.f; }
        else engine.note(n, type == 144 ? v : 0);
    }
    tail = pos;
    playing = engine.noteCount ? engine.notes[engine.noteCount - 1] : -1;
    engine.control(frames / float(rate));
    float peak = 0;
    for (ma_uint32 i = 0; i < frames; i++) {
        float s = engine.sample();
        out[2 * i] = out[2 * i + 1] = s;
        peak = std::max(peak, std::abs(s));
    }
    meter = std::max(int(peak * 160), meter.load() - 2);
}

void loadFoley() {
    wchar_t file[32768]{};
    GetModuleFileNameW(nullptr, file, 32768);
    auto dir = fs::path(file).parent_path() / L"foley";
    const wchar_t* groups[] = { L"lips", L"tongue", L"breath", L"release" };
    for (int i = 0; i < 4; i++) {
        std::error_code ec;
        fs::directory_iterator it(dir / groups[i], ec);
        for (; !ec && it != fs::directory_iterator(); it.increment(ec)) {
            auto path = it->path();
            if (_wcsicmp(path.extension().c_str(), L".wav")) continue;
            auto cfg = ma_decoder_config_init(ma_format_f32, 1, rate);
            ma_decoder d;
            if (ma_decoder_init_file_w(path.c_str(), &cfg, &d) != MA_SUCCESS) continue;
            std::vector<float> sample(2 * rate + 1);
            ma_uint64 frames = 0;
            ma_decoder_read_pcm_frames(&d, sample.data(), sample.size(), &frames);
            ma_decoder_uninit(&d);
            auto& bank = engine.foley.bank[i];
            if (!frames || frames > 2 * rate || bank.size() >= 32) continue;
            sample.resize(frames);
            for (auto& x : sample) x = std::isfinite(x) ? std::clamp(x, -1.f, 1.f) : 0.f;
            bank.push_back(std::move(sample));
            engine.foley.clips++;
        }
    }
}

void disconnect() {
    if (port) {
        midiInStop(port); midiInReset(port); midiInClose(port);
        port = nullptr;
    }
    panic = true;
}

void connect(HWND w, int id) {
    disconnect();
    MIDIINCAPSW cap{};
    if (id < 0 || midiInGetDevCapsW(id, &cap, sizeof(cap)) != 0) {
        portName = L"Choisir une entree MIDI";
        return;
    }
    if (midiInOpen(&port, id, (DWORD_PTR)midi, (DWORD_PTR)w, CALLBACK_FUNCTION) != 0 ||
        midiInStart(port) != 0) {
        disconnect();
        portName = L"Port indisponible : " + std::wstring(cap.szPname);
    } else portName = cap.szPname;
}

void choose(HWND w, bool automatic) {
    HMENU menu = CreatePopupMenu();
    int best = -1;
    for (UINT i = 0; i < midiInGetNumDevs(); i++) {
        MIDIINCAPSW cap{};
        if (midiInGetDevCapsW(i, &cap, sizeof(cap))) continue;
        AppendMenuW(menu, MF_STRING, i + 1, cap.szPname);
        std::wstring s = cap.szPname;
        std::transform(s.begin(), s.end(), s.begin(), ::towlower);
        if (s.find(L"amen") != s.npos || s.find(L"teensy") != s.npos) best = i;
    }
    if (automatic) { if (best >= 0) connect(w, best); }
    else {
        AppendMenuW(menu, MF_STRING, 10000, L"Deconnecter");
        POINT p{ 24, 85 };
        ClientToScreen(w, &p);
        int id = TrackPopupMenu(menu, TPM_RETURNCMD, p.x, p.y, 0, w, nullptr);
        if (id) connect(w, id == 10000 ? -1 : id - 1);
    }
    DestroyMenu(menu);
}

// hotspots: 0 left eye, 1 right eye, 2 mode, 3 auto, 4 phrase, 5 bpm
int hit(int x, int y) {
    if (y >= 130 && y < 292 && x >= 92 && x < 246) return 0;
    if (y >= 130 && y < 292 && x >= 420 && x < 574) return 1;
    if (y >= 300 && y <= 322) {
        if (x >= 24 && x < 250) return 2;
        if (x >= 258 && x < 330) return 3;
        if (x >= 338 && x < 420) return 4;
        if (x >= 428 && x < 530) return 5;
    }
    return -1;
}

void paint(HWND w) {
    PAINTSTRUCT ps;
    HDC screen = BeginPaint(w, &ps), dc = CreateCompatibleDC(screen);
    HBITMAP image = CreateCompatibleBitmap(screen, W, H);
    auto old = SelectObject(dc, image);
    SetBkMode(dc, TRANSPARENT);
    auto rect = [&](int x, int y, int a, int b, COLORREF c) {
        RECT r{ x, y, x + a, y + b };
        SetDCBrushColor(dc, c);
        FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
    };
    auto text = [&](int x, int y, std::wstring s, int size, COLORREF c, bool center = false) {
        HFONT font = CreateFontW(-size, 0, 0, 0, 600, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Consolas");
        auto prev = SelectObject(dc, font);
        SetTextAlign(dc, center ? TA_CENTER : TA_LEFT);
        SetTextColor(dc, c);
        TextOutW(dc, x, y, s.c_str(), int(s.size()));
        SelectObject(dc, prev);
        DeleteObject(font);
    };
    rect(0, 0, W, H, ink);
    text(24, 14, L"CERAMIC / PROTO 0.1", 24, paper);
    text(438, 20, L"FOLEY " + std::to_wstring(engine.foley.clips), 14, pink);
    rect(24, 55, 618, 32, RGB(58, 48, 56));
    text(34, 61, L"MIDI  >  " + portName, 16, paper);

    const int cx[2] = { 169, 497 };
    const wchar_t* eyeNames[2] = { L"OEIL GAUCHE", L"OEIL DROIT" };
    int left = engine.mode == 2 ? 1 : 0;
    const wchar_t* roles[2] = { L"GATE / RYTHME", L"VOYELLE" };
    for (int i = 0; i < 2; i++) {
        int role = engine.mode == 1 ? 0 : (i == left ? 0 : 1);
        int val = controls[i].load();
        text(cx[i], 104, eyeNames[i], 18, paper, true);
        text(cx[i], 126, roles[role], 13, pink, true);
        if (hover == i) rect(cx[i] - 50, 288, 100, 2, pink);
        SelectObject(dc, GetStockObject(NULL_PEN));
        SelectObject(dc, GetStockObject(DC_BRUSH));
        SetDCBrushColor(dc, paper);
        Ellipse(dc, cx[i] - 60, 144, cx[i] + 60, 264);
        float angle = (val / 127.f - .5f) * 4.4f;
        int px = cx[i] + int(32 * std::sin(angle)), py = 204 - int(32 * std::cos(angle));
        SetDCBrushColor(dc, ink);
        Ellipse(dc, px - 14, py - 14, px + 14, py + 14);
        SetDCBrushColor(dc, pink);
        Ellipse(dc, px - 5, py - 5, px + 5, py + 5);
        text(cx[i], 270, std::to_wstring(val), 16, paper, true);
    }
    // 16-step gesture strip
    rect(24, 297, 618, 3, RGB(70, 60, 67));
    for (int i = 0; i < steps; i++) {
        int x = 24 + i * 39;
        int h = int(engine.gate[i] * 30);
        rect(x, 297, 33, 3, engine.extClock ? pink : RGB(140, 120, 135));
        rect(x, 343 - h, 33, h, i % 2 == 0 ? paper : RGB(174, 152, 163));
        text(x + 16, 349, vowelNames[int(clamp(engine.vowel[i], 0.f, 1.f) * 4.f + .5f)], 12, ink, true);
    }
    rect(24 + engine.step * 39, 294, 33, 2, pink);
    rect(24 + engine.step * 39, 363, 33, 2, pink);

    // buttons
    rect(24, 370, 226, 24, hover == 2 ? pink : RGB(58, 48, 56));
    text(32, 374, modes[engine.mode], 14, paper);
    rect(258, 370, 72, 24, engine.autoDrone ? (hover == 3 ? pink : RGB(130, 80, 100)) : RGB(58, 48, 56));
    text(266, 374, L"AUTO " + std::wstring(engine.autoDrone ? L"ON" : L"OFF"), 13, paper);
    rect(338, 370, 82, 24, engine.phraseOn ? (hover == 4 ? pink : RGB(130, 80, 100)) : RGB(58, 48, 56));
    text(346, 374, L"WORDS " + std::wstring(engine.phraseOn ? L"ON" : L"OFF"), 13, paper);
    rect(428, 370, 102, 24, hover == 5 ? pink : RGB(58, 48, 56));
    text(436, 374, (engine.extClock ? L"CLK MIDI " : L"BPM ") + std::to_wstring(int(tempos[tempoIndex])), 13, paper);
    text(540, 374, std::to_wstring(engine.phrasePos % steps), 14, pink);

    // keyboard with syllables
    for (int i = 0; i < steps; i++) {
        int x = 24 + i * 39;
        auto s = engine.phrase[i];
        std::wstring label = std::wstring(consNames[s.cons]) + vowelNames[s.vowel];
        rect(x, 399, 33, 18, playing == 48 + i ? pink : RGB(58, 48, 56));
        text(x + 16, 402, label, 11, playing == 48 + i ? ink : paper, true);
    }
    BitBlt(screen, 0, 0, W, H, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old);
    DeleteObject(image);
    DeleteDC(dc);
    EndPaint(w, &ps);
}

LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    static int drag = -1, origin = 0, value = 0, mouse = -1;
    int x = short(LOWORD(lp)), y = short(HIWORD(lp));
    switch (msg) {
    case WM_APP: receive(unsigned(wp)); return 0;
    case WM_TIMER: InvalidateRect(w, nullptr, FALSE); return 0;
    case WM_PAINT: paint(w); return 0;
    case WM_MOUSEMOVE:
        if (drag >= 0) controls[drag] = std::clamp(value + (origin - y) * 2, 0, 127);
        else {
            int h = hit(x, y);
            if (h != hover) { hover = h; InvalidateRect(w, nullptr, FALSE); }
        }
        SetCursor(LoadCursor(nullptr, drag >= 0 ? IDC_SIZENS : hover >= 0 ? IDC_HAND : IDC_ARROW));
        return 0;
    case WM_MOUSELEAVE:
        if (hover >= 0) { hover = -1; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN:
        if (y >= 55 && y <= 88) choose(w, false);
        else {
            int h = hit(x, y);
            if (msg == WM_RBUTTONDOWN && (h == 0 || h == 1)) { controls[h] = 64; return 0; }
            if (msg == WM_LBUTTONDOWN && h >= 0) {
                if (h <= 1) { drag = h; origin = y; value = controls[h]; SetCapture(w); }
                else if (h == 2) engine.mode = (engine.mode + 1) % 3;
                else if (h == 3) engine.autoDrone = !engine.autoDrone;
                else if (h == 4) engine.phraseOn = !engine.phraseOn;
                else if (h == 5) tempoIndex = (tempoIndex + 1) % 6;
                InvalidateRect(w, nullptr, FALSE);
            } else if (y >= 399 && y < 424 && x >= 24 && x < 648) {
                mouse = 48 + (x - 24) / 39;
                enqueue(144 | (mouse << 8) | (99 << 16));
                SetCapture(w);
            }
        }
        return 0;
    case WM_LBUTTONUP: case WM_RBUTTONUP: ReleaseCapture(); return 0;
    case WM_CAPTURECHANGED:
        if (mouse >= 0) enqueue(128 | (mouse << 8));
        mouse = drag = -1;
        return 0;
    case WM_KEYDOWN: case WM_KEYUP: {
        if (wp == VK_ESCAPE) { panic = true; return 0; }
        if (msg == WM_KEYDOWN && (lp & (1 << 30))) return 0;
        if (msg == WM_KEYDOWN) {
            if (wp == VK_SPACE) { engine.autoDrone = !engine.autoDrone; InvalidateRect(w, nullptr, FALSE); return 0; }
            if (wp == 'M') { engine.mode = (engine.mode + 1) % 3; InvalidateRect(w, nullptr, FALSE); return 0; }
            if (wp == 'P') { engine.phraseOn = !engine.phraseOn; InvalidateRect(w, nullptr, FALSE); return 0; }
        }
        auto k = wcschr(keys, wchar_t(wp));
        if (k && *k) enqueue((msg == WM_KEYDOWN ? 144 : 128) | ((48 + int(k - keys)) << 8) | (98 << 16));
        return 0;
    }
    case WM_KILLFOCUS: panic = true; return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) {
    loadFoley();
    auto cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = rate;
    cfg.periodSizeInFrames = 256;
    cfg.dataCallback = audio;
    if (ma_device_init(nullptr, &cfg, &device) != MA_SUCCESS || ma_device_start(&device) != MA_SUCCESS) {
        MessageBoxW(nullptr, L"Sortie audio Windows indisponible", L"Ceramic", MB_ICONERROR);
        return 1;
    }
    WNDCLASSW cls{};
    cls.hInstance = instance;
    cls.lpfnWndProc = proc;
    cls.lpszClassName = L"CeramicProto";
    cls.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassW(&cls);
    DWORD style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT r{ 0, 0, W, H };
    AdjustWindowRect(&r, style, FALSE);
    HWND w = CreateWindowW(cls.lpszClassName, L"Ceramic / Proto 0.1", style, CW_USEDEFAULT, CW_USEDEFAULT,
        r.right - r.left, r.bottom - r.top, nullptr, nullptr, instance, nullptr);
    if (!w) return 2;
    choose(w, true);
    SetTimer(w, 1, 33, nullptr);
    ShowWindow(w, SW_SHOW);
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) DispatchMessageW(&message);
    disconnect();
    ma_device_uninit(&device);
    return 0;
}
