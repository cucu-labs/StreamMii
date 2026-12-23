<h1 align="center">StreamMii · WiiMC Media Converter</h1>

<p align="center">
  Convert and sort movies, TV shows and music for WiiMC on the Nintendo Wii.<br>
  <strong>0.0.6</strong> &nbsp;·&nbsp; C++ &nbsp;·&nbsp; Windows 7+ (x64)
</p>

<p align="center">
  <strong><a href="https://github.com/cucu-labs/StreamMii/releases/download/0.0.6-cpp/streammii.exe">Download streammii.exe</a></strong>
  &nbsp;·&nbsp; <a href="https://github.com/cucu-labs/StreamMii/releases/tag/0.0.6-cpp">Release notes</a>
  &nbsp;·&nbsp; <a href="#license">License</a>
</p>

## How to convert videos for WiiMC

1. Put `ffmpeg.exe` and `ffprobe.exe` beside `streammii.exe` or on your PATH.
2. Drag a folder onto the EXE and choose where to save your library.
3. Pick a category or press Enter for **Auto**. Choose `1` to convert or `2` to preview.

StreamMii uses FFmpeg to convert MP4, MKV and AVI videos to **MKV** (H.264 + AAC) with matching subtitles. Music files become **MP3s**. Your originals stay where they are.

For GPU encoding, open **Settings → Encoder** and pick NVIDIA NVENC, AMD AMF or Intel QSV.

<details>
<summary><strong>Command line examples</strong></summary>

```powershell
.\streammii.exe doctor --test-gpu
.\streammii.exe run "D:\Incoming" -o "E:\Library" --dry-run
.\streammii.exe run "D:\Incoming" -o "E:\Library" --encoder nvidia
.\streammii.exe run --help
```

</details>

## How much faster is it?

| Test | [0.0.5 (Python)](https://github.com/cucu-labs/StreamMii/tree/0.0.5) | [0.0.6 (previous)](https://github.com/cucu-labs/StreamMii/tree/46905697bea765006869722262d89b88b4270b70) | 0.0.6 (optimized) |
| :--- | ---: | ---: | ---: |
| Startup (`--version`) | 157.2 ms | 21.6 ms | 21.9 ms |
| Preview 10 MKVs | 1.050 s | 0.290 s | **0.131 s** |
| Convert + verify (libx264) | 1.532 s | 0.874 s | **0.802 s** |
| Convert + verify (NVENC) | 1.406 s | 0.770 s | **0.700 s** |
| Convert + verify 3 clips (libx264) | — | 2.638 s | **2.245 s** |

Median of 5 runs after warm-up. Same 25-second clip (720p → 360p, 30 FPS), same FFmpeg settings.

**Test PC** · Ryzen 9 9950X3D · RTX 3090 · 64 GB DDR5-6000 CL30 1T · Samsung 9100 PRO NVMe

## Compiling on Windows

Install Git and Visual Studio with **Desktop development with C++** and **C++ CMake tools for Windows**. Open Developer PowerShell for Visual Studio and run

```powershell
git clone --branch 0.0.6 --single-branch https://github.com/cucu-labs/StreamMii.git
cd StreamMii
cmake -S . -B build -A x64
cmake --build build --config Release
.\build\Release\StreamMii.exe --version
```

CMake 3.20+ downloads nlohmann/json on the first build. You'll find `StreamMii.exe` in `build\Release`. FFmpeg and FFprobe are only needed at runtime.

## License

**[MIT + NO CLAUDE (MITNC-1.0)](LICENSE)** by [The Shop](https://github.com/the-shop/mitnc).

[nlohmann/json](JSON-LICENSE.txt) is covered by its own MIT license.
