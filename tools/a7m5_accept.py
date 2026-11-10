"""Shared original-LCD and resident six-key acceptance helpers; no substitute rendering."""
import hashlib
import json
import re
import sys
import shutil
from pathlib import Path
import time

from a7m5_vm import LCD_RANGE, VIRTUAL_GPE_RAM_RANGE

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0,str(ROOT))


def submit_original_app(guest, result, command):
    """A missing serial acknowledgement does not prove the guest never executed."""
    # v47's1080B line was truncated near1022B by the guest console reader.
    if any(len(line)>512 for line in command.encode('ascii').splitlines()):
        raise ValueError('original app script exceeds512 ASCII bytes per line')
    result['app_command_attempted'] = True
    result['app_command_submitted'] = False
    result['app_submission_acknowledged'] = False
    result['app_submission_rc'] = None
    output, rc = guest.run(command, 10)
    result['app_command_submitted'] = True
    result['app_submission_acknowledged'] = True
    result['app_submission_rc'] = rc
    if rc:
        raise RuntimeError('original app startup shell returned rc=%d'%rc)
    return output, rc


def capture_original_lcd(guest, run, stage):
    """Stop only for a coherent RAM snapshot, then resume before input continues."""
    raw = run / (stage + '.lcd.bin')
    png = run / (stage + '.png')
    guest.qmp('stop')
    try:
        guest.qmp('pmemsave', {'val': LCD_RANGE[0], 'size': LCD_RANGE[1]-LCD_RANGE[0],
                              'filename': str(raw.resolve())})
    finally:
        guest.qmp('cont')
    from source.display.read_lcd import read_lcd, png as encode_png
    metadata, pixels = read_lcd(raw, LCD_RANGE[0])
    with png.open('xb') as stream:
        stream.write(encode_png(metadata, pixels))
    if png.read_bytes() != encode_png(metadata, pixels):
        raise RuntimeError('LCD PNG host readback mismatch')
    console=getattr(guest,'console',None)
    mp_frame=(console is not None and re.search(
        rb'A7M5_DISPLAY_COMPLETED epoch='+str(metadata['epoch']).encode()+rb' [^\r\n]* route=original-MP ',
        console.read_bytes()) is not None)
    metadata.update(stage=stage, raw_sha256=hashlib.sha256(raw.read_bytes()).hexdigest(),
                    png_sha256=hashlib.sha256(png.read_bytes()).hexdigest(),
                    nonzero_bytes=sum(value!=0 for value in pixels),
                    original_proxy_pixels=not mp_frame,
                    pixel_route='original-MP-final-framebuffer' if mp_frame else 'original-proxy-bitmap',
                    original_AP_rendered_pixels=True,physical_lcd_verified=False)
    (run / (stage + '.json')).write_text(json.dumps(metadata, indent=2)+'\n')
    return metadata


def _preserve_failure_region(guest,path,begin,bytes_count):
    if path.exists() or path.is_symlink():
        raise RuntimeError('refusing to overwrite failure RAM: '+str(path))
    guest.qmp('pmemsave',{'val':begin,'size':bytes_count,'filename':str(path.resolve())})
    if path.stat().st_size!=bytes_count:
        raise RuntimeError('full virtual RAM preservation is short: '+path.name)
    with path.open('rb') as stream:
        checksum=hashlib.file_digest(stream,'sha256').hexdigest()
    return {'physical_base':begin,'bytes':bytes_count,'path':path.name,'sha256':checksum,
            'local_virtual_ram_only':True,'public_asset':False}


def preserve_failure_ram(guest,run):
    begin,bytes_count=0x200000000,0x100000000
    launch=getattr(guest,'launch',{})
    bank=launch.get('virtual_gpe_ram')
    regions=[]
    if bank is not None:
        if (bank.get('profile')!='virtual-gpe-ram-v1' or
            tuple(bank.get('range',()))!=VIRTUAL_GPE_RAM_RANGE or
            bank.get('not_Sony_data') is not True or
            not any('a7m5-gpe-ram=on' in arg.split(',') for arg in launch.get('argv',[]))):
            raise RuntimeError('virtual GPE RAM launch identity differs')
        regions.append(('failure-gpe-ram.bin',*VIRTUAL_GPE_RAM_RANGE))
    extra_bytes=sum(stop-start for _,start,stop in regions)
    if shutil.disk_usage(run).free < bytes_count+extra_bytes+(64<<30):
        raise RuntimeError('insufficient local space for full virtual RAM preservation and64GiB reserve')
    guest.qmp('stop')
    old_timeout=guest.sock.gettimeout() if hasattr(guest,'sock') else None
    if hasattr(guest,'sock'): guest.sock.settimeout(120)
    try:
        record=_preserve_failure_region(guest,run/'failure-ram.bin',begin,bytes_count)
        record.update(extra_regions=[],all_declared_regions_preserved=not regions)
        receipt=run/'failure-ram.json'
        receipt.write_text(json.dumps(record,indent=2)+'\n')
        for name,start,stop in regions:
            record['extra_regions'].append(_preserve_failure_region(guest,run/name,start,stop-start))
        record['all_declared_regions_preserved']=True
        receipt.write_text(json.dumps(record,indent=2)+'\n')
        return record
    finally:
        if hasattr(guest,'sock'): guest.sock.settimeout(old_timeout)


