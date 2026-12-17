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
- **Immediate Next Step:** Ask the user how compact mode, push-aside and layout cycling feel in the glasses, then pick up T-001.- **Gotchas / Constraints:**
  - Rokid Max / Max 2 hardware tests require physical glasses connected over USB + DisplayPort; use `DepthTetherDesk --preview` or `--snapshot` when testing without hardware.
  - Do not overwrite user's uncommitted `DepthTetherDesk/` work; inspect `git status` before making commits.
  - Commit or push only when the user asks.
  - If the user's DepthTetherDesk.exe is running, the build can't overwrite it: ask before closing it, or build to another folder with `/p:OutDir=...`.
  - Snapshot tests that launch Desk save `%APPDATA%\DepthTether\desk.txt` on exit: back it up first and restore it after.
  - In Win32 code, `small` and `far` are macros: don't use them as names.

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
| 2026-12-17 | Claude Opus 5.5 | Any available | Committed DepthTether Desk (compact mode, push-aside, layout cycling, reset), finished T-002 (Desk icon). Next: user feedback from the glasses, then T-001. |
