# -*- coding: utf-8 -*-
import re, sys, unicodedata
from pathlib import Path

def slug(t):
    # 对齐用户实际渲染器(GitHub/Markdown Preview Enhanced/Obsidian 类)：
    # 保留字母/数字(Nd)/下划线/连字符，空格转连字符，其余丢弃；
    # 再把连续连字符折叠为单个并裁剪首尾连字符。
    out = []
    for c in t.strip().lower():
        if c == " ":
            out.append("-")
        elif c in "-_":
            out.append(c)
        else:
            cat = unicodedata.category(c)
            if cat[0] == "L" or cat == "Nd":
                out.append(c)
    s = "".join(out)
    return re.sub(r"-+", "-", s).strip("-")

ROOT = Path(r"f:\work\resume")
targets = sys.argv[1:] if len(sys.argv) > 1 else []
fence = "`" * 3
bad_total = 0
for f in targets:
    p = ROOT / f
    lines = p.read_text(encoding="utf-8").split("\n")
    # 按文档顺序构建锚点集合，并对同名标题做 github-slugger 的 -1/-2 去重
    real = set(); counts = {}; inc = False
    for ln in lines:
        if ln.lstrip().startswith(fence): inc = not inc; continue
        if inc: continue
        m = re.match(r"^(#{1,6})\s+(.*)", ln)
        if m:
            base = slug(m.group(2).strip())
            n = counts.get(base, 0)
            real.add(base if n == 0 else f"{base}-{n}")
            counts[base] = n + 1
    bad = []; inc = False
    for ln in lines:
        if ln.lstrip().startswith(fence): inc = not inc; continue
        if inc: continue
        for disp, anc in re.findall(r"\[([^\]]+)\]\(#([^)]+)\)", ln):
            if anc.lower() not in real: bad.append(anc)
    bad_total += len(bad)
    print(f, "失配:", bad if bad else "无 OK")
print("===", "全部命中 OK" if bad_total == 0 else f"共{bad_total}处失配")
