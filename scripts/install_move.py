#!/usr/bin/env python3
"""Install a built Esspee archive with readback, on-device tests, and rollback."""
import hashlib
import re
from pathlib import Path, PurePosixPath
import shlex
import subprocess
import sys
import tarfile
import tempfile


BACKUP_ROOT = "/data/UserData/schwung/esspee-backups"
REMOTE_INSTALL = r"""
set -euo pipefail
backup=$1
modules=/data/UserData/schwung/modules/audio_fx
incoming=$backup/incoming
target=$modules/esspee
lock=$modules/.esspee-install-lock
mkdir "$lock"
published=0

finish() {
    status=$?
    if [ "$status" -ne 0 ]; then
        if [ "$published" -eq 1 ]; then
            mv -nT "$target" "$incoming/esspee" || true
        fi
        for id in esspee esspee-dm404; do
            if [ -d "$backup/$id" ] && [ ! -e "$modules/$id" ]; then
                mv -nT "$backup/$id" "$modules/$id" || true
            fi
        done
        printf 'Installation failed. Retained staging and backups at %s\n' "$backup" >&2
    fi
    rmdir "$lock" || true
}
trap finish EXIT
mkdir "$incoming"
cd "$incoming"
tar -xf "$backup/upload.tar"
sha256sum -c archive.sha256
tar -xzf esspee-module.tar.gz
(cd esspee && sha256sum -c ../files.sha256)
chmod 755 esspee/esspee.so esspee/libesspee-daisy.so esspee-move-test
./esspee-move-test "$incoming/esspee/esspee.so"

for id in esspee esspee-dm404; do
    if [ -e "$modules/$id" ]; then
        mv -nT "$modules/$id" "$backup/$id"
        test ! -e "$modules/$id"
    fi
done
mv -nT "$incoming/esspee" "$target"
test ! -e "$incoming/esspee"
published=1
(cd "$target" && sha256sum -c "$incoming/files.sha256")
test ! -e "$modules/esspee-dm404"
printf 'Installed %s\nBackups %s\n' "$target" "$backup"

# The published module has passed readback. Remove only the transfer files.
for file in archive.sha256 files.sha256 esspee-module.tar.gz esspee-move-test; do
    busybox unlink "$file" || true
done
cd "$backup"
busybox unlink upload.tar || true
rmdir "$incoming" || true
"""


def checksums(archive):
    with tarfile.open(archive, "r:gz") as package:
        for member in package.getmembers():
            if member.isfile():
                path = PurePosixPath(member.name).relative_to("esspee")
                digest = hashlib.sha256(package.extractfile(member).read()).hexdigest()
                yield f"{digest}  {path}\n"


def install(archive, smoke, host):
    if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9.:-]*", host):
        raise ValueError("MOVE_HOST must be a hostname or IP address")
    if not smoke.is_file():
        raise FileNotFoundError(f"Missing {smoke}. Run make package first.")
    ssh = ["ssh", "-o", "BatchMode=yes", "-o", "ConnectTimeout=8", f"ableton@{host}"]

    with tempfile.TemporaryDirectory(prefix="esspee-move-") as scratch:
        scratch = Path(scratch)
        (scratch / "files.sha256").write_text("".join(checksums(archive)))
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        (scratch / "archive.sha256").write_text(f"{digest}  {archive.name}\n")
        with tarfile.open(scratch / "upload.tar", "w") as upload:
            for path in (archive, smoke, scratch / "files.sha256", scratch / "archive.sha256"):
                upload.add(path, arcname=path.name)

        backup = subprocess.check_output(
            [*ssh, f"mkdir -p {BACKUP_ROOT} && "
             f"mktemp -d {BACKUP_ROOT}/$(date -u +%Y%m%dT%H%M%SZ).XXXXXX"],
            text=True,
        ).strip()
        if not re.fullmatch(re.escape(BACKUP_ROOT) + r"/\d{8}T\d{6}Z\.[a-zA-Z0-9]+", backup):
            raise ValueError(f"Unexpected staging path: {backup!r}")
        print(f"Move staging and rollback directory: {backup}", flush=True)
        with (scratch / "upload.tar").open("rb") as payload:
            subprocess.run(
                [*ssh, f"cat > {shlex.quote(backup + '/upload.tar')}"],
                stdin=payload,
                check=True,
            )
        subprocess.run(
            [*ssh, f"bash -s -- {shlex.quote(backup)}"],
            input=REMOTE_INSTALL,
            text=True,
            check=True,
        )


if __name__ == "__main__":
    install(Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3])
