"""Repeat a real F8 pick in a running isolated RoutesQA session. No desktop input."""
import argparse
import json
import re

import harness as hh


def test_picker(x, y, repeats, name):
    def menus():
        return hh.call("input.state").get("menus", [])

    rows = []
    world = hh.route()["world"]
    for i in range(repeats):
        if "FUSIONUI_PauseCursorMenu" in menus():
            hh.key("Escape")
            hh.frames(20)
        previous = hh.route()
        assert previous.get("canPick") and previous["world"] == world, (previous, menus())
        hh.key("F8")
        hh.frames(30)
        pick = hh.route()
        assert pick["picking"] and pick["sequence"] > previous["sequence"], pick
        assert hh.client(x=x, y=y)["cursor"]
        hh.frames(6)
        hh.key("MouseLeft")
        hh.frames(9)
        hh.key("Enter")
        for _ in range(160):
            hh.frames(5)
            route = hh.route()
            if not route["picking"] and not route["running"]:
                break
        assert route["state"] == "drawn" and route["sequence"] == pick["sequence"], route
        hh.frames(48)
        result = hh.route()
        row = dict(sequence=result["sequence"], world=result["world"], points=result["points"],
                   frames=result["dashFrames"], strips=result["dashes"], arrows=result["arrows"],
                   mapOpen="FUSIONUI_PauseCursorMenu" in menus())
        rows.append(row)
        print(json.dumps(row), flush=True)
        (hh.out / (name + ".json")).write_text(json.dumps(rows, indent=2), encoding="utf-8")
        assert row["world"] == world and row["mapOpen"] and not row["arrows"], result
        assert row["points"] >= 2 and row["frames"] and row["strips"], result
    hh.composite(name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("x", type=int)
    parser.add_argument("y", type=int)
    parser.add_argument("name")
    parser.add_argument("--repeat", type=int, choices=range(1, 21), default=4)
    args = parser.parse_args()
    assert re.fullmatch("[a-zA-Z0-9_-]+", args.name)
    hh.h = hh.connect()
    try:
        test_picker(args.x, args.y, args.repeat, args.name)
    finally:
        hh.h.close()
