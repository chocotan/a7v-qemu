#!/usr/bin/env bash
# Offline A7M5-only build; all compiler writes stay in this project's runtime.
set -euo pipefail
here="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
if [[ "${1:-}" == --help || "${1:-}" == -h ]]; then
  echo 'Usage: ./build-qemu.sh [LOCAL_QEMU_11.1.2_ARCHIVE]'
  echo 'Defaults to ../../sources/qemu-11.1.2.tar.xz; no downloads.'
  echo 'Includes an isolated no-kernel qtest board check; dummy CPUs execute no instructions.'
  echo 'Outputs: runtime/qemu/build/qemu-system-aarch64 and runtime/tools/dtc'
  exit 0
fi
[[ $# -le 1 ]] || { echo 'Expected at most one local source archive.' >&2; exit 2; }
archive="${1:-$here/../../sources/qemu-11.1.2.tar.xz}"
for tool in python3 cc c++ make ninja patch pkg-config bwrap flock flex bison cmp; do
  command -v "$tool" >/dev/null || { echo "Missing build dependency: $tool" >&2; exit 2; }
done
pkg-config --exists 'glib-2.0 >= 2.66' zlib || {
  echo 'glib and zlib development files are required.' >&2; exit 2;
}
[[ -f "$archive" ]] || { echo "Missing local QEMU archive: $archive" >&2; exit 2; }
for directory in runtime runtime/qemu runtime/tools; do
  [[ ! -L "$here/$directory" ]] || { echo "Refusing symlink output directory: $directory" >&2; exit 2; }
done
work="$here/runtime/qemu"
mkdir -p "$work" "$here/runtime/tools"
exec 9>>"$work/.build.lock"
flock -n 9 || { echo 'An A7M5 QEMU build already owns runtime/qemu.' >&2; exit 2; }
python3 - "$here" "$archive" <<'PY'
import hashlib, json, shutil, subprocess, sys, tarfile
from pathlib import Path
root, archive = map(Path, sys.argv[1:])
manifest = json.loads((root / 'source/manifest.json').read_text())

def check(path, expected):
    if path.is_symlink() or not path.is_file():
        raise SystemExit('Missing or symlinked source: ' + str(path))
    with path.open('rb') as stream:
        actual = hashlib.file_digest(stream, 'sha256').hexdigest()
    if actual != expected:
        raise SystemExit('Source identity differs: ' + str(path))

check(archive, manifest['archive_sha256'])
patch = root / 'source/qemu-a7m5.patch'
check(patch, manifest['patch_sha256'])
for name, sha in manifest['dtc_files'].items():
    check(root / 'source/dtc' / name, sha)
src = root / 'runtime/qemu/qemu-11.1.2'
if src.is_symlink():
    raise SystemExit('Refusing symlink QEMU source directory')
if not src.exists():
    def safe_filter(member, destination):
        # This unused EDK2 host link targets a host path, so omit it.
        if (member.name == 'qemu-11.1.2/roms/edk2/EmulatorPkg/Unix/Host/X11IncludeHack'
                and member.issym() and member.linkname == '/opt/X11/include'):
            return None
        return tarfile.data_filter(member, destination)
    with tarfile.open(archive) as source:
        source.extractall(src.parent, filter=safe_filter)
    subprocess.run(['patch', '--batch', '--fuzz=0', '-p1', '-d', str(src), '-i', str(patch)], check=True)
for name, record in manifest['patched_files'].items():
    check(src / name, record['after'])
dtc = src / 'subprojects/dtc'
if dtc.is_symlink():
    raise SystemExit('Refusing symlink DTC source directory')
if not dtc.exists():
    shutil.copytree(root / 'source/dtc', dtc)
for name, sha in manifest['dtc_files'].items():
    check(dtc / name, sha)
print('PINNED_ARCHIVE_PATCH_AND_DTC_PASS', flush=True)
PY
mkdir -p "$work/build" "$work/tmp" "$work/cache"
jobs="${A7M5_BUILD_JOBS:-8}"
[[ "$jobs" =~ ^[1-9][0-9]*$ ]] || { echo 'A7M5_BUILD_JOBS must be positive.' >&2; exit 2; }
bwrap --unshare-net --die-with-parent --clearenv --ro-bind / / \
  --bind "$work" "$work" --dev /dev --proc /proc --chdir "$work/build" \
  --setenv PATH /usr/bin:/bin --setenv LC_ALL C --setenv TMPDIR "$work/tmp" \
  --setenv XDG_CACHE_HOME "$work/cache" --setenv PYTHONDONTWRITEBYTECODE 1 \
  --setenv GIT_CEILING_DIRECTORIES "$work" \
  --setenv PIP_NO_INDEX 1 --setenv PIP_NO_CACHE_DIR 1 \
  /bin/bash -c 'set -euo pipefail
    if [[ ! -f build.ninja ]]; then
      "$1/configure" --target-list=aarch64-softmmu --with-devices-aarch64=a7m5 \
        --without-default-devices --without-default-features \
        --enable-tcg --enable-fdt=internal --disable-docs --disable-werror \
        --disable-download --disable-gtk --disable-sdl --disable-opengl \
        --disable-tools --disable-guest-agent --disable-containers
    fi
    ninja -j "$2" qemu-system-aarch64
    make -C "$1/subprojects/dtc" -j "$2" NO_PYTHON=1 NO_YAML=1 EXTRA_CFLAGS=-Wno-error dtc
  ' build "$work/qemu-11.1.2" "$jobs"
if ! cmp -s "$work/qemu-11.1.2/subprojects/dtc/dtc" "$here/runtime/tools/dtc"; then
  install -m 0755 "$work/qemu-11.1.2/subprojects/dtc/dtc" "$here/runtime/tools/dtc.new"
  mv -f "$here/runtime/tools/dtc.new" "$here/runtime/tools/dtc"
fi
python3 -B "$here/source/check-build.py"
python3 -B "$here/source/smoke-board.py"
printf 'QEMU_BINARY=%s\nDTC_BINARY=%s\n' "$work/build/qemu-system-aarch64" "$here/runtime/tools/dtc"
