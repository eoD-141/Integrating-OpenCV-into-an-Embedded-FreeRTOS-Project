# ENAU501 Milestone 1 – Manual Test Guide

How to check both pipelines by hand: build both projects, run them with the webcam and go through the design checklist. It takes about 30 minutes.

## Before you start

You need:

- A Windows laptop with a webcam, and Visual Studio with "Desktop development with C++".
- This repository.
- Optional: the course `Updated_Embedded_Project.zip`, only for the file comparison in Step 2. OpenCV 4.12.0 is already in this repository under `third_party/opencv-4.12.0/`.

Close every app that uses the camera first: Windows Camera, Teams, Zoom, WhatsApp, browser tabs with video calls.

## Step 1 – Add OpenCV

Nothing to copy: all three projects use the shared copy in `third_party\opencv-4.12.0\build\`.

1. Check that `third_party\opencv-4.12.0\build\x64\vc16\bin\opencv_world4120d.zip` and `...\lib\opencv_world4120d.lib` are there. The DLL itself is stored zipped (it is over GitHub's 100 MiB limit); the first build unpacks `opencv_world4120d.dll` next to the zip.
2. Each project's `Images` folder is empty (it fills when you run).

## Step 2 – Check what was changed

Only `main.c` is changed; the bridge `image_bridge.h/.cpp` is used as provided. To confirm, open PowerShell and run this once per pipeline (set `$new` to where you extracted the course zip, and change the folder name for Pipeline 2). It compares every file with the course zip and should list only `main.c`, `Example011.vcxproj` and `Example011.vcxproj.user`:

```
$new = "C:\path\to\Updated_Embedded_Project\Embedded_Project"
$mine = "C:\path\to\repo\Pipeline1_InOrder\Embedded_Project"
Get-ChildItem $new -Recurse -File | ? { $_.FullName -notmatch '\\(opencv|x64|Debug|\.vs)\\' } | % { $rel = $_.FullName.Substring($new.Length); $m = "$mine$rel"; if (-not (Test-Path $m)) { "MISSING $rel" } elseif ((Get-FileHash $_.FullName).Hash -ne (Get-FileHash $m).Hash) { "CHANGED $rel" } }
```

(`.vcxproj.user` holds the debugger settings the setup guide asks for: working directory and OpenCV path. `Example011.vcxproj` changes only the OpenCV paths, to point at `third_party`, and adds the pre-build step that unpacks the DLL.)

## Step 3 – Open, check settings, build

Do this for Pipeline 1 first, then repeat for Pipeline 2.

1. Double-click `RTOSDemo.sln` in `Pipeline1_InOrder\Embedded_Project`. If Visual Studio asks to retarget the project, click OK.
2. In the toolbar, select **Debug** and **x64**.
3. Right-click **Example011** → Properties (Configuration: Debug, Platform: x64) and check the setup-guide values:

| Where | Setting | Should be |
| --- | --- | --- |
| C/C++ → General | Additional Include Directories | ends with `$(SolutionDir)..\..\third_party\opencv-4.12.0\build\include` |
| Linker → General | Additional Library Directories | `$(SolutionDir)..\..\third_party\opencv-4.12.0\build\x64\vc16\lib` |
| Linker → Input | Additional Dependencies | `opencv_world4120d.lib` |
| Build Events → Pre-Build Event | Command Line | unpacks `opencv_world4120d.dll` from its zip if missing |
| Debugging | Working Directory | `$(SolutionDir)` |
| Debugging | Environment | `PATH=$(SolutionDir)..\..\third_party\opencv-4.12.0\build\x64\vc16\bin;%PATH%` |
| Debugging | Merge Environment | Yes |

4. Build → **Rebuild Solution**. Expected Output window: `0 failed`, and one warning C4311 in `heap_4.c` (the guide says this is normal).

## Step 4 – Run Pipeline 1

1. Press **Ctrl+F5**. A console window opens. Leave it visible (not minimised) and let it run about 60 seconds.
2. Expected console text: `[cam] Camera OPENED ...`, `Pipeline 1 started.`, then one block per period like this:

```
===== Pipeline 1 - cycle 1 (tick 1) =====
[cam] saved Images\capture_001.jpg
Camera Success!
img_invert_process: Images\capture_001.jpg -> Images\invert_001.jpg
Invert Success!
... Gray / Blur / Edge Success!
Cycle 1 done in 61 ms
```

3. Check each of these:

- [ ] Cycle numbers count up 1, 2, 3, … and the ticks go 1, 1001, 2001, … (exactly 1000 apart).
- [ ] Every cycle shows all five `Success!` lines and no `Failed!`.
- [ ] A new cycle appears roughly every 1.5–2 seconds of real time. That is normal: the Windows simulator's 1000 ticks take a bit longer than 1 s.
- [ ] `Images` next to `RTOSDemo.sln` holds `capture_001.jpg`, `invert_001.jpg`, `greyscale_001.jpg`, `blur_001.jpg`, `edge_detection_001.jpg`.
- [ ] The images form a chain: invert = colours inverted; greyscale = grey version of the **inverted** image; blur = slightly soft version of that; edge = white lines on black.

4. Close the console window to stop.

## Step 5 – Run Pipeline 2

1. Open `RTOSDemo.sln` in `Pipeline2_Parallel\Embedded_Project`, Debug + x64, Rebuild, then **Ctrl+F5**. Let it run about 60 seconds, window visible.
2. Expected console text per frame:

```
===== Pipeline 2 - frame 2 (tick 1001) =====
[cam] saved Images\capture_001.jpg
Camera Success!
[tick  1002] Invert task started
[tick  1003] Gray task started
[tick  1004] Blur task started
[tick  1005] Edge task started
... (the four tasks' Success! lines, mixed together)
[tick  1129] Edge task finished
[tick  1134] Gray task finished
...
```

3. Check each of these:

- [ ] Frame ticks go 1, 1001, 2001, … (the camera runs every 1000 ticks).
- [ ] Each frame has `Camera Success!` and the four tasks each print `started`, `Success!` and `finished`. No `Failed!`.
- [ ] The four tasks start in the order Invert, Gray, Blur, Edge, but usually **finish in a different order**. That shows they share the CPU (round-robin time slicing), as intended (they work at the same time).
- [ ] All four outputs come from the original capture: greyscale = grey version of the **original** photo, blur = blurred **colour** photo (unlike Pipeline 1).
- [ ] It keeps running for the whole minute. If it stops printing and the images stop updating, note it and see Troubleshooting.

4. Close the console window to stop. Run it 3–4 times to be confident.

## Step 6 – Design checklist

| Check | Where to look |
| --- | --- |
| Only `main.c` changed; `image_bridge.h/.cpp` untouched | Step 2 result |
| Five callbacks: CameraCallback, InvertCallback, GrayCallback, BlurCallback, EdgeCallback | top of each `main.c` |
| Each callback calls its bridge function, prints "X Success!" or "X Failed!", returns the result | top of each `main.c` |
| Pipeline 1: Capture → Invert → Grayscale → Blur → Edge every second, each step reads the previous output; one task per callback, run in this order | the five tasks and queues in Pipeline 1 `main.c`; Step 4 |
| File names exactly: capture_001, invert_001, greyscale_001, blur_001, edge_detection_001 (.jpg) | `Images` folder |
| Pipeline 2: five tasks; Camera captures every second, then sends the frame to the four processing tasks through queues | `main()` and `vCameraTask` in Pipeline 2 `main.c`; Step 5 |
| Pipeline 2: all four read capture_001.jpg and work at the same time | Step 5, start/finish order |

## Troubleshooting

| What you see | Likely cause | What to do |
| --- | --- | --- |
| `Camera init failed` or every image is plain grey | Another app holds the camera, or Windows camera access is off | Close camera apps; Settings → Privacy & security → Camera → allow desktop apps; run again |
| "opencv_world4120d.dll was not found" | OpenCV not copied, or Debugging → Environment not set | Redo Step 1 and check the Environment row in Step 3 |
| Build error "cannot open opencv_world4120d.lib" | `opencv` folder missing or in the wrong place | It must sit next to `RTOSDemo.sln` |
| Visual Studio asks to retarget / toolset v145 missing | Older Visual Studio | Click OK to retarget to your installed toolset |
| Pipeline 2 stops printing and images stop updating | Known freeze in the FreeRTOS Windows simulator; more likely if the window is minimised or output is redirected to a file | Close the window and run again; keep the window visible; never redirect output |
| A cycle takes longer than 1 s of real time | Normal: the simulator is not real-time | Nothing; check that the tick numbers are 1000 apart |
