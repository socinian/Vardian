// DepthTether Desk: chosen PC windows float around you in Rokid glasses,
// fixed in the room (3DoF). Each window is captured live and drawn as a panel
// in a 3D scene on the glasses' display, in 2D or side-by-side stereo.

#include <Windows.h>
#include <CommCtrl.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <timeapi.h>
#include <windowsx.h>
#include <DirectXMath.h>
#include <winrt/base.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <string>
#include <vector>

#include "DeskFilter.h"
#pragma comment(lib, "winmm.lib") // timeBeginPeriod, for the jitter meter
#include "DeskLayout.h"
#include "DeskRenderer.h"
#include "DeskResource.h"
#include "DeskText.h"
#include "WindowCapture.h"
#include "../RokidUnity/Native/RokidTrackingApi.h"

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

using namespace DirectX;

namespace {

// ---------------------------------------------------------------------------
// Controls and hotkeys

enum : int {
    CTL_SHOW = 100, CTL_PREVIEW, CTL_RECENTER, CTL_ARRANGE, CTL_REFRESH, CTL_LIST,
    CTL_YAW, CTL_PITCH, CTL_DISTANCE, CTL_SIZE, CTL_REMOVE,
    CTL_MODE, CTL_FOCAL, CTL_IPD, CTL_PREDICTION, CTL_DEFAULT_DISTANCE, CTL_OUTLINE,
    CTL_STATUS, CTL_SELECTED,
    CTL_GAP_YAW, CTL_GAP_PITCH, CTL_GAP_WIDTH, CTL_GAP_HEIGHT, CTL_GAP_DISTANCE, CTL_GAP_ALWAYS, CTL_GAP_SETUP, CTL_INPUT,
    CTL_TUTORIAL, CTL_TEACHER, CTL_PLACE_CAMERA, CTL_CAMERA_ONLY, CTL_CAMERA_SIZE, CTL_GAZE_ZOOM, CTL_CROSS_DISTANCE, CTL_COMPACT, CTL_RESET, CTL_MIPMAPS, CTL_DWELL, CTL_RELEASE, CTL_POSE_FILTER, CTL_EURO_CUTOFF, CTL_EURO_BETA,
};

enum : int {
    HK_RECENTER = 1, HK_FOCUS, HK_ZOOM, HK_MOVE, HK_FARTHER, HK_NEARER, HK_BIGGER, HK_SMALLER, HK_HIDE,
    HK_INPUT, HK_GAP_SETUP, HK_GAP_TOP_LEFT, HK_GAP_BOTTOM_RIGHT, HK_TUTORIAL, HK_TEACHER, HK_CAMERA_PLACE, HK_COMPACT, HK_LAYOUT,
};

// A key with a fallback, used when another app has already taken the first.
struct Hotkey { int id; UINT vk; const wchar_t* keyName; const wchar_t* action; UINT altVk = 0; const wchar_t* altName = nullptr; };
Hotkey kHotkeys[] = {
    { HK_TUTORIAL, 'T', L"T", L"tutorial: a guided practice of every feature; during it, skips a step", 'U', L"U" },
    { HK_INPUT, 'I', L"I", L"Input View: the window you look at comes to the front on your monitor" },
    { HK_RECENTER, 'R', L"R", L"recenter: what you look at becomes straight ahead" },
    { HK_LAYOUT, 'N', L"N", L"next layout: try each in turn (looking doesn't zoom while you choose)", 'J', L"J" },
    { HK_COMPACT, 'C', L"C", L"compact: all windows small and close; look at one to enlarge it", 'K', L"K" },
    { HK_FOCUS, 'F', L"F", L"focus the window you look at; the mouse jumps to that spot" },
    { HK_MOVE, 'M', L"M", L"move: the window you look at follows your gaze; again to drop" },
    { HK_ZOOM, 'Z', L"Z", L"zoom: pull the window you look at closer, again to send back" },
    { HK_NEARER, VK_PRIOR, L"PgUp", L"bring the window you look at nearer (looks bigger)" },
    { HK_FARTHER, VK_NEXT, L"PgDn", L"push it farther away (looks smaller); or Ctrl+Alt+scroll wheel" },
    { HK_BIGGER, VK_OEM_PLUS, L"+", L"make it larger" },
    { HK_SMALLER, VK_OEM_MINUS, L"-", L"make it smaller" },
    { HK_HIDE, 'H', L"H", L"hide / show all windows" },
    { HK_GAP_SETUP, VK_HOME, L"Home", L"fit the clear area to your monitor (a + to aim at its corners)" },
    { HK_GAP_TOP_LEFT, VK_OEM_4, L"[", L"in setup: put the + on your monitor's top-left corner" },
    { HK_GAP_BOTTOM_RIGHT, VK_OEM_6, L"]", L"in setup: put the + on its bottom-right corner" },
    { HK_TEACHER, VK_OEM_PERIOD, L".", L"teacher mode: a ring shows where your camera is", VK_OEM_2, L"/" },
    { HK_CAMERA_PLACE, VK_OEM_COMMA, L",", L"in teacher mode: mark the camera again" },
};

const wchar_t* KeyName(int id)
{
    for (const auto& hk : kHotkeys) {
        if (hk.id == id) return hk.keyName;
    }
    return L"?";
}

// Input View slide: the panel flies to where its window is on your monitor,
// pauses, then jumps back to its place in the room.
constexpr float kSlideSeconds = 0.35f;
constexpr float kSlideHoldSeconds = 0.25f;

struct Row {
    HWND hwnd = nullptr;       // a window on the desktop, or
    Panel* panel = nullptr;    // a saved panel whose window isn't open
};

// ---------------------------------------------------------------------------
// State

struct App {
    HINSTANCE instance = nullptr;
    DeskSettings settings;
    PanelList panels;
    PanelList retired;             // removed, released after the current notification
    std::vector<HWND> uncapturable; // capture refused: these stay on your monitor
    std::wstring deskPath;
    DeskRenderer renderer;
    bool rendererOk = false;

    HWND control = nullptr;
    HWND output = nullptr;
    bool outputIsPreview = false;
    bool running = true;

    // Controls
    HWND showButton = nullptr, previewButton = nullptr, list = nullptr, status = nullptr, selectedLabel = nullptr;
    HWND yawBar = nullptr, pitchBar = nullptr, distanceBar = nullptr, sizeBar = nullptr;
    HWND yawValue = nullptr, pitchValue = nullptr, distanceValue = nullptr, sizeValue = nullptr;
    HWND modeCombo = nullptr, focalEdit = nullptr, ipdEdit = nullptr, predictionEdit = nullptr, defaultDistanceEdit = nullptr, outlineCheck = nullptr;
    HWND gapYawBar = nullptr, gapPitchBar = nullptr, gapWidthBar = nullptr, gapHeightBar = nullptr, gapDistanceBar = nullptr;
    HWND gapYawValue = nullptr, gapPitchValue = nullptr, gapWidthValue = nullptr, gapHeightValue = nullptr, gapDistanceValue = nullptr;
    HWND gapAlwaysCheck = nullptr, gapSetupButton = nullptr, inputButton = nullptr;
    std::vector<Row> rows;
    bool updatingUi = false;
    int dpi = 96;

    Panel* selected = nullptr;
    Panel* gazed = nullptr;
    float gazeU = 0.5f, gazeV = 0.5f;
    Panel* carried = nullptr;
    bool hidden = false;

    // Input View and the monitor gap
    bool inputView = false;
    bool teacher = false;
    bool placingCamera = false;
    int tutorialStep = -1;          // -1: not running
    ULONGLONG tutorialDoneUntil = 0; // shows "Done!" after a practised step
    Panel* tutorialGazed = nullptr;
    Panel* dwellPanel = nullptr;     // gaze zoom: the window you've been looking at, since when
    ULONGLONG dwellSince = 0;
    ULONGLONG layoutCardUntil = 0;   // choosing a layout: show its card, pause gaze zoom
    int layoutIndex = 0;
    Panel* gazeZoomPanel = nullptr;  // gaze zoom: the window zoomed now
    ULONGLONG gazeLostSince = 0;     // when you last stopped looking at it (0: looking)
    HWND dwellEdit = nullptr, releaseEdit = nullptr;
    HWND poseFilterCheck = nullptr, euroCutoffEdit = nullptr, euroBetaEdit = nullptr;
    OneEuroPose poseFilter;
    LARGE_INTEGER lastPoseTime{};
    HWND gazeZoomCheck = nullptr, crossDistanceEdit = nullptr, compactButton = nullptr, mipmapsCheck = nullptr;
    ULONGLONG tutorialGazeSince = 0;
    TextCard card, cameraLabel;
    HWND tutorialButton = nullptr, teacherButton = nullptr, cameraOnlyCheck = nullptr, cameraSizeBar = nullptr, cameraSizeValue = nullptr;
    bool gapSetup = false;
    ULONGLONG gapFrameUntil = 0;       // show the gap's frame briefly after a change
    bool haveTopLeft = false;
    float topLeftYaw = 0, topLeftPitch = 0;
    Panel* sliding = nullptr;
    ULONGLONG slideStart = 0;
    float slideYaw = 0, slidePitch = 0, slideWidthDeg = 0, slideHeightDeg = 0; // target on the monitor
    std::wstring hotkeyProblems;
    std::wstring message;          // last action, shown in the status
    ULONGLONG messageTime = 0;

    XMFLOAT3 forward{ 0, 0, 1 }, up{ 0, 1, 0 };
    bool havePose = false;
    float previewYaw = 0, previewPitch = 0; // arrow keys in the preview without glasses
    bool fixedPose = false;                // snapshots: look where --yaw/--pitch say, not where the glasses point

