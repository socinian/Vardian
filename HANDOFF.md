# Multi-LLM Handoff & Task Queue

This file coordinates work across multiple LLMs (e.g., Claude, Gemini, Codex) when one model approaches a context, rate, or usage limit and another model adds tasks or takes over execution.

---

## Handoff Protocol

### 1. When an LLM is approaching its limit (Outgoing LLM)
Before stopping:
1. Update **Active Handoff State** with exact current progress, modified files, build/test status, and the single clearest next step.
2. Mark any completed tasks `[x]` and any partially completed tasks `[~]` in **Task Queue**, noting what remains.
3. Record any gotchas, assumptions, or unverified changes so the next LLM does not repeat dead ends.
4. Append a one-line summary to **Handoff Log**.

### 2. When another LLM is adding tasks (Task-Adding LLM)
When queuing work for an LLM that is *not* at its limit:
1. Add new entries under **Task Queue** with a unique ID (`T-001`, `T-002`, ...), priority (`P0`–`P3`), status `[ ]`, target files/area, and clear **Done when / Verification** criteria.
2. Do **not** overwrite the **Active Handoff State** from the outgoing LLM unless you are also taking over execution—only append to **Task Queue** (and optionally note dependencies).
3. Keep each task self-contained enough that an incoming LLM can execute it without reading the previous conversation transcript.

### 3. When a fresh LLM picks up work (Incoming LLM)
On startup:
1. Read **Active Handoff State**, **Workspace Snapshot**, and **Task Queue** in full.
2. Run `git status -sb` and `git diff --stat` to confirm the working tree matches what is recorded here.
3. Claim a task by changing its status from `[ ]` to `[~]` and adding your model name/session date.
4. Follow the task's verification steps before marking it `[x]`.

### Status Legend
- `[ ]` **Todo** — Ready for an available LLM to pick up
- `[~]` **In Progress** — Claimed or partially completed (check notes before resuming)
- `[x]` **Done** — Implemented and verified
- `[!]` **Blocked** — Needs user input, hardware testing, or an external dependency

---

## Workspace Snapshot

- **Repository:** DepthTether / Vardian (`f:\Users\futur\Documents\Unity Projects\Vardian`)
- **Branch:** `main`
- **Core Components:**
  - `DepthTether` (root) — Windows tray app; 3DoF head-tracked pixel-exact `BitBlt` viewport for Rokid Max / Max 2.
  - `DepthTetherDesk/` — D3D11 spatial window manager (`Windows.Graphics.Capture` + 3DoF tracking + Input View monitor gap + Teacher mode + Compact mode).
  - `RokidUnity/` — Unity package (`RokidTracking.dll` + stereo camera rig).
  - `RokidWeb/` — Chrome/Edge WebHID + Three.js stereo sample.
  - `docs/` — Research, architecture, and best-practices documentation.
- **Build Commands (Visual Studio 2022 Developer Prompt, Release | x64):**
  - Desktop app: `msbuild DepthTether.vcxproj /m /p:Configuration=Release /p:Platform=x64`
  - Desk app: `msbuild DepthTetherDesk\DepthTetherDesk.vcxproj /p:Configuration=Release /p:Platform=x64`
  - Offline visual verification for Desk: `DepthTetherDesk\bin\Release\DepthTetherDesk.exe --snapshot out.png [flags]` (see `DepthTetherDesk/README.md`).

---

## Active Handoff State

- **Last Updated:** 2026-12-17
- **Outgoing LLM:** Claude Opus 5.5 (Claude Code)
- **Reason for Handoff:** End of a work batch; nothing in progress.
- **Current Uncommitted Changes:** None. DepthTether Desk is committed (`88cb4c9`), and so is T-002 (the commit after it). Neither is pushed: push to `upstream` (simignite/Vardian) only when the user asks; `origin` refuses pushes.
- **Build / Test Status:** `DepthTether` and `DepthTetherDesk` build cleanly in Release | x64. Desk's newest features (compact mode with push-aside, Ctrl+Alt+N layout cycling, Reset everything recentering) were verified with `--snapshot` (`--compact`, `--look`, `--gap`) but **not yet tried in the glasses**.
- **Immediate Next Step:** Ask the user how compact mode, push-aside, layout cycling and Smooth text feel in the glasses. Then T-006 (crop title bars and borders). After that, T-007 needs the user wearing the glasses.- **Gotchas / Constraints:**
  - Rokid Max / Max 2 hardware tests require physical glasses connected over USB + DisplayPort; use `DepthTetherDesk --preview` or `--snapshot` when testing without hardware.
  - Do not overwrite user's uncommitted `DepthTetherDesk/` work; inspect `git status` before making commits.
  - Commit or push only when the user asks.
  - If the user's DepthTetherDesk.exe is running, the build can't overwrite it: ask before closing it, or build to another folder with `/p:OutDir=...`.
  - Snapshot tests that launch Desk save `%APPDATA%\DepthTether\desk.txt` on exit: back it up first and restore it after.
  - In Win32 code, `small` and `far` are macros: don't use them as names.

