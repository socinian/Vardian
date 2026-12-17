#pragma once

// Where the windows float around you, and how big they are.
//
// Coordinates follow the tracking API: left-handed, +X right, +Y up, +Z
// forward (straight ahead after a recenter), metres, viewer's eyes at the
// origin. A panel sits on a sphere around you at (yaw, pitch, distance),
// facing you, upright.
//
// Size: scale 1 shows the window's pixels 1:1 on the glasses' pixels when the
// panel is at the reference distance (3 m). The physical size then stays fixed,
// so moving a panel nearer makes it look bigger and farther makes it smaller,
// as a real screen would.

#include <Windows.h>
#include <DirectXMath.h>

#include <memory>
#include <string>
#include <vector>

#include "WindowCapture.h"

constexpr float kRefDistanceM = 3.0f;
constexpr float kMinDistanceM = 0.6f;
constexpr float kMaxDistanceM = 10.0f;
constexpr float kRowPitchDeg = -5.0f;     // main row: slightly below eye level
constexpr float kUpperRowPitchDeg = 22.0f;
constexpr float kGapDeg = 2.0f;           // between neighbouring panels
constexpr float kMaxRowYawDeg = 80.0f;    // beyond this, start another row

struct Panel {
    // Identity, used to find the window again in later sessions.
    std::wstring exe;
    std::wstring title;

    // Placement (saved).
    float yawDeg = 0.0f;
    float pitchDeg = kRowPitchDeg;
    float distanceM = kRefDistanceM;
    float scale = 1.0f;
    float zoomFactor = 1.6f;           // a full zoom brings it this many times nearer (larger in compact mode)

    // Live state.
    HWND hwnd = nullptr;
    std::unique_ptr<WindowCapture> capture;
    int pixelW = 1280, pixelH = 720;   // window size, from the capture or its rectangle
    bool minimized = false;
    bool zoomed = false;               // pulled closer with the zoom key
    bool gazeZoomed = false;           // pulled closer because you have looked at it a moment
    float zoom = 0.0f;                 // 0..1, animated toward zoomed
    float offsetYaw = 0.0f, offsetPitch = 0.0f; // pushed aside while another window is enlarged

    // Computed each frame by UpdatePanelGeometry.
    float widthM = 0.0f, heightM = 0.0f, effectiveDistanceM = 0.0f;
    DirectX::XMFLOAT4X4 world{};
};

struct DeskSettings {
    std::wstring mode = L"auto";   // auto, mono, full, half
    float focalPx = 2360.0f;       // glasses' focal length in pixels (1080 px tall eye)
    float ipdMm = 63.0f;
    float predictionMs = 30.0f;
    float distanceM = kRefDistanceM; // for new and auto-arranged panels
    bool gazeOutline = true;
    bool mipmaps = true;         // smooth text in windows drawn smaller than 1:1 (T-003 / E-09)

    // Monitor gap: where you see your real monitor through the glasses, as an
    // angular rectangle in the room. Nothing is drawn there in Input View (or
    // always, if gapAlways), so the monitor shows through.
    float gapYawDeg = 0.0f;
    float gapPitchDeg = -12.0f;
    float gapWidthDeg = 48.0f;   // a 24" monitor about 60 cm away
    float gapHeightDeg = 28.0f;
    float gapDistanceM = 0.7f;   // only matters in 3D: lines the gap up with the monitor for both eyes
    bool gapAlways = false;

    // Teacher mode: where your camera is, so you know where to look.
    bool haveCamera = false;
    float cameraYawDeg = 0.0f;
    float cameraPitchDeg = 5.0f;
    float cameraGapDeg = 10.0f;  // the clear area around the camera
    bool cameraGapOnly = false;  // in teacher mode, clear only around the camera, not the whole monitor

