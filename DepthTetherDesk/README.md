# <img src="../RokidWeb/icon-64.png" alt="" width="32" height="32"> DepthTether Desk

Your PC's windows float around you in Rokid Max / Max 2 glasses, fixed in the room: turn your head and they stay put, like monitors arranged around your chair. Pick which windows to show, then place each one left or right, up or down, nearer or farther, larger or smaller.

The real windows stay where they are. Keep them on your main screen and use them there with the mouse and keyboard as usual. The glasses show a live copy of each one, updated as it changes. When it's time to type or click, **Input View** clears a gap in the glasses where you see your real monitor, and brings the window you were looking at to the front there.

## How it works

1. **Capture.** Each chosen window is captured live with Windows.Graphics.Capture, the API behind the Snipping Tool's window recording. Windows keep drawing normally, and covered windows still update.
2. **Tracking.** The glasses' motion sensor is read directly. This is the same 3DoF tracking as DepthTether and `RokidTracking.dll`, compiled into the app.
3. **Rendering.** Direct3D 11 draws each window as a flat panel in a 3D scene around you. The output goes to a borderless, always-on-top window covering the glasses' display: in 2D, or one picture per eye in side-by-side 3D. The swap chain keeps one frame in flight, and the head pose is read as late as possible with prediction.

Moving the real windows around instead (what DepthTether does with the whole desktop) can't give depth, scaling, curved layouts or smooth motion. Moving windows 60 times a second makes them jitter and makes apps repaint. Drawing captured copies avoids all of that.

## Build and run

Open `DepthTetherDesk\DepthTetherDesk.vcxproj` in Visual Studio 2022 and build **Release | x64**, or from a Developer prompt:

```powershell
msbuild DepthTetherDesk\DepthTetherDesk.vcxproj /p:Configuration=Release /p:Platform=x64
```

Run `DepthTetherDesk\bin\Release\DepthTetherDesk.exe`. It needs Windows 10 version 2004 or later; on Windows 11, the yellow "being captured" border can be switched off. If DepthTether is running, Desk closes it first, as if you chose **Exit** in its tray menu: both apps use the glasses and cover their display.

**New here? Press Ctrl+Alt+T** (or **Tutorial**) for a guided tour in the glasses: one card per feature, shown in the clear area over your monitor. Each step moves on when you've practised it; Ctrl+Alt+T skips a step.

1. Plug in the glasses: the USB cable for the sensor, and video. The app finds the glasses' display and opens on it by itself; otherwise click **Show on glasses**.
2. In the list, **tick the windows** you want. New windows go into a band **just above the monitor gap**, then a band **just below it**, made smaller if needed (at most 18° tall above, 14° below, and not below 50% size). The **monitor gap** is the area over your real monitor, assumed 48° wide and 28° tall just below eye level until you set it up. When both bands are full, windows go to the free spot nearest straight ahead, beside the gap. They always keep clear of each other, the gap, and the camera in teacher mode.
3. Look straight ahead and press **Ctrl+Alt+R** to recenter.
4. Click a ticked window in the list to place it with the sliders (**Left / right**, **Down / up**, **Distance**, **Size**), or place it with your head: look at it, press **Ctrl+Alt+M**, turn to where you want it, and press **Ctrl+Alt+M** again.

5. Set up the **monitor gap** once (see Input View below), so you can see your real monitor through the glasses when you need it.

**Preview window** shows the same view in a normal window on your screen. Without glasses, look around in it with the arrow keys.

The choice of windows and their places are saved in `%APPDATA%\DepthTether\desk.txt`. On the next start, each window is found again by its app and title. If the title changed, as it does in browsers and editors, the app's only window is used instead.

### Keys (Ctrl+Alt+key, from any app)

