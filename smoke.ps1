param([string]$Exe = ".\build\Release\StreamMii.exe")
$ErrorActionPreference = 'Stop'
$root = Join-Path ([System.IO.Path]::GetTempPath()) ("StreamMii-" + [guid]::NewGuid())
$source = Join-Path $root "Incoming"
$library = Join-Path $root "Library"
$episode = Join-Path $source "Show.S02E03-E04.mkv"
$target = Join-Path $library "TV Shows\S\Show\Season 02\Show - S02E03E04.mkv"
function Invoke-Batch {
    $log = & $Exe run $source -o $library @args
    if ($LASTEXITCODE) { throw "Batch failed: $log" }
    return $log
}
New-Item $source -ItemType Directory | Out-Null
try {
    & ffmpeg -v error -f lavfi -i testsrc2=size=320x240:rate=60 -t 2 -c:v libx264 $episode
    if ($LASTEXITCODE) { throw "Video fixture failed" }
    & ffmpeg -v error -f lavfi -i sine=duration=2 -metadata artist=Test -metadata album=Demo -metadata track=1 (Join-Path $source "Song.flac")
    if ($LASTEXITCODE) { throw "Audio fixture failed" }
    Set-Content (Join-Path $source "Show.S02E03-E04.en.srt") "1`n00:00:00,000 --> 00:00:01,000`nTest" -Encoding ASCII
    Invoke-Batch --dry-run
    if (Test-Path $library) { throw "Preview wrote files" }
    Invoke-Batch
    if (!(Test-Path $target) -or !(Test-Path (Join-Path $library "Audio\T\Test\Demo\01 - Song.mp3"))) { throw "Missing media" }
    $streams = (& ffprobe -v error -of json -show_streams $target | ConvertFrom-Json).streams
    if ($streams[0].width -ne 640 -or $streams[0].height -ne 480 -or $streams[0].avg_frame_rate -ne "30/1" -or $streams[1].codec_name -ne "subrip") { throw "Wrong video or subtitle format" }
    if (!((Invoke-Batch) -match '2 skipped')) { throw "Resume failed" }
    $before = (Get-FileHash $target).Hash
    Invoke-Batch --force
    if (!(Test-Path ($target -replace '\.mkv$', ' (2).mkv')) -or (Get-FileHash $target).Hash -ne $before) { throw "Collision handling failed" }
    Invoke-Batch --organize-only --category home-videos
    $copy = Join-Path $library "Home Videos\Incoming\Show.S02E03-E04.mkv"
    if ((Get-FileHash $copy).Hash -ne (Get-FileHash $episode).Hash) { throw "Copy differs" }
    "Passed"
} finally {
    Remove-Item -LiteralPath $root -Recurse -Force
}
