"""Dry-run the real catalog on a supplied, ordered rbtest input. No game, MO2 or save writes."""
import argparse
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
EXE = ROOT / "build/windows/x64/releasedbg/rbtest.exe"


def evaluate(order, worlds):
    with TemporaryDirectory(prefix="rb-survey-") as temp:
        cfg = Path(temp) / "input.json"
        report = Path(temp) / "report.json"
        cfg.write_text(json.dumps(dict(files=order, areas=worlds, worlds=[])), encoding="utf8")
        result = subprocess.run([EXE, cfg, report], capture_output=True)
        if result.returncode:
            raise RuntimeError((result.stdout + result.stderr).decode("utf8", "replace")[-1800:])
        return json.loads(report.read_text(encoding="utf8"))


def summarize(loaded, worlds):
    report = evaluate(loaded, list(worlds))
    summary = []
    for area in report["areas"]:
        if not area["custom"]:
            continue
        actors = area["actors"]
        ordinary = [a for a in actors if not a["enemyOnly"]]
        entry = dict(world=f"{area['id']:08X}", label=worlds[area["id"]], candidates=len(actors),
                     enemyOnly=len(actors) - len(ordinary), ranks={})
        for level in (1, 5, 12, 25, 50, 100):
            available = {a["faction"] for a in ordinary if a["min"] <= level}
            entry["ranks"][level] = len(available)
        summary.append(entry)
    return dict(index_ms=report["index_ms"], plugins=report["plugins"], skipped=report["skipped"],
                surveyed=len(summary), withCandidates=sum(bool(w["candidates"]) for w in summary),
                withOrdinary=sum(bool(w["ranks"][100]) for w in summary), worlds=summary)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("config", type=Path, help="rbtest JSON listing files in actual load order with runtime prefixes")
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    cfg = json.loads(args.config.read_text(encoding="utf-8-sig"))
    order = cfg["files"]
    worlds = {w["id"]: w.get("label", "") for w in cfg.get("worlds", [])}
    for key in cfg.get("areas", []):
        worlds.setdefault(key, "")
    if not worlds:
        worlds = dict.fromkeys(evaluate(order, [])["worlds"], "")
    summary = summarize(order, worlds)
    print({k: v for k, v in summary.items() if k != "worlds"})
    print("Only static evidence. Current hostility, membership and live template safety can change these counts.")
    if args.report:
        args.report.write_text(json.dumps(summary, indent=2, ensure_ascii=False), encoding="utf8")
    else:
        print(json.dumps(summary["worlds"], indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
