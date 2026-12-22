import re,glob,os,sys
root=sys.argv[1]
out=["# 长文档索引","","卡片没有覆盖的问题，按关键词在这里找到最相关的文件和节，再去读那一节。每行是：节标题（行号）。",""]
for d in ["01_项目","02_基础知识","03_面试实战"]:
    for f in sorted(glob.glob(os.path.join(root,d,"*.md"))):
        rel=os.path.relpath(f,root).replace(os.sep,"/")
        out.append("## "+rel); out.append("")
        infence=False
        for i,l in enumerate(open(f,encoding="utf-8").read().splitlines(),1):
            if l.startswith("```"): infence=not infence
            if infence: continue
            m=re.match(r"^(##|###) (.+)",l)
            if m and m.group(2)!="目录":
                out.append(("- " if m.group(1)=="##" else "  - ")+m.group(2).strip()+"（"+str(i)+"）")
        out.append("")
open(os.path.join(root,"04_快答","00_长文档索引.md"),"w",encoding="utf-8",newline="\n").write("\n".join(out))
print(len(out))
