"""Check the bridge's connection points on the released RoadsBetweenFramework.dll.

Needs no newly built binary: Python calls the framework's own loader and
departure check and stands in for Bridge.cpp at the same two places.
Usage: connection.py <RoadsBetweenFramework.dll> <folder with the example packs>
"""
import ctypes as c, json, struct, sys, tempfile
from pathlib import Path

P, U = c.c_void_p, c.c_size_t
k = c.WinDLL("kernel32", use_last_error=True)
k.VirtualAlloc.restype, k.VirtualAlloc.argtypes = P, [P, U, c.c_uint32, c.c_uint32]
k.VirtualProtect.argtypes = [P, U, c.c_uint32, c.POINTER(c.c_uint32)]
dll = c.WinDLL(str(Path(sys.argv[1]).resolve()))
base, docs = dll._handle, Path(sys.argv[2])
REQUIRED, NONE, NAMED = 0xFFC0A001, 0xFFC0A002, 0xFFC10000
DOGMEAT, PIPER = 0x1D15C, 0x2F1E
rd = lambda a, f: struct.unpack(f, c.string_at(a, struct.calcsize(f)))
def wr(a, data):
    old = c.c_uint32()
    assert k.VirtualProtect(a, len(data), 0x40, c.byref(old))
    c.memmove(a, data, len(data))
    k.VirtualProtect(a, len(data), old.value, c.byref(old))

# The checks install() makes.
pe = base + rd(base + 0x3C, "<i")[0]
assert rd(pe + 8, "<I")[0] == 0x6B2AF158 and rd(pe + 24 + 56, "<I")[0] == 0x148000
assert c.string_at(base + 0x7DFCA, 1) == b"\xE8" and 0x7DFCA + 5 + rd(base + 0x7DFCB, "<i")[0] == 0x86AE0
assert rd(base + 0xD3148, "<Q")[0] == base + 0x35070
assert c.string_at(base + 0x76CD0, 15) == bytes.fromhex("8B1685D27411488B07488BCFFF5018")
assert c.string_at(base + 0x82CF0, 13) == bytes.fromhex("40555356574154415541564157")
print("PASS build, call, function table and evaluation code are the expected ones")

load = c.CFUNCTYPE(P, P, P, P, P, P, c.c_bool)(base + 0x842B0)
qualify = c.CFUNCTYPE(None, P, P, P)(base + 0x76E60)
keep = []
def tree(name=None):
    """An MSVC std::map or std::set, empty or with one plugin at load order 0."""
    head, node = c.create_string_buffer(0x60), c.create_string_buffer(0x60)
    a, n = c.addressof(head), c.addressof(node)
    first = n if name else a
    head[:26] = struct.pack("<3Q2B", first, first, first, 1, 1)
    if name:
        node[:0x44] = struct.pack("<3Q2B6x16sQQI", a, a, a, 1, 0, name, len(name), 15, 0)
    keep.extend((head, node))
    return c.create_string_buffer(struct.pack("<QQ", a, bool(name)), 16)
def packs(items):
    with tempfile.TemporaryDirectory() as temp:
        for i, text in enumerate(items): Path(temp, f"{i}.json").write_text(text, encoding="utf-8")
        name = c.create_unicode_buffer(temp)
        path = c.create_string_buffer(struct.pack("<QQQQ", c.addressof(name), 0, len(temp), len(temp)), 32)
        out, files = c.create_string_buffer(16), tree(b"fallout4.esm")
        log, cancel = c.create_string_buffer(64), c.create_string_buffer(64)
        load(out, path, files, log, cancel, False)
        lib = rd(c.addressof(out), "<Q")[0]
    first, last = rd(lib + 0x18, "<QQ")
    assert (last - first) % 1000 == 0
    keep.append(out)
    return lib, [first + i for i in range(0, last - first, 1000)], rd(lib + 0x30, "<QQ")
key = lambda s: c.string_at(rd(s + 0x390, "<Q")[0]).decode()
state = None
def departure(lib):
    rules, session = c.create_string_buffer(0x100), c.create_string_buffer(0x400)
    rules[0], rules[0x18], rules[8:16] = 1, 1, struct.pack("<Q", lib)
    names = tree()
    session[0x1E0:0x1F0] = names.raw
    account = c.create_string_buffer(struct.pack("<QQ", base + 0xD3130, 0), 16)
    # The framework allocates the names. Leave them to the end of this process.
    qualify(session, rules, account)
    head, size = struct.unpack("<QQ", session[0x1E0:0x1F0])
    found, node = set(), rd(head, "<Q")[0]
    def walk(n):
        if n == head: return
        left, _, right = rd(n, "<3Q")
        walk(left); walk(right)
        size, room = rd(n + 0x30, "<QQ")
        found.add(c.string_at(rd(n + 0x20, "<Q")[0] if room > 15 else n + 0x20, size).decode())
    walk(rd(head + 8, "<Q")[0])
    assert len(found) == size
    return found

read = lambda n: (docs / n).read_text(encoding="utf-8")
old = [read(n) for n in ("FieldTrial.json", "ModTrap.json", "QuickStart.json", "MileSixRadio.json", "Turnpike.json")]
trial = json.loads(read("CompanionTrial.json"))
describe = lambda r: [(key(s), c.string_at(s + 0x3A0, 0x45)) for s in r[1]]
expected = sum(len(p["stories"]) for p in map(json.loads, old) if p.get("enabled", True))
before = packs(old)
base_text, base_counts = describe(before), before[2]
assert len(before[1]) == expected and before[2] == (0, 1)  # ModTrap is disabled as shipped
_, stories, counts = packs([json.dumps(trial)])
assert not stories and counts[0] == 1
print("PASS 0.6.0 alone loads", len(before[1]), "existing stories and refuses the companion field")

