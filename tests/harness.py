"""HeadlessHarness 0.3.0 driver for the isolated RoutesQA portable instance. No desktop input."""
import os, sys, subprocess, json, time, shutil, re, zipfile
from pathlib import Path
import psutil
if not __debug__: raise RuntimeError("QA safety checks require assertions. Run Python without -O.")
root=Path(__file__).resolve().parents[2]
runtime=os.environ.get("RB_RUNTIME","ae")
assert runtime in ("ae","og")
qa=root/"work"/"RB-QA"
if runtime=="og" or os.environ.get("RB_QA_FRESH")=="1":
    qa=qa/"stories-110"/runtime.upper()
mo=qa/"MO2"
profile=mo/"profiles/RoutesQA"
out=root/"native"/"results"/"headless"
out.mkdir(parents=True,exist_ok=True)
game=qa/"Game" if runtime=="og" else Path(os.getenv("RB_GAME",r"C:\Games\Steam\steamapps\common\Fallout 4"))
hh=Path(os.getenv("RB_HARNESS",r"D:\Fallout34\mods\HeadlessHarness for AI Testing"))
config=qa/"harness-config.json"
config.write_text(json.dumps(dict(gameDir=str(game),mo2Dir=str(mo),runsLimitGB=0.0,
    runtimes={runtime:dict(mo2Executable="F4SE",profile="RoutesQA")})),encoding="utf-8")
os.environ.update(FO4_HARNESS_CONFIG=str(config),FO4_HARNESS_RUNS=str(qa/"runs"),FO4_MO2_DIR=str(mo),FO4_GAME_DIR=str(game))
sys.path.insert(0,str(hh/"runner"))
import fo4test as ft
def procs(name):
    return [p for p in psutil.process_iter(["name","exe"]) if (p.info["name"] or "").casefold()==name.casefold()]
ft.process_running=lambda n:bool(procs(n))
ft.process_paths=lambda n:[Path(p.info["exe"]) for p in procs(n) if p.info["exe"]]
def launch_hidden(*args):
    startup=subprocess.STARTUPINFO()
    startup.dwFlags|=subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow=subprocess.SW_HIDE
    env=os.environ.copy()
    env["PATH"]=os.pathsep.join(x for x in env.get("PATH","").split(os.pathsep) if "openai.codexprimaryruntime" not in x.lower())
    return subprocess.Popen([str(mo/"ModOrganizer.exe"),*args],cwd=mo,env=env,startupinfo=startup)
ft.start_mo2=launch_hidden
def deploy_lab():
    if procs("Fallout4.exe") or procs("ModOrganizer.exe") or ft.session_path().exists():
        raise RuntimeError("Another game, MO2, or harness session is present")
    assert ft.MO2_DIR==mo and ft.selected_profile()=="RoutesQA" and (mo/"portable.txt").is_file()
    assert ft.runtime_ready(runtime) and ft.file_version(game/"Fallout4.exe").startswith({"ae":"1.11.240","og":"1.10.163"}[runtime])
    assert "LocalSaves=true" in (profile/"settings.ini").read_text()
    assert "LocalSettings=true" in (profile/"settings.ini").read_text()
    assert (profile/"saves/rb-qa-only.txt").is_file()
    assert (mo/"plugins/inibakery.dll").is_file()
    for n in ["Fallout4.ini","Fallout4Custom.ini"]:
        p=profile/n
        t=re.sub("(?im)^sStartingConsoleCommand=.*\n?","",p.read_text(encoding="utf-8-sig"))
        assert r"sLocalSavePath=__MO_Saves" in t
        p.write_text(t,encoding="utf-8")
    ft.PLUGINS=("HeadlessHarness",)
    ft.deploy(runtime)
    shutil.copy2(root/"native/build/windows/x64/releasedbg/RBMapCapture.dll",mo/"mods/HeadlessHarness/F4SE/Plugins")
    plugin=mo/"mods/RB Preview/F4SE/Plugins"
    binary=root/"native/build/windows/x64/releasedbg/RoadsBetweenFO4.dll"
    files={"F4SE/Plugins/"+p.name:p for p in (binary,root/"native/RoadsBetweenFO4.ini")}
    files["Scripts/RoadsBetweenJourney.pex"]=root/"native/build/papyrus/out/RoadsBetweenJourney.pex"
    for code in ("en","ko"):
        files[f"F4SE/Plugins/RoadsBetweenFO4/Translations/{code}.json"]=root/f"native/locale/{code}.json"
    if (plugin.parents[1]/"MCM/Config/RoadsBetweenFO4/config.json").exists():
        raise RuntimeError("An older MCM page is still present in the QA install")
    if package:=os.getenv("RB_TEST_ZIP"):
        with zipfile.ZipFile(package) as f:
            assert f.testzip() is None and not any(x.upper().startswith("MCM/") for x in f.namelist())
            for rel,item in files.items():
                content=f.read(rel)
                if content!=item.read_bytes(): raise RuntimeError("Outdated build in archive")
    for rel,item in files.items():
        dest=plugin.parents[1]/rel
        dest.parent.mkdir(parents=True,exist_ok=True)
        shutil.copy2(item,dest)
