"""Cold producer profile guards; host checks do not claim AP receive or physical timing."""
import importlib.util
import json
from pathlib import Path

import pytest
from elftools.elf.elffile import ELFFile

ROOT = Path(__file__).resolve().parents[1]


@pytest.fixture
def builder(tmp_path):
    spec = importlib.util.spec_from_file_location('cold_build_under_test', ROOT / 'source/services/cp-capid/build.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    module.OUT = tmp_path
    (tmp_path / 'build-receipt.json').write_text(json.dumps({'status': 'host_and_cross_build_passed', 'module_version': 21}))
    return module


def verify(builder, words, **extra):
    return builder.launch_content(builder.OUT, builder.OUT / 'kernel', [],
        dmm_audio_profile=builder.AUDIO_MODEL, display_profile=builder.DISPLAY_MODEL,
        display_generation=1, mp_profile=builder.MP_MODEL, mp_boot_byte=0,
        cold_profile=builder.COLD_MODEL, cold_boot_words=words, **extra)


@pytest.mark.parametrize('words', [None, [], [2, 1, 2, 0, 1, 0, 0, 0],
    [2, 1, 2, 0, 1, 0, 0, 0, 0, 0], [2, True, 2, 0, 1, 0, 0, 0, 0],
    [2, 1, 2, 0, 1, 0, 0, 0, 1], '2,1,2,0,1,0,0,0,0'])
def test_wrong_record_rejected_before_dependencies(builder, words):
    with pytest.raises(ValueError, match='cold stage0 requires'):
        verify(builder, words)


def test_exact_record_reaches_original_dependency_guard(builder):
    class ReachedDependency(Exception):
        pass
    def dependency():
        raise ReachedDependency
    builder.audio_dependency = dependency
    with pytest.raises(ReachedDependency):
        verify(builder, list(builder.COLD_WORDS))


def test_cold_without_control_instance_rejected(builder):
    with pytest.raises(ValueError, match='bound disconnected-control instance'):
        builder.launch_content(builder.OUT, builder.OUT / 'kernel', [], display_generation=1,
            cold_profile=builder.COLD_MODEL, cold_boot_words=list(builder.COLD_WORDS))


def test_native_cold_array_and_producer_compiled():
    folder = ROOT / 'runtime/research/mp-cp7-impl/cp-capid-build'
    receipt = json.loads((folder / 'build-receipt.json').read_text())
    assert receipt['status'] == 'host_and_cross_build_passed'
    assert receipt['cold_profile_default'] == 'disabled'
    assert receipt['cold_original_AP_consumed'] is False and receipt['cold_reset_completed'] is False
    with (ROOT / receipt['artifact']['path']).open('rb') as stream:
        elf = ELFFile(stream)
        metadata = elf.get_section_by_name('.modinfo').data().split(b'\0')
        assert b'parmtype=cold_profile:charp' in metadata
        assert b'parmtype=cold_boot_words:array of uint' in metadata
        symbols = {s.name: s for s in elf.get_section_by_name('.symtab').iter_symbols()}
        for name in ['cp_cold_create', 'cp_cold_after_cap_enable']:
            assert symbols[name]['st_shndx'] != 'SHN_UNDEF'
        for name in ['param_array_ops', 'param_ops_uint']:
            assert symbols[name]['st_shndx'] == 'SHN_UNDEF'
