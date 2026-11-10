#!/usr/bin/env python3
"""Build only the isolated UI resource module from pinned official kernel inputs."""
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import tarfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SOURCE = Path(__file__).resolve().parent
OUT = ROOT / "runtime/research/bootstrap-kmod/ui-mode-resource"
KERNEL = OUT / "official-source/linux-kernel"
BUILD = OUT / "kernel-build"
MODULE = OUT / "module"
PINS = {
    "sources/sony-ilce7m5-ver200/linux-kernel.tar.gz": "a0bfc71e8ec4c2296fe736884ed6b0e8ca12ad0fa544089b5454c7f966584f80",
    "runtime/research/official-kernel/config": "4a5c380dad4fc005ed696d40246272afa91635015513a62d5d045600947ae28d",
    "runtime/imports/dev/vmlinux.bin": "b907775b223736b15350436cf06abcec33ef2579d57b4ab10493721657e293e3",
    "runtime/research/kernel/main-kallsyms.tsv": "314f8f5a88229243c7a6c17a4bdca7e62d44d7585379070ddb9b0f61ff21ab87",
}
VERMAGIC = "5.15.179-scel-rt84 SMP preempt_rt mod_unload aarch64"
RESOURCE_VERSION = 2


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def identity(path):
    with path.open("rb") as stream:
        digest = hashlib.file_digest(stream, "sha256").hexdigest()
    return {"size": path.stat().st_size, "sha256": digest}


def write_json(path, value):
    path.write_text(json.dumps(value, indent=2) + "\n")


def run(name, argv):
    logs = OUT / "logs"
    logs.mkdir(exist_ok=True)
    number = len(list(logs.glob("*.json"))) + 1
    base = logs / f"{number:03d}-{name}"
    env = os.environ.copy()
    for key in list(env):
        if key.startswith(("KBUILD_", "KCONFIG_")) or key in ("ARCH", "CROSS_COMPILE", "CC", "CFLAGS", "KCFLAGS", "MAKEFLAGS", "LLVM", "LLVM_IAS"):
            del env[key]
    env.update({"TMPDIR": str(OUT / "tmp"), "LC_ALL": "C"})
    with base.with_suffix(".stdout.txt").open("wb") as stdout, base.with_suffix(".stderr.txt").open("wb") as stderr:
        result = subprocess.run(argv, cwd=ROOT, env=env, stdout=stdout, stderr=stderr)
    write_json(base.with_suffix(".json"), {"argv": argv, "cwd": str(ROOT), "environment": {"TMPDIR": env["TMPDIR"], "LC_ALL": "C", "inherited_build_overrides_removed": True}, "returncode": result.returncode})
    print(f"{name}: rc={result.returncode}; {base.relative_to(ROOT)}", flush=True)
    require(result.returncode == 0, f"command failed: {name}; inspect {base}")


def config_values(path):
    values = {}
    for line in path.read_text().splitlines():
        if line.startswith("CONFIG_"):
            key, value = line.split("=", 1)
            values[key] = value
        elif line.startswith("# CONFIG_") and line.endswith(" is not set"):
            values[line[2:-11]] = "n"
    return values


def kernel_exports():
    raw = (ROOT / "runtime/imports/dev/vmlinux.bin").read_bytes()
    rows = [line.split("\t") for line in (ROOT / "runtime/research/kernel/main-kallsyms.tsv").read_text().splitlines()[1:]]
    symbols = {r[2]: int(r[0], 16) for r in rows}
    require(symbols["__start___kcrctab"] == symbols["__stop___kcrctab"] == symbols["__start___kcrctab_gpl"] == symbols["__stop___kcrctab_gpl"], "unexpected CRC tables")
    exports = {}
    for suffix, kind in (("", "EXPORT_SYMBOL"), ("_gpl", "EXPORT_SYMBOL_GPL")):
        start, end = symbols["__start___ksymtab" + suffix], symbols["__stop___ksymtab" + suffix]
        require((end - start) % 12 == 0, "unexpected kernel_symbol layout")
        for offset in range(start, end, 12):
            value, name_rel, namespace_rel = struct.unpack_from("<iii", raw, offset)
            name_at, namespace_at = offset + 4 + name_rel, offset + 8 + namespace_rel
            require(0 <= name_at < len(raw) and 0 <= namespace_at < len(raw), "export string out of bounds")
            name = raw[name_at:raw.index(b"\0", name_at)].decode("ascii")
            namespace = raw[namespace_at:raw.index(b"\0", namespace_at)].decode("ascii")
            require(name not in exports and symbols.get("__ksymtab_" + name) == offset, "export record/name mismatch")
            require(symbols.get(name) == offset + value, "export target/kallsyms mismatch: " + name)
            require(all(c not in name + namespace for c in "\t\r\n"), "invalid export name")
            exports[name] = {"kind": kind, "namespace": namespace, "record_image_offset": hex(offset), "target_image_offset": hex(offset + value)}
    # MODVERSIONS is off and the original CRC tables are empty; zero is the normal unused symvers CRC.
    (BUILD / "Module.symvers").write_text("".join(f"0x00000000\t{name}\tvmlinux\t{record['kind']}\t{record['namespace']}\n" for name, record in sorted(exports.items())))
    write_json(OUT / "kernel-exports.json", {"origin": "actual pinned main Image PREL32 export tables, checked against pinned kallsyms; no fabricated CRCs", "config_modversions": False, "crc_table_bytes": 0, "exports": exports})


