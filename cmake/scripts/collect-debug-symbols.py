#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
"""Retain matching first-party PDB/ELF/dSYM symbols, indexed by public crash identities.

Run after building, before deleting the build tree. Output is a separate support
artifact, never a file to attach to a public diagnostic report automatically.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import uuid
import zipfile


def run(*args):
    return subprocess.check_output(list(map(str,args)),text=True,encoding="utf-8",errors="replace").strip()


def pe_identity(path):
    data=path.read_bytes()
    if data[:2]!=b"MZ": return None
    pe=struct.unpack_from("<I",data,0x3c)[0]
    if data[pe:pe+4]!=b"PE\0\0": return None
    sections=struct.unpack_from("<H",data,pe+6)[0]
    optional_size=struct.unpack_from("<H",data,pe+20)[0]
    optional=pe+24
    magic=struct.unpack_from("<H",data,optional)[0]
    directories=optional+(112 if magic==0x20b else 96)
    debug_rva,debug_size=struct.unpack_from("<II",data,directories+6*8)
    def file_offset(rva):
        for index in range(sections):
            section=optional+optional_size+index*40
            virtual_size,address,size,offset=struct.unpack_from("<IIII",data,section+8)
            if address<=rva<address+max(virtual_size,size): return offset+rva-address
        return None
    debug=file_offset(debug_rva)
    if debug is None: return None
    for offset in range(debug,debug+min(debug_size,128*28),28):
        kind,size,rva,pointer=struct.unpack_from("<IIII",data,offset+12)
        if kind==2 and size>=24 and data[pointer:pointer+4]==b"RSDS":
            identity=uuid.UUID(bytes_le=data[pointer+4:pointer+20]).hex.upper()
            age=struct.unpack_from("<I",data,pointer+20)[0]
            return f"PDB-{identity}-{age:X}"
    return None


def selected(path):
    name=path.name.lower()
    return (name in {"sally.exe","sally-qt.exe","sally-qt","salmon.exe","tserver.exe","salupdate.exe"}
            or name.endswith(".spl") or "winscp" in name or "pictview" in name
            or ("utils" in path.parts and name.endswith((".exe",".dll")))
            or ("plugins" in path.parts and "Qt6" not in path.parts and name.endswith((".dll",".so",".dylib")))) and path.is_file()


def pdb_identity(path):
    data=path.read_bytes()
    if not data.startswith(b"Microsoft C/C++ MSF 7.00"): return None
    page,_,pages,directory_size,_,block_map=struct.unpack_from("<6I",data,32)
    if page<512 or page>65536 or directory_size>16*1024*1024 or pages*page>len(data): return None
    count=(directory_size+page-1)//page
    indices=struct.unpack_from(f"<{count}I",data,block_map*page)
    directory=b"".join(data[i*page:(i+1)*page] for i in indices)[:directory_size]
    streams=struct.unpack_from("<I",directory)[0]
    if streams<2 or streams>100000: return None
    sizes=struct.unpack_from(f"<{streams}I",directory,4)
    offset=4+4*streams
    for index,size in enumerate(sizes):
        count=0 if size==0xffffffff else (size+page-1)//page
        blocks=struct.unpack_from(f"<{count}I",directory,offset); offset+=count*4
        if index==1:
            info=b"".join(data[i*page:(i+1)*page] for i in blocks)[:size]
            if len(info)<28: return None
            age=struct.unpack_from("<I",info,8)[0]
            return f"PDB-{uuid.UUID(bytes_le=info[12:28]).hex.upper()}-{age:X}"
    return None


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime",type=Path,required=True)
    parser.add_argument("--output",type=Path,required=True)
    parser.add_argument("--platform",choices=["windows","linux","macos"],required=True)
    parser.add_argument("--build",required=True,help="Exact source commit used by this build")
    args=parser.parse_args()
    root=args.runtime.resolve(strict=True)
    records=[]
    args.output.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="sally-symbols-") as tmp:
        stage=Path(tmp)
        # Package copies can be stripped or stale in an incremental build. Retain
        # symbols from the original build outputs, before bundling/signing copies.
        for binary in sorted(p for p in root.rglob("*") if selected(p)
                             and not any(part.endswith(("-bundle",".app",".dSYM")) for part in p.relative_to(root).parts)):
            # Resource sidecars, archive files and directories are not code images.
            magic=binary.open("rb").read(4)
            if magic[:2]!=b"MZ" and magic!=b"\x7fELF" and magic not in (b"\xcf\xfa\xed\xfe",b"\xca\xfe\xba\xbe"):
                continue
            relative=binary.relative_to(root)
            dest=stage/relative
            dest.parent.mkdir(parents=True,exist_ok=True)
            symbols=[]
            if args.platform=="windows":
                identity=pe_identity(binary)
                pdb=binary.with_suffix(".pdb")
                if identity and pdb.is_file():
                    if pdb_identity(pdb)!=identity: raise RuntimeError(f"PDB does not match {relative}")
                    target=dest.with_suffix(".pdb"); shutil.copy2(pdb,target); symbols=[target.relative_to(stage).as_posix()]
            elif args.platform=="linux":
                match=re.search(r"Build ID:\s*(\w+)",run("readelf","-n",binary))
                identity="ELF-"+match.group(1) if match else None
                if identity:
                    if ".debug_info" not in run("readelf","-S",binary): raise RuntimeError(f"No debug information in {relative}")
                    target=dest.with_name(dest.name+".debug")
                    run("objcopy","--only-keep-debug",binary,target)
                    symbols=[target.relative_to(stage).as_posix()]
            else:
                identities=re.findall(r"UUID:\s*([0-9A-Fa-f-]+)",run("dwarfdump","--uuid",binary))
                identity="MachO-"+identities[0].replace("-","").lower() if identities else None
                if identity:
                    target=dest.with_name(dest.name+".dSYM")
                    run("dsymutil",binary,"-o",target)
                    symbols=[p.relative_to(stage).as_posix() for p in target.rglob("*") if p.is_file()]
            if not identity or not symbols:
                raise RuntimeError(f"Missing matching debug identity/symbols for {relative}")
            records.append(dict(module=relative.as_posix(),symbol_id=identity,symbols=symbols,
                                sha256=hashlib.sha256(binary.read_bytes()).hexdigest()))
        if not records: raise RuntimeError("No first-party code images found")
        (stage/"index.json").write_text(json.dumps(dict(schema_version=1,build=args.build,platform=args.platform,modules=records),indent=2)+"\n",encoding="utf-8")
        with zipfile.ZipFile(args.output,"w",zipfile.ZIP_DEFLATED,compresslevel=6) as archive:
            for path in sorted(stage.rglob("*")):
                if path.is_file(): archive.write(path,path.relative_to(stage).as_posix())
    print(f"Retained {len(records)} matching symbol sets: {args.output}")


if __name__=="__main__": main()
