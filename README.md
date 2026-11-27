# FreeRTOS Image Processing Pipelines (ENAU501, Milestone 1)

This project runs FreeRTOS tasks that capture webcam frames and process them with OpenCV through a C/C++ bridge layer. It uses the FreeRTOS V8.2.2 Windows simulator port and Visual Studio (Debug | x64).

## Repository layout
```
Pipeline1_SingleTask/
├── Embedded_Project/            # Visual Studio project for Pipeline 1
│   ├── RTOSDemo.sln
│   ├── Examples/Example011/MSVC/
│   │   ├── main.c               # Callbacks + FreeRTOS task (only source file modified)
│   │   ├── image_bridge.h/.cpp  # Provided bridge (unchanged)
│   │   └── Example011.vcxproj.user  # Debugger settings from the setup guide
│   ├── FreeRTOS_Source/ ...     # Provided FreeRTOS kernel and Windows port
│   └── Images/                  # Output images are written here when it runs
└── logs/                        # Console text of test runs
Pipeline2_MultiTask/             # Same layout, Pipeline 2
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

## Pipeline 1: one task, sequential
A single task (priority 1) runs every 1000 ticks using `vTaskDelayUntil`. Each stage reads the output of the stage before it, and a failed stage skips the rest of that cycle:

`capture_001.png → invert_001.png → greyscale_001.png → blur_001.png → edge_detection_001.png`

## Pipeline 2: one task per operation
There are five tasks. The Camera task (priority 2) captures `capture_001.png` every 1000 ticks (`vTaskDelayUntil`) and then wakes the four processing tasks (Invert, Gray, Blur, Edge; priority 1) with direct-to-task notifications (`xTaskNotifyGive` / `ulTaskNotifyTake`). All four read `capture_001.png` and share the CPU through round-robin time slicing; each writes its own output file. A counting semaphore (`xDoneSem`, max 4) lets the Camera task make sure all four are done before it overwrites `capture_001.png`.

Stack size for every task: `configMINIMAL_STACK_SIZE * 4`.

## Simulator note
Both `main.c` files call `vSimulatorSetup()` first. It asks Windows to keep the 1 ms timer the FreeRTOS Windows port relies on (Windows 11 can slow it down to save power, which made Pipeline 2 freeze in testing) and turns off stdout buffering. A real microcontroller would not need it. See `verification/pipeline2_run_summary.txt`.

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
