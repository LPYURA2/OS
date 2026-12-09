"""VM2 SDK positive and negative geometry tests; no guest execution claim."""
import pathlib,struct,sys,tempfile,unittest
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from tea_package import pack,inspect,validate_elf,TeaError

def elf():
    b=bytearray(8193);b[:7]=b'\x7fELF\x02\x01\x01'
    struct.pack_into('<HHIQQQIHHHHHH',b,16,2,62,1,0x180000000,64,0,0,64,56,3,0,0,0)
    struct.pack_into('<IIQQQQQQ',b,64,1,5,4096,0x180000000,0,1,17*1024**2,4096)
    struct.pack_into('<IIQQQQQQ',b,120,1,6,8192,0x2000000000,0,1,2**32+4096,4096)
    struct.pack_into('<IIQQQQQQ',b,176,0x6474e551,6,0,0,0,0,17*1024**2,4096)
    b[4096]=0xc3;b[8192]=1
    return b
class VM2(unittest.TestCase):
    def test_pack(self):
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d);(p/'app.elf').write_bytes(elf())
            m=pack(p/'app.tea',p/'app.elf','styleos.vm2test','VM2 test','1.0.0','x86_64',True)
            self.assertEqual(inspect(p/'app.tea'),m)
    def test_reject(self):
        for off,value in [(120+16,0x180000000),(120+16,1<<47),(176+40,0),(176+40,1<<44),(120+40,1<<44),(64+16,0x180000001)]:
            with self.subTest(off=off,value=value):
                b=elf();b[7:9]=b'\xff\x02';struct.pack_into('<Q',b,off,value)
                with self.assertRaises(TeaError):validate_elf(b,'x86_64')
if __name__=='__main__':unittest.main()
