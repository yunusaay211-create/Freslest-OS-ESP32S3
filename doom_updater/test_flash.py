"""Single-slot updater may only write a matching v3 board."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock
from flash_doom import flash_doom, ADDRESS
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tests'))
from flash_fixtures import fake_tool, payload_file
from flash_layout import V2,V3,TABLE


class FlashScope(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.directory = Path(temp.name)
        self.file = self.directory/'freslest_doom_s3.bin'
        raw = payload_file('vga',self.file.name)
        self.file.write_bytes(raw)
        (self.directory/'manifest.json').write_text(json.dumps({'sha256':hashlib.sha256(raw).hexdigest()}))

    def test_only_doom_is_written_after_read_only_layout_check(self):
        tool = fake_tool(V3)
        esp = tool.detect_chip.return_value
        with mock.patch.dict(sys.modules,{'esptool':tool}):
            flash_doom('COM7',directory=self.directory)
        self.assertEqual(esp.writes,[ADDRESS])
        esp.read_flash.assert_called_once_with(TABLE,4096)
        esp.erase_region.assert_not_called()
        esp.hard_reset.assert_called_once()

    def test_wrong_layout_stops_before_any_write(self):
        for layout in (None,V2):
            tool = fake_tool(layout)
            with mock.patch.dict(sys.modules,{'esptool':tool}), self.assertRaises(ValueError):
                flash_doom('COM7',directory=self.directory)
            self.assertFalse(tool.detect_chip.return_value.writes)

    def test_bad_image_stops_before_connect(self):
        self.file.write_bytes(b'broken')
        tool = fake_tool(V3)
        with mock.patch.dict(sys.modules,{'esptool':tool}), self.assertRaises(ValueError):
            flash_doom('COM7',directory=self.directory)
        tool.detect_chip.assert_not_called()


if __name__=='__main__':
    unittest.main()
