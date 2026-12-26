"""Exercise the OS ZIP writer using isolated non-bootable test data."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT/'tools'), str(ROOT/'Doom/tests')]
from make_update_zip import NAMES, OS_PROJECT, OS_VERSION, make_package, profile_for_image
from update_target_fixtures import esp_image, OS_PATH
from payload import firmware_matches_profile

TAGS = {
    'ili9341': (b'FRESLEST_LCD:ILI9341',),
    'ili9488': (b'FRESLEST_LCD:ILI9488',),
    'vga': (b'FRESLEST_LCD:ILI9341', b'FRESLEST_VIDEO:VGA25175_25175000'),
}


class SourcePackages(unittest.TestCase):
    def setUp(self):
        storage = tempfile.TemporaryDirectory()
        self.addCleanup(storage.cleanup)
        self.root = Path(storage.name)
        self.path = self.root/'fixture.dat'

    def fixture(self, profile, version=OS_VERSION, extra=()):
        markers = TAGS[profile] + (b'FRESLEST_UPDATE:OS_AND_DOOM_V3',) + extra
        data = esp_image(OS_PROJECT, version=version, markers=markers)
        self.path.write_bytes(data)
        return data

    def test_profile_matrix_and_manifest(self):
        self.assertEqual(NAMES, dict(ili9341='OS41.ZIP', ili9488='OS88.ZIP', vga='OSVGA.ZIP'))
        for profile, name in NAMES.items():
            data = self.fixture(profile)
            self.assertEqual(profile_for_image(data), profile)
            for candidate in NAMES:
                self.assertEqual(firmware_matches_profile(data, candidate), profile == candidate)
                if candidate != profile:
                    with self.assertRaises(ValueError):
                        make_package(self.root/name, self.path, candidate)
            out = make_package(self.root/name, self.path)
            with zipfile.ZipFile(out) as package:
                self.assertIsNone(package.testzip())
                self.assertEqual(sorted(package.namelist()), sorted(['freslest-update.json', OS_PATH]))
                manifest = json.loads(package.read('freslest-update.json'))
                self.assertEqual(manifest['version'], OS_VERSION)
                self.assertEqual(manifest['format_version'], 2)
                self.assertEqual(manifest['display'], 'preserve')
                model = '9488' if profile == 'ili9488' else '9341'
                self.assertEqual(manifest['board'], 'esp32s3-n16r8-ili'+model+'-buttons')
                self.assertEqual(package.read(OS_PATH), data)
                self.assertEqual(manifest['image'], dict(file=OS_PATH, size=len(data),
                                                         sha256=hashlib.sha256(data).hexdigest()))

    def test_reject_stale_version_and_wrong_name_before_overwriting(self):
        out = self.root/'os41.zip'
        out.write_bytes(b'previous')
        for profile, version in [('ili9341', '1.5.8'), ('vga', OS_VERSION), ('ili9488', OS_VERSION)]:
            self.fixture(profile, version)
            with self.assertRaises(ValueError):
                make_package(out, self.path)
            self.assertEqual(out.read_bytes(), b'previous')

    def test_reject_ambiguous_or_partial_markers(self):
        for extra in (b'FRESLEST_LCD:ILI9488', b'FRESLEST_LCD:ILI93410', b'FRESLEST_VIDEO:VGA252_25200000'):
            data = self.fixture('ili9341', extra=(extra,))
            for profile in NAMES:
                self.assertFalse(firmware_matches_profile(data, profile))
            with self.assertRaises(ValueError):
                make_package(self.root/'test.zip', self.path)

    def test_reject_corruption_and_truncation(self):
        image = self.fixture('vga')
        for invalid in (image[:64], image[:-1], image[:512]+bytes([image[512]^1])+image[513:]):
            self.path.write_bytes(invalid)
            with self.assertRaises(ValueError):
                make_package(self.root/'test.zip', self.path)
        self.assertFalse((self.root/'test.zip').exists())


if __name__ == '__main__':
    unittest.main()
