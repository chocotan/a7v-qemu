#!/usr/bin/env python3
"""Check the built module against real kernel exports and original module layout."""
import io
import json
import struct

from capstone import Cs, CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN
from elftools.elf.elffile import ELFFile

from build import BUILD, MODULE, OUT, ROOT, SOURCE, RESOURCE_VERSION, VERMAGIC, identity, require, run, write_json


def elf(path):
    return ELFFile(io.BytesIO(path.read_bytes()))


def descriptor(value):
    section = value.get_section_by_name(".gnu.linkonce.this_module")
    symbols = value.get_section_by_name(".symtab")
    relocation = value.get_section_by_name(".rela.gnu.linkonce.this_module")
    return {"size": section["sh_size"], "alignment": section["sh_addralign"], "init_exit_relocations": {symbols.get_symbol(r["r_info_sym"]).name: r["r_offset"] for r in relocation.iter_relocations()}}


def main():
    receipt = json.loads((OUT / "build-receipt.json").read_text())
    artifact = MODULE / "a7m5_ui_resources.ko"
    require(identity(artifact) == {key: receipt["artifact"][key] for key in ("size", "sha256")}, "artifact changed after build")
    for name in ("Makefile", "a7m5_ui_resources.c", "ui_mode_policy.h", "a7m5_abi_probe.c"):
        require(identity(SOURCE / name) == receipt["source_files"][name] == identity(MODULE / name), "compiled source changed: " + name)
    built = elf(artifact)
    require(built["e_machine"] == "EM_AARCH64" and built["e_type"] == "ET_REL" and built.elfclass == 64 and built.little_endian, "incorrect artifact format")
    info = dict(entry.decode().split("=", 1) for entry in built.get_section_by_name(".modinfo").data().split(b"\0") if entry)
    require(info["vermagic"] == VERMAGIC and info["name"] == "a7m5_ui_resources", "module identity mismatch")
    require(receipt["version"] == RESOURCE_VERSION and info["version"] == str(RESOURCE_VERSION), "resource module version mismatch")
    require(info["depends"] == "" and info["license"] == "GPL", "unexpected module dependency/license")
    require(info["parmtype"] == "ui_only_no_ssbi:int", "parameter type mismatch")
    require(built.get_section_by_name("__versions") is None, "unexpected symbol CRC versions")
    symbols = built.get_section_by_name(".symtab")
    imports = sorted(s.name for s in symbols.iter_symbols() if s.name and s["st_shndx"] == "SHN_UNDEF")
    require(imports == ["__stack_chk_fail", "of_property_read_string", "of_root", "param_ops_int", "strcmp"], "unexpected undefined symbols")
    export_names = sorted(s.name.removeprefix("__ksymtab_") for s in symbols.iter_symbols() if s.name.startswith("__ksymtab_"))
    require(export_names == ["Backup_get_datasize", "Backup_read"], "unexpected business exports")
    generated_exports = [line.split("\t") for line in (MODULE / "Module.symvers").read_text().splitlines()]
    require(len(generated_exports) == 2 and sorted(entry[1] for entry in generated_exports) == export_names and all(entry[3] == "EXPORT_SYMBOL" for entry in generated_exports), "incorrect generated module exports")
    for section in built.iter_sections():
        require(section["sh_flags"] & 5 != 5, "writable executable section: " + section.name)
    require(built.get_section_by_name(".bss")["sh_size"] == 4, "unexpected persistent state")

    original_path = ROOT / "runtime/prepared/root/usr/kmod/dmm.ko"
    require(identity(original_path)["sha256"] == "d89bacb7d38a5ae0b616959b3a0dbf9f3f2fe2b169ce2541c5f7b5b05c25c5a7", "original module identity mismatch")
    original = elf(original_path)
    actual_descriptor, original_descriptor = descriptor(built), descriptor(original)
    require(actual_descriptor == original_descriptor, "struct module section size/alignment/field relocation mismatch")
    probe = elf(MODULE / "a7m5_abi_probe.o")
    abi = {}
    for symbol in probe.get_section_by_name(".symtab").iter_symbols():
        if symbol.name.startswith("a7m5_") and symbol["st_info"]["type"] == "STT_OBJECT":
            require(symbol["st_size"] == 8, "unexpected ABI constant width")
            abi[symbol.name] = struct.unpack_from("<Q", probe.get_section(symbol["st_shndx"]).data(), symbol["st_value"])[0]
    require(abi["a7m5_sizeof_module"] == actual_descriptor["size"] and abi["a7m5_alignof_module"] == actual_descriptor["alignment"], "native struct module differs from ELF")
    require(abi["a7m5_module_init_offset"] == actual_descriptor["init_exit_relocations"]["init_module"] and abi["a7m5_module_exit_offset"] == actual_descriptor["init_exit_relocations"]["cleanup_module"], "native module field offsets differ")
    module_bytes = built.get_section_by_name(".gnu.linkonce.this_module").data()
    start = abi["a7m5_module_name_offset"]
    require(module_bytes[start:].split(b"\0", 1)[0] == b"a7m5_ui_resources", "module name field mismatch")
    parameters = built.get_section_by_name("__param").data()
    require(len(parameters) == abi["a7m5_sizeof_kernel_param"], "unexpected parameter count/layout")
    require(struct.unpack_from("<H", parameters, abi["a7m5_kernel_param_perm_offset"])[0] == 0o400, "parameter must be read-only after load")
    require(abi["a7m5_task_stack_canary_offset"] == 0x448, "task canary offset differs from actual original/new module instructions")

    main_path = ROOT / "runtime/imports/dev/vmlinux.bin"
    require(identity(main_path) == receipt["inputs"][str(main_path.relative_to(ROOT))], "main kernel changed")
    raw = main_path.read_bytes()
    rows = [line.split("\t") for line in (ROOT / "runtime/research/kernel/main-kallsyms.tsv").read_text().splitlines()[1:]]
    kernel_symbols = {r[2]: int(r[0], 16) for r in rows}
    export_evidence = {}
    export_table = json.loads((OUT / "kernel-exports.json").read_text())["exports"]
    for name in imports:
        offset = kernel_symbols["__ksymtab_" + name]
        value, name_rel, namespace_rel = struct.unpack_from("<iii", raw, offset)
        name_at, namespace_at = offset + 4 + name_rel, offset + 8 + namespace_rel
        require(raw[name_at:raw.index(b"\0", name_at)].decode() == name, "raw export name mismatch")
        require(offset + value == kernel_symbols[name], "raw export target mismatch")
        require(raw[namespace_at:raw.index(b"\0", namespace_at)] == b"", "unhandled import namespace")
        kind = "EXPORT_SYMBOL" if kernel_symbols["__start___ksymtab"] <= offset < kernel_symbols["__stop___ksymtab"] else "EXPORT_SYMBOL_GPL"
        require(kind == export_table[name]["kind"], "export class mismatch")
        export_evidence[name] = {"kind": kind, "record_image_offset": hex(offset), "target_image_offset": hex(offset + value), "namespace": ""}
    relocations = []
    for section in built.iter_sections():
        if section["sh_type"] == "SHT_RELA" and built.get_section(section["sh_info"])["sh_flags"] & 2:
            relocations.extend(r["r_info_type"] for r in section.iter_relocations())
    require(set(relocations) <= {257, 261, 275, 277, 283, 285, 286}, "unexpected runtime AArch64 relocation kind")
    function = symbols.get_symbol_by_name("Backup_read")[0]
    code = built.get_section(function["st_shndx"]).data()[function["st_value"]:function["st_value"] + function["st_size"]]
    instructions = list(Cs(CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN).disasm(code, 0))
    stores = [(i.mnemonic, i.op_str) for i in instructions if i.mnemonic.startswith("st")]
    require(stores == [("strb", "wzr, [x1]")], "Backup_read must have exactly one one-byte-zero store")
    require(not any(i.mnemonic in ("bl", "blr") for i in instructions), "unexpected Backup_read call dependency")
    require(any(i.mnemonic == "mov" and i.op_str == "w0, #1" for i in instructions), "Backup_read success must return one byte")
    size_function = symbols.get_symbol_by_name("Backup_get_datasize")[0]
    size_code = built.get_section(size_function["st_shndx"]).data()[size_function["st_value"]:size_function["st_value"] + size_function["st_size"]]
    size_instructions = list(Cs(CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN).disasm(size_code, 0))
    require(not any(i.mnemonic.startswith("st") or i.mnemonic in ("bl", "blr") for i in size_instructions), "size API must be stateless and call-free")
    history = OUT / "v1-history"
    history_manifest = json.loads((history / "SHA256SUMS.json").read_text())
    require(all(identity(history / relative) == record for relative, record in history_manifest.items()), "v1 history changed")

    previous_manifest = json.loads((OUT.parent / "SHA256SUMS.json").read_text())
    require(all(identity(ROOT / relative) == record for relative, record in previous_manifest.items()), "original unavailable-provider evidence changed")
    for name, argv in (
        ("module-readelf", ["readelf", "-hSWrs", str(artifact)]),
        ("module-objdump", ["aarch64-linux-gnu-objdump", "-dr", str(artifact)]),
        ("module-modinfo", ["modinfo", str(artifact)]),
        ("module-undefined", ["aarch64-linux-gnu-nm", "-u", str(artifact)]),
    ):
        run(name, argv)
    host_logs = sorted((OUT / "logs").glob("*-host-test.json"))
    require(host_logs and json.loads(host_logs[-1].read_text())["returncode"] == 0, "host sanitizer check did not pass")
    host_output = host_logs[-1].with_suffix(".stdout.txt")
    require(host_output.read_text().startswith("PASS: "), "missing actual host check receipt")
    validation = {
        "status": "built_host_and_static_abi_verified_no_guest_execution", "version": RESOURCE_VERSION,
        "artifact": receipt["artifact"], "module_info": info,
        "business_exports": export_names, "undefined_symbols_with_actual_main_export_records": export_evidence,
        "original_module_descriptor": original_descriptor, "built_module_descriptor": actual_descriptor,
        "compiler_derived_abi_constants": abi, "allocated_relocation_types": sorted(set(relocations)),
        "backup_read_machine_bytes": code.hex(),
        "backup_read_machine_instructions": [{"offset": hex(i.address), "mnemonic": i.mnemonic, "operands": i.op_str} for i in instructions],
        "backup_get_datasize_machine_bytes": size_code.hex(),
        "backup_get_datasize_machine_instructions": [{"offset": hex(i.address), "mnemonic": i.mnemonic, "operands": i.op_str} for i in size_instructions],
        "v1_history_unchanged": True,
        "host_asan_ubsan_passed": True, "original_failure_evidence_unchanged": True,
        "backup_ready": False, "provider_guest_loaded": False, "dmm_guest_consumed": False, "vm_started": False,
    }
    write_json(OUT / "validation.json", validation)
    receipt.update({"status": "verified", "verification_scope": "host ASan/UBSan and static AArch64/kernel ABI only; guest not executed", "abi_verified": True, "validation": {"path": str((OUT / "validation.json").relative_to(ROOT)), **identity(OUT / "validation.json")}, "verification_driver": identity(SOURCE / "verify.py")})
    write_json(OUT / "build-receipt.json", receipt)
    print(json.dumps({"status": receipt["status"], "verification_scope": receipt["verification_scope"], "artifact": validation["artifact"], "struct_module_size": actual_descriptor["size"], "business_exports": export_names, "undefined_symbols": imports, "backup_ready": False}, indent=2))


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        receipt_path = OUT / "build-receipt.json"
        if receipt_path.exists():
            failed = json.loads(receipt_path.read_text())
            failed.update({"status": "rejected_abi_verification", "abi_verified": False, "verification_error": str(error)})
            write_json(receipt_path, failed)
        raise
