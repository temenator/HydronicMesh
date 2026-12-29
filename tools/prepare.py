"""Rebuild a HydronicMesh source tree from an immutable Meshtastic checkout."""
from pathlib import Path
import argparse
import hashlib
import json
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1] / 'firmware'
META = json.loads((ROOT/'upstream.json').read_text('utf8'))
STAGES = json.loads((ROOT/'stages.json').read_text('utf8'))


def overlay(stage):
    """Follow parents instead of applying all directories in lexical order."""
    order = []
    while stage is not None:
        if stage in order:
            raise ValueError('Stage graph contains a cycle')
        order.append(stage)
        stage = STAGES[stage]['parent']
    files = {}
    for label in reversed(order):
        for rel, digest in STAGES[label]['files'].items():
            if Path(rel).is_absolute() or '..' in Path(rel).parts:
                raise ValueError('Invalid overlay path')
            source = ROOT/'stages'/label/rel
            blob = source.read_bytes()
            if hashlib.sha256(blob).hexdigest() != digest:
                raise ValueError('Unexpected source hash for '+rel)
            files[rel] = source
    return files


def apply(stage, dest):
    for name, source in overlay(stage).items():
        target = dest/name
        if dest.resolve() not in target.resolve().parents:
            raise ValueError('Unsafe target')
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)


def git(*args, cwd):
    return subprocess.check_output(['git', *map(str, args)], cwd=cwd, text=True).strip()


def checkout(stage, dest, source=None):
    dest = dest.resolve()
    if dest.exists():
        raise FileExistsError('Specify a new output directory')
    if ROOT.parent == dest or ROOT.parent in dest.parents:
        raise ValueError('Build outside the archive repository')
    dest.parent.mkdir(exist_ok=True, parents=True)
    overlay(stage)
    origin = source.resolve() if source else META['repo']
    git('clone', '-c', 'core.autocrlf=false', '--no-checkout', '--no-local',
        '--single-branch', '--branch', META['tag'], '--depth', '1', origin, dest, cwd=dest.parent)
    git('checkout', '--detach', META['commit'], cwd=dest)
    if git('rev-parse','HEAD',cwd=dest) != META['commit']:
        raise ValueError('Wrong upstream revision')
    git('submodule','update','--init','--recursive',cwd=dest)
    for subdir, commit in META['submodules'].items():
        if git('rev-parse','HEAD',cwd=dest/subdir) != commit:
            raise ValueError('Unexpected revision for '+subdir)
    apply(stage, dest)
    return STAGES[stage]['targets']


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stage', choices=STAGES, required=True)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--source', type=Path, help='Optional local upstream Git repository containing the pinned tag')
    args=parser.parse_args()
    for target in checkout(args.stage, args.out, args.source):
        print(f'pio run -d "{args.out.resolve()}" -e {target}')

