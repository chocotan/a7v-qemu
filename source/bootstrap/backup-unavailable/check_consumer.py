#!/usr/bin/env python3
"""Fail-closed prerequisite check for an output-preserving Backup_read provider.

Exit 2 means the pinned original consumer cannot safely use this provider.
This script never builds a module, changes inputs, or starts a guest.
"""
import hashlib
import io
import json
import shutil
import subprocess
from pathlib import Path

from capstone import Cs, CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN
from elftools.elf.elffile import ELFFile

PROJECT = Path(__file__).resolve().parents[3]
OUT = PROJECT / "runtime/research/bootstrap-kmod"
PINNED = {
    "runtime/prepared/root/usr/kmod/dmm.ko": "d89bacb7d38a5ae0b616959b3a0dbf9f3f2fe2b169ce2541c5f7b5b05c25c5a7",
    "runtime/research/bootstrap/p1/usr/kmod/dmm.ko": "0474a5ec0b5d268da37fee9d60e9ed0bf7e531950835545a470e392af42aa73b",
    "runtime/prepared/root/usr/kmod/backup.ko": "52a73fbf05710e9598e2dfc92438a54b13f1941e30f2bd1f2cddcc1358a34cb0",
    "runtime/research/bootstrap/p1/etc/DmmConfig.bin": "2a3159623ea246ec62caeb10f1b0786f3a7b40ee5291390e81bc7876bf6dc798",
    "runtime/research/official-kernel/config": "4a5c380dad4fc005ed696d40246272afa91635015513a62d5d045600947ae28d",
    "runtime/imports/dev/vmlinux.bin": "b907775b223736b15350436cf06abcec33ef2579d57b4ab10493721657e293e3",
    "sources/sony-ilce7m5-ver200/linux-kernel.tar.gz": "a0bfc71e8ec4c2296fe736884ed6b0e8ca12ad0fa544089b5454c7f966584f80",
    "runtime/research/kernel/main-kallsyms.tsv": "314f8f5a88229243c7a6c17a4bdca7e62d44d7585379070ddb9b0f61ff21ab87",
}
CALLBACK_SHA = "8286f6124fe499e01c0530fa1076a99913d4c8b9b81c2606ad718984560c64c2"
VERMAGIC = "5.15.179-scel-rt84 SMP preempt_rt mod_unload aarch64"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sha(raw):
    return hashlib.sha256(raw).hexdigest()


def identity(path):
    with path.open("rb") as stream:
        digest = hashlib.file_digest(stream, "sha256").hexdigest()
    return {"size": path.stat().st_size, "sha256": digest}