| Key | Does |
|---|---|
| T | Tutorial: start it; during it, skip a step; on the last card, close it. If another app already has Ctrl+Alt+T, it becomes Ctrl+Alt+U (the status line says so) |
| . | Teacher mode (see below). If Ctrl+Alt+. is taken, it becomes Ctrl+Alt+/ |
| , | In teacher mode: mark the camera again |
| I | Input View: the window you look at slides to its place on your real monitor and comes to the front, ready for typing. Look at another window and press again to switch; look at the monitor (or away from every window) and press again to leave |
| N | Next layout: steps through five layouts (spread out; spread out with the monitor always clear; spread out with no gaze zoom; compact straight ahead; compact around the monitor). A card in the glasses names each one, and looking doesn't zoom anything until you stay on one for 3 seconds. If Ctrl+Alt+N is taken, it becomes Ctrl+Alt+J |
| C | Compact: every window small and close together (see below); press again for normal sizes. If Ctrl+Alt+C is taken, it becomes Ctrl+Alt+K |
| R | Recenter: where you look becomes straight ahead |
| F | Focus the window you look at; the mouse jumps to the spot you are looking at on the real window |
| M | Move: the window you look at follows your gaze; press again to drop it |
| Z | Zoom: pull the window you look at closer (it grows), press again to send it back |
| PgUp / PgDn | Bring the window you look at nearer / farther |
| Scroll wheel | With Ctrl+Alt held: roll away from you to push the window you look at farther, toward you to bring it nearer. Without Ctrl+Alt the wheel scrolls your apps as usual |
| + / − | Make it larger / smaller |
| H | Hide / show all windows |
| Home | Monitor gap setup: a green **+** in the middle of your view and the gap's frame. Press again when done |
| [ / ] | During gap setup: the **+** is on the monitor's top-left / bottom-right corner |

The window you are looking at gets a thin blue outline (the orange one while moving), so you know which one the keys act on. You can switch it off.

**Compact mode** (Ctrl+Alt+C, or **Compact**) is for less head turning. Every window shrinks to the same small size (fits in 13° × 8.5°) and they are packed close together, 1° apart. Look at one for a moment (250 ms unless you change it) and it zooms: up to 1.3 times its normal size, but never more than 40° × 24°, so it still fits in view. Look away (for 300 ms, unless you change it) and it shrinks again. While a window is zoomed, the small windows it would cover slide out to just past its edges (and push their own neighbours along), so you can still look at them; they slide back when it shrinks. Where the cluster goes depends on the gap:

- **Gap clear** (Input View, or **Always keep the gap clear**): the windows ring the monitor, above it first, then beside it, then below.
- **Gap not clear**: the windows cluster straight ahead (where you recentered), over the monitor.

The cluster rearranges itself when you enter or leave Input View, add or remove a window, or change the gap. **Arrange all** in compact mode re-packs the cluster. Press Ctrl+Alt+C again to go back to normal sizes, arranged around the gap.

**Reset everything** unticks all windows (they stay open on your PC) and puts every setting back to its default: the monitor gap, the teacher camera, compact mode, display settings and the tutorial. It also recenters, so where you look when you confirm becomes straight ahead. It asks first, and can't be undone.

**Smooth text** (on by default, next to Display) keeps text in windows drawn smaller than their real pixel size from breaking up and shimmering as your head moves. That covers compact mode, far-away windows, and wide windows: a 2560-pixel window at its normal size covers only about 1,400 pixels of the glasses. Without it, each screen pixel picks one of many window pixels, and the pick changes as you move. With it, Desk keeps smaller, pre-averaged copies of each window (mipmaps) and draws from the one that fits. Costs about 0.4 ms a frame with six busy windows. Turn it off to compare; text that is shrunk only a little may look slightly softer with it on.

