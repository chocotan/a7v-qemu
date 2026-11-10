# A7M5 原拍摄主页与 MENU 已恢复

原 AP 已在本机隔离 QEMU 实际完成：首次使用引导 ENTER → 拍摄主页 → MENU → DOWN → UP → MENU 返回。页面由原 appFw/原资源产生，软件 GPE 消费原请求，原 MP 提交 framebuffer 到虚拟 LCD；不是主机绘制的替代 UI。返回主页的全部 614400 B RGBA4444 像素与进入前一致。

用户已接受本轮目标，要求把截图加入README并推送到 `SONY-FW/a7m5-qemu` 后暂停。真实LCD／硬件帧链路留待后续；本报告的LCD是明确的虚拟输出，不代表真实面板完成。

主核原图如下，文件直接复制自保存的虚拟 LCD 解码结果，没有遮盖、重绘或合成：

| 阶段 | 实际内容 | 原图 |
| --- | --- | --- |
| 拍摄主页 | NO CARD、J-FINE 14M、AF-S、拍摄图标 | [home](original-home-menu-home.png) |
| MENU | Main > Main > Shutter Speed，分类栏、橙色焦点和设置网格 | [menu](original-home-menu-menu.png) |
| DOWN | 标题 Format，橙色焦点移至下一行 | [down](original-home-menu-down.png) |
| UP | 标题 Shutter Speed，焦点回到首行 | [up](original-home-menu-up.png) |
| MENU 返回 | 与进入前完整像素一致的拍摄主页 | [returned](original-home-menu-returned.png) |

机器结果为 [original-home-menu-validation.json](original-home-menu-validation.json)。显示切片完成不代表物理 ASIC、CMOS 取景、YUV 读取、拍照、录像、虚拟 SD 写入或完整硬件启动通过；这些标志仍为 false。LEFT/RIGHT、全部按键和拨盘也没有被本轮 ENTER/MENU/DOWN/UP 的结果覆盖。

## 问题与实现

早期黑屏先由原 UI cache 的实际 backing、原 SetWorkImage、双 GPE、原帧提交和 MP 队列间隙逐项解决。已经可读的媒体告警和首次使用引导仍不是拍摄主页。关闭引导后，原 AP 持续进入显示配置和成像依赖；这些缺口与原失败记录保留在 [BLACK-NATIVE-UI-CONTENT.md](BLACK-NATIVE-UI-CONTENT.md)。

本轮按用户要求合批处理同一显示调用链，枚举固定原 AP producer 和 CP result builder，得到 28 项精确 command/request-size/12B result 合同。先使用明确的 unsupported `ffffffff` 结果验证真实传输和错误分支，再从原 dispatch 表核到完整 handler，把其中 18 项纯软件配置更新恢复成可读 C：

- [fields.c](../../source/services/display-control/fields.c) / [fields.h](../../source/services/display-control/fields.h) 保存同一份 canonical byte/known 布局，复刻原写入宽度、byte→u32 零扩展和条件保留。0111 只在 mode1/2 更新 `41c/420/424`；0405 只在索引0–7更新五张 byte 表；0131/015a 的零值保留原字段及 unknown。
- [core.c](../../source/services/display-control/core.c) 在已有 owner/source/generation/queue 约束内，做双 bank 加独立 expected 副本、完整读回、投递前再次核对和失败回滚。全部28项保留完整原请求快照，晚期 payload 或 field bank 改写拒绝。slot 只追加，旧32项位置不变。原 OSAL 分配、实际发送和原 request free 保留。
- 另10项仍返回明确的 unavailable，013e 仍保留真实失败 scalar；没有把物理操作、准备、YUV 读取或 ready 改成成功。原 AP 的断言和结果检查没有修改。

v40 的0111实际成功写读后，原拍摄 HUD 已显示。正常 MENU 触发原 BitBlit mode2、byte73=137；旧软件栅格器拒绝并真实停止，858笔 received/free、857笔 applied，完整现场保存。原 `mpgpe::BitBlit` 的 mode2 先把源RGB乘常数写入workimage，再递归mode1混合；本轮为 [gpe-sprite.c](../../source/ui/gpe-sprite.c) 加入实际像素变暗、RGBA4444中间量化及后续source-over，原clip/geometry/alias/map/free守卫保留。物理ASIC舍入仍未知，软件规则明确是虚拟功能模型。v41 原 MENU 随后实际显示。

## 验证与原始边界

| 层次 | 实际检查与结果 |
| --- | --- |
| 原软件业务指令 | 18个完整原Thumb handler，576组连续字段值/known/条件保留/回滚差分；只cut日志辅助，业务handler实际执行 |
| 原结果合同 | 28个原builder分别执行0、ffffffff和非零poison，84组完整opcode/长度/u32结果核同；OSAL/硬件另记 |
| 原mode2参数 | 0/137/255三组原代码执行，实际两次提交及递归mode1参数核同；硬件提交/外部等待是明确cut |
| 软件像素及构建 | 透明、半透明、不透明像素向量；O2/ASanUBSan；C90、AArch64和2048字节frame约束通过；未知模式、尺寸、来源、owner、代次、队列、alias和late mutation仍拒绝 |
| 最终增量host | 2个worker，59 tests + 21 subtests；三项原件launch守卫通过。旧大集合和重叠检查不累加 |
| 保存LCD复核 | [review-home-menu.py](review-home-menu.py) 用2个worker、2组检查独立重解7份LCD，像素摘要、全部PNG及原文件字节核同 |
| 原AP运行 | v41稳定完整菜单闭环；v42严格完整主页返回判据通过。相同native payload摘要，原内核/原AP正常执行 |

