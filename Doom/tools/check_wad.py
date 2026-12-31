"""Check an Episode 1 image before flashing a 4 MiB v3 WAD partition."""
from pathlib import Path
import sys

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'installer'))
from episode1 import digest, directory, E1_SHA256, E1_SIZE


def check(path):
    source = Path(path)
    if source.stat().st_size != E1_SIZE:
        raise ValueError('Expected the 4 MiB layout Episode 1 image')
    data = source.read_bytes()
    if digest(data) != E1_SHA256:
        raise ValueError('Wrong Episode 1 data. Convert the original with tools/make_flash_wad.py.')
    entries = directory(data)
    print('Episode 1 verified', len(data), 'bytes,', len(entries), 'lumps')
    return len(data),len(entries)


if __name__ == '__main__':
    try:
        check(sys.argv[1])
    except (OSError,ValueError,IndexError) as exc:
        sys.exit(f'WAD error: {exc}')
