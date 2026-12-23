"""Translator kit, runtime fallbacks and menu coverage. Does not use the game."""
import json
from pathlib import Path
import re
import sys
import tempfile
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import translate as t


def expect_invalid(fn):
    try:
        fn()
    except ValueError:
        return
    raise AssertionError("Invalid translation was accepted")


def main():
    en = t.read(ROOT / "locale/en.json")
    ko = t.read(ROOT / "locale/ko.json")
    assert t.merge(en, ko, strict=True) == ko
    assert "mcm" not in en and "mcm" not in ko
    strings = {group + "." + key: value for group, items in en.items()
               if group != "settings" for key, value in items.items()}
    used = {}
    for file in (ROOT / "src").glob("*.cpp"):
        source = file.read_text(encoding="utf-8")
        assert not re.search("[가-힣]", source), file
        for key, text in re.findall(r'(?:\btr|\bget|\bformat)\("([a-z_]+\.[a-z_0-9]+)",\s*"([^"]*)"', source):
            assert key in strings and strings[key] == text, (file, key, text)
            used[key] = text
    import build_stories
    build_stories.build(check_only=True)
    generated = (ROOT / "src/StoryTable.h").read_text(encoding="utf-8")
    assert not re.search("[가-힣]", generated)
    for key, text in re.findall(r'Word\{"([a-z_]+\.[a-z_0-9]+)",("(?:[^"\\]|\\.)*")\}', generated):
        assert key in strings and strings[key] == json.loads(text), key
        used[key] = strings[key]
    assert used == strings, strings.keys() - used.keys()
    assert "names" not in en and "names" not in ko
    fallbacks = {key: json.loads(value) for key, value in re.findall(
        r'^\s*\{"(\w+)",(".*")\},$', (ROOT / "src/SettingsEnglish.h").read_text(encoding="utf8"), re.M)}
    assert fallbacks == en["settings"]
    print(f"PASS {len(used)} travel + {len(fallbacks)} settings keys, English fallbacks, no NPC dictionary")
    with tempfile.TemporaryDirectory() as folder:
        src, dst = Path(folder)/"custom.json", Path(folder)/"test.zip"
        src.write_bytes(t.encoded(ko))
        t.build(src, dst, strict=True)
        with ZipFile(dst) as z:
            assert z.namelist() == [t.TRANSLATIONS + "custom.json"]
            assert json.loads(z.read(t.TRANSLATIONS + "custom.json")) == ko
        patch = {"story": {"hostile": "Test!"},
                 "format": {"minutes_seconds": "{sec} + {min}"},
                 "settings": {"iAirPreset": "Vuelo"}}
        src.write_bytes(b"\xef\xbb\xbf" + t.encoded(patch))
        t.build(src, dst)
        with ZipFile(dst) as z:
            resource = json.loads(z.read(t.TRANSLATIONS + "custom.json"))
            assert resource["story"]["hostile"] == "Test!" and resource["hud"] == en["hud"]
            assert "names" not in resource
            assert resource["settings"]["iAirPreset"] == "Vuelo"
        expect_invalid(lambda: t.build(src, dst, strict=True))
        backup = dst.read_bytes()
        for bad in ({"hud": {"arrived": 9}}, {"extra": {}}, {"hud": {"typo": "Arrival"}},
                    {"format": {"minutes": "Minute"}}, {"format": {"seconds": "{sec}{sec}"}},
                    {"format": {"hours": "{hour} {min:02}"}}, {"hud": {"arrived": " "}},
                    {"names": {"NPC": "Unwanted override"}}, {"format": {"count": "{number}"}},
                    {"settings": {"iAirPreset_77": "1"}}, {"settings": {"iAirPreset_1": 12}}, {"map": {"title": "x"*81}}):
            src.write_bytes(t.encoded(bad))
            expect_invalid(lambda: t.build(src, dst))
            assert dst.read_bytes() == backup
        src.write_text('{"hud":{},"hud":{}}', encoding="utf-8")
        expect_invalid(lambda: t.build(src, dst))
    print("PASS full and partial overlays, option keys, placeholders, control characters, duplicate and unknown keys")


if __name__ == "__main__":
    main()
