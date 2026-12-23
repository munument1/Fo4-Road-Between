"""Projection tests using the research tree's real Commonwealth and Nuka-World inputs.
All output goes to dash-* reports. Uses the same C++ layout code as the game DLL.
"""
import json
import os
from pathlib import Path
import subprocess

from shapely.geometry import LineString, Polygon, box
from shapely.ops import unary_union

root = Path(__file__).resolve().parents[2]
out = root / "native/results"
exe = Path(os.getenv("RB_TEST_EXE", root / "native/build/windows/x64/releasedbg/rbtest.exe"))
load = lambda path: json.loads(path.read_text(encoding="utf-8-sig"))


def run(name, config):
    config["dashAudit"] = True
    src = out / f"dash-{name}-inputs.json"
    raw = out / f"dash-{name}-raw.json"
    src.write_text(json.dumps(config, ensure_ascii=False), encoding="utf-8")
    with (out / f"dash-{name}.log").open("wb") as log:
        subprocess.run([exe, src, raw], stdout=log, stderr=subprocess.STDOUT, check=True)
    data = load(raw)
    assert data["skipped"] == 0 and all(w["skipped"] == 0 for w in data["checks"])
    return [r for w in data["checks"] for r in w["routes"]]


def main():
    cfg = load(out / "nuka-sweep-inputs.json")
    nuka = cfg["worlds"][0]
    for r in nuka["routes"]:
        r["outline"] = all(s in r["label"] for s in ("Nuka-Town USA", "Galactic Zone"))
    # Match the gate test in HeadlessHarness exactly, as distinct from a map marker pick.
    nuka["routes"].append(dict(label="gate", detail=True, ok=True, outline=True,
                               **{"from": [915.629150390625, -20931.025390625, 481.2297668457031],
                                  "to": [-10054, -1034, 466]}))
    picks = load(out / "pick-inputs.json")["worlds"][0]["routes"]
    nuka["routes"].extend(dict(r, outline=True) for r in picks)
    cw = load(out / "sample.json")["worlds"][0]
    r = dict(label="SanctuaryExt to Diamond City", detail=True, ok=True, outline=True)
    r.update({"from": [-80351.9921875, 89600., 7784.29736328125], "to": [-15911, -31131, 1344]})
    cw["routes"] = [r]
    cfg["worlds"].append(cw)
    rows = run("audit", cfg)
    assert len(rows) == 185 and all(len(r["views"]) == 6 for r in rows)
    prev = load(out / "nuka-sweep-raw.json")["checks"][0]["routes"]
    assert len(prev) == 180
    for a, b in zip(rows, prev):
        assert a["label"] == b["label"] and a["path"] == b["path"]
    # This is a 2D check against the independently measured, rounded plan-view deck
    # and shoreline polygons in crossing-view.json. It is not a collision test.
    plan = load(out / "crossing-view.json")
    decks = unary_union([Polygon(ring).buffer(0) for piece in plan["decks"] for ring in piece])
    water = unary_union([Polygon(ring).buffer(0) for ring in plan["water"]])
    window = box(*load(out / "crossing.json")["bounds"])
    cases, max_delta = [], 0.
    for row in rows:
        if "outline" not in row["views"][0]:
            continue
        full = LineString([p[:2] for p in row["path"]])
        for view in row["views"]:
            line = LineString(view["outline"])
            delta = full.hausdorff_distance(line) * view["pixelsPerUnit"]
            max_delta = max(max_delta, delta)
            assert delta <= .654, (row["label"], delta)
            if row is rows[-1]:
                continue
            section = line.intersection(window).intersection(water)
            if section.length == 0:
                continue
            cases.append(dict(route=row["label"], pxPerUnit=view["pixelsPerUnit"],
                              waterLength=section.length, offDeck=section.difference(decks).length))
    assert len(cases) >= 30 and max(c["offDeck"] for c in cases) < 1, cases
    report = dict(pluginCount=len(cfg["files"]), nukaPairs=180, identicalPaths=180,
                  extraPicks=len(picks), gate=rows[180]["vertices"], commonwealth=rows[-1]["vertices"],
                  layouts=sum(len(r["views"]) for r in rows), measuredOutlines=sum(
                      len(r["views"]) for r in rows if "outline" in r["views"][0]),
                  maxDeviationPx=max_delta, bridgeCrossings=len(cases), maxOffDeck=max(c["offDeck"] for c in cases))
    print(json.dumps(report, indent=2))
    report["deckSamples"] = cases
    (out / "dash-audit.json").write_text(json.dumps(report, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
