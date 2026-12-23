"""Build a separate portable MO2 lab. Copies binaries only, no user instances, INIs, plugins lists or saves."""
from pathlib import Path
import shutil
import os
import sys
import zipfile
import re
if not __debug__: raise RuntimeError("QA setup requires assertions. Run Python without -O.")

root=Path(__file__).resolve().parents[2]
runtime=os.environ.get("RB_RUNTIME","ae")
assert runtime in ("ae","og")
lab=root/"work"/"RB-QA"
if runtime=="og" or os.environ.get("RB_QA_FRESH")=="1":
    lab=lab/"stories-110"/runtime.upper()
qa=lab/"MO2"
source=Path(os.getenv("RB_MO2",r"D:\Fallout34"))
game=lab/"Game" if runtime=="og" else Path(os.getenv("RB_GAME",r"C:\Games\Steam\steamapps\common\Fallout 4"))
if qa.exists():
    raise SystemExit("QA directory already exists, leaving it untouched")
qa.mkdir(parents=True)
for p in source.iterdir():
    if p.is_file() and p.suffix.lower() in (".dll",".exe",".png"):
        shutil.copy2(p,qa/p.name)
for d in ("dlls","platforms","resources","styles","stylesheets","translations","qml","licenses","tutorials"):
    if (source/d).is_dir():
        shutil.copytree(source/d,qa/d)
for d in ("plugins","logs","downloads","overwrite","mods","profiles/RoutesQA/saves"):
    (qa/d).mkdir(parents=True,exist_ok=True)
for dll in ("game_fallout4.dll","inibakery.dll"):
    shutil.copy2(source/"plugins"/dll,qa/"plugins")
if runtime=="og" or os.environ.get("RB_QA_FRESH")=="1":
    shutil.copytree(source/"plugins/plugin_python",qa/"plugins/plugin_python")
    shutil.copy2(root/"native/tests/qa_logs.py",qa/"plugins/qa_logs.py")
    logs=lab/"TestLogs"
    logs.mkdir()
    (logs/"rb-qa-only-log.txt").write_text("RoutesQA", encoding="ascii")
    for name in ("B21_Vehicles","RoadsBetweenFO4","FusionFramework","FusionMap",
                 "HeadlessHarness","f4se","f4se_steam_loader","f4se_loader"):
        (logs/(name+".log")).touch()
profile=qa/"profiles/RoutesQA"
write=lambda p,t: p.write_text(t,encoding="utf-8")
write(qa/"portable.txt","")
def byte_array(s):
    # QSettings stores gamePath as raw UTF-8 bytes, not the Unicode form used by the executable list.
    return "".join(f"\\x{n:02x}" for n in s.encode("utf8"))
write(qa/"ModOrganizer.ini",r"""[General]
gameName=Fallout 4
gamePath=@ByteArray("""+byte_array(str(game))+r""")
selected_profile=@ByteArray(RoutesQA)
version=2.5.2
first_start=false

[Settings]
profile_local_inis=true
profile_local_saves=true
check_for_updates=false
tutorialCompleted=true

[customExecutables]
size=1
1\arguments=
1\binary="""+(game/"f4se_loader.exe").as_posix()+r"""
1\hide=false
1\ownicon=true
1\title=F4SE
1\workingDirectory="""+game.as_posix()+r"""
""")
if runtime=="og" or os.environ.get("RB_QA_FRESH")=="1":
    # Verify the virtual files and profile sentinel in an ordinary process
    # before asking HeadlessHarness to start the game with its window hidden.
    probe=lab/"rbprobe.exe"
    shutil.copy2(root/"native/build/windows/x64/releasedbg/rbprobe.exe",probe)
    ini=qa/"ModOrganizer.ini"
    text=ini.read_text(encoding="utf8").replace("size=1\n","size=2\n")
    probe_fields={"arguments":f'\\"{game.as_posix()}\\" {runtime}',"binary":probe.as_posix(),
                  "hide":"false","ownicon":"true","title":"RB Preflight","workingDirectory":game.as_posix()}
    write(ini,text+"".join("2\\"+k+"="+v+"\n" for k,v in probe_fields.items()))
write(profile/"settings.ini","[General]\nLocalSaves=true\nLocalSettings=true\nArchiveInvalidation=true\n")
for name in ("plugins.txt","loadorder.txt","archives.txt","lockedorder.txt","hideplugins.txt"):
    write(profile/name,"")
ini=(game/"Fallout4_Default.ini").read_text(encoding="latin1")
ini=ini.replace("[General]","[General]\nsLocalSavePath=__MO_Saves\\\nsIntroSequence=\nuLastAspectRatio=1\n")
ini=re.sub(r"(?im)^sResourceDataDirsFinal=.*","sResourceDataDirsFinal=",ini)
ini=ini.replace("[Archive]","[Archive]\nbInvalidateOlderFiles=1")
write(profile/"Fallout4.ini",ini)
prefs=(game/"Fallout4/Fallout4Prefs.ini").read_text(encoding="latin1")
prefs=re.sub(r"(?im)^(bSaveOn\w+|bBorderless|bFull Screen|bTopMostWindow|bMaximizeWindow|bVolumetricLightingEnable)=.*",r"\1=0",prefs)
prefs=re.sub(r"(?im)^iSize W=.*","iSize W=1280",prefs)
prefs=re.sub(r"(?im)^iSize H=.*","iSize H=720",prefs)
write(profile/"Fallout4Prefs.ini",prefs)
write(profile/"Fallout4Custom.ini","[General]\nsLocalSavePath=__MO_Saves\\\n[Archive]\nbInvalidateOlderFiles=1\nsResourceDataDirsFinal=\n")
write(profile/"saves"/"rb-qa-only.txt","RoutesQA")
address=qa/"mods"/"RB Address"/"F4SE"/"Plugins"
address.mkdir(parents=True)
table="version-1-10-163-0.bin" if runtime=="og" else "version-1-11-240-0.bin"
shutil.copy2(source/"mods/Address Library for F4SE Plugins/F4SE/Plugins"/table,address)
for name,z in zip(["RB Framework","RB Map"],sys.argv[1:3],strict=True):
    dest=qa/"mods"/name
    with zipfile.ZipFile(z) as archive:
        for entry in archive.infolist():
            assert (dest/entry.filename).resolve().is_relative_to(dest.resolve())
            if not entry.filename.endswith(".pdb"):
                archive.extract(entry,dest)
plugin=qa/"mods"/"RB Preview"/"F4SE"/"Plugins"
plugin.mkdir(parents=True)
shutil.copy2(root/"native/build/windows/x64/releasedbg/RoadsBetweenFO4.dll",plugin)
cfg=(root/"native/RoadsBetweenFO4.ini").read_text(encoding="utf-8-sig").replace("ExportPath=0","ExportPath=1")
write(plugin/"RoadsBetweenFO4.ini",cfg)
write(profile/"modlist.txt","+RB Preview\n+RB Map\n+RB Framework\n+RB Address\n")
print("Lab set up.")

