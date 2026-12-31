"""Keep the published source labels consistent with the built OS version."""
import ast
import json
import re
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'installer'))
from release_version import OS_VERSION, DOOM_VERSION


class ReleaseLabelTests(unittest.TestCase):
    def test_board_and_installer_match(self):
        source = (ROOT / 'OS/CMakeLists.txt').read_text(encoding='utf-8')
        self.assertIn(f'set(PROJECT_VER "{OS_VERSION}")', source)

    def test_doom_release(self):
        source = (ROOT / 'Doom/CMakeLists.txt').read_text(encoding='utf-8')
        self.assertIn(f'set(PROJECT_VER "{DOOM_VERSION}")', source)
        for name in ('README.md', 'README_TR.md', f'docs/{OS_VERSION.replace(".", "_")}_TR.md'):
            self.assertIn('Doom ' + DOOM_VERSION, (ROOT / name).read_text(encoding='utf-8'))

    def test_current_documentation(self):
        for name in ('README.md', 'README_TR.md', 'docs/FMUI_FRES3PARTY_1_5_TR.md',
                     'docs/INSTALLER_GPIO_TR.md', 'docs/LOCAL_FIRMWARE_TR.md',
                     'docs/MANAGER_COREBOOST_TR.md', f'docs/{OS_VERSION.replace(".", "_")}_TR.md'):
            text = (ROOT / name).read_text(encoding='utf-8')
            with self.subTest(path=name):
                self.assertIn('Freslest OS ' + OS_VERSION, text.splitlines()[0])
                self.assertNotRegex(text, r'Freslest(?: OS)? v?1\.[01]\b')
        for name in ('README.md', 'README_TR.md', 'UPDATE_FORMAT.md'):
            text = (ROOT / name).read_text(encoding='utf-8')
            for target in ('OS', 'DOOM'):
                for model in ('88', '41', 'VGA'):
                    self.assertIn(f'`{target}{model}.ZIP`', text)

    def test_standalone_viewers(self):
        for folder in ('viewer', 'PC-Viewer'):
            source = (ROOT / folder / 'freslest_viewer.py').read_text(encoding='utf-8')
            values = [ast.literal_eval(stmt.value) for stmt in ast.parse(source).body
                      if isinstance(stmt, ast.Assign) and isinstance(stmt.targets[0], ast.Name)
                      and stmt.targets[0].id == 'OS_VERSION']
            self.assertEqual(values, [OS_VERSION])
            self.assertIn('Freslest USB Viewer | OS {OS_VERSION}', source)

    def test_standalone_store_label(self):
        html = (ROOT / 'fres3party/web/index.html').read_text(encoding='utf-8')
        self.assertIn(f'>Freslest OS {OS_VERSION}</span>', html)

    def test_store_examples(self):
        examples = ROOT / 'frestore-server' / 'examples'
        for name in ('merhaba.json', 'starter/welcome.json'):
            with self.subTest(name=name):
                card = json.loads((examples / name).read_text(encoding='utf-8'))
                self.assertRegex(card['lines'][0], r'Freslest OS ' + re.escape(OS_VERSION) + r'(?![.0-9])')
