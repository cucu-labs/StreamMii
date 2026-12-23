# StreamMii 0.0.6

StreamMii converts your movies, shows and music for playback on the Wii via WiiMC and sorts them into folders for you.

I rewrote StreamMii in C++ for 0.0.6. If you've used the Python version before, the menu should look familiar. You can also just drag a folder onto `StreamMii.exe` now.

Also see [@motan1337](https://github.com/motan1337)'s alternative version, [StreamMii-Monolithic](https://github.com/motan1337/StreamMii-Monolithic).

## How do I use it?

1. [Download StreamMii.exe](https://github.com/cucu-labs/StreamMii/releases/download/0.0.6-cpp/StreamMii.exe) and put it somewhere you can write to.
2. Put `ffmpeg.exe` and `ffprobe.exe` in the same folder. If you already have both on your PATH, skip this step.
3. Drag your files or folder onto `StreamMii.exe`, pick where you want them saved and choose a category. Press Enter for Auto.
4. Choose 1 to convert or 2 to see where everything would go first.

You can still open the exe normally and type in the folders yourself. The defaults are `Incoming` and `Library` beside the exe. Create `Incoming` and put your files in it if you're using the defaults.

Windows 7 or newer, 64-bit. Make sure your build of FFmpeg runs on your version of Windows and includes libx264, AAC and libmp3lame. No Python or pip needed.

## How much faster is it?

I ran the Python and C++ versions on my Samsung 9100 PRO with the CPU back at stock settings (Eco Mode off) and the 3090 back at its default 350 W power limit. I tried both CPU and GPU encoding this time.

| What I timed | [0.0.5](https://github.com/cucu-labs/StreamMii/tree/0.0.5) (Python) | 0.0.6-cpp | Speedup |
| --- | ---: | ---: | ---: |
| Opening StreamMii with `--version` | 153.9 ms | 17.9 ms | 8.61x |
| Previewing a folder with 10 MKVs | 1.058 s | 0.286 s | 3.70x |
| Converting and checking a 25 second clip on the CPU (libx264) | 1.541 s | 0.890 s | 1.73x |
| Same clip on the RTX 3090 (NVENC) | 1.404 s | 0.772 s | 1.82x |

My specs:

- AMD Ryzen 9 9950X3D (16 cores, 32 threads)
- Gigabyte X870E AORUS MASTER
- 64 GB Kingston DDR5-6000 (2 x 32 GB, `KF560C30-32`), CL30-36-36-80, tRC 116
- NVIDIA GeForce RTX 3090
- Samsung 9100 PRO 2 TB NVMe SSD. Both versions of StreamMii, the input files and the output libraries were on this drive.
- Windows 11 Pro 26H2 x64, build 26300.9457

I used Python 3.14.10 for 0.0.5 and FFmpeg 9.0.1 for both. I ran each test once to warm up, then took the median of 5 runs per version, alternating which one went first. Each conversion started with an empty library.

The test clip was a 1280x720, 30 FPS test pattern with audio. I used 10 filenames pointing to the same clip for the preview. For the conversions I used the default 1000 kbps H.264 and 128 kbps AAC settings. I checked the encoder tags on every output to make sure the NVENC runs actually used the 3090. All the files came out at 640x360 with 750 frames.

These times include everything from launching StreamMii to closing it, including checking the converted file. If you're converting a two hour movie, most of that time goes into FFmpeg. For folder previews, 0.0.6 can check four files at a time.

## Categories

Auto sorts audio files into Audio, episodes into TV Shows and the rest into Movies. For example, `Show.S02E03-E04.mkv` ends up in `TV Shows\S\Show\Season 02\Show - S02E03E04.mkv`.

I added **Music Videos, Home Videos, Concerts, Podcasts and Audiobooks**. The first three keep the name of the folder your videos came from. Podcasts and Audiobooks use the artist, album and track tags just like Audio. M4B files are supported.

You can also pick Movies, TV Shows, Audio, Anime, K-Drama, Documentaries, Sports or Adult yourself. For Sports, type in the sport you want. Adult has solo, group, LGBT solo, LGBT group, JAV and hentai.

## A few examples

While you can do most of this from the menu, I thought I'd leave these here for anyone who wants to run it from a terminal.

```powershell
.\StreamMii.exe doctor
.\StreamMii.exe doctor --test-gpu
.\StreamMii.exe run "D:\Incoming" -o "E:\Library" --dry-run
.\StreamMii.exe run "D:\Incoming" -o "E:\Library" --encoder nvidia
.\StreamMii.exe run "D:\Show" -o "E:\Library" --category tv --title "Show" --season 0
.\StreamMii.exe run "D:\Races" -o "E:\Library" --category sports --sport F1
.\StreamMii.exe run "D:\Books" -o "E:\Library" --category audiobooks
.\StreamMii.exe run "D:\Clips" -o "E:\Library" --category home-videos --organize-only
.\StreamMii.exe run --help
```

`--organize-only` copies the files as they are. If a file didn't play on your Wii before, copying it won't fix that.

## Output

- Video goes into an MKV. H.264 Baseline level 3.0, 640x360 for widescreen or 640x480 otherwise, up to 30 FPS. Black bars are added where needed. MPEG-4 is available with `--profile mpeg4`.
- Audio tracks in videos are converted to stereo AAC at 128 kbps, 48 kHz. Audio files use the first track and are converted to stereo MP3 at 192 kbps, 44.1 kHz.
- Matching SRT, ASS, SSA and VTT files are copied alongside the video and embedded as SRT. Styling can change. Use `--subtitles none` to skip them. HDR needs to be converted to SDR first.
- CPU is the default. You can use NVIDIA NVENC, AMD AMF or Intel QSV for H.264. If the GPU encode fails, StreamMii retries on the CPU.

Settings are in option 5. The menu saves them in `StreamMii.json`. The CLI has its own defaults and accepts `--config file.json` with settings such as `{"encoder":"cpu","max_fps":25}`.

StreamMii keeps your originals. Running the same job again skips completed files, even in preview. Keep the `.streammii` folder in your library if you want to resume. `--force` makes another copy with a number at the end of the name.

If you're coming from 0.0.5, the old journal and menu settings don't carry over. This version uses filenames and local tags. OMDb lookups and automatic deletion are still in the [Python version](https://github.com/cucu-labs/StreamMii/tree/0.0.5).

## Building it yourself

Open a Visual Studio developer terminal with the C++ desktop tools and CMake installed.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
.\build\Release\StreamMii.exe doctor
.\smoke.ps1
```

CMake downloads [nlohmann/json 3.11.3](https://github.com/nlohmann/json/tree/v3.11.3) when you configure the build. The smoke test needs FFmpeg and FFprobe on PATH.

## License

[MIT + NO CLAUDE (MITNC-1.0)](LICENSE) by [The Shop](https://github.com/the-shop/mitnc). [nlohmann/json](JSON-LICENSE.txt) is under its own MIT license.
