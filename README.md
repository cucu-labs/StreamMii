<h1 align="center">StreamMii · WiiMC Media Converter</h1>

<p align="center">
  Convert and sort movies, TV shows and music for WiiMC on the Nintendo Wii.<br>
  <strong>0.0.7</strong> &nbsp;·&nbsp; C++ &nbsp;·&nbsp; Windows 7+ (x64)
</p>

<p align="center">
  <strong><a href="https://github.com/cucu-labs/StreamMii/releases/download/0.0.7-cpp/streammii.exe">Download streammii.exe</a></strong>
  &nbsp;·&nbsp; <a href="https://github.com/cucu-labs/StreamMii/releases/tag/0.0.7-cpp">Release notes</a>
  &nbsp;·&nbsp; <a href="#license">License</a>
</p>

## How to convert videos for WiiMC

1. Put `ffmpeg.exe` and `ffprobe.exe` beside `streammii.exe` or on your PATH.
2. Drag a folder onto the EXE and choose where to save your library.
3. Pick a category or press Enter for **Auto**. Choose `1` to convert or `2` to preview.

StreamMii uses FFmpeg to convert MP4, MKV and AVI videos to **MKV** (H.264 + AAC) with matching subtitles. Music files become **MP3s**. Your originals stay where they are.

## What's new in 0.0.7?

- **Smart conversion** copies compatible tracks and encodes the rest. Use `--reencode` to encode every track.
- **Auto** in Settings → Encoder tests NVENC, QSV and AMF, with CPU fallback. The progress bar shows FPS and time remaining.
- Pick **6** after choosing a category to reorder the batch. If anything fails, **7** retries just those files.
- Optional OMDb lookups use `STREAMMII_OMDB_API_KEY`. Enable them in Settings to look up movie and series titles.

## Moving StreamMii

Run the new menu once beside your old `StreamMii.json`. It copies your settings to `%APPDATA%\StreamMii\StreamMii.json` if you don't already have a profile. You can then move the EXE. To switch PCs, copy that JSON file to the same location on the new PC and check the folder paths in Settings.

New installs default to `Incoming` and `Library` under Videos\StreamMii. Keep the library's `.streammii` folder for conversion history. CLI runs use their own defaults and `--config`.

<details>
<summary><strong>Command line examples</strong></summary>

```powershell
.\streammii.exe --settings-path
.\streammii.exe doctor --test-gpu
.\streammii.exe run "D:\Incoming" -o "E:\Library" --dry-run
.\streammii.exe run "D:\Incoming" -o "E:\Library" --encoder auto --order smallest --report batch.json
.\streammii.exe run "D:\Incoming" -o "E:\Library" --encoder auto --retry-failed batch.json
.\streammii.exe run --help
```

</details>

## How much faster is smart conversion?

| Test | [0.0.6](https://github.com/cucu-labs/StreamMii/tree/0.0.6) | 0.0.7 |
| :--- | ---: | ---: |
| Startup (`--version`) | 22.0 ms | 59.2 ms |
| Preview 10 MKVs | 137.8 ms | 141.9 ms |
| Convert + verify (libx264) | 0.850 s | 0.847 s |
| Convert + verify (NVENC) | 0.716 s | 0.728 s |
| 3 clips (libx264) | 2.359 s | 2.332 s |

The 720p source needed a full encode in both versions. Here's what happens when the video already fits WiiMC.

| 360p input | 0.0.6 | 0.0.7 full | 0.0.7 smart | Speedup vs full |
| :--- | ---: | ---: | ---: | ---: |
| H.264 + AAC (copy both) | 714 ms | 725 ms | 395 ms | **1.84×** |
| H.264 + FLAC (encode audio only) | 723 ms | 716 ms | 618 ms | **1.16×** |

Median of 5 runs after warm-up, including verification. Same 25-second clip at 30 FPS, FFmpeg 9.0.1, H.264 at 1000 kbps and stereo AAC at 128 kbps. Smart conversion was compared with `--reencode` on CPU.

**Test PC** · Ryzen 9 9950X3D · RTX 3090 · 64 GB DDR5-6000 CL30 1T · Samsung 9100 PRO NVMe

## Compiling on Windows

Install Visual Studio with **Desktop development with C++** and **C++ CMake tools for Windows**. Open Developer PowerShell for Visual Studio.

```powershell
git clone --branch 0.0.7 --single-branch https://github.com/cucu-labs/StreamMii.git
cd StreamMii
cmake -S . -B build -A x64
cmake --build build --config Release
.\build\Release\StreamMii.exe --version
```

CMake 3.20+ downloads nlohmann/json on the first build. You'll find `StreamMii.exe` in `build\Release`. FFmpeg and FFprobe are only needed at runtime.

## License

**[MIT + NO CLAUDE (MITNC-1.0)](LICENSE)** by [The Shop](https://github.com/the-shop/mitnc).

[nlohmann/json](JSON-LICENSE.txt) is covered by its own MIT license.
