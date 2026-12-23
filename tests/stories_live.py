"""Smoke tests for a freshly launched, disposable HeadlessHarness COC character.

One game session can cover all checks. Only a private RoutesQA profile with
local saves in the 1.1 lab is accepted. No commands that select an existing save.
"""
import argparse
import json
import math
import re
import struct
import time
from pathlib import Path

import harness as hh
import journey_live as live
from groups_live import dismiss_map, rewind, stats

TAG = "110-" + hh.runtime
ROOT = Path(__file__).resolve().parents[1]
CARDS = {v["id"]: v for v in json.loads((ROOT / "stories.json").read_text(encoding="utf8"))}
FORMS = ("f", "a", "366c0", "23736", "23742", "24057", "4835d", "4ce87", "c1897", "1f276")
ITEMS = ["caps", "pin", "water", "stim", "away", "radx", "cola", "rounds", "cell", "ten"]
THREADS = ["purse", "rescue", "convoy", "signal", "pursuit", "rematch", "family",
           "parcel", "fugitive", "key", "receiver", "witness"]
TEST_SAVE = "RB110QA" + hh.runtime.upper()
REPORT = hh.out / ("story-" + TAG + ".json")
HIGH = (15,)*7


def record(key, value):
    rows = json.loads(REPORT.read_text(encoding="utf8")) if REPORT.exists() else {}
    rows[key] = value
    REPORT.write_text(json.dumps(rows, indent=2, ensure_ascii=False), encoding="utf8")
    print("PASS", TAG, key, flush=True)


def command(text):
    return hh.call("console.run", command=text)["output"]


def configure(kind="people", turns=True):
    cfg = hh.mo / "mods/RB Preview/F4SE/Plugins/RoadsBetweenFO4/Travel.ini"
    assert cfg.is_file() and cfg.resolve().is_relative_to(hh.mo.resolve())
    options = dict(iLanguage=0, iLimit=1, iSpeed=400, bVanilla=0, iHostile=0, iFriendly=0,
                   iChance=100, iStoryPriority=100, bWrongTurns=int(turns), iDifficulty=0,
                   bStoryCombat=0, bStoryChains=1, bRoadStories=1, bUncertainGroups=1)
    if kind == "friends":
        options["iFriendly"] = 100
    for key in ("People", "Salvage", "Faction", "Hazard"):
        options[f"i{key}Weight"] = 200 if key.lower() == kind else 0
    cfg.write_text("[Travel]\n" + "".join(f"{k}={v}\n" for k, v in options.items()), encoding="utf8")
    hh.frames(12)


def count(i):
    text = str(command("player.getitemcount " + FORMS[i]))
    match = re.search(r"(?:>>|=|:)\s*([0-9]+)(?:\.0+)?\s*$", text.strip())
    if not match:
        match = re.search(r"([0-9]+)(?:\.0+)?\s*$", text.strip())
    if not match:
        raise AssertionError((ITEMS[i], text))
    return int(match[1])


def balances(indices):
    return {ITEMS[i]: count(i) for i in indices}


def target():
    state = live.wait_for_view()
    assert state["worldName"] == "Commonwealth" and state["canPick"]
    return live.HOME if math.dist(state["player"], live.HOME) > 45000 else live.TRIP


def clear():
    dismiss_map()
    hh.route("clear")
    hh.frames(12)
    return live.wait_for_view()


def setup():
    start = live.wait_for_view()
    assert math.dist(start["player"], live.HOME) < 130 and start["travel"]["phase"] == "idle"
    assert not list((hh.profile/"saves").glob("*.fos"))
    configure()
    stats(HIGH)
    for i, amount in [(0, 80), (1, 3), (2, 2), (3, 3), (6, 3)]:
        command(f"player.additem {FORMS[i]} {amount}")
    hh.frames(30)
    inventory = balances(range(10))
    print("Inventory", inventory, flush=True)
    assert inventory["caps"] >= 80 and inventory["pin"] >= 3
    record("start", {"world":start["worldName"], "position":start["player"], "stock":inventory})


