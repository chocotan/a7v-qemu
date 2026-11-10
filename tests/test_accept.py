"""Host fixtures for acceptance sequencing; never count as original AP execution."""
import hashlib
import json
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
from a7m5_accept import (VirtualKeys, capture_original_lcd, load_resource_group,
                         preserve_failure_ram, submit_original_app, _preserve_failure_region)
from a7m5_vm import LCD_RANGE
from source.display.read_lcd import HEADER, read_lcd


class FakeGuest:
    def __init__(self):
        self.log = b''
        self.commands = []
        self.raw = b''
        self.qmp_calls = []

    def run(self, command, timeout):
        self.commands.append(command)
        if command.startswith('cat '):
            return self.log, 0
        if 'a7m5-virtual-key daemon ' in command:
            assert '0x123456789abcdef0' in command
            self.log = (b'M5_VKEY_STATE seq=0 rc=0 lease=0x123456789abcdef0 qid=0x807a0060 '
                        b'active=1 reader=1 pending=0 uncertain=0 retained=0 serial=0 generation=0\n'
                        b'M5_VKEY_READY owner=single-long-lived-process\n')
            return b'', 0
        if command.startswith("echo '") and "' > " in command:
            text = command.split("'", 2)[1]
            if text == 'quit':
                self.log += b'M5_VKEY_DONE rc=0 interrupted=0 held=0x0 failed=0\n'
            else:
                sequence = sum(line.startswith(b'M5_VKEY_COMMAND ') for line in self.log.splitlines())+1
                self.log += ('M5_VKEY_COMMAND seq=%u action=1 key=MENU rc=0 held=0x0\n' % sequence).encode()
            return b'', 0
        raise AssertionError(command)

    def qmp(self, command, arguments=None):
        self.qmp_calls.append(command)
        if command == 'pmemsave':
            Path(arguments['filename']).write_bytes(self.raw)


def test_original_frame_terminal_renderer_failure_is_immediate(tmp_path,monkeypatch):
    import pytest
    import a7m5_ui_accept as accept
    from types import SimpleNamespace
    def forbidden(*args,**kwargs):raise AssertionError('terminal renderer must not wait or capture')
    monkeypatch.setattr(accept.time,'sleep',forbidden)
    monkeypatch.setattr(accept,'capture_original_lcd',forbidden)
    for marker in (b'A7M5_MP_SCANOUT_STOP ',b'A7M5_UI_QUEUE_STOP ',b'A7M5_DISPLAY_REJECT '):
        console=SimpleNamespace(read_bytes=lambda:b'A7M5_DISPLAY_COMPLETED epoch=1\n'+marker+b'failure\n')
        guest=SimpleNamespace(console=console,proc=SimpleNamespace(poll=lambda:None))
        with pytest.raises(accept.OriginalFrameFailure,match='permanently refused/stopped'):
            accept.wait_original_frame(guest,tmp_path,'failed-native')
    assert not list(tmp_path.iterdir())


def test_return_frame_waits_for_actual_home_pixels(tmp_path,monkeypatch):
    import a7m5_ui_accept as accept
    from types import SimpleNamespace
    frames=iter([{'epoch':20,'nonzero_bytes':100,'sha256':'old-menu'},
                 {'epoch':21,'nonzero_bytes':100,'sha256':'menu-transition'},
                 {'epoch':22,'nonzero_bytes':100,'sha256':'home'}])
    calls=[]
    def console():
        calls.append('read')
        return b'A7M5_DISPLAY_COMPLETED\n'*len(calls)
    guest=SimpleNamespace(console=SimpleNamespace(read_bytes=console),proc=SimpleNamespace(poll=lambda:None))
    monkeypatch.setattr(accept,'capture_original_lcd',lambda *args:next(frames))
    monkeypatch.setattr(accept.time,'sleep',lambda seconds:None)
    frame=accept.wait_original_frame(guest,tmp_path,'returned-ui',19,expected_sha256='home')
    assert frame['epoch']==22 and frame['sha256']=='home' and len(calls)==3


