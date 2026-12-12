import importlib.util
from pathlib import Path
import sys
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('build_cpm_app_disks', Path(__file__).resolve().parents[1] / 'Apps/build-cpm-app-disks.py')
builder = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = builder
spec.loader.exec_module(builder)


class DiscoveryTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        for bucket in ('all', 'a', 'b', 'c', 'd'):
            (self.root / f'disk-{bucket}-apps').mkdir()

    def test_composites_and_exclusions(self):
        base = self.root / 'disk-b-apps' / 'demo'
        (base / 'lib').mkdir(parents=True)
        (base / 'app').mkdir()
        (base / 'dccmake.txt').write_text('dcc-projects=lib,app\n')
        (base / 'lib' / 'dccmake.txt').write_text('dcc-output=DEMO\ndcc-output-format=lib\n')
        (base / 'app' / 'dccmake.txt').write_text('dcc-output=TEST\n')
        (base / 'tests').mkdir()
        (base / 'tests' / 'IGNORE.ASM').write_text('')
        jobs = builder.discover(self.root)
        self.assertEqual(len(jobs), 1)
        self.assertEqual([m.output for m in jobs[0].members], ['DEMO.LIB', 'TEST.COM'])
        self.assertEqual(jobs[0].targets, 'B')
        self.assertEqual(builder.discover(self.root, True), [])

    def test_duplicate_destinations_rejected(self):
        (self.root / 'disk-all-apps' / 'FOO.ASM').touch()
        (self.root / 'disk-b-apps' / 'FOO.ASM').touch()
        with self.assertRaisesRegex(ValueError, 'Duplicate application destination: B:FOO.COM'):
            builder.discover(self.root)

    def test_unsafe_build_directory_rejected(self):
        app = self.root / 'disk-a-apps'
        config = app / 'dccmake.txt'
        config.write_text('dcc-output=FOO\ndcc-build-dir=..\n')
        job = builder.output_job(app, 'A', config)
        with self.assertRaisesRegex(ValueError, 'Unsafe build directory'):
            builder.dcc_paths(job, [], self.root)


if __name__ == '__main__':
    unittest.main()
