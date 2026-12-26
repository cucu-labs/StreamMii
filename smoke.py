"""Exercise the native CLI with generated media and isolated user settings."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.stdout.reconfigure(errors="backslashreplace")
exe = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp).resolve()
    env = dict(os.environ, HOME=str(root), XDG_CONFIG_HOME=str(root / "config"),
               XDG_STATE_HOME=str(root / "state"), APPDATA=str(root / "profile"),
               LOCALAPPDATA=str(root / "local"))

    def run(*args, keys=""):
        result = subprocess.run([exe, *args], input=keys, encoding="utf-8", cwd=root,
                                env=env, stdout=subprocess.PIPE, timeout=90)
        print(result.stdout)
        result.check_returncode()
        return result.stdout

    assert "0.1.0" in run("--version")
    assert str(root) in run("--settings-path")
    assert "MAIN MENU" in run(keys=f"{root}/clips\n{root}/out\n0\n")
    source = root / "clips"
    source.mkdir(exist_ok=True)
    clip = source / "Film $1 (日本).mkv"
    subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "smptebars=size=320x240:rate=25",
                    "-f", "lavfi", "-i", "anullsrc", "-t", "2", "-c:v", "libx264", "-c:a", "aac",
                    clip], check=True)
    (source / "Film 2.mkv").write_bytes(clip.read_bytes())
    assert "Estimated output" in run("scan", source)
    assert "2 cached probes" in run("scan", source)
    args = ["run", source, "-o", "out", "--title", "Test", "--jobs", "2"]
    run(*args, "--dry-run")
    assert not (root / "out").exists()
    run(*args, "--report", "results.json")
    rows = json.loads((root / "results.json").read_text(encoding="utf-8"))
    assert [Path(row["output"]).name for row in rows] == ["Test.mkv", "Test (2).mkv"]
    assert "2 skipped" in run(*args)
    assert "[OK]    2" in run("scan", "out")
    run("run", "out", "-o", "remux", "--report", "copy.json")
    copied = json.loads((root / "copy.json").read_text(encoding="utf-8"))
    assert len(copied) == 2 and all(r["video"] == "copy" for r in copied)
    clip.with_suffix(".srt").write_text("1\n00:00:00,000 --> 00:00:01,000\nTest\n", encoding="utf-8")
    run("run", clip, "-o", "samples-test", "--sample", "--jobs", "auto", "--encoder", "cpu")
    sample = next((root / "samples-test" / "Samples").rglob("*.mkv"))
    streams = json.loads(subprocess.check_output(
        ["ffprobe", "-v", "error", "-show_streams", "-of", "json", sample]))["streams"]
    assert any(stream["codec_type"] == "subtitle" for stream in streams)
    print("Passed")