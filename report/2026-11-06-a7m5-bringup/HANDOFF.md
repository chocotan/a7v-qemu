# HANDOFF — A7M5 隔离 QEMU：原拍摄主页 / MENU

> 交接给下一个 agent。读这一份即可接手；细节链接在文末。
> 写于 2026-11-08（v70 后更新），当前树**全绿**，最后一轮原 AP 为 v70。

## 1. 唯一目标与边界

- 目标：在**本机隔离 QEMU** 里让原厂 ILCE-7M5 固件进入**原拍摄主页面**，能打开 MENU、方向键移动、返回，并取得**真实原像素截图**放进 README。
- 不做：WBI、热启动、完整启动流程、真实 SD、真机、固件写入。
- 用户明确要求：**镜像里肯定有设置**，不得把仿真接口失败当成镜像缺资产；不得用空 ACK／伪 ready／主机重画冒充固件行为。

## 2. 当前状态（事实）

| 项 | 值 |
|---|---|
| CP 模块 | v21，455,584 B，SHA `87b9306d933d779363e1d03295d29b8ef40c30bee2b73c0a92304b1c92a6f237`（自 v67 未改） |
| UPM 虚拟模块 | `6c40a0be8638ebbf9f84f5541fe06cc0c7448556b0dcacd9566f3cd92ec46340`（新增 0x809243d8 因子队列） |
| host 检查 | 统一批次 16 命令 / 29 newc 载荷读回 / **413 pytest** / 30 subtests 全过 |
| 原 AP 最新轮 | `ap-batch-v70-20261108-175508`（v69 为 `…-174200`） |
| CP 拒绝 | **零**（`first_failure` 为空） |
| LCD | `A7M5_DISPLAY_COMPLETED` 计数 **0** |
| 结论 | `original_ap_verified=false`、`original_lcd_verified=false`、`original_menu_verified=false`、`screenshot_available=false` |

## 3. 已完成（均经原 AP 实测）

- **v62–v67**（摘要）：4022/4023/187 条成像参数族、4037 26 槽、HDMI `2500:0127` 通用参数与 async 队列判据全部打通，CP 侧零拒绝。细节见第 9 节批次记录。
- **v69（诊断批）**：`libm5-abort-trace.so` 取代“猜 PC”的方式，直接拿到原厂断言原因：
  `notify_model_system_error()` ← `SEQUENCE FATAL ERROR assert at sequence/sequence_boot.cpp:1158(error:00000013)` ← `convert_osal_err_to_model_err(-1020)=19` ← `osal_snd_sync_msg(0x809243d8,{0x00920112,72B})`。
  即 AP 在 `model::sequence_boot::run_i()` 里等 **UPM/powerManager 同步服务**；原提供者是未加载的 `upm.ko`（`k_upm_init_battery` 用 `osal_reg_sync_msg_queue_cb` 注册 `0x809243d8` → handler `.text+0x22250`）。
- **v70（补件批）**：`source/services/upm/factor_contract.c` 实现显式虚拟因子存储（72B、GET/SET/SET_EX、记录只来自 AP 写入、`9200011c` 拒绝），注册成功并读回初始计数全 0。
  **但 v70 没有出现任何 `M5_UPM_FACTOR` 请求**：AP 在 `t=17.9s` 先从另一条线程终止（v69 同一序列的 1158 步在 25.1s），所以 v69 的修复**尚未被实际消费**。

## 4. 当前阻塞：display 200d:0162（UPM 心跳步骤已通）

`sequence_boot` 已从 1158 → 1177 → 1216 → **1375**。1375 步调用
`infra_wrapper_bb::detail::send_and_wait_cmp_i`（appFw+0x3a72188），
`osal_snd_msg(0x92840747, 200d:0162 10B)` 被本机 display 模型以未知命令拒绝，
断言在 `infra_wrapper_bb.cpp:1033`。下一步：在 `source/services/display-control` 里按原 `200d:0162` 语义建模（显式虚拟值）。