def main():
    require(OUT.resolve() == OUT, "output path must not traverse symlinks")
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "tmp").mkdir(exist_ok=True)
    inputs = {}
    for relative, digest in PINS.items():
        inputs[relative] = identity(ROOT / relative)
        require(inputs[relative]["sha256"] == digest, "input identity mismatch: " + relative)
    archive = ROOT / "sources/sony-ilce7m5-ver200/linux-kernel.tar.gz"
    if not KERNEL.exists():
        KERNEL.parent.mkdir(exist_ok=True)
        run("extract", ["tar", "--extract", "--gzip", "--file", str(archive), "--directory", str(KERNEL.parent), "--no-same-owner"])
    critical = {}
    with tarfile.open(archive, "r:gz") as tar:
        for relative in ("Makefile", "localversion-rt", "init/Kconfig", "include/linux/module.h", "include/linux/of.h", "arch/arm64/include/asm/module.h", "scripts/setlocalversion"):
            original = tar.extractfile("linux-kernel/" + relative).read()
            require((KERNEL / relative).read_bytes() == original, "official source changed: " + relative)
            critical[relative] = identity(KERNEL / relative)
    require(not (KERNEL / ".target_name").exists(), "unrequested SCEL target suffix")
    BUILD.mkdir(exist_ok=True)
    MODULE.mkdir(exist_ok=True)
    require(not (BUILD / ".target_name").exists(), "unrequested build target suffix")
    source_config = ROOT / "runtime/research/official-kernel/config"
    archive_config = KERNEL / ".config"
    if archive_config.exists():
        require(archive_config.read_bytes() == source_config.read_bytes(), "archive config differs from actual config")
        require(not (OUT / "archive.config").exists(), "archive config preservation target already exists")
        archive_config.rename(OUT / "archive.config")
    require((OUT / "archive.config").read_bytes() == source_config.read_bytes(), "preserved archive config changed")
    if not (BUILD / ".config").exists():
        shutil.copyfile(source_config, BUILD / ".config")
    shutil.copyfile(source_config, OUT / "original.config")
    make = ["make", "-C", str(KERNEL), "O=" + str(BUILD), "ARCH=arm64", "CROSS_COMPILE=aarch64-linux-gnu-", "V=1"]
    receipt = {"status": "preparing", "version": RESOURCE_VERSION, "inputs": inputs, "critical_official_source": critical, "source_files": {p.name: identity(p) for p in SOURCE.iterdir() if p.is_file()}, "expected_vermagic": VERMAGIC, "backup_ready": False, "vm_started": False}
    write_json(OUT / "build-receipt.json", receipt)
    run("olddefconfig", [*make, "olddefconfig"])
    before, after = config_values(source_config), config_values(BUILD / ".config")
    differences = {key: {"original": before.get(key), "generated": after.get(key)} for key in sorted(before.keys() | after.keys()) if before.get(key) != after.get(key)}
    write_json(OUT / "config-differences.json", differences)
    metadata = {"CONFIG_CC_VERSION_TEXT", "CONFIG_GCC_VERSION", "CONFIG_AS_VERSION", "CONFIG_LD_VERSION", "CONFIG_PAHOLE_VERSION"}
    capabilities = {
        "CONFIG_ARCH_SUPPORTS_SHADOW_CALL_STACK", "CONFIG_CC_HAVE_SHADOW_CALL_STACK",
        "CONFIG_CC_HAS_ASM_GOTO_OUTPUT", "CONFIG_CC_HAS_ASM_GOTO_TIED_OUTPUT",
        "CONFIG_CC_HAS_AUTO_VAR_INIT_PATTERN", "CONFIG_CC_HAS_AUTO_VAR_INIT_ZERO",
        "CONFIG_CC_HAS_AUTO_VAR_INIT_ZERO_BARE", "CONFIG_CC_HAS_KASAN_SW_TAGS",
        "CONFIG_CC_HAS_ZERO_CALL_USED_REGS", "CONFIG_HAVE_KCSAN_COMPILER",
        "CONFIG_PAHOLE_HAS_SPLIT_BTF", "CONFIG_GCC_PLUGINS",
    }
    for key, change in differences.items():
        require(key in metadata or (change["original"] is None and (change["generated"] == "n" or (key in capabilities and change["generated"] == "y"))), "unreviewed active configuration change: " + key)
    inactive = ("CONFIG_GCC_PLUGIN_RANDSTRUCT", "CONFIG_GCC_PLUGIN_CYC_COMPLEXITY", "CONFIG_GCC_PLUGIN_LATENT_ENTROPY", "CONFIG_GCC_PLUGIN_STACKLEAK", "CONFIG_GCC_PLUGIN_STRUCTLEAK_USER", "CONFIG_GCC_PLUGIN_STRUCTLEAK_BYREF", "CONFIG_GCC_PLUGIN_STRUCTLEAK_BYREF_ALL", "CONFIG_INIT_STACK_ALL_PATTERN", "CONFIG_INIT_STACK_ALL_ZERO", "CONFIG_ZERO_CALL_USED_REGS", "CONFIG_KASAN", "CONFIG_KCSAN", "CONFIG_SHADOW_CALL_STACK", "CONFIG_DEBUG_INFO_BTF", "CONFIG_DEBUG_INFO_BTF_MODULES")
    require(all(after.get(key, "n") == "n" for key in inactive), "unexpected instrumentation or layout-changing feature enabled")
    write_json(OUT / "config-review.json", {"rule": "all original active/configured values unchanged except tool version metadata; new compiler/tool capabilities only; newly visible disabled values are equivalent to absent", "differences": differences, "disabled_feature_guards": {key: after.get(key, "n") for key in inactive}, "actual_config_modified": False, "manual_config_option_edits": False})
    run("modules-prepare", [*make, "-j4", "modules_prepare"])
    require((BUILD / "include/config/kernel.release").read_text().strip() == VERMAGIC.split()[0], "actual kernel release mismatch")
    kernel_exports()
    for name in ("Makefile", "a7m5_ui_resources.c", "ui_mode_policy.h", "a7m5_abi_probe.c"):
        shutil.copyfile(SOURCE / name, MODULE / name)
    run("host-compile", ["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined", "-fno-omit-frame-pointer", str(SOURCE / "test_ui_mode_policy.c"), "-o", str(OUT / "test-ui-mode-policy")])
    run("host-test", [str(OUT / "test-ui-mode-policy")])
    run("module", [*make, "-j4", "M=" + str(MODULE), "modules"])
    run("abi-probe", [*make, "M=" + str(MODULE), "a7m5_abi_probe.o"])
    artifact = MODULE / "a7m5_ui_resources.ko"
    require(artifact.is_file(), "module output missing")
    for relative, before_identity in inputs.items():
        require(identity(ROOT / relative) == before_identity, "original input changed: " + relative)
    receipt.update({"status": "built_pending_abi_verification", "config_differences": differences, "prepared_config": identity(BUILD / ".config"), "generated_utsrelease": (BUILD / "include/generated/utsrelease.h").read_text(), "artifact": {"path": str(artifact.relative_to(ROOT)), **identity(artifact)}, "kernel_symvers": identity(BUILD / "Module.symvers"), "original_inputs_unchanged": True, "provider_guest_loaded": False, "dmm_guest_consumed": False})
    write_json(OUT / "build-receipt.json", receipt)
    print(json.dumps(receipt["artifact"], indent=2))


