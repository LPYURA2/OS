#!/usr/bin/env python3
"""Real installed guest -> user export -> cold file -> independent guest.

Only the actual user-produced capsule crosses the two disposable images.
No kernel test mode or preinstalled third-party application is used.
"""
import argparse
import hashlib
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import time

from install_stylefs import helper, install_signed_pool, run_image
from sign_installed_generation import sign
from system_update import raw_public
from test_users_guest_132 import (
    DISK_BYTES, SESSION, catalog_fixture, catalog_open_external, catalog_exit_ready,
    catalog_wait_until, complete_serial_lines, fresh, guest, guest_capsule_import,
    guest_catalog_install, initial_welcome, keys, poweroff, require, session,
    verify, view, wait, welcome_ordinal,
)

PAGE = b'STYLEOS CAPSULE133 EXPORT PAGE token='
COMMIT = b'STYLEOS CAPSULE133 USER EXPORT status='


def export_review(d, name, attempt):
    frame = d.screen(f'export-{attempt}-desktop')
    # Four built-ins and one installed app. The production Start geometry
    # is checked at these same coordinates by test_start_menu_132.c.
    # QEMU's HMP sendkey menu was not delivered to the guest in CI 133.96.
    # Exercise the real secondary pointer gesture, not a test-only shortcut.
    d.click(60, frame.h-28); view(d, 'START', attempt)
    d.click(100, frame.h-138); wait(d, b'STYLEOS START132 APPS', seconds=120, occurrence=attempt)
    wait(d, b'STYLEOS TEA133 CATALOG ENTRY ordinal=0x0000000000000000 ', seconds=120, occurrence=attempt)
    x,y=325,frame.h-92
    d.move(x,y)
    before=len(complete_serial_lines(d.uart.read_bytes()))
    for down in (True,False):
        d.call('input-send-event',events=[{'type':'btn','data':{'button':'right','down':down}}])
        time.sleep(.1)
    pos=f' x=0x{x:016x} y=0x{y:016x} '.encode()
    def gesture(lines):
        events=[line for line in lines if line.startswith(b'STYLEOS S863 EVENT ') and pos in line]
        pressed=False
        for line in events:
            if b' buttons=0x0000000000000002 ' in line: pressed=True
            if pressed and b' buttons=0x0000000000000000 ' in line: return True
        return False
    catalog_wait_until(d,before,gesture,'right-button press/release not delivered at catalog app row')
    d.screen(f'export-{attempt}-context')
    d.click(345,frame.h-113)
    d.screen(f'export-{attempt}-summary')
    keys(d, 'f2', 'ctrl-a', *name, 'ret', 'ctrl-ret')
    first = wait(d, PAGE, seconds=120, occurrence=1 if attempt == 1 else 6)
    m = re.fullmatch(re.escape(PAGE)+rb'(0x[0-9a-f]{16}) record=0x0000000000000000 offset=0x0000000000000000', first)
    require(m, 'missing first presented export page')
    token = m[1]
    for record, offset in ((1,0),(2,0),(2,32),(2,64)):
        keys(d, 'ctrl-ret')
        require(not any(x.startswith(COMMIT) for x in complete_serial_lines(d.uart.read_bytes())), 'early consent exported package')
        keys(d, 'right')
        wait(d, PAGE+token+f' record=0x{record:016x} offset=0x{offset:016x}'.encode(), seconds=120)
    d.screen(f'export-{attempt}-final')


def guest_export(d, b):
    initial_welcome(d); keys(d, 'down','ret'); view(d,'SECRET'); keys(d,'t','e','a','7','ret')
    bob = session(wait(d, SESSION, seconds=120)); require(bob[:2] == b[:2], 'wrong export profile')
    wait(d,b'STYLEOS DESKTOP READY',seconds=120)
    frame=d.screen('export-initial'); d.x,d.y=frame.w//2,frame.h*3//4
    export_review(d,'cancelled',1); keys(d,'esc')
    require(not any(x.startswith(COMMIT) for x in complete_serial_lines(d.uart.read_bytes())), 'cancelled review committed')
    export_review(d,'roundtrip',2); keys(d,'ctrl-ret')
    wait(d,COMMIT+b'0x0000000000000000',seconds=120)
    d.screen('export-success'); keys(d,'esc','ctrl-alt-q'); welcome_ordinal(d,3,0)