def load_resource_group(guest,run,modules):
    results=[]
    for index,module in enumerate(modules):
        output,rc=guest.run('insmod '+module,30)
        (run/('resource-group-%02u.txt'%index)).write_bytes(output)
        results.append({'path':module,'returncode':rc})
        print(output.decode('utf-8','replace'),flush=True)
    return results


class VirtualKeys:
    """One guest process retains writer ownership across all acceptance stages."""
    def __init__(self, guest, run, lease):
        if not 0 < lease <= 0xffffffffffffffff:
            raise ValueError('nonzero generation lease required')
        self.guest, self.run, self.lease = guest, run, lease
        self.sequence = 0
        self.directory = '/tmp/a7m5-ui'
        self.fifo = self.directory + '/virtual-key.fifo'
        self.log = self.directory + '/virtual-key.log'

    def _log(self):
        output, rc = self.guest.run('cat ' + self.log + ' 2>/dev/null', 5)
        self.last_log = output
        return output

    @staticmethod
    def _lines(output, marker):
        if marker.startswith(b'M5_VKEY_COMMAND '):
            pattern=rb'M5_VKEY_COMMAND seq=\d+ action=\d+ key=[A-Z?]+ rc=-?\d+ held=(?:0|0x[0-9a-f]+)'
        elif marker.startswith(b'M5_VKEY_DONE '):
            pattern=rb'M5_VKEY_DONE rc=-?\d+ interrupted=\d+ held=(?:0|0x[0-9a-f]+) failed=\d+'
        else:
            pattern=rb'M5_VKEY_READY owner=single-long-lived-process'
        return [line for line in output.splitlines() if line.startswith(marker) and re.fullmatch(pattern,line)]

    def _wait(self, marker, timeout=15):
        until = time.monotonic()+timeout
        while time.monotonic()<until:
            output = self._log()
            if b'M5_VKEY_READY_REFUSED' in output:
                (self.run/'virtual-key-refused.txt').write_bytes(output)
                raise RuntimeError('virtual key activation/readback refused')
            if self._lines(output,marker):
                return output
            if not marker.startswith(b'M5_VKEY_DONE ') and self._lines(output,b'M5_VKEY_DONE '):
                raise RuntimeError('virtual key daemon exited before completion')
            time.sleep(0.1)
        raise TimeoutError('virtual key marker: '+marker.decode())

    def start(self):
        command = ('rm -f '+self.fifo+' '+self.log+'; mknod '+self.fifo+' p; '
                   +self.directory+'/a7m5-virtual-key daemon '+self.fifo+' '+hex(self.lease)
                   +' > '+self.log+' 2>&1 &')
        output, rc = self.guest.run(command, 5)
        if rc:
            raise RuntimeError('cannot start resident virtual key owner')
        output = self._wait(b'M5_VKEY_READY ', 15)
        if b'M5_VKEY_READY_REFUSED' in output or b'active=1 reader=1' not in output:
            raise RuntimeError('virtual input activation/readback refused')
        (self.run/'virtual-key-ready.txt').write_bytes(output)

    def command(self, text):
        if text not in {'tap MENU','tap ENTER','tap UP','tap DOWN','tap LEFT','tap RIGHT','snapshot'}:
            raise ValueError('unsupported acceptance input')
        self.sequence += 1
        output, rc = self.guest.run("echo '"+text+"' > "+self.fifo, 5)
        if rc:
            raise RuntimeError('cannot submit FIFO command')
        marker = ('M5_VKEY_COMMAND seq=%u ' % self.sequence).encode()
        output = self._wait(marker, 20)
        lines = self._lines(output,marker)
        fields = dict(token.split(b'=',1) for token in lines[-1].split()[1:]) if lines else {}
        if not fields or int(fields[b'rc'])!=0 or int(fields[b'held'],0)!=0:
            raise RuntimeError('virtual input transaction/readback failed')
        (self.run/('virtual-key-%02u.txt' % self.sequence)).write_bytes(output)

    def close(self):
        if not self.sequence and not (self.run/'virtual-key-ready.txt').exists():
            return
        output, rc = self.guest.run("echo 'quit' > "+self.fifo, 5)
        if rc:
            raise RuntimeError('cannot request virtual key shutdown')
        output = self._wait(b'M5_VKEY_DONE ', 15)
        lines=self._lines(output,b'M5_VKEY_DONE ')
        fields=dict(token.split(b'=',1) for token in lines[-1].split()[1:]) if lines else {}
        if not fields or any(int(fields[key],0)!=0 for key in [b'rc',b'interrupted',b'held',b'failed']):
            raise RuntimeError('virtual key owner did not release cleanly')
        (self.run/'virtual-key-close.txt').write_bytes(output)
