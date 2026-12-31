"""Build the private Episode 1 flash image from the owner's matching IWAD."""
import argparse
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'installer'))
from episode1 import compact, digest, directory


def build(source, output):
    if source.resolve() == output.resolve():
        raise ValueError('Choose a separate output. The original IWAD must be retained.')
    if source.stat().st_size > 16*1024*1024:
        raise ValueError('Input too large')
    image,removed = compact(source.read_bytes())
    output.parent.mkdir(parents=True,exist_ok=True)
    # Never overwrite an existing WAD, including a symlink to the input.
    with output.open('xb') as f:
        f.write(image)
    print(f'Episode 1 verified. {len(image)} bytes, {len(directory(image))} lumps, '
          f'{len(removed)} entries removed. SHA-256 {digest(image)}')
    return output


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path,nargs='?',default=ROOT/'Doom/DOOM.WAD')
    parser.add_argument('--output',type=Path,default=ROOT/'build/private/episode1.wad')
    args = parser.parse_args()
    try:
        build(args.source,args.output)
    except (OSError,ValueError) as err:
        parser.error(str(err))
