"""Check the external package fixture and authenticated guest receipt ordering."""
from pathlib import Path
import struct
import tempfile
from zipfile import ZipFile
from build_native_sample_69 import make
from test_users_guest_132 import catalog_fixture, catalog_refresh_ready, catalog_exit_ready, catalog_live_input, portable_capsule_fixture


def rect(elf):
    offset = struct.unpack_from('<Q', elf, 72)[0]
    code = elf[offset:offset+40]
    assert code[:5] == b'\xbe\x00\x00\x00\x12'
    values = []
    for i in range(5):
        instruction = code[5+7*i:12+7*i]
        assert instruction[:3] == bytes((0xc7, 0x46, i*4))
        values.append(struct.unpack_from('<I', instruction, 3)[0])
    return tuple(values)


def main():
    with tempfile.TemporaryDirectory() as temp:
        folder = Path(temp)
        make(folder, 0, 'Legacy', 0x2579a1)
        assert rect((folder/'Legacy.elf').read_bytes()) == (0,0,160,120,0x2579a1)
        external = folder/'external.tea'
        catalog_fixture(folder, external)
        with ZipFile(external) as z:
            assert rect(z.read('bin/x86_64/app.elf')) == (0,0,640,400,0x2579a1)
        capsule=folder/'guest.capsule';portable_capsule_fixture(external,capsule)
        blob=capsule.read_bytes();assert blob[:8]==b'STYCAP02' and struct.unpack_from('<Q',blob,16)[0]==4
        import hashlib
        assert hashlib.sha512(blob[160:-32]).digest()==blob[32:96]
        assert blob[160:-32].endswith(b'projects/independent/external-document.txtcapsule-data')
    pid, gen, root = (f'0x{x:016x}'.encode() for x in (2,17,0xa43c000))
    identity = b' pid='+pid+b' gen='+gen
    input_prefix = b'STYLEOS TEA70 INPUT-COUNTS'+identity
    f5 = input_prefix+b' kind=0x0000000000000001 code=0x000000000000003f'
    q = input_prefix+b' kind=0x0000000000000001 code=0x0000000000000010'
    park = b'STYLEOS TEA70 PARK'+identity
    wake = b'STYLEOS TEA70 WAKE'+identity
    frame = b'STYLEOS NATIVE FRAME'+identity+b' root='+root+b' status=0x0000000000000000 first=0x00000000002579a1'
    assert not catalog_refresh_ready([park, f5, frame], pid)
    assert not catalog_refresh_ready([park, f5, frame.replace(b'status=0x0000000000000000', b'status=0x0000000000000001'), park], pid)
    assert not catalog_refresh_ready([f5, frame, park, wake], pid)
    assert catalog_refresh_ready([park, f5, frame, park], pid)
    release = b'STYLEOS PM132 ROOT RELEASE slot=0x0000000000000000 root='+root+b' gen=0x0000000000000012 pages=0x0000000000000010'
    terminal = b'STYLEOS NATIVE TERMINAL'+identity+b' root='+root+b' state=0x0000000000000004'
    assert not catalog_exit_ready([release, q, terminal], pid, gen, root)
    assert not catalog_exit_ready([q, release.replace(root,b'0x000000000a42a000'), terminal], pid, gen, root)
    assert not catalog_exit_ready([q, release, terminal[:-1]+b'5'], pid, gen, root)
    assert catalog_exit_ready([q, release, terminal], pid, gen, root)
    close=q.replace(b'code=0x0000000000000010',b'code=0x000000000000003e')
    assert not catalog_exit_ready([q, release, terminal], pid, gen, root,0x3e)
    assert catalog_exit_ready([close, release, terminal], pid, gen, root,0x3e)
    ack=b'STYLEOS TEA133 CLOSE ACK'+identity+b' root='+root+b' request=0x000000000000002a decision=0x0000000000000001'
    assert not catalog_exit_ready([close, release, terminal], pid, gen, root,0x3e,True)
    assert not catalog_exit_ready([ack,close,release,terminal], pid, gen, root,0x3e,True)
    assert not catalog_exit_ready([close,ack[:-1]+b'2',release,terminal], pid, gen, root,0x3e,True)
    assert catalog_exit_ready([close,ack,release,terminal], pid, gen, root,0x3e,True)
    ordinary = input_prefix+b' kind=0x0000000000000001 code=0x000000000000001e'
    assert catalog_live_input([ordinary], pid, gen, 0x1e)
    assert not catalog_live_input([park, frame], pid, gen, 0x1e)
    assert not catalog_live_input([ordinary.replace(gen, b'0x0000000000000018')], pid, gen, 0x1e)
    assert not catalog_live_input([ordinary, terminal], pid, gen, 0x1e)
    assert not catalog_live_input([q], pid, gen, 0x1e)
    print('TEA133 guest contract: exact frame geometry, fresh F5, live nonblocking input, exact close/normal exit/root release PASS')


if __name__ == '__main__':
    main()