    bool compact = false;        // every window small and close together; looking at one enlarges it
    bool gazeZoom = true;        // the window you look at comes closer after gazeDwellMs
    bool poseFilter = false;     // One Euro filter on the head pose (T-005 / E-02)
    float euroMinCutoffHz = 3.0f; // measured: ~5x less drawn jitter, 9 ms lag at 30 deg/s (T-005)
    float euroBeta = 0.5f;        // per degree/second
    float gazeDwellMs = 250;     // look this long at a window and it zooms
    float gazeReleaseMs = 300;   // look away this long and it goes back (a glance off its edge doesn't count)
    float crossDistanceM = 0.67f; // the green + for aiming at real things (monitor corners, camera)

    bool tutorialSeen = false;
};

constexpr float kGazeZoomAmount = 0.6f;  // of the full zoom (Ctrl+Alt+Z)

using PanelList = std::vector<std::unique_ptr<Panel>>;

// Width and height in metres, effective distance (zoom) and world matrix.
void UpdatePanelGeometry(Panel& panel, float focalPx);
float AngularWidthDeg(const Panel& panel, float focalPx);

// An area of your view, in degrees, that new panels keep out of: the monitor gap.
struct KeepOut {
    float yawDeg = 0, pitchDeg = 0, widthDeg = 0, heightDeg = 0;
};
inline KeepOut GapKeepOut(const DeskSettings& s) { return { s.gapYawDeg, s.gapPitchDeg, s.gapWidthDeg, s.gapHeightDeg }; }
inline KeepOut CameraKeepOut(const DeskSettings& s) { return { s.cameraYawDeg, s.cameraPitchDeg, s.cameraGapDeg, s.cameraGapDeg }; }

// Where new panels go: first, made smaller if needed, in a band just above the
// monitor gap, then just below it; when those are full, at the free spot
// nearest straight ahead (sideways is cheaper than up or down). Always clear
// of the other panels, the gap and the camera (if placed).
constexpr float kBandAboveDeg = 18.0f;   // tallest panel in the band above the gap
constexpr float kBandBelowDeg = 14.0f;   // and below it
constexpr float kMinBandScale = 0.5f;    // smaller than this goes beside the gap instead
void ArrangePanels(const std::vector<Panel*>& panels, float focalPx, float distanceM, const DeskSettings& settings);
// Default size: 1:1 pixels at the reference distance when the window fits in
// about 36 degrees wide and 85% of the view's height, otherwise shrunk to fit.
constexpr float kComfortWidthDeg = 36.0f;
void FitDefaultSize(Panel& panel, float focalPx);
// Puts one new panel at the nearest free spot (sized with FitDefaultSize).
void PlaceNewPanel(Panel& panel, const PanelList& all, float focalPx, float distanceM, const DeskSettings& settings);

// Moves the panels that overlap the gap (or camera) to the nearest free spots,
// after the gap was moved or resized. Returns how many moved.
int KeepClearOfGap(const PanelList& all, float focalPx, const DeskSettings& settings);

// Compact layout: every panel shrunk to the same small box, packed tightly.
// aroundGap: ringed around the monitor gap; otherwise centred straight ahead.
// A full zoom (gaze zoom, in compact mode) brings each back to its normal size.
constexpr float kCompactWidthDeg = 13.0f;
constexpr float kCompactHeightDeg = 8.5f;
constexpr float kCompactSpacingDeg = 1.0f;
void CompactPanels(const std::vector<Panel*>& panels, float focalPx, float distanceM, const DeskSettings& settings, bool aroundGap);

// The panel the ray from the eyes along `forward` hits first, or -1. u, v are
// where on it (0..1, from the top left).
int HitTest(const PanelList& panels, DirectX::FXMVECTOR forward, float* u, float* v);

// Yaw and pitch (degrees) of a direction.
void DirectionToYawPitch(DirectX::FXMVECTOR forward, float* yawDeg, float* pitchDeg);

std::wstring DeskFilePath(); // %APPDATA%\DepthTether\desk.txt
bool LoadDesk(const std::wstring& path, DeskSettings& settings, PanelList& panels);
bool SaveDesk(const std::wstring& path, const DeskSettings& settings, const PanelList& panels);
