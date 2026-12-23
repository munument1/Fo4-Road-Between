"""Assemble a checked x64 game package and a separate, buildable source tree."""
from pathlib import Path
from hashlib import sha256
from configparser import ConfigParser
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED
import json, re, struct
import pefile
import translate

root=Path(__file__).resolve().parent
dist=root.parent/"dist"
dist.mkdir(exist_ok=True)
version=re.search(r'^set_version\("([0-9.]+)"\)',(root/"xmake.lua").read_text(encoding="utf-8"),re.M)[1]
name="RoadsBetweenFO4-"+version
binary=root/"build/windows/x64/releasedbg/RoadsBetweenFO4.dll"
cfg=root/"RoadsBetweenFO4.ini"
commons=root/"vendor/commonlibf4"
digest=lambda b:sha256(b).hexdigest()
def require(value,message):
    if not value:
        raise RuntimeError(message)
def validate(data):
    for prefix in (str(root), root.as_posix()):
        for enc in ("utf-8", "utf-16le"):
            require(prefix.encode(enc).lower() not in data.lower(),
                    "Local build path in DLL. Rebuild with the release path mapping enabled.")
    pe=pefile.PE(data=data)
    require(pe.FILE_HEADER.Machine==0x8664 and pe.FILE_HEADER.Characteristics&0x2000,"Expected an x64 DLL")
    exports={s.name.decode("ascii"):s.address for s in pe.DIRECTORY_ENTRY_EXPORT.symbols}
    require(set(exports)=={"F4SEPlugin_Query","F4SEPlugin_Load","F4SEPlugin_Version","RoadsBetweenFO4_RouteV1"},"Unexpected plugin exports")
    info=pe.get_data(exports["F4SEPlugin_Version"],0x254)
    require(struct.unpack_from("<16I",info,0x210)==(0x010a0a30,0x010b0f00)+14*(0,),"Unexpected game versions")
    major,minor,patch=map(int,version.split("."))
    require(struct.unpack_from("<II",info)==(1,major<<24|minor<<16|patch<<4),"F4SE version mismatch")
    require(info[8:].split(b"\0",1)[0]==b"RoadsBetweenFO4","Wrong F4SE plugin name")
    for block in pe.DIRECTORY_ENTRY_DEBUG:
        path=getattr(getattr(block,"entry",None),"PdbFileName",b"")
        require(not path or path.rstrip(b"\0")==b"RoadsBetweenFO4.pdb","Unexpected debug path")
    imports=[x.dll.decode("ascii") for x in pe.DIRECTORY_ENTRY_IMPORT]
    require(not any(s.lower().endswith("d.dll") and s.startswith(("MSVCP","VCRUNTIME")) for s in imports),"Debug runtime dependency")
    return dict(machine="AMD64",exports=sorted(exports),imports=imports)
def archive(suffix,files):
    path=dist/(name+"-"+suffix+".zip")
    require(len(files)==len(set(k.casefold() for k in files)),"Archive path collision")
    # Fixed entry metadata makes packaging reproducible for an unchanged build.
    with ZipFile(path,"w") as z:
        for key,file in sorted(files.items()):
            require(not key.startswith("/") and ".." not in key.split("/") and "\\" not in key,key)
            item=ZipInfo(key,(2026,12,20,0,0,0))
            item.create_system=0
            item.external_attr=32
            z.writestr(item,file.read_bytes(),compress_type=ZIP_DEFLATED,compresslevel=9)
    with ZipFile(path) as z:
        require(z.testzip() is None and set(z.namelist())==set(files),path.name+" failed verification")
        for key,file in files.items():
            require(z.read(key)==file.read_bytes(),"Content mismatch: "+key)
    print(path.name,len(files),"files,",path.stat().st_size,"bytes")
    return dict(name=path.name,bytes=path.stat().st_size,sha256=digest(path.read_bytes()),files=len(files))
sources=[p for p in (root/"src").iterdir() if p.suffix in (".h",".cpp",".in")]
require(binary.stat().st_mtime>=max(p.stat().st_mtime for p in [*sources,root/"xmake.lua"]),"Run xmake build first")
config=ConfigParser()
config.read(cfg,encoding="utf-8-sig")
settings=config["Routes"]
require(all(settings.getint(k)==n for k,n in dict(VirtualKey=119,AutoOpenMap=1,Korean=0,Dashed=1,ExportPath=0,MaxArrows=24).items()),"Check release settings")
psc=root/"scripts/RoadsBetweenJourney.psc"
pex=root/"build/papyrus/out/RoadsBetweenJourney.pex"
require(pex.stat().st_mtime>=max(psc.stat().st_mtime,(root/"compile_script.py").stat().st_mtime),"Run compile_script.py")
code=pex.read_bytes()
require(code[:8]==bytes.fromhex("de c0 57 fa 03 09 02 00") and all(s in code for s in
    (b"RoadsBetweenJourney",b"CommitGroupRoute",b"RevealGroup",b"RoomFor",b"Active",b"CanEngage",b"AtPoint",b"RideView",b"ParkedPoints",b"BeginTimedRide",b"FastTravel",b"MetGroup",b"CompleteRoute",b"Visit")),"Invalid journey bridge")
