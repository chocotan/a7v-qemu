#!/usr/bin/env python3
"""Prepare the official A7M5 firmware image without mounting or changing it."""
import gzip
import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import stat
import subprocess
import sys
import tarfile
import tempfile

ROOT = Path(__file__).resolve().parent.parent
FIRMWARE = ROOT / 'BODYDATA.DAT'
FIRMWARE_SHA256 = '098290778a84236a0f2be44ac8398fd428d522b5c2c6676f19df23d09ee293d6'
FIRMWARE_VERSION = '2.00'
# Destination name, firmware.tar member, member is gzip compressed.
PARTITIONS = (
    ('nflasha1', '0400_updater/dev/nflasha1', False),
    ('nflasha3', '0700_part_image/dev/nflasha3.gz', True),
    ('nflasha5', '0700_part_image/dev/nflasha5.gz', True),
    ('nflasha7', '0700_part_image/dev/nflasha7.gz', True),
    ('nflasha8', '0700_part_image/dev/nflasha8.gz', True),
    ('nflasha15', '0700_part_image/dev/nflasha15.gz', True),
)
PREPARED = ROOT / 'runtime/prepared'


def digest(path):
    with Path(path).open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def record(path, base):
    return {'path': str(path.relative_to(base)), 'size': path.stat().st_size,
            'sha256': digest(path)}


def decrypt_firmware(source, destination):
    """Decrypt the pinned DAT and stream out only its firmware TAR section."""
    sys.path.insert(0, str(ROOT / 'vendor/fwtool'))
    from fwtool.sony import dat, fdat
    with Path(source).open('rb') as stream:
        crypter, plaintext = fdat.decryptFdat(dat.readDat(stream).firmwareData)
        header = plaintext.read(fdat.FdatHeader.size)
        metadata = fdat.readFdat(io.BytesIO(header))
        if crypter != 'CXD90201_k0' or metadata.version != FIRMWARE_VERSION:
            raise ValueError('unexpected firmware identity: %s %s' % (crypter, metadata.version))
        skip = metadata.firmware.offset - len(header)
        if skip < 0 or metadata.firmware.size <= 0:
            raise ValueError('unexpected firmware section layout')

        def copy(remaining, output):
            while remaining:
                chunk = plaintext.read(min(remaining, 1 << 20))
                if not chunk:
                    raise RuntimeError('decrypted firmware is truncated')
                if output is not None:
                    output.write(chunk)
                remaining -= len(chunk)

        with Path(destination).open('xb') as output:
            copy(skip, None)
            copy(metadata.firmware.size, output)
        # Read past the firmware section so every block checksum and the last-block flag is checked.
        while plaintext.read(1 << 20):
            pass


def extract_partitions(archive, destination):
    destination.mkdir(parents=True)
    wanted = {member: (name, compressed) for name, member, compressed in PARTITIONS}

    def expand(stream, target):
        written = 0
        while chunk := stream.read(1 << 20):
            written += len(chunk)
            if written > 1 << 30:
                raise ValueError('firmware partition exceeds the 1 GiB limit: ' + target.name)
            target.write(chunk)
        return written

    with tarfile.open(archive, 'r:') as source:
        members = {member.name: member for member in source.getmembers()}
        total = 0
        for member, (name, compressed) in wanted.items():
            info = members.get(member)
            if info is None or not info.isfile():
                raise ValueError('missing firmware partition: ' + member)
            output = destination / name
            with source.extractfile(info) as stream, output.open('xb') as target:
                if compressed:
                    with gzip.GzipFile(fileobj=stream) as expanded:
                        total += expand(expanded, target)
                else:
                    total += expand(stream, target)
            if total > 2 << 30:
                raise ValueError('firmware partitions exceed the 2 GiB limit: ' + name)


def extract_ext2(image, destination):
    destination.mkdir(parents=True)
    result = subprocess.run(['debugfs', '-R', 'rdump / ' + str(destination), str(image)],
                            capture_output=True, text=True, timeout=600,
                            env={**os.environ, 'LC_ALL': 'C'})
    errors = [line for line in (result.stdout + result.stderr).splitlines()
              if line and not line.startswith('debugfs ')
              and 'Operation not permitted while changing ownership' not in line]
    if result.returncode or errors:
        raise RuntimeError('debugfs extraction: ' + '\n'.join(errors))


def extract_fat(image, destination):
    sys.path.insert(0, str(ROOT / 'vendor/fwtool'))
    from fwtool.archive.fat import readFat
    seen, total = set(), 0
    for entry in readFat(io.BytesIO(image.read_bytes())):
        name = PurePosixPath(entry.path.lstrip('/'))
        if not name.parts:
            continue
        if name.is_absolute() or '..' in name.parts or str(name) in seen:
            raise ValueError('unsafe or duplicate FAT path: ' + str(name))
        seen.add(str(name))
        target = destination / str(name)
        if stat.S_ISDIR(entry.mode):
            target.mkdir(parents=True, exist_ok=True)
        elif stat.S_ISREG(entry.mode):
            total += entry.size
            if entry.size < 0 or total > 128 << 20:
                raise ValueError('FAT payload exceeds 128 MiB')
            data = entry.contents.read(entry.size)
            if len(data) != entry.size:
                raise ValueError('truncated FAT member: ' + str(name))
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
        else:
            raise ValueError('unsupported FAT member: ' + str(name))


