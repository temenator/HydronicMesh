"""Offline checks. No actual keys, serial ports, compilers or network required."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
import new_pair as pair
import prepare


class ProjectChecks(unittest.TestCase):
    def test_fresh_keys(self):
        a, b = pair.make_records(11, 22), pair.make_records(11, 22)
        self.assertNotEqual(a['remote'][16:48], b['remote'][16:48])
        self.assertEqual(len(a['receiver']), 80)
        self.assertEqual(a['remote'][16:48],a['receiver'][16:48])
        self.assertEqual(a['remote'][4:16],bytes.fromhex('01000000 0b000000 16000000'))
        self.assertEqual(a['receiver'][4:16],bytes.fromhex('02000000 16000000 0b000000'))
        with self.assertRaises(ValueError):
            pair.verify({'receiver':a['receiver'],'remote':b['remote']})
        with self.assertRaises(ValueError):
            pair.verify(dict(a,remote=a['remote'][:60]))

    def test_ids(self):
        self.assertEqual(pair.node_id('!11223344'),0x11223344)
        for bad in ('ffffffff','00000003','!0000000','zzzzzzzz'):
            with self.assertRaises(ValueError):
                pair.node_id(bad)
        with self.assertRaises(ValueError):
            pair.make_records(88,88)

    def test_local_only(self):
        with self.assertRaises(ValueError):
            pair.create(11,22,pair.ROOT/'forbidden')
        with TemporaryDirectory() as d:
            dest=Path(d)/'pair'
            pair.create(11,22,dest)
            saved={r:(dest/r/'prefs/hydronic.seed').read_bytes() for r in pair.ROLES}
            pair.verify(saved)
            with self.assertRaises(FileExistsError):
                pair.create(11,22,dest)
            self.assertEqual(saved['remote'],(dest/'remote/prefs/hydronic.seed').read_bytes())

    def test_stages(self):
        self.assertEqual(len(prepare.STAGES),11)
        for version in prepare.STAGES:
            with TemporaryDirectory() as d:
                prepare.apply(version, Path(d))
        self.assertEqual(prepare.overlay('0'),{})
        self.assertEqual(len(prepare.overlay('3.3')),17)
        active=prepare.overlay('3.4')
        self.assertEqual(len(active),18)
        self.assertEqual(set(active)-set(prepare.overlay('3.3')),{'src/SerialConsole.cpp'})
        for name, source in active.items():
            self.assertEqual(source.read_bytes(),(prepare.ROOT/'current'/name).read_bytes(),name)


if __name__=='__main__':
    unittest.main(verbosity=2)

