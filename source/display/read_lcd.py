#!/usr/bin/env python3
"""Read a captured native LCD reservation and encode its actual RGBA4444 slot as PNG."""
import argparse
import binascii
import hashlib
import json
import os
from pathlib import Path
import struct
import zlib

HEADER=struct.Struct('<8s4Q4I2Q32s2I')

def read_lcd(path,physical_base):
    with Path(path).open('rb') as stream:
        size=os.fstat(stream.fileno()).st_size
        before=os.pread(stream.fileno(),HEADER.size,0)
        if len(before)!=HEADER.size: raise ValueError('short LCD header')
        magic,seq,epoch,bitmap,source,width,height,rows,fmt,count,address,digest,slot,reserved=HEADER.unpack(before)
        capacity=min(((size-4096)//2)&~4095,0x4000000)
        if magic!=b'M5LCD001' or not seq or seq&1 or not epoch or not bitmap or not source or reserved or slot>1:
            raise ValueError('uncommitted or unsupported native LCD header')
        if fmt!=1 or not 0<width<=rows<=32767 or not 0<height<=65535 or count!=rows*height*2 or count>capacity:
            raise ValueError('invalid native format, stride, dimensions or span')
        if address!=physical_base+4096+slot*capacity or address<physical_base:
            raise ValueError('LCD slot/reservation identity mismatch')
        pixels=os.pread(stream.fileno(),count,address-physical_base)
        after=os.pread(stream.fileno(),HEADER.size,0)
        if before!=after or len(pixels)!=count or hashlib.sha256(pixels).digest()!=digest:
            raise ValueError('unstable native LCD readback or pixel digest mismatch')
    return {'sequence':seq,'epoch':epoch,'bitmap':bitmap,'source_physical':source,'width':width,'height':height,
            'row_pixels':rows,'format':fmt,'bytes':count,'slot':slot,'sha256':digest.hex()},pixels

def png(metadata,pixels):
    rows=metadata['row_pixels']; width=metadata['width']; height=metadata['height']
    raw=bytearray()
    for y in range(height):
        raw.append(0)
        for (p,) in struct.iter_unpack('<H',pixels[y*rows*2:y*rows*2+width*2]):
            raw.extend(((p>>12)*17,(p>>8&15)*17,(p>>4&15)*17,(p&15)*17))
    def chunk(kind,data):
        return struct.pack('>I',len(data))+kind+data+struct.pack('>I',binascii.crc32(kind+data))
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>2I5B',width,height,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(raw))+chunk(b'IEND',b'')

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('reservation',type=Path,help='exact bytes of the explicitly reserved LCD RAM region')
    parser.add_argument('physical_base',type=lambda x:int(x,0))
    parser.add_argument('output_png',type=Path)
    args=parser.parse_args(); metadata,pixels=read_lcd(args.reservation,args.physical_base)
    with args.output_png.open('xb') as stream: stream.write(png(metadata,pixels))
    print(json.dumps(metadata,indent=2))
if __name__=='__main__':main()