    bool dirty = false;
    ULONGLONG lastSave = 0, lastMatch = 0, lastTrackingTry = 0, lastStatus = 0, lastFrame = 0, fpsStart = 0;
    int frameCount = 0;
    float fps = 0;
};

App g;

int Scale(int value) { return MulDiv(value, g.dpi, 96); }

std::wstring Format(const wchar_t* format, ...)
{
    wchar_t buffer[512];
    va_list args;
    va_start(args, format);
    vswprintf_s(buffer, format, args);
    va_end(args);
    return buffer;
}

void Message(const std::wstring& text)
{
    g.message = text;
    g.messageTime = GetTickCount64();
}

// ---------------------------------------------------------------------------
// Tutorial: one card per feature, shown in the monitor gap. Each step moves on
// when you have done what it asks (or with the tutorial key, which skips it).

enum TutorialEvent {
    TE_NEXT, TE_RECENTER, TE_ADDED, TE_GAZED, TE_DROPPED, TE_DEPTH, TE_SIZE, TE_ZOOM_OFF,
    TE_GAP_SET, TE_INPUT_ON, TE_INPUT_OFF, TE_SHOW, TE_CAMERA, TE_COMPACT_OFF,
};

struct TutorialStep { const wchar_t* title; const wchar_t* body; TutorialEvent done; };

// {T} and {.} become the tutorial and teacher keys.
const TutorialStep kTutorial[] = {
    { L"Welcome to DepthTether Desk",
      L"Your PC's windows float around you, fixed in the room. Each step shows one feature: practise it and the tutorial moves on. "
      L"Ctrl+Alt+{T} skips a step. Press Ctrl+Alt+{T} now to begin.", TE_NEXT },
    { L"1. Recenter", L"Look straight ahead and press Ctrl+Alt+R. Where you look becomes straight ahead.", TE_RECENTER },
    { L"2. Add a window", L"On your monitor, tick a window in the DepthTether Desk list. It appears just above or below this clear area, "
      L"which is kept free so you can see your monitor.", TE_ADDED },
    { L"3. Look at a window", L"Turn your head until a window gets a thin blue outline. The keys act on the window you look at.", TE_GAZED },
    { L"4. Move it", L"Look at a window and press Ctrl+Alt+M. Turn your head to carry it, then press Ctrl+Alt+M again to drop it.", TE_DROPPED },
    { L"5. Nearer and farther", L"Look at a window, hold Ctrl+Alt and roll the scroll wheel: away from you pushes it farther, "
      L"toward you brings it nearer. Ctrl+Alt+PgUp and PgDn do the same.", TE_DEPTH },
    { L"6. Size", L"Look at a window: Ctrl+Alt+Plus makes it larger, Ctrl+Alt+Minus smaller.", TE_SIZE },
    { L"7. Zoom to read", L"A window you keep looking at comes a little closer by itself. To pull it right up close, press Ctrl+Alt+Z; press it again to send it back.", TE_ZOOM_OFF },
    { L"8. Compact", L"Press Ctrl+Alt+C: every window becomes small and close together, so you hardly turn your head. Look at one for a moment and it grows to its normal size. Press Ctrl+Alt+C again for normal sizes.", TE_COMPACT_OFF },
    { L"9. Fit the clear area to your monitor", L"Press Ctrl+Alt+Home: a green + appears. Put it on your monitor's top-left corner and "
      L"press Ctrl+Alt+[, then on the bottom-right corner and press Ctrl+Alt+].", TE_GAP_SET },
    { L"10. Input View", L"Look at a floating window and press Ctrl+Alt+I. It slides to your monitor and comes to the front there, "
      L"ready for typing. Try typing into it.", TE_INPUT_ON },
    { L"11. Back to the room", L"Look at your monitor and press Ctrl+Alt+I to leave Input View.", TE_INPUT_OFF },
    { L"12. Hide and show", L"Ctrl+Alt+H hides every window, for a clear view of the room. Press it again to bring them back.", TE_SHOW },
    { L"13. Teacher mode", L"For video lessons: press Ctrl+Alt+{.}, look at your camera's lens and press Ctrl+Alt+{.} again. "
      L"A ring marks the camera so you know where to look. Or skip with Ctrl+Alt+{T}.", TE_CAMERA },
    { L"All done", L"The control window lists every key. Run this again any time with Ctrl+Alt+{T}. "
      L"Press Ctrl+Alt+{T} to close it.", TE_NEXT },
};
constexpr int kTutorialSteps = static_cast<int>(sizeof(kTutorial) / sizeof(kTutorial[0]));

std::wstring ExpandKeys(std::wstring text)
{
    for (auto [token, id] : { std::pair{ L"{T}", HK_TUTORIAL }, std::pair{ L"{.}", HK_TEACHER } }) {
        for (size_t at; (at = text.find(token)) != std::wstring::npos;) text.replace(at, 3, KeyName(id));
    }
    return text;
}

void SyncGapControls();

void SetTutorialStep(int step)
{
    g.tutorialStep = step >= kTutorialSteps ? -1 : step;
    if (g.tutorialStep < 0) {
        g.settings.tutorialSeen = true;
        g.dirty = true;
    }
    if (g.control) SyncGapControls();
}

// Something the tutorial may be waiting for happened.
void Tutorial(TutorialEvent e)
{
    if (g.tutorialStep < 0 || kTutorial[g.tutorialStep].done != e) return;
    if (e != TE_NEXT) g.tutorialDoneUntil = GetTickCount64() + 1500;
    SetTutorialStep(g.tutorialStep + 1);
}

std::vector<HWND> OwnWindows()
{
    return { g.control, g.output };
}

// ---------------------------------------------------------------------------
// Panels and windows

Panel* PanelForWindow(HWND hwnd)
{
    for (auto& panel : g.panels) {
        if (panel->hwnd == hwnd) return panel.get();
    }
    return nullptr;
}

constexpr UINT WM_APP_START_CAPTURES = WM_APP + 1;

// Captures can't start inside a notification sent by input (COM refuses the
// outgoing call), so StartCapture only marks the panel and posts a message.
void StartPendingCaptures();

void StartCapture(Panel& panel, HWND hwnd)
{
    panel.hwnd = hwnd;
    WindowInfo info;
    if (QueryWindowInfo(hwnd, info)) {
        panel.title = info.title;
        panel.exe = info.exe;
        panel.pixelW = std::max(64, static_cast<int>(info.bounds.right - info.bounds.left));
        panel.pixelH = std::max(64, static_cast<int>(info.bounds.bottom - info.bounds.top));
    }
    if (InSendMessage() && g.control) {
        PostMessageW(g.control, WM_APP_START_CAPTURES, 0, 0);
        return; // started from the posted message
    }
    panel.capture = std::make_unique<WindowCapture>(hwnd, g.renderer.device(), g.renderer.winrtDevice());
    if (!panel.capture->ok()) {
        // Windows refused: the window stays on your monitor only (see it there in Input View).
        Message(L"\"" + panel.title + L"\" can't be captured (" + panel.capture->error() + L"); it stays on your monitor.");
        panel.capture.reset();
        if (std::find(g.uncapturable.begin(), g.uncapturable.end(), hwnd) == g.uncapturable.end()) g.uncapturable.push_back(hwnd);
        if (g.control) PostMessageW(g.control, WM_APP_START_CAPTURES, 0, 0); // removes the panel
    }
}

// Apps can ask Windows to keep a window out of captures (password managers,
// some video players); those would show as black, so they stay on the monitor.
bool BlocksCapture(HWND hwnd)
{
    DWORD affinity = WDA_NONE;
    if (GetWindowDisplayAffinity(hwnd, &affinity) && affinity != WDA_NONE) return true;
    return std::find(g.uncapturable.begin(), g.uncapturable.end(), hwnd) != g.uncapturable.end();
}

void RemovePanel(Panel* panel);
void FillList();

void StartPendingCaptures()
{
    g.retired.clear();
    // Panels whose window refused capture: drop them, the window stays on the monitor.
    std::vector<Panel*> refused;
    for (auto& panel : g.panels) {
        if (panel->hwnd && !panel->capture && std::find(g.uncapturable.begin(), g.uncapturable.end(), panel->hwnd) != g.uncapturable.end())
            refused.push_back(panel.get());
    }
    for (Panel* p : refused) RemovePanel(p);
    if (!refused.empty()) FillList();
    g.retired.clear();
    for (auto& panel : g.panels) {
        if (panel->hwnd && !panel->capture) StartCapture(*panel, panel->hwnd);
    }
}

void StopCapture(Panel& panel)
{
    panel.capture.reset();
    panel.hwnd = nullptr;
    if (g.carried == &panel) g.carried = nullptr;
    if (g.gazed == &panel) g.gazed = nullptr;
    if (g.sliding == &panel) g.sliding = nullptr;
}

// Finds open windows for saved panels: same app and title first, then the
// only window of the same app (titles of browsers and editors change).
void MatchSavedPanels()
{
    bool any = false;
    for (auto& panel : g.panels) any |= panel->hwnd == nullptr;
    if (!any || !g.rendererOk) return;
    const auto windows = ListCapturableWindows(OwnWindows());
    auto used = [](HWND hwnd) { return PanelForWindow(hwnd) != nullptr; };
    for (auto& panel : g.panels) {
        if (panel->hwnd) continue;
        HWND found = nullptr;
        for (const auto& w : windows) {
            if (!used(w.hwnd) && !BlocksCapture(w.hwnd) && _wcsicmp(w.exe.c_str(), panel->exe.c_str()) == 0 && w.title == panel->title) { found = w.hwnd; break; }
        }
        if (!found) {
            int count = 0;
            HWND candidate = nullptr;
            for (const auto& w : windows) {
                if (!used(w.hwnd) && !BlocksCapture(w.hwnd) && _wcsicmp(w.exe.c_str(), panel->exe.c_str()) == 0) { count++; candidate = w.hwnd; }
            }
            if (count == 1) found = candidate;
        }
        if (found) StartCapture(*panel, found);
    }
}

void CompactAll();

Panel* AddPanel(HWND hwnd)
{
    auto panel = std::make_unique<Panel>();
    Panel* raw = panel.get();
    StartCapture(*raw, hwnd);
    PlaceNewPanel(*raw, g.panels, g.settings.focalPx, g.settings.distanceM, g.settings);
    g.panels.push_back(std::move(panel));
    if (g.settings.compact) CompactAll();
    g.dirty = true;
    return raw;
}

void RemovePanel(Panel* panel)
{
    if (!panel) return;
    if (g.selected == panel) g.selected = nullptr;
    if (g.carried == panel) g.carried = nullptr;
    if (g.gazed == panel) g.gazed = nullptr;
    if (g.sliding == panel) g.sliding = nullptr;
    if (g.dwellPanel == panel) g.dwellPanel = nullptr;
    if (g.gazeZoomPanel == panel) g.gazeZoomPanel = nullptr;
    auto it = std::find_if(g.panels.begin(), g.panels.end(), [&](const auto& p) { return p.get() == panel; });
    if (it == g.panels.end()) return;
    g.retired.push_back(std::move(*it));
    g.panels.erase(it);
    PostMessageW(g.control, WM_APP_START_CAPTURES, 0, 0); // releases it outside this call
    g.dirty = true;
    if (g.settings.compact) CompactAll();
}

bool GapActive();

// Compact: all windows small and packed, around the gap when it's clear, else straight ahead.
void CompactAll()
{
    std::vector<Panel*> order;
    for (auto& panel : g.panels) order.push_back(panel.get());
    CompactPanels(order, g.settings.focalPx, g.settings.distanceM, g.settings, GapActive());
    g.dirty = true;
}

void ArrangeAll()
{
    if (g.settings.compact) {
        CompactAll();
        return;
    }
    std::vector<Panel*> order;
    for (auto& panel : g.panels) order.push_back(panel.get());
    ArrangePanels(order, g.settings.focalPx, g.settings.distanceM, g.settings);
    g.dirty = true;
}

// ---------------------------------------------------------------------------
// Control window

void FillList();
void SyncSelectedControls();

HWND MakeControl(const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id, DWORD exStyle = 0)
{
    HWND hwnd = CreateWindowExW(exStyle, cls, text, WS_CHILD | WS_VISIBLE | style, Scale(x), Scale(y), Scale(w), Scale(h),
                                g.control, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g.instance, nullptr);
    static HFONT font = nullptr;
    if (!font) {
        NONCLIENTMETRICSW metrics{ sizeof(metrics) };
        SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, g.dpi);
        font = CreateFontIndirectW(&metrics.lfMessageFont);
    }
    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return hwnd;
}

HWND MakeSlider(const wchar_t* label, int y, int id, int min, int max, HWND* value)
{
    MakeControl(L"STATIC", label, 0, 16, y + 4, 90, 20, -1);
    HWND bar = MakeControl(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 106, y, 330, 28, id);
    SendMessageW(bar, TBM_SETRANGEMIN, FALSE, min);
    SendMessageW(bar, TBM_SETRANGEMAX, TRUE, max);
    *value = MakeControl(L"STATIC", L"", 0, 444, y + 4, 90, 20, -1);
    return bar;
}

void SetEditNumber(HWND edit, float value, const wchar_t* format)
{
    g.updatingUi = true;
    SetWindowTextW(edit, Format(format, value).c_str());
    g.updatingUi = false;
}

void SyncGapControls()
{
    const DeskSettings& s = g.settings;
    g.updatingUi = true;
    SendMessageW(g.gapYawBar, TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(s.gapYawDeg)));
    SendMessageW(g.gapPitchBar, TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(s.gapPitchDeg)));
    SendMessageW(g.gapWidthBar, TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(s.gapWidthDeg)));
    SendMessageW(g.gapHeightBar, TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(s.gapHeightDeg)));
    SendMessageW(g.gapDistanceBar, TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(s.gapDistanceM * 10)));
    SetWindowTextW(g.gapYawValue, Format(L"%+.0f° %s", s.gapYawDeg, s.gapYawDeg > 0.5f ? L"right" : s.gapYawDeg < -0.5f ? L"left" : L"").c_str());
    SetWindowTextW(g.gapPitchValue, Format(L"%+.0f° %s", s.gapPitchDeg, s.gapPitchDeg > 0.5f ? L"up" : s.gapPitchDeg < -0.5f ? L"down" : L"").c_str());
    SetWindowTextW(g.gapWidthValue, Format(L"%.0f°", s.gapWidthDeg).c_str());
    SetWindowTextW(g.gapHeightValue, Format(L"%.0f°", s.gapHeightDeg).c_str());
    SetWindowTextW(g.gapDistanceValue, Format(L"%.0f cm", s.gapDistanceM * 100).c_str());
    SetWindowTextW(g.inputButton, g.inputView ? L"Leave Input View" : L"Input View");
    SetWindowTextW(g.gapSetupButton, g.gapSetup ? L"Done" : L"Set up gap");
    SendMessageW(g.cameraSizeBar, TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(s.cameraGapDeg)));
    SetWindowTextW(g.cameraSizeValue, Format(L"%.0f°", s.cameraGapDeg).c_str());
    SetWindowTextW(g.tutorialButton, g.tutorialStep >= 0 ? L"Next step" : L"Tutorial");
    SetWindowTextW(g.compactButton, s.compact ? L"Normal size" : L"Compact");
    SetWindowTextW(g.teacherButton, g.placingCamera ? L"Mark camera" : g.teacher ? L"Leave teacher" : L"Teacher mode");
    g.updatingUi = false;
}

void SyncAllControls();

void CreateControls()
{
    int y = 10;
    MakeControl(L"STATIC",
                L"Tick windows to float them around you in the glasses. The real windows stay where they are: "
                L"keep them on your main screen and use them there as usual.",
                0, 16, y, 520, 36, -1);
    y += 42;
    g.showButton = MakeControl(L"BUTTON", L"Show on glasses", BS_PUSHBUTTON | WS_TABSTOP, 16, y, 120, 28, CTL_SHOW);
    g.previewButton = MakeControl(L"BUTTON", L"Preview window", BS_PUSHBUTTON | WS_TABSTOP, 142, y, 110, 28, CTL_PREVIEW);
    MakeControl(L"BUTTON", L"Recenter", BS_PUSHBUTTON | WS_TABSTOP, 258, y, 80, 28, CTL_RECENTER);
    MakeControl(L"BUTTON", L"Arrange all", BS_PUSHBUTTON | WS_TABSTOP, 344, y, 90, 28, CTL_ARRANGE);
    MakeControl(L"BUTTON", L"Refresh list", BS_PUSHBUTTON | WS_TABSTOP, 440, y, 96, 28, CTL_REFRESH);
    y += 36;

    g.list = MakeControl(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP | WS_BORDER, 16, y, 520, 210, CTL_LIST);
    ListView_SetExtendedListViewStyle(g.list, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    LVCOLUMNW column{ LVCF_TEXT | LVCF_WIDTH };
    column.pszText = const_cast<wchar_t*>(L"Window");
    column.cx = Scale(340);
    ListView_InsertColumn(g.list, 0, &column);
    column.pszText = const_cast<wchar_t*>(L"App");
    column.cx = Scale(150);
    ListView_InsertColumn(g.list, 1, &column);
    y += 218;

    g.selectedLabel = MakeControl(L"STATIC", L"Select a ticked window to place it.", 0, 16, y, 420, 20, CTL_SELECTED);
    MakeControl(L"BUTTON", L"Remove", BS_PUSHBUTTON | WS_TABSTOP, 456, y - 4, 80, 26, CTL_REMOVE);
    y += 24;
    g.yawBar = MakeSlider(L"Left / right", y, CTL_YAW, -150, 150, &g.yawValue); y += 32;
    g.pitchBar = MakeSlider(L"Down / up", y, CTL_PITCH, -60, 60, &g.pitchValue); y += 32;
    g.distanceBar = MakeSlider(L"Distance", y, CTL_DISTANCE, static_cast<int>(kMinDistanceM * 10), static_cast<int>(kMaxDistanceM * 10), &g.distanceValue); y += 32;
    g.sizeBar = MakeSlider(L"Size", y, CTL_SIZE, 20, 300, &g.sizeValue); y += 40;

    MakeControl(L"STATIC", L"Display", 0, 16, y + 4, 60, 20, -1);
    g.modeCombo = MakeControl(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 76, y, 176, 200, CTL_MODE);
    for (const wchar_t* item : { L"Auto (by display shape)", L"2D", L"Full SBS 3D (3840x1080)", L"Half SBS 3D (1920x1080)" }) {
        SendMessageW(g.modeCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item));
    }
    g.outlineCheck = MakeControl(L"BUTTON", L"Outline what I look at", BS_AUTOCHECKBOX | WS_TABSTOP, 262, y + 2, 168, 22, CTL_OUTLINE);
    g.mipmapsCheck = MakeControl(L"BUTTON", L"Smooth text", BS_AUTOCHECKBOX | WS_TABSTOP, 434, y + 2, 104, 22, CTL_MIPMAPS);
    y += 32;
    g.gazeZoomCheck = MakeControl(L"BUTTON", L"Zoom what I look at after", BS_AUTOCHECKBOX | WS_TABSTOP, 16, y + 2, 172, 22, CTL_GAZE_ZOOM);
    g.dwellEdit = MakeControl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 190, y, 40, 24, CTL_DWELL, WS_EX_CLIENTEDGE);
    MakeControl(L"STATIC", L"ms, back after", 0, 234, y + 4, 86, 20, -1);
    g.releaseEdit = MakeControl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 320, y, 40, 24, CTL_RELEASE, WS_EX_CLIENTEDGE);
    MakeControl(L"STATIC", L"ms", 0, 364, y + 4, 22, 20, -1);
    MakeControl(L"STATIC", L"Green + m", 0, 392, y + 4, 60, 20, -1);
    g.crossDistanceEdit = MakeControl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 452, y, 40, 24, CTL_CROSS_DISTANCE, WS_EX_CLIENTEDGE);
    y += 32;
    MakeControl(L"STATIC", L"Focal px", 0, 16, y + 4, 60, 20, -1);
    g.focalEdit = MakeControl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 76, y, 60, 24, CTL_FOCAL, WS_EX_CLIENTEDGE);
    MakeControl(L"STATIC", L"IPD mm", 0, 146, y + 4, 50, 20, -1);
    g.ipdEdit = MakeControl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 198, y, 46, 24, CTL_IPD, WS_EX_CLIENTEDGE);
    MakeControl(L"STATIC", L"Prediction ms", 0, 254, y + 4, 86, 20, -1);
    g.predictionEdit = MakeControl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 340, y, 40, 24, CTL_PREDICTION, WS_EX_CLIENTEDGE);
    MakeControl(L"STATIC", L"New at m", 0, 390, y + 4, 60, 20, -1);
    g.defaultDistanceEdit = MakeControl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 452, y, 40, 24, CTL_DEFAULT_DISTANCE, WS_EX_CLIENTEDGE);
    y += 32;
    g.poseFilterCheck = MakeControl(L"BUTTON", L"Steady the picture (One Euro filter)", BS_AUTOCHECKBOX | WS_TABSTOP, 16, y + 2, 250, 22, CTL_POSE_FILTER);
    MakeControl(L"STATIC", L"still Hz", 0, 280, y + 4, 52, 20, -1);
    g.euroCutoffEdit = MakeControl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 334, y, 40, 24, CTL_EURO_CUTOFF, WS_EX_CLIENTEDGE);
    MakeControl(L"STATIC", L"speed", 0, 400, y + 4, 44, 20, -1);
    g.euroBetaEdit = MakeControl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 452, y, 40, 24, CTL_EURO_BETA, WS_EX_CLIENTEDGE);
    y += 38;

    // Input View and the monitor gap
    MakeControl(L"STATIC", L"Input View clears a gap where you see your real monitor through the glasses. "
                           L"Set the gap so it covers the monitor.", 0, 16, y, 520, 36, -1);
    y += 40;
    g.inputButton = MakeControl(L"BUTTON", L"Input View", BS_PUSHBUTTON | WS_TABSTOP, 16, y, 110, 28, CTL_INPUT);
    g.gapSetupButton = MakeControl(L"BUTTON", L"Set up gap", BS_PUSHBUTTON | WS_TABSTOP, 132, y, 110, 28, CTL_GAP_SETUP);
    g.gapAlwaysCheck = MakeControl(L"BUTTON", L"Always keep the gap clear", BS_AUTOCHECKBOX | WS_TABSTOP, 256, y + 3, 260, 22, CTL_GAP_ALWAYS);
    y += 36;
    g.gapYawBar = MakeSlider(L"Gap left/right", y, CTL_GAP_YAW, -120, 120, &g.gapYawValue); y += 32;
    g.gapPitchBar = MakeSlider(L"Gap down/up", y, CTL_GAP_PITCH, -70, 50, &g.gapPitchValue); y += 32;
    g.gapWidthBar = MakeSlider(L"Gap width", y, CTL_GAP_WIDTH, 5, 140, &g.gapWidthValue); y += 32;
    g.gapHeightBar = MakeSlider(L"Gap height", y, CTL_GAP_HEIGHT, 5, 100, &g.gapHeightValue); y += 32;
    g.gapDistanceBar = MakeSlider(L"Monitor at", y, CTL_GAP_DISTANCE, 3, 30, &g.gapDistanceValue); y += 36;

    // Tutorial and teacher mode
    g.tutorialButton = MakeControl(L"BUTTON", L"Tutorial", BS_PUSHBUTTON | WS_TABSTOP, 16, y, 88, 28, CTL_TUTORIAL);
    g.teacherButton = MakeControl(L"BUTTON", L"Teacher mode", BS_PUSHBUTTON | WS_TABSTOP, 108, y, 100, 28, CTL_TEACHER);
    MakeControl(L"BUTTON", L"Place camera", BS_PUSHBUTTON | WS_TABSTOP, 212, y, 96, 28, CTL_PLACE_CAMERA);
    g.compactButton = MakeControl(L"BUTTON", L"Compact", BS_PUSHBUTTON | WS_TABSTOP, 312, y, 92, 28, CTL_COMPACT);
    MakeControl(L"BUTTON", L"Reset everything", BS_PUSHBUTTON | WS_TABSTOP, 408, y, 128, 28, CTL_RESET);
    y += 34;
    g.cameraOnlyCheck = MakeControl(L"BUTTON", L"In teacher mode, clear only around the camera, not the whole monitor",
                                    BS_AUTOCHECKBOX | WS_TABSTOP, 16, y, 520, 22, CTL_CAMERA_ONLY);
    y += 28;
    g.cameraSizeBar = MakeSlider(L"Camera area", y, CTL_CAMERA_SIZE, 3, 40, &g.cameraSizeValue); y += 38;

    g.status = MakeControl(L"STATIC", L"", 0, 16, y, 520, 66, CTL_STATUS);
    y += 70;
    std::wstring help = L"Keys (Ctrl+Alt+key, work in any app):\n";
    for (const auto& hk : kHotkeys) help += Format(L"  %-5s %s\n", hk.keyName, hk.action);
    MakeControl(L"STATIC", help.c_str(), 0, 16, y, 520, 290, -1);

    SyncAllControls();
}