def verify_archive(path, external):
    # Independent parser and OpenSSL verification, not the exporter itself.
    blob=path.read_bytes(); package=external.read_bytes()
    require(len(blob)>=216 and blob[:8]==b'STYCAP02','wrong exported envelope')
    version,arch,count,size=struct.unpack_from('<IIQQ',blob,8)
    require((version,arch,count)==(2,0x8664,1) and size==len(blob)-192,'wrong full transfer inventory')
    payload=blob[160:-32]; require(hashlib.sha512(payload).digest()==blob[32:96],'wrong payload digest')
    kind,flags,n,sz=struct.unpack_from('<IIQQ',payload,0)
    expected=hashlib.sha256(package).hexdigest().encode()+b'.tea'
    require((kind,flags,n,sz)==(1,0,len(expected),len(package)) and payload[24:24+n]==expected and payload[24+n:]==package,'exported package differs')
    with tempfile.TemporaryDirectory() as tmp:
        t=Path(tmp); (t/'key.der').write_bytes(bytes.fromhex('302a300506032b6570032100')+blob[-32:]); (t/'message').write_bytes(blob[:96]); (t/'sig').write_bytes(blob[96:160])
        subprocess.run(['openssl','pkeyutl','-verify','-pubin','-keyform','DER','-inkey',t/'key.der','-rawin','-in',t/'message','-sigfile',t/'sig'],check=True)
    print('CAPSULE133 exported exact package, SHA-512, Ed25519 PASS',flush=True)


def main(efi,out):
    out.mkdir(parents=True,exist_ok=False)
    version=subprocess.check_output(['qemu-system-x86_64','--version'],text=True)
    require(re.search(r'\bversion 8\.2\.2\b',version),'acceptance requires QEMU 8.2.2')
    (out/'qemu-version.log').write_text(version)
    public=out/'test-public.bin'; pkg=out/'system.supdate'; program=helper(out)
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        key=Path(tmp)/'key.pem'; subprocess.run(['openssl','genpkey','-algorithm','ED25519','-out',key],check=True)
        public.write_bytes(raw_public(key)); sign(efi,pkg,13226,key)
    source=out/'source.raw'; dest=out/'destination.raw'
    install_signed_pool(pkg,public,source,DISK_BYTES); install_signed_pool(pkg,public,dest,DISK_BYTES)
    require(not source.samefile(dest),'independent installations required')
    for disk,label in ((source,'source'),(dest,'destination')):
        with guest(out/(label+'-fresh'),disk,True) as d:
            a,b=fresh(d,True)
        verify(program,disk,public,pkg)
        if disk==source: sa,sb=a,b
        else: da,db=a,b
    external=out/'000-a.tea'; catalog_fixture(out,external)
    with source.open('r+b') as f: run_image(program,'put-pool-profile-fixture',f,public,str(external),str(sb[1]),external.name)
    with guest(out/'source-install',source,True) as d: guest_catalog_install(d,sb,True,expected_signed=False)
    with guest(out/'source-export',source,True) as d: guest_export(d,sb)
    with guest(out/'source-poweroff',source,True) as d: poweroff(d,sa)
    capsule=out/'000-0.capsule'
    with source.open('rb') as f:
        run_image(program,'absent-pool-profile-root-file',f,public,'-',str(sb[1]),'cancelled.capsule')
        run_image(program,'extract-pool-profile-root-file',f,public,str(capsule),str(sb[1]),'roundtrip.capsule')
    verify_archive(capsule,external)
    with dest.open('r+b') as f: run_image(program,'put-pool-profile-fixture',f,public,str(capsule),str(db[1]),capsule.name)
    with guest(out/'destination-import',dest,True) as d: guest_capsule_import(d,db,True,review_pages=((0,32),(0,64)))
    with guest(out/'destination-launch',dest,True) as d:
        bob,pid,gen,root,_=catalog_open_external(d,db,True)
        before=len(complete_serial_lines(d.uart.read_bytes()))
        keys(d,'ctrl-alt-q'); view(d,'CLOSE_APPS'); keys(d,'ret')
        catalog_wait_until(d,before,lambda lines:catalog_exit_ready(lines,pid,gen,root,0x3e,require_ack=True),'restored process failed normal close')
        wait(d,b'STYLEOS USER CLOSE_APPS132 COMPLETE action=0x0000000000000002',seconds=120)
        welcome_ordinal(d,3,0)
    with guest(out/'destination-poweroff',dest,True) as d: poweroff(d,da)
    for disk in (source,dest): verify(program,disk,public,pkg)
    print('CAPSULE133 independent installed guest roundtrip, review cancellation and cold launch PASS',flush=True)


if __name__=='__main__':
    p=argparse.ArgumentParser(); p.add_argument('--efi',type=Path,required=True); p.add_argument('--output',type=Path,required=True); a=p.parse_args(); main(a.efi.resolve(),a.output.resolve())
