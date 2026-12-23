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
    # Move the EXE between installs and confirm that preferences follow the user.
    $install = Join-Path $root "Install"
    $otherInstall = Join-Path $root "Moved"
    New-Item $install,$otherInstall -ItemType Directory | Out-Null
    $legacy = Join-Path $install "StreamMii.json"
    $first = Join-Path $install "StreamMii.exe"
    $second = Join-Path $otherInstall "StreamMii.exe"
    Copy-Item $Exe $first
    Copy-Item $Exe $second
    $example = @{input=$source;library=$library;settings=@{encoder="cpu";video_bitrate=950}}
    $example | ConvertTo-Json | Set-Content $legacy -Encoding UTF8
    $savedAppData = $env:APPDATA
    try {
        $env:APPDATA = Join-Path $root "Profile"
        $prefs = Join-Path $env:APPDATA "StreamMii\StreamMii.json"
        "0" | & $first | Out-Null
        if ($LASTEXITCODE -or (Get-Content $prefs -Raw | ConvertFrom-Json).settings.video_bitrate -ne 950) {
            throw "Could not import 0.0.6 preferences"
        }
        @("8","7","1250","0","0") | & $second | Out-Null
        if ($LASTEXITCODE -or (Test-Path (Join-Path $otherInstall "StreamMii.json"))) {
            throw "Moved EXE still uses the installation folder"
        }
        $screen = @("8","0","0") | & $first
        if ($LASTEXITCODE -or !($screen -match '1250 kbps') -or
            (Get-Content $legacy -Raw | ConvertFrom-Json).settings.video_bitrate -ne 950) {
            throw "Legacy file was modified or took priority over AppData"
        }
    } finally {
        $env:APPDATA = $savedAppData
    }

    # Keep compatible video and AAC, encode the incompatible second audio track.
    $mixed = Join-Path $root "Mixed.mkv"
    & ffmpeg -v error -f lavfi -i color=size=640x360:rate=25 -f lavfi -i sine=sample_rate=48000 `
        -map 0:v -map 1:a -map 1:a -t 3 -c:v libx264 -profile:v baseline -level:v 3.0 `
        -ac 2 -c:a:0 aac -b:a:0 96k -c:a:1 flac $mixed
    if ($LASTEXITCODE) { throw "Mixed fixture failed" }
    $report = Join-Path $root "smart.json"
    & $Exe run $mixed -o $library --report $report
    if ($LASTEXITCODE) { throw "Smart conversion failed" }
    $row = (Get-Content $report -Raw | ConvertFrom-Json)[0]
    if ($row.video -ne "copy" -or !$row.audio_copy[0] -or $row.audio_copy[1]) {
        throw "Unexpected stream selection"
    }
    $hashes = & ffmpeg -v error -i $mixed -map 0:v -map 0:a -c copy -f streamhash -
    $result = & ffmpeg -v error -i $row.output -map 0:v -map 0:a -c copy -f streamhash -
    if ($LASTEXITCODE -or $hashes.Count -ne 3 -or $result.Count -ne 3 -or
        $result[0] -ne $hashes[0] -or $result[1] -ne $hashes[1] -or $result[2] -eq $hashes[2]) {
        throw "Stream copy did not preserve the expected tracks"
    }
    $retry = Join-Path $root "failed.json"
    ConvertTo-Json -InputObject @(@{source=$episode;status="converted"},@{source=$mixed;status="failed"}) | Set-Content $retry -Encoding UTF8
    $retryLog = & $Exe run $mixed $episode -o $library --retry-failed $retry --dry-run --reencode
    if ($LASTEXITCODE -or !($retryLog -match '1 total, 0 skipped') -or
        !($retryLog -match 'Plan: encode') -or ($retryLog -match 'Show.S02')) {
        throw "Retry should only include the failed input"
    }
    "Passed"
} finally {
    Remove-Item -LiteralPath $root -Recurse -Force
}
