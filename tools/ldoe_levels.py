"""Prepare the optional local level cache alongside ldoe-prefix39.bin."""
from pathlib import Path
import hashlib, struct, sys, re

def build(assets, base, output):
    raw = base.read_bytes()
    if hashlib.sha256(raw).hexdigest() != "dac010212b0e7056680ace4b9bd2813c5ec31caf4b061cb48f582fbf15faaa07":
        raise ValueError("Expected original 1.55.2 startup prefix")
    index = {}
    pos = 0
    while pos < len(raw):
        key, n = struct.unpack_from("<32sI", raw, pos)
        pos += 36
        index[key.decode()] = raw[pos:pos+n]
        pos += n
    for path in sorted(assets.glob("*.bundle")):
        if not re.fullmatch("[0-9a-f]{32}", path.stem):
            continue
        if path.stem not in index and path.stat().st_size <= 65536:
            index[path.stem] = path.read_bytes()
    digest = hashlib.sha256()
    with output.open("wb") as f:
        for name, data in sorted(index.items()):
            block = struct.pack("<32sI", name.encode(), len(data)) + data
            f.write(block)
            digest.update(block)
    print(len(index), output.stat().st_size, digest.hexdigest())

if __name__ == "__main__":
    build(*map(Path, sys.argv[1:]))

