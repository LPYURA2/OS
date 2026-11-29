"""Exercise on-disk GPT/StyleFS validation, including independent valid replicas."""
import ctypes as C
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import uuid
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import install_stylefs as install

Byte = C.c_uint8
U64 = C.c_uint64
Read = C.CFUNCTYPE(C.c_bool, C.c_void_p, U64, C.POINTER(Byte))


class Part(C.Structure):
    _fields_ = [("first", U64), ("sectors", U64), ("id", Byte*16)]


class Disk(C.Structure):
    _fields_ = [("id", Byte*16), ("part", Part*5), ("redundant", C.c_bool)]


class Geometry(C.Structure):
    _fields_ = [(name, U64) for name in ("start","sectors","dir","inode","data_start")]


class InstalledDisk(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.work = tempfile.TemporaryDirectory()
        path = Path(cls.work.name) / "layout.so"
        subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Werror","-fPIC","-shared",
                        "-I",ROOT/"include",ROOT/"kernel/installed_disk.c","-o",path],check=True)
        cls.lib=C.CDLL(str(path))
        cls.lib.installed_disk_open.argtypes=[Read,C.c_void_p,U64,C.POINTER(Disk)]
        cls.lib.installed_disk_open.restype=C.c_bool
        cls.lib.installed_volume_open.argtypes=[Read,C.c_void_p,C.POINTER(Part),C.POINTER(Geometry),C.POINTER(C.c_bool)]
        cls.lib.installed_volume_open.restype=C.c_bool

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def setUp(self):
        self.image=tempfile.TemporaryFile()
        self.addCleanup(self.image.close)
        self.size=3<<40  # GPT positions exceed 32 bits; no file payload is implied.
        self.count=self.size//512
        self.parts=install.sizes(self.size,600000,600000)
        self.ids=[uuid.uuid4() for _ in self.parts]
        self.diskid=uuid.uuid4()
        self.image.truncate(self.size)
        self.table()
        self.first,self.length=self.parts[-1]
        self.header=install.geometry_sector(self.length,self.ids[-1])
        self.write(self.first,self.header*2)
        self.reads=[]
        def read(ctx,lba,out):
            self.reads.append(lba)
            if lba>=self.count:
                return False
            data=self.get(lba)
            C.memmove(out,data,512)
            return len(data)==512
        self.read=Read(read)
        self.disk=Disk()
        self.geo=Geometry()
        self.red=C.c_bool()

    def table(self):
        install.partition_table(self.image,self.count,self.diskid,self.parts,self.ids)

    def write(self,lba,data):
        self.image.seek(lba*512)
        self.image.write(data)

    def get(self,lba):
        self.image.seek(lba*512)
        return self.image.read(512)

    def open_disk(self):
        return self.lib.installed_disk_open(self.read,None,self.count,C.byref(self.disk))

    def volume(self):
        return self.lib.installed_volume_open(self.read,None,C.byref(self.disk.part[4]),C.byref(self.geo),C.byref(self.red))

    def test_real_geometry_and_bounded_reads(self):
        self.assertTrue(self.open_disk())
        self.assertTrue(self.disk.redundant)
        self.assertEqual(self.disk.part[4].sectors,self.length)
        self.assertEqual(set(self.reads),set(range(34))|set(range(self.count-33,self.count)))
        self.reads.clear()
        self.assertTrue(self.volume())
        self.assertEqual(self.reads,[self.first,self.first+1])
        self.assertEqual((self.geo.start,self.geo.sectors,self.red.value),(2,self.length-2,True))

    def test_primary_and_backup_separately(self):
        for lba in (1,self.count-1,2,self.count-33):
            with self.subTest(lba=lba):
                old=self.get(lba)
                self.write(lba,bytes(512))
                self.assertTrue(self.open_disk())
                self.assertFalse(self.disk.redundant)
                self.write(lba,old)
        self.write(1,bytes(512))
        self.write(self.count-1,bytes(512))
        self.assertFalse(self.open_disk())

    def test_conflicting_valid_tables(self):
        old=self.get(1)
        self.diskid=uuid.uuid4()
        self.table()
        self.write(1,old)
        self.assertFalse(self.open_disk())

    def test_overlap_duplicate_id_and_moved_reserve(self):
        self.parts[3]=self.parts[2]
        self.table()
        self.assertFalse(self.open_disk())
        self.parts=install.sizes(self.size,600000,600000)
        self.ids[4]=self.ids[2]
        self.table()
        self.assertFalse(self.open_disk())
        self.ids[4]=uuid.uuid4()
        a,b=self.parts[3];self.parts[3]=(a,b-1)
        self.table()
        self.assertFalse(self.open_disk())

    def test_hybrid_mbr_and_media_size(self):
        mbr=bytearray(self.get(0))
        self.assertEqual(struct.unpack_from("<I",mbr,458)[0],0xffffffff)
        mbr[466]=0x83
        self.write(0,mbr)
        self.assertFalse(self.open_disk())
        self.table()
        self.count-=1
        self.assertFalse(self.open_disk())

    def test_lost_one_or_both_geometry_headers(self):
        self.assertTrue(self.open_disk())
        self.write(self.first,bytes(512))
        self.assertTrue(self.volume());self.assertFalse(self.red.value)
        self.write(self.first+1,bytes(512))
        self.assertFalse(self.volume())

    def test_geometry_identity_and_conflict(self):
        self.assertTrue(self.open_disk())
        h=install.geometry_sector(self.length,self.ids[2])
        self.write(self.first,h*2)
        self.assertFalse(self.volume())
        self.write(self.first,self.header)
        h=bytearray(self.header)
        struct.pack_into("<Q",h,40,2)
        struct.pack_into("<I",h,64,0)
        struct.pack_into("<I",h,64,zlib.crc32(h))
        self.write(self.first+1,h)
        self.assertFalse(self.volume())

    def test_regions_cannot_escape(self):
        self.assertTrue(self.open_disk())
        h=bytearray(self.header)
        struct.pack_into("<Q",h,24,2**64-14)
        struct.pack_into("<I",h,64,0)
        struct.pack_into("<I",h,64,zlib.crc32(h))
        self.write(self.first,h*2)
        self.assertFalse(self.volume())

    def test_creation_preserves_existing_target(self):
        with tempfile.TemporaryDirectory() as root:
            path=Path(root)/"existing.img"
            path.write_bytes(b"owner file")
            with self.assertRaises(FileExistsError):
                install.install(path,path,self.size,600000)
            self.assertEqual(path.read_bytes(),b"owner file")
        with self.assertRaises(ValueError):
            install.sizes(64<<20,600000,600000)


if __name__=="__main__":
    unittest.main()
