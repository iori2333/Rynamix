"""Generate small directory/archive fixtures for the native VFS test."""
from pathlib import Path
import sys
import zipfile

root = Path(sys.argv[1])
loose = root / "loose"
loose.mkdir(parents=True, exist_ok=True)
payloads = {"unicode/素材.bin": bytes(range(256)), "empty.bin": b"", "shared.txt": b"loose"}
for name, data in payloads.items():
    path = loose / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
(loose / "loose-only.txt").write_text("not in the archive", encoding="utf-8")
with zipfile.ZipFile(root / "resources.rpak", "w", compression=zipfile.ZIP_DEFLATED) as archive:
    for name, data in payloads.items():
        archive.writestr(name, b"packed" if name == "shared.txt" else data)
