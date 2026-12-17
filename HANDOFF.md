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

- **Last Updated:** 2026-12-16
- **Outgoing LLM:** _None (handoff file initialized)_
- **Reason for Handoff:** Initial setup of multi-LLM handoff file.
- **Current Uncommitted Changes (at initialization):**
  - Modified: `.gitignore`, `DepthTether.sln`, `NOTICE.md`, `README.md`, `RokidUnity/Native/RokidTrackingApi.h`
  - Untracked: `DepthTetherDesk/`, `HANDOFF.md`, `docs/3dof-virtual-monitors-best-practices.md`
- **Build / Test Status:** Not re-built during documentation initialization.
- **Immediate Next Step:** Pick the highest-priority `[ ]` task from **Task Queue** below, or wait for the user / another LLM to add tasks.
- **Gotchas / Constraints:**
  - Rokid Max / Max 2 hardware tests require physical glasses connected over USB + DisplayPort; use `DepthTetherDesk --preview` or `--snapshot` when testing without hardware.
  - Do not overwrite user's uncommitted `DepthTetherDesk/` work; inspect `git status` before making commits.

---

## Task Queue (For Available LLM)

### `[ ]` T-001 — Review & prioritize 3DoF virtual monitor best-practices experiments
- **Priority:** P2
- **Added By:** User / Gemini (2026-12-16)
- **Target Area:** `docs/3dof-virtual-monitors-best-practices.md`, `DepthTetherDesk/`
- **Description:**
  Review the testable hypotheses in `docs/3dof-virtual-monitors-best-practices.md` (Section 3) against the current `DepthTetherDesk` implementation (`DeskLayout.cpp`, `DeskRenderer.cpp`, `DeskApp.cpp`), and pick the first batch of experiments to prototype (e.g., cylindrical/curved panels, One Euro Filter vs fixed smoothing, Smooth Follow mode with deadzone, or background contrast plate).
- **Done When / Verification:**
  - Selected experiments are broken down into concrete sub-tasks in this queue (or implemented behind a toggle/setting).
  - Any code changes build cleanly with `msbuild DepthTetherDesk\DepthTetherDesk.vcxproj /p:Configuration=Release /p:Platform=x64` and are visually verified via `--snapshot`.
- **Notes:** Hardware ergonomic evaluation requires the user with Rokid Max / Max 2 glasses.

### `[ ]` T-002 — Use image-based icons on next compile for DepthTether and DepthTether Desk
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
- **Notes:** Existing icon assets are in `images/` (`DepthTetherIcon.png`, `DepthTetherIcon16.png`, `DepthTetherIcon20.png`, `DepthTetherIcon32.png`, `DepthTetherIcon64.png`, `DepthTetherLogo.png`) and root `.ico` files (`DepthTether.ico`, `small.ico`, etc.). Verify whether `DepthTether.ico` needs regenerating from `images/DepthTetherIcon*.png` and add a `.rc` / icon resource to `DepthTetherDesk`.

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
