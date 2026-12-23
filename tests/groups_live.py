"""Variable-size encounters in an already connected, disposable RoutesQA COC session.

See BUILD.ko.md for the isolated profile and settings. No faction or quest commands.
"""
import argparse
import json
import math
import time

import harness as hh
import journey_live as live

START = (916, -20931, 481)
TARGET = (-10054, -1034, 466)
BUTTON = {"friendly": "1", "approach": "4", "miss": "3", "strike": "3", "spotted": "1", "lost": "2"}
CIVILIAN = {"friendly", "miss", "strike"}
NAMES = {"merchants", "settlers"}
LOW = (1, 1, 1, 1, 1, 1, 1)


def stats(values):
    for key, value in zip("strength perception endurance charisma intelligence agility luck".split(), values):
        hh.call("console.run", command=f"player.setav {key} {value}")
    hh.frames(12)


def rewind(origin):
    # Stop here commits a partial journey. To replay the same offer, use
    # the QA-only capture client to simulate loss of the travel window.
    assert hh.client(dropTravel=origin["travel"]["sequence"])["dropped"]
    row = live.until("preview")
    state = row["travel"]
    assert row["player"] == origin["player"]
    # Losing the panel can dismiss the map. Allow only a little natural
    # clock drift, far below the smallest simulated travel charge.
    assert abs(state["days"] - origin["travel"]["days"]) * 1440 < .25
    assert not state["contact"] and not state["spawned"] and not state["elapsed"]
    hh.frames(16)


def resume_map():
    if "FUSIONUI_PauseCursorMenu" not in hh.call("input.state").get("menus", []):
        hh.key("M")
        hh.frames(24)


def dismiss_map():
    if "FUSIONUI_PauseCursorMenu" in hh.call("input.state").get("menus", []):
        hh.key("Escape")
        hh.frames(32)
    live.wait_for_view()


def prepare(scenario, desired, target=TARGET):
    for _ in range(16):
        stats(LOW)
        base = live.preview(target)
        cfg = base["travel"]["settings"]
        assert cfg["limit"] == 1 and cfg["chance"] == 100 and cfg["uncertainGroups"] and cfg["identifyPer"] >= 2
        assert not cfg["vanilla"] and cfg["passTime"] and cfg["difficulty"] == 1
        if scenario in CIVILIAN:
            assert cfg["friendly"] == 100 and cfg["hostile"] == 0
        else:
            assert cfg["hostile"] == 100
        hh.key("F7")
        masked = live.until("choice")
        t = masked["travel"]
        assert t["scene"] == "group" and "localName" not in t and not t["spawned"] and len(t["options"]) == 4
        assert not t["groupSize"]
        assert t["special"] == list(LOW) and not t["battle"] and not t["contact"]
        assert [o["minutes"] for o in t["options"]] == [2, 8, 0, 0]
        hh.composite(f"group-{scenario}-hidden")
        rewind(masked)
        resume_map()
        stats((1, cfg["identifyPer"], 1, 1, 1, 1, 1))
        hh.key("F7")
        seen = live.until("choice")
        scene = seen["travel"]["scene"]
        assert scene not in {"group", "hostile", "friendly"}
        assert (scene in NAMES) == (scenario in CIVILIAN)
        assert seen["travel"]["at"] == t["at"] and 1 <= seen["travel"]["groupSize"] <= 5
        assert len(seen["travel"]["options"]) == (2 if scene in NAMES else 4)
        hh.composite(f"group-{scenario}-identified")
        rewind(masked)
        if scene == "local":
            assert cfg["localGroups"] and "localName" in seen["travel"]
        if desired and desired != scene:
            dismiss_map()
            continue
        resume_map()
        # Attacking a peaceful group is possible only while the party is unknown.
        stats((10,) * 7 if scenario == "friendly" else (10, 1, 10, 10, 10, 10, 10) if scenario == "strike" else LOW)
        hh.key("F7")
        repeat = live.until("choice")
        assert repeat["travel"]["at"] == t["at"]
        hh.key(BUTTON[scenario])
        result = live.until("result")
        r = result["travel"]
        if not r["contact"] or (scenario == "miss" and r["won"]) or (scenario == "strike" and not r["won"]):
            # Only the failure scenarios require a failed roll. Reset before
            # commitment and plan a new preview if that outcome did not occur.
            rewind(masked)
            dismiss_map()
            continue
        assert r["delay"] == {"lost": 13, "spotted": 2}.get(scenario, 0)
        assert r["elapsed"] == t["elapsed"] + r["delay"]
        assert r["spotted"] == (scenario == "spotted") and r["lost"] == (scenario == "lost")
        assert r["firstStrike"] == (scenario == "strike")
        assert r["scene"] == (scene if scenario == "friendly" else "group")
        assert r["groupSize"] == (seen["travel"]["groupSize"] if scenario == "friendly" else 0)
        assert r["battle"] == (scenario in {"strike", "miss"})
        assert result["player"] == masked["player"] and not r["spawned"] and r["days"] == repeat["travel"]["days"]
        hh.composite(f"group-{scenario}-result")
        return [base, masked, seen, result]
    raise RuntimeError("Requested scene or roll not encountered. No journey committed.")


