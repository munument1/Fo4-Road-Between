"""Run a forced low-INT branch search on every known dry route and compare its actual geometry."""
import argparse
import json
from pathlib import Path
import math
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def check(inputs):
    spec = json.loads(inputs.read_text(encoding="utf-8-sig"))
    spec.update(survey=True, compareRides=False)
    for world in spec["worlds"]:
        rows = []
        for index, route in enumerate(world["routes"]):
            case = {k: route[k] for k in ("label", "from", "to")}
            case.update(detail=True, ok=True, turnSeed=83 * index + 3, roll=1, intelligence=1 + index % 3)
            rows.extend([dict(case, wrongTurns=False), dict(case, wrongTurns=True)])
        world["routes"] = rows
    with tempfile.TemporaryDirectory(dir=ROOT / "results") as wd:
        temp = Path(wd).relative_to(ROOT)
        source, output = temp / "cases.json", temp / "routes.json"
        (ROOT / source).write_text(json.dumps(spec), encoding="utf-8")
        subprocess.run(["build/windows/x64/releasedbg/rbtest.exe", source, output],
                       check=True, stdout=subprocess.DEVNULL, cwd=ROOT)
        data = json.loads((ROOT / output).read_text(encoding="utf-8"))
    seen = changed = 0
    extras = []
    for world, group in zip(spec["worlds"], data["checks"], strict=True):
        routes = group["routes"]
        assert len(routes) == len(world["routes"])
        for i in range(0, len(routes), 2):
            seen += 1
            base, turn = routes[i:i + 2]
            level = world["routes"][i]["intelligence"]
            assert base["detour"] == 0 and base["error"] == turn["error"] == ""
            extra = turn["detour"]
            if not extra:
                assert base["path"] == turn["path"] and base["distance"] == turn["distance"]
                continue
            changed += 1
            points = turn["path"]
            assert 0 < extra <= min(21000, base["distance"] * (.25 - .05 * level)) + .05
            assert base["distance"] >= 8400 and points != base["path"]
            assert base["path"][0] == points[0] and base["path"][-1] == points[-1]
            assert math.isclose(turn["distance"], base["distance"] + extra, abs_tol=.1)
            actual = sum(math.dist(p, q) for p, q in zip(points, points[1:]))
            assert math.isclose(actual, turn["distance"], rel_tol=2e-5, abs_tol=.25)
            extras.append(extra / 70)
    print(inputs.name, "routes", seen, "actual detours", changed, "unchanged", seen-changed,
          "max metres", round(max(extras, default=0), 2), flush=True)
    return seen, changed


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Run without -O")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("inputs", nargs="+", type=Path)
    batches = [check(p) for p in parser.parse_args().inputs]
    assert sum(n for _, n in batches) > 0, "No detours exercised"
    print("PASS unchanged endpoints, length, caps, fallback and actual dry-route geometry")