def test_key_numeric_zero_and_interrupted_serial_records(tmp_path,monkeypatch):
    import a7m5_accept
    class NativeZeroGuest(FakeGuest):
        def run(self,command,timeout):
            output,rc=super().run(command,timeout)
            self.log=self.log.replace(b'held=0x0',b'held=0')
            return output.replace(b'held=0x0',b'held=0'),rc
    guest=NativeZeroGuest()
    keys=VirtualKeys(guest,tmp_path,0x123456789abcdef0)
    keys.start(); keys.command('tap MENU'); keys.close()
    assert b'held=0 failed=0' in (tmp_path/'virtual-key-close.txt').read_bytes()
    complete=b'M5_VKEY_COMMAND seq=1 action=1 key=MENU rc=0 held=0\n'
    fragments=iter([b'M5_VKEY_COMMAND seq=1 action=1 key=MENU rc=0 held=0[ 3.000] kernel\n',complete])
    reads=[]
    def log():
        value=next(fragments); reads.append(value); return value
    monkeypatch.setattr(keys,'_log',log)
    monkeypatch.setattr(a7m5_accept.time,'sleep',lambda seconds:None)
    assert keys._wait(b'M5_VKEY_COMMAND seq=1 ')==complete and len(reads)==2
    assert not keys._lines(b'M5_VKEY_DONE rc=0 interrupted=0 held=0 failed=0noise\n',b'M5_VKEY_DONE ')


def test_key_activation_terminal_refusal_stops_immediately(tmp_path):
    import pytest
    guest=FakeGuest()
    guest.log=b'virtual-input activate: Device or resource busy\nM5_VKEY_READY_REFUSED rc=-16 stage=activate\n'
    keys=VirtualKeys(guest,tmp_path,1)
    with pytest.raises(RuntimeError,match='activation/readback refused'):
        keys._wait(b'M5_VKEY_READY ',15)
    assert len(guest.commands)==1 and guest.commands[0].startswith('cat ')
    assert (tmp_path/'virtual-key-refused.txt').read_bytes()==guest.log


def test_app_submission_timeout_retains_attempt_for_preservation():
    import pytest
    class Launch:
        def run(self, command, timeout):
            assert command == 'original app &' and timeout == 10
            raise TimeoutError('serial acknowledgement lost after guest execution')
    state={'app_command_submitted':False}
    with pytest.raises(TimeoutError):
        submit_original_app(Launch(),state,'original app &')
    assert state['app_command_attempted'] is True
    assert state['app_command_submitted'] is False
    assert state['app_submission_acknowledged'] is False
    assert state['app_submission_rc'] is None


def test_app_submission_ack_is_distinct_from_original_execution():
    class Launch:
        def run(self, command, timeout):
            return b'original shell acknowledgement',0
    state={}
    assert submit_original_app(Launch(),state,'original app &') == (b'original shell acknowledgement',0)
    assert state=={'app_command_attempted':True,'app_command_submitted':True,
                   'app_submission_acknowledged':True,'app_submission_rc':0}


def test_app_submission_nonzero_shell_ack_stops_before_lcd_wait():
    import pytest
    for rc in (1,126,127):
        class Launch:
            def run(self,command,timeout):
                return b'original shell rejected startup',rc
        state={}
        with pytest.raises(RuntimeError,match='rc=%d'%rc):
            submit_original_app(Launch(),state,'original app &')
        assert state=={'app_command_attempted':True,'app_command_submitted':True,
                       'app_submission_acknowledged':True,'app_submission_rc':rc}


def test_app_submission_refuses_unsafe_line_before_sending():
    import pytest
    class Launch:
        def run(self,command,timeout):
            raise AssertionError('rejected script must not reach guest')
    for command,error in [('x'*513,ValueError),('echo \u4e2d',UnicodeEncodeError)]:
        state={}
        with pytest.raises(error):submit_original_app(Launch(),state,command)
        assert state=={}