def resume(scenario, rows):
    hh.key("Enter")  # exactly once
    samples = []
    deadline = time.monotonic() + live.LIMIT
    while time.monotonic() < deadline:
        try:
            hh.frames(4)
            row = hh.route()
            menus = hh.call("input.state").get("menus", [])
        except RuntimeError as exc:
            if "game thread did not run the request in time" in str(exc):
                continue
            raise
        t = row["travel"]
        obscured = bool({"FaderMenu", "LoadingMenu"}.intersection(menus))
        samples.append([t["days"], t["phase"], obscured, t["combat"], t["spawned"]])
        assert not (obscured and t["spawned"])
        if t["phase"] in {"finished", "failed"}:
            break
    else:
        raise TimeoutError(samples[-1])
    rows.append(row)
    hh.shot(f"group-{scenario}-world")
    hh.frames(24)
    later = hh.route()
    rows.extend([later, samples])
    assert t["code"] == (7 if scenario == "friendly" else 2), t
    assert t["scene"] == rows[2]["travel"]["scene"] and t["elapsed"] == rows[3]["travel"]["elapsed"]
    assert math.dist(row["player"], t["at"]) < 260
    assert (t["days"] - rows[3]["travel"]["days"]) * 1440 >= t["elapsed"] - .05
    members = live.check_group(t, rows[2]["travel"]["groupSize"])
    dist = math.dist(members[0]["spawnAt"][:2], t["at"][:2])
    assert (365 <= dist <= 421) if scenario == "spotted" else (dist >= 587.99)
    if scenario == "strike":
        assert abs(t["damage"] / (t["foeHealth"] + t["damage"]) - .35) < .001
    else:
        assert t["damage"] == 0
    fighting = scenario != "friendly"
    assert any(r["travel"]["combat"] == fighting and
               len(r["travel"].get("members", [])) == len(members) and
               all(m["combat"] == fighting for m in r["travel"]["members"]) for r in (row, later))
    print(f"PASS {scenario} with {t['scene']}, {round(dist/70, 2)} m to leader, "
          f"levels {[m['level'] for m in members]}, {t['damage']} opening damage, {t['elapsed']} game minutes")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("scenario", choices=BUTTON)
    parser.add_argument("--scene", help="Optional requested group for a focused test")
    parser.add_argument("--region", help="Current exterior world editor ID for a regional test")
    parser.add_argument("--target", type=float, nargs=3, metavar=("X", "Y", "Z"))
    args = parser.parse_args()
    if bool(args.region) != bool(args.target):
        parser.error("--region and --target must be given together")
    hh.h = hh.connect()
    rows = []
    try:
        initial = live.wait_for_view()
        assert initial["worldName"] == (args.region or "NukaWorld") and initial["travel"]["phase"] == "idle"
        assert initial["canPick"] and not initial["points"]
        if not args.region:
            assert math.dist(initial["player"], START) < 100
        rows = prepare(args.scenario, args.scene, args.target or TARGET)
        resume(args.scenario, rows)
    finally:
        if rows:
            (hh.out / f"group-{args.scenario}.json").write_text(json.dumps(rows, indent=1), encoding="utf8")
        hh.h.close()


if __name__ == "__main__":
    main()
