#!/usr/bin/env python3
"""Host checks of the new guest evidence path, not a guest result."""
import argparse
import hashlib
from pathlib import Path
import struct
import subprocess
import tempfile

from install_stylefs import helper, run_image
from sign_installed_generation import sign
from system_update import raw_public
from test_capsule_roundtrip_guest_133 import verify_archive
from test_installed_pool_130 import provision_pool
from test_users_guest_132 import sparse_digest


def main(efi,out):
    out.mkdir(parents=True,exist_ok=False)
    program=helper(out); disk=out/'fixture.raw'; public=out/'public.bin'; pkg=out/'system.supdate'
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        key=Path(tmp)/'key.pem'; subprocess.run(['openssl','genpkey','-algorithm','ED25519','-out',key],check=True)
        public.write_bytes(raw_public(key)); sign(efi,pkg,13226,key)
        external=out/'fixture.tea'; external.write_bytes(b'contract-only bytes')
        name=hashlib.sha256(external.read_bytes()).hexdigest().encode()+b'.tea'
        payload=struct.pack('<IIQQ',1,0,len(name),external.stat().st_size)+name+external.read_bytes()
        header=b'STYCAP02'+struct.pack('<IIQQ',2,0x8664,1,len(payload))+hashlib.sha512(payload).digest()
        t=Path(tmp); (t/'header').write_bytes(header)
        subprocess.run(['openssl','pkeyutl','-sign','-rawin','-inkey',key,'-in',t/'header','-out',t/'sig'],check=True)
        capsule=out/'parser-fixture.capsule'; capsule.write_bytes(header+(t/'sig').read_bytes()+payload+public.read_bytes())
    verify_archive(capsule,external)
    for at in (96, 170, -1):
        bad=bytearray(capsule.read_bytes()); bad[at]^=1; corrupted=out/'corrupt.capsule'; corrupted.write_bytes(bad)
        try: verify_archive(corrupted,external)
        except (RuntimeError,subprocess.CalledProcessError): pass
        else: raise AssertionError('tampered envelope accepted')
    provision_pool(program,disk,256*1024*1024)
    with disk.open('r+b') as f: run_image(program,'seed-pool-signed',f,public,pkg)
    before=sparse_digest(disk); extracted=out/'cold-extracted.bin'
    with disk.open('rb') as f:
        run_image(program,'extract-pool-profile-root-file',f,public,extracted,'6','fixture.txt')
        run_image(program,'absent-pool-profile-root-file',f,public,'-','6','absent.capsule')
        for operation,path,profile,name in (
            ('extract-pool-profile-root-file',extracted,'6','fixture.txt'),
            ('extract-pool-profile-root-file',out/'missing.bin','6','missing'),
            ('extract-pool-profile-root-file',out/'wrong.bin','3','fixture.txt'),
            ('absent-pool-profile-root-file','-','6','fixture.txt')):
            result=subprocess.run([program,operation,str(f.fileno()),public,path,profile,name],pass_fds=(f.fileno(),))
            assert result.returncode==1
    assert extracted.read_bytes()==bytes((i*37+19)&255 for i in range(513))
    assert not (out/'missing.bin').exists() and not (out/'wrong.bin').exists()
    assert sparse_digest(disk)==before
    disk.unlink()
    print('CAPSULE133 evidence contract: exact cold extraction, no overwrite, absent and wrong-profile refusal, unchanged image, independent envelope tamper checks PASS',flush=True)


if __name__=='__main__':
    p=argparse.ArgumentParser(); p.add_argument('--efi',type=Path,required=True); p.add_argument('--output',type=Path,required=True); a=p.parse_args(); main(a.efi.resolve(),a.output.resolve())
