#include "DeskLayout.h"

#include <ShlObj.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

using namespace DirectX;

namespace {

constexpr float kDegToRad = 3.14159265358979f / 180.0f;
constexpr float kRadToDeg = 180.0f / 3.14159265358979f;

std::string ToUtf8(const std::wstring& text)
{
    if (text.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

std::wstring FromUtf8(const std::string& text)
{
    if (text.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size);
    return out;
}

// Tabs and newlines would break the line format.
std::wstring Clean(std::wstring text)
{
    for (auto& c : text) {
        if (c == L'\t' || c == L'\r' || c == L'\n') c = L' ';
    }
    return text;
}

std::vector<std::string> SplitTabs(const std::string& line)
{
    std::vector<std::string> parts;
    std::string part;
    std::istringstream stream(line);
    while (std::getline(stream, part, '\t')) parts.push_back(part);
    return parts;
}

float ToFloat(const std::string& text, float fallback)
{
    try {
        return std::stof(text);
    } catch (...) {
        return fallback;
    }
}

} // namespace

void UpdatePanelGeometry(Panel& panel, float focalPx)
{
    const float metresPerPixel = panel.scale * kRefDistanceM / focalPx;
    panel.widthM = panel.pixelW * metresPerPixel;
    panel.heightM = panel.pixelH * metresPerPixel;

    // Zoom pulls the panel closer, keeping its physical size, so it grows.
    const float zoomDistance = std::max(kMinDistanceM, panel.distanceM / std::max(1.0f, panel.zoomFactor));
    panel.effectiveDistanceM = panel.distanceM + (zoomDistance - panel.distanceM) * panel.zoom;

    // Drawn where it is placed, plus any push aside from an enlarged neighbour.
    const float yaw = (panel.yawDeg + panel.offsetYaw) * kDegToRad;
    const float pitch = std::clamp(panel.pitchDeg + panel.offsetPitch, -85.0f, 85.0f) * kDegToRad;
    const XMVECTOR centre = XMVectorSet(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch), 0) *
                            panel.effectiveDistanceM;
    const XMMATRIX world = XMMatrixScaling(panel.widthM, panel.heightM, 1.0f) *
                           XMMatrixRotationX(-pitch) * XMMatrixRotationY(yaw) *
                           XMMatrixTranslationFromVector(centre);
    XMStoreFloat4x4(&panel.world, world);
}

float AngularWidthDeg(const Panel& panel, float focalPx)
{
    const float width = panel.pixelW * panel.scale * kRefDistanceM / focalPx;
    return 2.0f * std::atan(width / 2.0f / panel.distanceM) * kRadToDeg;
}

void FitDefaultSize(Panel& panel, float focalPx)
{
    // 1:1 pixels when that fits; otherwise shrink to fit the comfortable zone.
    const float eyeHeightDeg = 2.0f * std::atan(540.0f / focalPx) * kRadToDeg;
    const float maxWidthDeg = kComfortWidthDeg;
    const float maxHeightDeg = eyeHeightDeg * 0.85f;
    const float widthDeg = 2.0f * std::atan(panel.pixelW / 2.0f / focalPx) * kRadToDeg;
    const float heightDeg = 2.0f * std::atan(panel.pixelH / 2.0f / focalPx) * kRadToDeg;
    panel.scale = std::min({ 1.0f, maxWidthDeg / widthDeg, maxHeightDeg / heightDeg });
}


namespace {

struct AngleRect {
    float yaw, pitch, halfW, halfH;
};

float WrapYaw(float deg)
{
    deg = std::fmod(deg + 180.0f, 360.0f);
    if (deg < 0) deg += 360.0f;
    return deg - 180.0f;
}

AngleRect RectOf(const Panel& p, float focalPx)
{
    const float w = AngularWidthDeg(p, focalPx);
    const float h = 2.0f * std::atan(p.pixelH * p.scale * kRefDistanceM / focalPx / 2.0f / p.distanceM) * kRadToDeg;
    return { p.yawDeg, p.pitchDeg, w / 2.0f, h / 2.0f };
}

bool Overlaps(const AngleRect& a, const AngleRect& b, float margin)
{
    return std::fabs(WrapYaw(a.yaw - b.yaw)) < a.halfW + b.halfW + margin &&
           std::fabs(a.pitch - b.pitch) < a.halfH + b.halfH + margin;
}

// The free spot nearest the main row straight ahead. Looking up or down tires
// the neck more than turning, so pitch costs 1.5x as much as yaw. Below the
// main row is where the keyboard and desk are, so nothing goes far down.
void PlaceClear(Panel& panel, const std::vector<AngleRect>& taken, float focalPx)
{
    AngleRect r = RectOf(panel, focalPx);
    float bestCost = 1e9f, bestYaw = 0.0f, bestPitch = kUpperRowPitchDeg;
    for (int pitch = -15; pitch <= 50; pitch++) {
        for (int i = 0; i <= 2 * 150; i++) {
            const int yaw = (i % 2 ? -1 : 1) * ((i + 1) / 2); // 0, -1, 1, -2, 2 ... right first on ties below
            const float cost = std::fabs(static_cast<float>(yaw)) + (pitch < kRowPitchDeg ? 3.0f : 1.5f) * std::fabs(pitch - kRowPitchDeg) +
                               (std::abs(yaw) + r.halfW > kMaxRowYawDeg ? 40.0f : 0.0f);
            if (cost >= bestCost) continue;
            r.yaw = static_cast<float>(yaw);
            r.pitch = static_cast<float>(pitch);
            bool clear = true;
            for (const AngleRect& t : taken) {
                if (Overlaps(r, t, kGapDeg)) { clear = false; break; }
            }
            if (clear) { bestCost = cost; bestYaw = r.yaw; bestPitch = r.pitch; }
        }
    }
    panel.yawDeg = bestYaw;
    panel.pitchDeg = bestPitch;
}

AngleRect GapRect(const KeepOut& gap)
{
    return { gap.yawDeg, gap.pitchDeg, gap.widthDeg / 2.0f, gap.heightDeg / 2.0f };
}

bool Clear(const AngleRect& r, const std::vector<AngleRect>& taken)
{
    for (const AngleRect& t : taken) {
        if (Overlaps(r, t, kGapDeg)) return false;
    }
    return true;
}

// In the band just above (or below) the gap, shrunk to the band's height,
// as near the gap's middle as there is room.
bool PlaceInBand(Panel& panel, const std::vector<AngleRect>& taken, float focalPx, const KeepOut& gap, bool above)
{
    const float fitted = panel.scale;
    AngleRect r = RectOf(panel, focalPx);
    const float bandHeight = above ? kBandAboveDeg : kBandBelowDeg;
    const float shrink = std::min(1.0f, bandHeight / (2.0f * r.halfH));
    panel.scale = fitted * shrink;
    if (panel.scale < kMinBandScale && shrink < 1.0f) {
        panel.scale = fitted;
        return false;
    }
    r = RectOf(panel, focalPx);
    r.pitch = above ? gap.pitchDeg + gap.heightDeg / 2 + kGapDeg + r.halfH : gap.pitchDeg - gap.heightDeg / 2 - kGapDeg - r.halfH;
    // The band reaches a little past the gap's sides.
    const float reach = gap.widthDeg / 2 + 15.0f;
    for (int i = 0; i <= 2 * 150; i++) {
        const int step = (i % 2 ? -1 : 1) * ((i + 1) / 2);
        r.yaw = gap.yawDeg + static_cast<float>(step);
        if (std::fabs(static_cast<float>(step)) + r.halfW > reach) continue;
        if (Clear(r, taken)) {
            panel.yawDeg = r.yaw;
            panel.pitchDeg = r.pitch;
            return true;
        }
    }
    panel.scale = fitted;
    return false;
}

std::vector<AngleRect> KeepOuts(const DeskSettings& settings)
{
    std::vector<AngleRect> rects{ GapRect(GapKeepOut(settings)) };
    if (settings.haveCamera) rects.push_back(GapRect(CameraKeepOut(settings)));
    return rects;
}

void Place(Panel& panel, const std::vector<AngleRect>& taken, float focalPx, const DeskSettings& settings)
{
    const KeepOut gap = GapKeepOut(settings);
    if (PlaceInBand(panel, taken, focalPx, gap, true)) return;
    if (PlaceInBand(panel, taken, focalPx, gap, false)) return;
    PlaceClear(panel, taken, focalPx);
}

// Nearest free spot to (centreYaw, centrePitch); pitch costs a little more than yaw.
void PlaceNear(Panel& panel, const std::vector<AngleRect>& taken, float focalPx, float centreYaw, float centrePitch, float spacing)
{
    AngleRect r = RectOf(panel, focalPx);
    float bestCost = 1e9f, bestYaw = centreYaw, bestPitch = centrePitch;
    for (int dp = -60; dp <= 60; dp++) {
        const float pitch = centrePitch + static_cast<float>(dp);
        if (pitch - r.halfH < -75.0f || pitch + r.halfH > 75.0f) continue;
        for (int dy = -150; dy <= 150; dy++) {
            // Below is toward the keyboard and a bent neck: it costs more than above.
            const float cost = std::fabs(static_cast<float>(dy)) + (dp < 0 ? 1.7f : 1.3f) * std::fabs(static_cast<float>(dp)) + (dy < 0 ? 0.01f : 0.0f);
            if (cost >= bestCost) continue;
            r.yaw = WrapYaw(centreYaw + static_cast<float>(dy));
            r.pitch = pitch;
            bool clear = true;
            for (const AngleRect& t : taken) {
                if (Overlaps(r, t, spacing)) { clear = false; break; }
            }
            if (clear) { bestCost = cost; bestYaw = r.yaw; bestPitch = r.pitch; }
        }
    }
    panel.yawDeg = bestYaw;
    panel.pitchDeg = bestPitch;
}

} // namespace

int KeepClearOfGap(const PanelList& all, float focalPx, const DeskSettings& settings)
{
    const std::vector<AngleRect> keepOuts = KeepOuts(settings);
    std::vector<Panel*> blocked;
    std::vector<AngleRect> taken = keepOuts;
    for (const auto& p : all) {
        bool hit = false;
        for (const AngleRect& k : keepOuts) hit |= Overlaps(RectOf(*p, focalPx), k, 0.0f);
        if (hit) blocked.push_back(p.get());
        else taken.push_back(RectOf(*p, focalPx));
    }
    for (Panel* p : blocked) {
        Place(*p, taken, focalPx, settings);
        taken.push_back(RectOf(*p, focalPx));
        UpdatePanelGeometry(*p, focalPx);
    }
    return static_cast<int>(blocked.size());
}

void CompactPanels(const std::vector<Panel*>& panels, float focalPx, float distanceM, const DeskSettings& settings, bool aroundGap)
{
    std::vector<AngleRect> taken;
    if (aroundGap) taken = KeepOuts(settings);
    else if (settings.haveCamera) taken.push_back(GapRect(CameraKeepOut(settings)));
    const float centreYaw = aroundGap ? settings.gapYawDeg : 0.0f;
    const float centrePitch = aroundGap ? settings.gapPitchDeg : kRowPitchDeg;
    for (Panel* panel : panels) {
        panel->distanceM = distanceM;
        panel->zoomed = false;
        FitDefaultSize(*panel, focalPx);
        const float normal = panel->scale;
        const AngleRect r = RectOf(*panel, focalPx);
        const float shrink = std::min({ 1.0f, kCompactWidthDeg / (2 * r.halfW), kCompactHeightDeg / (2 * r.halfH) });
        panel->scale = normal * shrink;
        // A look zooms it past its normal size, by up to 1.3x, but no more than fits in view comfortably.
        const float fit = std::min(40.0f / (2 * r.halfW), 24.0f / (2 * r.halfH));
        panel->zoomFactor = std::clamp(fit, 1.0f, 1.3f) / shrink;
        PlaceNear(*panel, taken, focalPx, centreYaw, centrePitch, kCompactSpacingDeg);
        taken.push_back(RectOf(*panel, focalPx));
        UpdatePanelGeometry(*panel, focalPx);
    }
}

void ArrangePanels(const std::vector<Panel*>& panels, float focalPx, float distanceM, const DeskSettings& settings)
{
    std::vector<AngleRect> taken = KeepOuts(settings);
    for (Panel* panel : panels) {
        panel->distanceM = distanceM;
        panel->zoomed = false;
        panel->zoom = 0.0f;
        panel->zoomFactor = 1.6f;
        FitDefaultSize(*panel, focalPx);
        Place(*panel, taken, focalPx, settings);
        taken.push_back(RectOf(*panel, focalPx));
        UpdatePanelGeometry(*panel, focalPx);
    }
}

void PlaceNewPanel(Panel& panel, const PanelList& all, float focalPx, float distanceM, const DeskSettings& settings)
{
    FitDefaultSize(panel, focalPx);
    panel.distanceM = distanceM;
    panel.zoomFactor = 1.6f;
    std::vector<AngleRect> taken = KeepOuts(settings);
    for (const auto& other : all) {
        if (other.get() != &panel) taken.push_back(RectOf(*other, focalPx));
    }
    Place(panel, taken, focalPx, settings);
    UpdatePanelGeometry(panel, focalPx);
}
int HitTest(const PanelList& panels, FXMVECTOR forward, float* u, float* v)
{
    int best = -1;
    float bestDistance = 1e9f;
    for (int i = 0; i < static_cast<int>(panels.size()); i++) {
        const Panel& panel = *panels[i];
        if (!panel.capture || panel.widthM <= 0.0f) continue;
        const XMMATRIX world = XMLoadFloat4x4(&panel.world);
        XMVECTOR det;
        const XMMATRIX inverse = XMMatrixInverse(&det, world);
        const XMVECTOR origin = XMVector3TransformCoord(XMVectorZero(), inverse);
        const XMVECTOR direction = XMVector3TransformNormal(forward, inverse);
        const float dz = XMVectorGetZ(direction);
        if (std::abs(dz) < 1e-6f) continue;
        const float t = -XMVectorGetZ(origin) / dz;
        if (t <= 0.0f) continue;
        const XMVECTOR hit = origin + direction * t;
        const float x = XMVectorGetX(hit), y = XMVectorGetY(hit);
        if (std::abs(x) > 0.5f || std::abs(y) > 0.5f) continue;
        if (panel.effectiveDistanceM < bestDistance) {
            bestDistance = panel.effectiveDistanceM;
            best = i;
            if (u) *u = x + 0.5f;
            if (v) *v = 0.5f - y;
        }
    }
    return best;
}

void DirectionToYawPitch(FXMVECTOR forward, float* yawDeg, float* pitchDeg)
{
    const XMVECTOR f = XMVector3Normalize(forward);
    const float x = XMVectorGetX(f), y = XMVectorGetY(f), z = XMVectorGetZ(f);
    *yawDeg = std::atan2(x, z) * kRadToDeg;
    *pitchDeg = std::asin(std::clamp(y, -1.0f, 1.0f)) * kRadToDeg;
}

std::wstring DeskFilePath()
{
    PWSTR appData = nullptr;
    std::wstring path;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appData))) {
        path = appData;
        CoTaskMemFree(appData);
        path += L"\\DepthTether";
        CreateDirectoryW(path.c_str(), nullptr);
        path += L"\\desk.txt";
    }
    return path;
}

