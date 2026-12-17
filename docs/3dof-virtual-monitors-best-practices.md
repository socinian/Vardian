# 3DoF Virtual Monitors in 3D Space: Industry & Academic Best Practices

This document compiles established best practices for **3DoF virtual monitor workstations** from commercial/open-source spatial display products and peer-reviewed HCI/XR academic research. It ends with a **testable experiment matrix** tailored for evaluating and evolving **DepthTether** and **DepthTether Desk** (Rokid Max / Max 2).

---

## 1. Industry Product Best Practices

Companies shipping 3DoF AR glasses software and spatial virtual-desktop products have converged on several practical patterns to work around limited field of view (45°–57° on birdbath/micro-OLED glasses), fixed focal planes, IMU yaw drift, and angular-resolution (PPD) limits.

### 1.1 Tracking & Anchoring Modes
*Sources: XREAL (Nebula, Beam / Beam Pro, X1), VITURE (SpaceWalker), Rokid (AR Lite / YodaOS-Master), Breezy Desktop, Microsoft Mixed Reality, Apple visionOS*

| Pattern | What Products Do | Why It Matters |
| --- | --- | --- |
| **World/Body Anchor (3DoF Pinning)** | Default for stationary desk work (XREAL Body Anchor, VITURE Pin, DepthTether Room/Desk mode). Screens stay fixed in yaw/pitch/roll around the user. | Encourages natural head turns instead of fatiguing extreme eye glances; supports spatial memory. Apple visionOS HIG explicitly warns against head-locking productivity windows because it feels confining and causes fatigue. |
| **Smooth Follow (Damped Lazy Follow)** | Used by XREAL Beam/X1, VITURE SpaceWalker, and Breezy Desktop for transit (trains, planes, reclining) or casual viewing. Display glides behind head motion with damping and a configurable angular deadzone. | Prevents severe vestibulo-ocular conflict when the user's vehicle/body turns. Also absorbs subconscious micro-head-bobbing when the user doesn't want a rigidly pinned workspace. |
| **Sideview / Minimap Mode** | XREAL Beam and Breezy Desktop offer a one-key shrink-to-corner mode (keeping one small window in a peripheral corner while clearing the center view). | Lets the user keep reference content visible while interacting with the physical world (people, keyboard, notes) without removing the glasses. |
| **Low-Friction One-Key Recenter** | Universal across XREAL, VITURE, Rokid, Breezy Desktop, and DepthTether (`Ctrl+Alt+R`). | 3DoF IMUs without magnetometers inevitably accumulate yaw drift; recentering must be instant, global, and muscle-memory accessible. |
| **Roll / Horizon Locking** | Keeping virtual monitors upright relative to gravity (or softly damping roll) rather than rigidly rolling with every slight head tilt. | Natural head tilts during reading feel jarring if text tilts opposite the eyes; gravity-aligned horizon keeps text lines horizontal. |

### 1.2 Display Geometry, Curvature & Layout
*Sources: Apple Mac Virtual Display (visionOS), Meta Horizon Workrooms / Virtual Desktop, Immersed, VITURE SpaceWalker, XREAL Ultrawide*

- **Curved / Cylindrical Arcs for Wide Layouts:**
  - Immersed, Virtual Desktop, Apple's ultrawide Mac Virtual Display, and XREAL's 32:9 mode curve wide screens around the user at a constant radius.
  - Flat panels spanning wide horizontal angles suffer from perspective foreshortening, edge blur (especially near birdbath lens edges), and varying viewing distance across the screen.
- **Horizontal Spread Over Vertical Stacking:**
  - Multi-monitor presets (VITURE SpaceWalker triple/ultrawide, Immersed 3–5 screens, Meta Workrooms) strongly favor a horizontal arc.
  - Vertical stacking is kept shallow (secondary reference windows only) because pitching the neck up/down causes faster strain than horizontal yaw.