// Every control from the settings (at start, and after Reset everything).
void SyncAllControls()
{
    const int modeIndex = g.settings.mode == L"mono" ? 1 : g.settings.mode == L"full" ? 2 : g.settings.mode == L"half" ? 3 : 0;
    SendMessageW(g.modeCombo, CB_SETCURSEL, modeIndex, 0);
    Button_SetCheck(g.outlineCheck, g.settings.gazeOutline ? BST_CHECKED : BST_UNCHECKED);
    Button_SetCheck(g.mipmapsCheck, g.settings.mipmaps ? BST_CHECKED : BST_UNCHECKED);
    Button_SetCheck(g.gazeZoomCheck, g.settings.gazeZoom ? BST_CHECKED : BST_UNCHECKED);
    SetEditNumber(g.crossDistanceEdit, g.settings.crossDistanceM, L"%.2f");
    SetEditNumber(g.dwellEdit, g.settings.gazeDwellMs, L"%.0f");
    Button_SetCheck(g.poseFilterCheck, g.settings.poseFilter ? BST_CHECKED : BST_UNCHECKED);
    SetEditNumber(g.euroCutoffEdit, g.settings.euroMinCutoffHz, L"%.2f");
    SetEditNumber(g.euroBetaEdit, g.settings.euroBeta, L"%.3f");
    SetEditNumber(g.releaseEdit, g.settings.gazeReleaseMs, L"%.0f");
    SetEditNumber(g.focalEdit, g.settings.focalPx, L"%.0f");
    SetEditNumber(g.ipdEdit, g.settings.ipdMm, L"%.1f");
    SetEditNumber(g.predictionEdit, g.settings.predictionMs, L"%.0f");
    SetEditNumber(g.defaultDistanceEdit, g.settings.distanceM, L"%.1f");
    Button_SetCheck(g.gapAlwaysCheck, g.settings.gapAlways ? BST_CHECKED : BST_UNCHECKED);
    Button_SetCheck(g.cameraOnlyCheck, g.settings.cameraGapOnly ? BST_CHECKED : BST_UNCHECKED);
    SyncGapControls();
}

void FillList()
{
    g.updatingUi = true;
    ListView_DeleteAllItems(g.list);
    g.rows.clear();
    const auto windows = ListCapturableWindows(OwnWindows());
    for (const auto& w : windows) g.rows.push_back({ w.hwnd, PanelForWindow(w.hwnd) });
    for (auto& panel : g.panels) {
        if (!panel->hwnd) g.rows.push_back({ nullptr, panel.get() });
    }
    // Ticked rows first, in panel order, then the rest; windows that block capture last.
    auto rank = [](const Row& r) { return r.panel ? 0 : (r.hwnd && BlocksCapture(r.hwnd)) ? 2 : 1; };
    std::stable_sort(g.rows.begin(), g.rows.end(), [&](const Row& a, const Row& b) { return rank(a) < rank(b); });

    int index = 0;
    for (const Row& row : g.rows) {
        WindowInfo info;
        std::wstring title, app;
        if (row.hwnd && QueryWindowInfo(row.hwnd, info)) {
            title = info.title + (BlocksCapture(row.hwnd) ? L"  (blocks capture: stays on your monitor)"
                                  : info.minimized ? L"  (minimized: no live picture)" : L"");
            app = info.exe;
        } else if (row.panel) {
            title = row.panel->title;
            app = row.panel->exe + L" (not open)";
        }
        LVITEMW item{ LVIF_TEXT | LVIF_PARAM };
        item.iItem = index;
        item.pszText = title.data();
        item.lParam = index;
        ListView_InsertItem(g.list, &item);
        ListView_SetItemText(g.list, index, 1, app.data());
        ListView_SetCheckState(g.list, index, row.panel != nullptr);
        if (row.panel && row.panel == g.selected) ListView_SetItemState(g.list, index, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        index++;
    }
    g.updatingUi = false;
}

void SyncSelectedControls()
{
    g.updatingUi = true;
    const bool on = g.selected != nullptr;
    for (HWND bar : { g.yawBar, g.pitchBar, g.distanceBar, g.sizeBar }) EnableWindow(bar, on);
    if (on) {
        Panel& p = *g.selected;
        SetWindowTextW(g.selectedLabel, (L"Placing: " + p.title).c_str());
        SendMessageW(g.yawBar, TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(p.yawDeg)));
        SendMessageW(g.pitchBar, TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(p.pitchDeg)));
        SendMessageW(g.distanceBar, TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(p.distanceM * 10)));
        SendMessageW(g.sizeBar, TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(p.scale * 100)));
        SetWindowTextW(g.yawValue, Format(L"%+.0f° %s", p.yawDeg, p.yawDeg > 0.5f ? L"right" : p.yawDeg < -0.5f ? L"left" : L"").c_str());
        SetWindowTextW(g.pitchValue, Format(L"%+.0f° %s", p.pitchDeg, p.pitchDeg > 0.5f ? L"up" : p.pitchDeg < -0.5f ? L"down" : L"").c_str());
        SetWindowTextW(g.distanceValue, Format(L"%.1f m", p.distanceM).c_str());
        SetWindowTextW(g.sizeValue, Format(L"%.0f%%  %.0f° wide", p.scale * 100, AngularWidthDeg(p, g.settings.focalPx)).c_str());
    } else {
        SetWindowTextW(g.selectedLabel, L"Select a ticked window to place it.");
        for (HWND value : { g.yawValue, g.pitchValue, g.distanceValue, g.sizeValue }) SetWindowTextW(value, L"");
    }
    g.updatingUi = false;
}

void UpdateStatus()
{
    std::wstring text;
    RokidTrackingStatus st{};
    if (RokidTracking_IsRunning()) {
        char model[64] = {};
        RokidTracking_GetModelName(model, sizeof(model));
        RokidTracking_GetStatus(&st);
        text += Format(L"%S: tracking %.0f samples/s%s", model, st.sampleRate,
                       st.gyroCalibrated ? L"" : L" (hold still ~1 s to calibrate)");
        float ypr[3];
        if (RokidTracking_GetYawPitchRoll(0, ypr)) text += Format(L", yaw %+.0f° pitch %+.0f°", ypr[0], ypr[1]);
    } else {
        text += L"Glasses not found: plug in the USB cable (rechecking every 2 s).";
    }
    text += L"\n";
    if (g.output) {
        RECT rc;
        GetClientRect(g.output, &rc);
        text += Format(L"%s %dx%d, %.0f fps", g.outputIsPreview ? L"Preview" : L"On glasses", rc.right, rc.bottom, g.fps);
    } else {
        text += L"Not showing.";
    }
    int live = 0;
    for (auto& p : g.panels) live += p->capture && p->capture->hasFrame();
    text += Format(L"; %d of %d windows live", live, static_cast<int>(g.panels.size()));
    if (g.gazed) text += L"; looking at: " + g.gazed->title.substr(0, 40);
    text += L"\n";
    if (!g.message.empty() && GetTickCount64() - g.messageTime < 8000) text += g.message;
    else if (!g.hotkeyProblems.empty()) text += g.hotkeyProblems;
    SetWindowTextW(g.status, text.c_str());
}

void ReadSettingsFromControls(int id)
{
    if (g.updatingUi) return;
    wchar_t text[32] = {};
    auto read = [&](HWND edit, float min, float max, float& target) {
        GetWindowTextW(edit, text, 32);
        const float value = static_cast<float>(_wtof(text));
        if (value >= min && value <= max) { target = value; g.dirty = true; }
    };
    switch (id) {
    case CTL_FOCAL: read(g.focalEdit, 900, 6000, g.settings.focalPx); break;
    case CTL_IPD: read(g.ipdEdit, 45, 85, g.settings.ipdMm); break;
    case CTL_PREDICTION: read(g.predictionEdit, 0, 100, g.settings.predictionMs); break;
    case CTL_DEFAULT_DISTANCE: read(g.defaultDistanceEdit, kMinDistanceM, kMaxDistanceM, g.settings.distanceM); break;
    case CTL_CROSS_DISTANCE: read(g.crossDistanceEdit, 0.3f, 5.0f, g.settings.crossDistanceM); break;
    case CTL_DWELL: read(g.dwellEdit, 0.0f, 3000.0f, g.settings.gazeDwellMs); break;
    case CTL_EURO_CUTOFF: read(g.euroCutoffEdit, 0.01f, 30.0f, g.settings.euroMinCutoffHz); break;
    case CTL_EURO_BETA: read(g.euroBetaEdit, 0.0f, 10.0f, g.settings.euroBeta); break;
    case CTL_POSE_FILTER: g.settings.poseFilter = Button_GetCheck(g.poseFilterCheck) == BST_CHECKED; g.poseFilter.Reset(); g.dirty = true; break;
    case CTL_RELEASE: read(g.releaseEdit, 0.0f, 3000.0f, g.settings.gazeReleaseMs); break;
    case CTL_MODE: {
        const int index = static_cast<int>(SendMessageW(g.modeCombo, CB_GETCURSEL, 0, 0));
        g.settings.mode = index == 1 ? L"mono" : index == 2 ? L"full" : index == 3 ? L"half" : L"auto";
        g.dirty = true;
        break;
    }
    case CTL_OUTLINE: g.settings.gazeOutline = Button_GetCheck(g.outlineCheck) == BST_CHECKED; g.dirty = true; break;
    case CTL_MIPMAPS:
        g.settings.mipmaps = Button_GetCheck(g.mipmapsCheck) == BST_CHECKED;
        g.dirty = true;
        // Turned on: rebuild every window's small copies now, not at its next frame.
        if (g.settings.mipmaps) for (auto& p : g.panels) if (p->capture) p->capture->MarkStale();
        break;
    }
}

// ---------------------------------------------------------------------------
// Output window (on the glasses, or a preview window)

bool FindGlassesRect(RECT& rect)
{
    int xywh[4];
    if (!RokidTracking_GetDisplayRect(xywh)) return false;
    rect = { xywh[0], xywh[1], xywh[0] + xywh[2], xywh[1] + xywh[3] };
    return true;
}

void CloseOutput()
{
    if (!g.output) return;
    g.renderer.DetachWindow();
    DestroyWindow(g.output);
    g.output = nullptr;
    SetWindowTextW(g.showButton, L"Show on glasses");
    SetWindowTextW(g.previewButton, L"Preview window");
}

bool OpenOutput(bool preview)
{
    CloseOutput();
    RECT rect{};
    DWORD style, exStyle;
    if (preview) {
        RECT work;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        const int w = Scale(1280), h = Scale(720);
        rect = { work.left + 60, work.top + 60, work.left + 60 + w, work.top + 60 + h };
        style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
        exStyle = 0;
        AdjustWindowRectEx(&rect, style, FALSE, exStyle);
    } else {
        if (!FindGlassesRect(rect)) {
            Message(L"The glasses' display wasn't found among the monitors. Is the video cable plugged in? "
                    L"Use Preview window to try it on this screen.");
            return false;
        }
        style = WS_POPUP | WS_VISIBLE;
        // No activation: the glasses never take the keyboard from your apps.
        exStyle = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    }
    g.output = CreateWindowExW(exStyle, L"DepthTetherDeskOutput", preview ? L"DepthTether Desk preview" : L"DepthTether Desk",
                               style, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
                               nullptr, nullptr, g.instance, nullptr);
    if (!g.output) return false;
    // Keep the output out of window captures (including our own).
    SetWindowDisplayAffinity(g.output, WDA_EXCLUDEFROMCAPTURE);
    g.outputIsPreview = preview;
    RECT client;
    GetClientRect(g.output, &client);
    if (!g.renderer.AttachWindow(g.output, client.right, client.bottom)) {
        Message(g.renderer.error());
        DestroyWindow(g.output);
        g.output = nullptr;
        return false;
    }
    ShowWindow(g.output, preview ? SW_SHOW : SW_SHOWNOACTIVATE);
    SetWindowTextW(preview ? g.previewButton : g.showButton, L"Hide");
    return true;
}

