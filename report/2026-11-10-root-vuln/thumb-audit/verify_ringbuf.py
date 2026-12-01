#!/usr/bin/env python3
"""
Ring Buffer 溢出验证 — unicorn 仿真 _read_stream_from_file

验证: param_4 (sample_size) 是否未经钳制到达 Fsys_Read 的长度参数

方法:
  1. 加载 libmpr.so 到 unicorn
  2. Hook Fsys_Read PLT — 记录实际传入的长度参数
  3. 用不同 sample_size 调用 _read_stream_from_file
  4. 检查 Fsys_Read 收到的长度 = 原始 sample_size (无钳制)

同时验证 RingBuffer::ConvertToBaseList:
  5. 分配一个小 RingBuffer (64KB)
  6. 请求大于 64KB 的转换
  7. 检查 BaseList 中的总长度是否超过缓冲大小
"""
import sys, struct, os
sys.path.insert(0, '/home/choco/Downloads/20261009sony7c2/analysis/sd-security-audit-20261106/m5-gstreamer/test-deps')
from unicorn import *
from unicorn.arm64_const import *
from elftools.elf.elffile import ELFFile

LIB = '/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so'

# 内存布局
BASE     = 0x100000   # libmpr 加载基址
STACK    = 0x7F000000
RINGBUF  = 0x20000000  # RingBuffer 对象
BUFDATA  = 0x21000000  # 环形缓冲区数据 (64KB)
FILEBUF  = 0x22000000  # 文件数据
HEAP     = 0x30000000
BASELIST = 0x31000000  # BaseList 输出

RING_SIZE = 0x10000  # 64 KB 环形缓冲区

def load_lib(uc):
    """加载 libmpr.so 的 PT_LOAD 段"""
    f = open(LIB, 'rb')
    e = ELFFile(f)
    for seg in e.iter_segments():
        if seg['p_type'] == 1:
            addr = BASE + seg['p_vaddr']
            data = seg.data()
            uc.mem_map(addr & ~0xFFF, (len(data) + 0xFFF) & ~0xFFF, UC_PROT_ALL)
            uc.mem_write(addr, data)
    return e

def setup_ringbuffer(uc):
    """设置一个 64KB 的 RingBuffer 模拟对象"""
    # RingBuffer 对象布局 (从反汇编推断):
    # +0x00: vtable 指针 (不用)
    # +0x04: 保留
    # +0x08: buffer_base 指针
    # +0x10: buffer_size (uint32)
    # +0x18: write_ptr
    # +0x20: read_ptr
    uc.mem_map(RINGBUF, 0x1000, UC_PROT_ALL)
    uc.mem_map(BUFDATA, RING_SIZE + 0x1000, UC_PROT_ALL)
    
    struct.pack_into('<Q', memoryview(uc.mem_read(RINGBUF, 8)), 0, BUFDATA)      # base
    struct.pack_into('<I', memoryview(uc.mem_read(RINGBUF+0x10, 4)), 0, RING_SIZE)  # size
    # write_ptr 和 read_ptr 都在开头
    uc.mem_write(RINGBUF + 0x18, struct.pack('<Q', BUFDATA))
    uc.mem_write(RINGBUF + 0x20, struct.pack('<Q', BUFDATA))

# Fsys_Read 调用记录
fsys_read_calls = []
current_ret = [0]

def hook_fsys_read(uc, address, size, user_data):
    """拦截 Fsys_Read PLT 调用"""
    x0 = uc.reg_read(UC_ARM64_REG_X0)  # fd
    x1 = uc.reg_read(UC_ARM64_REG_X1)  # buffer  
    x2 = uc.reg_read(UC_ARM64_REG_X2)  # length ← 我们关心的!
    fsys_read_calls.append({'addr': address, 'fd': x0, 'buf': x1, 'len': x2})
    # 模拟成功读取 (写入一些数据到 buffer)
    uc.mem_write(x1, b'\x41' * min(x2, 0x1000))
    uc.reg_write(UC_ARM64_REG_X0, x2)  # 返回读取的字节数
    # 直接返回 (模拟 PLT)
    ret_addr = uc.reg_read(UC_ARM64_REG_X30)
    uc.reg_write(UC_ARM64_REG_PC, ret_addr)