// File format, UTF-8, one item per line, tab separated:
//   setting <key> <value>
//   panel <exe> <title> <yaw> <pitch> <distance> <scale>
bool LoadDesk(const std::wstring& path, DeskSettings& settings, PanelList& panels)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::string line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto parts = SplitTabs(line);
        if (parts.size() == 3 && parts[0] == "setting") {
            const std::string& key = parts[1];
            const std::string& value = parts[2];
            if (key == "mode") settings.mode = FromUtf8(value);
            else if (key == "focal_px") settings.focalPx = std::clamp(ToFloat(value, settings.focalPx), 900.0f, 6000.0f);
            else if (key == "ipd_mm") settings.ipdMm = std::clamp(ToFloat(value, settings.ipdMm), 45.0f, 85.0f);
            else if (key == "prediction_ms") settings.predictionMs = std::clamp(ToFloat(value, settings.predictionMs), 0.0f, 100.0f);
            else if (key == "distance_m") settings.distanceM = std::clamp(ToFloat(value, settings.distanceM), kMinDistanceM, kMaxDistanceM);
            else if (key == "gaze_outline") settings.gazeOutline = value != "0";
            else if (key == "mipmaps") settings.mipmaps = value != "0";
            else if (key == "gap_yaw") settings.gapYawDeg = std::clamp(ToFloat(value, settings.gapYawDeg), -120.0f, 120.0f);
            else if (key == "gap_pitch") settings.gapPitchDeg = std::clamp(ToFloat(value, settings.gapPitchDeg), -70.0f, 50.0f);
            else if (key == "gap_width") settings.gapWidthDeg = std::clamp(ToFloat(value, settings.gapWidthDeg), 5.0f, 140.0f);
            else if (key == "gap_height") settings.gapHeightDeg = std::clamp(ToFloat(value, settings.gapHeightDeg), 5.0f, 100.0f);
            else if (key == "gap_distance_m") settings.gapDistanceM = std::clamp(ToFloat(value, settings.gapDistanceM), 0.3f, 3.0f);
            else if (key == "gap_always") settings.gapAlways = value != "0";
            else if (key == "camera") settings.haveCamera = value != "0";
            else if (key == "camera_yaw") settings.cameraYawDeg = std::clamp(ToFloat(value, settings.cameraYawDeg), -180.0f, 180.0f);
            else if (key == "camera_pitch") settings.cameraPitchDeg = std::clamp(ToFloat(value, settings.cameraPitchDeg), -80.0f, 80.0f);
            else if (key == "camera_gap") settings.cameraGapDeg = std::clamp(ToFloat(value, settings.cameraGapDeg), 3.0f, 40.0f);
            else if (key == "camera_gap_only") settings.cameraGapOnly = value != "0";
            else if (key == "tutorial_seen") settings.tutorialSeen = value != "0";
            else if (key == "gaze_zoom") settings.gazeZoom = value != "0";
            else if (key == "compact") settings.compact = value != "0";
            else if (key == "pose_filter") settings.poseFilter = value == "euro";
            else if (key == "euro_min_cutoff") settings.euroMinCutoffHz = std::clamp(ToFloat(value, settings.euroMinCutoffHz), 0.01f, 30.0f);
            else if (key == "euro_beta") settings.euroBeta = std::clamp(ToFloat(value, settings.euroBeta), 0.0f, 10.0f);
            else if (key == "gaze_dwell_ms") settings.gazeDwellMs = std::clamp(ToFloat(value, settings.gazeDwellMs), 0.0f, 3000.0f);
            else if (key == "gaze_release_ms") settings.gazeReleaseMs = std::clamp(ToFloat(value, settings.gazeReleaseMs), 0.0f, 3000.0f);
            else if (key == "cross_distance_m") settings.crossDistanceM = std::clamp(ToFloat(value, settings.crossDistanceM), 0.3f, 5.0f);
        } else if (parts.size() >= 7 && parts[0] == "panel") {
            auto panel = std::make_unique<Panel>();
            panel->exe = FromUtf8(parts[1]);
            panel->title = FromUtf8(parts[2]);
            panel->yawDeg = std::clamp(ToFloat(parts[3], 0.0f), -180.0f, 180.0f);
            panel->pitchDeg = std::clamp(ToFloat(parts[4], kRowPitchDeg), -80.0f, 80.0f);
            panel->distanceM = std::clamp(ToFloat(parts[5], kRefDistanceM), kMinDistanceM, kMaxDistanceM);
            panel->scale = std::clamp(ToFloat(parts[6], 1.0f), 0.1f, 4.0f);
            if (parts.size() >= 8) panel->zoomFactor = std::clamp(ToFloat(parts[7], 1.6f), 1.0f, 8.0f);
            panels.push_back(std::move(panel));
        }
    }
    return true;
}

