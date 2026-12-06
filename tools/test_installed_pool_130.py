#!/usr/bin/env python3
"""Fresh single-pool signed seed and CONTROL acceptance (not boot)."""
import argparse
import hashlib
import os
import shutil
from pathlib import Path
import subprocess
import uuid

from install_stylefs import helper, pool_sizes, partition_table, geometry_sector, run_image
from sign_installed_generation import sign
from system_update import raw_public
from test_installed_generation import span_digest


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def invoke(program, disk, public, action, *args, expected=0, capture=False):
    mode = "rb" if action == "verify-pool-signed" else "r+b"
    with disk.open(mode) as f:
        result = subprocess.run([program, action, str(f.fileno()), public, *args],
                                pass_fds=(f.fileno(),), capture_output=capture)
    require(result.returncode == expected,
            f"{action}: {result.returncode} != {expected}; {result.stderr!r}")
    return result.stdout


def disk_digest(disk):
    return span_digest(disk, 0, disk.stat().st_size // 512)


def provision_pool(program, disk, size, *, empty_user=False):
    parts = pool_sizes(size)
    ids = [uuid.uuid4() for _ in parts]
    with disk.open("x+b") as f:
        f.truncate(size)
        partition_table(f, size // 512, uuid.uuid4(), parts, ids, pool=True)
        f.seek(parts[2][0] * 512)
        f.write(geometry_sector(parts[2][1], ids[2]) * 2)
        f.flush()
        run_image(program, "provision-pool-empty-user" if empty_user else "provision-pool-fixture", f)
    return parts, ids


def capacity_refusal(program, disk, public, package, update, oversized):
    # This candidate exceeds even the entire small pool; the same signed
    # bytes must subsequently install in the roomy pool. No fake signatures
    # or direct modification of allocator metadata.
    require(oversized.stat().st_size > pool_sizes(disk.stat().st_size)[2][1] * 512,
            "capacity fixture does not exceed pool")
    invoke(program, disk, public, "seed-pool-signed", package)
    before = disk_digest(disk)
    output = invoke(program, disk, public, "interrupt-pool-signed", oversized,
                    "held", expected=1, capture=True)
    require(b"POOL HELD" not in output and b"POOL INTERRUPTED" not in output,
            "capacity refusal reached HELD")
    require(disk_digest(disk) == before, "capacity refusal changed disk")
    invoke(program, disk, public, "verify-pool-signed", package)
    invoke(program, disk, public, "recover-pool-signed")
    require(disk_digest(disk) == before, "FREE recovery changed disk")
    invoke(program, disk, public, "update-pool-signed", update)
    invoke(program, disk, public, "verify-pool-signed", update)
    with disk.open("rb") as f:
        run_image(program, "verify-pool-fixture", f)
    print("SINGLE POOL CAPACITY REFUSAL PASS: signed oversized package, zero writes, subsequent update",
          flush=True)


def degraded_refusal(program, clone, control_start, public, update, out):
    # Independent negative fixtures, one intact journal copy each. A
    # degraded hold is not write authority, even when the candidate is valid.
    for index in (0, 1):
        damaged = out / f"degraded-hold-{index}.raw"
        subprocess.run(["cp", "--sparse=always", "--reflink=auto", clone, damaged], check=True)
        with damaged.open("r+b") as f:
            pos = (control_start + index) * 512
            f.seek(pos)
            byte = f.read(1)
            require(byte == b"S", "expected STYHLD01 before corruption")
            f.seek(pos)
            f.write(bytes([byte[0] ^ 1]))
            f.flush()
            os.fsync(f.fileno())
        before = disk_digest(damaged)
        invoke(program, damaged, public, "recover-pool-signed", expected=1)
        require(disk_digest(damaged) == before, "degraded recovery changed disk")
        invoke(program, damaged, public, "update-pool-signed", update, expected=1)
        require(disk_digest(damaged) == before, "degraded update changed disk")
        damaged.unlink()
    print("SINGLE POOL DEGRADED HOLD REFUSAL PASS: either copy damaged, no writes",
          flush=True)


def main(efi, out):
    out.mkdir(parents=True, exist_ok=False)
    program=helper(out)
    private=out/"test-private.pem"
    public=out/"test-public.bin"
    subprocess.run(["openssl","genpkey","-algorithm","ED25519","-out",private],check=True)
    public.write_bytes(raw_public(private))
    package=out/"initial.supdate"
    sign(efi,package,301,private)
    update=out/"next.supdate"
    sign(efi,update,302,private)
    third=out/"third.supdate"
    sign(efi,third,303,private)
    # A signed larger PE overlay is a storage test only, never executed.
    small_sectors = max(16384, ((package.stat().st_size + 511) // 512) * 4 + 4096)
    small_size = (pool_sizes(256 * 1024 * 1024)[2][0] + small_sectors + 33) * 512
    overlay = out / "capacity-overlay.efi"
    shutil.copyfile(efi, overlay)
    with overlay.open("r+b") as f:
        f.truncate(small_sectors * 512)
    oversized = out / "oversized.supdate"
    sign(overlay, oversized, 304, private)
    overlay.unlink()
    private.unlink()
    bad=out/"damaged.supdate"
    payload=bytearray(package.read_bytes())
    payload[-1]^=1
    bad.write_bytes(payload)
    bad_new = out / "damaged-new.supdate"
    payload = bytearray(update.read_bytes())
    payload[-1] ^= 1
    bad_new.write_bytes(payload)
    disk=out/"pool.raw"
    size=256*1024*1024
    parts, ids = provision_pool(program, disk, size)
    def digest():
        return tuple(span_digest(disk,*p) for p in parts)
    def call(action,pkg,expected=True):
        with disk.open("r+b" if action in ("seed-pool-signed","update-pool-signed") else "rb") as f:
            rc=subprocess.run([program,action,str(f.fileno()),public,pkg],pass_fds=(f.fileno(),)).returncode
        require(rc==(0 if expected else 1),f"{action}: {rc}")
    before=digest()
    call("seed-pool-signed",bad,False)
    require(digest()==before,"invalid seed changed disk")
    call("seed-pool-signed",package)
    after=digest()
    require(after[0]==before[0] and after[1]!=before[1] and after[2]!=before[2],"wrong seed writes")
    call("verify-pool-signed",package)
    call("seed-pool-signed",package,False)
    call("verify-pool-signed",bad,False)
    require(digest()==after,"verification or duplicate seed changed disk")
    # Journal binding: exact GPT pool UUID, no writes beyond first two CONTROL sectors.
    with disk.open("rb") as f:
        f.seek(parts[1][0]*512)
        a,b=f.read(512),f.read(512)
        require(a==b and a[:8]==b"STYHLD01" and a[8:24]==ids[2].bytes_le,"wrong control journal")
        require(not any(f.read((parts[1][1]-2)*512)),"unowned CONTROL sectors changed")
    print("SINGLE POOL SIGNED SEED PASS: tamper no writes, one signed file, cold authentication, bound CONTROL, duplicate refusal",flush=True)
    call("update-pool-signed",bad,False)
    call("update-pool-signed",bad_new,False)
    call("update-pool-signed",package,False)
    require(digest()==after,"bad or stale update changed disk")
    # Separate actual disk clone for startup receipt and Data scope tests.
    context_disk=out/"context.raw"
    subprocess.run(["cp","--sparse=always","--reflink=auto",disk,context_disk],check=True)
    before_context=disk_digest(context_disk)
    invoke(program,context_disk,public,"check-pool-context")
    require(disk_digest(context_disk)==before_context,"context/scope refusal wrote disk")
    invoke(program,context_disk,public,"write-pool-context")
    require(disk_digest(context_disk)!=before_context,"scoped write not durable")
    invoke(program,context_disk,public,"verify-pool-signed",package)
    invoke(program,context_disk,public,"update-pool-signed",update)
    invoke(program,context_disk,public,"verify-pool-signed",update)
    after_context=disk_digest(context_disk)
    invoke(program,context_disk,public,"verify-pool-context-file")
    require(disk_digest(context_disk)==after_context,"context file verification wrote disk")
    with context_disk.open("rb") as f: run_image(program,"verify-pool-fixture",f)
    context_disk.unlink()
    print("SINGLE POOL CONTEXT DATA PASS: 18 mismatches refused, System denied, scoped write, stale receipt denied, user file after update",flush=True)
    # The source lives in the same actual pool. Corrupt signed candidate
    # fails without writes, then a valid one is installed from its file map.
    for source,valid in ((bad_new,False),(update,True)):
        local=out/("user-package-good.raw" if valid else "user-package-bad.raw")
        subprocess.run(["cp","--sparse=always","--reflink=auto",disk,local],check=True)
        invoke(program,local,public,"put-pool-user-package",source)
        if valid:
            invoke(program,local,public,"rewrite-pool-user-package",source)
        original=disk_digest(local)
        result=invoke(program,local,public,"install-pool-user-package",expected=0 if valid else 1,capture=valid)
        if valid:
            import re
            receipt=re.search(rb"POOL USER SOURCE PASS previous-only=(\d+) before-free=(\d+) after-free=(\d+) retired=(\d+)",result)
            require(receipt is not None,"missing measured retained inventory receipt")
            obsolete,before_free,after_free,retired=map(int,receipt.groups())
            require(obsolete==(source.stat().st_size+511)//512 and obsolete>0,
                    "did not measure obsolete user revision")
            require(after_free==before_free+obsolete+retired-(source.stat().st_size+511)//512,
                    "exact retained-space accounting mismatch")
            print(result.decode(),end="",flush=True)
        if not valid:
            require(disk_digest(local)==original,"corrupt user source changed disk")
        invoke(program,local,public,"verify-pool-signed",update if valid else package)
        invoke(program,local,public,"verify-pool-user-package",source)
        with local.open("rb") as f: run_image(program,"verify-pool-fixture",f)
        if valid:
            after_install=disk_digest(local)
            invoke(program,local,public,"install-pool-user-package",expected=1)
            require(disk_digest(local)==after_install,"stale user source changed disk")
        local.unlink()
    print("SINGLE POOL USER SOURCE PASS: bounded streaming, bad/stale refusal, exact approval, original preserved",flush=True)
    # Real profile source; only the trusted caller supplies the profile ID.
    # Confirm that the old Data API cannot borrow this approval or source.
    profiled=out/"profile-source.raw"
    provision_pool(program,profiled,size,empty_user=True)
    invoke(program,profiled,public,"seed-pool-signed",package)
    invoke(program,profiled,public,"put-pool-user-package",bad_new,"6")
    profile_before=disk_digest(profiled)
    invoke(program,profiled,public,"install-pool-user-package","6",expected=1)
    invoke(program,profiled,public,"put-pool-user-package",update,"3",expected=1)
    require(disk_digest(profiled)==profile_before,"bad or foreign profile source wrote disk")
    invoke(program,profiled,public,"rewrite-pool-user-package",update,"6")
    invoke(program,profiled,public,"install-pool-user-package","6")
    invoke(program,profiled,public,"verify-pool-signed",update)
    invoke(program,profiled,public,"verify-pool-user-package",update,"6")
    profile_before=disk_digest(profiled)
    invoke(program,profiled,public,"install-pool-user-package","6",expected=1)
    require(disk_digest(profiled)==profile_before,"stale profile source wrote disk")
    profiled.unlink()
    print("POOL PROFILE SOURCE PASS: wrong scope, corrupt and stale refused, signed update, source retained",flush=True)
    # Each child process stops after a completed durable boundary on
    # a separate sparse clone. Recovery runs in a fresh process without
    # the source package; before commit keep 301, after commit keep 302.
    for cut in ("held","data","staged","committed","accepted","checkpoint","released"):
        clone=out/f"cut-{cut}.raw"
        subprocess.run(["cp","--sparse=always","--reflink=auto",disk,clone],check=True)
        with clone.open("r+b") as f:
            rc=subprocess.run([program,"interrupt-pool-signed",str(f.fileno()),public,update,cut],
                              pass_fds=(f.fileno(),)).returncode
            require(rc==77,f"cut {cut}: {rc}")
        if cut == "held":
            degraded_refusal(program, clone, parts[1][0], public, update, out)
        invoke(program, clone, public, "recover-pool-signed")
        expected=package if cut in ("held","data","staged") else update
        other=update if expected==package else package
        with clone.open("rb") as f:
            subprocess.run([program,"verify-pool-signed",str(f.fileno()),public,expected],pass_fds=(f.fileno(),),check=True)
            require(subprocess.run([program,"verify-pool-signed",str(f.fileno()),public,other],pass_fds=(f.fileno(),)).returncode==1,"wrong selected build")
            run_image(program,"verify-pool-fixture",f)
        recovered=tuple(span_digest(clone,*p) for p in parts)
        with clone.open("r+b") as f:
            subprocess.run([program,"recover-pool-signed",str(f.fileno()),public],pass_fds=(f.fileno(),),check=True)
        require(recovered==tuple(span_digest(clone,*p) for p in parts),"recovery not idempotent")
        require(recovered[0]==before[0],"cut changed ESP")
        # A further actual install proves the recovered volume is writable
        # and its reservation has been retired, without retaining versions.
        with clone.open("r+b") as f:
            subprocess.run([program,"update-pool-signed",str(f.fileno()),public,third],pass_fds=(f.fileno(),),check=True)
        with clone.open("rb") as f:
            run_image(program,"verify-pool-fixture",f)
        clone.unlink()
    print("SINGLE POOL RECOVERY PASS: seven durable process cuts, cold recovery, user sentinel, idempotence, subsequent update",flush=True)
    call("update-pool-signed",update)
    call("verify-pool-signed",update)
    call("verify-pool-signed",package,False)
    after_update=digest()
    call("update-pool-signed",package,False)
    require(digest()==after_update and after_update[0]==before[0],"stale update or ESP changed")
    call("update-pool-signed",third)
    call("verify-pool-signed",third)
    call("verify-pool-signed",update,False)
    with disk.open("rb") as f:
        f.seek(parts[1][0]*512)
        a,b=f.read(512),f.read(512)
        latest=max((a,b),key=lambda p:int.from_bytes(p[40:48],"little"))
        require(latest[80]==0 and latest[81]==0,"reservation not FREE")
        require(not any(f.read((parts[1][1]-2)*512)),"unowned CONTROL sectors changed")
        run_image(program,"verify-pool-fixture",f)
    require(digest()[0]==before[0],"ESP changed after successive updates")
    small = out / "capacity.raw"
    provision_pool(program, small, small_size)
    capacity_refusal(program, small, public, package, update, oversized)
    small.unlink()
    # User documents are not admission requirements. Exercise the same
    # portable controller on a valid fresh pool with no fixture document.
    empty = out / "empty-user.raw"
    provision_pool(program, empty, small_size, empty_user=True)
    invoke(program, empty, public, "seed-pool-signed", package)
    invoke(program, empty, public, "interrupt-pool-signed", update, "committed", expected=77)
    invoke(program, empty, public, "recover-pool-signed")
    invoke(program, empty, public, "verify-pool-signed", update)
    invoke(program, empty, public, "update-pool-signed", third)
    invoke(program, empty, public, "verify-pool-signed", third)
    with empty.open("rb") as f:
        run_image(program, "verify-pool-empty-user", f)
    empty.unlink()
    print("SINGLE POOL EMPTY USER PASS: seed, commit recovery, subsequent update without fixture document", flush=True)
    # Positive control: exact same signed candidate, different capacity.
    invoke(program, disk, public, "update-pool-signed", oversized)
    invoke(program, disk, public, "verify-pool-signed", oversized)
    with disk.open("rb") as f:
        run_image(program, "verify-pool-fixture", f)
    require(digest()[0] == before[0], "capacity control changed ESP")
    print("SINGLE POOL CAPACITY POSITIVE CONTROL PASS: same signed package installed in roomy pool",
          flush=True)
    disk.unlink()
    print("SINGLE POOL UPDATE PASS: real held runs, staged signature, atomic revision, checkpoint, measured space, two successive updates",flush=True)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--efi",type=Path,required=True)
    p.add_argument("--output",type=Path,required=True)
    a=p.parse_args()
    main(a.efi,a.output)
