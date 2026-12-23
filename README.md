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

I was curious how much of a difference rewriting this in C++ would actually make since FFmpeg still does the encoding, so I ran both versions on my PC.

| What I timed | [0.0.5](https://github.com/cucu-labs/StreamMii/tree/0.0.5) (Python) | 0.0.6-cpp | Speedup |
| --- | ---: | ---: | ---: |
| Opening StreamMii with `--version` | 162 ms | 14 ms | 11.65x |
| Previewing a folder with 10 MKVs | 1.073 s | 0.296 s | 3.63x |
| Converting and checking one 25 second video | 2.131 s | 0.901 s | 2.36x |

My specs:

- AMD Ryzen 9 9950X3D (16 cores, 32 threads)
- Gigabyte X870E AORUS MASTER
- 64 GB Kingston DDR5-6000 (2 x 32 GB)
- NVIDIA GeForce RTX 3090
- Seagate BarraCuda 4 TB **ST4000DM004** (ST4000DM004-2CV104), 5400 RPM SATA HDD, **[SMR](https://www.seagate.com/content/dam/seagate/en/content-fragments/products/datasheets/barracuda-3-5/3-5-barracudaDS2131-3-US2501-en_US.pdf#page=2)** (shingled magnetic recording). Both the source files and the output were on this drive.
- Windows 11 Pro 26H2 x64, build 26300.9457

I used Python 3.14.10 for 0.0.5 and FFmpeg 9.0.1 for both. One warm-up, then the median of 5 runs per version, alternating which one ran first. Each conversion started with an empty library.

The test video was a 1280x720, 30 FPS test pattern with audio. I used 10 filenames pointing to the same clip for the preview. Both versions encoded all 750 frames at 640x360 using libx264 on the CPU, medium preset, 1000 kbps and 128 kbps AAC. The 3090 sat this one out.

The timer starts when you launch the program and stops when it exits. 0.0.6 can check up to four files at a time in preview. For a two hour movie you'll spend most of that time in FFmpeg anyway, so don't expect it to finish in half the time.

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
