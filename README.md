# StreamMii 0.0.4

**The latest non-vibecoded version of StreamMii.**

This is the original Python release. For the current version, see [StreamMii](https://github.com/cucu-labs/StreamMii).

> **Heads up** — Run this in a separate folder with copies of your media. It scans subfolders and can delete originals and subtitle files.

A simple tool that converts media into Wii compatible formats for smooth playback

## Features

- GPU acceleration support:
  - AMD
  - NVIDIA (NVENC)
  - Intel (QSV)
  - CPU fallback (not recommended due to lower quality/performance)
- Automatic media metadata handling

## Output Settings

- **Resolution:** 640x360  
- **Scaling:** Lanczos resampling  
- **Bitrate:** 1000 kbps
- **FPS:** 30 or lower 

## Supported Media Types

- Movies  
- TV Shows  
- Adult Content  
- Audio Content  
- Documentaries  
- K-Drama  
- Anime  
- Sports  
- More coming soon

## System Requirements

- `ffmpeg` installed and available in your system `PATH`
```bash
pip install guessit requests colorama
```
Or install everything by running:
```bash
pip install -r requirements.txt
```