LRESULT CALLBACK OutputProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
    case WM_SIZE:
        if (hwnd == g.output && g.renderer.hasWindow()) g.renderer.Resize(LOWORD(lParam), HIWORD(lParam));
        return 0;
    case WM_KEYDOWN:
        // Preview without glasses: look around with the arrow keys.
        if (wParam == VK_LEFT) g.previewYaw -= 5;
        else if (wParam == VK_RIGHT) g.previewYaw += 5;
        else if (wParam == VK_UP) g.previewPitch = std::min(g.previewPitch + 5, 80.0f);
        else if (wParam == VK_DOWN) g.previewPitch = std::max(g.previewPitch - 5, -80.0f);
        else if (wParam == VK_ESCAPE) CloseOutput();
        return 0;
    case WM_MOUSEACTIVATE:
        return g.outputIsPreview ? MA_ACTIVATE : MA_NOACTIVATE;
    case WM_CLOSE:
        CloseOutput();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ---------------------------------------------------------------------------
// Input View and the monitor gap

float WrapDeg(float deg)
{
    deg = std::fmod(deg + 180.0f, 360.0f);
    if (deg < 0) deg += 360.0f;
    return deg - 180.0f;
}

bool GapActive() { return g.inputView || g.settings.gapAlways; }
bool CameraShown() { return g.teacher && g.settings.haveCamera && !g.placingCamera; }
// Teacher mode can shrink the clear area to just around the camera.
bool MonitorGapClear() { return GapActive() && !(CameraShown() && g.settings.cameraGapOnly); }
// Is this direction inside the gap, where you see your real monitor?
bool InGap(FXMVECTOR direction)
{
    float yaw, pitch;
    DirectionToYawPitch(direction, &yaw, &pitch);
    const DeskSettings& s = g.settings;
    return std::fabs(WrapDeg(yaw - s.gapYawDeg)) <= s.gapWidthDeg / 2 && std::fabs(pitch - s.gapPitchDeg) <= s.gapHeightDeg / 2;
}

bool InCameraArea(FXMVECTOR direction)
{
    float yaw, pitch;
    DirectionToYawPitch(direction, &yaw, &pitch);
    const DeskSettings& s = g.settings;
    return std::fabs(WrapDeg(yaw - s.cameraYawDeg)) <= s.cameraGapDeg / 2 && std::fabs(pitch - s.cameraPitchDeg) <= s.cameraGapDeg / 2;
}

// Looking through a clear area at the real world (monitor or camera), not at a panel.
bool LookingThrough(FXMVECTOR direction)
{
    return (MonitorGapClear() && InGap(direction)) || (CameraShown() && InCameraArea(direction));
}

// A flat rectangle facing you, centred in this direction.
XMMATRIX FacingWorld(float yawDeg, float pitchDeg, float distanceM, float widthM, float heightM)
{
    const float yaw = XMConvertToRadians(yawDeg), pitch = XMConvertToRadians(pitchDeg);
    const XMVECTOR centre = XMVectorSet(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch), 0) * distanceM;
    return XMMatrixScaling(widthM, heightM, 1.0f) * XMMatrixRotationX(-pitch) * XMMatrixRotationY(yaw) * XMMatrixTranslationFromVector(centre);
}

float SizeForAngle(float angleDeg, float distanceM) { return 2.0f * distanceM * std::tan(XMConvertToRadians(angleDeg) / 2.0f); }
float AngleForSize(float sizeM, float distanceM) { return XMConvertToDegrees(2.0f * std::atan(sizeM / 2.0f / distanceM)); }

XMMATRIX GapWorld(float extraDeg)
{
    const DeskSettings& s = g.settings;
    return FacingWorld(s.gapYawDeg, s.gapPitchDeg, s.gapDistanceM,
                       SizeForAngle(s.gapWidthDeg + extraDeg, s.gapDistanceM), SizeForAngle(s.gapHeightDeg + extraDeg, s.gapDistanceM));
}

// Where a window is on your real monitor, as a direction and size in the gap.
// The gap stands for the monitor that holds the window (or the main monitor
// if the window is on the glasses).
bool WindowInGap(HWND hwnd, float& yaw, float& pitch, float& widthDeg, float& heightDeg)
{
    RECT b;
    if (!hwnd || FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &b, sizeof(b)))) return false;
    MONITORINFO mi{ sizeof(mi) };
    GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi);
    RECT glasses{};
    if (FindGlassesRect(glasses) && EqualRect(&glasses, &mi.rcMonitor)) {
        GetMonitorInfoW(MonitorFromPoint({ 0, 0 }, MONITOR_DEFAULTTOPRIMARY), &mi);
    }
    const RECT& m = mi.rcMonitor;
    const float mw = static_cast<float>(m.right - m.left), mh = static_cast<float>(m.bottom - m.top);
    const float fx = ((b.left + b.right) / 2.0f - m.left) / mw, fy = ((b.top + b.bottom) / 2.0f - m.top) / mh;
    const DeskSettings& s = g.settings;
    yaw = s.gapYawDeg + (fx - 0.5f) * s.gapWidthDeg;
    pitch = s.gapPitchDeg - (fy - 0.5f) * s.gapHeightDeg;
    widthDeg = (b.right - b.left) / mw * s.gapWidthDeg;
    heightDeg = (b.bottom - b.top) / mh * s.gapHeightDeg;
    return true;
}

// The panel flies to where its window is on your monitor, then jumps back.
void StartSlide(Panel* p)
{
    if (!p || !WindowInGap(p->hwnd, g.slideYaw, g.slidePitch, g.slideWidthDeg, g.slideHeightDeg)) return;
    g.sliding = p;
    g.slideStart = GetTickCount64();
}

// Brings the real window to the front, ready for typing, with the mouse on it.
void FocusForInput(Panel* p)
{
    if (!p || !p->hwnd) return;
    if (IsIconic(p->hwnd)) ShowWindow(p->hwnd, SW_RESTORE);
    SetForegroundWindow(p->hwnd);
    RECT b;
    POINT cursor;
    GetCursorPos(&cursor);
    if (SUCCEEDED(DwmGetWindowAttribute(p->hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &b, sizeof(b))) && !PtInRect(&b, cursor)) {
        const float u = p == g.gazed ? g.gazeU : 0.5f, v = p == g.gazed ? g.gazeV : 0.5f;
        POINT point{ b.left + static_cast<LONG>(u * (b.right - b.left)), b.top + static_cast<LONG>(v * (b.bottom - b.top)) };
        RECT glasses{};
        if (MonitorFromPoint(point, MONITOR_DEFAULTTONULL) && !(FindGlassesRect(glasses) && PtInRect(&glasses, point))) SetCursorPos(point.x, point.y);
    }
    StartSlide(p);
}

void SetGapSetup(bool on)
{
    g.gapSetup = on;
    g.haveTopLeft = false;
    if (on) {
        // [ and ] are only taken while setting up.
        RegisterHotKey(g.control, HK_GAP_TOP_LEFT, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_OEM_4);
        RegisterHotKey(g.control, HK_GAP_BOTTOM_RIGHT, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_OEM_6);
        Message(L"Gap setup: put the + on your monitor's top-left corner and press Ctrl+Alt+[, "
                L"then on its bottom-right corner and press Ctrl+Alt+]. Or use the gap sliders.");
    } else {
        UnregisterHotKey(g.control, HK_GAP_TOP_LEFT);
        UnregisterHotKey(g.control, HK_GAP_BOTTOM_RIGHT);
    }
    SyncGapControls();
}

// The gap (or camera) moved or changed size: keep windows clear of it.
void OnGapChanged()
{
    if (g.settings.compact) {
        CompactAll();
    } else if (const int moved = KeepClearOfGap(g.panels, g.settings.focalPx, g.settings)) {
        Message(Format(L"%d window%s moved clear of the gap.", moved, moved == 1 ? L"" : L"s"));
    }
    g.dirty = true;
}

void SetInputView(bool on)
{
    const bool wasClear = GapActive();
    g.inputView = on;
    if (g.settings.compact && GapActive() != wasClear) CompactAll(); // around the gap, or back to the middle
    if (!on) g.sliding = nullptr;
    SyncGapControls();
}

// ---------------------------------------------------------------------------
// Actions on the window you look at

void SetTeacher(bool on);

// Layouts Ctrl+Alt+N cycles through, to find one that is comfortable.
struct Layout { const wchar_t* name; bool compact; bool gapAlways; bool gazeZoom; };
const Layout kLayouts[] = {
    { L"Spread out around your monitor. A window you look at comes a little closer.", false, false, true },
    { L"Spread out, with your monitor always clear to see.", false, true, true },
    { L"Spread out, and nothing zooms when you look at it.", false, false, false },
    { L"Compact, straight ahead: small windows over your monitor. Look at one to zoom it.", true, false, true },
    { L"Compact around your monitor, which stays clear. Look at one to zoom it.", true, true, true },
};
constexpr int kLayoutCount = static_cast<int>(sizeof(kLayouts) / sizeof(kLayouts[0]));
constexpr ULONGLONG kLayoutPauseMs = 3000;
void SyncAllControls();

void NextLayout()
{
    int current = -1;
    for (int i = 0; i < kLayoutCount; i++) {
        const Layout& l = kLayouts[i];
        if (l.compact == g.settings.compact && l.gapAlways == g.settings.gapAlways && l.gazeZoom == g.settings.gazeZoom) current = i;
    }
    const int next = (current + 1) % kLayoutCount;
    const Layout& l = kLayouts[next];
    const bool compactChanged = l.compact != g.settings.compact;
    g.settings.compact = l.compact;
    g.settings.gapAlways = l.gapAlways;
    g.settings.gazeZoom = l.gazeZoom;
    if (compactChanged || l.compact) ArrangeAll(); // spread-out layouts keep where you put your windows
    g.layoutIndex = next;
    g.layoutCardUntil = GetTickCount64() + kLayoutPauseMs;
    g.dirty = true;
    SyncAllControls();
    Message(Format(L"Layout %d of %d: %s", next + 1, kLayoutCount, l.name));
}

void ApplyHotkey(int id)
{
    Panel* target = g.gazed;
    switch (id) {
    case HK_RECENTER: {
        // Recentering turns the room; your real monitor didn't move, so turn the gap back.
        float yaw, pitch;
        DirectionToYawPitch(XMLoadFloat3(&g.forward), &yaw, &pitch);
        RokidTracking_Recenter();
    g.poseFilter.Reset(); // jump to the new straight ahead, don't glide there
        g.previewYaw = g.previewPitch = 0;
        g.settings.gapYawDeg = WrapDeg(g.settings.gapYawDeg - yaw);
        g.settings.cameraYawDeg = WrapDeg(g.settings.cameraYawDeg - yaw); // the camera didn't move either
        g.dirty = true;
        SyncGapControls();
        Message(L"Recentered.");
        Tutorial(TE_RECENTER);
        return;
    }
    case HK_TUTORIAL:
        if (g.tutorialStep < 0) {
            SetTutorialStep(0);
            Message(L"Tutorial started: the steps show in the glasses, over your monitor.");
        } else if (g.tutorialStep == kTutorialSteps - 1) {
            SetTutorialStep(-1);
            Message(L"Tutorial closed.");
        } else {
            SetTutorialStep(g.tutorialStep + 1);
        }
        return;
    case HK_TEACHER:
        if (!g.teacher) {
            SetTeacher(true);
            if (!g.settings.haveCamera) g.placingCamera = true;
            Message(g.placingCamera ? ExpandKeys(L"Teacher mode: look at your camera's lens and press Ctrl+Alt+{.} to mark it.")
                                    : ExpandKeys(L"Teacher mode on: the ring is your camera. Ctrl+Alt+{.} again to leave."));
        } else if (g.placingCamera) {
            DirectionToYawPitch(XMLoadFloat3(&g.forward), &g.settings.cameraYawDeg, &g.settings.cameraPitchDeg);
            g.settings.haveCamera = true;
            g.placingCamera = false;
            g.dirty = true;
            OnGapChanged();
            Message(L"Camera marked. Look into the ring to look your students in the eye.");
            Tutorial(TE_CAMERA);
        } else {
            SetTeacher(false);
            Message(L"Teacher mode off.");
        }
        SyncGapControls();
        return;
    case HK_LAYOUT:
        NextLayout();
        return;
    case HK_COMPACT:
        g.settings.compact = !g.settings.compact;
        ArrangeAll();
        if (!g.settings.compact) Tutorial(TE_COMPACT_OFF);
        Message(g.settings.compact ? L"Compact: look at a window for a moment and it grows to its normal size."
                                   : L"Normal sizes, arranged around the monitor gap.");
        g.dirty = true;
        SyncGapControls();
        SyncSelectedControls();
        return;
    case HK_CAMERA_PLACE:        if (!g.teacher) SetTeacher(true);
        g.placingCamera = true;
        Message(ExpandKeys(L"Look at your camera's lens and press Ctrl+Alt+{.} to mark it."));
        SyncGapControls();
        return;
    case HK_INPUT:
        if (target) {
            SetInputView(true);
            FocusForInput(target);
            Message(L"Input View: \"" + target->title + L"\" is in front on your monitor. "
                    L"Look at another window and press Ctrl+Alt+I to switch, or at the monitor to leave.");
            Tutorial(TE_INPUT_ON);
        } else if (g.inputView) {
            SetInputView(false);
            Message(L"Left Input View.");
            Tutorial(TE_INPUT_OFF);
        } else {
            SetInputView(true);
            Message(L"Input View: the gap over your monitor is clear. Ctrl+Alt+I again to leave.");
        }
        return;
    case HK_GAP_SETUP:
        SetGapSetup(!g.gapSetup);
        if (!g.gapSetup) Message(L"Gap setup done.");
        return;
    case HK_GAP_TOP_LEFT:
        DirectionToYawPitch(XMLoadFloat3(&g.forward), &g.topLeftYaw, &g.topLeftPitch);
        g.haveTopLeft = true;
        Message(L"Top-left corner set. Now put the + on the bottom-right corner and press Ctrl+Alt+].");
        return;
    case HK_GAP_BOTTOM_RIGHT: {
        if (!g.haveTopLeft) {
            Message(L"Set the top-left corner first (Ctrl+Alt+[).");
            return;
        }
        float yaw, pitch;
        DirectionToYawPitch(XMLoadFloat3(&g.forward), &yaw, &pitch);
        const float dy = WrapDeg(yaw - g.topLeftYaw);
        DeskSettings& s = g.settings;
        s.gapWidthDeg = std::clamp(std::fabs(dy), 5.0f, 140.0f);
        s.gapHeightDeg = std::clamp(std::fabs(g.topLeftPitch - pitch), 5.0f, 100.0f);
        s.gapYawDeg = std::clamp(WrapDeg(g.topLeftYaw + dy / 2), -120.0f, 120.0f);
        s.gapPitchDeg = std::clamp((g.topLeftPitch + pitch) / 2, -70.0f, 50.0f);
        g.dirty = true;
        g.gapFrameUntil = GetTickCount64() + 4000;
        SetGapSetup(false);
        OnGapChanged();
        Message(Format(L"Gap set: %.0f° x %.0f°. In 3D, also set Monitor at to your distance from the screen.", s.gapWidthDeg, s.gapHeightDeg));
        Tutorial(TE_GAP_SET);
        return;
    }
    case HK_HIDE:
        g.hidden = !g.hidden;
        Message(g.hidden ? L"Windows hidden (Ctrl+Alt+H to show)." : L"Windows shown.");
        if (!g.hidden) Tutorial(TE_SHOW);
        return;
    case HK_MOVE:
        if (g.carried) {
            g.carried = nullptr;
            g.dirty = true;
            Message(L"Dropped.");
            Tutorial(TE_DROPPED);
        } else if (target) {
            g.carried = target;
            g.selected = target;
            Message(L"Moving \"" + target->title + L"\": turn your head, Ctrl+Alt+M to drop.");
        }
        SyncSelectedControls();
        return;
    default:
        break;
    }
    if (!target) {
        Message(L"Look at a window first.");
        return;
    }
    g.selected = target;
    switch (id) {
    case HK_FOCUS: {
        if (!target->hwnd) break;
        if (IsIconic(target->hwnd)) ShowWindow(target->hwnd, SW_RESTORE);
        SetForegroundWindow(target->hwnd);
        RECT bounds;
        if (SUCCEEDED(DwmGetWindowAttribute(target->hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof(bounds)))) {
            POINT point{ bounds.left + static_cast<LONG>(g.gazeU * (bounds.right - bounds.left)),
                         bounds.top + static_cast<LONG>(g.gazeV * (bounds.bottom - bounds.top)) };
            RECT glasses{};
            const bool onGlasses = FindGlassesRect(glasses) && PtInRect(&glasses, point);
            if (MonitorFromPoint(point, MONITOR_DEFAULTTONULL) && !onGlasses) {
                SetCursorPos(point.x, point.y);
                Message(L"Focused \"" + target->title + L"\"; the mouse is on the spot you looked at.");
            } else {
                Message(L"Focused \"" + target->title + L"\". Its real window is off-screen or on the glasses, so the mouse stayed put.");
            }
        }
        break;
    }
    case HK_ZOOM:
        target->zoomed = !target->zoomed;
        if (!target->zoomed) Tutorial(TE_ZOOM_OFF);
        break;
    case HK_NEARER:
        target->distanceM = std::max(kMinDistanceM, target->distanceM / 1.15f);
        Tutorial(TE_DEPTH);
        break;
    case HK_FARTHER:
        target->distanceM = std::min(kMaxDistanceM, target->distanceM * 1.15f);
        Tutorial(TE_DEPTH);
        break;
    case HK_BIGGER:
        target->scale = std::min(4.0f, target->scale * 1.1f);
        Tutorial(TE_SIZE);
        break;
    case HK_SMALLER:
        target->scale = std::max(0.1f, target->scale / 1.1f);
        Tutorial(TE_SIZE);
        break;
    }
    g.dirty = true;
    SyncSelectedControls();
}

