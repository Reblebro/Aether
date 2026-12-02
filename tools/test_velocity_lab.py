import importlib.util
import pathlib
import unittest

spec=importlib.util.spec_from_file_location("lab",pathlib.Path(__file__).with_name("velocity-lab.py"))
lab=importlib.util.module_from_spec(spec);spec.loader.exec_module(lab)


def marker(seq,ack):
    return lab.MAGIC+b"".join((b"\xff\xff\xff" if v&(1<<i) else b"\0\0\0")*4 for v in (seq,ack) for i in range(16))


class TestLab(unittest.TestCase):
    def test_marker(self):
        self.assertEqual(lab.decode_marker(marker(480,8)),(480,8))
        self.assertIsNone(lab.decode_marker(b"x"*420))
        data=bytearray(marker(480,8));data[42]=3
        self.assertIsNone(lab.decode_marker(data))
    def test_location(self):
        width,height=200,20
        row=b"\0"*(5*3)+marker(0,0)+b"\0"*((width-145)*3)
        blank=b"\0"*(width*3)
        image=blank*6+row*8+blank*6
        self.assertEqual(lab.locate_marker(image,width,height),(5,10,-2))
    def test_random_order(self):
        x=lab.order_for(["old","parent","firefox"],[30,1500],5,1729)
        self.assertEqual(x,lab.order_for(["old","parent","firefox"],[30,1500],5,1729))
        self.assertEqual(len(x),30)
        for i in range(0,len(x),3):self.assertEqual(set(t[2] for t in x[i:i+3]),{"old","parent","firefox"})
        self.assertGreater(len({tuple(t[2] for t in x[i:i+3]) for i in range(0,len(x),3)}),1)
    def test_output(self):
        digest,size=lab.payload_hash()
        self.assertEqual(len(digest),64);self.assertGreater(size,10000)
    def test_quantiles(self):
        self.assertEqual(lab.percentile([0,100],.95),95)
        self.assertIsNone(lab.percentile([],.95))
    def test_exclusion(self):
        x={"size":30,"repeat":1,"arm":"old","status":"failed"}
        y={"size":30,"repeat":1,"arm":"parent","status":"passed"}
        self.assertEqual(lab.paired([x,y],["old","parent"],[30],1)["30"]["parent"]["valid_pairs"],0)


if __name__=="__main__":unittest.main()
