import json
import tempfile
import threading
import time
import unittest
from pathlib import Path
import sunucu

class TestOlcum(unittest.TestCase):
    def test_model(self):
        self.assertAlmostEqual(sunucu.derinlik(sunucu.LUT[100][0]),sunucu.LUT[100][1],places=6)
        self.assertIsNone(sunucu.derinlik(0))
    def test_protokol_ve_kayit(self):
        with tempfile.TemporaryDirectory() as d:
            s=sunucu.State(d)
            row=['A','0']
            for i in range(16):row += [str(i),str(20+i),'0']
            s.ingest(','.join(row));s.ingest('E,100,2,1,35.0');s.ingest('H,101,2,36.0,1');s.ingest('V,102,2048')
            snap=s.snapshot();self.assertEqual(snap['samples'][2]['mt'],36);self.assertEqual(snap['events'][2][0]['yon'],1);self.assertEqual(snap['vcc']['ch1'],2048)
            lines=[json.loads(x) for x in Path(s.path).read_text().splitlines()];self.assertEqual(len(lines),18)
    def test_sahte(self):
        with tempfile.TemporaryDirectory() as d:
            s=sunucu.State(d);threading.Thread(target=sunucu.fake_loop,args=(s,),daemon=True).start();time.sleep(.12)
            self.assertTrue(s.snapshot()['fresh']);self.assertEqual(len([x for x in s.samples if x]),16)
            # Daemon thread is still running; keep its destination available until process exits.
            s.save=lambda obj: None
if __name__=='__main__': unittest.main()