def test_app_submission_allows_long_script_as_short_lines():
    class Launch:
        def run(self,command,timeout):
            assert len(command)>1024 and max(map(len,command.splitlines()))==400
            return b'complete multiline acknowledgement',0
    state={}
    assert submit_original_app(Launch(),state,'\n'.join(['x'*400]*4))[1]==0
    assert state['app_submission_rc']==0


def test_original_app_script_retains_complete_environment_and_background_exec():
    import shlex
    import subprocess
    from a7m5_ui_accept import original_app_command
    for generation in (1,(1<<64)-1):
        script=original_app_command(generation)
        assert max(len(line) for line in script.encode('ascii').splitlines())<=512
        subprocess.run(['/bin/sh','-n'],input=script,text=True,capture_output=True,check=True)
        lines=script.splitlines()
        environment={}
        for line in lines:
            if line.startswith('export '):
                assignment,=shlex.split(line[7:])
                key,value=assignment.split('=',1)
                assert key not in environment
                environment[key]=value
        assert environment['A7M5_UI_SETUP_GENERATION']==str(generation)
        assert environment['A7M5_UI_SETUP_MEDIA']=='ui-media-simulated-v1'
        assert environment['A7M5_UI_SETUP_LOCALE']=='ui-locale-english-v1'
        assert environment['A7M5_UI_INPUT_CONFIG']=='virtual-six-tact-resident-v1'
        assert environment['A7M5_UI_CACHE_RAM']=='virtual-ui-cache16-v1'
        required={'A7M5_UI_TRACE_BACKUP','A7M5_UI_TRACE_MP','A7M5_UI_TRACE_VERSION',
                  'A7M5_UI_VIRTUAL_INPUT','A7M5_UI_TRACE_INPUT_CONFIG','A7M5_UI_TRACE_DMM',
                  'A7M5_UI_INSTANCE_IDENTITY','A7M5_UI_TRACE_MEDIA','A7M5_UI_MPR_RAM',
                  'A7M5_UI_TRACE_BOOT_MODEL','A7M5_UI_TRACE_BOOT','A7M5_UI_MONITOR_RAM',
                  'A7M5_UI_TRACE_LOADER','A7M5_UI_BOARD_RAM','A7M5_UI_BT_LOG_GUARD',
                  'A7M5_UI_MP_RESOURCES','A7M5_UI_DISPLAY','A7M5_UI_INSTALL','A7M5_UI_TRACE_ABORT',
                  'A7M5_UI_NEW_SHIM'}
        assert all(environment[key]=='1' for key in required)
        assert environment['MALLOC_OPTIONS']=='gfffffffff' and environment['LT_ABORTREASON']=='0'
        assert lines[0]=='cd /tmp/a7m5-ui || exit 1'
        assert lines[-2].endswith('libm5-dlopen-trace.so > /etc/ld.so.preload')
        assert shlex.split(lines[-2])==['echo','/tmp/a7m5-ui/libmonitor.so','/tmp/a7m5-ui/libm5-key-observe.so',
                                       '/tmp/a7m5-ui/libm5-bt-log-guard.so','/tmp/a7m5-ui/libm5-boot-observe.so',
                                       '/tmp/a7m5-ui/libm5-abort-trace.so','/tmp/a7m5-ui/libm5-new-shim.so','/tmp/a7m5-ui/libm5-dlopen-trace.so',
                                       '>','/etc/ld.so.preload']
        assert shlex.split(lines[-1])==['/bin/busybox','taskset','1','/usr/bin/bootin.elf',
                                       'target=qemu ','dmode=3','>','/dev/console',
                                       '2>&1','&']