---

## Task Queue (For Available LLM)

### `[x]` T-001 — Review & prioritize 3DoF virtual monitor best-practices experiments
- **Priority:** P2
- **Added By:** User / Gemini (2026-12-16)
- **Target Area:** `docs/3dof-virtual-monitors-best-practices.md`, `DepthTetherDesk/`
- **Description:**
  Review the testable hypotheses in `docs/3dof-virtual-monitors-best-practices.md` (Section 3) against the current `DepthTetherDesk` implementation (`DeskLayout.cpp`, `DeskRenderer.cpp`, `DeskApp.cpp`), and pick the first batch of experiments to prototype (e.g., cylindrical/curved panels, One Euro Filter vs fixed smoothing, Smooth Follow mode with deadzone, or background contrast plate).
- **Done When / Verification:**
  - Selected experiments are broken down into concrete sub-tasks in this queue (or implemented behind a toggle/setting).
  - Any code changes build cleanly with `msbuild DepthTetherDesk\DepthTetherDesk.vcxproj /p:Configuration=Release /p:Platform=x64` and are visually verified via `--snapshot`.
- **Notes:** Hardware ergonomic evaluation requires the user with Rokid Max / Max 2 glasses.
- **Result (Claude Opus 5.5, 2026-12-17):** Reviewed E-01…E-13 against the code. Facts that shaped the choice: captured-window textures have **one mip level** (`WindowCapture.cpp`, `MipLevels = 1`) though the sampler is already 8x anisotropic, so compact mode's ~40% shrink aliases; Desk applies **no pose filtering** (fused pose + `prediction_ms` only; the "partial" in E-02 refers to the tray app); gaze zoom ends the **instant** gaze leaves a window (no look-away delay). First batch = T-003…T-006 (each verifiable without wearing the glasses), then one worn session T-007. Deferred: E-01 curved panels (Desk keeps windows ≤36° wide, where a flat panel's edges are only ~5% farther than its centre; revisit for ultrawide), E-03 smooth follow, E-07 sideview (compact mode covers much of it), E-13 named layouts (Ctrl+Alt+N already cycles mode presets; saved arrangements later). Rejected: E-11 dark backdrop — the Rokid display is additive, so it can only add light; a "dark" plate is transparent and a grey one lowers contrast.

### `[x]` T-002 — Use image-based icons on next compile for DepthTether and DepthTether Desk
- **Priority:** P1
- **Added By:** User / Gemini (2026-12-16)
- **Target Area:** `DepthTether.rc`, `DepthTether.vcxproj`, `DepthTetherDesk/`, `images/`
- **Description:**
  On the next compile, ensure both `DepthTether` and `DepthTetherDesk` use image-based icons (derived from the icon images in `images/`, such as `images/DepthTetherIcon*.png` or updated `.ico` / `.rc` resources) for their application executable, window, and tray icons rather than default or placeholder icons.
- **Done When / Verification:**
  - Both `DepthTether.vcxproj` and `DepthTetherDesk\DepthTetherDesk.vcxproj` embed and load the image-based icons.
  - Both projects compile cleanly in `Release | x64` via `msbuild`:
    - `msbuild DepthTether.vcxproj /m /p:Configuration=Release /p:Platform=x64`
    - `msbuild DepthTetherDesk\DepthTetherDesk.vcxproj /m /p:Configuration=Release /p:Platform=x64`
  - Built binaries/windows/tray icons display the expected image-based icons.