def choose(kind, accept):
    configure(kind)
    where = target()
    for attempt in range(24):
        base = live.preview(where)
        cfg = base["travel"]["settings"]
        assert cfg["stories"] and cfg["chance"] == 100 and not cfg["vanilla"] and cfg["limit"] == 1
        hh.key("F7")
        row = live.until("choice")
        view = row["travel"]
        sid = view["storyID"]
        assert sid in CARDS and len(view["options"]) == 3 and view["storyNet"] == [0] * len(ITEMS)
        print("Offer", sid, "attempt", attempt+1, flush=True)
        which = accept(CARDS[sid])
        if which is not None:
            assert view["options"][which]["available"]
            assert view["options"][which]["stat"] < 0 or view["options"][which]["chance"] == 100
            return base, row, which
        rewind(row)
        clear()
    raise RuntimeError("No suitable naturally drawn card")


def exchange(stop):
    def selector(card):
        for j, a in enumerate(card["actions"]):
            if stop and a.get("cost") and a["win"].get("gain") and a["win"]["gain"][0] != a["cost"][0]:
                return j
            if not stop and a["win"].get("opens") and a["win"].get("gain"):
                return j

    base, row, which = choose("salvage" if stop else "people", selector)
    sid = row["travel"]["storyID"]
    action = CARDS[sid]["actions"][which]
    due = [0]*10
    for sign, goods in [(1, action["win"]["gain"]), (-1, action.get("cost"))]:
        if goods:
            due[ITEMS.index(goods[0])] += sign * goods[1]
    active = [i for i, n in enumerate(due) if n]
    before = balances(active)
    name = "stop" if stop else "arrival"
    hh.composite(TAG+"-"+name+"-choice")
    hh.key(str(which+1))
    result = live.until("result")
    v = result["travel"]
    assert v["won"] and v["storyNet"] == due and result["player"] == base["player"]
    assert balances(active) == before, "inventory changed before transfer"
    hh.composite(TAG+"-"+name+"-result")
    hh.key("Escape" if stop else "Enter")
    landed = live.until("finished")
    hh.frames(40)
    actual = hh.route()
    end = actual["travel"]
    assert end["code"] > 0 and end["stopped"] == stop and not end["spawned"]
    assert math.dist(end["at"],actual["player"]) < 280 and not end["open"]
    after = balances(active)
    expected = {ITEMS[i]:before[ITEMS[i]]+due[i] for i in active}
    assert expected == after, (expected, after)
    hh.frames(45)
    assert balances(active) == after, "duplicate payment"
    print("Story", sid, name, before, "->", after, "transfer", end["code"], flush=True)
    record(name, {"id":sid, "action":which, "thread":action["win"].get("opens"),
                  "before":before, "after":after, "choice":row, "result":result, "arrival":landed, "later":actual})


def detour():
    dest = target()
    configure(turns=False)
    stats((10, 10, 10, 10, 1, 10, 10))
    first = live.preview(dest)
    assert first["travel"]["special"] == [0]*7 or first["travel"]["special"][4] in (0, 1)
    assert first["travel"]["detourMetres"] == 0 and not first["travel"]["settings"]["wrongTurns"]
    clear()
    configure(turns=True)
    for _ in range(20):
        new = live.preview(dest)
        v = new["travel"]
        assert v["settings"]["wrongTurns"]
        if v["detourMetres"] > 0:
            assert 0 < v["detourMetres"] <= 300 and v["total"] > first["travel"]["total"]
            assert math.isclose(v["total"]-first["travel"]["total"], v["detourMetres"], abs_tol=.1)
            assert v["remaining"] >= first["travel"]["remaining"]
            hh.composite(TAG+"-wrong-turn")
            print("Metres",first["travel"]["total"],"->",v["total"],"minutes",first["travel"]["remaining"],"->",v["remaining"], flush=True)
            record("detour",{"base":first,"new":new})
            clear()
            stats(HIGH)
            return
        clear()
    raise RuntimeError("No low-INT detour on this route")


