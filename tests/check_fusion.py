"""Offline Fusion readiness check for a new release. Never loads third-party DLLs."""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile
import pefile

from check_settings_api import check as check_ui

ROOT = Path(__file__).resolve().parents[1]

def info(path):
    with pefile.PE(str(path),fast_load=True) as pe:
        if pe.FILE_HEADER.Machine != 0x8664:
            raise ValueError('Expected a 64-bit Fusion plugin')
        pe.parse_data_directories(directories=[0])
        addr=next((s.address for s in pe.DIRECTORY_ENTRY_EXPORT.symbols if s.name==b'F4SEPlugin_Version'),0)
        if not addr: raise ValueError('Missing plugin metadata in '+path.name)
        header,v=struct.unpack('<II',pe.get_data(addr,8))
        print(path.name, f"{v>>24}.{(v>>16)&255}.{(v>>4)&4095}",flush=True)
        if header!=1 or not 0x02020000<=v<0x04000000:
            raise ValueError("Unsupported SDK generation in "+path.name)
        return v

def inspect(overlay,framework,vehicles,tester):
    m=info(overlay)
    f=info(framework)
    if m>=0x03000000 and f<0x03000000:
        raise ValueError('Map 3.x needs Framework 3.x')
    check_ui(framework)
    if vehicles:
        info(vehicles)
        print('Check the riding API, seat, vehicle data and game call sites in the target environment.')
    with pefile.PE(str(overlay),fast_load=True) as pe:
        section=next(s for s in pe.sections if s.Name.rstrip(b'\0')==b'.text')
        if not section.Characteristics & 0x20000000:
            raise ValueError('Missing executable code section')
        table=pe.OPTIONAL_HEADER.DATA_DIRECTORY[3]
        start,size=section.VirtualAddress,section.Misc_VirtualSize
        if not 0<size<=0x4000000 or not 0<table.Size<=0x400000:
            raise ValueError('Invalid PE section size')
        data=pe.get_data(start,size)
        unwind=pe.get_data(table.VirtualAddress,table.Size)
        if len(data)!=size or len(unwind)!=table.Size: raise ValueError('Truncated module')
        with tempfile.TemporaryDirectory() as tmp:
            parts=Path(tmp)/'layout.bin'
            parts.write_bytes(struct.pack('<6I',start,size,0,0,0,0)+data+unwind)
            print("Static check only. The plugin repeats layout checks on the live module.",flush=True)
            return subprocess.run([str(tester.resolve()),str(parts),'--inspect']).returncode

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('map',type=Path)
    parser.add_argument('framework',type=Path)
    parser.add_argument('vehicles',type=Path,nargs='?')
    parser.add_argument('--tester',type=Path,default=ROOT/'build/windows/x64/releasedbg/rbmapcheck.exe')
    args=parser.parse_args()
    try: raise SystemExit(inspect(args.map,args.framework,args.vehicles,args.tester))
    except (OSError,ValueError,StopIteration,pefile.PEFormatError,struct.error) as e:
        parser.exit(2,'Fusion check failed. '+str(e)+'\n')