def test_original_app_empty_media_profile_is_exact(monkeypatch):
    import pytest
    from a7m5_ui_accept import original_app_command,media_profile
    monkeypatch.setenv('A7M5_ACCEPT_MEDIA','ui-media-empty-slots-v1')
    assert media_profile()=='ui-media-empty-slots-v1'
    assert 'export A7M5_UI_SETUP_MEDIA=ui-media-empty-slots-v1\n' in original_app_command(1)
    for wrong in ('','1','ui-media-empty-slots-v2','ui-media-empty-slots-v1;exit'):
        monkeypatch.setenv('A7M5_ACCEPT_MEDIA',wrong)
        with pytest.raises(ValueError):original_app_command(1)


def test_original_app_software_GPE_queue_is_explicit(monkeypatch):
    import pytest
    from a7m5_ui_accept import original_app_command
    monkeypatch.delenv('A7M5_ACCEPT_SOFTWARE_GPE',raising=False)
    assert 'A7M5_UI_SOFTWARE_GPE' not in original_app_command(1)
    monkeypatch.setenv('A7M5_ACCEPT_SOFTWARE_GPE','software-owned-queue-v1')
    assert 'export A7M5_UI_SOFTWARE_GPE=software-owned-queue-v1\n' in original_app_command(1)
    monkeypatch.setenv('A7M5_ACCEPT_SOFTWARE_GPE','software-owned-queue-panel640-v2')
    assert 'export A7M5_UI_SOFTWARE_GPE=software-owned-queue-panel640-v2\n' in original_app_command(1)
    monkeypatch.setenv('A7M5_ACCEPT_SOFTWARE_GPE','software-dual-gpe-panel640-v3')
    assert 'export A7M5_UI_SOFTWARE_GPE=software-dual-gpe-panel640-v3\n' in original_app_command(1)
    from a7m5_ui_accept import DISPLAY_INFO_PARAMETERS
    with monkeypatch.context() as changed:
        changed.setitem(DISPLAY_INFO_PARAMETERS,'panel_width',800)
        with pytest.raises(ValueError,match='owned VDF source differ'):
            original_app_command(1)
    for invalid in ('','1','ready','software-owned-queue-v1; injected'):
        monkeypatch.setenv('A7M5_ACCEPT_SOFTWARE_GPE',invalid)
        with pytest.raises(ValueError,match='exact software-owned'):
            original_app_command(1)


def test_input_resident_threads_and_optional_logger():
    import pytest
    from a7m5_ui_accept import input_thread_readback
    names=b'I-InputMain\nI-InputRepeat\nI-InputRecv\n'
    actual=input_thread_readback(names)
    assert actual['resident_threads_verified'] and not actual['ILog_observed'] and not actual['four_threads_observed']
    assert input_thread_readback(names+b'I-InputILog\n')['four_threads_observed']
    for name in names.splitlines():
        with pytest.raises(RuntimeError,match='resident'):
            input_thread_readback(names.replace(name+b'\n',b''))
        with pytest.raises(RuntimeError,match='resident'):
            input_thread_readback(names.replace(name,name+b'-wrong'))


def test_MP_scanout_requires_explicit_dual_GPE(monkeypatch):
    import pytest
    from a7m5_ui_accept import original_app_command
    monkeypatch.delenv('A7M5_ACCEPT_MP_SCANOUT',raising=False)
    monkeypatch.setenv('A7M5_ACCEPT_SOFTWARE_GPE','software-dual-gpe-panel640-v3')
    assert 'A7M5_UI_MP_SCANOUT' not in original_app_command(1)
    monkeypatch.setenv('A7M5_ACCEPT_MP_SCANOUT','software-mp-scanout640-v1')
    assert 'export A7M5_UI_MP_SCANOUT=software-mp-scanout640-v1\n' in original_app_command(1)
    monkeypatch.setenv('A7M5_ACCEPT_SOFTWARE_GPE','software-owned-queue-panel640-v2')
    with pytest.raises(ValueError,match='MP scanout profile'):
        original_app_command(1)
    monkeypatch.setenv('A7M5_ACCEPT_SOFTWARE_GPE','software-dual-gpe-panel640-v3')
    for invalid in ('','1','ready','software-mp-scanout640-v1; inject'):
        monkeypatch.setenv('A7M5_ACCEPT_MP_SCANOUT',invalid)
        with pytest.raises(ValueError,match='MP scanout profile'):
            original_app_command(1)