v41 `runtime/runs/ap-batch-v79-20261110-135919` 的稳定序列为请求2主页、5菜单、7 DOWN、9 UP、11返回。原帧epoch为6、99、194、196、199；完整主页及返回pixel SHA均为 `62ce1bbdd8fc9013797c0e30591a9f8875183c02027b02ffcf8fe8417b47afa3`。这些是不同时间采到的稳定帧，不声称每次按键与第一张随后的PNG瞬间coherent。

v42 `runtime/runs/ap-batch-v79-20261110-140858` 另验修改后的返回检查器：`wait_original_frame(...expected_sha256=first['sha256'])` 必须等到完整原主页像素才返回，不能仅用新epoch。其return=true。v41 owner2713934、v42 owner2718983均QMP quit、rc0、无VM信号、进程消失；正常键owner均held0/failed0关闭，没有关闭其他用户窗口。

**保留的否定结果：** v41第二轮快速自动采样的return=false；v42快menu采样像素仍为主页，因此menu_differ=false。这些原收据不改写，也不提升为自动阶段coherence通过。完整菜单与焦点由上面的v41稳定原图及正常按键消费验证，v42只追加严格返回检查的原运行通过。异步图层仍可产生过渡帧，不能从返回码、新帧号或像素差异单独猜页面身份。

## 当前复现入口

工程根为 `final/a7m5-qemu`。准备步骤见项目 [README](../../README.md)，只使用本项目用户归档与明确虚拟资源。当前合格gate为 `1794290911040248239`，记录在 `validation/ui-batch-build.json`；最新launch/current module/CP/display身份在每次启动前重核。

直接复核现有原始证据，不启动VM：

```bash
cd final/a7m5-qemu
TMPDIR="$PWD/runtime/tmp" PYTHONDONTWRITEBYTECODE=1 \
  python3 -B report/2026-11-06-a7m5-bringup/review-home-menu.py
```

本地研究环境重新运行原AP的同一入口：

```bash
export TMPDIR="$PWD/runtime/tmp" PYTHONDONTWRITEBYTECODE=1
env -u A7M5_ACCEPT_CONTINUE -u A7M5_ACCEPT_TRACE_PINS -u A7M5_PASSIVE_RENDER \
  A7M5_ACCEPT_MEDIA=ui-media-empty-slots-v1 \
  A7M5_ACCEPT_SOFTWARE_GPE=software-dual-gpe-panel640-v3 \
  A7M5_ACCEPT_MP_SCANOUT=software-mp-scanout640-v1 \
  python3 -B runtime/research/native-media-routing-20261110/first-use-control.py
```

该研究入口输出 `FIRST_USE_CONTROL_READY=<专属目录>` 后等待正常输入；它不是普通 `start.sh boot` 的默认行为。先核本轮引导图与 `original-touch-guide-validation.json` 的PNG摘要，再经该脚本 `publish_request(control, 1, 'ENTER')` 发送正常ENTER；用后继 `capture` 观察稳定拍摄主页，内容确认为主页后才发 `home-checkpoint`，由验收程序继续MENU/DOWN/UP/MENU并正常QMP退出。不得给触摸引导或黑色过渡帧发主页checkpoint。`publish_request` 只允许原正常键、capture/checkpoint/stop，原请求不可覆盖。脚本及原运行日志位于受管研究runtime，不承诺尚未封装的产品GUI入口。

每次大任务重算实际可用空间：64GiB保留余量，加4GiB主RAM、16MiB GPE RAM、512MiB输出、12GiB并发余量；不能算出预算或不足即拒绝，不复用旧budget凭条。

本轮一次preflight发现展开目录缺少 `appFw.so`，按原guard拒绝。仅从SHA绑定的未修改 `runtime/prepared/root.cpio` 恢复该118539240B文件，目标完整读回SHA为 `23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472`；原归档前后SHA一致。缺失原因未确定，不猜并行任务或改变固定摘要。恢复收据在 `runtime/research/native-media-routing-20261110/missing-appfw-recovery/recovery.json`。

## 存储与收尾

`runtime/research/home-menu-final-cleanup-20261110/storage.json` 是本轮逐项账本。实际回收分配块合计 **9767833600 B（9.097 GiB）**：v38/v39/v40原失败RAM只挖零洞并保持原路径、inode、长度、mtime与完整SHA；一份失效展开root与保留cpio全树核同后移除；8份已结束pytest临时树按精确文件清单/完整SHA/两次活引用检查回收。所有原日志、收据、原图、唯一失败字节和当前launch保留。

三份旧展开root因为缺文件而拒绝清理，分别为launch `1794288479564963664`、`1794289665528824380`、`1794290314809321402` 的 `root`；完整cpio也保留，后续只能在确切重建/引用核清后回收，不能称本轮已清干净。第一次清理遗漏本地只读helper而拒绝的原stdout/summary也保留，补齐同内容helper后重验，没有绕过live guard。

结账时实际可用空间 `691164332032 B`；该文件系统还有其他活动，不能把其净增长算成本任务回收。永久恢复基准 `launch-1794281614475751266/root.cpio`、151份delta及restore索引依赖未动，基准完整SHA已重核；它们即使没有活FD也不能删除、修改或压缩。全部本轮VM和键owner已退出，没有遗留本轮虚拟机。
