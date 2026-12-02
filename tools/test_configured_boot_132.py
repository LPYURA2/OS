#!/usr/bin/env python3
"""Create and verify a NEW disposable test image with two passwordless accounts.
Never pass an existing user disk; this is not the production installer UI.
No QEMU boot is claimed by this host-only test."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
from install_stylefs import ROOT, SOURCES, install_signed_pool, helper, run_image
from sign_installed_generation import sign
from system_update import raw_public


def run(efi, output, build, size):
    if output.exists():
        raise FileExistsError(output)
    with tempfile.TemporaryDirectory(prefix='.styleos-configured-', dir=output.parent) as tmp:
        d = Path(tmp)
        key, public, pkg = d/'key.pem', d/'public.bin', d/'system.supdate'
        subprocess.run(['openssl','genpkey','-algorithm','ED25519','-out',key],check=True)
        public.write_bytes(raw_public(key))
        sign(efi,pkg,build,key)
        disk=d/'configured.raw'
        install_signed_pool(pkg,public,disk,size)
        runner=d/'configured-test'
        modules=(*SOURCES,'system_preferences_132','pool_control_130','update_reserve_130','installed_manifest','pool_generation_130',
                 'initial_setup_132','accounts_132','profile_session_132','user_session_runtime','process_runtime','window_service')
        subprocess.run(['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-DSTYLEFS_HOST_FORMAT','-I',ROOT/'include','-I',ROOT/'third_party/monocypher',
                        ROOT/'tests/test_configured_boot_132.c',*(ROOT/'kernel'/f'{m}.c' for m in modules),
                        ROOT/'third_party/monocypher/monocypher.c',ROOT/'third_party/monocypher/monocypher-ed25519.c','-o',runner],check=True)
        with disk.open('r+b') as f:
            subprocess.run([runner,str(f.fileno()),public],pass_fds=(f.fileno(),),check=True)
        program=helper(d)
        with disk.open('rb') as f:
            run_image(program,'verify-pool-signed',f,public,pkg)
        os.link(disk,output)
        print('Configured disposable image verified (not booted):',output,flush=True)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--efi',required=True,type=Path)
    p.add_argument('--output',required=True,type=Path)
    p.add_argument('--build',required=True,type=int)
    p.add_argument('--disk-bytes',type=int,default=536870912)
    a=p.parse_args()
    run(a.efi,a.output,a.build,a.disk_bytes)
