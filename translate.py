"""Validate travel and Fusion Settings translations and build a JSON-only overlay."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parent
TRANSLATIONS = "F4SE/Plugins/RoadsBetweenFO4/Translations/"
LIMIT = 512 * 1024


def check(condition, message):
    if not condition:
        raise ValueError(message)


def unique(pairs):
    result = {}
    for key, value in pairs:
        check(key not in result, f"Duplicate JSON key {key!r}")
        result[key] = value
    return result


def read(path):
    check(path.stat().st_size <= LIMIT, f"File exceeds 512 KiB: {path.name}")
    result = json.loads(path.read_text(encoding="utf-8-sig"), object_pairs_hook=unique)
    check(type(result) is dict, f"Expected an object in {path.name}")
    return result


def encoded(obj):
    return (json.dumps(obj, ensure_ascii=False, indent=2) + "\n").encode("utf-8")


def tokens(text):
    pattern = r"\{[a-z_]+\}"
    check(not re.search(r"[{}]", re.sub(pattern, "", text)), f"Malformed placeholder in {text!r}")
    return Counter(re.findall(pattern, text))


def valid(value, key, size=768):
    check(isinstance(value, str) and value.strip() and len(value.encode("utf-8")) <= size and
          not re.search(r"[\x00-\x1f\x7f]", value), f"Invalid or overlong text in {key}")


def merge(original, override, key="", *, strict=False):
    if type(original) is dict:
        check(type(override) is dict, f"Expected a JSON object at {key}")
        extra = override.keys() - original.keys()
        missing = original.keys() - override.keys()
        check(not extra, f"Unexpected keys in {key or 'file'}: {sorted(extra)}")
        check(not strict or not missing, f"Missing keys in {key or 'file'}: {sorted(missing)}")
        result = dict(original)
        for k, value in override.items():
            path = f"{key}.{k}" if key else k
            result[k] = merge(original[k], value, path, strict=strict)
        return result
    if type(original) is list:
        check(type(override) is list and len(original) == len(override), f"Keep the option count in {key}")
        return [merge(old, new, f"{key}[{index}]") for index, (old, new) in
                enumerate(zip(original, override))]
    valid(override, key, 80 if key.startswith("map.") else 768)
    check(tokens(original) == tokens(override), f"Keep the same placeholders in {key}")
    return override


def build(source, output, *, strict=False):
    base = read(ROOT / "locale/en.json")
    strings = merge(base, read(source), strict=strict)
    check(output.suffix.lower() == ".zip" and source.resolve() != output.resolve(), "Select a ZIP output")
    data = {TRANSLATIONS + "custom.json": encoded(strings)}
    check(len(data[TRANSLATIONS + "custom.json"]) <= LIMIT, "Merged JSON exceeds 512 KiB")
    with ZipFile(output, "w") as archive:
        for path, contents in data.items():
            entry = ZipInfo(path, (2026, 12, 21, 0, 0, 0))
            entry.create_system = 0
            entry.external_attr = 32
            archive.writestr(entry, contents, compress_type=ZIP_DEFLATED, compresslevel=9)
    with ZipFile(output) as archive:
        check(set(archive.namelist()) == set(data) and all(archive.read(p) == v for p, v in data.items()),
              "Archive verification failed")


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("file", type=Path, nargs="?", default=ROOT / "custom.json")
    args.add_argument("-o", "--output", type=Path)
    args.add_argument("--strict", action="store_true", help="Require every English key")
    options = args.parse_args()
    out = options.output or options.file.with_name("RoadsBetweenFO4-" + options.file.stem + "-MO2.zip")
    try:
        build(options.file, out, strict=options.strict)
    except (ValueError, OSError, RecursionError) as exc:
        args.error(str(exc))
    print("Verified", out)
    print("Install after Roads Between. Select Custom in Fusion Settings > Script Extender > Roads Between > Language.")


if __name__ == "__main__":
    main()
