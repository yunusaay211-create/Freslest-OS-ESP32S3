"""Run desktop and worker checks against staged images, with no board or port writes."""
from pathlib import Path
import argparse
import sys
import unittest

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / 'installer'))
import installer as app

if __name__ == '__main__':
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('stage', type=Path, help='output directory of tools/stage_release.py')
    stage = args.parse_args().stage.resolve()
    app.FW = stage / 'firmware'
    app.EXTERNAL = True
    app.WAD = stage / 'doom_flash.wad'
    app.AUDIO = stage / 'audio_pack'
    if not (app.FW / 'external-assets-v1').is_file() or app.WAD.exists():
        args.error('Expected a local build without sidecar assets')
    for model in app.DISPLAY_MODELS:
        if len(app.validated_payload(display=model)) != 6:
            raise RuntimeError(f'Incomplete profile {model}')
    suite = unittest.defaultTestLoader.discover(str(root / 'tests'), 'test_installer*.py')
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    sys.exit(not result.wasSuccessful())
