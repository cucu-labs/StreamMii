# StreamMii 0.0.6

Converts and sorts your movies, shows and music for WiiMC. Rewritten in C++ for Windows 7+ (x64).

## Setup

1. [Download StreamMii.exe](https://github.com/cucu-labs/StreamMii/releases/download/0.0.6-cpp/StreamMii.exe).
2. Put `ffmpeg.exe` and `ffprobe.exe` beside it or on your PATH.
3. Drag a folder onto `StreamMii.exe`. Pick a destination and category, then press `1` to convert or `2` to preview.

Videos come out as MKV (H.264 + AAC), music as MP3. Your originals stay where they are.

## How much faster is it?

| Test | [0.0.5 (Python)](https://github.com/cucu-labs/StreamMii/tree/0.0.5) | 0.0.6 (C++) | Speedup |
| --- | ---: | ---: | ---: |
| Startup (`--version`) | 153.9 ms | 17.9 ms | 8.61x |
| Preview 10 MKVs | 1.058 s | 0.286 s | 3.70x |
| Convert + verify (libx264) | 1.541 s | 0.890 s | 1.73x |
| Convert + verify (NVENC) | 1.404 s | 0.772 s | 1.82x |

Median of 5 runs after warm-up. Same 25-second clip, 720p to 360p at 30 FPS.

**My PC**

- Ryzen 9 9950X3D (stock) / Gigabyte X870E AORUS MASTER
- 64 GB Kingston DDR5-6000 (2 × 32 GB, `KF560C30-32`), CL30-36-36-80, tRC 116, **1T**
- GeForce RTX 3090 (stock, 350 W)
- Samsung 9100 PRO 2 TB NVMe (input and output)
- Windows 11 Pro 26H2 / FFmpeg 9.0.1 / Python 3.14.10

## CLI

```powershell
.\StreamMii.exe doctor --test-gpu
.\StreamMii.exe run "D:\Incoming" -o "E:\Library" --dry-run
.\StreamMii.exe run --help
```

Also check out [StreamMii-Monolithic](https://github.com/motan1337/StreamMii-Monolithic) by [@motan1337](https://github.com/motan1337).

[MIT + NO CLAUDE](LICENSE) · [nlohmann/json license](JSON-LICENSE.txt)