# Stand-ins for the two functions in Bridge.cpp.
parse_type, perk_type = c.CFUNCTYPE(P, P, P, P), c.CFUNCTYPE(c.c_bool, P, c.c_uint32)
original_parse, original_perk = parse_type(base + 0x86AE0), perk_type(base + 0x35070)
resolve = c.CFUNCTYPE(c.c_uint32, P, P, P, P, c.c_bool)(base + 0x82CF0)
seen, asked, named = [], [], []
def members(row):
    kind, value = rd(row, "<B7xQ")
    assert kind == 1, "a story row must be a JSON object"
    head, count = rd(value, "<QQ")
    out = {}
    def walk(n):
        if n == head: return
        left, _, right = rd(n, "<3Q")
        walk(left)
        size, room = rd(n + 0x30, "<QQ")
        out[c.string_at(rd(n + 0x20, "<Q")[0] if room > 15 else n + 0x20, size).decode()] = n
        walk(right)
    walk(rd(head + 8, "<Q")[0])
    assert len(out) == count and list(out) == sorted(out)
    return out
@parse_type
def parse(pack, story, row):
    fields = members(row)
    node, mark = fields.get("companion"), 0
    if node:
        kind, value = rd(node + 0x40, "<B7xQ")
        assert kind == 3
        size, room = rd(value + 0x10, "<QQ")
        word = c.string_at(rd(value, "<Q")[0] if room > 15 else value, size).decode()
        mark = {"required": REQUIRED, "none": NONE}.get(word)
        # Bridge.cpp removes the field from a copy. Here it becomes a default cooldown,
        # which sorts into the same place, and is put back for the parser's cleanup.
        assert "cooldownHours" not in fields
        saved = c.string_at(node + 0x20, 0x30)
        c.memmove(node + 0x20, b"cooldownHours\0\0\0" + struct.pack("<QQB7xQ", 13, 15, 5, 72), 0x30)
    result = original_parse(pack, story, row)
    assert result == story
    if node:
        c.memmove(node + 0x20, saved, 0x30)
        if mark is None:
            # The framework resolves the form itself, by its own rules.
            text = c.create_string_buffer(b"companion")
            field = c.create_string_buffer(struct.pack("<QQ", c.addressof(text), 9), 16)
            c.memset(pack + 0xA1, 0, 1)
            person = resolve(pack, node + 0x40, field, tree(), False)
            if c.string_at(pack + 0xA1, 1) != b"\0": c.memset(story + 0x3E4, 1, 1)
            mark = NAMED + len(named)
            named.append(person)
        slots = rd(story + 0x3A4, "<8I")
        free = slots.index(0)
        c.memmove(story + 0x3A4 + 4 * free, struct.pack("<I", mark), 4)
        seen.append((word, slots))
    return result
@perk_type
def perk(account, form):
    if form < REQUIRED: return original_perk(account, form)
    asked.append(form)
    if state is None: return False
    return named[form - NAMED] in state if form >= NAMED else bool(state) == (form == REQUIRED)
page = next(filter(None, (k.VirtualAlloc(base + 0x148000 + (i << 16), 4096, 0x3000, 0x40) for i in range(1, 0x7000))))
c.memmove(page, b"\xFF\x25\0\0\0\0" + struct.pack("<Q", c.cast(parse, P).value), 14)
wr(base + 0xD3148, struct.pack("<Q", c.cast(perk, P).value))
wr(base + 0x7DFCB, struct.pack("<i", page - (base + 0x7DFCA + 5)))

after = packs(old)
assert describe(after) == base_text and after[2] == base_counts and not seen
print("PASS existing packs give identical stories and conditions through the new path")
lib, stories, counts = packs([json.dumps(trial)])
assert counts == (0, 0) and len(stories) == 3 and [w for w, _ in seen] == ["required", "none", "Fallout4.esm|01D15C"]
assert named == [DOGMEAT], "the framework's form reader"
ID = "rb-companion-trial/"
together, alone, dog = ID + "second-pair-of-hands", ID + "only-your-footsteps", ID + "wet-nose"
for state, names in ((None, set()), ((), {alone}), ((PIPER,), {together}), ((PIPER, DOGMEAT), {together, dog})):
    asked.clear()
    assert departure(lib) == names and sorted(asked) == [REQUIRED, NONE, NAMED], state
print("PASS the framework's departure check follows required, none, named and unknown")
for who, ok in (("Absent.esp|800", False), ("FALLOUT4.ESM|2f1e", True)):
    one = json.loads(json.dumps(trial))
    one["stories"] = one["stories"][2:]
    one["stories"][0]["companion"] = who
    lib, stories, counts = packs([json.dumps(one)])
    state = (0x800, PIPER)
    assert counts == (0, 0) and len(stories) == 1 and bool(departure(lib)) == ok, who
print("PASS a named companion follows the framework's own form rules, and an absent plugin hides only its story")
for extra in ({"requiresPerks": ["Absent.esp|1"]}, {"requiresPerks": ["Fallout4.esm|1D2483"]},
              {"requiresKeywords": ["Fallout4.esm|1"]}, {"requiresKeywords": ["Absent.esp|1"]}):
    more = json.loads(json.dumps(trial))
    for s in more["stories"]: s.update(extra)
    lib, stories, counts = packs([json.dumps(more)])
    state = (DOGMEAT,)
    assert counts == (0, 0) and len(stories) == 3 and departure(lib) == set()
print("PASS other unmet conditions still block a story with a matching companion")
wr(base + 0x7DFCB, struct.pack("<i", 0x86AE0 - 0x7DFCF))
wr(base + 0xD3148, struct.pack("<Q", base + 0x35070))
sys.stdout.flush()
import os; os._exit(0)  # skip destroying the hand-made C++ containers
