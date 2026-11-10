# VDF041d 标量与0118完整原取值域

2026-11-10。`022208` 已原生消费fullsync前784B更新并由后继8B原事务推进1→4/flag0→1；首帧后继被原VDF **`200d:041d`** 拒绝阻塞。完整请求10B `0d201d040a0001800000`，源 `81cf614d`；原栈 `3a72318←3a7b870←3a54860←3a443f8`，在 `infra_wrapper_bb.cpp:1033` 的真实send/wait检查断言。并行原0118请求22B `0d201801160001800301000000000000000000000200` 的byte20=2又被旧parser过窄域拒绝，形成1105异步send断言。两项集中修复，不补空ACK或改原assert。

## 041d原合同

原 `app+3a7b808..3a7b8a0` 读取输入首u8，构10B `200d/041d/len10/8001/value/tail0`，通过原 `3a72188` 等待独立12B回复；响应+8交原error converter `3a707d8`。不能把send0当完成。

原CP固定SHA `c9d3a351f761ca1e99f8b2262a96eec61fe2635ac9fd0bee499417f84f92ac99`：

- 原命令表 `b9e06ec` 精确8B `1d0400009324110b`，目标Thumb `b112492`。
- `b112496 LDRB R2,[R0,#8]` → `b1124a4 STR.W R2,[R0,#4f4]`，root由MOVW/MOVT构成 `cd5ec10`。是完整零扩展u32状态写入，不凭当前请求0缩域。
- 原路由高表041d条目保持class8，实际typed dispatch event55。已保存 `ae4087a` 相对halfword表及event55目标 `ae40960`，不把表字节当指令。
- 原event55消费者 `ae3faba..fac4` 调 `b115b9a`；该函数构原 `200d:141d/len12/8001/result` 并用原 `b114782` 源队列发表，原request仍由receiver free。原12B writer不是模拟器杜撰。

有限模型追加slot24 `DC_CONTROL_041D`，原slots0..23不移动；接收任意u8/value+tail0，保存完整u32与2B payload，真实独立readback后按既有queue/allocate/source/send/requestfree/rollback/uncertain路径产生12B完成。只验证自持控制内存和消息消费，不宣称物理TC策略、ASIC或frame完成。

## 0118 byte20为何允许2

原 `3a7d8a8` 的请求始于SP+40，byte20为SP+54。原 `3a7da80 LDR W0,[X19,#24]` / `3a7da84 CMP W0,#2` / `3a7da88 B.NE ...`，为2时原分支跳到 `3a7da70 STRB W0,[SP,#54]`。其它已证分支写0/1，故source域为0/1/2，不能只因为旧boot只见1就永久限0/1。

原CP deserializer `b111fde` 在mask bit1作用下 `b11203e LDRB R1,[R0,#14]`，`b11204e STR.W R1,[R4,#4e4]` 存完整word。此次只将parser byte20上限扩到2，原header/长度、其它字段及所有权不放宽。新增host对byte20的256值逐一验证0/1/2通过、3..255拒绝。

## 验证与失败

本批source核验接入正式 `evidence.py`：原AP/CP全SHA、041d producer/deserializer/命令表/event55消费/独立回复窗口及machine pins，0118 byte20原分支/存储指令全绑定。

第一次host自检因原 `DC_SLOTS==24` 的catalog断言未更新而拒绝；保留 `display041d-build-v1.log` 和原1158 stderr。修25且原旧slot索引不变后，display完整O2、ASan/UBSan、AArch64 core与原kernel module通过，模块SHA `75391445e63c8ac2e6d9ffdf727c2c23630ae60177479d3a42da054a668bea18`。后继CP集成自检再发现reply总数13的旧假设与将所有高slot当geometry依赖的测试：现14、041d独立标量不依赖framebuffer；原失败完整保留，修正后只重跑受影响CP构建。

原CP/AP、最终LCD/主页/MENU仍按后继实际验收计账。旧 `022208` 为原断言失败，owner2068501正常QMP quit/rc0/无VM信号/已退出，原RAM/原LCD/原错误保留，不回填。