已核到的 0162 合同（2026-11-08，未落地代码）：
- 请求 10B：`0d 20 62 01 | 0a 00 01 80 | f0 | f1`，`f0/f1` 是调用方两处 bool（`appFw+0x3a77828..0x3a778cc`：输入[0]、输入[4] 各 0/1 映射；两值都非 0/1 时原码**不发送**并直接返回 0）。
- 发往 qid `0x92840747`，走 `send_and_wait_cmp_i`（`appFw+0x3a72188`，断言行 `infra_wrapper_bb.cpp:1033` 就是 `osal_snd_msg` 失败）。
- 应答 12B：头 `0d 20 <cmd|0x1000> 0c 00 01 80` + 4B 数据；调用方读 **reply+8** 经 `appFw+0x3a707d8` 转换后作为结果。
- 本机 display 模型当前对 0x162 返回 `DC_BAD`，故该步断言；一旦 `parse()` 接受 0x162，模型通用 reply 路径会回 `header(cmd|0x1000)+len12`，与本合同一致。
- **`tests/cp-capid/display_cases.h` 的 7 处**（本轮实测逐个撞到）：`display_commands[]`+0x162、`display_sizes[]`+10、`display_reply()` 含 `DC_OSD_0162`、`display_request()` 置 `p[8]=1,p[9]=0`、`display_state.replies` 9→10、`state.receiver_frees` 18→19（实测 `replies=9 frees=19`）、以及 `display_resource_guards()`（display_cases.h:282，循环 slot 16..DC_SLOTS-1，每个 mode 都要求 `DC_BUSY`，实测停在 line 299）——这是最后一处未解耦合：新增 reply 槽必须在该门的语义下也返回 `DC_BUSY`（已试过把 0162 加入 device-info 预检，仍不满足，需要看该门的实际判据而不是继续猜）。
- **另一处必须同步改**：`cp-capid` 的 host 构建（`runtime/research/mp-cp7-impl/cp-capid-build/test-service-host`）也驱动 display dispatcher，并断言 `!dispatch(f,0,DC_QID,p)` 拒绝 0x0162（实测 `FAIL line 142`）。只改 display 侧会让 `python3 -B source/services/cp-capid/build.py` 的 host-test 直接 abort；两处要么一起改，要么先确认该夹具的请求确实应被拒绝。
- 落地时 `source/services/display-control/selfcheck.c` 有四处必须同步改：`DC_SLOTS` 常量、`make()` 的 `commands[]/sizes[]` 表、`new_success()` 的 `n` 规则、`check_new_success()` 的期望应答命令字（现在硬编码 0x1144）与 async-gate 断言分支；否则 host 自检会失败（已实际踩到并回退）。

### 0162 的收尾配方（新会话直接照做）

```sh
# 1) 只做诊断，不动产品代码：把 tests/cp-capid/display_cases.h 的
#    display_resource_guards() 里那行 CHECK 换成先打印再断言：
#    { int rc=dispatch(&f,0,DC_QID,body);
#      fprintf(stderr,"DBG slot=%u mode=%u rc=%d vrb=%d commits=%llu\n",
#              slot,mode,rc,(int)f.display_state.last.value_readback_rc,
#              (unsigned long long)f.display_state.commits);
#      CHECK(rc==DC_BUSY && packet(&f,body)->alive); }
# 2) 应用 8 条耦合（模型 core.h/core.c + selfcheck.c 4 处 + display_cases.h 4 处）
# 3) 构建顺序必须固定：
python3 -B source/services/display-control/build.py   # 先，刷新 receipt
python3 -B source/services/cp-capid/build.py          # 后
./runtime/research/mp-cp7-impl/cp-capid-build/test-service-host   # 看 DBG 行
```

判读：若 slot=20 的 `rc` 是 `-1024(DC_BAD)`，说明 `parse()` 没接受请求（查 `display_request()` 里 `p[8]/p[9]` 的写入是否被后续覆盖）；若是 `-1018` 但仍失败，则 `vrb`/`commits` 表明状态被提前改动；若是 `DC_BUSY` 且 `vrb=-1018`，则该门已满足，失败只可能来自后面的 `memcmp`/计数断言。

### 上一条（v70–v74）阻塞，已解决