def incremental():
    history = OUT / "v1-history"
    previous = json.loads((history / "build-receipt.json").read_text())
    current = json.loads((OUT / "build-receipt.json").read_text())
    require(previous["status"] == "verified" and current == previous, "incremental v2 requires the unchanged verified v1 receipt")
    require(previous["artifact"]["sha256"] == "97b21ec34496c9f6e8946d2bf34b22140b5c7c495f17d24f04dd14f94210019e", "unexpected v1 artifact")
    require(identity(MODULE / "a7m5_ui_resources.ko") == identity(history / "module/a7m5_ui_resources.ko"), "v1 artifact changed before preservation")
    for relative, digest in PINS.items():
        require(identity(ROOT / relative)["sha256"] == digest, "original input changed: " + relative)
    for relative, record in previous["critical_official_source"].items():
        require(identity(KERNEL / relative) == record, "official source changed: " + relative)
    saved_manifest = json.loads((history / "original-SHA256SUMS.json").read_text())
    preparation = {}
    for path in [BUILD / ".config", BUILD / "Module.symvers", BUILD / "include/config/kernel.release", BUILD / "include/config/auto.conf", BUILD / "include/generated/autoconf.h", BUILD / "include/generated/utsrelease.h", MODULE / "a7m5_abi_probe.o"]:
        preparation[str(path.relative_to(ROOT))] = identity(path)
        require(preparation[str(path.relative_to(ROOT))] == saved_manifest[str(path.relative_to(ROOT))], "prepared kernel/probe changed: " + str(path))
    require(identity(SOURCE / "a7m5_abi_probe.c") == identity(history / "source/a7m5_abi_probe.c"), "ABI probe source changed")
    require(identity(OUT / "kernel-exports.json") == identity(history / "kernel-exports.json"), "actual kernel export evidence changed")
    consumer = json.loads((OUT / "v2-consumer-evidence.json").read_text())
    require(consumer["findings"]["size_mismatch_skips_read"] and consumer["findings"]["fa0132_unknown_size_uses_native_configured_area"], "original consumer evidence missing")
    receipt = dict(previous)
    for key in ("artifact", "validation", "verification_driver", "verification_scope"):
        receipt.pop(key, None)
    receipt.update({"status": "building", "version": RESOURCE_VERSION, "build_mode": "incremental_existing_prepared_tree", "previous_version_artifact": previous["artifact"], "v1_history_receipt": identity(history / "build-receipt.json"), "source_files": {p.name: identity(p) for p in SOURCE.iterdir() if p.is_file()}, "abi_verified": False, "modules_prepare_repeated": False, "full_source_reextracted": False, "backup_ready": False, "provider_guest_loaded": False, "dmm_guest_consumed": False, "vm_started": False})
    write_json(OUT / "build-receipt.json", receipt)
    try:
        for name in ("Makefile", "a7m5_ui_resources.c", "ui_mode_policy.h"):
            if (MODULE / name).read_bytes() != (SOURCE / name).read_bytes():
                shutil.copyfile(SOURCE / name, MODULE / name)
        run("v2-host-compile", ["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined", "-fno-omit-frame-pointer", str(SOURCE / "test_ui_mode_policy.c"), "-o", str(OUT / "test-ui-mode-policy")])
        run("v2-host-test", [str(OUT / "test-ui-mode-policy")])
        run("v2-module", ["make", "-C", str(KERNEL), "O=" + str(BUILD), "ARCH=arm64", "CROSS_COMPILE=aarch64-linux-gnu-", "V=1", "-j4", "M=" + str(MODULE), "modules"])
        artifact = MODULE / "a7m5_ui_resources.ko"
        require(all(identity(ROOT / relative) == record for relative, record in preparation.items()), "prepared tree/probe changed during incremental module build")
        receipt.update({"status": "built_pending_abi_verification", "artifact": {"path": str(artifact.relative_to(ROOT)), **identity(artifact)}, "prepared_tree_unchanged": True, "prepared_inputs": preparation, "consumer_evidence": identity(OUT / "v2-consumer-evidence.json")})
        write_json(OUT / "build-receipt.json", receipt)
        print(json.dumps(receipt["artifact"], indent=2))
    except Exception as error:
        receipt.update({"status": "rejected_build", "build_error": str(error)})
        write_json(OUT / "build-receipt.json", receipt)
        raise


if __name__ == "__main__":
    if sys.argv[1:] == ["--incremental"]:
        incremental()
    elif not sys.argv[1:]:
        main()
    else:
        raise SystemExit("usage: build.py [--incremental]")