INIT = '''#!/bin/busybox sh
export PATH=/bin:/sbin:/usr/bin:/usr/sbin
export LD_LIBRARY_PATH=/lib/aarch64-linux-gnu:/lib:/usr/lib/aarch64-linux-gnu:/usr/lib
export HOME=/
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev
mkdir -p /dev/pts
mount -t devpts devpts /dev/pts
mount -t tmpfs tmpfs /tmp
mount -t tmpfs tmpfs /run
mount -t tmpfs tmpfs /log
mount -t tmpfs tmpfs /setting
mount -t tmpfs tmpfs /tmp_wbshd
echo 0 > /proc/sys/kernel/randomize_va_space
uname -a
grep -E '^(Uid|Gid):' /proc/1/status
echo A7M5_GUEST_READY
exec /bin/sh </dev/ttyS0 >/dev/ttyS0 2>&1
'''


def build_cpio(root, output):
    names = sorted(str(path.relative_to(root)) for path in root.rglob('*'))
    listing = b'.\0' + b''.join(os.fsencode(name) + b'\0' for name in names)
    listing += b'dev/console\0dev/null\0dev/ttyS0\0'
    with output.open('wb') as stream:
        subprocess.run(['fakeroot', '--', 'sh', '-ec',
                        'mknod dev/console c 5 1; mknod dev/null c 1 3; '
                        'mknod dev/ttyS0 c 4 64; '
                        'cpio --null -o -H newc --owner=0:0 --quiet'],
                       cwd=root, input=listing, stdout=stream, check=True)


def verify_prepared(prepared=PREPARED):
    prepared = Path(prepared)
    manifest = json.loads((prepared / 'manifest.json').read_text())
    if (manifest.get('schema') != 1 or manifest.get('rootfs_recipe') != 3
            or manifest.get('firmware_sha256') != FIRMWARE_SHA256):
        raise ValueError('unsupported prepared manifest identity')
    for asset in manifest['boot_assets']:
        rel = PurePosixPath(asset['path'])
        if rel.is_absolute() or '..' in rel.parts:
            raise ValueError('unsafe manifest path')
        path = prepared / str(rel)
        if path.is_symlink() or not path.is_file() or path.stat().st_size != asset['size'] or digest(path) != asset['sha256']:
            raise ValueError('prepared asset changed: ' + str(path))
    return manifest


def prepare(firmware):
    firmware = Path(firmware).resolve()
    if not firmware.is_file() or digest(firmware) != FIRMWARE_SHA256:
        raise ValueError('firmware SHA256 differs from the official ILCE-7M5 Ver.2.00 package')
    if PREPARED.exists():
        return verify_prepared()
    runtime = PREPARED.parent
    runtime.mkdir(parents=True, exist_ok=True)
    if shutil.disk_usage(runtime).free < 4 << 30:
        raise RuntimeError('preparation requires at least 4 GiB free disk space')
    stage = Path(tempfile.mkdtemp(prefix='prepare-', dir=runtime))
    try:
        parts = stage / 'imports/dev'
        originals = stage / 'originals'
        root = stage / 'root'
        decrypt_firmware(firmware, stage / 'firmware.tar')
        extract_partitions(stage / 'firmware.tar', parts)
        (stage / 'firmware.tar').unlink()
        extract_ext2(parts / 'nflasha7', root)
        extract_ext2(parts / 'nflasha15', originals / 'usr')
        shutil.copytree(originals / 'usr', root / 'usr', dirs_exist_ok=True, symlinks=True)
        extract_fat(parts / 'nflasha1', originals / 'p1')
        extract_fat(parts / 'nflasha3', root / 'system')
        extract_fat(parts / 'nflasha8', root / 'cp')
        shutil.copy2(root / 'system/vmlinux.bin', parts / 'vmlinux.bin')
        if (root / 'root/chassis').read_text().strip() != 'CXD90201':
            raise ValueError('unexpected platform; expected CXD90201')
        for name in ('proc', 'sys', 'dev', 'tmp', 'run', 'log', 'setting', 'tmp_wbshd'):
            (root / name).mkdir(exist_ok=True)
        # Writable runtime trees are separate; this importer does not initialize Backup state.
        (root / 'etc/ld.so.preload').write_text('')
        (root / 'init').write_text(INIT)
        (root / 'init').chmod(0o755)
        build_cpio(root, stage / 'root.cpio')
        manifest = {
            'schema': 1, 'rootfs_recipe': 3, 'firmware_sha256': FIRMWARE_SHA256,
            'model': 'ILCE-7M5 Ver.2.00 (official update package)', 'platform': 'CXD90201',
            'root_version': (root / 'version.txt').read_text().strip(),
            'profile': 'isolated-ram-root-v1',
            'runtime_preconditions': ['initialize /setting runtime backend',
                                      'initialize writable /tmp state', 'initialize Backup data service'],
            'boot_assets': [record(path, stage) for path in (
                stage / 'root.cpio', parts / 'vmlinux.bin',
                originals / 'p1/boot/linux.dtb', originals / 'p1/boot/kemco.txt',
                originals / 'p1/boot/loadaddr.txt')],
            'partitions': [record(path, stage) for path in sorted(parts.glob('nflasha*'))],
        }
        (stage / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
        stage.rename(PREPARED)
        return verify_prepared()
    except BaseException:
        # Keep a failed preparation for diagnosis, but never the decrypted firmware container.
        (stage / 'firmware.tar').unlink(missing_ok=True)
        (stage / 'FAILED').write_text('Preparation failed; original archive was not changed.\n')
        raise
