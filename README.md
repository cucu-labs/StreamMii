<h1 align="center">StreamMii · WiiMC Media Converter</h1>

<p align="center">
  Convert and sort movies, TV shows and music for WiiMC on the Nintendo Wii.<br>
  <strong>0.0.8 dev</strong> &nbsp;·&nbsp; C++ &nbsp;·&nbsp; Windows 7+ (x64)
</p>

<p align="center">
  <strong><a href="https://github.com/cucu-labs/StreamMii/releases/download/0.0.7-cpp/streammii.exe">Download 0.0.7 (stable)</a></strong>
  &nbsp;·&nbsp; <a href="https://github.com/cucu-labs/StreamMii/releases/tag/0.0.7-cpp">Release notes</a>
  &nbsp;·&nbsp; <a href="#compiling-on-windows">Build 0.0.8</a>
  &nbsp;·&nbsp; <a href="#license">License</a>
</p>

<p align="center">
  <img src="docs/menu.png" alt="StreamMii 0.0.8 main menu with Scan for WiiMC and Watch folders" width="510">
</p>

## How to convert videos for WiiMC

1. Put `ffmpeg.exe` and `ffprobe.exe` beside `streammii.exe` or on your PATH.
2. Drag a folder onto the EXE and choose where to save your library.
3. Pick a category or press Enter for **Auto**. Choose `1` to convert or `2` to preview.

StreamMii uses FFmpeg to convert MP4, MKV and AVI videos to **MKV** (H.264 + AAC) with matching subtitles. Music files become **MP3s**. Your originals stay where they are.

## What's new in 0.0.8?

- **17 · Scan for WiiMC** checks your files, estimates the space needed and lets you convert just the ones that need work.
- **18 · Watch folders** picks up existing files and new arrivals. Leave StreamMii open and press Ctrl+C to stop.
- **19 · Resume** shows up after an interrupted batch. Finished files are skipped.
- **Settings** lets you run up to 8 files at once, use hardware decoding or check GitHub for updates on startup. All three are opt-in.

Smart conversion keeps compatible tracks. Use **2** in a category to preview output sizes, **6** to reorder and **7** to retry failures.

<details>
<summary><strong>Settings and portable mode</strong></summary>

The menu saves settings to `%APPDATA%\StreamMii\StreamMii.json`. To go portable, put an empty file called `StreamMii.portable` beside the EXE. Settings, cached probes and unfinished queues then live in the `Portable` folder beside it.

Keep the library's `.streammii` folder for conversion history. CLI runs use flags and `--config`. OMDb lookups use `STREAMMII_OMDB_API_KEY`.

</details>

<details>
<summary><strong>Command line examples</strong></summary>

```powershell
.\streammii.exe scan "D:\Incoming"
.\streammii.exe watch "D:\Incoming" -o "E:\Wii" --jobs 2
.\streammii.exe resume
.\streammii.exe --portable --settings-path
.\streammii.exe --check-updates
.\streammii.exe doctor --test-gpu
.\streammii.exe run "D:\Incoming" -o "E:\Library" --dry-run
.\streammii.exe run "D:\Incoming" -o "E:\Library" --encoder auto --hwaccel auto --jobs 3 --report batch.json
.\streammii.exe run "D:\Incoming" -o "E:\Library" --encoder auto --retry-failed batch.json
.\streammii.exe run --help
```

</details>

## Speed

Three copies of a 25-second 720p clip, converted and verified on CPU. libx264 medium at 1000 kbps, stereo AAC at 128 kbps. Median of 5 runs with an empty probe cache.

| Version | One file at a time | Three at once |
| :--- | ---: | ---: |
| 0.0.7 | 2.334 s | - |
| 0.0.8 | 2.329 s | **1.151 s** |

That's **2.03× faster** on this batch with `--jobs 3`. The default is still one file at a time.

<details>
<summary><strong>0.0.6 vs 0.0.7 and smart conversion</strong></summary>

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

</details>

**Test PC** · Ryzen 9 9950X3D · RTX 3090 · 64 GB DDR5-6000 CL30 1T · Samsung 9100 PRO NVMe

## Compiling on Windows

Install Visual Studio with **Desktop development with C++** and **C++ CMake tools for Windows**. Open Developer PowerShell for Visual Studio.

```powershell
git clone --branch 0.0.8 --single-branch https://github.com/cucu-labs/StreamMii.git
cd StreamMii
cmake -S . -B build -A x64
cmake --build build --config Release
.\build\Release\StreamMii.exe --version
```

CMake 3.20+ downloads nlohmann/json on the first build. You'll find `StreamMii.exe` in `build\Release`. FFmpeg and FFprobe are only needed at runtime.

## License

**[MIT + NO CLAUDE (MITNC-1.0)](LICENSE)** by [The Shop](https://github.com/the-shop/mitnc).

[nlohmann/json](JSON-LICENSE.txt) is covered by its own MIT license.