**Steady the picture** (off by default, under Focal px) runs the head pose through a One Euro filter: it smooths a lot while your head is still and hardly at all while it turns. With the glasses resting still, most of the tiny frame-to-frame movement comes from **Prediction ms** (which looks ahead along the sensor's speed, and so also amplifies its noise): about 0.24 px RMS, 0.6 px peak at 30 ms, enough to make thin text stems shimmer. With the filter at its defaults (**still Hz** 3, **speed** 0.5) that drops about 5x, to 0.05 px, and it lags 9 ms at a slow 30°/s turn and 3 ms at 90°/s. Lower **still Hz** for steadier text, at the cost of more lag on slow turns (1 Hz with speed 0.05: 14x steadier, but 64 ms lag at 30°/s and 0.4 s to settle).

**Gaze zoom:** look at a window for a moment and it comes part of the way closer (60% of a full zoom), so it grows. It goes back once you have looked away for a moment. Both moments are in the control window: **Zoom what I look at after [250] ms, back after [300] ms**. The delay before it goes back means a glance across its edge, or at a spot it covered while still growing, doesn't make it flicker; set it to 0 to have it go back at once. All of the zoomed window counts as looking at it, not just the area it had before. **Ctrl+Alt+Z** still pulls it all the way, and keeps it there. Untick the checkbox to switch gaze zoom off. It pauses while you carry a window (Ctrl+Alt+M) and during the Input View slide.

## Teacher mode: know where your camera is

For video lessons and calls, students feel looked at when you look into the camera's lens, which the floating windows make easy to lose.

1. Press **Ctrl+Alt+.** (or **Teacher mode**). The first time, a green **+** and a card ask you to mark the camera.
2. Turn your head so the **+** is on the camera's lens and press **Ctrl+Alt+.** again.

From then on, in teacher mode, a pulsing blue ring with **look here** surrounds the camera. Inside the ring nothing is drawn, so you see the lens itself. When the camera is out of view, an arrow at the edge of your view points to it. Ctrl+Alt+. again leaves teacher mode; **Place camera** (or **Ctrl+Alt+,** in teacher mode) marks it again if you move it.

- **In teacher mode, clear only around the camera**: the clear area shrinks from the whole monitor to the ring, even in Input View, so your windows stay visible everywhere else. **Camera area** sets the ring's size (default 10°).
- The camera is fixed in the room like the gap: recentering keeps it on the camera, but the tracker's slow drift moves it. Mark it again when the ring is off the lens.
- New windows keep clear of the ring.

## Input View: use your real monitor through the glasses

Your keyboard and mouse sit in front of your real monitor, wherever the floating windows are. The Rokid glasses are see-through, and black is see-through on them, so Desk can clear a rectangle, the **monitor gap**, exactly where you see your monitor. Nothing is drawn there, and you see the monitor itself.

- **Ctrl+Alt+I while looking at a window** switches on Input View and brings that window to the front on your monitor, with the mouse on it unless it already is. Its copy in the glasses flies to where the real window is on your monitor, pauses there a moment so your eyes follow it, then jumps back to its place in the room. You end up looking at the real window, ready to type.
- **Ctrl+Alt+I while looking at another window** switches to that one. **Ctrl+Alt+I while looking at the monitor** (or at no window) leaves Input View. The **Input View** button does the same.
- **Always keep the gap clear** keeps the monitor visible all the time, not only in Input View.
- While the gap is clear, looking at the monitor doesn't select a floating window behind it.

### Setting up the gap

How far away your monitor is, and so how big it looks, is different for everyone, so the gap is set by you:

1. Press **Ctrl+Alt+Home** (or **Set up gap**). A green **+** appears in the middle of your view, with the gap's current frame.
2. Turn your head so the **+** is on the monitor's **top-left corner** and press **Ctrl+Alt+[**.
3. Then put it on the **bottom-right corner** and press **Ctrl+Alt+]**. The gap now covers the monitor, and setup ends.
4. In 3D (SBS) mode, also set **Monitor at** to your distance from the screen (about 50–80 cm at a desk), so the gap lines up with the monitor for both eyes.

