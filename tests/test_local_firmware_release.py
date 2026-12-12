"""Release gate tests. Never invoke ESP-IDF or contact GitHub."""
from pathlib import Path
import os
import sys
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import local_firmware_release as release


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.out = Path(tmp.name) / 'release'
        self.files = {p: {'firmware.bin': p.encode(), 'bootloader.bin': b'boot', 'partitions.bin': b'table'}
                      for p in release.PROFILES}

    def test_actions_cannot_build(self):
        with patch.dict(os.environ, GITHUB_ACTIONS='true'), patch('subprocess.run') as run:
            with self.assertRaisesRegex(SystemExit, 'locally'):
                release.build(self.out)
            run.assert_not_called()

    def test_failure_does_not_write_release(self):
        with patch.dict(os.environ, GITHUB_ACTIONS=''), patch.object(Path, 'is_file', return_value=True), \
                patch.object(release, 'reference_table', return_value=b'table'), \
                patch.object(release, 'ROOT', self.out.parent), patch('subprocess.run') as run:
            run.return_value.returncode = 1
            with self.assertRaisesRegex(SystemExit, 'build failed'):
                release.build(self.out)
        self.assertFalse(self.out.exists())

    def test_missing_empty_duplicate_or_different_parts_are_rejected(self):
        for changed in ('missing', 'empty', 'duplicate', 'partitions.bin', 'bootloader.bin'):
            with self.subTest(changed=changed):
                files = {p: f.copy() for p, f in self.files.items()}
                if changed == 'missing':
                    del files['ili9341']
                elif changed == 'empty':
                    files['ili9488']['firmware.bin'] = b''
                elif changed == 'duplicate':
                    files['ili9341']['firmware.bin'] = files['vga']['firmware.bin']
                else:
                    files['vga'][changed] = b'wrong'
                with self.assertRaises(ValueError):
                    release.package(files, self.out)
                self.assertFalse(self.out.exists())

    def test_mismatched_version_target_psram_or_offsets(self):
        project = dict(project_name=release.OS_PROJECT, project_version=release.OS_VERSION, target='esp32s3')
        sdk = dict(IDF_TARGET='esp32s3', SPIRAM=True, SPIRAM_MODE_OCT=True, ESPTOOLPY_FLASHSIZE='16MB')
        flash = dict(extra_esptool_args={'chip': 'esp32s3'},
                     flash_settings=dict(flash_mode='dio', flash_freq='80m', flash_size='16MB'),
                     flash_files={hex(offset): path for offset, path in release.IMAGES.values()})
        release.validate_config(project, sdk, flash)
        for obj, field, invalid in [(project, 'project_version', '0'), (project, 'target', 'esp32'),
                                    (sdk, 'SPIRAM_MODE_OCT', False), (sdk, 'ESPTOOLPY_FLASHSIZE', '4MB'),
                                    (flash, 'flash_files', {'0x10000': 'freslest_os_s3.bin'})]:
            with self.subTest(field=field), patch.dict(obj, {field: invalid}), self.assertRaises(ValueError):
                release.validate_config(project, sdk, flash)

    def test_outputs_stay_identical_and_cannot_be_overwritten(self):
        release.package(self.files, self.out)
        with ZipFile(self.out / release.ARCHIVE) as archive:
            for p, images in self.files.items():
                for name, data in images.items():
                    self.assertEqual(archive.read(p + '/' + name), data)
                self.assertEqual(archive.read(p + '/SHA256SUMS.txt'), release.checksums(images))
                raw = 'firmware.bin' if p == 'vga' else 'firmware-' + p + '.bin'
                self.assertEqual((self.out / raw).read_bytes(), images['firmware.bin'])
        sums = self.out / 'SHA256SUMS.txt'
        self.assertEqual(sums.read_bytes(), release.checksums(
            {p.name: p.read_bytes() for p in self.out.iterdir() if p != sums}))
        with self.assertRaisesRegex(ValueError, 'exists'):
            release.package(self.files, self.out)


if __name__ == '__main__':
    unittest.main()
