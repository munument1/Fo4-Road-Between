"""Read and exercise only our connected, disposable RoutesQA session via HeadlessHarness.

Run after the matching disposable COC launch in BUILD.ko.md. No normal saves.
"""
import argparse
import json
import math
import time

import harness as hh

TRIP = (-15911, -31131, 1344)
HOME = (-80352, 89600, 7784)
LIMIT = 160


def check_group(travel, known=0):
    members = travel["members"]
    n = travel["groupSize"]
    assert 1 <= n <= 5 and (not known or n == known)
    assert n == len(members) == len({m["id"] for m in members})
    assert travel["spawned"] == members[0]["id"]
    for idx, actor in enumerate(members):
        assert actor["id"] not in (0, 0x14) and actor["template"] and actor["level"] > 0
        assert all(math.dist(actor["spawnAt"][:2], b["spawnAt"][:2]) >= 229.99 for b in members[:idx])
    if travel["scene"] == "merchants":
        assert n in (2, 3) and members[0]["template"] == 0x1C4033
        assert all(m["template"] == 0x02F5FC for m in members[1:])
    elif travel["scene"] == "settlers":
        assert n <= 3
    elif travel["scene"] == "yaoGuai":
        assert n == 1
    return members


def wait_for_view():
    # MoveTo and COC can finish before the game's black loading fade.
    deadline = time.monotonic() + LIMIT
    while time.monotonic() < deadline:
        data = hh.route()
        menus = hh.call("input.state").get("menus", [])
        if data.get("canPick") and not {"FaderMenu", "LoadingMenu"}.intersection(menus):
            return data
        hh.frames(8)
    raise TimeoutError((data, menus))


def until(*wanted):
    start_time = time.monotonic()
    deadline = start_time + LIMIT
    while time.monotonic() < deadline:
        data = hh.route()
        phase = data.get("travel", {}).get("phase")
        if phase in wanted:
            return data
        if phase == "failed":
            raise AssertionError(data)
        if phase == "preview" and time.monotonic() - start_time > 2:
            raise AssertionError(("Travel cancelled or map closed before expected phase", wanted, data))
        hh.frames(6)
    raise TimeoutError(data)


def preview(point):
    hh.route("preview", x=point[0], y=point[1], z=point[2])
    row = until("preview")
    hh.frames(30)
    assert row["state"] == "drawn" and row["travel"]["blocked"] == 0
    return hh.route()


def start():
    hh.key("F7")
    until("moving")
    hh.key("Space")
    hh.frames(10)
    a = hh.route()
    assert a["travel"]["paused"] and not a["canPick"]
    try:
        rejection = hh.route("clear").get("error")
    except RuntimeError as error:
        # Some harness releases promote a plugin's JSON error to an RPC error.
        if str(error) != "plugin.call: map journey in progress":
            raise
    else:
        assert rejection == "map journey in progress", rejection
    hh.frames(16)
    b = hh.route()
    assert a["travel"]["travelled"] == b["travel"]["travelled"]
    assert a["travel"]["days"] == b["travel"]["days"] and a["player"] == b["player"]
    hh.key("Space")


def verify_arrival(before, after, minutes):
    first = before["travel"]
    last = after["travel"]
    elapsed = (last["days"] - first["days"]) * 1440
    assert minutes - .05 <= elapsed <= minutes + 2, elapsed
    assert last["elapsed"] == minutes and not last["spawned"]
    assert math.dist(last["at"], after["player"]) <= 260
    assert not last["open"] and after["points"] == 0
    print(first["clock"], last["clock"], last["day"], round(elapsed, 3), last["code"], flush=True)


def daylight(point, hour):
    for av in ["intelligence", "strength", "perception"]:
        hh.call("console.run", command=f"player.setav {av} 10")
    hh.call("console.run", command=f"set GameHour to {hour:.2f}")
    hh.frames(12)
    base = preview(point)
    opts = base["travel"]["settings"]
    assert opts["pace"] == 2 and opts["chance"] == 100 and opts["hostile"] == 0
    assert opts["limit"] == 2 and opts["passTime"] and not opts["vanilla"] and opts["friendly"] == 0
    assert not opts["stories"], "This test needs the classic three stories (bRoadStories=0)"
    assert base["travel"]["remaining"] == 76
    start()
    first = until("choice")
    assert first["travel"]["options"][0]["chance"] == 100
    assert first["player"] == base["player"]
    hh.key("1")
    rolled = until("result")
    assert rolled["travel"]["bonus"] == 25 and rolled["travel"]["delay"] == 4
    hh.key("Enter")
    second = until("choice")
    assert second["travel"]["bonus"] == 25 and second["player"] == base["player"]
    assert second["travel"]["stops"] == 2 and second["travel"]["clock"] == base["travel"]["clock"]
    hh.key("3")
    skipped = until("result")
    assert skipped["travel"]["delay"] == 0
    hh.key("Enter")
    arrived = until("finished")
    assert arrived["travel"]["code"] == 1 and math.dist(arrived["player"], point) < 100
    verify_arrival(base, arrived, 80)
    assert arrived["travel"]["day"] == base["travel"]["day"] + int(hour >= 23)
    hh.frames(90)
    wait_for_view()
    return [base, first, rolled, second, skipped, arrived]


