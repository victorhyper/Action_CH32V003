import sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from protocol import encode,crc8,decode_status
class ProtocolTests(unittest.TestCase):
    def test_crc(self):self.assertEqual(crc8(b'123456789'),0xF4)
    def test_nodes(self):
        for n in (1,2):
            for cmd in ('hello','heartbeat','set','stop','status','clear'):
                f=encode(n,cmd,255);self.assertEqual(len(f),16);self.assertEqual(f[3],n);self.assertEqual(crc8(f[:15]),f[15])
    def test_bounds(self):
        for args in [(3,'hello',1),(1,'hello',256),(1,'set',1,[101,0]),(1,'set',1,[0,0],[1500,2001])]:
            with self.assertRaises(ValueError):encode(*args)
    def test_motor_only_releases_servos(self):
        f=encode(1,'set',2,[100,-100]);self.assertEqual(f[8:12],bytes(4))
        self.assertEqual(encode(1,'set',3,[0,0],[1000,2000])[8:12],bytes([232,3,208,7]))
    def test_status(self):
        raw=bytearray([0x5A,0xA5,1,1,4,1]+[0]*18);raw[-1]=crc8(raw[:-1]);self.assertEqual(decode_status(raw)['state'],'SLAVE_ACTIVE')
        for data in (raw[:23],bytes(24)):
            with self.assertRaises(ValueError):decode_status(data)
if __name__=='__main__':unittest.main()