// Ctrl+Alt+scroll wheel: push the window you look at farther (wheel away from
// you) or bring it nearer. Without Ctrl+Alt the wheel scrolls your apps as usual.
HHOOK g_mouseHook = nullptr;

LRESULT CALLBACK MouseHook(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION && wParam == WM_MOUSEWHEEL && (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_MENU) & 0x8000)) {
        Panel* target = g.carried ? g.carried : g.gazed;
        if (target) {
            const auto* info = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
            const float notches = static_cast<short>(HIWORD(info->mouseData)) / static_cast<float>(WHEEL_DELTA);
            target->distanceM = std::clamp(target->distanceM * std::pow(1.08f, notches), kMinDistanceM, kMaxDistanceM);
            g.selected = target;
            g.dirty = true;
            Message(Format(L"\"%s\" at %.1f m.", target->title.substr(0, 40).c_str(), target->distanceM));
            Tutorial(TE_DEPTH);
            return 1; // the wheel was ours
        }
    }
    return CallNextHookEx(g_mouseHook, code, wParam, lParam);
}

void RegisterHotkeys()
{
    g_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, MouseHook, GetModuleHandleW(nullptr), 0);
    std::wstring failed, moved;
    for (auto& hk : kHotkeys) {
        // These are only taken while they are needed.
        if (hk.id == HK_GAP_TOP_LEFT || hk.id == HK_GAP_BOTTOM_RIGHT || hk.id == HK_CAMERA_PLACE) continue;
        if (RegisterHotKey(g.control, hk.id, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, hk.vk)) continue;
        // Taken by another app: use the fallback key, if there is one.
        if (hk.altVk && RegisterHotKey(g.control, hk.id, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, hk.altVk)) {
            moved += Format(L"%sCtrl+Alt+%s is taken, so it is Ctrl+Alt+%s", moved.empty() ? L"" : L"; ", hk.keyName, hk.altName);
            hk.vk = hk.altVk;
            hk.keyName = hk.altName;
            continue;
        }
        failed += failed.empty() ? L"" : L", ";
        failed += hk.keyName;
    }
    if (!failed.empty()) g.hotkeyProblems = L"Taken by another app: Ctrl+Alt+" + failed;
    if (!moved.empty()) g.hotkeyProblems += (g.hotkeyProblems.empty() ? L"" : L". ") + moved + L".";
}

void SetTeacher(bool on)
{
    g.teacher = on;
    if (!on) g.placingCamera = false;
    if (on) RegisterHotKey(g.control, HK_CAMERA_PLACE, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_OEM_COMMA);
    else UnregisterHotKey(g.control, HK_CAMERA_PLACE);
}

// Unticks every window and puts every setting back to its default.
void ResetEverything()
{
    if (g.gapSetup) SetGapSetup(false);
    if (g.teacher) SetTeacher(false);
    g.inputView = false;
    g.hidden = false;
    g.tutorialStep = -1;
    g.carried = g.selected = g.gazed = g.sliding = g.dwellPanel = g.gazeZoomPanel = nullptr;
    while (!g.panels.empty()) RemovePanel(g.panels.front().get());
    g.settings = DeskSettings{}; // also forgets the camera and the gap
    g.uncapturable.clear();
    // Start over from where you look now: it becomes straight ahead.
    RokidTracking_Recenter();
    g.poseFilter.Reset(); // jump to the new straight ahead, don't glide there
    g.previewYaw = g.previewPitch = 0;
    g.layoutCardUntil = 0;
    g.dirty = true;
    SyncAllControls();
    FillList();
    SyncSelectedControls();
    Message(L"Everything was reset: no windows ticked, all settings at their defaults.");
}

LRESULT CALLBACK ControlProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        const int code = HIWORD(wParam);
        switch (id) {
        case CTL_SHOW:
            if (g.output && !g.outputIsPreview) CloseOutput(); else OpenOutput(false);
            break;
        case CTL_PREVIEW:
            if (g.output && g.outputIsPreview) CloseOutput(); else OpenOutput(true);
            break;
        case CTL_RECENTER: ApplyHotkey(HK_RECENTER); break;
        case CTL_ARRANGE: ArrangeAll(); SyncSelectedControls(); Message(L"Arranged around the monitor gap, nearest straight ahead first."); break;
        case CTL_REFRESH: MatchSavedPanels(); FillList(); break;
        case CTL_REMOVE:
            if (g.selected) { RemovePanel(g.selected); FillList(); SyncSelectedControls(); }
            break;
        case CTL_FOCAL: case CTL_IPD: case CTL_PREDICTION: case CTL_DEFAULT_DISTANCE: case CTL_CROSS_DISTANCE: case CTL_DWELL: case CTL_RELEASE: case CTL_EURO_CUTOFF: case CTL_EURO_BETA:
            if (code == EN_CHANGE) ReadSettingsFromControls(id);
            break;
        case CTL_MODE:
            if (code == CBN_SELCHANGE) ReadSettingsFromControls(id);
            break;
        case CTL_OUTLINE:
        case CTL_MIPMAPS:
        case CTL_POSE_FILTER:
            ReadSettingsFromControls(id);
            break;
        case CTL_INPUT:
            SetInputView(!g.inputView);
            Message(g.inputView ? L"Input View: the gap over your monitor is clear." : L"Left Input View.");
            break;
        case CTL_GAP_SETUP:
            ApplyHotkey(HK_GAP_SETUP);
            break;
        case CTL_GAP_ALWAYS:
            g.settings.gapAlways = Button_GetCheck(g.gapAlwaysCheck) == BST_CHECKED;
            g.dirty = true;
            if (g.settings.compact) CompactAll();
            break;
        case CTL_COMPACT: ApplyHotkey(HK_COMPACT); break;
        case CTL_RESET:
            if (MessageBoxW(g.control,
                            L"Reset everything?\n\nAll windows are unticked (they stay open on your PC), and every setting goes back to "
                            L"its default: the monitor gap, the camera, compact mode, display settings and the tutorial.\n\nThis can't be undone.",
                            L"DepthTether Desk", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) {
                ResetEverything();
            }
            break;
        case CTL_TUTORIAL: ApplyHotkey(HK_TUTORIAL); break;
        case CTL_GAZE_ZOOM:
            g.settings.gazeZoom = Button_GetCheck(g.gazeZoomCheck) == BST_CHECKED;
            g.dirty = true;
            break;
        case CTL_TEACHER: ApplyHotkey(HK_TEACHER); break;
        case CTL_PLACE_CAMERA: ApplyHotkey(HK_CAMERA_PLACE); break;
        case CTL_CAMERA_ONLY:
            g.settings.cameraGapOnly = Button_GetCheck(g.cameraOnlyCheck) == BST_CHECKED;
            g.dirty = true;
            break;
        }
        return 0;
    }
    case WM_NOTIFY: {
        auto* header = reinterpret_cast<NMHDR*>(lParam);
        if (header->idFrom == CTL_LIST && header->code == LVN_ITEMCHANGED && !g.updatingUi) {
            auto* change = reinterpret_cast<NMLISTVIEW*>(lParam);
            if (change->iItem < 0 || change->iItem >= static_cast<int>(g.rows.size())) return 0;
            Row& row = g.rows[change->iItem];
            // Checkbox ticked or cleared.
            if ((change->uChanged & LVIF_STATE) && ((change->uNewState ^ change->uOldState) & LVIS_STATEIMAGEMASK)) {
                const bool checked = ListView_GetCheckState(g.list, change->iItem) != FALSE;
                if (checked && !row.panel && row.hwnd && BlocksCapture(row.hwnd)) {
                    g.updatingUi = true;
                    ListView_SetCheckState(g.list, change->iItem, FALSE);
                    g.updatingUi = false;
                    Message(L"That window blocks capture, so it stays on your monitor. Look at it there in Input View (Ctrl+Alt+I).");
                } else if (checked && !row.panel && row.hwnd) {
                    row.panel = AddPanel(row.hwnd);
                    Tutorial(TE_ADDED);
                    g.selected = row.panel;
                    SyncSelectedControls();
                } else if (!checked && row.panel) {
                    RemovePanel(row.panel);
                    row.panel = nullptr;
                    SyncSelectedControls();
                }
            }
            // Row selected.
            if ((change->uChanged & LVIF_STATE) && (change->uNewState & LVIS_SELECTED) && !(change->uOldState & LVIS_SELECTED)) {
                g.selected = row.panel;
                SyncSelectedControls();
            }
        }
        return 0;
    }
    case WM_HSCROLL: {
        if (g.updatingUi) return 0;
        HWND bar = reinterpret_cast<HWND>(lParam);
        const int pos = static_cast<int>(SendMessageW(bar, TBM_GETPOS, 0, 0));
        if (bar == g.cameraSizeBar) {
            g.settings.cameraGapDeg = static_cast<float>(pos);
            g.dirty = true;
            SyncGapControls();
            if (LOWORD(wParam) == TB_ENDTRACK) OnGapChanged();
            return 0;
        }
        if (bar == g.gapYawBar || bar == g.gapPitchBar || bar == g.gapWidthBar || bar == g.gapHeightBar || bar == g.gapDistanceBar) {
            DeskSettings& s = g.settings;
            if (bar == g.gapYawBar) s.gapYawDeg = static_cast<float>(pos);
            else if (bar == g.gapPitchBar) s.gapPitchDeg = static_cast<float>(pos);
            else if (bar == g.gapWidthBar) s.gapWidthDeg = static_cast<float>(pos);
            else if (bar == g.gapHeightBar) s.gapHeightDeg = static_cast<float>(pos);
            else s.gapDistanceM = pos / 10.0f;
            g.gapFrameUntil = GetTickCount64() + 3000; // show the frame in the glasses while you adjust
            g.dirty = true;
            SyncGapControls();
            if (LOWORD(wParam) == TB_ENDTRACK) OnGapChanged(); // when you let go, not while dragging
            return 0;
        }
        if (!g.selected) return 0;
        Panel& p = *g.selected;
        if (bar == g.yawBar) p.yawDeg = static_cast<float>(pos);
        else if (bar == g.pitchBar) p.pitchDeg = static_cast<float>(pos);
        else if (bar == g.distanceBar) p.distanceM = pos / 10.0f;
        else if (bar == g.sizeBar) p.scale = pos / 100.0f;
        g.dirty = true;
        SyncSelectedControls();
        return 0;
    }
    case WM_HOTKEY:
        ApplyHotkey(static_cast<int>(wParam));
        return 0;
    case WM_APP_START_CAPTURES:
        StartPendingCaptures();
        return 0;
    case WM_CTLCOLORSTATIC:
        SetBkMode(reinterpret_cast<HDC>(wParam), TRANSPARENT);
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
    case WM_CLOSE:
        g.running = false;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ---------------------------------------------------------------------------
// Frame

XMMATRIX PanelWorld(const Panel& p, float extraM, float pushM)
{
    const float yaw = XMConvertToRadians(p.yawDeg), pitch = XMConvertToRadians(p.pitchDeg);
    const float d = p.effectiveDistanceM + pushM;
    const XMVECTOR centre = XMVectorSet(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch), 0) * d;
    return XMMatrixScaling(p.widthM + extraM, p.heightM + extraM, 1.0f) * XMMatrixRotationX(-pitch) * XMMatrixRotationY(yaw) *
           XMMatrixTranslationFromVector(centre);
}

std::wstring ResolveMode(int width, int height)
{
    if (g.settings.mode != L"auto") return g.settings.mode;
    return width >= 3 * height ? L"full" : L"mono";
}

// Builds the eye views for a target of this size (and head pose).
std::vector<EyeView> MakeEyes(int width, int height, FXMVECTOR forward, FXMVECTOR up)
{
    const std::wstring mode = ResolveMode(width, height);
    std::vector<EyeView> eyes;
    const bool stereo = mode == L"full" || mode == L"half";
    const int count = stereo ? 2 : 1;
    const float eyeW = stereo ? width / 2.0f : static_cast<float>(width);
    const float eyeH = static_cast<float>(height);
    // focal_px is for a 1080 px tall eye; scale it to this target.
    const float focal = g.settings.focalPx * eyeH / 1080.0f;
    const float fovY = 2.0f * std::atan(eyeH / 2.0f / focal);
    const float aspect = mode == L"half" ? width / eyeH : eyeW / eyeH; // half SBS is stretched back by the glasses
    const XMMATRIX projection = XMMatrixPerspectiveFovLH(fovY, aspect, 0.05f, 100.0f);
    const XMVECTOR right = XMVector3Normalize(XMVector3Cross(up, forward));
    for (int i = 0; i < count; i++) {
        const float offset = stereo ? (i == 0 ? -0.5f : 0.5f) * g.settings.ipdMm / 1000.0f : 0.0f;
        const XMVECTOR eye = right * offset;
        const XMMATRIX view = XMMatrixLookToLH(eye, forward, up);
        EyeView ev{};
        ev.viewport = { i * eyeW, 0, eyeW, eyeH, 0, 1 };
        XMStoreFloat4x4(&ev.viewProjection, view * projection);
        eyes.push_back(ev);
    }
    return eyes;
}

