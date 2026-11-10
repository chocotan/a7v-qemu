"""English UI data profile: pure C state plus saved JSON resources; no VM/binary analysis."""
import ctypes as C
from pathlib import Path
import shutil

import pytest

from test_ui_setup import api, Provider, State, IDS, request
from test_ui_setup_native import load_builder

ROOT=Path(__file__).resolve().parents[1]
PROFILE=b'ui-locale-english-v1'
LOCALE_IDS=(*range(0x010d008f,0x010d00b2),0x010d0189,0x02cf03ff,0x010d00bf)
RAW=bytes([1]+[2]*35+[0,1])


@pytest.mark.parametrize('index,id',list(enumerate(LOCALE_IDS)))
def test_locale_exact_read_size_immutable_config_and_current_write(api,index,id):
    p=Provider(api)
    before=bytes(p.state)
    assert api.a7m5_ui_setup_size(id)==-2
    assert api.a7m5_ui_setup_object_size(C.byref(p.state),7,id)==-2
    assert p.read(id)==(-2,b'X')
    assert bytes(p.state)==before
    assert api.a7m5_ui_setup_locale_init(C.byref(p.state),PROFILE,7,1)==0
    assert bytes(p.state.locale)==RAW
    assert api.a7m5_ui_setup_object_size(C.byref(p.state),7,id)==1
    assert p.read(id)==(1,RAW[index:index+1])
    before=bytes(p.state)
    rc=api.a7m5_ui_setup_write(C.byref(p.state),7,id,RAW[index:index+1],1)
    if id==0x02cf03ff:
        assert rc==1 and p.state.revision==1
        assert p.read(id)==(1,b'\0')
    else:
        assert rc==-2 and bytes(p.state)==before
    for count in (0,2,38):
        before=bytes(p.state)
        assert p.read(id,count)==(-1,b'X'*max(1,count))
        assert api.a7m5_ui_setup_write(C.byref(p.state),7,id,bytes(38),count)==-1
        assert bytes(p.state)==before


@pytest.mark.parametrize('summer',[0,3,255,256,0xffffffff])
def test_summer_requires_explicit_one_or_two_atomically(api,summer):
    p=Provider(api);before=bytes(p.state)
    assert api.a7m5_ui_setup_locale_init(C.byref(p.state),PROFILE,7,summer)==-1
    assert bytes(p.state)==before


def test_summer_two_and_disabled_choice_are_generation_fixed(api):
    p=Provider(api)
    assert api.a7m5_ui_setup_locale_init(C.byref(p.state),PROFILE,7,2)==0
    assert p.read(0x010d00bf)==(1,b'\2')
    before=bytes(p.state)
    assert api.a7m5_ui_setup_locale_init(C.byref(p.state),PROFILE,7,2)==0
    assert api.a7m5_ui_setup_locale_init(C.byref(p.state),PROFILE,7,1)==-5
    assert bytes(p.state)==before
    p=Provider(api)
    assert api.a7m5_ui_setup_locale_init(C.byref(p.state),b'disabled',7,999)==0
    before=bytes(p.state)
    assert api.a7m5_ui_setup_locale_init(C.byref(p.state),PROFILE,7,1)==-5
    for id in LOCALE_IDS:
        assert api.a7m5_ui_setup_object_size(C.byref(p.state),7,id)==-2
        assert p.read(id)==(-2,b'X')
        assert api.a7m5_ui_setup_write(C.byref(p.state),7,id,b'\0',1)==-2
    assert bytes(p.state)==before


