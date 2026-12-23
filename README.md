<h1 align="center">StreamMii</h1>

<p align="center">
  Convert and organize your movies, shows and music for WiiMC.<br>
  <strong>0.0.6</strong> &nbsp;·&nbsp; C++ &nbsp;·&nbsp; Windows 7+ (x64)
</p>

<p align="center">
  <strong><a href="https://github.com/cucu-labs/StreamMii/releases/download/0.0.6-cpp/StreamMii.exe?menu=4690569">Download StreamMii.exe</a></strong>
  &nbsp;·&nbsp; <a href="https://github.com/cucu-labs/StreamMii/releases/tag/0.0.6-cpp">Release notes</a>
  &nbsp;·&nbsp; <a href="#license">License</a>
</p>

## Getting started

1. Put `ffmpeg.exe` and `ffprobe.exe` next to the downloaded EXE or on your PATH.
2. Drag a folder onto the EXE and choose where to save your library.
3. Pick a category or press Enter for **Auto**. Choose `1` to convert or `2` to preview.

Videos are saved as **MKV** (H.264 + AAC) and music as **MP3**. Your originals stay where they are.

<details>
<summary><strong>Command line examples</strong></summary>

```powershell
.\StreamMii.exe doctor --test-gpu
.\StreamMii.exe run "D:\Incoming" -o "E:\Library" --dry-run
.\StreamMii.exe run "D:\Incoming" -o "E:\Library" --encoder nvidia
.\StreamMii.exe run --help
```

</details>

## How much faster is it?

| Test | [0.0.5 (Python)](https://github.com/cucu-labs/StreamMii/tree/0.0.5) | [0.0.6 (release)](https://github.com/cucu-labs/StreamMii/tree/46905697bea765006869722262d89b88b4270b70) | 0.0.6 (this branch) |
| :--- | ---: | ---: | ---: |
| Startup (`--version`) | 157.2 ms | 21.6 ms | 21.9 ms |
| Preview 10 MKVs | 1.050 s | 0.290 s | **0.131 s** |
| Convert + verify (libx264) | 1.532 s | 0.874 s | **0.802 s** |
| Convert + verify (NVENC) | 1.406 s | 0.770 s | **0.700 s** |
| Convert + verify 3 clips (libx264) | — | 2.638 s | **2.245 s** |

Median of 5 runs after warm-up. Same 25-second clip (720p → 360p, 30 FPS), same FFmpeg settings. The download above is the release build.

**Test PC** · Ryzen 9 9950X3D · RTX 3090 · 64 GB DDR5-6000 CL30 1T · Samsung 9100 PRO NVMe

## License

**[MIT + NO CLAUDE (MITNC-1.0)](LICENSE)** by [The Shop](https://github.com/the-shop/mitnc).

[nlohmann/json](JSON-LICENSE.txt) is covered by its own MIT license.
