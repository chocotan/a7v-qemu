#!/usr/bin/env python3
"""Pinned original ulogio byte-count and missing-attribute fallback evidence; no guest."""
import io
import json

from elftools.elf.elffile import ELFFile

from build import OUT, ROOT, identity, require, run, write_json

PINS = {
    "runtime/prepared/root/usr/kmod/osal_ulogio.ko": "5f07a77531d938ed71994a706777a6e8cff72a257f6c51f6c2d56e3b32af504c",
    "runtime/research/bootstrap/p1/usr/kmod/osal_ulogio.ko": "49bd60d7fe1669f8a6fd0fbca4ef16528cc4211e2dd25c460e65af0e8282b78c",
    "runtime/prepared/root/usr/kmod/backup.ko": "52a73fbf05710e9598e2dfc92438a54b13f1941e30f2bd1f2cddcc1358a34cb0",
    "runtime/research/bootstrap/p1/etc/ulogio.bin": "fab14ecf349c4a6489ca0d79fec592027454f0061f279046442bfc8308e348b5",
}


def main():
    inputs = {path: identity(ROOT / path) for path in PINS}
    require(all(inputs[path]["sha256"] == digest for path, digest in PINS.items()), "original ulogio input identity mismatch")
    names = list(PINS)
    elves = {name: ELFFile(io.BytesIO((ROOT / name).read_bytes())) for name in names[:3]}
    ulogio = elves[names[0]]
    text = ulogio.get_section_by_name(".text").data()
    symbols = ulogio.get_section_by_name(".symtab")
    refs = {}
    for section in ulogio.iter_sections():
        if section["sh_type"] == "SHT_RELA":
            for relocation in section.iter_relocations():
                name = symbols.get_symbol(relocation["r_info_sym"]).name
                if name in ("Backup_read", "Backup_get_datasize", "ulogio_read_backup", "ulogio_get_logaddr"):
                    refs.setdefault(name, []).append({"section": section.name, "offset": hex(relocation["r_offset"]), "type": relocation["r_info_type"]})
    require(refs["Backup_get_datasize"] == [{"section": ".rela.text", "offset": "0x1058", "type": 283}, {"section": ".rela.text", "offset": "0x180c", "type": 283}], "unexpected size API callers")
    require(refs["Backup_read"] == [{"section": ".rela.text", "offset": "0x1070", "type": 283}, {"section": ".rela.text", "offset": "0x1850", "type": 283}], "unexpected read API callers")
    require(refs["ulogio_read_backup"] == [{"section": ".rela.text", "offset": "0x52a8", "type": 283}], "unexpected helper caller")
    require(refs["ulogio_get_logaddr"] == [{"section": ".rela.text", "offset": "0x968", "type": 283}], "unexpected address caller")
    pins = {0x105C: "1f00156b", 0x1060: "81010054", 0x1074: "1f00136b", 0x10A4: "00008012", 0x1810: "1f100071", 0x1814: "80010054", 0x1830: "600a00f9", 0x1834: "013840b9", 0x1838: "21f00011", 0x1840: "cdffff17", 0x52A0: "02018052", 0x52AC: "c0120035", 0x550C: "df0600f9", 0x5514: "df1200b9"}
    for offset, expected in pins.items():
        require(text[offset:offset + 4].hex() == expected, "original instruction changed: " + hex(offset))
    windows = [
        (names[0], ".text", 0x103C, 0x10C8, "ulogio_read_backup"),
        (names[0], ".text", 0x16FC, 0x18BC, "ulogio_get_logaddr"),
        (names[0], ".text", 0x900, 0xB54, "ulogio_sync_api_handler"),
        (names[0], ".text", 0x51A0, 0x55A0, "read_backup_caller_complete"),
        (names[0], ".text", 0xC08, 0xD30, "ulogio_init"),
        (names[0], ".text", 0x88, 0x744, "native_config_parser_complete"),
        (names[0], ".text", 0x11B8, 0x1270, "ulogio_reg_listener"),
        (names[0], ".init.text", 0, 0x104, "native_init_callback_complete"),
        (names[2], ".text", 0x24F0, 0x2558, "original_Backup_read"),
        (names[2], ".text", 0x195C, 0x1AEC, "original_read_bytes_complete"),
        (names[2], ".text", 0x226C, 0x22C0, "original_Backup_get_datasize"),
    ]
    evidence = []
    for path, section, start, end, label in windows:
        data = elves[path].get_section_by_name(section).data()[start:end]
        if path == names[0]:
            require(elves[names[1]].get_section_by_name(section).data()[start:end] == data, "P1 consumer window differs: " + label)
        run("v2-original-" + label, ["aarch64-linux-gnu-objdump", "-dr", "--section=" + section, "--start-address=" + hex(start), "--stop-address=" + hex(end), str(ROOT / path)])
        import hashlib
        evidence.append({"asset": path, "section": section, "start": hex(start), "end_exclusive": hex(end), "label": label, "length": len(data), "bytes_le": data.hex(), "sha256": hashlib.sha256(data).hexdigest()})
    run("v2-ulogio-readelf", ["readelf", "-hSWrs", str(ROOT / names[0])])
    require(all(identity(ROOT / path) == record for path, record in inputs.items()), "original input changed on readback")
    write_json(OUT / "v2-consumer-evidence.json", {
        "scope": "static original/P1 consumer byte and relocation checks only", "inputs": inputs,
        "backup_imports": sorted(s.name for s in symbols.iter_symbols() if s["st_shndx"] == "SHN_UNDEF" and s.name.startswith("Backup")),
        "references": refs, "instruction_pins": {hex(k): v for k, v in pins.items()}, "complete_functions": evidence,
        "findings": {"read_returns_byte_count": True, "size_mismatch_skips_read": True, "fa0132_unknown_size_uses_native_configured_area": True, "fa006e_size_failure_exits_before_dma": True, "fallback_requires_original_initialized_backing": True},
        "originals_unchanged_on_readback": True, "backup_ready": False, "vm_started": False,
    })
    print(json.dumps({"pinned_inputs": len(inputs), "complete_functions": len(evidence), "instruction_pins": len(pins), "safe_static_failure_paths_with_original_backing_precondition": True, "vm_started": False}, indent=2))


if __name__ == "__main__":
    main()