def test_unknown_profiles_ids_generations_aliases_and_current_enums_preserve_state(api):
    p=Provider(api);before=bytes(p.state)
    for profile in (None,b'',b'virtual-ui-english-v1',b'ui-locale-english-v2'):
        assert api.a7m5_ui_setup_locale_init(C.byref(p.state),profile,7,1)==-1
        assert bytes(p.state)==before
    assert api.a7m5_ui_setup_locale_init(C.byref(p.state),PROFILE,8,1)==-5
    assert bytes(p.state)==before
    assert api.a7m5_ui_setup_locale_init(C.byref(p.state),PROFILE,7,1)==0
    before=bytes(p.state)
    for id in (0x010d008e,0x010d00b2,0x010d0188,0x010d018a,0x010d00be,0x010d00c0,
               0x82cf03ff,0x02cf0004,0x02cf0005,0x02cf000e):
        assert p.read(id)==(-2,b'X')
        assert api.a7m5_ui_setup_object_size(C.byref(p.state),7,id)==-2
        assert api.a7m5_ui_setup_write(C.byref(p.state),7,id,b'\0',1)==-2
    for id in LOCALE_IDS:
        output=C.c_ubyte(0xa5)
        assert api.a7m5_ui_setup_read(C.byref(p.state),8,id,C.byref(output),1)==-5
        assert output.value==0xa5
        assert api.a7m5_ui_setup_write(C.byref(p.state),8,id,b'\0',1)==-5
        assert api.a7m5_ui_setup_object_size(C.byref(p.state),8,id)==-5
    for offset in range(C.sizeof(State)):
        alias=C.byref(p.state,offset)
        assert api.a7m5_ui_setup_read(C.byref(p.state),7,0x02cf03ff,alias,1)==-1
        assert api.a7m5_ui_setup_write(C.byref(p.state),7,0x02cf03ff,alias,1)==-1
        assert bytes(p.state)==before
    for value in range(1,256):
        assert api.a7m5_ui_setup_write(C.byref(p.state),7,0x02cf03ff,bytes([value]),1)==-1
        assert bytes(p.state)==before


def test_locale_coexists_with_existing_guide_transactions_and_date(api):
    p=Provider(api)
    assert api.a7m5_ui_setup_locale_init(C.byref(p.state),PROFILE,7,1)==0
    for id in IDS:
        assert api.a7m5_ui_setup_write(C.byref(p.state),7,id,b'\1',1)==1
        assert p.read(id)==(1,b'\1')
    assert p.send(request(0,p.date,p.zone))==0
    p.now+=1_234_000_000
    assert p.send(request())==0
    assert bytes(p.state.locale)==RAW and p.state.revision==4


@pytest.fixture(scope='module')
def resource_copy(tmp_path_factory):
    builder=load_builder()
    assets=builder.locale_assets()
    root=tmp_path_factory.mktemp('locale-resources')
    for relative in assets:
        target=root/relative;target.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(ROOT/relative,target)
    return root,assets


@pytest.mark.parametrize('index',range(11))
@pytest.mark.parametrize('fault',['missing','size','hash'])
def test_each_english_resource_guard_rejects_bad_actual_resource(resource_copy,index,fault):
    root,assets=resource_copy
    builder=load_builder();path=root/list(assets)[index];data=path.read_bytes()
    try:
        if fault=='missing':path.unlink()
        elif fault=='size':path.write_bytes(data[:-1])
        else:path.write_bytes(bytes([data[0]^1])+data[1:])
        with pytest.raises(ValueError,match='locale resource'):
            builder.locale_assets(root)
    finally:path.write_bytes(data)


def test_saved_json_and_generated_header_contain_metadata_only(tmp_path):
    builder=load_builder();fixed=builder.original_contract(tmp_path);assets=builder.locale_assets()
    path=tmp_path/'assets_generated.h';builder.write_assets_header(path,fixed,assets)
    text=path.read_text()
    assert len(assets)==11 and 'setup_locale_assets[]' in text
    for row in assets.values():
        assert row['guest_path'] in text
        assert ','.join('0x'+row['sha256'][i:i+2] for i in range(0,64,2)) in text
    assert path.stat().st_size<8192
    contract=tmp_path/'bad-contract.json';contract.write_text('{}\n');builder.LOCALE_CONTRACT=contract
    with pytest.raises(ValueError,match='saved locale contract identity'):builder.locale_assets()
