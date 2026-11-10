# stream2 v2：typed DDR mmap 与单表租约

最小本机隔离 UI 内存服务。原 MPR 的 `0xc0047805` 表直接登记在 open fd 上，下一次 mmap 将 logical 区间翻译到已在启动时保留的真实 DDR，经 `remap_pfn_range` 建立映射。v2 增加一个普通跨模块 metadata lease，共用 window 域的实际 DDR。**v36已实际通过三域双映射、独立/dev/mem对照、192B恢复、FD/VMA及fork边界；kernel lease写入的表头也由QMP物理读回核同。** 见 [stream2-native.json](../../../validation/stream2-native.json) 和 [cp-capid-native.json](../../../validation/cp-capid-native.json)。完整MPR业务尺寸、DMA/拍摄及原teardown仍未验收。

构建与 host 验证（项目根执行；输出只在 `runtime/research/stream2-build/`）：

```sh
PYTHONDONTWRITEBYTECODE=1 python3 source/services/stream2/build.py
```

复用现有 5.15.179-scel-rt84 prepared 小树的私有副本，只做 external-module 构建。无 prepare、全 kernel build 或 VM；每个依赖仍按原 Image 的普通 exports 校验。代码沿用 GPL-2.0-only，没有为绕过依赖审核改变 license/export。

## 跨模块单表租约

公共头文件为 [table_lease.h](table_lease.h)，API 版本1；供应方模块版本为2。正常 client include 该头文件，在 external-module 构建时把 `runtime/research/stream2-build/module/Module.symvers` 的绝对路径传给 `KBUILD_EXTRA_SYMBOLS`。五个函数均为普通 `EXPORT_SYMBOL`，正常模块依赖自动持有供应方引用；调用必须来自可睡眠进程上下文，提供有效且在调用期间稳定的 kernel buffers。

```c
struct s2_cap_lease { u64 generation, logical, physical, bytes; };
int a7m5_stream2_cap_claim(u64 table_offset, struct s2_cap_lease *out);
int a7m5_stream2_cap_read(const struct s2_cap_lease *, u64 offset, void *out, size_t bytes);
int a7m5_stream2_cap_write(const struct s2_cap_lease *, u64 offset, const void *in, size_t bytes);
int a7m5_stream2_cap_publish(const struct s2_cap_lease *);
int a7m5_stream2_cap_release(const struct s2_cap_lease *);
```

- 只允许一个 live 表，精确 `0x4014` B（20B metadata + 1024×16B）；不提供图像 buffer allocation。`table_offset` 必须由 client 显式选定、整页对齐，并让全表包含在已保留 window 内，没有默认 offset。
- claim 返回非零递增 generation、`logical_alias+offset`、`backing[2].base+offset`、bytes=`0x4014`。内核把同一 backing 的5个真实 reserved struct page 用 `vmap(...,VM_MAP,pgprot_writecombine(PAGE_KERNEL))` 建立 Normal-NC / NX view；不把 view 指针交给 client，不创建 shadow table，也不初始化任何 header/data。
- claim 先 `try_module_get`，再映射，全部成功才发布描述符。get/map失败、异常成功却NULL、部分映射错误都回滚实际 view 和引用。未发布 release 会真实 `vunmap`、清 live descriptor、`module_put`；不释放 DDR 页，它们继续属于原 reservation。
- read/write 是该 view 的真实 memcpy，完整校验描述符四字段及 offset/bytes，在同一 mutex 下操作；只有 `1..0x4014` 的完整区间可访问，零长度也拒绝。读写屏障不等于向并发 AP 提供整表原子快照，协议一致性仍由 client 负责。
- publish 只标记 client 的外部发布边界，沿用 claim 的唯一 self-pin，不再加引用。发布后 read/write 仍可用于 metadata 同步；重复 publish 为 `-EALREADY`，release/服务停止为 `-EBUSY`，view 和 self-pin保持到整个隔离 VM 正常结束。没有 unpublish、drain 或强制释放 API。client 注册前失败须 release；已暴露给原 AP 的地址须标记 publish，不能回滚。
- 重复 claim 返回 `-EBUSY`；旧代次/错字段/已释放 descriptor 返回 `-ESTALE`；错对齐/NULL/零长度为 `-EINVAL`，越界/溢出拒绝，代次耗尽为 `-EOVERFLOW`，不回绕到旧值。描述符可复制，必须保持所有字段。