def probe():
    """Check MO2's actual virtual file system without starting Fallout 4."""
    marker=qa/"qa-probe.txt"
    if not (qa/"rbprobe.exe").is_file() or "title=RB Preflight" not in (mo/"ModOrganizer.ini").read_text(encoding="utf8"):
        raise RuntimeError("Build rbprobe and register RB Preflight in this portable lab")
    before=marker.stat().st_mtime_ns if marker.exists() else -1
    launch_hidden("-p","RoutesQA","moshortcut://:RB Preflight").wait(timeout=75)
    if not marker.is_file() or marker.stat().st_mtime_ns==before:
        raise RuntimeError("The virtual-file probe did not write a fresh result")
    result=marker.read_text(encoding="utf-8",errors="replace")
    print(result,flush=True)
    expected=["config=1","__MO_Saves=1","HeadlessHarness.dll=1","RBMapCapture.dll=1","FusionMap.dll=1",
              "FusionFramework.dll=1","RoadsBetweenFO4.dll=1",
              ("version-1-10-163-0.bin=1" if runtime=="og" else "version-1-11-240-0.bin=1")]
    if (qa/"TestLogs").is_dir(): expected.append("privateLogs=1")
    missing=set(expected)-set(result.splitlines())
    if missing: raise RuntimeError(f"Virtual-file probe failed: {missing}")
    assert not procs("Fallout4.exe") and not procs("ModOrganizer.exe")
def setup():
    deploy_lab()
    if runtime=="og" or os.environ.get("RB_QA_FRESH")=="1":
        probe()
    h=ft.launch(runtime,hidden=True)
    status=h.call("harness.status")
    assert status["launched"] and status["runtime"]==runtime
    data=h.call("window.set",visible=False)
    assert not data["visible"]
    (qa/"session-pid.txt").write_text(str(procs("Fallout4.exe")[0].pid))
    return h
def connect():
    games=procs("Fallout4.exe")
    assert len(games)==1 and games[0].pid==int((qa/"session-pid.txt").read_text())
    assert Path(games[0].info["exe"]).resolve()==(game/"Fallout4.exe").resolve()
    assert ft.process_paths("ModOrganizer.exe")==[mo/"ModOrganizer.exe"]
    assert ft.selected_profile()=="RoutesQA" and (profile/"saves/rb-qa-only.txt").is_file()
    h=ft.Harness.connect()
    assert h.call("harness.status")["launched"]
    return h
def call(method,**params):
    result=h.call(method,**params)
    with (out/"run.jsonl").open("a",encoding="utf-8") as f:
        f.write(json.dumps([method,params,result],ensure_ascii=False)+"\n")
    return result
def route(op="status",**kw):
    return call("plugin.call",module="RoadsBetweenFO4.dll",export="RoadsBetweenFO4_RouteV1",params=dict(op=op,**kw))
def frames(n=15,timeout=120):
    # Release the harness pipe periodically during world loads. A single long
    # request can time out just before the first frame of the destination.
    deadline=time.monotonic()+timeout
    if n<=0: return
    # 360 frames take longer than the RPC timeout at 60 fps. Carry the frame
    # target across polls instead of repeatedly requesting a fresh 360.
    target=None
    remaining=n
    while time.monotonic()<deadline:
        result=call("wait.frames",n=min(remaining,60),timeoutMs=5000)
        if result["reached"] and remaining<=60: return
        current=int(result["frames"])
        if target is None:
            # Count only frames we know elapsed during the first poll.
            target=current+n-(min(n,60) if result["reached"] else 0)
        remaining=target-current
        if remaining<=0: return
    raise TimeoutError(f"Did not receive {n} frames during a {timeout} s window")
