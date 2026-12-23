"""Compare travel modes using the existing sweep input files and rbtest."""
from argparse import ArgumentParser
import json
from pathlib import Path
import subprocess


def expand(spec):
    spec['compareRides'] = True
    for world in spec["worlds"]:
        routes = []
        for r in world["routes"]:
            for mode in ("foot", "road", "air"):
                start = list(r["from"])
                if mode == "air":
                    start[2] += 5400
                route = {k: r[k] for k in ("label", "to")}
                route.update({"from": start, "mode": mode, "ok": True, "detail": False})
                routes.append(route)
        world["routes"] = routes
    return spec


def check(spec, report):
    pairs = changed = 0
    sums = [0., 0., 0., 0.]
    timed = game_faster = map_faster = 0
    for source, world in zip(spec["worlds"], report["checks"], strict=True):
        assert source["id"] == world["id"]
        rs = world["routes"]
        assert len(rs) == len(source["routes"]) and len(rs) % 3 == 0
        for i in range(0, len(rs), 3):
            foot, road, air = rs[i:i+3]
            for r in (foot, road, air):
                assert r["label"] == source["routes"][i]["label"] and not r["error"]
                assert r["visible"] and r["distance"] > 0
            assert air["vertices"] == 2 and not air["pref"]
            if all("time" in x for x in (foot, road, air)):
                f, g, a = [x["time"] for x in (foot, road, air)]
                assert [f["kph"], g["kph"], a["kph"]] == [4, 30, 90]
                timed += 1
                game_faster += f["seconds"] > g["seconds"] > a["seconds"]
                map_faster += f["map"] > g["map"] > a["map"]
            pairs += 1
            changed += abs(foot["distance"] - road["distance"]) > 1 or abs(foot["pref"] - road["pref"]) > 1
            sums[0] += foot["distance"]
            sums[1] += foot["pref"]
            sums[2] += road["distance"]
            sums[3] += road["pref"]
    return dict(cases=pairs, changed=changed, timed=timed, fasterOnMap=map_faster,
                fasterOnClock=game_faster, footPreferredPct=100*sums[1]/sums[0],
                roadPreferredPct=100*sums[3]/sums[2])


def main():
    root = Path(__file__).resolve().parents[1]
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("inputs", type=Path, help="sweep-inputs.json or another connected route set")
    parser.add_argument("--stops", action="store_true", help="verify stops at 25, 50 and 75 percent of each route")
    parser.add_argument("--exe", type=Path, default=root/"build/windows/x64/releasedbg/rbtest.exe")
    parser.add_argument("--report", type=Path, help="check existing output for this set without rerunning")
    args = parser.parse_args()
    spec = expand(json.loads(args.inputs.read_text(encoding="utf-8")))
    if args.stops:
        spec["checkStops"] = True
    report = args.report
    if report is None:
        folder = root/"results"
        folder.mkdir(exist_ok=True)
        name = args.inputs.stem.removesuffix("-inputs") + ("-stops" if args.stops else "-modes")
        selected = folder/(name+".in.json")
        selected.write_text(json.dumps(spec), encoding="utf-8")
        report = folder/(name+".json")
        with (folder/(name+".log")).open("w", encoding="utf-8") as log:
            subprocess.run([args.exe, selected, report], stdout=log, check=True)
    output = json.loads(report.read_text(encoding="utf-8"))
    summary = check(spec, output)
    if args.stops:
        stops = [(r["time"]["mode"], s) for w in output["checks"] for r in w["routes"] for s in r["stops"]]
        assert len(stops) == 9 * summary["cases"]
        assert all(mode == "air" and s["continued"] and s["fullSeconds"]>0
                   and s["skip"] in ("no dry mesh near destination", "already there")
                   for mode, s in stops if "skip" in s)
        summary.update(partialTransfers=sum("seconds" in s for _, s in stops),
                       continuedFlights=sum("skip" in s for _, s in stops),
                       laterStopAvailable=sum(bool(s.get("laterStop")) for _, s in stops))
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    main()
