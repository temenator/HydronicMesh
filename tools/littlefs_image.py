"""Build fresh LittleFS images for a pair. No flash writes. Requires littlefs-python."""
from pathlib import Path
import argparse
import hashlib
import json
from littlefs import LittleFS, UserContext
from new_pair import LENGTH, OFFSET, ROLES, ROOT, verify

# Parameters read from the reference V4.2 Stage0 filesystem.
FORMAT = dict(block_size=4096, block_count=864, read_size=256, prog_size=256,
              cache_size=256, name_max=32, disk_version=0x00020000)


def filesystem(record):
    fs = LittleFS(mount=False, **FORMAT)
    fs.format()
    fs.mount()
    fs.mkdir('/static')
    fs.mkdir('/prefs')
    with fs.open('/prefs/hydronic.seed','wb') as stream:
        stream.write(record)
    fs.unmount()
    blob = bytes(fs.context.buffer)
    if len(blob) != LENGTH:
        raise ValueError('Filesystem size')
    check = LittleFS(context=UserContext(buffer=bytearray(blob)), mount=False, **FORMAT)
    check.mount()
    stats = check.fs_stat()
    if (stats.disk_version, stats.block_size, stats.block_count, stats.name_max)!=(131072,4096,864,32):
        raise ValueError('Unexpected filesystem format')
    with check.open('/prefs/hydronic.seed','rb') as stream:
        if stream.read() != record:
            raise ValueError('HYD1 read-back failed')
    check.unmount()
    return blob


def build(folder, base=None):
    folder = folder.resolve(strict=True)
    if not folder.is_dir() or any((p/'.git').exists() for p in (folder,*folder.parents)):
        raise ValueError('Keep private files outside Git')
    pair = {role:(folder/role/'prefs/hydronic.seed').read_bytes() for role in ROLES}
    verify(pair)
    index = json.loads((ROOT/'firmware/base-images.json').read_text('utf-8'))
    images = {}
    for role in ROLES:
        data = filesystem(pair[role])
        if base:
            name = role+'.factory.bin'
            original = (base/name).read_bytes()
            if hashlib.sha256(original).hexdigest()!=index[name]['sha256'] or len(original)>=OFFSET:
                raise ValueError('Base image does not match the archived reference')
            data = original.ljust(OFFSET,b'\xff')+data
        out = folder/(role+('.private.factory.bin' if base else '.private.littlefs.bin'))
        if out.exists():
            raise FileExistsError('Output already exists')
        images[out] = data
    for out, data in images.items():
        with out.open('xb') as f:
            f.write(data)
        if out.read_bytes() != data:
            raise OSError('Output verification failed')


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--pair', type=Path, required=True)
    cli.add_argument('--base', type=Path, help='Optional directory of both exact unpaired reference .factory.bin files')
    args=cli.parse_args()
    build(args.pair,args.base)
    print('Verified both private images. No hardware accessed.')