// The rectangle you look through to your monitor: black is see-through on the glasses.
void AddGap(std::vector<DrawQuad>& quads)
{
    const bool frame = g.gapSetup || GetTickCount64() < g.gapFrameUntil;
    if (!frame && !MonitorGapClear()) return;
    if (frame) {
        DrawQuad q;
        XMStoreFloat4x4(&q.world, GapWorld(1.0f));
        q.color = XMFLOAT4(0.3f, 1.0f, 0.5f, 0.8f);
        quads.push_back(q);
    }
    DrawQuad q;
    XMStoreFloat4x4(&q.world, GapWorld(0.0f));
    q.color = XMFLOAT4(0, 0, 0, 1);
    quads.push_back(q);
}

// The panel on its way to (or resting over) its window on your monitor.
void AddSlide(std::vector<DrawQuad>& quads)
{
    Panel* p = g.sliding;
    if (!p || !p->capture || !p->capture->hasFrame()) return;
    const float t = (GetTickCount64() - g.slideStart) / 1000.0f;
    float a = std::min(1.0f, t / kSlideSeconds);
    a = a * a * (3 - 2 * a);
    const float d0 = p->effectiveDistanceM, d1 = g.settings.gapDistanceM;
    const float d = d0 + (d1 - d0) * a;
    const float w0 = AngleForSize(p->widthM, d0), h0 = AngleForSize(p->heightM, d0);
    const float yaw = p->yawDeg + WrapDeg(g.slideYaw - p->yawDeg) * a;
    const float pitch = p->pitchDeg + (g.slidePitch - p->pitchDeg) * a;
    const float w = w0 + (g.slideWidthDeg - w0) * a, h = h0 + (g.slideHeightDeg - h0) * a;
    DrawQuad q;
    XMStoreFloat4x4(&q.world, FacingWorld(yaw, pitch, d, SizeForAngle(w, d), SizeForAngle(h, d)));
    q.texture = p->capture->srv();
    q.color = XMFLOAT4(1, 1, 1, 1);
    quads.push_back(q);
}

// Rows: your right, up and forward. Local x, y, z of a quad map onto them.
XMMATRIX HeadBasis(FXMVECTOR forward, FXMVECTOR up)
{
    const XMVECTOR f = XMVector3Normalize(forward);
    const XMVECTOR r = XMVector3Normalize(XMVector3Cross(up, f));
    const XMVECTOR u = XMVector3Cross(f, r);
    return XMMATRIX(XMVectorSetW(r, 0), XMVectorSetW(u, 0), XMVectorSetW(f, 0), XMVectorSet(0, 0, 0, 1));
}

// A quad fixed to your view: centre (x, y) in metres at distance d, turned by angle.
XMMATRIX HeadQuad(FXMVECTOR forward, FXMVECTOR up, float d, float x, float y, float w, float h, float angle = 0)
{
    return XMMatrixScaling(w, h, 1) * XMMatrixRotationZ(angle) * XMMatrixTranslation(x, y, 0) * HeadBasis(forward, up) *
           XMMatrixTranslationFromVector(XMVector3Normalize(forward) * d);
}

float PixelsToDeg(float px) { return XMConvertToDegrees(2.0f * std::atan(px / 2.0f / g.settings.focalPx)); }

XMVECTOR DirectionOf(float yawDeg, float pitchDeg)
{
    const float yaw = XMConvertToRadians(yawDeg), pitch = XMConvertToRadians(pitchDeg);
    return XMVectorSet(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch), 0);
}

// Teacher mode: a pulsing ring around your camera, clear inside so you see the
// lens, "look here" above it, and an arrow at the edge of your view when the
// camera is outside it.
void AddCamera(std::vector<DrawQuad>& quads, FXMVECTOR forward, FXMVECTOR up)
{
    if (!CameraShown()) return;
    const DeskSettings& s = g.settings;
    const float d = s.gapDistanceM;
    const float pulse = 0.65f + 0.3f * std::sin(GetTickCount64() / 1000.0f * 3.0f);
    DrawQuad ring;
    XMStoreFloat4x4(&ring.world, FacingWorld(s.cameraYawDeg, s.cameraPitchDeg, d, SizeForAngle(s.cameraGapDeg + 1.4f, d),
                                             SizeForAngle(s.cameraGapDeg + 1.4f, d)));
    ring.color = XMFLOAT4(0.3f, 0.8f, 1.0f, pulse);
    quads.push_back(ring);
    DrawQuad hole;
    XMStoreFloat4x4(&hole.world, FacingWorld(s.cameraYawDeg, s.cameraPitchDeg, d, SizeForAngle(s.cameraGapDeg, d), SizeForAngle(s.cameraGapDeg, d)));
    hole.color = XMFLOAT4(0, 0, 0, 1);
    quads.push_back(hole);
    if (g.cameraLabel.Set(g.renderer.device(), g.renderer.context(), L"look here", L"", 256, 52, 34, RGB(110, 205, 255))) {
        const float w = PixelsToDeg(256), h = PixelsToDeg(52);
        DrawQuad label;
        XMStoreFloat4x4(&label.world, FacingWorld(s.cameraYawDeg, s.cameraPitchDeg + s.cameraGapDeg / 2 + 1.0f + h / 2, d,
                                                  SizeForAngle(w, d), SizeForAngle(h, d)));
        label.texture = g.cameraLabel.srv();
        label.color = XMFLOAT4(1, 1, 1, 1);
        quads.push_back(label);
    }
    // Arrow towards the camera when it is out of view.
    const XMMATRIX basis = HeadBasis(forward, up);
    const XMVECTOR cam = DirectionOf(s.cameraYawDeg, s.cameraPitchDeg);
    const float x = XMVectorGetX(XMVector3Dot(cam, basis.r[0])), y = XMVectorGetX(XMVector3Dot(cam, basis.r[1]));
    const float z = XMVectorGetX(XMVector3Dot(cam, basis.r[2]));
    if (XMConvertToDegrees(std::acos(std::clamp(z, -1.0f, 1.0f))) < 14.0f) return;
    const float theta = std::atan2(y, x), dd = 2.0f;
    const float radius = dd * std::tan(XMConvertToRadians(11.0f)), thick = dd * std::tan(XMConvertToRadians(0.3f));
    const float tipX = std::cos(theta) * radius, tipY = std::sin(theta) * radius;
    auto bar = [&](float angle, float lengthDeg) {
        const float len = dd * std::tan(XMConvertToRadians(lengthDeg));
        DrawQuad q;
        XMStoreFloat4x4(&q.world, HeadQuad(forward, up, dd, tipX + std::cos(angle) * len / 2, tipY + std::sin(angle) * len / 2, len, thick, angle));
        q.color = XMFLOAT4(0.3f, 0.8f, 1.0f, 0.95f);
        quads.push_back(q);
    };
    bar(theta + XM_PI, 3.0f);          // shaft, behind the tip
    bar(theta + XM_PI * 0.82f, 1.4f);  // the two sides of the head
    bar(theta - XM_PI * 0.82f, 1.4f);
}

// The tutorial step, or the camera prompt: in the top of the monitor gap, or
// at the bottom of your view when the gap is out of sight.
void AddCard(std::vector<DrawQuad>& quads, FXMVECTOR forward, FXMVECTOR up)
{
    std::wstring title, body;
    // In 2D both eyes see one picture, shown far away by the glasses' optics, so
    // the + can't sit at the depth of a near object: it looks double.
    const bool flat = ResolveMode(g.renderer.width(), g.renderer.height()) == L"mono";
    const wchar_t* aim = flat ? L" In 2D mode the + looks double on near things: close one eye to aim." : L"";
    if (g.placingCamera) {
        title = L"Mark your camera";
        body = ExpandKeys(L"Turn your head so the + is on your camera's lens, then press Ctrl+Alt+{.}.") + aim;
    } else if (g.gapSetup) {
        title = L"Fit the clear area to your monitor";
        body = g.haveTopLeft ? L"Now put the + on the monitor's bottom-right corner and press Ctrl+Alt+]."
                             : L"Put the + on your monitor's top-left corner and press Ctrl+Alt+[. Ctrl+Alt+Home cancels.";
        body += aim;
    } else if (GetTickCount64() < g.layoutCardUntil) {
        title = Format(L"Layout %d of %d", g.layoutIndex + 1, kLayoutCount);
        body = ExpandKeys(std::wstring(kLayouts[g.layoutIndex].name) +
                          L" Ctrl+Alt+N for the next. Stay on this one and looking zooms again in 3 seconds.");
        body = body.replace(body.find(L"Ctrl+Alt+N"), 10, std::wstring(L"Ctrl+Alt+") + KeyName(HK_LAYOUT));
    } else if (g.tutorialStep >= 0) {
        const TutorialStep& step = kTutorial[g.tutorialStep];
        title = (GetTickCount64() < g.tutorialDoneUntil ? L"Done!   " : L"") + std::wstring(step.title);
        body = ExpandKeys(step.body);
    } else {
        return;
    }
    constexpr int kW = 1024, kH = 196;
    if (!g.card.Set(g.renderer.device(), g.renderer.context(), title, body, kW, kH, 30)) return;
    const DeskSettings& s = g.settings;
    const float w = PixelsToDeg(kW), h = PixelsToDeg(kH);
    const float pitch = s.gapPitchDeg + s.gapHeightDeg / 2 - 1.0f - h / 2;
    DrawQuad q;
    q.texture = g.card.srv();
    q.color = XMFLOAT4(1, 1, 1, 1);
    const float away = XMConvertToDegrees(std::acos(std::clamp(XMVectorGetX(XMVector3Dot(XMVector3Normalize(forward), DirectionOf(s.gapYawDeg, pitch))), -1.0f, 1.0f)));
    if (away < 24.0f) {
        const float d = s.gapDistanceM;
        XMStoreFloat4x4(&q.world, FacingWorld(s.gapYawDeg, pitch, d, SizeForAngle(w, d), SizeForAngle(h, d)));
    } else {
        const float dd = 2.0f;
        XMStoreFloat4x4(&q.world, HeadQuad(forward, up, dd, 0, -dd * std::tan(XMConvertToRadians(8.0f)), SizeForAngle(w, dd), SizeForAngle(h, dd)));
    }
    quads.push_back(q);
}

// Gap setup: a + fixed in the middle of your view, to aim at the monitor's corners.
void AddCrosshair(std::vector<DrawQuad>& quads, FXMVECTOR forward, FXMVECTOR up)
{
    if (!g.gapSetup && !g.placingCamera) return;
    const XMVECTOR f = XMVector3Normalize(forward);
    const XMMATRIX basis = HeadBasis(forward, up);
    const float d = g.settings.crossDistanceM;
    for (int i = 0; i < 2; i++) {
        DrawQuad q;
        const float len = SizeForAngle(1.6f, d), thick = SizeForAngle(0.15f, d);
        XMStoreFloat4x4(&q.world, XMMatrixScaling(i ? thick : len, i ? len : thick, 1) * basis * XMMatrixTranslationFromVector(f * d));
        q.color = XMFLOAT4(0.3f, 1.0f, 0.5f, 1);
        quads.push_back(q);
    }
}

std::vector<DrawQuad> MakeQuads(FXMVECTOR forward, FXMVECTOR up)
{
    std::vector<DrawQuad> quads;
    std::vector<Panel*> order;
    for (auto& p : g.panels) {
        if (!g.hidden && p->capture && p.get() != g.sliding) order.push_back(p.get());
    }
    // Far to near, so nearer windows cover farther ones.
    std::sort(order.begin(), order.end(), [](Panel* a, Panel* b) { return a->effectiveDistanceM > b->effectiveDistanceM; });
    for (Panel* p : order) {
        const bool outline = (p == g.gazed && g.settings.gazeOutline) || p == g.carried;
        if (outline) {
            DrawQuad q;
            const float border = 0.012f * p->effectiveDistanceM; // ~0.7 degrees
            XMStoreFloat4x4(&q.world, PanelWorld(*p, border, 0.005f));
            q.color = p == g.carried ? XMFLOAT4(1.0f, 0.75f, 0.2f, 0.9f) : XMFLOAT4(0.35f, 0.75f, 1.0f, 0.55f);
            quads.push_back(q);
        }
        DrawQuad q;
        XMStoreFloat4x4(&q.world, XMLoadFloat4x4(&p->world));
        if (p->capture->hasFrame()) {
            q.texture = p->capture->srv();
            const float b = p->minimized ? 0.4f : 1.0f; // minimized: last picture, dimmed
            q.color = XMFLOAT4(b, b, b, 1);
        } else {
            q.color = XMFLOAT4(0.12f, 0.14f, 0.17f, 1); // no picture yet
        }
        quads.push_back(q);
    }
    AddGap(quads);
    AddCamera(quads, forward, up);
    if (!g.hidden) AddSlide(quads);
    AddCard(quads, forward, up);
    AddCrosshair(quads, forward, up);
    return quads;
}

// While one window is enlarged, the windows it would cover move out from under
// it, so you can still look at them. The window you are looking at never moves.
void PushAside(float dt)
{
    Panel* big = nullptr;
    for (auto& p : g.panels) {
        if (p->capture && p->zoom > 0.05f && (!big || p->zoom > big->zoom)) big = p.get();
    }
    struct Spot { Panel* p; float yaw, pitch, halfW, halfH; bool fixed; };
    std::vector<Spot> spots;
    for (auto& panel : g.panels) {
        Panel& p = *panel;
        const bool fixed = &p == g.gazed || &p == big; // what you look at never moves under your eyes
        spots.push_back({ &p, p.yawDeg + (fixed ? p.offsetYaw : 0), p.pitchDeg + (fixed ? p.offsetPitch : 0),
                          AngleForSize(p.widthM, p.effectiveDistanceM) / 2, AngleForSize(p.heightM, p.effectiveDistanceM) / 2, fixed });
    }
    // Moves `mover` straight away from `from` until the two are 1 degree apart.
    auto separate = [](Spot& mover, const Spot& from) {
        const float needYaw = mover.halfW + from.halfW + 1.0f, needPitch = mover.halfH + from.halfH + 1.0f;
        const float dy = WrapDeg(mover.yaw - from.yaw), dp = mover.pitch - from.pitch;
        if (std::fabs(dy) >= needYaw || std::fabs(dp) >= needPitch) return false;
        const float sy = std::fabs(dy) > 0.01f ? needYaw / std::fabs(dy) : 1e9f;
        const float sp = std::fabs(dp) > 0.01f ? needPitch / std::fabs(dp) : 1e9f;
        const float s = std::min(sy, sp);
        if (s > 1e8f) mover.pitch = from.pitch + needPitch;
        else {
            mover.yaw = from.yaw + dy * s;
            mover.pitch = from.pitch + dp * s;
        }
        return true;
    };
    if (big) {
        const Spot* bigSpot = nullptr;
        for (const Spot& s : spots) if (s.p == big) bigSpot = &s;
        for (Spot& s : spots) {
            if (!s.fixed && s.p->widthM > 0.0f) separate(s, *bigSpot);
        }
        // Then the pushed windows push their neighbours on, outward from the big one.
        auto outward = [&](const Spot& s) { return std::hypot(WrapDeg(s.yaw - bigSpot->yaw), s.pitch - bigSpot->pitch); };
        for (int pass = 0; pass < 8; pass++) {
            bool moved = false;
            for (size_t i = 0; i < spots.size(); i++) {
                for (size_t j = i + 1; j < spots.size(); j++) {
                    Spot& a = spots[i];
                    Spot& b = spots[j];
                    if ((a.fixed && b.fixed) || a.p->widthM <= 0.0f || b.p->widthM <= 0.0f) continue;
                    const bool moveB = a.fixed || (!b.fixed && outward(b) >= outward(a));
                    moved |= moveB ? separate(b, a) : separate(a, b);
                }
            }
            if (!moved) break;
        }
    }
    const float k = std::min(1.0f, dt * 10.0f);
    for (const Spot& s : spots) {
        Panel& p = *s.p;
        if (!s.fixed) {
            p.offsetYaw += (WrapDeg(s.yaw - p.yawDeg) - p.offsetYaw) * k;
            p.offsetPitch += (s.pitch - p.pitchDeg - p.offsetPitch) * k;
        }
        UpdatePanelGeometry(p, g.settings.focalPx);
    }
}
void UpdatePanels(float dt)
{
    for (auto& panel : g.panels) {
        Panel& p = *panel;
        if (p.capture) {
            if (p.capture->closed()) {
                Message(L"\"" + p.title + L"\" was closed; it comes back when you open it again.");
                StopCapture(p);
                FillList();
            } else {
                WindowCapture::SetMipmaps(g.settings.mipmaps);
                p.capture->Update(g.renderer.context());
                if (p.capture->hasFrame()) {
                    p.pixelW = p.capture->width();
                    p.pixelH = p.capture->height();
                }
                p.minimized = IsIconic(p.hwnd) != FALSE;
            }
        }
        // Ctrl+Alt+Z pulls it all the way; a look alone, part of the way.
        // In compact mode a look brings the window all the way back to its normal size.
        const float target = p.zoomed ? 1.0f : p.gazeZoomed ? (g.settings.compact ? 1.0f : kGazeZoomAmount) : 0.0f;
        p.zoom += (target - p.zoom) * std::min(1.0f, dt * 8.0f);
        UpdatePanelGeometry(p, g.settings.focalPx);
    }
    PushAside(dt);
}

