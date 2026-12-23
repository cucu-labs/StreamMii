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
    # Different folders, a shared output name and similar subtitle prefixes.
    # Probes may finish in any order, but the first input must keep the first name.
    $source = Join-Path $root "Series"
    $library = Join-Path $root "Sorted"
    $other = Join-Path $source "Other"
    New-Item $other -ItemType Directory -Force | Out-Null
    Copy-Item $episode (Join-Path $source "A.mkv")
    Copy-Item $episode (Join-Path $source "AB.mkv")
    Copy-Item $episode (Join-Path $other "A.mkv")
    Set-Content (Join-Path $source "a.en.srt") "first" -Encoding ASCII
    Set-Content (Join-Path $source "AB.ro.srt") "second" -Encoding ASCII
    Set-Content (Join-Path $other "A.en.srt") "third" -Encoding ASCII
    $plan = Invoke-Batch --dry-run --organize-only --title Film
    $actual = Invoke-Batch --organize-only --title Film
    $planned = @($plan -match '^preview  ' -replace '^preview  ', '')
    $copied = @($actual -match '^copied  ' -replace '^copied  ', '')
    if ($planned.Count -ne 3 -or ($planned -join '|') -ne ($copied -join '|')) {
        throw "Preview and copy order differ"
    }
    $folder = Join-Path $library "Movies\F\Film"
    if ((Get-Content (Join-Path $folder "Film.en.srt")) -ne "first" -or
        (Get-Content (Join-Path $folder "Film (2).ro.srt")) -ne "second" -or
        (Get-Content (Join-Path $folder "Film (3).en.srt")) -ne "third" -or
        @(Get-ChildItem $folder -Filter "*.srt").Count -ne 3) {
        throw "Subtitles were mixed between files or folders"
    }
    "Passed"
} finally {
    Remove-Item -LiteralPath $root -Recurse -Force
}