def wait_ingame(timeout=240):
    deadline=time.monotonic()+timeout
    while time.monotonic()<deadline:
        if call("wait.state",state="ingame",timeoutMs=5000)["reached"]: return
        s=call("harness.status")
        if s["state"]=="paused" and "MessageBoxMenu" in call("input.state").get("menus",[]):
            raise RuntimeError("Test character has an open dialog. Inspect it before continuing.")
    raise TimeoutError(f"No gameplay after {timeout} s")
def wait_route():
    for _ in range(160):
        frames(5)
        state=route()
        if not state.get("running") and not state.get("picking"):
            print("Finished:",state,flush=True)
            frames(14)
            return
    raise TimeoutError("Route not ready")
def shot(name):
    assert re.fullmatch("[a-zA-Z0-9_-]+",name)
    dest=out/(name+".png")
    temp=Path(os.environ["TEMP"])/"RBFO4-QA-01a293d2"
    temp.mkdir(exist_ok=True)
    stage=temp/(name+".png")
    assert call("capture.shot",path=str(stage),timeoutMs=16000)["saved"]
    shutil.copy2(stage,dest)
    print("Frame",name,dest.stat().st_size,flush=True)
def key(name):
    if "+" in name: return call("input.button",keys=name.split("+"),holdMs=130)
    return call("input.button",key=name,holdMs=130)
def client(**params):
    return call("plugin.call",module="RBMapCapture.dll",export="RBMapCapture_FrameV1",params=params)
def composite(name):
    assert re.fullmatch("[a-zA-Z0-9_-]+",name)
    temp=Path(os.environ["TEMP"])/"RBFO4-QA-01a293d2"
    temp.mkdir(exist_ok=True)
    assert client(start=True)["started"]
    for _ in range(10):
        frames(4)
        result=client()
        if not result.get("pending"): break
    print("Composite",name,result,flush=True)
    assert result.get("saved")
    shutil.copy2(temp/"composite.png",out/(name+".png"))
    frames(5)
def status():
    s=call("harness.status")
    print(s,flush=True)
    print(route(),flush=True)
    print("Menus:",call("input.state").get("menus"),flush=True)
if __name__=="__main__":
    params=sys.argv[1:]
    if params==["probe"]:
        deploy_lab()
        probe()
        sys.exit()
    h=setup() if params[0]=="launch" else connect()
    try:
        for part in params:
            cmd,_,arg=part.partition(":")
            if cmd in ("launch","status"): status()
            elif cmd=="settings":
                assert arg in ("open","status","close")
                print(client(settings=arg),flush=True)
            elif cmd=="shot": shot(arg)
            elif cmd=="frame": composite(arg)
            elif cmd=="cursor":
                x,y=map(int,arg.split(","))
                assert client(x=x,y=y)["cursor"]
                frames(5)
            elif cmd=="wait": frames(int(arg))
            elif cmd=="settle": wait_route()
            elif cmd=="coc":
                assert re.fullmatch("[a-zA-Z0-9_]+",arg)
                call("console.run",command="coc "+arg)
                print("Cell:",arg,flush=True)
                frames(60,timeout=240)
                wait_ingame()
                frames(90)
            elif cmd=="key": print(key(arg),flush=True)
            elif cmd=="mouse":
                dx,dy=map(int,arg.split(","))
                print(call("input.mouse",dx=dx,dy=dy),flush=True)
            elif cmd=="route":
                pos=list(map(float,arg.split(",")))
                print(route("preview",**dict(zip(("x","y","z"),pos))),flush=True)
            elif cmd=="world":
                print(route("preview",world=int(arg,16),x=0,y=0),flush=True)
            elif cmd=="pick": print(route("pick"),flush=True)
            elif cmd=="clear": print(route("clear"),flush=True)
            elif cmd=="quit":
                ft.quit_game(h);h=None
                break
            else: raise ValueError(cmd)
    finally:
        if h: h.close()

