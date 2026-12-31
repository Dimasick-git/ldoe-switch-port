"""Build a local 1.55.2 read-ahead cache from the owner's staged APK and trace."""
import hashlib, re, struct, sys
from pathlib import Path
assets, trace, output = map(Path, sys.argv[1:])
names = sorted(set(re.findall(rb'/Android/([0-9a-f]{32})\.bundle', trace.read_bytes())))
buf = bytearray()
for name in names:
    f = assets / (name.decode() + '.bundle')
    if not f.is_file():
        continue
    with f.open('rb') as src:
        block = src.read(131072)
    buf += name + struct.pack('<I', len(block)) + block
output.write_bytes(buf)
print(len(buf), hashlib.sha256(buf).hexdigest())