def main():
    require(OUT.resolve() == OUT, "output directory must not use symlinks")
    OUT.mkdir(parents=True, exist_ok=True)
    inputs = {}
    for relative, expected in PINNED.items():
        inputs[relative] = identity(PROJECT / relative)
        require(inputs[relative]["sha256"] == expected, f"input changed: {relative}")

    paths = list(PINNED)[:2]
    elves = [ELFFile(io.BytesIO((PROJECT / relative).read_bytes())) for relative in paths]
    require(all(elf["e_machine"] == "EM_AARCH64" and elf["e_type"] == "ET_REL" for elf in elves), "unexpected original module architecture/type")
    section_hashes = {}
    for name in (".text", ".init.text", ".data", ".rodata", ".modinfo"):
        sections = [elf.get_section_by_name(name).data() for elf in elves]
        require(sections[0] == sections[1], f"original/P1 section mismatch: {name}")
        section_hashes[name] = {"size": len(sections[0]), "sha256": sha(sections[0])}
    modinfo = elves[0].get_section_by_name(".modinfo").data().split(b"\0")
    require(b"vermagic=" + VERMAGIC.encode() in modinfo, "unexpected original vermagic")

    elf = elves[0]
    symbols = elf.get_section_by_name(".symtab")
    backup_imports = [s.name for s in symbols.iter_symbols() if s["st_shndx"] == "SHN_UNDEF" and s.name.startswith("Backup")]
    require(backup_imports == ["Backup_read"], "unexpected Backup imports")
    backup_calls = []
    for section in elf.iter_sections():
        if section["sh_type"] != "SHT_RELA":
            continue
        for relocation in section.iter_relocations():
            if symbols.get_symbol(relocation["r_info_sym"]).name == "Backup_read":
                backup_calls.append({"section": section.name, "offset": relocation["r_offset"], "type": relocation["r_info_type"], "addend": relocation["r_addend"]})
    require(backup_calls == [{"section": ".rela.text", "offset": 0x3C, "type": 283, "addend": 0}], "Backup_read call relocation changed")
    callback_pointer = [r for r in elf.get_section_by_name(".rela.data").iter_relocations() if r["r_offset"] == 0xC8]
    require(len(callback_pointer) == 1, "callback pointer missing")
    pointer = callback_pointer[0]
    target = symbols.get_symbol(pointer["r_info_sym"])
    require(elf.get_section(target["st_shndx"]).name == ".text" and pointer["r_addend"] == 8 and pointer["r_info_type"] == 257, "callback pointer changed")

    text = elf.get_section_by_name(".text").data()
    callback = text[8:0x80]
    require(sha(callback) == CALLBACK_SHA, "complete callback bytes changed")
    instructions = list(Cs(CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN).disasm(callback, 8))
    decoded = {i.address: (i.mnemonic, i.op_str) for i in instructions}
    # Exact pinned callback: these are all stores before Backup_read, leaving byte 39 untouched.
    stores = [(i.address, i.mnemonic, i.op_str) for i in instructions if i.address < 0x3C and i.mnemonic.startswith("st")]
    require(stores == [(8, "stp", "x29, x30, [sp, #-0x30]!"), (0x10, "stp", "x19, x20, [sp, #0x10]"), (0x1C, "str", "x1, [sp, #0x28]")], "pre-call stores changed")
    require(decoded[0x30] == ("add", "x1, sp, #0x27"), "output pointer changed")
    require(decoded[0x40] == ("ldrb", "w0, [sp, #0x27]"), "status-overwriting load changed")
    require(decoded[0x44] == ("cmp", "w0, #0xc") and decoded[0x48] == ("b.eq", "#0x74"), "mode branch changed")

    backup = ELFFile(io.BytesIO((PROJECT / "runtime/prepared/root/usr/kmod/backup.ko").read_bytes()))
    definitions = [s for s in backup.get_section_by_name(".symtab").iter_symbols() if s.name == "Backup_read" and s["st_shndx"] != "SHN_UNDEF"]
    require(len(definitions) == 1, "original Backup_read definition changed")
    require(not any(line.split()[-1:] == ["Backup_read"] for line in (PROJECT / "runtime/research/kernel/main-kallsyms.tsv").read_text().splitlines()), "Backup_read unexpectedly in main kallsyms")
    config = (PROJECT / "runtime/research/official-kernel/config").read_text().splitlines()
    config_pins = ["CONFIG_SMP=y", "CONFIG_PREEMPT_RT=y", "CONFIG_MODULES=y", "CONFIG_MODULE_UNLOAD=y", "CONFIG_STRICT_MODULE_RWX=y", "# CONFIG_MODVERSIONS is not set", "# CONFIG_MODULE_SIG is not set"]
    require(all(pin in config for pin in config_pins), "supplied actual-config guards changed")

    commands = []
    for tool, args, output in [
        ("aarch64-linux-gnu-objdump", ["-dr", "--section=.text", "--start-address=0x8", "--stop-address=0x80", paths[0]], "dmm-callback.asm.txt"),
        ("readelf", ["-hSWrs", paths[0]], "dmm-original.readelf.txt"),
        ("readelf", ["-hSWrs", paths[1]], "dmm-p1.readelf.txt"),
    ]:
        executable = shutil.which(tool)
        require(executable is not None, f"missing tool: {tool}")
        command = [executable, *args]
        result = subprocess.run(command, cwd=PROJECT, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True)
        (OUT / output).write_bytes(result.stdout)
        (OUT / (output + ".stderr")).write_bytes(result.stderr)
        commands.append({"argv": command, "cwd": str(PROJECT), "returncode": result.returncode, "stdout": output, "stderr": output + ".stderr"})

    for relative, before in inputs.items():
        require(identity(PROJECT / relative) == before, f"input changed during check: {relative}")
    evidence = {
        "status": "blocked_original_consumer_ignores_error_and_reads_uninitialized_output",
        "scope": "static-only prerequisite check; no module build; no VM",
        "inputs": inputs,
        "checker": {"path": str(Path(__file__).relative_to(PROJECT)), **identity(Path(__file__))},
        "original_p1_equal_sections": section_hashes,
        "original_vermagic": VERMAGIC,
        "backup_imports": backup_imports,
        "backup_calls": backup_calls,
        "callback_pointer": {"section": ".rela.data", "offset": "0xc8", "target_section": ".text", "target_offset": "0x8"},
        "callback": {"section": ".text", "start": "0x8", "end_exclusive": "0x80", "sha256": CALLBACK_SHA, "bytes_le": callback.hex(), "instructions": [{"offset": hex(i.address), "bytes_le": i.bytes.hex(), "mnemonic": i.mnemonic, "operands": i.op_str} for i in instructions]},
        "observed_config_guards": config_pins,
        "commands": commands,
        "checks": {"pinned_inputs": len(inputs), "originals_unchanged_on_readback": True, "single_backup_call_confirmed": True, "original_p1_callback_identical": True, "error_status_checked_before_output_read": False, "output_byte_initialized_before_call": False},
        "build": {"full_source_extracted": False, "modules_prepare_performed": False, "config_changed": False, "provider_built": False, "module_artifact": None, "module_abi_layout_checked": False, "reason": "User-required consumer safety prerequisite failed before build."},
        "backup_ready": False,
        "guest_provider_loaded": False,
        "guest_dmm_consumed": False,
        "vm_started": False,
    }
    (OUT / "consumer-check.json").write_text(json.dumps(evidence, indent=2) + "\n")
    print("BLOCKED: original DMM discards Backup_read status and consumes uninitialized SP+0x27; no module built.")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