def test_ring_buffer_overflow():
    """主测试"""
    global fsys_read_calls
    print("═══ Ring Buffer 溢出验证 (unicorn) ═══")
    print(f"环形缓冲区大小: {RING_SIZE:#x} = {RING_SIZE//1024}KB")
    print()
    
    uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
    uc.mem_map(STACK - 0x100000, 0x100000, UC_PROT_ALL)
    uc.reg_write(UC_ARM64_REG_SP, STACK)
    
    e = load_lib(uc)
    setup_ringbuffer(uc)
    
    # 分配文件数据缓冲区 (模拟已打开的文件)
    uc.mem_map(FILEBUF, 0x200000, UC_PROT_ALL)  # 2MB 文件数据
    uc.mem_write(FILEBUF, b'\x44' * 0x200000)   # 填充测试数据
    
    # 找 Fsys_Read 的 PLT 地址
    dyn = e.get_section_by_name('.dynsym')
    rel = e.get_section_by_name('.rela.plt')
    plt_base = 0x8c840
    fsys_read_plt = None
    for i, r in enumerate(rel.iter_relocations()):
        nm = dyn.get_symbol(r['r_info_sym']).name
        if nm == 'Fsys_Read':
            fsys_read_plt = BASE + plt_base + 32 + i*16
            break
    print(f"Fsys_Read PLT: {fsys_read_plt:#x}" if fsys_read_plt else "Fsys_Read PLT 未找到!")
    
    # Hook Fsys_Read
    if fsys_read_plt:
        uc.hook_add(UC_HOOK_CODE, hook_fsys_read, begin=fsys_read_plt, end=fsys_read_plt+4)
    
    # 测试不同 sample_size
    test_sizes = [
        (0x1000, "4KB (远小于环)"),
        (0x8000, "32KB (环的一半)"),
        (0x10000, "64KB (恰好等于环)"),
        (0x20000, "128KB (2x 环) ← 应该溢出!"),
        (0x100000, "1MB (16x 环) ← 严重溢出!"),
    ]
    
    func_addr = BASE + 0x152e10  # _read_stream_from_file
    
    for sample_size, desc in test_sizes:
        fsys_read_calls = []
        print(f"\n--- sample_size = {sample_size:#x} ({desc}) ---")
        
        # 设置参数:
        # x0 = this (XavcsMovieReader 对象)  
        # x1 = file handle (模拟)
        # x2 = offset in file
        # x3 = sample_size (← 我们关心的)
        # x4, x5, x6 = 其他参数
        this_obj = HEAP
        uc.mem_map(HEAP, 0x10000, UC_PROT_ALL)
        uc.mem_write(HEAP, b'\x00' * 0x10000)
        
        uc.reg_write(UC_ARM64_REG_X0, HEAP)       # this
        uc.reg_write(UC_ARM64_REG_X1, FILEBUF)     # file (直接给 buffer 地址)
        uc.reg_write(UC_ARM64_REG_X2, 0)           # offset
        uc.reg_write(UC_ARM64_REG_X3, sample_size) # sample_size ← KEY
        uc.reg_write(UC_ARM64_REG_X4, RINGBUF)     # ring buffer
        uc.reg_write(UC_ARM64_REG_X5, 0)           # extra
        uc.reg_write(UC_ARM64_REG_X6, 0)           # extra
        
        # 设置返回地址
        RET_MAGIC = 0x40000000
        uc.mem_map(RET_MAGIC, 0x1000, UC_PROT_ALL)
        # 在返回地址放一个 RET 指令
        uc.mem_write(RET_MAGIC, b'\xc0\x03\x5f\xd6')  # ret
        uc.reg_write(UC_ARM64_REG_X30, RET_MAGIC)
        
        try:
            # 只执行函数的前 N 条指令 (避免依赖太多外部状态)
            # 或者执行到 Fsys_Read 为止
            uc.emu_start(func_addr, RET_MAGIC, timeout=2000000, count=5000)
        except UcError as ex:
            pass  # 预期会出错 (缺少完整环境)
        
        # 检查结果
        if fsys_read_calls:
            for call in fsys_read_calls:
                requested = call['len']
                overflow = requested - RING_SIZE if requested > RING_SIZE else 0
                status = f"★ 溢出 {overflow//1024}KB!" if overflow > 0 else "✓ 在环内"
                print(f"  Fsys_Read: len={requested:#x} ({requested//1024}KB) → {status}")
        else:
            print(f"  (Fsys_Read 未被调用 — 函数可能在之前出错)")
            # 检查 x3 是否被修改
            final_x3 = uc.reg_read(UC_ARM64_REG_X3)
            print(f"  x3 after: {final_x3:#x} (原始: {sample_size:#x})")
    
    print("\n═══ 测试完成 ═══")

if __name__ == '__main__':
    test_ring_buffer_overflow()
