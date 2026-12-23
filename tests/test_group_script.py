"""Offline test of the project's own PEX. Only the opcodes it uses are supported.
The Creation Kit disassembles the built file. Game/native calls are test doubles.
This does not simulate the game engine, scheduling, Havok, AI or rendering.
"""
from dataclasses import dataclass, field
from pathlib import Path
import math
import operator
import os
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
GAME = Path(os.getenv("RB_GAME", r"C:\Games\Steam\steamapps\common\Fallout 4"))
COMPILER = Path(os.getenv("RB_PAPYRUS", GAME / "Papyrus Compiler/PapyrusCompiler.exe"))
ASSEMBLER = Path(os.getenv("RB_ASSEMBLER", COMPILER.with_name("PapyrusAssembler.exe")))
SCRIPT = "RoadsBetweenJourney"
OPERATORS = {
    "CompareEQ": operator.eq, "CompareLT": operator.lt, "CompareGT": operator.gt,
    "CompareLTE": operator.le, "CompareGTE": operator.ge, "FAdd": operator.add,
    "FSubtract": operator.sub, "FMultiply": operator.mul, "FDivide": operator.truediv,
    "IAdd": operator.add, "ISubtract": operator.sub, "IMultiply": operator.mul,
}
CASTS = {"bool": bool, "int": int, "float": float}


@dataclass
class Function:
    params: list = field(default_factory=list)
    types: dict = field(default_factory=dict)
    labels: dict = field(default_factory=dict)
    code: list = field(default_factory=list)


def read_script():
    with tempfile.TemporaryDirectory(prefix="rb-pex-") as temp:
        root = Path(temp)
        shutil.copy(ROOT / "build/papyrus/out" / (SCRIPT + ".pex"), root)
        subprocess.run([str(ASSEMBLER), SCRIPT, "-D", "-Q"], cwd=root, check=True)
        source = (root / (SCRIPT + ".disassemble.pas")).read_text(encoding="utf-8-sig")
    functions = {}
    fn = None
    for line in source.splitlines():
        parts = line.partition(";")[0].split()
        if not parts:
            continue
        op, *args = parts
        if op == ".function":
            fn = functions[args[0]] = Function()
        elif op == ".endFunction":
            fn = None
        elif fn and op == ".param":
            fn.params.append(args[0])
            fn.types[args[0]] = args[1].lower()
        elif fn and op == ".local":
            fn.types[args[0]] = args[1].lower()
        elif fn and op.endswith(":"):
            fn.labels[op[:-1]] = len(fn.code)
        elif fn and not op.startswith("."):
            fn.code.append(parts)
    assert [functions["CommitGroupRoute"].types[x] for x in functions["CommitGroupRoute"].params] == [
        "int", "int", "float", "float", "float", "int", "int", "int[]", "float[]",
        "int", "bool", "bool", "bool", "bool", "int"]
    assert list(functions["MetGroup"].types.values()) == ["int", "int", "int[]", "float"]
    return functions


def run(game, name, *params):
    fn = game.functions[name]
    assert len(fn.params) == len(params), (name, params)
    if not fn.code:
        return game.native(name, *params)
    v = {k: CASTS[t]() if t in CASTS else None for k, t in fn.types.items()}
    v.update(zip(fn.params, params))
    v.update({"None": None, "True": True, "False": False})

    def val(s):
        if s in v:
            return v[s]
        return float(s) if "." in s else int(s)

    pc = 0
    while pc < len(fn.code):
        game.budget -= 1
        assert game.budget > 0, (name, pc)
        op, *args = fn.code[pc]
        pc += 1
        a, *rest = args
        if op == "Return":
            return val(a)
        if op == "Jump":
            pc = fn.labels[a]
        elif op in ("JumpF", "JumpT"):
            if bool(val(a)) == (op == "JumpT"):
                pc = fn.labels[rest[0]]
        elif op == "Assign":
            v[a] = val(rest[0])
        elif op == "Cast":
            x = val(rest[0])
            v[a] = CASTS[fn.types[a]](x) if fn.types[a] in CASTS else x
        elif op == "Not":
            v[a] = not val(rest[0])
        elif op in OPERATORS:
            v[a] = OPERATORS[op](*map(val, rest))
        elif op == "ArrayCreate":
            v[a] = [None] * val(rest[0])
        elif op == "ArrayLength":
            v[a] = len(val(rest[0]))
        elif op == "ArrayGetElement":
            arr, at = map(val, rest)
            assert 0 <= at < len(arr)
            v[a] = arr[at]
        elif op == "ArraySetElement":
            at, value = map(val, rest)
            assert 0 <= at < len(v[a])
            v[a][at] = value
        elif op == "CallStatic":
            method, output, *inputs = rest
            values = list(map(val, inputs))
            v[output] = run(game, method, *values) if a == SCRIPT else game.global_fn(a, method, *values)
        elif op == "CallMethod":
            obj, output, *inputs = rest
            v[output] = game.method(val(obj), a, *map(val, inputs))
        elif op == "PropGet":
            assert a == "myQuest"
            v[rest[1]] = game.quest
        else:
            raise AssertionError((name, pc, op, args))
    return None