- **Result (Claude Opus 5.5, 2026-12-17):** DepthTether already embedded `DepthTether.ico` (16–256 px, built from `images/DepthTetherIcon*.png` in commit `0618c1e`) and loaded it at exact sizes for its windows and tray, so it needed no change. The `icon1.ico`/`icon2.ico`/`ico0000*.ico` resources are off-screen-cursor arrows drawn in the view, not app icons, and stay as they are. DepthTetherDesk now has `DepthTetherDesk.rc` + `DeskResource.h` embedding the same `..\DepthTether.ico`, and its control and output windows load it at the exact small/large sizes. Verified: both projects build; the icon Explorer shows for each exe is the glasses icon; Desk's window class icons are set, not the Windows default.
- **Notes:** Existing icon assets are in `images/` (`DepthTetherIcon.png`, `DepthTetherIcon16.png`, `DepthTetherIcon20.png`, `DepthTetherIcon32.png`, `DepthTetherIcon64.png`, `DepthTetherLogo.png`) and root `.ico` files (`DepthTether.ico`, `small.ico`, etc.). Verify whether `DepthTether.ico` needs regenerating from `images/DepthTetherIcon*.png` and add a `.rc` / icon resource to `DepthTetherDesk`.

### `[x]` T-003 — Mipmaps for captured windows (E-09)
- **Priority:** P1
- **Added By:** Claude Opus 5.5 (2026-12-17), from T-001
- **Target Area:** `DepthTetherDesk/WindowCapture.cpp` (texture creation ~line 167, copy ~line 181), `DeskRenderer.cpp` sampler
- **Description:** Compact mode draws windows at ~40% of their normal angular size and distant/angled windows are minified too, but the copied texture has one mip level, so small text shimmers when the head moves. Create the copy with a full mip chain (`MipLevels = 0`, `D3D11_RESOURCE_MISC_GENERATE_MIPS`, bind `SHADER_RESOURCE | RENDER_TARGET`) and call `GenerateMips` on its SRV after each new frame is copied. Keep the 8x anisotropic sampler (it already samples mips). Add a setting `mipmaps` (default on) so A/B is possible.
- **Done When / Verification:**
  - Builds in Release | x64.
  - `--snapshot … --windows 6 --compact` with mipmaps on vs. off: text in the shrunk windows is smoother (less stair-stepping, no moiré) when the two PNGs are compared at 200% zoom; full-size windows at 1:1 look identical.
  - Frame time with 6 live windows stays within 1 ms of before (log it).
