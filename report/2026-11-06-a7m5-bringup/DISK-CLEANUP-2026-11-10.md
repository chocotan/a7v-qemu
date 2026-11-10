# A7M5 本轮生成物清理（2026-11-10）

用户要求先清理再继续。本项期间未启动新QEMU或构建。两worker最终读回通过，当前generation `1794274370027552498` 的38个启动／payload资产和21份收据完整SHA保持。

**项目runtime实际净回收 40,407,216,128 B（37.632 GiB）。** runtime分配块由 143,691,784,192 B 降至 103,284,568,064 B。逐项毛回收为 40,415,571,968 B，净值已扣本项新增压缩归档／索引／清单等占用；不把逻辑长度当实际回收。

| 类别 | 实际处理 | 分配块毛回收 B |
| --- | --- | ---: |
| 最新失败RAM | main＋GPE两bank原地挖零洞；内容／SHA／path／inode／size／mtime保持 | 3,112,124,416 |
| 已替代展开根树 | 十份，对完整真实newc全树核同后按精确文件清单移除 | 5,529,264,128 |
| 旧生成启动cpio | 三十份普通zstd归档；完整解压原长度／SHA后才移除raw | 9,788,542,976 |
| 旧失败RAM | 二十三份完整普通zstd归档，保留所有原错误与每一个RAM字节 | 21,968,367,616 |
| 本轮成功测试tmp | 二十六份，完整摘要／inode清单和活引用检查后回收 | 17,272,832 |

文件系统实际可用量开始为 63,917,985,792 B（59.528 GiB），结束读回 161,722,507,264 B（150.616 GiB）。该全盘差额含其它活动或延迟释放影响，**不计为本任务的回收量**。

## 保留和拒绝

官方固件／完整dump／原始库／源码／版本库／全部原stdout、错误、收据、原图保留。当前有效展开树、未压缩启动cpio、DTB及payload保持。当前093654分析RAM、首可读084331及全部05:00后原RAM、040400与早期205059原参考RAM保持raw。归档keeper是后续清理的存储依赖，不能因无活FD或位于旧目录而删除。

`020458/failure-ram.bin` 的特权只读引用检查无法完整读取一个进程的mountinfo（`/proc/1766749/mountinfo`），故原文件保留；没有实际命中RAM引用，不把unknown改成无引用。该项不算回收。原pytest-1708553失败夹具与其余30份早期／归属不充分目录保留，逐路径见summary。未强关任何窗口／VM，未发送VM信号，未卸载／直通任何物理盘或真实SD。

## 恢复与原件

集中清单和读回：`runtime/research/session-disk-cleanup-20261110/{inventory,summary,verification}.json`。每项原path、长度、mode、mtime、完整SHA以及新keeper完整SHA都记录；旧run收据不改。所有档案是普通zstd，完整原数据独立可解压，不依赖外部字典或其它RAM。恢复示例和全部操作日志见 [清理README](../../runtime/research/session-disk-cleanup-20261110/README.md)。

在产品目录执行：

```sh
TMPDIR="$PWD/runtime/tmp" python3 -B runtime/research/session-disk-cleanup-20261110/restore.py \
  runtime/runs/ap-batch-v79-20261110-000932/failure-ram.bin --check-only
```

去掉 `--check-only` 才写回原路径；已存在／越界／符号链接／keeper变化／64GiB余量不足均拒绝。恢复内容／mode／mtime读回核同，inode／ctime会改变，不冒称与历史raw相同。已经用实际一份完整RAM和cpio验证该命令的完整解压／原长度／SHA，并实际拒绝未知路径；每份归档自身也都完整roundtrip通过。

## 恢复主线的边界

清理结束后才恢复MP接收间隙修复的集中构建。当前原可读文字／图标／LCD已过，空槽RM通知已实际消费；拍摄主页与MENU仍未通过。`mp-native.inc` 的bounded quiescence和七组相关host cases在清理前已实现，尚未构建或原AP验证，不能借清理完成提升其状态。
