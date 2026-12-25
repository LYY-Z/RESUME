import re,glob,os,sys
root=sys.argv[1]
out=["# 长文档索引","","卡片没有覆盖的问题，按关键词在这里找到最相关的文件和节，再去读那一节。每行是：节标题（行号）。“小节”一行列出这一节下面的四级标题，同样带行号。","","读取时从行号开始往下读 80–150 行即可，不要整篇读。","","项目的原理追问优先看同名的 `_深挖.md`；系统设计题、故障排查题、估算取舍题看 `03_面试实战/10_场景设计与排查题.md`。",""]
for d in ["01_项目","02_基础知识","03_面试实战"]:
    for f in sorted(glob.glob(os.path.join(root,d,"*.md"))):
        rel=os.path.relpath(f,root).replace(os.sep,"/")
        out.append("## "+rel); out.append("")
        infence=False; sub=[]
        def flush():
            if sub:
                out.append("    - 小节："+"、".join(sub)); del sub[:]
        for i,l in enumerate(open(f,encoding="utf-8").read().splitlines(),1):
            if l.startswith("```"): infence=not infence
            if infence: continue
            m=re.match(r"^(##|###|####) (.+)",l)
            if not m or m.group(2)=="目录": continue
            t=m.group(2).strip()+"（"+str(i)+"）"
            if m.group(1)=="####": sub.append(t)
            else:
                flush(); out.append(("- " if m.group(1)=="##" else "  - ")+t)
        flush(); out.append("")
open(os.path.join(root,"04_快答","00_长文档索引.md"),"w",encoding="utf-8",newline="\n").write("\n".join(out))
print(len(out))
