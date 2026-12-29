"""Generate HYD1 enrollment records offline. No serial I/O or network access."""
from pathlib import Path
import argparse
import hashlib
import hmac
import json
import secrets
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
ROLES = ('remote', 'receiver')
OFFSET, LENGTH = 0xc90000, 0x360000


def node_id(text):
    text = text.strip().lower().removeprefix('!').removeprefix('0x')
    if len(text) != 8 or any(x not in '0123456789abcdef' for x in text):
        raise ValueError('Node ID must be eight hex digits, e.g. !11223344')
    value = int(text, 16)
    if not 4 <= value < 0xffffffff:
        raise ValueError('Reserved Node ID')
    return value


def make_records(remote, receiver):
    if remote == receiver or not all(4 <= i < 0xffffffff for i in (remote, receiver)):
        raise ValueError('Two distinct, non-reserved Node IDs are required')
    key = secrets.token_bytes(32)
    while len(set(key)) == 1:
        key = secrets.token_bytes(32)
    out = {}
    for role, local, peer in [(1, remote, receiver), (2, receiver, remote)]:
        head = struct.pack('<4sIII32s', b'HYD1', role, local, peer, key)
        out[ROLES[role-1]] = head + hashlib.sha256(head).digest()
    verify(out)
    return out


def verify(pair):
    records = []
    for i, role in enumerate(ROLES, 1):
        raw = pair[role]
        if len(raw) != 80 or not hmac.compare_digest(raw[48:], hashlib.sha256(raw[:48]).digest()):
            raise ValueError('Invalid HYD1 record')
        magic, tag, local, peer, key = struct.unpack('<4sIII32s', raw[:48])
        if magic != b'HYD1' or tag != i or local == peer or len(set(key)) < 2:
            raise ValueError('Invalid role, key or addresses')
        if not all(4 <= v < 0xffffffff for v in (local, peer)):
            raise ValueError('Reserved Node ID')
        records.append((local, peer, key))
    a, b = records
    if a[0] != b[1] or a[1] != b[0] or not hmac.compare_digest(a[2], b[2]):
        raise ValueError('Mismatched pair')


def build_factory(pair, destination, base_dir, mklittlefs):
    """Combine records with the two exact, unpaired base images from the bench."""
    verify(pair)
    index = json.loads((ROOT/'firmware/base-images.json').read_text('utf-8'))
    tool = Path(mklittlefs).expanduser().resolve(strict=True)
    images = {}
    for role in ROLES:
        name = role + '.factory.bin'
        image = (base_dir/name).read_bytes()
        if hashlib.sha256(image).hexdigest() != index[name]['sha256'] or len(image) >= OFFSET:
            raise ValueError('Unexpected base for '+role)
        if pair[role][16:48] in image or b'/prefs/hydronic.seed' not in image:
            raise ValueError('Unsuitable base image')
        with tempfile.TemporaryDirectory(dir=destination) as tmp:
            root = Path(tmp)
            (root/'data/prefs').mkdir(parents=True)
            (root/'data/prefs/hydronic.seed').write_bytes(pair[role])
            args = [str(tool), '-b', '4096', '-p', '256', '-s', str(LENGTH)]
            subprocess.run(args+['-c','data','fs.bin'], cwd=root, check=True, capture_output=True, timeout=60)
            listing = subprocess.run(args+['-l','fs.bin'], cwd=root, check=True, capture_output=True, timeout=60)
            content = (root/'fs.bin').read_bytes()
            if b'hydronic.seed' not in listing.stdout+listing.stderr or len(content)!=LENGTH or pair[role] not in content:
                raise ValueError('LittleFS check failed')
            images[role] = image.ljust(OFFSET,b'\xff') + content
    for role, data in images.items():
        fname = destination/(role+'.private.factory.bin')
        with fname.open('xb') as output:
            output.write(data)
        if fname.stat().st_size != OFFSET+LENGTH or fname.read_bytes() != data:
            raise OSError('Image check failed')


def create(remote, receiver, dest, base=None, tool=None):
    dest = Path(dest).resolve()
    if dest == ROOT or ROOT in dest.parents or any((d/'.git').exists() for d in dest.parents):
        raise ValueError('Choose a new folder outside all Git working trees')
    if bool(base) != bool(tool):
        raise ValueError('Specify both --base and --mklittlefs, or neither')
    pair = make_records(remote, receiver)
    dest.mkdir(mode=0o700, parents=True, exist_ok=False)
    try:
        (dest/'.gitignore').write_text('*\n', encoding='ascii')
        for role, data in pair.items():
            folder = dest/role/'prefs'
            folder.mkdir(parents=True)
            path = folder/'hydronic.seed'
            with path.open('xb') as stream:
                stream.write(data)
        verify({r:(dest/r/'prefs/hydronic.seed').read_bytes() for r in ROLES})
        if base:
            build_factory(pair, dest, Path(base), tool)
    except Exception as exc:
        raise RuntimeError('Generation incomplete. Do not use this folder. Choose a new destination.') from exc


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--remote', type=node_id, required=True)
    parser.add_argument('--receiver', type=node_id, required=True)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--base', type=Path)
    parser.add_argument('--mklittlefs', type=Path)
    args = parser.parse_args()
    create(args.remote, args.receiver, args.out, args.base, args.mklittlefs)
    print('New records verified. Keep this folder private. No device was modified.')

