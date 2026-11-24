# FreeRTOS Image Processing Pipelines (ENAU501, Milestone 1)

This project runs FreeRTOS tasks that capture webcam frames and process them with OpenCV through a C/C++ bridge layer. It uses the FreeRTOS Windows port and Visual Studio.

## Repository layout
```
Embedded_Project/
├── Example011.sln      # Visual Studio solution
├── main.c              # Callbacks + FreeRTOS tasks (only file modified)
├── image_bridge.h      # Provided bridge API (unchanged)
├── image_bridge.cpp    # Provided OpenCV implementation (unchanged)
├── opencv/build/...    # Bundled OpenCV 4.12 (opencv_world4120d)
└── FreeRTOS files
```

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
A single task runs once every second. Each stage reads the output of the stage before it:

`capture_001.png → invert_001.png → greyscale_001.png → blur_001.png → edge_detection_001.png`

## Pipeline 2: one task per operation
There are five tasks. The Camera task captures `capture_001.png` once every second and then signals the four processing tasks (Invert, Grayscale, Blur and Edge). All four read `capture_001.png` and run concurrently. Each one writes its own output file.

Signalling mechanism: TODO (for example a semaphore, an event group or task notifications).
Task priorities and stack sizes: TODO

## Requirements
- Windows with a webcam

## Build & run
1. Open `Example011.sln` and select **Debug | x64**.
2. Check these settings under Project → Properties (Debug/x64):
   - C/C++ → General → Additional Include Directories: append `$(SolutionDir)opencv\build\include`
   - Linker → General → Additional Library Directories: `$(SolutionDir)opencv\build\x64\vc16\lib`
   - Linker → Input → Additional Dependencies: `opencv_world4120d.lib`
   - Debugging → Working Directory: `$(SolutionDir)`
   - Debugging → Environment: `$(SolutionDir)opencv\build\x64\vc16\bin` (Merge Environment: Yes)
3. Close any other app that is using the camera (Camera, Teams, Zoom, browser tabs).
4. Run Build → Rebuild Solution (a warning from `heap_4.c` is expected), then press **Ctrl+F5**.
