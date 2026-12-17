"""Build a small, flat Type 2 AppImage on Windows or Linux, without mounting it."""
import hashlib
from pathlib import Path
from struct import pack, unpack_from
import sys
import zlib

ROOT=Path(__file__).resolve().parent.parent
build=Path(sys.argv[1]) if len(sys.argv)>1 else ROOT/"build"
runtime=(build/"runtime-x86_64").read_bytes()
if hashlib.sha256(runtime).hexdigest()!="617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46":
    raise ValueError("Use the pinned AppImage type2 runtime or review and update the digest")
assert runtime[8:11]==b"AI\x02"
assert unpack_from("<Q",runtime,40)[0]+unpack_from("<H",runtime,58)[0]*unpack_from("<H",runtime,60)[0]==len(runtime)
engine=(build/"spen-linux").read_bytes()
assert engine[:6]==b"\x7fELF\x02\x01" and unpack_from("<H",engine,18)[0]==62
icon=b'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><rect width="64" height="64" rx="14" fill="#10141d"/><path d="M13 51l4-14L44 10l10 10-27 27z" fill="#65e6c2"/></svg>'
files={
    "AppRun":b"""#!/bin/sh
set -eu
cd "$(dirname "$0")"
if ! command -v python3 >/dev/null || ! python3 -I -B -c 'import tkinter' 2>/dev/null; then
    echo 'SpenUSB requires Python 3 and Tk (python3-tk on Debian/Ubuntu).' >&2
    exit 1
fi
exec python3 -I -B app.py
""",
    "SpenUSB.desktop":b"""[Desktop Entry]
Type=Application
Name=SpenUSB Experimental
Exec=AppRun
Icon=SpenUSB
Categories=Utility;
Terminal=false
""",
    ".DirIcon":icon,"SpenUSB.svg":icon,
    "spen-linux":engine,
    "app.py":(ROOT/"linux/app.py").read_text().encode(),
    "LICENSE":(ROOT/"LICENSE").read_bytes(),
    "EXPERIMENTAL.md":(ROOT/"EXPERIMENTAL.md").read_bytes(),
    "NOTICES.md":(ROOT/"NOTICES.md").read_bytes(),
}
# SquashFS v4. Single metadata block for each table, no fragments, UID 0.
def meta(data):
    assert 0<len(data)<8192
    return pack("<H",0x8000|len(data))+data

def inode(kind,mode,num):
    return pack("<4H2I",kind,mode,0,0,0,num)

block=131072
image=bytearray(96)
nodes=bytearray()
directory=bytearray(pack("<III",len(files)-1,0,2))
for i,(name,data) in enumerate(sorted(files.items()),2):
    offset=len(image)
    sizes=[]
    for start in range(0,len(data),block):
        raw=data[start:start+block]
        chunk=zlib.compress(raw,9)
        if len(chunk)<len(raw):
            sizes.append(len(chunk))
            image.extend(chunk)
        else:
            sizes.append(len(raw)|1<<24)
            image.extend(raw)
    directory.extend(pack("<HhHH",len(nodes),i-2,2,len(name)-1)+name.encode())
    nodes+=inode(2,0o755 if name in ("AppRun","spen-linux") else 0o644,i)
    nodes+=pack("<4I",offset,0xffffffff,0,len(data))
    nodes+=pack("<"+"I"*len(sizes),*sizes)
root=len(nodes)
nodes+=inode(1,0o755,1)+pack("<IIHHI",0,2,len(directory)+3,0,len(files)+2)
inodes=len(image)
image+=meta(nodes)
dirs=len(image)
image+=meta(directory)
ids=len(image)
image+=meta(pack("<I",0))
index=len(image)
image+=pack("<Q",ids)
missing=2**64-1
image[:96]=pack("<5I6H8Q",0x73717368,len(files)+1,0,block,0,1,17,0xA11,1,4,0,
                root,len(image),index,missing,inodes,dirs,ids,missing)
image+=bytes(-len(image)%4096)
(build/"spen.squashfs").write_bytes(image)
dest=ROOT/"SpenUSB-experimental-x86_64.AppImage"
dest.write_bytes(runtime+image)
dest.chmod(0o755)
print(hashlib.sha256(dest.read_bytes()).hexdigest(),dest.name)
