#!/usr/bin/env python3
"""反汇编 libmpr.so 指定地址, 自动把 bl 目标解析为 PLT 符号名。复用 work/a7m5-raw/plt.json。"""
import sys, json, subprocess
plt = json.load(open('work/a7m5-raw/plt.json'))
a = sys.argv[1]; n = sys.argv[2] if len(sys.argv) > 2 else '0x200'
out = subprocess.run(['python3', 'work/a7m5-raw/d.py', a, n], capture_output=True, text=True).stdout
for line in out.splitlines():
    parts = line.split(None, 2)
    if len(parts) == 3 and parts[1] in ('bl', 'b') and parts[2].startswith('#0x'):
        t = parts[2][1:]
        if t in plt:
            line += '   ; ' + plt[t]
    print(line)
