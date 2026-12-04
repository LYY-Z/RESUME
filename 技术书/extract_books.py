#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
技术书 PDF 知识点提取程序
功能：
  1. 读取 技术书/ 目录下所有 PDF
  2. 提取书签目录（TOC）—— 反映章节结构，即知识点骨架
  3. 提取全文文本，按章节切分
  4. 输出每本书的：目录结构 + 章节字数统计 + 全文文本（供后续归纳）

输出目录：技术书/_extracted/
  - <书名>.toc.md      书签目录（知识点骨架）
  - <书名>.txt         全文纯文本
  - _汇总.md           所有书的目录骨架汇总（便于查漏补缺）
"""
import sys
import io
import re
from pathlib import Path

try:
    import fitz  # PyMuPDF
except ImportError:
    print("缺少 pymupdf，请先运行: python -m pip install pymupdf")
    sys.exit(1)

# 强制 UTF-8 输出
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding="utf-8")

BOOK_DIR = Path(r"f:\work\resume\技术书")
OUT_DIR = BOOK_DIR / "_extracted"


def clean(text: str) -> str:
    """清理文本：合并多余空白、去除页眉页脚式重复行噪声。"""
    lines = []
    for ln in text.splitlines():
        ln = ln.strip()
        if not ln:
            continue
        lines.append(ln)
    return "\n".join(lines)


def safe(text: str) -> str:
    """剔除代理对/不合法码位，避免 UTF-8 写入报错。"""
    return text.encode("utf-8", "replace").decode("utf-8", "replace")


def extract_book(pdf_path: Path):
    doc = fitz.open(pdf_path)
    name = pdf_path.stem
    page_count = doc.page_count

    # 1) 书签目录
    toc = doc.get_toc()  # [[level, title, page], ...]
    toc_lines = [f"# {name} — 目录骨架", "", f"> 共 {page_count} 页，书签 {len(toc)} 条", ""]
    if toc:
        for level, title, page in toc:
            indent = "  " * (max(level, 1) - 1)
            toc_lines.append(f"{indent}- {title.strip()}  (p{page})")
    else:
        toc_lines.append("（该 PDF 无书签目录，需从正文标题推断）")

    # 2) 全文文本
    full_text_parts = []
    for i in range(page_count):
        page = doc.load_page(i)
        txt = page.get_text("text")
        if txt.strip():
            full_text_parts.append(txt)
    full_text = clean("\n".join(full_text_parts))

    doc.close()
    return {
        "name": name,
        "page_count": page_count,
        "toc": toc,
        "toc_md": "\n".join(toc_lines),
        "full_text": full_text,
        "char_count": len(full_text),
    }


def main():
    OUT_DIR.mkdir(exist_ok=True)
    pdfs = sorted(BOOK_DIR.glob("*.pdf"))
    if not pdfs:
        print("未找到 PDF 文件")
        return

    summary = ["# 技术书知识点骨架汇总", "",
               "本文件由 extract_books.py 自动生成，汇总所有技术书的章节结构（书签目录），",
               "用于对照 02_面试准备 文档查漏补缺。", ""]

    for pdf in pdfs:
        print(f"处理：{pdf.name} ...", flush=True)
        try:
            info = extract_book(pdf)
        except Exception as e:
            print(f"  失败：{e}")
            summary.append(f"## {pdf.stem}\n\n（提取失败：{e}）\n")
            continue

        # 写单本 TOC
        (OUT_DIR / f"{info['name']}.toc.md").write_text(safe(info["toc_md"]), encoding="utf-8")
        # 写全文文本
        (OUT_DIR / f"{info['name']}.txt").write_text(safe(info["full_text"]), encoding="utf-8")

        print(f"  页数={info['page_count']} 书签={len(info['toc'])} 正文字符={info['char_count']:,}")

        # 汇总：只放一级/二级书签
        summary.append(f"## {info['name']}")
        summary.append(f"- 页数 {info['page_count']}，正文 {info['char_count']:,} 字符，书签 {len(info['toc'])} 条")
        if info["toc"]:
            top = [t for t in info["toc"] if t[0] <= 2]
            summary.append("")
            for level, title, page in top[:120]:
                indent = "  " * (max(level, 1) - 1)
                summary.append(f"{indent}- {title.strip()}")
        summary.append("")

    (OUT_DIR / "_汇总.md").write_text(safe("\n".join(summary)), encoding="utf-8")
    print(f"\n完成。输出目录：{OUT_DIR}")


if __name__ == "__main__":
    main()
