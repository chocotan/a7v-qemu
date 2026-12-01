# 缩略图/XavcsMovieReader 审计（deepseek 子代理）

## 重要前提修正
- MprIf::ParseStillImage 等 632/642 个 API = 空桩 (mov w0,#0; ret)
- 缩略图读取器注册表 (0x420ee0-0x421800) = 死数据, 无代码引用
- 真正攻击面: XavcsMovieReader (0x150000-0x15a500)

## 发现 1: MakeInfoList 先写后查 [HIGH]
- 位置: 0x151804 (MakeInfoList 每样本回调)
- 缺陷: 容量检查在写入之后 (idx==capacity 时已写入 64B 才检测)
- 越界: 64/0x48/0x4B0 字节 (取决于具体 Make*Info)
- 内容: 文件可控的 sample[+0x10]/[+0x14]
- 触发: 样本数 > 表容量 (两个不同源的结构)
- 额外: calloc(count<<6) count=0xFFFFFFFF → 256GiB → NULL → memset(NULL) 崩

## 发现 2: 环形缓冲读入无容量校验 [HIGH]
- 位置: 0x152e10 (_read_stream_from_file)
- 缺陷: Fsys_Read 长度 = 容器声明的 sample_size
- RingBuffer::ConvertToBaseList (0x144da0) 不校验请求长度
- 触发: stsz 中 sample_size > ring buffer 容量
- 影响: 直接越界写文件内容到环外

## 与 mp4-tables 审计的交叉验证
- mp4-tables 说 "stsz sample_count 被钳制"
- 但 **sample_size (单个样本大小)** 的钳制状态需确认
- 如果只有 count 被钳制而 size 未钳制 → 发现 2 可达

## 阻塞项
- 上游 libXavcMp4 命名空间的 stsz 解析 → sample_size 是否有截断
- 需要追踪 MoviePresentationInfo 的产生代码

证据: /home/choco/.pie/subagents/01a1c9ed-816e-7760-b4d8-725b705738c0/2026-11-11T17-57-14-395Z_01a1cbc1-be1b-7760-b4d8-7299d32019fa.jsonl
