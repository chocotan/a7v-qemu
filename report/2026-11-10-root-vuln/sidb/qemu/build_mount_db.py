#!/usr/bin/env python3
import hashlib, struct, sys
from pathlib import Path
SIDB=Path(__file__).resolve().parent.parent / 'e2e'
sys.path.insert(0,str(SIDB)); import gen_db
FILESIZE=0xa00000; RECBASE=0x10000; BITMAP=0x4000
RECSIZE=0x482F9; IDX=0x4E7E; OFF=24; COUNT=3
MAGIC=bytes.fromhex('9c0cdd8b900254017f91efcaebe3df05')
def p16(b,o,v): b[o:o+2]=struct.pack('<H',v)
def p32(b,o,v): b[o:o+4]=struct.pack('<I',v)
def rec(i): return RECBASE+(i*RECSIZE & 0xffffffff)
def putstr(b,i,s):
 o=rec(i); b[o]=1; p32(b,o+4,0xffffffff); p16(b,o+8,(len(s)<<1)|1); b[o+10:o+10+len(s)]=s; b[o+10+len(s)]=0
def build():
 b=bytearray(FILESIZE); b[:16]=MAGIC
 p16(b,0x28,1); p32(b,0x2c,FILESIZE); p32(b,0x30,RECSIZE); p32(b,0x34,0x90); p32(b,0x38,0x95); p32(b,0x3c,0x1000); p32(b,0x40,0x1000); p32(b,0x44,COUNT); p32(b,0x7c44,0)
 r=rec(1); b[r]=0; p16(b,r+4,2); b[r+6]=8; b[r+7]=2; p16(b,r+0xe,4); p16(b,r+0x50,0); p16(b,r+0x52,3); p16(b,r+0x54,0); p16(b,r+0x56,0); b[r+0x5c]=0
 # placeholder target bytes; guest patches actual system after Load
 got=b'A'*OFF + b'AAAAA' + b'A'*11
 assert len(got)==40
 putstr(b,3,got)
 b[BITMAP+(1>>3)]|=1<<(1&7); b[BITMAP+(3>>3)]|=1<<(3&7)
 for i in range(15):
  o=BITMAP+i*0x400; p32(b,0x7c00+4*i,gen_db.calc_checksum(b,o,0x400)%gen_db.MOD_HDR)
 for ck,st,ln in ((gen_db.CK0,0,0x3ffc),(gen_db.CK1,0x7c40,0x3bc),(gen_db.CK2,0x8000,0x3ffc),(gen_db.CK3,0xc000,0x3ffc)):
  p32(b,ck,gen_db.calc_checksum(b,st,ln)%gen_db.MOD_HDR)
 for i in (1,3):
  o=rec(i); p16(b,o+0x90,gen_db.calc_checksum(b,o,0x90)%gen_db.MOD_REC)
 return bytes(b)
if __name__=='__main__':
 b=build(); Path('mountdb.bin').write_bytes(b); print('db',len(b),hashlib.sha256(b).hexdigest())
