# OpenCV 4.12.0 (Windows, Debug x64)

This folder holds the part of the official OpenCV 4.12.0 Windows build that the three Visual Studio projects need, so the repository builds after a plain clone.

Source: `opencv-4.12.0-windows.exe` from https://github.com/opencv/opencv/releases/tag/4.12.0
(186,838,616 bytes, SHA-256 `b753b14d880b9bc8d89d6acd3b665c040baec0211078435432fcae117db707af`).

| Path | What it is |
|---|---|
| `build/include/` | OpenCV headers, unchanged |
| `build/x64/vc16/lib/opencv_world4120d.lib` | Debug x64 import library, unchanged |
| `build/x64/vc16/bin/opencv_world4120d.zip` | `opencv_world4120d.dll` (127,255,552 bytes, SHA-256 `405ee9e5ce78d0093ea617de10c1d9a319e85cbcaab6250e62385f6c57a84bb3`), zipped |
| `build/LICENSE`, `build/etc/licenses/` | OpenCV licence (Apache 2.0) and third-party licences, unchanged |

The DLL is 121 MiB, and GitHub refuses files over 100 MiB, so it is stored zipped (28 MiB). Each project's pre-build event unpacks it next to the zip with PowerShell `Expand-Archive` when it is missing, and `.gitignore` keeps the unpacked DLL out of git. To unpack it by hand instead, right-click the zip → Extract All into the same folder.

Only Debug | x64 is set up. The Release DLL, the `.pdb` files, the samples, and `opencv_videoio_ffmpeg4120_64.dll` (needed only to read video files through FFmpeg, not for the webcam or `.jpg` files) are left out.