def native_site():
    base = preview(TRIP)
    opts = base["travel"]["settings"]
    assert opts["vanilla"] and not opts["chance"] and opts["limit"] and opts["passTime"]
    start()
    first = until("choice")
    assert first["travel"]["scene"] == "vanilla" and first["travel"]["site"] == 0x3948C
    assert first["player"] == base["player"] and first["travel"]["clock"] == base["travel"]["clock"]
    hh.composite("journey-live-site")
    hh.key("1")
    arrived = until("finished")
    assert arrived["travel"]["code"] in (4, 5)
    verify_arrival(base, arrived, first["travel"]["elapsed"])
    wait_for_view()
    print("Live game quest or 0 if unavailable", hex(arrived["travel"]["quest"]))
    return [base, first, arrived]


def nuka(fight):
    if fight:
        for stat, value in zip("strength perception endurance charisma intelligence agility luck".split(),
                               [6, 10, 4, 4, 5, 4, 4]):
            hh.call("console.run", command=f"player.setav {stat} {value}")
        hh.frames(10)
    base = preview((-10054, -1034, 466))
    v = base["travel"]
    cfg = v["settings"]
    assert v["displayLeft"] == "0.27 mi" and v["remaining"] == 7 and cfg["pace"] == 4
    assert cfg["passTime"] and not cfg["vanilla"]
    if fight:
        assert cfg["hostile"] == cfg["chance"] == 100 and cfg["limit"] >= 1
    else:
        assert cfg["limit"] == 0 and not cfg["chance"]
    started = time.monotonic()
    hh.key("F7")
    moving = until("moving")
    assert moving["player"] == base["player"] and moving["travel"]["clock"] == v["clock"]
    if not fight:
        arriving = until("arriving")
        seconds = time.monotonic() - started
        end = until("finished")
        assert end["travel"]["code"] == 1
        verify_arrival(base, end, 7)
        wait_for_view()
        print("Seconds to arrival animation / visible world", round(seconds, 2),
              round(time.monotonic() - started, 2), "at", cfg["speed"], "%")
        return [base, moving, arriving, end]

    choice = until("choice")
    assert [o["chance"] for o in choice["travel"]["options"]] == [70, 67, 100, 100]
    assert choice["player"] == base["player"] and not choice["travel"]["spawned"]
    hh.composite("journey-live-choice")
    hh.key("3")
    result = until("result")
    assert result["travel"]["firstStrike"] and not result["travel"]["spawned"]
    hh.key("Enter")
    samples = []
    deadline = time.monotonic() + LIMIT
    while time.monotonic() < deadline:
        hh.frames(4)
        row = hh.route()
        t = row["travel"]
        try:
            menus = hh.call("input.state").get("menus", [])
        except RuntimeError as exc:
            if "game thread did not run the request in time" in str(exc):
                continue  # Re-sample a read only. Never resend a transfer command.
            raise
        obscured = bool({"FaderMenu", "LoadingMenu"}.intersection(menus))
        samples.append([time.monotonic() - started, t["phase"], menus, t["spawned"]])
        assert not (obscured and t["spawned"]), samples[-1]
        if t["phase"] in ("finished", "failed"):
            break
    else:
        raise TimeoutError(samples[-1])
    hh.shot("journey-live-resume")
    assert t["code"] == 2 and t["spawned"] and not obscured, t
    check_group(t, choice["travel"]["groupSize"])
    assert math.dist(t["at"], row["player"]) < 260
    assert abs(t["damage"] / (t["foeHealth"] + t["damage"]) - .35) < .001
    hh.frames(20)
    later = hh.route()
    assert any(x["travel"]["foeCombat"] and x["travel"]["combat"] for x in (row, later))
    print("First strike", t["scene"], t["damage"], "remaining HP", t["foeHealth"], "at", t["foePosition"])
    return [base, moving, choice, result, row, later, samples]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("scenario", choices=("clock", "site", "speed", "battle"))
    args = parser.parse_args()
    hh.h = hh.connect()
    try:
        initial = wait_for_view()
        dlc = args.scenario in ("speed", "battle")
        assert initial["worldName"] == ("NukaWorld" if dlc else "Commonwealth")
        assert initial["state"] in ("idle", "cleared")
        assert initial["travel"]["phase"] == "idle" and not initial["points"]
        assert math.dist(initial["player"], (916, -20931, 481) if dlc else HOME) < 100 and initial["canPick"]
        if dlc:
            data = [nuka(args.scenario == "battle")]
        elif args.scenario == "clock":
            data = [daylight(TRIP, 11.05), daylight(HOME, 23.05)]
        else:
            data = [native_site()]
        (hh.out / f"journey-live-{args.scenario}.json").write_text(json.dumps(data, indent=1), encoding="utf8")
    finally:
        hh.h.close()


if __name__ == "__main__":
    main()