- **Physical Desk / Monitor Passthrough Portals:**
  - Meta Workrooms and Immersed cut out a passthrough portal over the physical keyboard/desk.
  - On optical see-through glasses (Rokid/XREAL/VITURE), **pure black is transparent**, enabling a clean cutout over the physical monitor/keyboard (as in DepthTether Desk's **Input View / monitor gap**).
- **Layout Presets:**
  - VITURE SpaceWalker and Immersed ship named presets (e.g., Ultrawide, Triple Side-by-Side, Coding/Vertical + Main, Stacked) rather than forcing manual placement from scratch.

### 1.3 Sharpness, Resolution & Latency
*Sources: XREAL, VITURE, Meta, Apple visionOS, Breezy Desktop*

- **Respect Pixels Per Degree (PPD) & 1:1 Pixel Mapping:**
  - Text readability is governed by **PPD**, not raw desktop resolution:
    - `< 20 PPD`: Screen-door / illegible small text.
    - `30–35 PPD`: Minimum productivity inflection point (Quest 3 ~25–30 PPD, Vision Pro ~34–40 PPD).
    - `~44–49 PPD`: Current 1080p ~46°–50° birdbath AR glasses (Rokid Max/Max 2, XREAL Air/One, VITURE Pro) — **1:1 pixel mapping** is sharp, but downsampling a 4K window into a small angular footprint destroys text hinting.
    - `50+ PPD`: Approaches physical monitor clarity.
  - **Best practice:** Scale OS UI up (125%–150%), use dark mode / high contrast on micro-OLED panels (reduces stray light/glare and preserves optical transparency), and avoid shrinking dense text below ~70% of 1:1 pixel scale.
- **Minimize Motion-to-Photon (M2P) Latency & Judder:**
  - XREAL's dedicated X1 coprocessor targets ~3 ms M2P latency for 3DoF anchoring; PC-side software (Virtual Desktop, Breezy, DepthTether Desk) relies on **late pose latching**, **single-frame-in-flight swap chains**, **angular velocity prediction (typically 15–40 ms)**, and high refresh rates (90–120 Hz) to prevent text shimmer/judder during head turns.
- **Deadzone & Jitter Suppression:**
  - Pulse-induced micro-tremor and IMU noise cause subtle shimmering of thin 1-pixel font stems, rapidly triggering eye fatigue. Breezy Desktop and DepthTether use configurable deadzones and smoothing filters to lock the image still when the head is stationary.

---

## 2. Academic Research Best Practices

Peer-reviewed HCI and XR research (IEEE VR, CHI, UIST, IEEE TVCG) provides quantitative ergonomic boundaries and behavioral findings for virtual workstations.

### 2.1 Hybrid Physical + Virtual Workstations
- **Pavanatto et al. (Virginia Tech, IEEE VR 2021 / 2024 — *"Do We Still Need Physical Monitors?"*):**
  - **Finding:** Pure virtual monitors offer unmatched portability and spatial flexibility, but still trail physical monitors in text clarity, FoV, and speed for dense reading/coding.
  - **Best Practice:** A **hybrid workstation**—keeping a high-clarity physical primary monitor (or laptop) for active typing/reading while surrounding it with virtual peripheral monitors—achieves the best balance of productivity and comfort.
  - **Canvas vs. Discrete Monitors:** A continuous single canvas reduces wasted space and total head rotation, while discrete monitors leverage familiar OS window-snapping and clear visual boundaries.

### 2.2 The "Personal Cockpit" & Spatial Memory
- **Ens et al. (UIST 2014 — *"The Personal Cockpit"*):**
  - **Finding:** Arranging virtual windows in a body-centered semi-circular cockpit around the user outperforms head-locked UIs and single-window switching by leveraging human **spatial memory** (spatial constancy).
  - **Best Practice:** Keep windows at consistent, predictable angular locations so users can glance to them from muscle memory instead of searching or Alt-Tabbing.

### 2.3 Cross-Device & Long-Duration Ergonomics
- **Biener et al. (IEEE VR 2020 — *"Breaking the Screen"*; IEEE VR 2022 — *"Quantifying the Effects of Working in VR for One Week"*):**
  - **Finding:** Extended virtual workstation use increases neck strain, eye strain, and simulator sickness (VRISE) if transitions between physical input devices (keyboard/mouse/laptop) and virtual displays introduce friction or spatial mismatch.
  - **Best Practice:** Minimize friction when moving focus/pointers across the physical-to-virtual boundary; provide clear visual continuity (e.g., animated window transitions or cursor-follow cues) so the user never loses track of where input is going.

### 2.4 Ergonomic Angular Zones & Curvature
- **Head/Neck & Gaze Comfort Envelopes (ISO 9241 / Microsoft MR / Apple visionOS / HCI literature):**
  - **Natural Resting Gaze:** ~10°–15° below horizontal eye level. Primary work content should sit at or slightly below the horizon (0° to −15°).
  - **Comfortable Vertical Zone:** `+15°` above horizon to `-20°` (max `-35°`) below horizon. Looking upward fatigues the neck significantly faster than looking slightly downward.
  - **Comfortable Horizontal Zone:** `±30°` for frequent glances (minimal neck turn); `±45°–60°` for secondary reference windows; beyond `±60°` requires torso/chair rotation and should be avoided for active work.
- **Curvature & the Empirical Horopter:**
  - Studies comparing flat vs. curved virtual displays show that curving wide displays along a cylinder/sphere centered on the user aligns with the **empirical horopter** (perceived equidistance), improving visual search speed and reducing edge distortion and accommodation shifts.
- **Limited FoV & "Snow-Globe" Effect (McGill et al., Pavanatto et al.):**
  - Narrow-FoV glasses force users to substitute **head turns** for **eye glances**. Wide layouts that work on a 110° VR headset cause excessive neck movement on a 46°–50° AR headset unless windows are either compactly clustered, curved closer to center, or brought forward on demand (e.g., gaze-dwell zoom / compact mode).

### 2.5 Depth, Vergence-Accommodation Conflict (VAC) & Text Acuity
- **Vergence-Accommodation Conflict (VAC):**
  - Birdbath AR glasses focus light at a fixed virtual focal plane (typically **2–6 m**; Rokid Max / Max 2 is ~6 m).
  - In **3D stereo (SBS)** mode, placing panels much closer than ~1.5–2 m forces the eyes to converge near while accommodating far, causing rapid eye strain (asthenopia).
  - **Best Practice:** Keep default stereo panels at **2.0–4.0 m** (or matched to the optical focal plane) and keep close-up zoom (< 1.2 m) brief. In **2D mono** mode, convergence stays at the optical plane and distance only controls angular scale.
- **Visual Angle for Text & Targets:**
  - Comfortable body text generally requires character heights of at least **0.3°–0.5°** visual angle; interactive/gaze targets should subtend at least **0.5°–1.0°** (or larger for 3DoF head-gaze selection without eye tracking).
  - Users systematically misjudge distances beyond ~1 m in XR; consistent angular sizing matters more than nominal meters.

### 2.6 Signal Filtering & Motion-to-Photon Latency
- **Velocity-Adaptive Filtering (Casiez et al., CHI 2012 — *1€ / One Euro Filter*):**
  - Fixed low-pass filters force a trade-off between **jitter when still** and **lag when turning quickly**.
  - The **One Euro Filter** adapts its cutoff frequency to angular velocity: heavy smoothing at low speeds (rock-steady text when reading) and minimal lag during fast head turns (no swimmy feeling).
- **3DoF Drift & Micro-Jitter:**
  - Without optical SLAM (6DoF) or a reliable indoor magnetometer, gyro bias drifts slowly over minutes. Continuous stationary bias re-estimation (when angular velocity stays below a threshold) plus effortless recentering is the standard software mitigation.

---

## 3. Testable Best Practices & Experiment Matrix (For DepthTether / DepthTether Desk)

The table below translates the industry and academic findings above into concrete experiments to test in **DepthTether** / **DepthTether Desk**.

### Status Key
- `[ ]` Untested
- `[~]` In Testing
- `[x]` Verified / Adopted
- `[-]` Rejected (worse on Rokid hardware)

| ID | Category | Best Practice / Hypothesis to Test | Already in Desk? | Variables / Variants to Test | Success Metric (User + Objective) | Status |
| --- | --- | --- | --- | --- | --- | --- |
| **E-01** | Geometry | **Cylindrical curved panels** reduce edge softness and feel more natural than flat quads on wide/off-center windows. | No (flat quads on sphere) | Flat vs. cylindrical curvature (radius = panel distance, e.g., 3.0 m) on wide (>30°) and side panels. | Subjective edge text sharpness; preference rating; GPU cost delta. | `[ ]` |
| **E-02** | Tracking | **One Euro Filter** eliminates stationary text micro-jitter better than fixed smoothing + hard deadzone without adding turn lag. | Yes, optional (**Steady the picture**, One Euro after prediction — T-005) | Fixed exponential smoothing vs. One Euro Filter (`minCutoff` 0.5–2.0 Hz, `beta` 0.01–0.1). | Perceived text shimmer while reading; perceived swim/lag on quick 45° head turns. | `[~]` T-005 built; resting glasses: drawn jitter 0.24 → 0.05 px RMS (30 ms prediction is the noise source), lag 9 ms at 30°/s; feel judged in T-007 |
| **E-03** | Tracking | **Smooth Follow mode** (damped body-relative follow + deadzone) improves comfort when leaning back, reclining, or in transit. | No (world-anchored only) | Rigid 3DoF anchor vs. Smooth Follow with deadzone (`2°`, `5°`, `8°`) and damping time constant (`0.15s`, `0.3s`, `0.5s`). | Motion comfort in non-desk posture; readability during subtle head movement. | `[ ]` |
| **E-04** | Tracking | **Prediction lead time tuning** minimizes perceived text swim/judder during head turns without overshoot on stop. | Yes (`prediction_ms`) | `0 ms`, `15 ms`, `25 ms`, `35 ms`, `45 ms` at 60 Hz vs. 120 Hz. | Perceived "world-stickiness" during 30°/s–90°/s head turns; overshoot on sudden stop. | `[ ]` |
| **E-05** | Layout | **Horizontal arc vs. top/bottom bands around monitor gap** — compare neck fatigue over 30–60 min sessions. | Yes (above -> below -> beside) | Current default (above/below first) vs. horizontal-first arc (`±25°`–`±55°`, pitch `-5°` to `+5°`). | Neck strain rating after 30 min; glance speed to secondary windows. | `[ ]` |
| **E-06** | Layout | **Compact mode + gaze-dwell expand** reduces head movement on ~50° FoV glasses without hurting comprehension. | Yes (13°×8.5°; dwell 250 ms and look-away 300 ms, both adjustable — T-004) | Dwell times (`150 ms`, `250 ms`, `400 ms`) and shrink hysteresis (`150 ms`, `300 ms` look-away delay) to prevent accidental flickering. | Accidental triggers per 10 min; perceived responsiveness; neck movement reduction. | `[~]` T-004 built (scripted path: no flicker with 300 ms release); values tuned in T-007 |
| **E-07** | Layout | **Sideview / Minimap corner mode** is useful when working primarily on the physical monitor with one reference window. | No | Toggleable single-window corner pin (head-locked or lazy-follow, ~15°×10° in top-right/bottom-right). | Usefulness during coding/reading on physical monitor; obtrusiveness. | `[ ]` |
| **E-08** | Optics / VAC | **Stereo (Full SBS) depth comfort** vs. **2D Mono** for 1+ hour work sessions. | Yes (2D & Full SBS, 3 m default) | 2D Mono vs. Full SBS at `2.0 m`, `3.0 m`, `4.5 m`, `6.0 m`; plus Gaze Zoom depth (`1.2 m` vs `1.8 m` vs angular scale-only in SBS). | Eye strain / asthenopia after 45 min; depth clarity; double-vision incidents. | `[ ]` |
| **E-09** | Readability | **Angular scale & sharpening** — test 1:1 pixel mapping vs. slight supersampling / anisotropic / mipmap filtering on tilted panels. | Yes: 8x anisotropic + mipmaps (**Smooth text**, T-003) | Linear vs. anisotropic (`4x`/`8x`) vs. subtle CAS/sharpening shader on captured window textures at 70%, 85%, 100%, 115% scale. | Small-font (9–10 pt) legibility on off-center and scaled panels; shimmer/aliasing artifacts. | `[~]` T-003 built (snapshot: aliasing gone, +0.4 ms worst case); feel judged in T-007 |
| **E-10** | Readability | **Per-window title-bar / chrome cropping** increases useful content area within the limited ~50° FoV. | No | Uncropped window vs. cropped title bar/borders (manual or preset crop) in compact & normal modes. | Usable content area per degree of FoV; visual clutter rating. | `[ ]` T-006 |
| **E-11** | Readability | **Subtle dark backdrop / vignette behind floating windows** improves text contrast over bright real-world backgrounds. | No (black = transparent) | Pure window vs. soft dark translucent border/halo (or dimmable backdrop card) behind active window. | Legibility in brightly lit rooms; loss of room awareness. | `[-]` Additive display: black adds nothing and grey lowers contrast, so it cannot darken the room behind a window |
| **E-12** | Interaction | **Input View transition speed & cueing** minimizes disorientation when switching between floating windows and the physical monitor. | Yes (`Ctrl+Alt+I` slide) | Slide duration (`150 ms`, `250 ms`, `400 ms`) and pause-at-monitor duration; instant focus vs. animated fly-in. | Time to locate cursor & begin typing; subjective smoothness. | `[ ]` |
| **E-13** | Workflow | **Named layout profiles** (e.g., Coding, Teaching, Research, Video) reduce setup friction across tasks. | Partial (Ctrl+Alt+N cycles mode presets; arrangements are a single `desk.txt`) | 2–4 switchable saved layouts with hotkey/UI picker. | Setup time when switching tasks; frequency of manual window rearrangement. | `[ ]` |

---

## 4. Suggested Test Protocol (For Future Hardware Sessions)

To get reliable, comparable results when testing items from Section 3 on Rokid Max / Max 2:

1. **Control the baseline:** Fix room lighting, glasses nose-pad fit, cable clip (clip USB-C to shirt collar to eliminate asymmetric temple pull), and OS scaling (e.g., 125% or 150%) before comparing two variants.
2. **Use standardized test content:** Include a dense code editor (10–11 pt monospace), a documentation/web page, and a chat/terminal window.
3. **A/B in short blocks, validate in long blocks:**
   - **5-minute A/B** for visual sharpness, latency, and filter feel (`E-01`, `E-02`, `E-04`, `E-09`).
   - **30–45 minute real work block** for ergonomics, neck fatigue, and VAC (`E-03`, `E-05`, `E-06`, `E-08`).
4. **Log results directly in the table above** (or in a dated `docs/experiments/` log) and update `HANDOFF.md` with follow-up implementation tasks.

---

## 5. Key References

### Academic Literature
- **Pavanatto, L. et al.** (2021, 2024). *Do We Still Need Physical Monitors? An Evaluation of the Usability of AR Virtual Monitors for Productivity Work* (IEEE VR) and follow-up hybrid physical/virtual workstation studies (Virginia Tech).
- **Ens, B. et al.** (2014). *The Personal Cockpit: A Spatial Interface for Effective Task Switching on Head-Worn Displays* (ACM UIST).
- **Biener, V. et al.** (2020, 2022). *Breaking the Screen: Interaction Across Touchscreen and Head-Mounted Display* & *Quantifying the Effects of Working in VR for One Week* (IEEE VR / IEEE TVCG).
- **McGill, M. et al. / Medeiros, D. et al.** (CHI / IEEE TVCG). *Expanding the Bounds of Seated Virtual Workspaces* & mobile/passenger XR workstation ergonomics.
- **Casiez, G., Roussel, N., & Vogel, D.** (2012). *1€ Filter: A Simple Speed-Based Low-Pass Filter for Noisy Input in Interactive Systems* (ACM CHI).

### Industry & Platform Guidelines
- **Apple** — *visionOS Human Interface Guidelines* (Spatial Layout, Ergonomics, Typography, Mac Virtual Display).
- **Microsoft** — *Mixed Reality Design Guidelines* (Comfort, Field of View, Billboarding & Tag-Along, Hologram Stability).
- **Meta** — *Horizon OS / Quest Spatial UI & Workrooms Guidelines* (PPD, Curved Panels, Passthrough Desk Portals).
- **XREAL** (Nebula / Beam / X1), **VITURE** (SpaceWalker), **Rokid** (Max / Max 2 / AR Lite), and **Breezy Desktop** (open-source Linux XR virtual display) — practical 3DoF anchoring, smooth follow, deadzone, and drift mitigation patterns.
