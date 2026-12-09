#!/usr/bin/env python3
import argparse
import subprocess
import zipfile
import struct
from tea_package import pack
from pathlib import Path
from build_native_sample_69 import build
ROOT=Path(__file__).resolve().parents[1]
def main():
    p=argparse.ArgumentParser();p.add_argument("--output",type=Path,required=True);a=p.parse_args()
    out=a.output.resolve();out.mkdir(parents=True,exist_ok=False)
    build(out)
    package=out/"Native-peer.tea";meta=out/"manifest.json"
    with zipfile.ZipFile(package) as z:meta.write_bytes(z.read("manifest.json"))
    files="stylefs_paged_object64 stylefs_paged_stream64 stylefs_paged_pair64 stylefs_inode_root64 stylefs_inode_pages64 stylefs_namespace64 stylefs_dircommit64 stylefs_directory64 stylefs_alloc64 stylefs_map64 stylefs_extent64 block_service native_tea_stylefs native_tea_package native_tea_elf".split()
    # Same canonical packer and actual StyleFS install/resolve path; no
    # padding-only test: the ELF contains a file-backed 126-page RX segment.
    large=bytearray(512*1024)
    large[:7]=b"\x7fELF\x02\x01\x01"
    struct.pack_into("<HHIQQQIHHHHHH",large,16,2,62,1,0x10000000,64,0,0,64,56,2,0,0,0)
    struct.pack_into("<IIQQQQQQ",large,64,1,5,4096,0x10000000,0x10000000,126*4096,126*4096,4096)
    struct.pack_into("<IIQQQQQQ",large,120,1,6,127*4096,0x12000000,0x12000000,16,64,4096)
    large[4096:4098]=b"\xeb\xfe"
    large[127*4096]=7
    elf=out/"Large.elf";elf.write_bytes(large)
    large_package=out/"Large.tea";large_meta=out/"Large.json"
    pack(large_package,elf,"styleos.largefixture","Large fixture","1.0.0","x86_64")
    with zipfile.ZipFile(large_package) as z:large_meta.write_bytes(z.read("manifest.json"))
    for cc in ("gcc","clang"):
        exe=out/cc
        subprocess.run([cc,"-std=c11","-O1","-g","-Wall","-Wextra","-Werror","-DSTYLEFS_HOST_FORMAT","-DSTYLEOS_TEA106_TEST",
          "-fsanitize=address,undefined","-fno-pie","-no-pie","-I",str(ROOT/"include"),
          str(ROOT/"tests/test_native_tea_stylefs.c"),*[str(ROOT/"kernel"/(f+".c")) for f in files],"-o",str(exe)],check=True)
        result=subprocess.check_output([exe,package,meta],text=True)
        print(cc,result,end="");(out/(cc+".log")).write_text(result)
        exe=out/(cc+"-pm132-large")
        subprocess.run([cc,"-std=c11","-O1","-g","-Wall","-Wextra","-Werror","-DSTYLEFS_HOST_FORMAT","-DSTYLEOS_TEA106_TEST","-DSTYLEOS_PM132_NATIVE_EXECUTOR",
          "-ffunction-sections","-fdata-sections","-Wl,--gc-sections","-fsanitize=address,undefined","-fno-pie","-no-pie","-I",str(ROOT/"include"),
          str(ROOT/"tests/test_native_tea_stylefs.c"),*[str(ROOT/"kernel"/(f+".c")) for f in files],str(ROOT/"kernel/native_app_image_75.c"),"-o",str(exe)],check=True)
        result=subprocess.check_output([exe,large_package,large_meta],text=True)
        print(cc+"-pm132-large",result,end="");(out/(cc+"-pm132-large.log")).write_text(result)
if __name__=="__main__":main()