def save():
    history=json.loads(REPORT.read_text(encoding="utf8"))
    lead=history["arrival"]["thread"]
    name=TEST_SAVE
    folder=hh.profile/"saves"
    assert not list(folder.glob(name+"*"))
    assert hh.route()["travel"]["phase"] in ("finished","idle")
    print("Private save",command("save "+name), flush=True)
    for _ in range(50):
        hh.frames(12)
        files = list(folder.glob(name+"*.f4se"))
        if len(files)==1 and files[0].with_suffix(".fos").is_file() and files[0].stat().st_size>340:
            break
    assert len(files)==1, [f.name for f in folder.iterdir()]
    data=files[0].read_bytes()
    index=data.index(b"TALE"+struct.pack("<II",1,324))+12
    words=struct.unpack_from("<81I",data,index)
    assert b"RBF4" in data and words[0] & (1 << THREADS.index(lead))
    assert words[history["arrival"]["id"]]>0
    if "stop" in history:
        assert words[history["stop"]["id"]]>0
    record("cosave",{"save":files[0].name,"thread":lead,"mask":words[0],"seen":sum(bool(x) for x in words[1:])})


def reload_save():
    data=json.loads(REPORT.read_text(encoding="utf8"))
    f=hh.profile/"saves"/data["cosave"]["save"]
    assert f.is_file() and f.name.startswith(TEST_SAVE) and f.with_suffix(".fos").is_file()
    # A test-only change lets us verify a real reload, not just a closed menu.
    before=count(0)
    command("player.additem f 3")
    hh.frames(24)
    assert count(0)==before+3
    print("Private load",command("load "+f.stem), flush=True)
    for _ in range(120):
        hh.frames(15,timeout=120)
        state=hh.call("harness.status")
        if "MessageBoxMenu" in hh.call("input.state").get("menus", []):
            hh.shot(TAG+"-load-prompt")
            raise RuntimeError("Inspect the private save confirmation before continuing.")
        if state["state"]=="ingame" and hh.route().get("canPick") and count(0)==before: break
    row=live.wait_for_view()
    assert count(0)==before and row["travel"]["phase"]=="idle"
    record("reload",{"caps":before,"travel":row["travel"]["phase"]})


def follow():
    history=json.loads(REPORT.read_text(encoding="utf8"))
    thread=history["cosave"]["thread"]
    stats(HIGH)
    kind=next(c["kind"] for c in CARDS.values() if c.get("needs")==thread)
    base, row, _=choose(kind, lambda card: 2 if card.get("needs")==thread else None)
    hh.composite(TAG+"-follow")
    sid=row["travel"]["storyID"]
    assert CARDS[sid]["needs"]==thread
    rewind(row)
    clear()
    record("follow",{"id":sid,"thread":thread,"scene":row})


def friends():
    configure("friends")
    stats(HIGH)
    base=live.preview(target())
    hh.key("F7")
    row=live.until("choice")
    v=row["travel"]
    assert v["scene"] in ("merchants","settlers") and v["groupSize"]>=1 and len(v["options"])==2
    assert all(x["available"] and x["minutes"]==0 for x in v["options"])
    hh.composite(TAG+"-friends")
    hh.key("1")
    contact=live.until("result")
    assert contact["travel"]["contact"] and not contact["travel"]["battle"] and not contact["travel"]["spawned"]
    rewind(row)
    from groups_live import resume_map
    resume_map()
    hh.key("F7")
    repeat=live.until("choice")
    assert repeat["travel"]["scene"]==v["scene"] and len(repeat["travel"]["options"])==2
    hh.key("2")
    end=live.until("moving","arriving","finished")
    assert not end["travel"]["delay"] and not end["travel"]["contact"] and not end["travel"]["roll"]
    if end["travel"]["phase"]=="moving": hh.key("Escape")
    final=live.until("finished")
    assert not final["travel"]["spawned"] and final["travel"]["code"]>0
    record("friends",{"preview":base,"offer":row,"contact":contact,"pass":end,"final":final})


if __name__=="__main__":
    if not __debug__:
        raise RuntimeError("Do not use -O")
    tasks={"setup":setup,"arrival":lambda:exchange(False),"stop":lambda:exchange(True),
           "detour":detour,"save":save,"reload":reload_save,"follow":follow,"friends":friends}
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tasks",nargs="+",choices=tuple(tasks))
    args=parser.parse_args()
    assert hh.qa==hh.root/"work/RB-QA/stories-110"/hh.runtime.upper()
    assert (hh.profile/"saves/rb-qa-only.txt").read_text()=="RoutesQA"
    hh.h=hh.connect()
    try:
        assert not hh.call("window.set",visible=False)["visible"]
        for job in args.tasks:
            print("Running",job,flush=True)
            tasks[job]()
    finally:
        hh.h.close()