def test_original_app_script_refuses_invalid_generation():
    import pytest
    from a7m5_ui_accept import original_app_command
    for generation in (0,-1,1<<64,True,'1; bad'):
        with pytest.raises(ValueError):original_app_command(generation)


def test_display_info_diagnostic_matches_native_hex_scalar_and_rejects_changed_source():
    import pytest
    from a7m5_ui_accept import display_info_readback
    raw=(b'pending=0 uncertain=0 main_source=0x0 requests=0 commits=0 replies=0 request_frees=0\n'
         b'info_profile=virtual-vdf-info-v1 info_source_configured=1 panel_width=640 panel_height=480 '
         b'panel_aspect=1 evf_width=0 evf_height=0 evf_aspect=0 source_generation=17 factory_values=0 '
         b'original_frame_geometry_verified=0\n'
         b'slot=14 known=1 revision=1 bytes=10 readback_rc=0 scalar=0x0 payload=8002e001000000000100\n')
    assert display_info_readback(raw,17)==bytes.fromhex('8002e001000000000100')
    for old,new in [(b'scalar=0x0',b'scalar=0x1'),(b'known=1',b'known=0'),
                    (b'revision=1',b'revision=2'),(b'width=640',b'width=800'),
                    (b'panel_aspect=1',b'panel_aspect=2'),(b'bytes=10',b'bytes=9'),
                    (b'payload=8002',b'payload=8102'),(b'requests=0',b'requests=1'),
                    (b'source_generation=17',b'source_generation=18'),
                    (b'info_source_configured=1',b'info_source_configured=0')]:
        with pytest.raises(RuntimeError,match='readback mismatch'):
            display_info_readback(raw.replace(old,new),17)
    with pytest.raises(RuntimeError):display_info_readback(raw,18)


def test_virtual_key_sequence_fixture(tmp_path):
    guest = FakeGuest()
    keys = VirtualKeys(guest, tmp_path, 0x123456789abcdef0)
    keys.start(); keys.command('tap MENU'); keys.command('tap MENU'); keys.close()
    assert guest.log.count(b'M5_VKEY_COMMAND ')==2
    assert guest.log.endswith(b'M5_VKEY_DONE rc=0 interrupted=0 held=0x0 failed=0\n')


def test_resource_group_collects_failures(tmp_path):
    class Resources:
        def __init__(self): self.commands=[]
        def run(self,command,timeout):
            self.commands.append(command)
            return command.encode(),16 if 'bad' in command else 0
    guest=Resources()
    result=load_resource_group(guest,tmp_path,['bad.ko','good.ko','another.ko'])
    assert [r['returncode'] for r in result]==[16,0,0]
    assert guest.commands==['insmod bad.ko','insmod good.ko','insmod another.ko']
    assert (tmp_path/'resource-group-02.txt').read_bytes()==b'insmod another.ko'


def test_resource_group_stops_on_uncertain_serial(tmp_path):
    import pytest
    class Resources:
        def __init__(self): self.commands=[]
        def run(self,command,timeout):
            self.commands.append(command)
            raise TimeoutError('serial boundary lost')
    guest=Resources()
    with pytest.raises(TimeoutError):
        load_resource_group(guest,tmp_path,['blocked.ko','must-not-run.ko'])
    assert guest.commands==['insmod blocked.ko']


def test_failure_ram_low_space_refuses_before_qmp(tmp_path):
    import pytest
    from types import SimpleNamespace
    from unittest.mock import patch
    guest=FakeGuest()
    with patch('a7m5_accept.shutil.disk_usage',return_value=SimpleNamespace(free=4<<30)):
        with pytest.raises(RuntimeError,match='space'):
            preserve_failure_ram(guest,tmp_path)
    assert not guest.qmp_calls