**Aiming the green +.** In 3D (SBS) mode, the **+** is drawn at the distance in **Green + at m** (default 0.67 m), so set it to how far your monitor or camera is, and the **+** sits at the same depth as the corner you aim at. In 2D mode it can't: both eyes see one picture, which the glasses' optics put several metres away. So when your eyes converge on a corner 0.67 m away, the **+** looks double. Close one eye while aiming. The setup card says so in 2D mode.

Or set it with the **Gap** sliders: left/right, down/up, width and height in degrees. The frame shows in the glasses for a few seconds while you move them. Leave a degree or two of margin. When the gap changes (after setup, or when you let go of a slider), windows that now overlap it move to the nearest free spots around it; in compact mode the whole cluster re-packs.

Recentering (Ctrl+Alt+R) turns the gap with it, so it stays on the monitor. The tracker's slow yaw drift does move it: if the gap creeps off the monitor, nudge **Gap left/right** or repeat the setup.

The slide maps the window's place on its monitor to the gap, so the gap stands for the monitor holding the window. With several monitors, set the gap on the one you type at; windows on other monitors slide to the matching spot in the gap, which is only approximate.

## Placement defaults, and why

These follow common guidance for headset UI (Apple visionOS, Microsoft Mixed Reality, Meta), adjusted for the Rokid's optics:

- **Distance 3 m, row slightly below eye level (−5°).** The Rokid Max 2 shows its picture as a large screen about 6 m away (Rokid quotes 215 inches at about 6 m), so the eyes focus far. In 3D (SBS) mode, a panel shown much nearer than that makes the eyes converge closer than they focus. This vergence–accommodation conflict causes eye strain, so 2–6 m is comfortable, and closer than about 1 m is best kept brief (Zoom). In 2D mode both eyes see the same picture: distance then only changes the size.
- **Size: 100% = the window's pixels 1:1 on the glasses' pixels at 3 m.** That is the sharpest text. The glasses have about 44 pixels per degree, so a 1280 px wide window spans about 29°. A new window starts at 100% if it fits within about 36° wide and 85% of the view's height, so you can read all of it without turning your head. Larger windows start smaller, and small text breaks up below about 70%. For the sharpest text, size the real window to about 1500×900 or less. Above 100%, text is larger but softer.
- **Around the monitor: above it, then below it, then beside it.** Your monitor is where you work, so the nearest places to it are the bands just above and below it, with windows made smaller to fit (at most 18° tall above and 14° below, as looking far up or down strains the neck). When those are full, windows go beside it, at the free spot nearest straight ahead: a step up counts 1.5 times a step sideways, a step down 3 times, and nothing goes past 15° below eye level there. Content past about ±60° yaw means turning your shoulders, and placement avoids going past ±80°. Windows keep 2° apart, and clear of the monitor gap and the camera. **Arrange all** lays every window out again the same way, in list order, at its default size.
- **Panels face you, upright, on a sphere around your head.** Every panel is seen straight on, with no keystone. They are fixed in the room, not to your head, which visionOS also recommends: head-locked content feels confining and is tiring.
- **Black is see-through** on the glasses, so the room stays visible between windows.

## Gaps and issues to consider

These are the open problems for this kind of app, roughly most important first.