@dataclass(eq=False)
class Ref:
    id: int
    pos: tuple = (0., 0., 0.)
    base: int = 0
    disabled: bool = False
    deleted: bool = False
    hp: float = 100.
    fights: int = 0


def points(count, start=700):
    return [coord for i in range(count) for coord in (10000. + start + i * 280., 300., 10.)]


class World:
    def __init__(self, functions, n, driving=False, fault="", slot=0):
        self.functions = functions
        self.budget = 60000
        self.n, self.fault, self.slot = n, fault, slot
        self.ride = 991 if driving else 0
        self.player = Ref(20)
        self.quest = Ref(800)
        self.actors, self.markers = [], []
        self.party = [Ref(700, (50., 0., 0.)), Ref(701, (-80., 0., 0.))]
        self.parked = points(n, 1120)
        self.answer = None
        self.live, self.busy = True, False
        self.moved = self.waits = self.revealed = 0
        self.hours = 0.

    def native(self, name, ticket, *args):
        if name == "AtPoint":
            ref, world, *xyz = (ticket, *args)  # This method takes a reference instead of a ticket.
            return world == 60 and math.dist(ref.pos, xyz) < 20
        assert ticket == 123
        if name == "Active":
            return self.live
        if name == "CanEngage":
            return self.live and self.moved and self.fault != "obscured"
        if name == "RideView":
            return False
        if name == "BeginTimedRide":
            assert args[0] == self.ride and args[1] and not args[1].deleted
            self.trip_anchor = args[1]
            return self.fault != "blocked"
        if name == "ParkedPoints":
            assert args[0] == self.ride and self.moved and not self.actors
            return self.parked[:-3] if self.fault == "short" else self.parked
        assert name in ("CompleteRoute", "MetGroup", "Visit")
        if self.live:
            assert self.answer is None
            self.live = False
            self.answer = (name, *args)

    def global_fn(self, origin, method, *args):
        if origin == "utility" and method == "Wait":
            self.waits += 1
            if self.fault == "nearby" and self.actors:
                self.busy = True
            if self.fault == "cancel" and self.actors:
                self.live = False
            return
        if origin == "math":
            return {"Sqrt": math.sqrt, "Min": min, "Max": max, "Acos": math.acos}[method](*args)
        assert origin == "game"
        if method == "GetForm":
            return Ref(args[0])
        if method == "GetPlayer":
            return self.player
        if method == "GetPlayerFollowers":
            # Read before departure and only on foot. The engine moves followers on rides.
            assert not self.ride and not self.moved
            return list(self.party)
        if method == "FastTravel":
            assert self.ride and args[0] is self.trip_anchor
            self.player.pos = args[0].pos
            self.moved += 1
            return
        return {"IsVATSPlaybackActive": False, "IsFastTravelControlsEnabled": True,
                "IsMovementControlsEnabled": True}[method]

    def method(self, obj, method, *args):
        assert obj is not None and not obj.deleted, (obj, method)
        if method == "PlaceAtMe":
            kind, count, _, disabled, _ = args
            assert count == 1
            if kind.id == 59:
                marker = Ref(500 + len(self.markers), obj.pos)
                self.markers.append(marker)
                return marker
            assert disabled and obj in self.markers
            idx = len(self.actors)
            if self.fault == "spawn" and idx == self.slot:
                return None
            actor = Ref(-4096 + idx, obj.pos, kind.id, True)
            if self.fault == "invalid" and idx == self.slot:
                actor.id = 0
            if self.fault == "duplicate" and idx > 0:
                actor.id = self.actors[0].id
            self.actors.append(actor)
            return actor
        if method == "MoveTo":
            target, x, y, z, _ = args
            obj.pos = tuple(a + b for a, b in zip(target.pos, (x, y, z)))
            if obj == self.player:
                assert not self.ride
                self.moved += 1
            return
        if method == "Delete":
            assert obj in self.markers or (obj in self.actors and obj.disabled)
            obj.deleted = True
            return
        if method == "DisableNoWait":
            obj.disabled = True
            return
        if method in ("Enable", "EnableNoWait"):
            assert len(self.actors) == self.n and all(not r.deleted for r in self.actors)
            assert self.live and not self.busy and obj.disabled
            self.revealed += 1
            if self.fault != "enable" or self.actors[self.slot] != obj:
                obj.disabled = False
            return
        if method == "DamageValue":
            assert obj is self.actors[0] and all(not r.disabled for r in self.actors)
            obj.hp -= args[1]
            return
        if method == "StartCombat":
            assert args == (self.player, True) and all(not r.disabled for r in self.actors)
            obj.fights += 1
            self.busy = True
            return
        if method == "GetDistance":
            if self.fault == "overlap" and obj in self.actors:
                return 50
            if self.fault == "driver" and obj == self.player and args[0] == self.actors[self.slot]:
                return 150
            return math.dist(obj.pos, args[0].pos)
        if method == "GetFactionReaction":
            if self.fault == "ally" and obj in self.actors and obj == self.actors[self.slot]:
                return 3
            return 0
        if method == "Mod":
            self.hours += args[0]
            return
        if method == "IsProtected":
            return self.fault == "protected" and obj.id == 222
        if method == "IsChild":
            return self.fault == "child" and self.actors.index(obj) == self.slot
        if method in ("IsDead", "IsEssential", "IsPlayerTeammate", "IsUnique", "IsInvulnerable",
                      "IsHostileToActor", "IsPlayerEnemy", "IsInFaction", "IsBleedingOut",
                      "IsInScene", "IsUnconscious", "IsOverEncumbered", "IsOnMount", "IsInInterior"):
            return False
        return {"GetPositionX": obj.pos[0], "GetPositionY": obj.pos[1], "GetPositionZ": obj.pos[2],
                "GetFormID": obj.id, "IsInCombat": self.busy, "GetValue": obj.hp, "IsRunning": True,
                "GetSitState": 3 if self.ride else 0, "GetWorldSpace": Ref(60), "SetAngle": None,
                "GetParentCell": Ref(40), "IsAttached": True, "Is3DLoaded": True,
                "IsDisabled": obj.disabled}[method]

    def trip(self, hostile=True, attack=False, hit=False, site=0):
        bases = [111] + [222] * (self.n - 1) if self.n else []
        coords = points(self.n)
        if self.fault == "shape":
            coords = coords[:-1]
        run(self, "CommitGroupRoute", 123, 60, 10000., 300., 10., 0 if self.ride else 12, site,
            bases, coords, 50 if self.n else 0, hostile, attack, hit, False, self.ride)
        assert all(m.deleted for m in self.markers)
        assert self.moved <= 1 and abs(self.hours - (0 if self.ride else self.moved * 0.2)) < 0.0001
        # Followers arrive with a walking player, whatever happens at the stop.
        came = self.moved and not self.ride
        assert [f.pos for f in self.party] == (
            [self.player.pos] * 2 if came else [(50., 0., 0.), (-80., 0., 0.)]), self.fault
        if self.fault:
            assert all(a.deleted and not a.fights and a.hp == 100. for a in self.actors)
            if self.fault == "cancel":
                assert self.answer is None
                return
            if self.fault in ("protected", "shape", "blocked", "oversize"):
                assert not self.moved
            if self.fault != "enable":
                assert not self.revealed
            reason = {"spawn": -4, "enable": -4, "child": -4, "nearby": 3, "blocked": -5,
                      "shape": -5, "protected": -5, "oversize": -5}.get(self.fault, 6)
            assert self.answer == ("CompleteRoute", reason), (self.fault, self.answer)
        elif not self.n:
            assert not self.actors and self.moved == 1
            assert self.answer == (("Visit", 800) if site else ("CompleteRoute", 1))
        else:
            battle = hostile or attack
            assert self.moved == 1 and len(self.actors) == self.revealed == self.n
            assert self.answer == ("MetGroup", 2 if battle else 7, [a.id for a in self.actors],
                                   35. if hit else 0.), self.answer
            for idx, actor in enumerate(self.actors):
                assert actor.fights == int(battle) and not actor.deleted and not actor.disabled
                assert actor.base == bases[idx] and actor.hp == (65. if hit and idx == 0 else 100.)
                pos = (self.parked if self.ride else coords)[3 * idx:3 * idx + 3]
                assert math.dist(actor.pos, pos) <= 8.001