租约 host 两配置各190项检查、200并发事务、8个实际 slice maps／7次真实unmap、16,428B读回、4种故障回滚；发布后最后一个 view 持有至 host 测试进程退出。原354项／400线程事务按完全相同 source/artifact receipt复用，**两组不相加**。AArch64五个普通导出、32B描述符布局和独立 client 的正常依赖已核；供应方39个 UND（原34＋新增5）均为普通 exports。实际 kernel vmap/module refcount/AP消费仍 false。

此前全部输出和当时源码已非递归保全至 [v1-history](../../../runtime/research/stream2-build/v1-history/snapshot.json)，包含首轮失败。主新增 `selfcheck.c` / `build-selfcheck.py` 保持原 SHA，本次不运行它们，模块 Makefile 不编译 selfcheck。

当前租约专题与限制见 [v2实现报告](../../../runtime/research/stream2-build/2026-11-07_STREAM2-lease-report.md)。

## 主接线契约

每项必填，无有效默认值。以下数值只是现有 host fixture：

```text
ui_memory_only=1
backing_base=0x2f2000000,0x2f2010000,0x250000000
backing_length=0x1000,0x4000,0x20000000
logical_alias=0x640000000
logical_size=0x20000000
```

| typed 域 | logical / DDR backing | 长度限制 |
|---|---|---|
| primary | `0x2f2000000` / 同址 | 显式非零整页，最多 `0x10000`，止于 combined base |
| combined | `0x2f2010000` / 同址 | 显式非零整页，右端不得超过原 reservation `0x2ff000000` |
| window | `0x640000000` / `0x250000000` | 精确 `0x20000000`，512 MiB |

前两项可显式增大，但不会自动扩容，也没有宣布足以完成 Init 的部署尺寸。扩大后必须同步生成对应长度的 reservation token。背板地址固定为本次布局候选；若主线需要迁址或 primary 超过64 KiB，须重新核布局合同，不能借本候选静默跨界。

模块读取实际 procfs `/proc/cmdline`，要求以下三个完整 token 各一次：

```text
memrsv=0x1000@0x2f2000000:uc
memrsv=0x4000@0x2f2010000:uc
memrsv=0x20000000@0x250000000:uc
```

这是 fixture 的 token；驱动按显式参数重新生成期望字符串。要求小写无前导零的 canonical hex 和精确 `:uc`，拒绝重复、前后缀伪匹配、其他 reservation 与 typed backing 交叠、解析溢出和超过原32槽的命令行。原无关 reservation 可保留其既有十六进制大小写/前导零。该内核 Sony `memrsv` 的 `memblock_reserve` / Normal-NC 设置已核；每个实际 backing PFN 还必须属于 present/valid boot section 且 `PageReserved`。prepared kernel 无 MEMORY_HOTPLUG，构建和源码同时强制该前提。

另要求原 DT model 精确为 `A7M5 isolated QEMU bring-up`（包括终止 NUL）、`/memory@200000000` 为4 GiB DDR `<2 0 1 0>`，并核 `/chosen/linux,initrd-start/end` 与三 backing 均不交叠。Normal-NC 的用户 PTE 与 `memrsv=:uc` 的 backing 属性一致。不接受把 logical `0x640000000` 当 PFN。

