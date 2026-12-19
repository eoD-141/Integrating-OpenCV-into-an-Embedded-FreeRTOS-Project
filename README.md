# FreeRTOS Image Processing Pipelines

This project runs FreeRTOS tasks that capture webcam frames and process them with OpenCV through a C/C++ bridge layer. It uses the FreeRTOS V8.2.2 Windows simulator port and Visual Studio (Debug | x64).

## Repository layout
```
Pipeline1_InOrder/
├── Embedded_Project/            # Visual Studio project for Pipeline 1
│   ├── RTOSDemo.sln
│   ├── Examples/Example011/MSVC/
│   │   ├── main.c               # Callbacks + FreeRTOS tasks and queues (only source file modified)
│   │   ├── image_bridge.h/.cpp  # Provided bridge (unchanged)
│   │   └── Example011.vcxproj.user  # Debugger settings from the setup guide
│   ├── FreeRTOS_Source/ ...     # Provided FreeRTOS kernel and Windows port
│   └── Images/                  # Output images are written here when it runs
└── logs/                        # Console text of test runs
Pipeline2_Parallel/              # Same layout, Pipeline 2
Pipeline1_Dynamic/               # Same layout, Milestone 2 (Pipeline 1 with user order + random delay)
docs/Manual_Test_Guide.md        # Step-by-step manual test
verification/                    # Test-run list, tick-rate measurement, debugger stacks
```

OpenCV 4.12.0 is included in `third_party/opencv-4.12.0/` (headers, the Debug x64 import library, and the Debug DLL), shared by all three projects, so the repository builds and runs straight after cloning. The DLL is 121 MiB, over GitHub's 100 MiB file limit, so it is stored as `opencv_world4120d.zip`; the first build unpacks it next to the zip with PowerShell. See `third_party/README.md`.

## Bridge API
Every bridge function returns `0` on success and a negative value on error.

| Function | Purpose |
|---|---|
| `cam_capture_and_save(outPath)` | Capture one frame and save it |
| `img_invert_process(in, out)` | Invert the colours |
| `img_grayscale_process(in, out)` | Convert to grayscale |
| `img_blur_process(in, out)` | Blur |
| `img_edge_process(in, out)` | Edge detection |

Each function has a callback wrapper in `main.c` that calls it and prints whether it succeeded: `CameraCallback`, `InvertCallback`, `GrayCallback`, `BlurCallback` and `EdgeCallback`.

Tasks share data only through FreeRTOS queues. Every message is an `ImageMsg` struct holding the frame number and the path of the image to read; no task reads another task's variables.

## Pipeline 1: one task per function, in order
Five tasks: Camera (priority 2, every 1000 ticks with `vTaskDelayUntil`) and Invert, Gray, Blur, Edge (priority 1), each calling its own callback. They are chained by queues, so they always run in the milestone order and each step reads the image saved by the step before it:

`Camera → xInvertQueue → Invert → xGrayQueue → Gray → xBlurQueue → Blur → xEdgeQueue → Edge → xDoneQueue → Camera`

`capture_001.jpg → invert_001.jpg → greyscale_001.jpg → blur_001.jpg → edge_detection_001.jpg`

A failed step skips the rest of that cycle and reports the frame as finished through `xDoneQueue`.

## Pipeline 2: one task per operation, in parallel
Five tasks. The Camera task (priority 2) captures `capture_001.jpg` every 1000 ticks and sends the frame to one queue per processing task (Invert, Gray, Blur, Edge; priority 1). All four read `capture_001.jpg` and share the CPU through round-robin time slicing; each writes its own output file and then sends a message to `xDoneQueue` (length 4). Before the next capture the Camera task receives one message per task, so it never overwrites `capture_001.jpg` while a task may still read it.

Stack size for every task: `configMINIMAL_STACK_SIZE * 4`.

## Milestone 2: dynamic order and a random Invert delay (`Pipeline1_Dynamic`)
The submitted report is [`docs/ENAU501_Milestone2_Report.pdf`](docs/ENAU501_Milestone2_Report.pdf).

