"""Check FastKit from a clean import or validate two existing Godot logs."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent


def read_checked(path):
    log = Path(path).read_text(encoding="utf-8", errors="replace")
    failures = [s for s in log.splitlines() if "ERROR:" in s or "FATAL:" in s]
    if failures:
        raise RuntimeError("\n".join(failures[:5]))
    return log


def summarize(smoke, bench):
    smoke_log = read_checked(smoke)
    for marker in ["PASS FastJobs DAG", "Large table lit cells 2048", "PASS Paper Wings"]:
        if marker not in smoke_log:
            raise RuntimeError(f"Missing check: {marker}")
    payload = next((s[6:] for s in read_checked(bench).splitlines() if s.startswith("BENCH ")), "")
    report = json.loads(payload)
    for label in ("CPU", "GPU", "GPU + ordered batches", "Table", "Table 2048"):
        row = report[label]
        if row["frame_ms"]["count"] != 240 or row["draws"]["max"] < 1:
            raise RuntimeError(f"Invalid sample set: {label}")
        print(f'{label:24} {row["frame_ms"]["mean"]:.3f} ms  P99 {row["frame_ms"]["p99"]:.3f} ms')
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--godot", default="godot")
    parser.add_argument("--logs", type=Path, nargs=2, metavar=("SMOKE", "BENCH"))
    parser.add_argument("--out", type=Path, default=Path("fastkit-report.json"))
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        base = Path(folder)
        py = [sys.executable, "-B"]
        subprocess.run(py + ["-m", "unittest", "discover", "-s", "tests"], cwd=ROOT/"fastload", check=True)
        subprocess.run(py + ["fastload/tools/analyze_dependencies.py", "demo", "res://main.gd",
                             "--out", str(base/"graph.json")], cwd=ROOT, check=True)
        if args.logs:
            report = summarize(*args.logs)
        else:
            def godot(log, *flags):
                subprocess.run([args.godot, "--path", str(ROOT/"demo"), "--audio-driver", "Dummy",
                                "--log-file", str(base/log), *flags], timeout=180, check=True)
                read_checked(base/log)
            godot("import.log", "--headless", "--import")
            godot("smoke.log", "--", "--smoke")
            godot("bench.log", "--disable-vsync", "--", "--bench")
            report = summarize(base/"smoke.log", base/"bench.log")
        args.out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