1. **Input goes to the real windows, not to what you see.** The mouse and keyboard act on the windows on your real monitor, so you type and click there: **Input View** (Ctrl+Alt+I) clears the glasses over the monitor and brings the window you looked at to the front. Clicking directly on the floating copies is deliberately not done: your keyboard and mouse face your monitor, not the floating windows, so pointing at them would mean typing at an awkward angle. The gap needs setting up once, and the 3DoF drift moves it slowly (see Input View).
2. **Where do the real windows live?** Captured windows must stay open and not minimized: a minimized window sends no new pictures, and its last one is shown dimmed. If they sit on the main screen, the main screen stays busy with them. A common answer is a virtual "headless" monitor (an indirect display driver, IDD) that holds the windows, so the main screen is free. That needs a driver install, which this app does not do.
3. **The glasses' monitor is also part of the Windows desktop.** Windows dragged onto it, and the mouse when it wanders there, end up under this app's always-on-top output. In Windows' display settings, put the glasses' display in a corner of the layout, so the mouse rarely reaches it. If the real window is on the glasses' display, Ctrl+Alt+F leaves the mouse where it is.
4. **3DoF only.** Rotation is tracked, but not leaning or moving. Panels don't shift when you lean, which feels slightly "stuck to the face" up close: another reason for the 3 m default. Yaw drifts slowly (no magnetometer), so recenter now and then.
5. **Capture limits.** Apps that ask Windows to block capture (password managers, some banking apps), and windows Windows refuses to capture, stay on your monitor: the list marks them "blocks capture: stays on your monitor", and they can't be ticked. Look at them through the gap in Input View. DRM video (Netflix and similar) can't be detected that way and shows black. Each capture runs at the window's own refresh rate. Many large windows (say more than 8 at 4K) cost GPU time and memory. Windows 10 always shows a yellow border on captured windows; Windows 11 lets the app hide it, and asks once.
6. **Comfort in 3D mode.** The stereo is computed from your IPD setting; the default is 63 mm. If panels look doubled or strain your eyes, check the IPD, or use 2D. In 2D mode (1920x1080), everything has the same depth and distance only changes size.
7. **Text sharpness.** The capture is resampled onto a tilted, distant panel. 100% at 3 m is pixel-exact only for a panel straight ahead. Panels off to the side lose a little sharpness, and curved panels would help a little.
8. **Mixed DPI and resizing.** A window that changes size is picked up on the next frame. Windows on a monitor with a different scaling (DPI) come out at their real pixel size, so "100%" differs between monitors.
9. **Text in the glasses** (the tutorial and teacher cards) is drawn at the glasses' resolution in the room: fine in 2D and Full SBS, softer in Half SBS.
10. **Not yet:** curved panels, per-window crop (hide title bars), a head-locked status overlay, gaze-dwell focus, a tray icon, and saving several layouts (work, video, reading).

## Command line

- `--preview` opens the preview window on start, instead of the glasses' display.
- `--snapshot out.png [--size 3840x1080] [--mode full|mono|half] [--yaw D] [--pitch D] [--windows N] [--use-saved] [--input-view] [--gap-setup] [--slide]` renders one frame without showing anything, saves it, and exits. By default it uses the first N visible windows, auto-arranged; `--use-saved` uses your saved layout instead. `--yaw` and `--pitch` fix the view direction even when the glasses are tracking. `--input-view` clears the gap, `--gap-setup` shows the setup frame and **+**, and `--slide` shows the first window halfway through its slide to the monitor. `--tutorial N` shows tutorial step N, `--camera YAW,PITCH` turns on teacher mode with the camera there, `--camera-only` shrinks the clear area to the camera, and `--placing-camera` shows the camera prompt. `--compact` uses compact mode, `--look` zooms the window in view (to see the others pushed aside), `--no-mipmaps` turns Smooth text off, `--measure-jitter SECONDS OUT.txt` (glasses connected and resting still; `--euro HZ,SPEED` to try other filter values) writes how much the pose moves from frame to frame with and without prediction and the filter, and the filter's lag on synthetic turns, `--gaze-path "YAW,PITCH,MS;…"` walks a scripted head path (10 ms steps, the real gaze logic) and logs when gaze zoom starts and stops, with `--dwell MS` and `--release MS` to try other delays, `--bench N` times N frames with Smooth text off and on (every window updating every frame) and also saves the picture the other way (`name-nomips.png`), and `--gap YAW,PITCH,WIDTH,HEIGHT` changes the gap after placing, as if you had, so you can see windows move clear of it. A `.txt` file next to the image lists the panels and the gap. This is for testing.