```
model::sequence_hdmi_info_display::run()  (appFw+0x366afb8)
  ← lib::thread 外壳 (+0x37f75c4) ← lib_thread.cpp 跳板 (+0x3c78db4) ← libosal_utm 线程入口
  → appFw+0x3a51e60 → SendAsync 组包 (+0x3a74e7c) 载荷 = 0d 20 54 01 | 0a 00 01 80 | <flags> | 00（10B，200d:0154）
  → infra_wrapper_bb::detail::send_no_wait_i (+0x3a72840) 第 1076 行断言
      条件：osal_snd_msg(0x92840747, body) 返回非零
```

同期 guest stderr：`[SEQ]sequence_get_version::run()(46) err = 0x15B`、`[INFRA_WRAPPER]SendAsync(252) ret = 0xFFFFFFE0`、`cate=0x200D msg=0x1500 unknown msg#`、`get_lensversion ... can't get lens version [err:0001]`。
`uipc: warning ret=-1020` 洪峰是**既有背景**（v68 5343 / v69 4598 / v70 6161），不要当成新根因。

未证：`osal_snd_msg` 为何拒绝这 10B 体（display 队列当时已注册、同轮 seq1..3 已投递）；`0x200D/0x1500` 与 `0x0154` 是两个不同号，语义未知。

## 5. 下一批（一次性交付）

1. 取 `200d:0154` 发送失败的真实 OSAL 返回码：在 `libm5-abort-trace.so` 之外加一个只读观察（`osal_snd_msg` 转发 + `qid/bytes/rc` 一行，最多 N 条），确认它是 `-1020/-EPIPE/其它`——不要再从 Warning 文本反推。
2. 同时核 `infra_wrapper_bb` 的 `(cate,msg)` 表：`0x200D:0x1500 unknown msg#` 是同一 SendAsync 内的表查询失败还是另一笔请求；先静态确认表来源（静态表 / 运行期注册）再补件。
3. 只有当 `sequence_boot` 真的走到 1158 时，才用 `/dev/a7m5-upm-state` 的 `factor_requests>=1` + `M5_UPM_FACTOR` 行验证 v69 修复；本轮 0 次不能记通过。
4. 每次仍按“先集中改完、再统一验收”执行；不得为了让序列前进而把未证命令伪成功（`9200011c` 已按此拒绝）。

## 6. 关键路径与命令

```sh
cd /home/choco/Downloads/20261009sony7c2/final/a7m5-qemu

# CP 模块 + host(O2/San) + 交叉编译 + 全部门禁
python3 -B source/services/cp-capid/build.py
python3 -B tests/cp-capid/test_build.py

# 统一批次：16 命令 / 28 载荷读回 / pytest / subtests
python3 -B tools/a7m5_batch.py build

# 一次原 AP 验收（约 4 分钟，失败自动保全 4 GiB RAM + 正常 QMP 退出）
python3 -B tools/a7m5_ui_accept.py
```

- 每次运行落在 `runtime/runs/ap-batch-vNN-YYYYMMDD-HHMMSS/`。
- RAM 读回脚本样例：`runtime/research/imaging-param-impl/main_v67_state.py`（改 `prechange-vNN` 与新模块 SHA 即可复用；会读 selector / imaging_params / 4022 / release / next_failure / queue 形状）。
- CP 诊断字符设备：`/dev/a7m5-cp-capid-state`（`cp-capid-initial-state.txt` 是它的一次读回）。

### 代码地图

| 文件 | 作用 |
|---|---|
| `source/services/cp-capid/core.c` | 路由、`deliver`、`queue_ready`、HDMI/ADF 处理 |
| `source/services/cp-capid/imaging.c` | 4022/4023/参数族/回滚/dirty/event-pending |
| `source/services/cp-capid/imaging_params.h` | **生成物**（187 命令/289 字段/285 槽），勿手改 |
| `runtime/research/imaging-batch-contracts/gen_table.py` | 上表的生成器（从 pinned JSON 机械生成，可复跑） |
| `source/services/cp-capid/selector.c` | 4037 26 槽本地模型 |
| `source/services/cp-capid/hdmi.c` | HDMI 对象图 + TC + 通用参数存储 |
| `source/services/cp-capid/device.c` | 参数校验、init 顺序、诊断输出 |
| `tests/cp-capid/*.h` | 各命令族 host 测试（含负例/回滚/重入/fork） |
| `tools/a7m5_ui_accept.py` | 原 AP 验收编排（含 preload 链与异常保全、`abort-trace.txt` 收集） |
| `source/bootstrap/abort-trace.c` | abort/assert 定位 DSO（仅 `A7M5_UI_TRACE_ABORT=1` 生效） |
| `runtime/research/appfw-abort-trace/resolve.py` | appFw 偏移 → 函数窗口/导入名/rodata 文案 |