def test_failure_ram_short_save_not_success(tmp_path):
    import pytest
    from types import SimpleNamespace
    from unittest.mock import patch
    class Socket:
        value=15
        def gettimeout(self): return self.value
        def settimeout(self,value): self.value=value
    guest=FakeGuest();guest.sock=Socket();guest.raw=b'short-host-fixture'
    with patch('a7m5_accept.shutil.disk_usage',return_value=SimpleNamespace(free=70<<30)):
        with pytest.raises(RuntimeError,match='short'):
            preserve_failure_ram(guest,tmp_path)
    assert guest.sock.value==15 and not (tmp_path/'failure-ram.json').exists()
    assert (tmp_path/'failure-ram.bin').read_bytes()==b'short-host-fixture'


def test_failure_region_preserves_actual_small_bytes_and_refuses_overwrite(tmp_path):
    import pytest
    guest=FakeGuest();guest.raw=b'actual-small-virtual-GPE-RAM-host-fixture'
    path=tmp_path/'gpe-region.bin'
    record=_preserve_failure_region(guest,path,0x3fe000000,len(guest.raw))
    assert record['physical_base']==0x3fe000000 and record['bytes']==len(guest.raw)
    assert record['sha256']==hashlib.sha256(path.read_bytes()).hexdigest()
    assert record['public_asset'] is False and path.read_bytes()==guest.raw
    with pytest.raises(RuntimeError,match='overwrite'):
        _preserve_failure_region(guest,path,0x3fe000000,len(guest.raw))
    assert guest.qmp_calls==['pmemsave']
    with pytest.raises(RuntimeError,match='short'):
        _preserve_failure_region(guest,tmp_path/'short-region.bin',0x3fe000000,len(guest.raw)+1)


def test_failure_gpe_bank_identity_refuses_before_qmp(tmp_path):
    import pytest
    guest=FakeGuest()
    guest.launch={'virtual_gpe_ram':{'profile':'virtual-gpe-ram-v1',
        'range':[0x3fe000000,0x400000000],'not_Sony_data':True},
        'argv':['qemu','-machine','virt,a7m5-gpe-ram=on']}
    with pytest.raises(RuntimeError,match='identity'):
        preserve_failure_ram(guest,tmp_path)
    assert not guest.qmp_calls and not list(tmp_path.iterdir())


def test_lcd_capture_fixture(tmp_path):
    capacity = 4096
    raw = bytearray(4096+2*capacity)
    pixels = bytes([0x12,0x34,0x56,0x78,0xab,0xcd,0xef,0x01])
    raw[4096:4096+len(pixels)] = pixels
    header = HEADER.pack(b'M5LCD001',2,1,0x1234,0x5678,2,2,2,1,len(pixels),
                         LCD_RANGE[0]+4096,hashlib.sha256(pixels).digest(),0,0)
    raw[:len(header)] = header
    guest = FakeGuest(); guest.raw = bytes(raw)
    result = capture_original_lcd(guest,tmp_path,'home')
    assert result['sha256']==hashlib.sha256(pixels).hexdigest()
    assert (tmp_path/'home.png').read_bytes().startswith(b'\x89PNG\r\n\x1a\n')
    assert read_lcd(tmp_path/'home.lcd.bin',LCD_RANGE[0])[1]==pixels
    assert guest.qmp_calls==['stop','pmemsave','cont']
    assert result['original_proxy_pixels'] and result['pixel_route']=='original-proxy-bitmap'
    guest.console=tmp_path/'console.log'
    guest.console.write_bytes(b'A7M5_DISPLAY_COMPLETED epoch=1 owner=0x1234 route=original-MP unit=0x406\n')
    result=capture_original_lcd(guest,tmp_path,'native-MP')
    assert not result['original_proxy_pixels'] and result['pixel_route']=='original-MP-final-framebuffer'
    assert result['original_AP_rendered_pixels'] and result['physical_lcd_verified'] is False
