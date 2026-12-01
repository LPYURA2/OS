#!/usr/bin/env python3
"""Launch the actual independent Explorer.tea from a real ID-managed volume."""
import argparse
import hashlib
import json
import subprocess
from pathlib import Path
from test import ROOT, firmware_path
from test_stylefs_paged_guest_34 import boot, fixture, require, run, read_sector, N, START, BOUNDARY, SENTINEL
TAG=b"STYLEOS-SFS50-PRIVATE-V2".ljust(512,b"\0")
SERIAL="STYLEOS-SFS50-DATA"
def main():
    p=argparse.ArgumentParser();p.add_argument("--output",type=Path,required=True)
    p.add_argument("--edit-131",action="store_true");p.add_argument("--dual-133",action="store_true");args=p.parse_args()
    require(not(args.edit_131 and args.dual_133),"separate dual fixture")
    out=args.output.resolve();out.mkdir(parents=True,exist_ok=False)
    require(subprocess.check_output(["qemu-system-x86_64","--version"],text=True).startswith("QEMU emulator version 8.2.2 "), "unvalidated QEMU")
    fw=(firmware_path("OVMF_CODE","OVMF_CODE"),firmware_path("OVMF_VARS","OVMF_VARS"))
    require(all(fw),"OVMF missing")
    tool=out/"fixture"
    run("gcc","-std=c11","-O2","-Wall","-Wextra","-Werror","-DSTYLEFS_HOST_FORMAT","-I",ROOT/"include",
        ROOT/"tools/stylefs_paged_fixture_34.c",
        *[ROOT/("kernel/"+s+".c") for s in ("stylefs_paged_stream64","stylefs_paged_pair64","stylefs_inode_root64","stylefs_inode_pages64","stylefs_namespace64","stylefs_dircommit64","stylefs_directory64","stylefs_alloc64","stylefs_map64","stylefs_extent64","block_service")],"-o",tool)
    folder=out/"build"
    run("python3",ROOT/"tools/build.py","--arch","x86_64","--desktop-owned-shell-865","--live-volume-50","--explorer-app-125",*(["--explorer-edit-131"] if args.edit_131 or args.dual_133 else []),*(["--explorer-dual-133"] if args.dual_133 else []),"--output",folder)
    manifest=json.loads((folder/"x86_64/owned-shell-compiler.json").read_text())
    require(manifest["profile"]=="live-volume-50" and "-DSTYLEOS_EXPLORER_APP_125=1" in manifest["flags"],"isolated profile")
    require(("-DSTYLEOS_EXPLORER_EDIT_131=1" in manifest["flags"])==(args.edit_131 or args.dual_133),"write profile isolation")
    require(("-DSTYLEOS_EXPLORER_DUAL_133=1" in manifest["flags"])==args.dual_133,"dual profile isolation")
    iso=folder/"x86_64/StyleOS-owned-shell-865.iso"
    package=folder/"x86_64/explorer-app-125/Explorer.tea"
    info=json.loads((package.parent/"manifest.json").read_text())
    pages=(info["code_bytes"]+4095)//4096+(info["data_bytes"]+4095)//4096+1
    require(info["sha256"]==hashlib.sha256(package.read_bytes()).hexdigest(),"exact package identity")
    volume=out/"provision.raw";run(tool,"newtea125",volume,package)
    raw=out/"edited.raw";fixture(raw,N,volume,TAG)
    before=hashlib.sha256(volume.read_bytes()).digest()
    peer_raw=None
    if args.dual_133:
        peer_volume=out/"peer-provision.raw";run(tool,"new50",peer_volume)
        peer_raw=out/"peer.raw";peer_tag=b"STYLEOS-SFS50-PEER-V1".ljust(512,b"\0");fixture(peer_raw,N,peer_volume,peer_tag)
    try:
        result=boot(out/"edit",iso,raw,N,SERIAL,"SFS39 MOUNT PASS",0,fw,live=True,tea69=True,tea_stop_only=True,native_file88=True,explorer_app125_pages=pages,explorer_edit131=args.edit_131,dual_raw=peer_raw)
    except Exception:
        log=out/"edit/debug.log"
        if log.exists():print(log.read_bytes()[-16384:].decode("ascii",errors="replace"),flush=True)
        raise
    recovered=out/"recovered.raw"
    recovered.write_bytes(b"".join(read_sector(raw,x) for x in range(START,N)))
    if args.dual_133:
        require(before==hashlib.sha256(recovered.read_bytes()).digest(),"master modified")
        peer_recovered=out/"peer-recovered.raw"
        peer_recovered.write_bytes(b"".join(read_sector(peer_raw,x) for x in range(START,N)))
        run(tool,"check133",peer_recovered,"verified")
        require(read_sector(peer_raw,0)==peer_tag and read_sector(peer_raw,BOUNDARY-1)==SENTINEL,"peer protected sectors")
        result["cold_host_dual_verified"]=True
        peer_raw.unlink();peer_volume.unlink();peer_recovered.unlink()
    elif args.edit_131:
        require(before!=hashlib.sha256(recovered.read_bytes()).digest(),"write fixture unchanged")
        run(tool,"check13120",recovered,"verified")
        result["cold_host_mount_verified"]=True
        try:
            cold=boot(out/"cold",iso,raw,N,SERIAL,"SFS39 MOUNT PASS",0,fw,live=True,tea69=True,tea_stop_only=True,native_file88=True,explorer_app125_pages=pages,explorer_cold131=True)
        except Exception:
            log=out/"cold/debug.log"
            if log.exists():print(log.read_bytes()[-16384:].decode("ascii",errors="replace"),flush=True)
            raise
        require(cold["written_bytes"]==0,"cold boot wrote data")
        after=hashlib.sha256(b"".join(read_sector(raw,x) for x in range(START,N))).digest()
        require(after==hashlib.sha256(recovered.read_bytes()).digest(),"cold boot altered volume")
        result["cold_guest"]=cold
    else:require(before==hashlib.sha256(recovered.read_bytes()).digest(),"read-only Explorer changed volume")
    require(read_sector(raw,0)==TAG and read_sector(raw,BOUNDARY-1)==SENTINEL,"protected sectors changed")
    (out/"results.json").write_text(json.dumps(result,indent=2)+"\n")
    raw.unlink();volume.unlink();recovered.unlink()
    print("EXPLORER131 GUEST PASS: actual UI mutations, independent cold host mount, retirement" if args.edit_131 else "EXPLORER125 GUEST PASS: actual Explorer.tea, real rows, composed window, zero writes, retirement")
if __name__=="__main__":main()
