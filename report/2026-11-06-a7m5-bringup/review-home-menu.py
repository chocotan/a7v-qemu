#!/usr/bin/env python3
"""Recheck saved original LCD bytes and native identities; never launches a VM or rewrites runs."""
from concurrent.futures import ThreadPoolExecutor
import hashlib,importlib.util,json,os,shutil,time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2];OUT=Path(__file__).resolve().parent
RUN41=ROOT/'runtime/runs/ap-batch-v79-20261110-135919'
RUN42=ROOT/'runtime/runs/ap-batch-v79-20261110-140858'

def sha(path):
 with path.open('rb') as stream:return hashlib.file_digest(stream,'sha256').hexdigest()
def pixels():
 spec=importlib.util.spec_from_file_location('final_independent_lcd',ROOT/'source/display/read_lcd.py');reader=importlib.util.module_from_spec(spec);spec.loader.exec_module(reader)
 from sys import path
 path.insert(0,str(ROOT/'tools'))
 from a7m5_vm import LCD_RANGE
 frames={};outputs={}
 selected={'home':2,'menu':5,'down':7,'up':9,'returned':11}
 for name,sequence in selected.items():
  record=json.loads((RUN41/'first-use-control'/('reply-%03u.json'%sequence)).read_text());frame=record['frame'];p=RUN41/(frame['stage']+'.lcd.bin');meta,data=reader.read_lcd(p,LCD_RANGE[0]);image=reader.png(meta,data)
  assert meta['sha256']==frame['sha256'] and image==(RUN41/(frame['stage']+'.png')).read_bytes() and hashlib.sha256(image).hexdigest()==frame['png_sha256']
  frames[name]={**frame,'run':str(RUN41.relative_to(ROOT)),'full_raw_LCD_redecoded':True,'PNG_exact_from_actual_pixels':True};outputs[name]=image
 assert frames['home']['sha256']==frames['returned']['sha256'];assert frames['menu']['sha256']!=frames['home']['sha256'];assert frames['down']['sha256']!=frames['menu']['sha256'] and frames['up']['sha256']!=frames['down']['sha256'];assert all(frames[a]['epoch']<frames[b]['epoch'] for a,b in zip(selected,list(selected)[1:]))
 formal=json.loads((RUN42/'probe-result.json').read_text());assert formal['return_pixels_identical'] and formal['original_lcd_verified'] and formal['physical_input_enqueue_readback_passed'] and 'error' not in formal
 for key in ['initial','returned']:
  frame=formal['stages'][key];meta,data=reader.read_lcd(RUN42/(frame['stage']+'.lcd.bin'),LCD_RANGE[0]);assert meta['sha256']==frames['home']['sha256']==frame['sha256'];assert reader.png(meta,data)==outputs['home']
 return {'status':'passed','saved_LCD_cases':7,'reviewed_normal_cycle':frames,'formal_exact_return_run':str(RUN42.relative_to(ROOT)),
         'formal_return_pixels_identical':True,'formal_fast_menu_pixels_differ':formal['menu_pixels_differ'],
         'formal_fast_stage_frames_coherent':False,'formal_menu_flag_not_overridden':True,
         'v41_original_probe_return_pixels_identical':json.loads((RUN41/'probe-result.json').read_text())['return_pixels_identical'],
         'content_review':{'home':'NO CARD, J-FINE14M, AF-S and shootingHUD','menu':'Main>Main>Shutter Speed; original category/sidebar/grid','down':'Format/orange focus moves to second row','up':'Shutter Speed/orange focus returns to first row','returned':'full original home pixels identical'}},outputs

def identities():
 gate=json.loads((ROOT/'validation/ui-batch-build.json').read_text());assert gate['status']=='passed' and 'exact-home-return-frame-identity' in gate['scope'];assert all(sha(ROOT/p)==digest for p,digest in gate['changed_sources'].items());assert all(sha(ROOT/p)==digest for p,digest in gate['receipts'].items());assert sha(ROOT/gate['initrd'])==gate['initrd_sha256'] and sha(ROOT/gate['dtb'])==gate['dtb_sha256']
 old=json.loads((ROOT/'runtime/research/native-media-routing-20261110/pre-return-page-check/validation/ui-batch-build.json').read_text());assert gate['module_copies']==old['module_copies']
 assert all(sha(ROOT/x['source'])==x['sha256'] for x in gate['module_copies'].values())
 workers=[c for c in gate['commands'] if c['label'].startswith('host-worker')];assert len(workers)==2 and all(c['returncode']==0 for c in workers)
 runs=[]
 for run in [RUN41,RUN42]:
  shutdown=json.loads((run/'shutdown.json').read_text());assert shutdown['qmp_quit'] and shutdown['returncode']==0 and shutdown['exited'] and not shutdown['vm_signals_sent'];assert not Path('/proc',str(shutdown['pid'])).exists()
  console=(run/'console.log').read_text(errors='replace');assert not any(x in console for x in ['A7M5_UI_QUEUE_STOP ','A7M5_MP_SCANOUT_STOP ','A7M5_DISPLAY_REJECT ','A7M5_ABORT_TRACE reason='])
  closed=(run/'virtual-key-close.txt').read_text(errors='replace');assert 'M5_VKEY_DONE rc=0 interrupted=0 held=0 failed=0' in closed
  runs.append({'run':str(run.relative_to(ROOT)),'shutdown':shutdown,'owner_gone':True,'display_completion_count':console.count('A7M5_DISPLAY_COMPLETED'),'input_closed_held0':True,'renderer_stopped_or_original_abort':False,'console_sha256':sha(run/'console.log')})
 return {'status':'passed','generation':gate['generation'],'source_files_rechecked':len(gate['changed_sources']),'receipt_files_rechecked':len(gate['receipts']),'native_payloads_identical_across_runs':len(gate['module_copies']),'host_workers':2,'host_test_results':{x['label']:x['stdout'].strip() for x in workers},'runs':runs}

if __name__=='__main__':
 with ThreadPoolExecutor(max_workers=2) as pool:
  pixel_future=pool.submit(pixels);identity_future=pool.submit(identities);pixel_review,images=pixel_future.result();identity_review=identity_future.result()
 public={}
 for name in ['home','menu','down','up','returned']:
  filename='original-home-menu-'+name+'.png';p=OUT/filename;p.write_bytes(images[name]);assert p.read_bytes()==images[name];public[name]={'path':filename,'sha256':sha(p),'bytes':p.stat().st_size}
 result={'schema':1,'status':'original_home_MENU_DOWN_UP_return_verified','review_time_ns':time.time_ns(),'review_source_sha256':sha(Path(__file__)),'review_threads':2,'check_groups':2,'actual_original_AP_pixels':True,'original_shooting_home_verified':True,'original_MENU_verified':True,'normal_DOWN_UP_visible_focus_verified':True,'normal_MENU_return_full_pixel_identity_verified':True,'pixel_review':pixel_review,'identity_review':identity_review,'public_original_PNGs':public,'physical_ASIC_verified':False,'YUV_read_started':False,'capture_verified':False,'video_verified':False,'virtual_SD_writing_verified':False,'full_boot_verified':False,'automatic_fast_stage_coherence_verified':False,'historical_failure_receipts_rewritten':False}
 (OUT/'original-home-menu-validation.json').write_text(json.dumps(result,indent=2)+'\n');print('ORIGINAL_HOME_MENU_CLOSED_LOOP_REVIEW_PASS threads=2 groups=2 LCDcases=7 originalpixels=1 home_MENU_DOWN_UP_return=1 physicalASIC=0 capture=0')