void ReadPose()
{
    float f[3], u[3];
    g.havePose = !g.fixedPose && RokidTracking_IsRunning() && RokidTracking_GetHeadPose(g.settings.predictionMs / 1000.0f, f, u);
    if (g.havePose) {
        g.forward = { f[0], f[1], f[2] };
        g.up = { u[0], u[1], u[2] };
        LARGE_INTEGER t, freq;
        QueryPerformanceCounter(&t);
        QueryPerformanceFrequency(&freq);
        const float dt = g.lastPoseTime.QuadPart ? static_cast<float>(t.QuadPart - g.lastPoseTime.QuadPart) / freq.QuadPart : 0.0f;
        g.lastPoseTime = t;
        if (g.settings.poseFilter) {
            g.poseFilter.minCutoffHz = g.settings.euroMinCutoffHz;
            g.poseFilter.beta = g.settings.euroBeta;
            g.poseFilter.Filter(g.forward, g.up, dt); // after prediction, as drawn
        } else {
            g.poseFilter.Reset();
        }
    } else {
        g.poseFilter.Reset();
        g.lastPoseTime.QuadPart = 0;
        // No glasses: the preview looks where the arrow keys point.
        const float yaw = XMConvertToRadians(g.previewYaw), pitch = XMConvertToRadians(g.previewPitch);
        g.forward = { std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch) };
        XMStoreFloat3(&g.up, XMVector3Normalize(XMVector3Cross(XMLoadFloat3(&g.forward),
                                                                XMVector3Cross(XMVectorSet(0, 1, 0, 0), XMLoadFloat3(&g.forward)))));
    }
}

void UpdateGaze(FXMVECTOR forward, ULONGLONG now);

// ---------------------------------------------------------------------------
// --measure-jitter SECONDS OUT.txt: with the glasses resting still, how much the
// pose moves from frame to frame, unfiltered and through the One Euro filter;
// then, with no hardware, how much the filter lags on synthetic head turns.

int MeasureJitter(const std::vector<std::wstring>& args)
{
    float seconds = 10;
    std::wstring out;
    for (size_t i = 0; i < args.size(); i++) {
        if (args[i] == L"--measure-jitter" && i + 1 < args.size()) seconds = static_cast<float>(_wtof(args[++i].c_str()));
        if (args[i] == L"--euro" && i + 1 < args.size()) swscanf_s(args[i + 1].c_str(), L"%f,%f", &g.settings.euroMinCutoffHz, &g.settings.euroBeta);
    }
    for (size_t i = 0; i + 2 < args.size(); i++) if (args[i] == L"--measure-jitter") out = args[i + 2];
    std::wstring text = Format(L"One Euro: still %.2f Hz, speed %.3f per deg/s, prediction %.0f ms\n\n",
                               g.settings.euroMinCutoffHz, g.settings.euroBeta, g.settings.predictionMs);

    // 1. Resting still: frame-to-frame change at about 60 Hz.
    const ULONGLONG waitStart = GetTickCount64();
    float f[3], u[3];
    while (GetTickCount64() - waitStart < 6000 && !(RokidTracking_IsRunning() && RokidTracking_GetHeadPose(0, f, u))) Sleep(50);
    if (!RokidTracking_IsRunning()) {
        text += L"glasses: not found, so no jitter measurement\n";
    } else {
        Sleep(1500); // let the fusion settle
        struct Track { const wchar_t* name; float prediction; bool filter; OneEuroPose euro; XMFLOAT3 lastF{}; bool have = false;
                       double sumSq = 0; float peak = 0; int n = 0; };
        Track tracks[4] = { { L"raw, no prediction", 0, false }, { L"raw, with prediction (as drawn now)", 1, false },
                            { L"One Euro, no prediction", 0, true }, { L"One Euro, with prediction", 1, true } };
        for (Track& tr : tracks) { tr.euro.minCutoffHz = g.settings.euroMinCutoffHz; tr.euro.beta = g.settings.euroBeta; }
        LARGE_INTEGER freq, start, last, now;
        QueryPerformanceFrequency(&freq);
        QueryPerformanceCounter(&start);
        last = start;
        int samples = 0;
        timeBeginPeriod(1);
        do {
            Sleep(16);
            QueryPerformanceCounter(&now);
            const float dt = static_cast<float>(now.QuadPart - last.QuadPart) / freq.QuadPart;
            last = now;
            for (Track& tr : tracks) {
                if (!RokidTracking_GetHeadPose(tr.prediction * g.settings.predictionMs / 1000.0f, f, u)) continue;
                XMFLOAT3 fw{ f[0], f[1], f[2] }, upv{ u[0], u[1], u[2] };
                if (tr.filter) tr.euro.Filter(fw, upv, dt);
                if (tr.have) {
                    const float d = OneEuroPose::AngleDeg(XMLoadFloat3(&fw), XMLoadFloat3(&tr.lastF));
                    tr.sumSq += static_cast<double>(d) * d;
                    tr.peak = std::max(tr.peak, d);
                    tr.n++;
                }
                tr.lastF = fw;
                tr.have = true;
            }
            samples++;
        } while (static_cast<float>(now.QuadPart - start.QuadPart) / freq.QuadPart < seconds);
        timeEndPeriod(1);
        text += Format(L"Resting still, %d frames over %.0f s (frame-to-frame change of where you look):\n", samples, seconds);
        for (const Track& tr : tracks) {
            const double rms = tr.n ? std::sqrt(tr.sumSq / tr.n) : 0;
            text += Format(L"  %-38s RMS %.4f deg  peak %.4f deg  (%.2f / %.2f px at %.0f px/rad)\n", tr.name, rms, tr.peak,
                           rms * XM_PI / 180 * g.settings.focalPx, tr.peak * XM_PI / 180 * g.settings.focalPx, g.settings.focalPx);
        }
    }

    // 2. Synthetic head turns (no hardware): lag while turning, settling after stopping.
    text += L"\nSynthetic yaw turns at 60 Hz (filter only, no sensor noise):\n";
    for (float speed : { 30.0f, 90.0f, 180.0f }) {
        OneEuroPose euro;
        euro.minCutoffHz = g.settings.euroMinCutoffHz;
        euro.beta = g.settings.euroBeta;
        const float dt = 1.0f / 60.0f;
        float yaw = 0, lagMs = 0, settleMs = -1, overshoot = 0;
        for (int i = 0; i < 180; i++) { // 0.5 s still, 1 s turning, 1.5 s still
            const float t = i * dt;
            if (t >= 0.5f && t < 1.5f) yaw += speed * dt;
            XMFLOAT3 fw{ std::sin(XMConvertToRadians(yaw)), 0, std::cos(XMConvertToRadians(yaw)) }, upv{ 0, 1, 0 };
            const XMVECTOR raw = XMLoadFloat3(&fw);
            euro.Filter(fw, upv, dt);
            const XMVECTOR filtered = XMLoadFloat3(&fw);
            const float err = OneEuroPose::AngleDeg(raw, filtered);
            if (t >= 0.5f && t < 1.5f) lagMs = err / speed * 1000.0f; // keeps the last turning frame's value
            if (t >= 1.5f) {
                const float filteredYaw = XMConvertToDegrees(std::atan2(fw.x, fw.z));
                overshoot = std::max(overshoot, filteredYaw - yaw);
                if (settleMs < 0 && err < 0.05f) settleMs = (t - 1.5f) * 1000.0f;
            }
        }
        text += Format(L"  %3.0f deg/s: lags %.0f ms behind while turning; within 0.05 deg %.0f ms after stopping; overshoot %.3f deg\n",
                       speed, lagMs, settleMs, overshoot);
    }

    FILE* file = nullptr;
    if (!out.empty() && _wfopen_s(&file, out.c_str(), L"w, ccs=UTF-8") == 0 && file) {
        fputws(text.c_str(), file);
        fclose(file);
    }
    return 0;
}

void Frame()
{
    const ULONGLONG now = GetTickCount64();
    const float dt = g.lastFrame ? std::min(0.1f, (now - g.lastFrame) / 1000.0f) : 0.016f;
    g.lastFrame = now;

    UpdatePanels(dt);
    if (g.renderer.hasWindow()) g.renderer.WaitForFrame();
    ReadPose(); // as late as possible before drawing
    const XMVECTOR forward = XMLoadFloat3(&g.forward), up = XMLoadFloat3(&g.up);

    if (g.carried) {
        float yaw, pitch;
        DirectionToYawPitch(forward, &yaw, &pitch);
        g.carried->yawDeg = yaw;
        g.carried->pitchDeg = std::clamp(pitch, -60.0f, 60.0f);
        UpdatePanelGeometry(*g.carried, g.settings.focalPx);
        g.dirty = true;
    }
    UpdateGaze(forward, now);

    if (g.sliding && now - g.slideStart > static_cast<ULONGLONG>((kSlideSeconds + kSlideHoldSeconds) * 1000)) g.sliding = nullptr;

    g.renderer.Draw(MakeEyes(g.renderer.width(), g.renderer.height(), forward, up), MakeQuads(forward, up));
    g.renderer.Present();

    g.frameCount++;
    if (now - g.fpsStart >= 1000) {
        g.fps = g.frameCount * 1000.0f / static_cast<float>(now - g.fpsStart);
        g.frameCount = 0;
        g.fpsStart = now;
    }
}

// What you look at, and gaze zoom: a window you keep looking at for the dwell
// time zooms; it goes back only after you have looked away for the release time,
// so a glance across its edge doesn't make it flicker. The zoomed window is hit
// tested at its zoomed size (its drawn geometry), so all of it counts.
void UpdateGaze(FXMVECTOR forward, ULONGLONG now)
{
    float u = 0.5f, v = 0.5f;
    const int hit = HitTest(g.panels, forward, &u, &v);
    g.gazed = hit >= 0 ? g.panels[hit].get() : nullptr;
    if (LookingThrough(forward)) g.gazed = nullptr; // looking at your real monitor or camera
    if (g.gazed) { g.gazeU = u; g.gazeV = v; }
    const bool enabled = (g.settings.gazeZoom || g.settings.compact) && !g.carried && !g.sliding && now >= g.layoutCardUntil;
    Panel* looking = enabled ? g.gazed : nullptr;
    if (looking != g.dwellPanel) {
        g.dwellPanel = looking;
        g.dwellSince = now;
    }
    if (!enabled) {
        g.gazeZoomPanel = nullptr;
    } else if (g.dwellPanel && g.dwellPanel != g.gazeZoomPanel && now - g.dwellSince >= static_cast<ULONGLONG>(g.settings.gazeDwellMs)) {
        g.gazeZoomPanel = g.dwellPanel; // a new window, looked at long enough
        g.gazeLostSince = 0;
    } else if (g.gazeZoomPanel) {
        if (looking == g.gazeZoomPanel) {
            g.gazeLostSince = 0;
        } else {
            if (!g.gazeLostSince) g.gazeLostSince = now;
            if (now - g.gazeLostSince >= static_cast<ULONGLONG>(g.settings.gazeReleaseMs)) g.gazeZoomPanel = nullptr;
        }
    }
    for (auto& p : g.panels) p->gazeZoomed = p.get() == g.gazeZoomPanel;
    if (g.gazed != g.tutorialGazed) {
        g.tutorialGazed = g.gazed;
        g.tutorialGazeSince = now;
    } else if (g.gazed && now - g.tutorialGazeSince > 600) {
        Tutorial(TE_GAZED);
    }
}

void Periodic()
{
    const ULONGLONG now = GetTickCount64();
    if (!RokidTracking_IsRunning() && now - g.lastTrackingTry > 2000) {
        g.lastTrackingTry = now;
        RokidTracking_Start();
    }
    if (now - g.lastMatch > 2000) {
        g.lastMatch = now;
        const size_t before = std::count_if(g.panels.begin(), g.panels.end(), [](auto& p) { return p->hwnd != nullptr; });
        MatchSavedPanels();
        const size_t after = std::count_if(g.panels.begin(), g.panels.end(), [](auto& p) { return p->hwnd != nullptr; });
        if (after != before) FillList();
    }
    if (g.dirty && now - g.lastSave > 2000) {
        g.lastSave = now;
        g.dirty = false;
        SaveDesk(g.deskPath, g.settings, g.panels);
    }
    if (now - g.lastStatus > 400) {
        g.lastStatus = now;
        UpdateStatus();
        if (g.carried || (g.selected && g.selected == g.gazed)) SyncSelectedControls();
    }
}

// ---------------------------------------------------------------------------
// --snapshot: render a picture without the glasses and save it (for testing)
//
//   DepthTetherDesk.exe --snapshot out.png [--size 3840x1080] [--mode full]
//                       [--yaw 0] [--pitch 0] [--windows N] [--arrange]