import build_stories
build_stories.build(check_only=True)
english,korean=root/"locale/en.json",root/"locale/ko.json"
base=translate.read(english)
for language,path in (("en",english),("ko",korean)):
    values=translate.merge(base,translate.read(path),strict=True)
    require("settings" in values and "mcm" not in values and "names" not in values,"Native translation resources")
    require(len(values["settings"])==105 and all(isinstance(v,str) for v in values["settings"].values()),
            "Check Fusion Settings translation coverage")
meta=validate(binary.read_bytes())
meta.update(version=version,dll_sha256=digest(binary.read_bytes()))
docs="Docs/RoadsBetweenFO4/"
mod={"F4SE/Plugins/"+p.name:p for p in (binary,cfg)}
mod["Scripts/"+pex.name]=pex
mod.update({translate.TRANSLATIONS+p.name:p for p in (english,korean)})
meta["script_sha256"]=digest(code)
mod.update({docs+p:root/p for p in ("README.md","README.ko.md","TRANSLATION.md","THIRD_PARTY.md","SCENARIOS.md","SCENARIOS.ko.md")})
mod.update({docs+"notices/"+p.name:p for p in (root/"notices").glob("*.txt")})
mod.update({docs+"notices/"+key:commons/path for key,path in {
        "CommonLib-GPL-3.0.txt":"LICENSE","CommonLib-EXCEPTIONS.txt":"EXCEPTIONS",
        "CommonLib-MIT.txt":"res/license/MIT","DearModdingUI-API.txt":"lib/dearmoddingui-api/LICENSE"}.items()})
mod[docs+"notices/FusionFramework-LICENSE.txt"]=root/"vendor/FusionFramework/LICENSE"
f4se_files={"F4SE/Plugins/RoadsBetweenFO4."+x for x in ["dll","ini"]}
f4se_files.update(translate.TRANSLATIONS+code+".json" for code in ("en","ko"))
require({k for k in mod if k.startswith("F4SE/")}==f4se_files,"Package allow-list")
mod[docs+"QuickStart.json"]=root/"examples"/"QuickStart.template"
author_files=[root/"tools"/name for name in ("FieldTrial.json","ModTrap.json","CompanionTrial.json","scenario-pack.schema.json")]
for page in author_files:mod[docs+page.name]=page
meta["mod"]=archive("FusionMap-MO2",mod)
packs=[root/"examples"/f for f in ("MileSixRadio.json","Turnpike.json")]
meta["examples"]=archive("Example-Scenarios-MO2",
    {"F4SE/Plugins/RoadsBetweenFramework/Scenarios/"+p.name:p for p in packs})
kit={"custom.json":english,"locale/en.json":english,"locale/ko.json":korean,"translate.py":root/"translate.py",
     "TRANSLATION.md":root/"TRANSLATION.md"}
meta["translations"]=archive("Translator-Kit",{"Translator/"+k:v for k,v in kit.items()})
src={}
def include(path):
    require(path.is_file() and not path.is_symlink(),str(path))
    key="native/"+path.relative_to(root).as_posix()
    src[key]=path
for p in [*sources,cfg,english,korean,root/"stories.json",root/"build_stories.py",root/"translate.py",root/"TRANSLATION.md",psc,root/"compile_script.py",root/"xmake.lua",root/"package.py",root/"BUILD.ko.md",root/"README.md",root/"README.ko.md",root/"THIRD_PARTY.md"]:
    include(p)
for p in [*author_files,*packs,root/"examples"/"QuickStart.template",root/"SCENARIOS.md",root/"SCENARIOS.ko.md"]:include(p)
for p in (root/"notices").glob("*.txt"):include(p)
for p in (root/"tests").iterdir():
    if p.suffix in (".cpp",".py",".h"):include(p)
for p in commons.rglob("*"):
    if not p.is_file() or any(part.startswith(".") for part in p.relative_to(commons).parts):continue
    if p.suffix in (".h",".cpp",".c",".lua",".in",".natvis",".md",".cmake",".txt",".json",".py") or p.name in ("LICENSE","EXCEPTIONS","MIT"):
        include(p)
for n in ("FusionMap/LICENSE","FusionMap/src/map/RouteLink.h","FusionFramework/LICENSE","FusionFramework/include/fusionui/Abi.h",
          "FusionFramework/include/fusionui/FusionUI.h","FusionFramework/include/fusionui/Settings.h",
          "FusionFramework/include/fusionframework/Api.h","FusionFramework/include/fusionframework/contracts/B21Vehicles.h"):
    include(root/"vendor"/n)
require(not any(k.endswith((".pdb",".dll",".exe",".esm",".esl",".esp",".ba2",".fos")) for k in src),"Invalid source input")
meta["source"]=archive("source",src)
(dist/(name+"-manifest.json")).write_text(json.dumps(meta,indent=2)+"\n",encoding="utf-8")
print("Verified",meta["machine"],", ".join(meta["exports"]))
print("DLL SHA256",meta["dll_sha256"])
