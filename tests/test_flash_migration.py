"""Serial migration and restore tests. No physical flash is touched."""
import os
from pathlib import Path
import tempfile
import unittest
from unittest import mock

from flash_fixtures import fake_tool, emulated_stub, payload_file
from board_config import Board
from episode1 import E1_SHA256, digest, E1_SIZE
from flash_layout import V2,V3,USER_DATA,TABLE,WAD_V2,WAD_V3,identify,validate_image,partition_table
from migration import execute, load_backup
from payload import ITEMS


class FlashMigrationTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.files = {a:payload_file('vga',n) for a,n,_ in ITEMS if a != WAD_V3}
        self.files[0x12000] = Board('vga').encode()
        quiet = mock.patch('builtins.print')
        quiet.start()
        self.addCleanup(quiet.stop)

    def perform(self, tool, mode, source=None):
        return execute(tool,'COM7',460800,'en',mode,self.files,self.folder,source)

    def test_exact_tables_reject_modified_entries_and_padding(self):
        for layout in (V2,V3):
            data = partition_table(layout)
            self.assertEqual(identify(data),layout)
            for offset in range(0,len(data),32):
                bad = bytearray(data)
                bad[offset+8] ^= 1
                with self.assertRaises(ValueError): identify(bad)

    def test_boot_and_application_integrity(self):
        for addr,project,version in [(0,None,None),(0x20000,'freslest_doom_s3','6.16'),
                                    (0x100000,'freslest_os_s3','1.6.6')]:
            data = self.files[addr]
            validate_image(data,project,version)
            for pos in (0,12,23,288,len(data)-1):
                bad = bytearray(data)
                bad[pos] ^= 1
                with self.assertRaises(ValueError): validate_image(bad,project,version)

    def test_reject_ordinary_install_on_v2_and_migration_on_v3(self):
        for layout,mode in ((V2,'install'),(V3,'migrate'),(V3,'resume'),(None,'restore')):
            tool = fake_tool(layout)
            with self.assertRaises(ValueError): self.perform(tool,mode)
            tool.cmds.write_flash.assert_not_called()
            tool.detect_chip.return_value.erase_region.assert_not_called()

    def test_unrecognized_or_incomplete_or_protected_board_cannot_be_flashed(self):
        for mode in ('partial','foreign','secure','encrypted','short'):
            tool = fake_tool()
            esp = tool.detect_chip.return_value
            if mode=='partial': esp.memory[-1]=0
            if mode=='foreign': esp.memory[TABLE]=0
            if mode=='secure': esp.get_secure_boot_enabled.return_value=True
            if mode=='encrypted': esp.get_flash_encryption_enabled.return_value=True
            if mode=='short': esp.read_flash.side_effect=lambda pos,n:bytes(n-1)
            with self.assertRaises((ValueError,RuntimeError,IOError)): self.perform(tool,'install')
            self.assertFalse(esp.writes)
            esp._port.close.assert_called_once()

    def test_real_esptool_v3_install_preserves_user_bytes(self):
        tool = emulated_stub(fake_tool(V3))
        esp = tool.detect_chip.return_value
        for start,n in USER_DATA:
            esp.memory[start:start+n] = b'z'*n
        self.perform(tool,'install')
        for start,n in USER_DATA:
            self.assertEqual(esp.memory[start:start+n],b'z'*n)
        self.assertEqual(esp.writes,[0x20000,0x100000,0x12000,0x10000,0])
        esp.hard_reset.assert_called_once()
        tool.detect_chip.assert_called_once()
        esp.run_stub.assert_called_once()

    def test_only_empty_board_receives_empty_filesystem(self):
        tool = fake_tool()
        self.perform(tool,'install')
        esp = tool.detect_chip.return_value
        self.assertIn(0xdb0000, esp.writes)
        self.assertNotIn(WAD_V3, esp.writes)
        self.assertEqual(identify(esp.memory[TABLE:TABLE+4096]),V3)

    def test_bad_backup_and_wrong_board_are_refused(self):
        tool = fake_tool(V2)
        path,_ = self.perform(tool,'backup')
        esp = tool.detect_chip.return_value
        esp.read_mac.return_value = bytes.fromhex('024433221100')
        with self.assertRaises(ValueError): self.perform(tool,'restore',path)
        with path.open('r+b') as f:
            f.seek(3000)
            f.write(b'bad')
        esp.read_mac.return_value = bytes.fromhex('02deadcafe01')
        with self.assertRaises(ValueError): self.perform(tool,'restore',path)
        self.assertFalse(esp.writes)
        esp.erase_region.assert_not_called()

    def test_device_digest_must_match_serial_backup_before_migration(self):
        tool = fake_tool(V2)
        esp = tool.detect_chip.return_value
        esp.flash_md5sum.side_effect = lambda pos,n: '0'*32
        with self.assertRaisesRegex(RuntimeError, 'Board or partition map changed'):
            self.perform(tool,'migrate')
        self.assertFalse(esp.writes)
        esp.erase_region.assert_not_called()

    def test_v2_to_v3_restore_limits_changes_to_user_partitions(self):
        old = fake_tool(V2)
        esp = old.detect_chip.return_value
        for start,n in USER_DATA:
            esp.memory[start:start+n] = b'a'*n
        path,_ = self.perform(old,'backup')
        tool = fake_tool(V3)
        esp = tool.detect_chip.return_value
        before = bytes(esp.memory)
        newer,_ = self.perform(tool,'restore',path)
        self.assertEqual(load_backup(newer,esp.read_mac()),before)
        self.assertEqual(esp.writes,[a for a,n in USER_DATA])
        for start,n in USER_DATA:
            self.assertEqual(esp.memory[start:start+n],b'a'*n)
            esp.memory[start:start+n] = before[start:start+n]
        self.assertEqual(esp.memory,before)

    def test_unreadable_backup_folder_or_bad_wad_preserves_v2(self):
        tool = fake_tool(V2)
        esp = tool.detect_chip.return_value
        with mock.patch('migration.load_backup',side_effect=IOError):
            with self.assertRaises(IOError): self.perform(tool,'migrate')
        with self.assertRaises(ValueError): self.perform(tool,'migrate')
        self.assertFalse(esp.writes)
        esp.erase_region.assert_not_called()

    @unittest.skipUnless(os.getenv('FRESLEST_TEST_V2_WAD'),'Private v2 WAD required')
    def test_owner_migration_and_interrupted_retry(self):
        tool = fake_tool(V2)
        esp = tool.detect_chip.return_value
        old = Path(os.environ['FRESLEST_TEST_V2_WAD']).read_bytes()
        esp.memory[WAD_V2:WAD_V2+len(old)] = old
        for start,n in USER_DATA:
            esp.memory[start:start+n] = b'k'*n
        before = bytes(esp.memory)
        backup,has_wad = self.perform(tool,'migrate')
        self.assertTrue(has_wad)
        self.assertEqual(load_backup(backup,esp.read_mac()),before)
        self.assertEqual(identify(esp.memory[TABLE:TABLE+4096]),V3)
        self.assertEqual(digest(esp.memory[WAD_V3:WAD_V3+E1_SIZE]),E1_SHA256)
        self.assertEqual(esp.writes,[WAD_V3,0x20000,0x100000,0x12000,0x10000,0,TABLE])
        for start,n in USER_DATA: self.assertEqual(esp.memory[start:start+n],b'k'*n)
        retry = fake_tool(V2)
        other = retry.detect_chip.return_value
        other.memory[:] = before
        with mock.patch.object(retry.cmds,'write_flash',side_effect=IOError):
            with self.assertRaises(IOError): self.perform(retry,'migrate')
        self.assertEqual(identify(other.memory[TABLE:TABLE+4096]),V2)
        self.assertTrue(self.perform(retry,'resume',backup)[1])
        self.assertEqual(other.memory,esp.memory)


if __name__ == '__main__':
    unittest.main()