**保留全局 `fa0028=0x201000000` / `fa005d=0x1000000`，所有 caller 同值。** 采用 [共享 Mon 补核](../../../runtime/research/mpr-startup/shared-mon/2026-11-07_SHARED-MON-report.md)：MPR fixed prefix `0..0x8e00`，Mon `0x53400..0x5b400`；初始化写 MPR 库内 BSS 描述符。服务不创建第四小区、不改 Backup/provider，也不清任一 backing。

## ioctl、mmap 与生命周期

- 原 `ioctl(fd,0xc0047805,p)` 的 `p` 是直接用户指针；`_IOC_SIZE=4`，实际最小已消费表为32B `{u64 base,u64 len},{0,0}`。驱动按16B逐项 `copy_from_user`，最多16个非终止项再加终止项，不依赖调用者提供 size 字段，不跨终止符多读。
- 原 `mmap(NULL,total,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0)`；所有段按表顺序拼接。base/length 必须整页，每段完整落在一个显式 typed logical 域内，检查加法溢出、总长精确相等；允许合法子区和重复 alias，拒绝跨域拼成一段。
- 只接已证 `7805`；`7806/7807`、编码 size 改动和其他 cmd 均 `-ENOTTY`。全零表明确 `-EINVAL`，比原驱动接受空表更严格。缺终止、零长度、越界/溢出拒绝；用户指针 copy 失败为 `-EFAULT`。compat ioctl、read/write/allocator/DMA 均不提供。
- 一 fd 一表；未消费前重设返回 `-EBUSY`。新表完全验证成功才发布。进入 mmap adapter 的 owner 尝试消费该表；即使长度/prot失败或真实 remap失败，也不留下伪成功待表。`get_unmapped_area` 阶段提前拒绝非法 flags/offset 时尚未消费表。
- 只允许原 RW / MAP_SHARED / offset0。flags 在 `get_unmapped_area` 原值入口检查，禁 MAP_FIXED、MAP_PRIVATE、MAP_POPULATE、MAP_SHARED_VALIDATE 等；不接受 exec、locked、huge、grow 映射。禁止 mremap，mprotect 只保留 RW，清 `VM_MAYEXEC`。
- misc `/dev/stream2` mode0600。open 校验实际字符 inode/rdev、确切 fops 和 misc context，且要求原 O_RDWR|O_SYNC；不是只给路径/资源 ID。主接线负责安装实际动态 minor 对应节点并核其 inode。
- actor 为 tgid、live group leader 的两时间、`self_exec_id`、leader/mm 的整数 cookie；不保存可解引用的过期 task/mm 指针。允许同进程多 fd/线程；fork/exec 继承 FD 拒绝业务使用，release 仍允许收尾。新增 exec 字段还绑定原 Image `begin_new_exec` 的真实 load/add/store。
- VMA 设置 `VM_DONTCOPY|VM_IO|VM_PFNMAP|VM_DONTEXPAND|VM_DONTDUMP`。本核 MADV_DOFORK 对 VM_IO 返回 EINVAL。内核 `vm_file` 引用与 `.owner=THIS_MODULE` 保持 open context / 模块，初始映射及 split 的 open/close 对称计数；关闭描述符不提前释放仍有 VMA 的 context。最后 VMA close 后 final fput 才释放；无额外常驻 self-pin。

正式证据以 [v2租约报告](../../../runtime/research/stream2-build/2026-11-07_STREAM2-lease-report.md) 和 [构建 receipt](../../../runtime/research/stream2-build/build-receipt.json) 为准；原 mmap 基线见 [v1冻结报告](../../../runtime/research/stream2-build/v1-history/2026-11-07_STREAM2-report.md)。主已另核119函数的 fresh-cold、无未知 allocation 成功前提下首两域 fixture接线条件；这不提升为任意后继分配的尺寸证明。主接线后的真实内核 mmap/vmap、读写/继承/卸载及原 MPR 消费须另验；现有 host 模型不能提升为该层通过。