- **Notes:** Only regenerate mips for windows that received a new frame.
- **Result (Claude Opus 5.5, 2026-12-17):** Captured textures now always have a full mip chain (`GENERATE_MIPS`, SRV + RT bind) with two views: all levels, or the top level only. The setting `mipmaps` (checkbox **Smooth text**, default on) picks the view, so toggling is instant. Mips are regenerated only when a window delivers a new frame, or for all windows when the setting is turned on. Verified: builds; `--snapshot … --compact --bench 200` saves `-nomips` from the same frames: without mips the ~5x-shrunk text breaks into sparse broken glyphs (aliasing), with mips it is evenly smoothed. Worst case (6 windows of up to 2560x1392, all regenerating every frame): **0.13 → 0.54 ms/frame** (this PC's GPU, GPU-synced). Finding: a 2560 px window at its normal 33° is drawn at ~1380 px, so it is minified ~1.85x and mips apply there too (0.7% of pixels differ, at text edges); a window at 1:1 or larger samples level 0 and is unchanged. Whether normal-size text looks softer with mips — and whether a LOD bias of −0.5 is better — is added to T-007.

### `[x]` T-004 — Gaze zoom: adjustable dwell and look-away delay (E-06)
- **Priority:** P1
- **Added By:** Claude Opus 5.5 (2026-12-17), from T-001
- **Target Area:** `DepthTetherDesk/DeskApp.cpp` (`Frame()`, dwell logic ~line 1771), `DeskLayout.h/.cpp` (settings load/save)
- **Description:** Gaze zoom starts after `kGazeZoomMs` (250 ms) but ends the moment gaze leaves the window. A zoomed window is larger than its gaze box was, and push-aside moves neighbours, so a glance across an edge can make it flicker. Add a look-away delay (`gaze_release_ms`, default 300) before un-zooming, and make the dwell a setting (`gaze_dwell_ms`, default 250). Hit-test the zoomed window at its zoomed size, so looking anywhere on it keeps it zoomed. Show both as small edit boxes next to the gaze-zoom checkbox.
- **Done When / Verification:**
  - Builds; values load/save in `desk.txt` (round-trip test with a backed-up `desk.txt`).
  - Add a test flag `--gaze-path "yaw,pitch,ms;…"` that feeds a scripted head path to the frame loop in snapshot mode and logs zoom start/end times; show that a 150 ms glance off the edge does not un-zoom with release 300 ms, and does with release 0.
- **Notes:** Leave the tuning (150/250/400 dwell; 150/300 release) to T-007.
- **Result (Claude Opus 5.5, 2026-12-17):** Gaze logic is now one function, `UpdateGaze(forward, now)`, used by frames and by the test. Settings `gaze_dwell_ms` (250) and `gaze_release_ms` (300), edit boxes on the gaze-zoom row; they round-trip through `desk.txt`. A window looked at for the dwell time zooms (another window looked at for the dwell time takes over); the zoomed one goes back only after gaze has been off it for the release time. Hit testing already used each window's drawn (zoomed, pushed-aside) geometry, so all of a zoomed window counts. Test: `--snapshot … --compact --gaze-path "0,-5,400;15,-5,500;0,50,150;0,-5,400;0,50,600"`. Release 300: zoom at 250 ms, held while looking where a neighbour used to be and through the 150 ms glance, off at 1750 ms (300 ms after looking away). Release 0: drops at 400 ms (the zoom is still growing, so the spot is briefly empty), the neighbour zooms at 650, and the glance drops it again: the flicker the delay prevents.

### `[x]` T-005 — One Euro filter on the head pose, with a jitter meter (E-02)
- **Priority:** P2
- **Added By:** Claude Opus 5.5 (2026-12-17), from T-001
- **Target Area:** `DepthTetherDesk/DeskApp.cpp` (`ReadPose()`), new `DeskFilter.h`, settings
- **Description:** Desk uses the fused pose directly. Add a One Euro filter (Casiez et al. 2012) on yaw/pitch/roll (handle yaw wrap) applied after prediction, behind a setting `pose_filter` = `off` | `euro` with `euro_min_cutoff` (Hz, default 1.0) and `euro_beta` (default 0.05). Add `--measure-jitter SECONDS`: with the glasses resting still on the desk, log the RMS and peak frame-to-frame angular change of the final pose, filter off vs. on.
- **Done When / Verification:**
  - Builds; with glasses connected and resting still, `--measure-jitter 10` shows lower RMS jitter with `euro` than `off` (record both numbers in the task).
  - Lag check: in the same run, a synthetic 90°/s step fed through the filter (unit-test style, no hardware) settles within 30 ms of the unfiltered pose.
- **Notes:** Perceived feel (shimmer vs. swim on 45° turns) is judged in T-007. Needs the glasses connected but not worn.
- **Result (Claude Opus 5.5, 2026-12-17):** `DeskFilter.h` (`OneEuroPose`) filters the forward/up vectors (no yaw-wrap or angle-convention issues), speed = angle the raw forward moved (atan2-based, precise at tiny angles). Applied in `ReadPose()` after prediction; reset on recenter and when tracking drops. Settings `pose_filter` (off|euro, **default off** until T-007), `euro_min_cutoff` (3.0), `euro_beta` (0.5); checkbox **Steady the picture** + two edits. `--measure-jitter SECONDS OUT [--euro HZ,BETA]` measured on the user's Rokid Max 2 resting on the desk, 60 Hz, 10 s:
  - raw, no prediction: RMS 0.0009°, peak 0.0023° (0.04 / 0.10 px)
  - **raw, with 30 ms prediction (as drawn): RMS 0.0058°, peak 0.0149° (0.24 / 0.62 px)** — prediction amplifies sensor noise ~6x; this is the shimmer source
  - One Euro 3 Hz / 0.5, with prediction: RMS 0.0011°, peak 0.0032° (0.05 / 0.13 px) — ~5x steadier
  - Synthetic turns (filter only): lag 9 ms at 30°/s, 3 ms at 90°/s, 2 ms at 180°/s; within 0.05° 17 ms after stopping; no overshoot.
  - Sweep: 1 Hz / 0.05 → 0.0004° RMS (14x) but 64 ms lag at 30°/s, 29 ms at 90°/s (cancels the prediction) and 400 ms to settle — too swimmy. 2/0.2 → 0.0008°, 20 ms at 30°/s. 5/1 → 0.0017°, 5 ms. 8/1 → 0.0022°, 4 ms.
  - The original "settles within 30 ms at 90°/s" criterion: met by 3/0.5 (3 ms lag, 17 ms settle), not by the first-guess 1/0.05.

### `[ ]` T-006 — Crop title bars and borders (E-10)
- **Priority:** P2
- **Added By:** Claude Opus 5.5 (2026-12-17), from T-001
- **Target Area:** `DepthTetherDesk/WindowCapture.cpp`, `DeskApp.cpp` (`MakeQuads`, panel UVs), `DeskLayout.h` (per-panel `crop`), control window
- **Description:** In compact mode a 13° box spends a large share on title bar and frame. Add a per-window "Crop to content" option (default off; a global default checkbox too) that shows only the client area: compute it from `GetClientRect` + `ClientToScreen` relative to `DWMWA_EXTENDED_FRAME_BOUNDS`, and draw that UV sub-rectangle at the matching aspect. Save it per panel in `desk.txt` (backward-compatible extra field). Gaze/hit-test and Input View slide must use the cropped size.
- **Done When / Verification:**
  - Builds; `--snapshot … --windows 6 --crop` shows File Explorer and Notepad-style windows without title bars, and Chrome/Electron windows (which draw their own title bars) are unchanged in size apart from the frame.
  - `desk.txt` written by the old build still loads.

### `[ ]` T-007 — Worn test session: tuning batch (E-04, E-06, E-12, E-08)
- **Priority:** P2
- **Added By:** Claude Opus 5.5 (2026-12-17), from T-001
- **Target Area:** user session with Rokid Max / Max 2; results in `docs/experiments/2026-12-<day>.md`
- **Description:** After T-003…T-005 land, one session following section 4 of `docs/3dof-virtual-monitors-best-practices.md` (fixed lighting, cable clipped, OS scale fixed, standard content: code editor, web page, terminal). 5-minute A/B blocks: Smooth text (mipmaps) on/off, in compact mode and on normal-size wide windows, noting shimmer vs. softness (E-09; if softness bothers, try a mip LOD bias of −0.5); Steady the picture off/on (3 Hz/0.5, and 2 Hz/0.2 if text still shimmers) and `prediction_ms` 0/15/25/35/45 (E-02, E-04; prediction is what amplifies the noise, so a lower prediction with the filter on may be best); gaze dwell 150/250/400 and release 150/300 (E-06); Input View slide as is (E-12). Then a 30-minute compact-mode work block in 2D mono, and if time allows 30 minutes in Full SBS at 3 m (E-08).
- **Done When / Verification:** Results logged in the dated file and in section 3's status column; winning values become the defaults in a follow-up task.
- **Notes:** Blocked on the user wearing the glasses — mark `[!]` until scheduled.
<!--
### Template for Adding New Tasks

### `[ ]` T-XXX — Short imperative title
- **Priority:** P0 | P1 | P2 | P3
- **Added By:** <LLM name / User> (YYYY-MM-DD)
- **Target Area:** <files or directories>
- **Description:**
  Clear, self-contained description of what to do and why.
- **Done When / Verification:**
  - Exact build command, test, or snapshot check that proves completion.
- **Notes:** Any constraints, edge cases, or dependencies on other tasks.
-->

---

## Handoff Log

| Date | From LLM | To LLM | Summary |
| --- | --- | --- | --- |
| 2026-12-16 | Gemini | Any available | Initialized `HANDOFF.md` protocol, workspace snapshot, and starter task `T-001`. |
| 2026-12-17 | Claude Opus 5.5 | Any available | T-005 done: One Euro pose filter (default off, 3 Hz/0.5) and `--measure-jitter`; on hardware 5x less drawn jitter, 9 ms lag at 30 deg/s; uncommitted. |
| 2026-12-17 | Claude Opus 5.5 | Any available | T-004 done: gaze dwell/release settings (250/300 ms) and `--gaze-path` test; committed 02d5ed6. |
| 2026-12-17 | Claude Opus 5.5 | Any available | T-003 done: mipmaps for captured windows (Smooth text, default on), +0.4 ms worst case; committed 5339350. |
| 2026-12-17 | Claude Opus 5.5 | Any available | T-001 planned: added T-003 mipmaps, T-004 gaze dwell/release, T-005 One Euro filter, T-006 crop, T-007 worn session; E-11 rejected, E-01/03/07/13 deferred. |
| 2026-12-17 | Claude Opus 5.5 | Any available | Committed DepthTether Desk (compact mode, push-aside, layout cycling, reset), finished T-002 (Desk icon). Next: user feedback from the glasses, then T-001. |