def main():
    functions = read_script()
    ok = aborted = 0
    for driving in (False, True):
        for n in range(1, 6):
            for hostile in (False, True):
                for attack, hit in [(False, False)] if driving else [(False, False), (True, False), (True, True)]:
                    World(functions, n, driving).trip(hostile, attack, hit)
                    ok += 1
            for slot in range(n):
                for fault in ["spawn", "child", "ally", "enable", "invalid"] + (["driver"] if driving else []):
                    World(functions, n, driving, fault, slot).trip()
                    aborted += 1
            faults = ["nearby", "cancel", "shape"]
            faults += ["overlap", "protected", "duplicate"] if n > 1 else []
            faults += ["short", "blocked"] if driving else ["obscured"]
            for fault in faults:
                World(functions, n, driving, fault).trip()
                aborted += 1
        World(functions, 6, driving, "oversize").trip()
        aborted += 1
        for site in (0, 999):
            World(functions, 0, driving).trip(site=site)
            ok += 1
    print(f"PASS built PEX with simulated calls. {ok} normal transfers and {aborted} interrupted or invalid cases.")
    print("Checked slots 1-5, single leader hit, whole group combat, staging, cleanup, re-parking and vanilla sites.")
    print("Offline only. No Fallout 4 process, rendering, native VM binding, AI or real physics exercised.")


if __name__ == "__main__":
    main()
