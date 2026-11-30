#!/usr/bin/env python3
"""Fresh single-pool signed seed and CONTROL acceptance (not boot)."""
import argparse
import hashlib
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
    private.unlink()
    bad=out/"damaged.supdate"
    payload=bytearray(package.read_bytes())
    payload[-1]^=1
    bad.write_bytes(payload)
    disk=out/"pool.raw"
    size=256*1024*1024
    parts=pool_sizes(size)
    ids=[uuid.uuid4() for _ in parts]
    with disk.open("x+b") as f:
        f.truncate(size)
        partition_table(f,size//512,uuid.uuid4(),parts,ids,pool=True)
        f.seek(parts[2][0]*512)
        f.write(geometry_sector(parts[2][1],ids[2])*2)
        f.flush()
        run_image(program,"provision-pool-fixture",f)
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
    call("update-pool-signed",package,False)
    require(digest()==after,"bad or stale update changed disk")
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
            subprocess.run([program,"recover-pool-signed",str(f.fileno()),public],pass_fds=(f.fileno(),),check=True)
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
    disk.unlink()
    print("SINGLE POOL UPDATE PASS: real held runs, staged signature, atomic revision, checkpoint, measured space, two successive updates",flush=True)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--efi",type=Path,required=True)
    p.add_argument("--output",type=Path,required=True)
    a=p.parse_args()
    main(a.efi,a.output)
