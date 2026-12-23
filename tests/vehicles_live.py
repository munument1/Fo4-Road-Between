"""Exercise a mounted journey in a running, isolated RoutesQA COC session.
The caller seats the test character first. This test never moves a vehicle itself.
"""
import argparse
import json
import math
import re
import time

import harness as hh
import journey_live as live


def test(mode, target, name, contact=False, drive_past=False):
    assert re.fullmatch("[a-zA-Z0-9_-]+", name)
    here = hh.route()
    original = here["ride"]
    assert original["mode"] == mode and original["ref"] and original["seat"] == 1
    assert here["canPick"] and here["travel"]["phase"] in ("idle", "preview", "finished", "failed")
    row = live.preview(target)
    return exercise(row, name, contact, drive_past)


def exercise(row, name, contact=False, drive_past=False):
    assert re.fullmatch("[a-zA-Z0-9_-]+", name)
    ride = row["ride"]
    mode = ride["mode"]
    t = row["travel"]
    assert mode in ("road", "air") and ride["ref"] and ride["seat"] == 1
    assert ride["ref"] == t["vehicle"] and t["transport"] == mode and t["phase"] == "preview"
    assert not t["blocked"] and row["points"] >= 2
    if mode == "air":
        assert row["points"] == 2
    cfg = t["settings"]
    assert t["rideGuard"] and not t["protectedVehicle"]
    kph = cfg["roadKph"] if mode == "road" else cfg["airKph"]
    assert t["speedKph"] == kph and t["rideSecondsLeft"] == math.ceil(t["total"] * 3.6 / kph)
    assert t["allowStops"] == (mode == "road" and cfg["vehicleEncounters"])
    assert not (contact and drive_past)
    expect_group = contact or drive_past
    assert expect_group == t["allowStops"]
    if expect_group:
        assert cfg["chance"] == 100 and not cfg["vanilla"]
        assert cfg["hostile"] == 100 or (not cfg["hostile"] and cfg["friendly"] == 100)
        if drive_past:
            assert cfg["limit"] == 1 or t["total"] < 1000
    else:
        assert cfg["chance"] == 100 and cfg["limit"] > 0 and cfg["vanilla"]
    assert t["total"] > 120
    output = hh.out / (name + "-states.json")
    records = [row]
    hh.composite(name + "-preview")
    hh.key("F7")
    moving = live.until("moving")
    assert moving["ride"] == ride
    deadline = time.monotonic() + 35
    while time.monotonic() < deadline:
        now = hh.route()
        state = now["travel"]
        if state["travelled"] >= t["total"] * (.17 if expect_group else .4) or state["phase"] != "moving":
            break
        hh.frames(4)
    assert state["phase"] == "moving" and now["ride"] == ride and not state["stops"]
    assert math.dist(now["player"], row["player"]) < 8
    hh.composite(name + "-moving")
    records.append(now)
    stop = live.until("arriving", "choice")
    records.append(stop)
    if expect_group:
        choice = stop["travel"]
        assert choice["phase"] == "choice" and len(choice["options"]) == 2
        assert all(o == {"stat": -1, "chance": 100, "minutes": 0, "available": True} for o in choice["options"])
        if choice["special"][1] < cfg["identifyPer"]:
            assert not choice["groupSize"]
        else:
            assert 1 <= choice["groupSize"] <= 5
        assert not choice["spawned"] and not choice["site"] and choice["stops"] == 1
        hh.composite(name + "-contact")
        for removed in ("3", "4"):
            hh.key(removed)
            hh.frames(8)
            assert hh.route()["travel"]["phase"] == "choice"
        hh.key("2" if contact else "1")
        result = live.until("result" if contact else "moving")
        v = result["travel"]
        assert v["groupSize"] == (choice["groupSize"] if contact else 0)
        assert v["contact"] == contact and not v["spawned"] and result["ride"] == ride
        assert not v["firstStrike"] and not v["lost"] and not v["spotted"]
        assert not v["roll"] and not v["delay"] and v["eta"] == choice["eta"]
        records.append(result)
        if contact:
            if choice["scene"] == "group":
                assert v["scene"] == "group" and not v["battle"]
            hh.composite(name + "-confirm")
            hh.key("Enter")
        else:
            assert v["scene"] == "none" and not v["battle"]
            arriving = live.until("arriving", "choice")
            assert arriving["travel"]["phase"] == "arriving"
            records.append(arriving)
    else:
        assert stop["travel"]["phase"] == "arriving" and not stop["travel"]["stops"]
        assert not stop["travel"]["site"] and stop["travel"]["scene"] == "none"
    frames = []
    deadline = time.monotonic() + 165
    while time.monotonic() < deadline:
        hh.frames(5)
        state = hh.route()
        v = state.get("travel", {})
        frame = [v.get("phase"), state.get("ride"), v.get("spawned")]
        if not frames or frames[-1] != frame:
            frames.append(frame)
        if v.get("phase") in ("finished", "failed"):
            break
    else:
        raise TimeoutError(frames[-5:])
    records.append(state)
    hh.frames(24)
    last = hh.route()
    records.append(last)
    output.write_text(json.dumps({"states": records, "transitions": frames}, indent=2), encoding="utf8")
    hh.shot(name + "-world")
    v = last["travel"]
    print(mode, hex(ride["ref"]), "arrival", last.get("ride"), v["phase"], v["code"],
          "stops", v["stops"], "minutes", round((v["days"]-t["days"])*1440, 3), flush=True)
    assert v["phase"] == "finished" and ride == last["ride"] and last["world"] == row["world"]
    assert math.dist(last["player"][:2], v["at"][:2]) < 1600 and last["points"] == 0
    # Stop the clock at completion. The 24 frames used for the subsequent
    # camera/seat assertions already run in the live world at normal time scale.
    elapsed_seconds = (state["travel"]["days"] - t["days"]) * 86400
    planned = math.ceil(v["travelled"] * 3.6 / kph) if cfg["passTime"] else 0
    # Loading, normal clock ticks with the map closed and the GameDaysPassed
    # float can cause drift. Store raw values for inspection, too.
    assert planned - 3 <= elapsed_seconds <= planned + 120, (planned, elapsed_seconds)
    assert v["protectedVehicle"] in (0,ride["ref"])
    print("Ride clock target", planned, "seconds, actual", round(elapsed_seconds, 2),
          "blocked vehicle hits", v["blockedVehicleDamageEvents"], flush=True)
    if t["view"] in ("first", "third"):
        assert v["view"] == t["view"], (t["view"], v["view"])
    # A valid HUD and a seated driver alone do not prove that the world
    # renders after reboarding. Check both sides of the frame, away from UI.
    from PIL import Image, ImageStat
    with Image.open(hh.out / (name + "-world.png")) as frame:
        w, h = frame.size
        samples = [ImageStat.Stat(frame.crop((x, h//3, x+w//5, 2*h//3))).stddev[:3]
                   for x in (w//6, 2*w//3)]
        assert max(max(s) for s in samples) > 4, ("blank destination view", samples)
    assert v["stops"] == int(expect_group) and not v["damage"] and not v["delay"]
    if contact:
        hostile = bool(cfg["hostile"])
        assert v["code"] == (2 if hostile else 7)
        live.check_group(v, choice["groupSize"])
        assert all(x["combat"] == hostile for x in v["members"])
    else:
        assert v["code"] == 1 and not v["spawned"] and not v["quest"]
    return last


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=["road", "air"])
    parser.add_argument("target", type=float, nargs=3)
    parser.add_argument("--name", default="vehicle")
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--contact", action="store_true")
    action.add_argument("--drive-past", action="store_true")
    args = parser.parse_args()
    hh.h = hh.connect()
    try:
        test(args.mode, args.target, args.name, args.contact, args.drive_past)
    finally:
        hh.h.close()
