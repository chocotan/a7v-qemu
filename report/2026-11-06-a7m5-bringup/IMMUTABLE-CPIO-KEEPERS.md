# 不可变启动包保留件与恢复

本轮恢复开发后，原AP已显示可读触摸引导，0145/0301/0110与302c/4073失败结果已实际消费。后续4063完整参数队列的源码/host/cross通过，原AP新验受文件系统余量约束暂停；功能与失败细节继续见 [BLACK-NATIVE-UI-CONTENT.md](BLACK-NATIVE-UI-CONTENT.md)。本文件只记录保留件迁移，不提升任何相机功能。

当前文件系统可用量从约106GB持续跌到约60GB；逐项已经回收不等于全盘可用量净增长，不能归因给某个未查明进程，也不关闭其它窗口。先前39份cpio/RAM归档完整size/SHA和keeper摘要复核通过，恢复开发后原多轮零洞/旧展开树/归档已逐项毛回收55420715008B。各旧收据保持当时结果；该数值不是净空闲空间增长。

盘点显示约33.9GB为151份旧生成cpio的压缩保留件，主体相同但每份SHA不同。它们是恢复依赖，不能按重复缓存删除；采用固定基准+无损delta迁移旧压缩表示。

## 内容和恢复合同

固定原cpio基准：

- 路径 `runtime/research/ui-batch-build/launch-1794281614475751266/root.cpio`。
- 长度550784512B。
- SHA256 `fa48e8b5f7ef3bf6d082b77c9fd6bb0f3411f96c9caefa43357ae92e9695ab9e`。

**该基准必须保留且不可变**。即使新launch接管、没有活FD、所在目录名字是历史build，也不能删除、压缩或改写。新delta、restore-index与旧→新身份链同为存储依赖；需再次迁移时须先完成全部恢复验证及新的映射。RAM流和可写盘不参与本次差分。

逐项精确白名单在 `runtime/research/cpio-delta-recovery-20261110/plan.json`，记录原压缩keeper完整SHA/长度、设备/inode、实占及原cpio完整SHA/长度。先查进程引用、挂载、loop及同inode别名，未知/命中保留。准备只用memfd，不生成大raw文件；旧keeper先完整解压核原size/SHA，再编码delta并完整解码核同。两worker、单delta≤16MiB、全部新增delta≤256MiB；本次是有界清理，不修改后继64GiB+峰值预算守卫。

写出新delta后重算落盘摘要并完整解码；原路径→新keeper映射经fsync/atomic replace/目录fsync保存，实际restore.py再完整check-only后才移旧压缩表示。原run日志、失败结论、旧归档收据不修改，不恢复旧压缩流的字节布局或旧inode；保存的是原cpio完整内容和mode/mtime。

## 验证与进度

合成byte-exact往返及截断拒绝通过；一个真实548235264B的旧cpio仅需384299B差分，完整还原SHA `d8b706ebb22385fcbda4505c757c412caa2d41f56d1dce8ea94273e79bc089d8`核同。首次zstd拒绝proc-FD符号链接的输出保留，后只对自有memfd显式follow；真实文件仍按直接路径核查。

批量迁移已全部完成：151项/0拒绝/0失败，每份在删除旧压缩表示之前均由实际restore.py完整解码核原size/SHA。新delta合计70792818B，实际分配块回收33807482880B（31.49GiB）。主再次用两worker重核151份新keeper完整SHA和映射、旧keeper不存在，固定基准设备/inode/长度/mtime及完整SHA相同，151条实际恢复命令均rc0；见 `runtime/research/cpio-delta-recovery-20261110/final-review.json`。当时fsfree219208028160B只是时点值，包含其它活动/延迟释放，不称净回收33807482880B之外的额外空间属于本任务。

准备期prepared不曾计回收；新summary/final-review单独记账，旧run/归档收据保持原值。后继集成与原AP仍分别验收，迁移完成不提升主页/MENU或参数应用。

恢复继续使用唯一入口：

```sh
TMPDIR="$PWD/runtime/tmp" python3 -B runtime/research/session-disk-cleanup-20261110/restore.py \
  runtime/research/ui-batch-build/launch-1794032094994565770/root.cpio --check-only
```

恢复器核旧→新身份一致、新delta完整SHA、基准完整SHA/长度，解码所有原字节核原size/SHA。去掉check-only才恢复原路径；已有目标、路径逃逸/符号链接、未知/不唯一映射和不足原长度+64GiB均拒绝。此恢复能力不能提升原AP主页/MENU或拍摄通过。
