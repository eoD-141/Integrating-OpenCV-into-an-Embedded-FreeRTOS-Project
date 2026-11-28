# FreeRTOS Image Processing Pipelines (ENAU501, Milestone 1)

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
docs/Manual_Test_Guide.md        # Step-by-step manual test
verification/                    # Test-run list, tick-rate measurement, debugger stacks
```

OpenCV (`opencv/build`, about 900 MB) is not in this repository. Copy the `opencv` folder from the course `Embedded_Project` zip next to `RTOSDemo.sln` in each project before building.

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

`capture_001.png → invert_001.png → greyscale_001.png → blur_001.png → edge_detection_001.png`

A failed step skips the rest of that cycle and reports the frame as finished through `xDoneQueue`.

## Pipeline 2: one task per operation, in parallel
Five tasks. The Camera task (priority 2) captures `capture_001.png` every 1000 ticks and sends the frame to one queue per processing task (Invert, Gray, Blur, Edge; priority 1). All four read `capture_001.png` and share the CPU through round-robin time slicing; each writes its own output file and then sends a message to `xDoneQueue` (length 4). Before the next capture the Camera task receives one message per task, so it never overwrites `capture_001.png` while a task may still read it.

Stack size for every task: `configMINIMAL_STACK_SIZE * 4`.

## Simulator note
Both `main.c` files call `vSimulatorSetup()` first. It asks Windows to keep the 1 ms timer the FreeRTOS Windows port relies on (Windows 11 can slow it down to save power, which made the pipelines freeze in testing) and turns off stdout buffering. A real microcontroller would not need it. See `verification/` (measured on an earlier version).

## Requirements
- Windows with a webcam
- Visual Studio 2022 or newer with "Desktop development with C++"

## Build & run
1. Copy `opencv` next to `RTOSDemo.sln` (see above), open `RTOSDemo.sln` and select **Debug | x64**. Accept a retarget prompt if one appears.
2. These settings are already in `Example011.vcxproj.user` / the project (Project → Properties, Debug/x64):
   - C/C++ → General → Additional Include Directories: ends with `$(SolutionDir)opencv\build\include`
   - Linker → General → Additional Library Directories: `$(SolutionDir)opencv\build\x64\vc16\lib`
   - Linker → Input → Additional Dependencies: `opencv_world4120d.lib`
   - Debugging → Working Directory: `$(SolutionDir)`
   - Debugging → Environment: `PATH=$(SolutionDir)opencv\build\x64\vc16\bin;%PATH%` (Merge Environment: Yes)
3. Close any other app that is using the camera (Camera, Teams, Zoom, browser tabs).
4. Run Build → Rebuild Solution (a warning from `heap_4.c` is expected), then press **Ctrl+F5** and keep the console window visible.

See `docs/Manual_Test_Guide.md` for what to expect and a requirements checklist.