Pipeline 1 with two additions. Only `main.c` changed, plus `configMAX_PRIORITIES` 5 → 6 in `FreeRTOSConfig.h`.

**Order from the user.** At startup the program asks for the order of the four steps as four numbers, e.g. `2 1 3 4` (1 = inversion, 2 = grayscale, 3 = blurring, 4 = edge detection); invalid input is asked again. The order travels inside the `ImageMsg` in the queues: each step has its own input queue (`xStepQueue[step]`) and, when it finishes, sends the frame to the queue of the next step in the order. Before every frame the Camera task (priority 5) sets the step priorities to follow that frame's order (position 1 = 4 ... position 4 = 1).

**Random delay within 100 ms.** Every frame the Invert task gets a random 0–90 ms delay (`rand() % 91`, seeded in the Camera task because the MSVC `rand()` state is per thread). If the estimated total (previous frame's step times + delay) is over 100 ms, Invert is moved one place earlier at a time (adjacent swaps) and the total is estimated again. Because the steps run one after another, the order does not change the total, so Invert also does its image work first and then cuts its delay to `100 − time used − expected time of the later steps − 33 ms margin`. The delay is applied at the end of the Invert task, after the inversion and before the frame is passed on; the TA allowed either the start or the end of the task. Each frame prints every step's time (`xTaskGetTickCount()`), its proportional share of the time left, the total and the remaining time.

Before the scheduler starts, `main()` runs the four steps once (`vWarmUp()`), because the first call of each OpenCV function is slow; without it the first frame took up to 100 ticks after a fresh start, with it 22 to 28.

In 2-minute webcam runs of five orders on 17 December, after the switch to `.jpg` (`Pipeline1_Dynamic/logs/`), all 306 frames finished within 100 ticks (worst 78). In an earlier 30-minute run with `.png` files, 13 of 910 frames were late, none because of the delay (Windows slowed the whole program down). The Windows simulator is not real-time, so this is a measured result, not a guarantee.

## Simulator note
All `main.c` files call `vSimulatorSetup()` first. It asks Windows to keep the 1 ms timer the FreeRTOS Windows port relies on (Windows 11 can slow it down to save power, which made the pipelines freeze in testing) and turns off stdout buffering. A real microcontroller would not need it. See `verification/` (measured on an earlier version).

## Requirements
- Windows with a webcam
- Visual Studio 2022 or newer with "Desktop development with C++"

## Build & run
1. Open `RTOSDemo.sln` and select **Debug | x64** (OpenCV is already in `third_party/`, see above). Accept a retarget prompt if one appears.
2. These settings are already in `Example011.vcxproj.user` / the project (Project → Properties, Debug/x64):
   - C/C++ → General → Additional Include Directories: ends with `$(SolutionDir)..\..\third_party\opencv-4.12.0\build\include`
   - Linker → General → Additional Library Directories: `$(SolutionDir)..\..\third_party\opencv-4.12.0\build\x64\vc16\lib`
   - Linker → Input → Additional Dependencies: `opencv_world4120d.lib`
   - Debugging → Working Directory: `$(SolutionDir)`
   - Build Events → Pre-Build Event: unpacks `opencv_world4120d.dll` from its zip if it is not there yet
   - Debugging → Environment: `PATH=$(SolutionDir)..\..\third_party\opencv-4.12.0\build\x64\vc16\bin;%PATH%` (Merge Environment: Yes)
3. Close any other app that is using the camera (Camera, Teams, Zoom, browser tabs).
4. Run Build → Rebuild Solution (a warning from `heap_4.c` is expected), then press **Ctrl+F5** and keep the console window visible.
5. For `Pipeline1_Dynamic`, type the step order in the console when asked (e.g. `2 1 3 4`) and press Enter.

See `docs/Manual_Test_Guide.md` for what to expect and a requirements checklist.
