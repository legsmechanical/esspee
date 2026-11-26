#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
archive="${1:-$root/dist/esspee-module.tar.gz}"
python3 "$root/tests/test_release_metadata.py"
python3 - "$root" "$archive" <<'PY'
import io
from pathlib import Path, PurePosixPath
import sys
import tarfile

root = Path(sys.argv[1])
archive_path = Path(sys.argv[2])
assert archive_path.name == "esspee-module.tar.gz"
with tarfile.open(archive_path, "r:gz") as archive:
    files = {}
    for member in archive.getmembers():
        name = PurePosixPath(member.name)
        assert not name.is_absolute() and ".." not in name.parts and name.parts[0] == "esspee"
        assert member.isdir() or member.isfile(), member.name
        if member.isfile():
            assert member.name not in files, member.name
            files[member.name] = archive.extractfile(member).read()
    expected = {
        "LICENSE", "THIRD_PARTY.md", "AI_DISCLOSURE.md", "module.json", "help.json",
        "esspee.so", "libesspee-daisy.so", "source.tar.gz",
        "LICENSES/SCHWUNG-MIT.txt", "LICENSES/DM-404-MIT.txt",
        "LICENSES/DAISYSP-MIT.txt", "LICENSES/DAISYSP-LGPL-2.1.txt",
    }
    assert set(files) == {f"esspee/{name}" for name in expected}
    for name in ("module.json", "help.json"):
        assert files[f"esspee/{name}"] == (root / "src" / name).read_bytes()
    for name in ("esspee.so", "libesspee-daisy.so"):
        binary = files[f"esspee/{name}"]
        assert binary[:6] == b"\x7fELF\x02\x01" and int.from_bytes(binary[18:20], "little") == 183
    with tarfile.open(fileobj=io.BytesIO(files["esspee/source.tar.gz"]), mode="r:gz") as source:
        for filename in ("src/models/Makefile", "src/models/module.cpp",
                         "src/models/vendor/daisy-lgpl/Dynamics/compressor.cpp"):
            assert source.extractfile(filename).read() == (root / filename).read_bytes()
print("Esspee ARM64 archive, metadata and corresponding source verified")
PY
