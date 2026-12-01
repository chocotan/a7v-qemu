# 本次独立复核范围

授权来自当前用户：自有设备授权研究，只读分析，可运行 Python/Capstone/Unicorn；独立复核 K1/K2/K3，不再委派。

输入为原始 libmpr.so、用户指定的 /tmp 三份既有反编译缓存，以及 m5card 的既有文档、脚本、DATABASE.BIN。补充只读查看原始 runtime 内 appFw.so 和 libInfraRemote.so 的 flushDB 导入及直接调用位置，未改这些文件。

允许本机内存中的指令模拟及在本目录保存报告、脚本和小型日志。未调用真实设备，未写卡，未运行原项目的写侧利用链，未修改原 README、生成器或 DATABASE.BIN。模拟截止于标志比较、Update 准备分支；没有执行 Update 写转换或目标命令。

network_profile: offline。无网络请求、无服务、无新增依赖、无后续委派。