int Snapshot(const std::vector<std::wstring>& args)
{
    std::wstring path;
    int width = 1920, height = 1080, windows = 3;
    float yaw = 0, pitch = 0;
    std::wstring gazePath; // --gaze-path "yaw,pitch,ms;...": a scripted head path, logging gaze zoom on/off
    int bench = 0; // --bench N: time N frames, mipmaps on and off, every window updating every frame
    bool arrange = false, slide = false, look = false; // look: the window in view is gaze-zoomed
    std::wstring gapArg; // --gap YAW,PITCH,WIDTH,HEIGHT: set after placing, as if you changed it
    for (size_t i = 0; i < args.size(); i++) {
        const std::wstring& a = args[i];
        const bool more = i + 1 < args.size();
        if (a == L"--snapshot" && more) path = args[++i];
        else if (a == L"--size" && more) swscanf_s(args[++i].c_str(), L"%dx%d", &width, &height);
        else if (a == L"--mode" && more) g.settings.mode = args[++i];
        else if (a == L"--yaw" && more) { yaw = static_cast<float>(_wtof(args[++i].c_str())); g.fixedPose = true; }
        else if (a == L"--pitch" && more) { pitch = static_cast<float>(_wtof(args[++i].c_str())); g.fixedPose = true; }
        else if (a == L"--windows" && more) windows = _wtoi(args[++i].c_str());
        else if (a == L"--arrange") arrange = true;
        else if (a == L"--input-view") g.inputView = true;
        else if (a == L"--gap-setup") g.gapSetup = true;
        else if (a == L"--slide") slide = true;
        else if (a == L"--tutorial" && more) g.tutorialStep = std::clamp(_wtoi(args[++i].c_str()), 0, kTutorialSteps - 1);
        else if (a == L"--camera" && more) {
            swscanf_s(args[++i].c_str(), L"%f,%f", &g.settings.cameraYawDeg, &g.settings.cameraPitchDeg);
            g.settings.haveCamera = g.teacher = true;
        }
        else if (a == L"--camera-only") g.settings.cameraGapOnly = true;
        else if (a == L"--compact") g.settings.compact = true;
        else if (a == L"--look") look = true;
        else if (a == L"--no-mipmaps") g.settings.mipmaps = false;
        else if (a == L"--gaze-path" && more) gazePath = args[++i];
        else if (a == L"--dwell" && more) g.settings.gazeDwellMs = static_cast<float>(_wtof(args[++i].c_str()));
        else if (a == L"--release" && more) g.settings.gazeReleaseMs = static_cast<float>(_wtof(args[++i].c_str()));
        else if (a == L"--bench" && more) bench = std::max(1, _wtoi(args[++i].c_str()));
        else if (a == L"--gap" && more) gapArg = args[++i];
        else if (a == L"--placing-camera") g.teacher = g.placingCamera = true;
    }
    FILE* log = nullptr;
    _wfopen_s(&log, (path + L".txt").c_str(), L"w, ccs=UTF-8");
    if (!g.rendererOk) {
        if (log) { fwprintf(log, L"renderer failed: %s\n", g.renderer.error().c_str()); fclose(log); }
        return 2;
    }
    g.renderer.Resize(width, height);

    MatchSavedPanels();
    bool any = false;
    for (auto& p : g.panels) any |= p->capture != nullptr;
    if (!any) {
        g.panels.clear();
        for (const auto& w : ListCapturableWindows({})) {
            if (static_cast<int>(g.panels.size()) >= windows) break;
            if (w.minimized) continue;
            AddPanel(w.hwnd);
        }
        arrange = true;
    }
    if (arrange) ArrangeAll();
    if (!gapArg.empty()) {
        DeskSettings& s = g.settings;
        swscanf_s(gapArg.c_str(), L"%f,%f,%f,%f", &s.gapYawDeg, &s.gapPitchDeg, &s.gapWidthDeg, &s.gapHeightDeg);
        OnGapChanged();
    }
    // Let the captures deliver their first frames.
    const ULONGLONG start = GetTickCount64();
    while (GetTickCount64() - start < 3000) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        UpdatePanels(0.016f);
        bool all = true;
        for (auto& p : g.panels) all &= !p->capture || p->capture->hasFrame();
        if (all && GetTickCount64() - start > 500) break;
        Sleep(30);
    }
    g.previewYaw = yaw;
    g.previewPitch = pitch;
    ReadPose();
    const XMVECTOR forward = XMLoadFloat3(&g.forward), up = XMLoadFloat3(&g.up);
    float u, v;
    const int hit = HitTest(g.panels, forward, &u, &v);
    g.gazed = hit >= 0 ? g.panels[hit].get() : nullptr;
    if (LookingThrough(forward)) g.gazed = nullptr;
    std::wstring gazeLog;
    if (!gazePath.empty()) {
        // Step a simulated clock 10 ms at a time through the path, running the real gaze logic.
        const ULONGLONG t0 = GetTickCount64();
        ULONGLONG t = t0;
        Panel* was = nullptr;
        size_t pos = 0;
        while (pos < gazePath.size()) {
            size_t end = gazePath.find(L';', pos);
            if (end == std::wstring::npos) end = gazePath.size();
            float segYaw = 0, segPitch = 0, segMs = 0;
            swscanf_s(gazePath.substr(pos, end - pos).c_str(), L"%f,%f,%f", &segYaw, &segPitch, &segMs);
            pos = end + 1;
            g.previewYaw = segYaw;
            g.previewPitch = segPitch;
            for (int ms = 0; ms < static_cast<int>(segMs); ms += 10, t += 10) {
                ReadPose();
                UpdateGaze(XMLoadFloat3(&g.forward), t);
                UpdatePanels(0.01f);
                if (g.gazeZoomPanel != was) {
                    was = g.gazeZoomPanel;
                    gazeLog += Format(L"gaze %5d ms at yaw %.1f pitch %.1f: %s\n", static_cast<int>(t - t0), segYaw, segPitch,
                                      was ? (L"zoom " + was->exe).c_str() : L"no zoom");
                }
            }
        }
    }
    if (look && g.gazed) {
        g.gazed->gazeZoomed = true;
        for (int i = 0; i < 60; i++) UpdatePanels(0.05f); // let the zoom and the push aside finish
    }
    if (slide && !g.panels.empty()) {
        // Halfway through the slide of the first window.
        StartSlide(g.panels.front().get());
        g.slideStart = GetTickCount64() - static_cast<ULONGLONG>(kSlideSeconds * 500);
    }
    WindowCapture::SetMipmaps(g.settings.mipmaps);
    for (auto& p : g.panels) if (p->capture) { p->capture->MarkStale(); p->capture->Update(g.renderer.context()); }
    std::wstring benchText;
    if (bench > 0) {
        // Worst case: every window sends a new frame every frame. GPU-synced, no vsync.
        ID3D11DeviceContext* ctx = g.renderer.context();
        D3D11_QUERY_DESC qd{ D3D11_QUERY_EVENT, 0 };
        winrt::com_ptr<ID3D11Query> done;
        winrt::check_hresult(g.renderer.device()->CreateQuery(&qd, done.put()));
        const auto eyes = MakeEyes(width, height, forward, up);
        LARGE_INTEGER freq, t0, t1;
        QueryPerformanceFrequency(&freq);
        for (int pass = 0; pass < 2; pass++) {
            const bool mips = pass == 1;
            WindowCapture::SetMipmaps(mips);
            for (int i = -10; i < bench; i++) { // 10 warm-up frames
                if (i == 0) QueryPerformanceCounter(&t0);
                for (auto& p : g.panels) if (p->capture) { p->capture->MarkStale(); p->capture->Update(ctx); }
                g.renderer.Draw(eyes, MakeQuads(forward, up));
                ctx->End(done.get());
                while (ctx->GetData(done.get(), nullptr, 0, 0) == S_FALSE) {}
            }
            QueryPerformanceCounter(&t1);
            const double ms = 1000.0 * (t1.QuadPart - t0.QuadPart) / freq.QuadPart / bench;
            benchText += Format(L"bench mipmaps %s: %.3f ms/frame over %d frames\n", mips ? L"on " : L"off", ms, bench);
        }
        // The same frames without mipmaps, for a side-by-side comparison.
        WindowCapture::SetMipmaps(!g.settings.mipmaps);
        g.renderer.Draw(eyes, MakeQuads(forward, up));
        std::wstring other = path;
        other.insert(other.size() - (other.size() >= 4 && _wcsicmp(other.c_str() + other.size() - 4, L".png") == 0 ? 4 : 0),
                     g.settings.mipmaps ? L"-nomips" : L"-mips");
        g.renderer.SavePng(other);
        WindowCapture::SetMipmaps(g.settings.mipmaps);
    }
    g.renderer.Draw(MakeEyes(width, height, forward, up), MakeQuads(forward, up));
    const bool saved = g.renderer.SavePng(path);
    if (log) {
        fwprintf(log, L"mode %s, %dx%d, saved %d %s\n", ResolveMode(width, height).c_str(), width, height, saved, g.renderer.error().c_str());
        fwprintf(log, L"tracking %d, looking at: %s\n", RokidTracking_IsRunning(), g.gazed ? g.gazed->title.c_str() : L"(none)");
        fwprintf(log, L"mipmaps %d\n%s%s", g.settings.mipmaps ? 1 : 0, benchText.c_str(), gazeLog.c_str());
        fwprintf(log, L"gap yaw %.1f pitch %.1f %.1fx%.1f deg at %.2f m, input view %d, sliding %s to yaw %.1f pitch %.1f %.1fx%.1f deg\n",
                 g.settings.gapYawDeg, g.settings.gapPitchDeg, g.settings.gapWidthDeg, g.settings.gapHeightDeg, g.settings.gapDistanceM,
                 g.inputView, g.sliding ? g.sliding->title.c_str() : L"(none)", g.slideYaw, g.slidePitch, g.slideWidthDeg, g.slideHeightDeg);
        for (auto& p : g.panels) {
            fwprintf(log, L"panel \"%s\" [%s] %dx%d live %d yaw %.1f pitch %.1f dist %.2f size %.2fx%.2f m, %.1f deg wide%s\n",
                     p->title.c_str(), p->exe.c_str(), p->pixelW, p->pixelH, p->capture && p->capture->hasFrame(),
                     p->yawDeg + p->offsetYaw, p->pitchDeg + p->offsetPitch, p->effectiveDistanceM, p->widthM, p->heightM, AngularWidthDeg(*p, g.settings.focalPx),
                     p->capture && !p->capture->ok() ? (L" ERROR " + p->capture->error()).c_str() : L"");
        }
        fclose(log);
    }
    return saved ? 0 : 3;
}

// DepthTether (the tray app) also opens the glasses and covers their display,
// so it is asked to quit, the same as choosing Exit in its tray menu.
std::wstring QuitDepthTether()
{
    std::wstring note;
    for (int i = 0; i < 3; i++) {
        HWND window = FindWindowW(L"DEPTHTETHER", nullptr);
        if (!window) break;
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, pid);
        constexpr WPARAM kTrayExit = 1; // ID_TRAY_EXIT in DepthTether.cpp
        PostMessageW(window, WM_COMMAND, kTrayExit, 0);
        const DWORD wait = process ? WaitForSingleObject(process, 5000) : WAIT_FAILED;
        if (wait == WAIT_OBJECT_0) {
            note = L"DepthTether was running; it was closed so Desk can use the glasses.";
        } else if (process && TerminateProcess(process, 0)) {
            WaitForSingleObject(process, 2000);
            note = L"DepthTether didn't quit within 5 s, so it was ended.";
        } else {
            note = L"DepthTether is running and couldn't be closed (is it running as administrator?). Quit it from its tray icon.";
        }
        if (process) CloseHandle(process);
        if (wait != WAIT_OBJECT_0 && note.find(L"couldn't") != std::wstring::npos) break;
    }
    return note;
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);
    g.instance = instance;

    std::vector<std::wstring> args;
    {
        int argc = 0;
        LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        for (int i = 1; i < argc; i++) args.push_back(argv[i]);
        LocalFree(argv);
    }
    auto has = [&](const wchar_t* flag) { return std::find(args.begin(), args.end(), flag) != args.end(); };
    const bool snapshot = has(L"--snapshot") || has(L"--measure-jitter"); // test modes: no single-instance check, no quitting DepthTether

    std::wstring startNote;
    if (!snapshot) {
        if (HWND existing = FindWindowW(L"DepthTetherDeskControl", nullptr)) {
            ShowWindow(existing, SW_RESTORE);
            SetForegroundWindow(existing);
            return 0;
        }
        startNote = QuitDepthTether();
    }

    g.deskPath = DeskFilePath();
    if (!snapshot || has(L"--use-saved")) LoadDesk(g.deskPath, g.settings, g.panels);

    g.rendererOk = g.renderer.Init(1920, 1080);
    WindowCapture::RequestBorderless();
    RokidTracking_Start();

    if (has(L"--measure-jitter")) {
        const int code = MeasureJitter(args);
        RokidTracking_Stop();
        return code;
    }
    if (snapshot) {
        const int code = Snapshot(args);
        g.panels.clear();
        RokidTracking_Stop();
        return code;
    }

    // The DepthTether icon at the exact size Windows wants (small: title bar and taskbar;
    // large: Alt+Tab), so the hand-tuned small images are used instead of a scaled one.
    auto appIcon = [instance](bool smallIcon) {
        const int cx = GetSystemMetrics(smallIcon ? SM_CXSMICON : SM_CXICON), cy = GetSystemMetrics(smallIcon ? SM_CYSMICON : SM_CYICON);
        return static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_DESK), IMAGE_ICON, cx, cy, LR_DEFAULTCOLOR | LR_SHARED));
    };
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = ControlProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.lpszClassName = L"DepthTetherDeskControl";
    wc.hIcon = appIcon(false);
    wc.hIconSm = appIcon(true);
    RegisterClassExW(&wc);
    WNDCLASSEXW oc{ sizeof(oc) };
    oc.lpfnWndProc = OutputProc;
    oc.hInstance = instance;
    oc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    oc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    oc.lpszClassName = L"DepthTetherDeskOutput";
    oc.hIcon = wc.hIcon;
    oc.hIconSm = wc.hIconSm;
    RegisterClassExW(&oc);

    g.dpi = static_cast<int>(GetDpiForSystem());
    RECT rect{ 0, 0, Scale(552), Scale(1322) };
    AdjustWindowRectExForDpi(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0, g.dpi);
    g.control = CreateWindowExW(0, wc.lpszClassName, L"DepthTether Desk", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                                CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top,
                                nullptr, nullptr, instance, nullptr);
    if (!g.rendererOk) {
        MessageBoxW(g.control, (L"Could not start Direct3D 11.\n" + g.renderer.error()).c_str(), L"DepthTether Desk", MB_ICONERROR);
        return 1;
    }
    RegisterHotkeys();
    CreateControls();
    MatchSavedPanels();
    FillList();
    SyncSelectedControls();
    ShowWindow(g.control, SW_SHOW);
    if (!startNote.empty()) Message(startNote);
    else if (!g.settings.tutorialSeen) Message(ExpandKeys(L"New here? Press Ctrl+Alt+{T} (or the Tutorial button) for a guided tour in the glasses."));

    if (has(L"--preview")) OpenOutput(true);
    else {
        RECT glasses;
        if (FindGlassesRect(glasses)) OpenOutput(false);
    }

    while (g.running) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) g.running = false;
            if (!IsDialogMessageW(g.control, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        if (!g.running) break;
        Periodic();
        if (g.output) {
            Frame();
        } else {
            // Nothing to draw: still keep captures drained, at a low rate.
            UpdatePanels(0.05f);
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
        }
    }

    SaveDesk(g.deskPath, g.settings, g.panels);
    if (g.gapSetup) SetGapSetup(false);
    if (g.teacher) SetTeacher(false);
    if (g_mouseHook) UnhookWindowsHookEx(g_mouseHook);
    CloseOutput();
    g.panels.clear();
    RokidTracking_Stop();
    DestroyWindow(g.control);
    return 0;
}
