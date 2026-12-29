"""Check the payload of an extracted HydronicMesh snapshot offline."""
from pathlib import Path
import hashlib
import sys

root=Path(__file__).resolve().parents[1]
bad=[]
seen=set()
for line in (root/'SHA256SUMS.txt').read_text(encoding='utf8').splitlines():
    expected,name=line.split('  ',1)
    path=(root/name).resolve()
    if name in seen or root not in path.parents:
        raise SystemExit('Invalid path in manifest')
    seen.add(name)
    if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest()!=expected:
        bad.append(name)
if not seen:
    raise SystemExit('Empty manifest')
if bad:
    print('Missing or different:',*bad,sep='\n')
    sys.exit(1)
print('Verified',len(seen),'files')