bool SaveDesk(const std::wstring& path, const DeskSettings& settings, const PanelList& panels)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    char number[64];
    auto put = [&](const char* key, float value) {
        std::snprintf(number, sizeof(number), "%.3f", value);
        file << "setting\t" << key << '\t' << number << '\n';
    };
    file << "setting\tmode\t" << ToUtf8(settings.mode) << '\n';
    put("focal_px", settings.focalPx);
    put("ipd_mm", settings.ipdMm);
    put("prediction_ms", settings.predictionMs);
    put("distance_m", settings.distanceM);
    file << "setting\tgaze_outline\t" << (settings.gazeOutline ? 1 : 0) << '\n';
    file << "setting\tmipmaps\t" << (settings.mipmaps ? 1 : 0) << '\n';
    put("gap_yaw", settings.gapYawDeg);
    put("gap_pitch", settings.gapPitchDeg);
    put("gap_width", settings.gapWidthDeg);
    put("gap_height", settings.gapHeightDeg);
    put("gap_distance_m", settings.gapDistanceM);
    file << "setting\tgap_always\t" << (settings.gapAlways ? 1 : 0) << '\n';
    file << "setting\tcamera\t" << (settings.haveCamera ? 1 : 0) << '\n';
    put("camera_yaw", settings.cameraYawDeg);
    put("camera_pitch", settings.cameraPitchDeg);
    put("camera_gap", settings.cameraGapDeg);
    file << "setting\tcamera_gap_only\t" << (settings.cameraGapOnly ? 1 : 0) << '\n';
    file << "setting\ttutorial_seen\t" << (settings.tutorialSeen ? 1 : 0) << '\n';
    file << "setting\tgaze_zoom\t" << (settings.gazeZoom ? 1 : 0) << '\n';
    file << "setting\tcompact\t" << (settings.compact ? 1 : 0) << '\n';
    file << "setting\tpose_filter\t" << (settings.poseFilter ? "euro" : "off") << '\n';
    put("euro_min_cutoff", settings.euroMinCutoffHz);
    put("euro_beta", settings.euroBeta);
    put("gaze_dwell_ms", settings.gazeDwellMs);
    put("gaze_release_ms", settings.gazeReleaseMs);
    put("cross_distance_m", settings.crossDistanceM);
    for (const auto& panel : panels) {
        file << "panel\t" << ToUtf8(Clean(panel->exe)) << '\t' << ToUtf8(Clean(panel->title));
        for (float value : { panel->yawDeg, panel->pitchDeg, panel->distanceM, panel->scale, panel->zoomFactor }) {
            std::snprintf(number, sizeof(number), "%.3f", value);
            file << '\t' << number;
        }
        file << '\n';
    }
    return true;
}
