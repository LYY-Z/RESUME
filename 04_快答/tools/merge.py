import glob,os,sys
root=sys.argv[1]; q=os.path.join(root,"04_快答")
def rd(p): return open(p,encoding="utf-8").read().strip()
for ver,resume,p3 in [("新简历","简历.md","P3_开鸿_新简历.md"),("旧简历","简历_旧版.md","P3_开鸿_旧简历.md")]:
    parts=[rd(os.path.join(q,"00_面试助手指令.md")),"> 本文件是【"+ver+"】合并版，资料已全部在下面，无需再读其它文件。","# 简历（"+ver+"）\n\n"+rd(os.path.join(root,"00_简历",resume))]
    fs=sorted(glob.glob(os.path.join(q,"[PBH]*.md")))
    fs=[f for f in fs if not os.path.basename(f).startswith("P3_") or os.path.basename(f)==p3]
    cs=sorted(glob.glob(os.path.join(q,"C_"+ver+"_*.md")))
    fs=cs+fs
    parts+= [rd(f) for f in fs]
    out=os.path.join(q,"合并_"+ver+".md")
    open(out,"w",encoding="utf-8",newline="\n").write("\n\n---\n\n".join(parts)+"\n")
    t=open(out,encoding="utf-8").read(); print(ver,len(fs),"files",t.count("\n"),"lines",len(t),"chars")
