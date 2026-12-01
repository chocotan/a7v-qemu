#!/usr/bin/env python3
"""
MP4 stsz 偏移精确计算和验证 — 零臆想, 全部从文件读取验证

用法: python3 calc_offsets.py <mp4文件>
"""
import struct, sys

def u32be(data, off):
    return struct.unpack('>I', data[off:off+4])[0]

def walk_boxes(data, start, end, path=""):
    """递归遍历 box 树, 返回所有 box 的 (path, fourcc, offset, size)"""
    results = []
    pos = start
    while pos < end - 8:
        size = u32be(data, pos)
        fcc = data[pos+4:pos+8]
        if size < 8 or pos + size > end:
            break
        box_path = f"{path}/{fcc.decode('ascii', errors='replace')}"
        results.append((box_path, fcc, pos, size))
        
        # 容器 box 递归
        containers = [b'moov', b'trak', b'mdia', b'minf', b'stbl', b'dinf', b'edts', b'mvex', b'moof', b'traf']
        if fcc in containers:
            results.extend(walk_boxes(data, pos+8, pos+size, box_path))
        
        pos += size
    return results

def analyze_stsz(data, box_offset, box_size, fcc, path):
    """分析 stsz box — 精确计算所有字段偏移"""
    # box 结构: [size:4][fourcc:4][version:1][flags:3][payload...]
    fourcc_offset = box_offset + 4          # 'stsz' 开始的位置
    version_offset = fourcc_offset + 4       # version 字节
    # FullBox: version(1) + flags(3) = 4 bytes
    payload_offset = version_offset + 4      # payload 开始
    
    # stsz payload: sample_size(4) + sample_count(4) + [per-sample entries]
    sample_size_offset = payload_offset
    sample_count_offset = payload_offset + 4
    
    sample_size = u32be(data, sample_size_offset)
    sample_count = u32be(data, sample_count_offset)
    
    info = {
        'path': path,
        'box_offset': box_offset,
        'fourcc_offset': fourcc_offset,
        'sample_size_offset': sample_size_offset,
        'sample_count_offset': sample_count_offset,
        'sample_size': sample_size,
        'sample_count': sample_count,
    }
    
    if sample_size == 0 and sample_count > 0:
        # per-sample table 模式
        entries_offset = payload_offset + 8  # entry[0] 开始位置
        info['entries_offset'] = entries_offset
        info['mode'] = 'per-sample'
        
        # 验证 box size: 8(header) + 4(ver/flags) + 4(ss) + 4(sc) + count*4
        expected_size = 8 + 4 + 4 + 4 + sample_count * 4
        info['size_match'] = (box_size == expected_size)
        
        # 读前几个和最后几个 entry
        info['entries'] = {}
        for i in list(range(min(5, sample_count))) + ([sample_count-1] if sample_count > 5 else []):
            entry_offset = entries_offset + i * 4
            val = u32be(data, entry_offset)
            info['entries'][i] = {'offset': entry_offset, 'value': val}
    else:
        info['mode'] = 'constant'
        expected_size = 8 + 4 + 4 + 4
        info['size_match'] = (box_size == expected_size)
    
    return info

def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    
    fname = sys.argv[1]
    data = open(fname, 'rb').read()
    print(f'文件: {fname} ({len(data)} bytes = {len(data)/2**20:.1f} MB)')
    print()
    
    # 遍历所有 box
    boxes = walk_boxes(data, 0, len(data))
    
    # 找所有 stsz
    stsz_boxes = [(path, fcc, off, sz) for path, fcc, off, sz in boxes if fcc == b'stsz']
    print(f'找到 {len(stsz_boxes)} 个 stsz box:')
    
    for idx, (path, fcc, off, sz) in enumerate(stsz_boxes):
        info = analyze_stsz(data, off, sz, fcc, path)
        print(f'\n{"="*60}')
        print(f'stsz #{idx}: {path}')
        print(f'{"="*60}')
        print(f'  box_offset       = {info["box_offset"]:#x} ({info["box_offset"]})')
        print(f'  fourcc_offset    = {info["fourcc_offset"]:#x} ({info["fourcc_offset"]})')
        print(f'  box_size         = {sz}')
        print(f'  mode             = {info["mode"]}')
        print(f'  sample_size      = {info["sample_size"]} ({info["sample_size"]/1024:.1f} KB)')
        print(f'  sample_count     = {info["sample_count"]}')
        print(f'  size_match       = {info["size_match"]} (expected={8+4+4+4+info["sample_count"]*4 if info["mode"]=="per-sample" else 20})')
        
        if info['mode'] == 'per-sample':
            print(f'  entries_offset   = {info["entries_offset"]:#x} ({info["entries_offset"]})')
            print(f'  entry 字段偏移    = entries_offset + i*4')
            print(f'\n  Entries:')
            total = 0
            for i in sorted(info['entries'].keys()):
                e = info['entries'][i]
                print(f'    entry[{i:2d}] @ {e["offset"]:#x} = {e["value"]:>10} bytes ({e["value"]/1024:.1f} KB)')
            
            # 计算所有 entry 的总和
            total = sum(u32be(data, info['entries_offset'] + i*4) 
                       for i in range(info['sample_count']))
            print(f'\n  所有 entry 总和 = {total} bytes ({total/2**20:.1f} MB)')
            
            # 计算修改某个 entry 后的总和
            for test_val, desc in [(0x400000, '4MB'), (0x800000, '8MB')]:
                for mod_idx in [0, 59]:
                    if mod_idx < info['sample_count']:
                        orig = u32be(data, info['entries_offset'] + mod_idx*4)
                        new_total = total - orig + test_val
                        shift = test_val - orig
                        print(f'  改 entry[{mod_idx}] → {test_val}: 总和 {new_total/2**20:.1f}MB, '
                              f'后续样本偏移 +{shift/2**20:.1f}MB')
    
    # 也找 stco
    print(f'\n{"="*60}')
    stco_boxes = [(path, fcc, off, sz) for path, fcc, off, sz in boxes if fcc in (b'stco', b'co64')]
    print(f'找到 {len(stco_boxes)} 个 stco/co64:')
    for path, fcc, off, sz in stco_boxes:
        fourcc_off = off + 4
        payload_off = fourcc_off + 4  # skip ver/flags
        count_off = payload_off
        count = u32be(data, count_off)
        entries_off = count_off + 4
        print(f'  {path} @ {off:#x}: count={count}')
        for i in range(min(3, count)):
            entry_off = entries_off + i * 4
            val = u32be(data, entry_off)
            print(f'    [{i}] @ {entry_off:#x} = {val:#x} ({val})')
    
    print(f'\n{"="*60}')
    print('验证方法: 修改文件后, 用相同脚本重新运行确认偏移未变')

if __name__ == '__main__':
    main()