## 7. 纪律（违反会污染项目证据）

- 写入必读回比对；失败必须留原始证据；**否定结论同样入档**。
- 只用 QMP `quit` 正常退出，`vm_signals_sent` 必须为空。
- 不得伪造 Sony 原值：本地资源一律标注 origin（如 `0x55535337`、`0x55414632`、`0x55434243`…），未知初值保持 unknown，不填 0 冒充。
- 不把 host/静态通过提升为「原 AP 已消费」「LCD 已出图」。
- 4 GiB RAM 转储按“SHA 已写入 `validation/` 或 `report/`”判据可清（已清 80 GB，见 `runtime/runs/RAM-PRUNE-20261108.json`）；`prechange-vNN`（约 2.6 MB/轮）永久保留。

## 8. 采纳过的关键判断（避免重复踩坑）

- `4037` 的 token 是 **message+4 的完整 u32**，`+8` 是 selector 索引（0..25），`+c=0xffffffff` 是 opaque、不被 handler 读。
- `4022/4023` 共享原 P 的 `+0x2fa`(clear) 与 `+0x927`(counter)，但**条件输入不同**，不能互相代入。
- imaging 参数族首版只允许“字段全部来自 message、call 只可能是 logger 0xb7a6548、无回边”的命令；专用 8 条 + `40b8/402a/40af` 必须从生成表中排除，否则会抢走它们的专用语义。
- `cp_record_prefix_bytes` 只认 8/12/24/32 会截断 4023 的 12B；现按 qid+opcode+精确长度放行，且 imaging 整体 `size<=40` 全量记录。
- 测试夹具 `message()` 需 40 B 余量，否则伪造 size header 会触发 ASan 越界（内核侧信任 transport 的 size）。
- HDMI 回复形状：`2500:(cmd|0x8000) / len12 / tag1 / 值 0`；`0127` 走通用本地存储并回读。
- **AP 侧 abort 必须用 `A7M5_UI_TRACE_ABORT=1` 的 `libm5-abort-trace.so` 取证据**：只读 PC/栈不行（前三轮的三处 appFw 地址都是返回地址，静态无法定位）。
- `convert_osal_err_to_model_err`（`appFw+0x3b18b48`）：`-1023..-1018 → 16..21`，其余 → 2；`07` 文本 `(error:%08x)` 就是它。
- `osal_snd_sync_msg` 到未注册同步队列返回 `-1020`；`osal_snd_msg`（async）则不要求有 consumer——两者不能互相代入。
- `0x809243d8` 是双向通道：kernel 侧由 `upm.ko` 同步服务，用户侧由 AP 注册回调接收 72B 通知。

## 9. 文档索引

- 批次时间线：`report/2026-11-06-a7m5-bringup/BATCH-HOME-MENU.md`（v60→v70 全记录，含失败与回退）
- abort 归因与 UPM 因子合同：`runtime/research/appfw-abort-trace/REPORT.md`（含 `resolve.py`、`resolved.json`、`asm/run_i.asm`）
- 机器账：`validation/batch-v62..v70-original-ap.json`（v63 的 RAM SHA 为清理时补算）
- 4022/4023 合同：`runtime/research/imaging-4022/{REPORT.md,compact-contract.json,verification.json,4023-MAIN-ANALYSIS.md}`
- 187 条参数族合同：`runtime/research/imaging-batch-contracts/{REPORT.md,compact-contract.json,verification.json,gen_table.py}`
- 4037 合同：`runtime/research/cp-4037/{tail-compact.json,verification.json}`、`runtime/research/cp-4037-helpers/{compact-contract.json,verify-result.json}`
- 每轮前像：`runtime/research/prechange-v61..v67/`（含该轮真实 `.ko`、源码、构建收据、验收脚本）
- 能力状态：`validation/status.json`（`bootstrap` 段记 CP 各项 true/false）
