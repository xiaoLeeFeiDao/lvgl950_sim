#!/usr/bin/env python
# -*- coding: utf-8 -*-
"""
扫描 LVGL 官方 examples，生成 learn/lv_learn_index.c / .h（章节 + 条目 + 函数指针表）。

用法：
    python tools\gen_learn_index.py
    python tools\gen_learn_index.py --lvgl D:\code\lvgl-9.5.0

规则：
- 只看 examples/**/*.c，跳过 arduino / porting（那俩是模板/Arduino 专用，编不过也跑不了）
- 函数定义形如 `void lv_example_xxx_1(void)`
- 定义之前出现过 LV_USE_xxx 之类的开关，且本工程 lv_conf.h 里是 0 / 没定义 -> 这个例子跳过（否则链接会缺符号）
- 章节 = examples 下一级目录（widgets / layouts / libs / others 再细到子目录）
"""

import os
import re
import sys
import argparse

SKIP_DIRS = {"arduino", "porting", "assets"}

# 章节目录 -> 中文名
GROUPS = [
    ("get_started", "入门"),
    ("styles", "样式"),
    ("event", "事件"),
    ("layouts", "布局"),
    ("anim", "动画"),
    ("grad", "渐变"),
    ("scroll", "滚动"),
    ("widgets", "控件"),
    ("libs", "库"),
    ("others", "其它"),
    ("porting", "移植"),
    ("demos", "演示"),
]
GROUP_ORDER = {g: i for i, (g, _) in enumerate(GROUPS)}
GROUP_ZH = dict(GROUPS)

FUNC_RE = re.compile(r"^\s*void\s+(lv_example_[A-Za-z0-9_]+)\s*\(\s*void\s*\)", re.M)
MACRO_RE = re.compile(r"^[ \t]*#define[ \t]+(LV_[A-Z0-9_]+)[ \t]+(\d+)\b", re.M)

DEMOS = [
    ("lv_demo_widgets", "widgets", "lv_demo_widgets()", "整套控件展示（仪表盘/商城/分析）"),
    ("lv_demo_music", "music", "lv_demo_music()", "音乐播放器界面"),
    ("lv_demo_benchmark", "benchmark", "lv_demo_benchmark()", "渲染性能跑分"),
    ("lv_demo_stress", "stress", "lv_demo_stress()", "压力测试，疯狂刷控件"),
]


def load_macros(lv_conf_path):
    with open(lv_conf_path, encoding="utf-8", errors="ignore") as f:
        txt = f.read()
    macros = {}
    for name, val in MACRO_RE.findall(txt):
        macros[name] = int(val)
    return macros


def guard_ok(src, macros):
    """粗略判断：定义之前出现的 LV_USE_xxx 开关是否都为 1"""
    lines = src.splitlines()
    seen = set()
    for ln in lines:
        m = FUNC_RE.match(ln)
        if m:
            break
        if ln.lstrip().startswith("#if") or ln.lstrip().startswith("#elif"):
            seen.update(re.findall(r"LV_[A-Z0-9_]+", ln))
    bad = []
    for name in sorted(seen):
        if not name.startswith("LV_USE_") and name not in ("LV_BUILD_EXAMPLES",):
            continue
        if name == "LV_BUILD_EXAMPLES":
            continue
        if macros.get(name, 0) == 0:
            bad.append(name)
    return (not bad), bad


def c_chunks(text, width=900):
    """把文本切成若干 C 字符串字面量（每个 <= width 字符），拼起来就是原文"""
    pieces = []
    buf = []

    def esc(s):
        out = []
        for ch in s:
            o = ord(ch)
            if ch == "\\":
                out.append("\\\\")
            elif ch == '"':
                out.append('\\"')
            elif ch == "\n":
                out.append("\\n")
            elif ch == "\t":
                out.append("\\t")
            elif ch == "\r":
                pass
            elif 32 <= o < 127:
                out.append(ch)
            else:
                out.append(" ")
        return "".join(out)

    cur = ""
    for line in text.splitlines(True):
        line = esc(line)
        if len(cur) + len(line) > width:
            pieces.append(cur)
            cur = ""
        if len(line) > width:
            while len(line) > width:
                pieces.append(line[:width])
                line = line[width:]
        cur += line
    if cur:
        pieces.append(cur)
    return pieces


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--lvgl", default=r"D:\code\lvgl-9.5.0")
    ap.add_argument("--out", default=None)
    args = ap.parse_args()

    proj = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out_dir = args.out or os.path.join(proj, "learn")
    lvgl = args.lvgl
    ex_root = os.path.join(lvgl, "examples")
    macros = load_macros(os.path.join(proj, "lv_conf.h"))

    entries = []   # (func, dir, file)
    skipped = []
    for dirpath, dirnames, filenames in os.walk(ex_root):
        rel = os.path.relpath(dirpath, ex_root).replace("\\", "/")
        if rel == ".":
            rel = ""
        if rel.split("/")[0] in SKIP_DIRS:
            continue
        for fn in sorted(filenames):
            if not fn.endswith(".c"):
                continue
            path = os.path.join(dirpath, fn)
            with open(path, encoding="utf-8", errors="ignore") as f:
                src = f.read()
            ok, bad = guard_ok(src, macros)
            funcs = FUNC_RE.findall(src)
            if not funcs:
                continue
            if not ok:
                skipped.append((rel + "/" + fn, bad))
                continue
            for fx in funcs:
                entries.append((fx, rel, fn))

    # 手工黑名单：链接期发现没定义的函数（tools/exclude.txt，一行一个，允许注释）
    excl_path = os.path.join(proj, "tools", "exclude.txt")
    excl = set()
    if os.path.exists(excl_path):
        with open(excl_path, encoding="utf-8") as f:
            for ln in f:
                ln = ln.strip()
                if ln and not ln.startswith("#"):
                    excl.add(ln)

    # 去重 + 排序
    uniq = {}
    for fx, d, fn in entries:
        if fx in excl:
            continue
        uniq.setdefault(fx, (fx, d, fn))
    entries = [uniq[k] for k in sorted(uniq, key=lambda k: (GROUP_ORDER.get(uniq[k][1].split("/")[0], 99), uniq[k][1], k))]

    # 分章
    chapters = []
    cur = None
    for i, (fx, d, fn) in enumerate(entries):
        if cur is None or cur["key"] != d:
            top = d.split("/")[0]
            zh = GROUP_ZH.get(top, top)
            name = zh if d == top else (zh + "·" + d.split("/", 1)[1])
            cur = {"key": d, "name": name, "ascii": d, "first": i, "count": 0}
            chapters.append(cur)
        cur["count"] += 1

    # demos 作为最后一章
    demo_first = len(entries)
    for fx, d, label, desc in DEMOS:
        entries.append((fx, "demos/" + d, "demos/" + d))
    chapters.append({"key": "demos", "name": "演示 demos", "ascii": "demos",
                     "first": demo_first, "count": len(DEMOS)})

    # ---------- 生成 .h ----------
    h = os.path.join(out_dir, "lv_learn_index.h")
    with open(h, "w", encoding="utf-8") as f:
        f.write("""/* 自动生成，别手改：python tools\\gen_learn_index.py */
#ifndef LV_LEARN_INDEX_H
#define LV_LEARN_INDEX_H

#include <stdint.h>

typedef struct {
    const char * func;   /* 示例函数名，如 lv_example_arc_1 */
    const char * dir;    /* 源码目录（相对 lvgl/examples） */
    const char * file;   /* 建议打开的源文件名 */
} learn_example_t;

typedef struct {
    const char * name;       /* 中文章节名，如 "控件·arc" */
    const char * name_ascii; /* 没中文字体时的备选，如 "widgets/arc" */
    uint16_t first;          /* 本章第一条在 lv_learn_examples 里的下标 */
    uint16_t count;
} learn_chapter_t;

extern const learn_example_t lv_learn_examples[];
extern const int lv_learn_example_count;
extern const learn_chapter_t lv_learn_chapters[];
extern const int lv_learn_chapter_count;

/* 按索引真正调一次那个示例（内部是函数指针表） */
void lv_learn_call(int index);
/* 按函数名找下标，找不到返回 -1 */
int lv_learn_find(const char * func);

#endif
""")

    # ---------- 生成 .c ----------
    c = os.path.join(out_dir, "lv_learn_index.c")
    with open(c, "w", encoding="utf-8") as f:
        f.write('/* 自动生成，别手改：python tools\\gen_learn_index.py */\n')
        f.write('#include "lv_learn_index.h"\n#include <string.h>\n\n')
        for fx, d, fn in entries:
            f.write("void %s(void);\n" % fx)
        f.write("\nconst learn_example_t lv_learn_examples[] = {\n")
        for fx, d, fn in entries:
            f.write('    {"%s", "%s", "%s"},\n' % (fx, d, fn))
        f.write("};\nconst int lv_learn_example_count = (int)(sizeof(lv_learn_examples) / sizeof(lv_learn_examples[0]));\n\n")

        f.write("const learn_chapter_t lv_learn_chapters[] = {\n")
        for ch in chapters:
            f.write('    {"%s", "%s", %d, %d},\n' % (ch["name"], ch["ascii"], ch["first"], ch["count"]))
        f.write("};\nconst int lv_learn_chapter_count = (int)(sizeof(lv_learn_chapters) / sizeof(lv_learn_chapters[0]));\n\n")

        f.write("static void (*const s_calls[])(void) = {\n")
        for fx, d, fn in entries:
            f.write("    %s,\n" % fx)
        f.write("};\n\nvoid lv_learn_call(int index)\n{\n")
        f.write("    if(index < 0 || index >= lv_learn_example_count) return;\n    s_calls[index]();\n}\n\n")
        f.write("int lv_learn_find(const char * func)\n{\n    int i;\n")
        f.write("    for(i = 0; i < lv_learn_example_count; i++) {\n")
        f.write("        if(strcmp(lv_learn_examples[i].func, func) == 0) return i;\n    }\n    return -1;\n}\n")

    print("examples: %d, chapters: %d" % (len(entries), len(chapters)))

    # ---------- 生成源码表 lv_learn_src.c / .h ----------
    # 每个示例把它所在 .c 文件整份嵌进去（同一个文件只存一份），
    # 模拟器里点“源码”就能直接读，不用来回切编辑器。
    texts = []          # 唯一文件正文
    text_index = {}
    paths = []          # 每个示例对应的显示路径
    mapping = []        # 示例下标 -> texts 下标（-1 表示没有，比如 demos）
    for fx, d, fn in entries:
        cand = os.path.join(ex_root, d, fn)
        if os.path.isfile(cand):
            key = os.path.normcase(cand)
            if key not in text_index:
                with open(cand, encoding="utf-8", errors="ignore") as f:
                    texts.append((d + "/" + fn, f.read()))
                text_index[key] = len(texts) - 1
            mapping.append(text_index[key])
            paths.append("lvgl/examples/" + d + "/" + fn)
        else:
            mapping.append(-1)
            paths.append("lvgl/" + (d if fn.startswith("demos") else d + "/" + fn))

    sh = os.path.join(out_dir, "lv_learn_src.h")
    with open(sh, "w", encoding="utf-8") as f:
        f.write("""/* 自动生成，别手改：python tools\\gen_learn_index.py */
#ifndef LV_LEARN_SRC_H
#define LV_LEARN_SRC_H

/* 第 index 个示例的源码正文；没有的话返回 NULL */
const char * lv_learn_src_text(int index);
/* 第 index 个示例的源码路径（相对工程根），方便去编辑器对照 */
const char * lv_learn_src_path(int index);
/* 一共嵌了多少份源文件 */
int lv_learn_src_file_count(void);

#endif
""")

    sc = os.path.join(out_dir, "lv_learn_src.c")
    with open(sc, "w", encoding="utf-8") as f:
        f.write('/* 自动生成，别手改：python tools\\gen_learn_index.py */\n')
        f.write('#include "lv_learn_src.h"\n#include <stddef.h>\n\n')
        f.write("/* 源文件正文表：同一个文件只存一份 */\nstatic const char * const s_text[] = {\n")
        for i, (name, txt) in enumerate(texts):
            f.write("/* %d: %s */\n" % (i, name))
            for piece in c_chunks(txt):
                f.write('    "%s"\n' % piece)
            f.write("    ,\n")
        f.write("};\n\n")
        f.write("static const short s_map[] = {\n    ")
        f.write(", ".join(str(v) for v in mapping))
        f.write("\n};\n\n")
        f.write("static const char * const s_path[] = {\n")
        for p in paths:
            f.write('    "%s",\n' % p.replace("\\", "/"))
        f.write("};\n\n")
        f.write("""const char * lv_learn_src_text(int index)
{
    if(index < 0 || index >= (int)sizeof(s_map) / (int)sizeof(s_map[0])) return NULL;
    if(s_map[index] < 0) return NULL;
    return s_text[s_map[index]];
}

const char * lv_learn_src_path(int index)
{
    if(index < 0 || index >= (int)sizeof(s_path) / (int)sizeof(s_path[0])) return NULL;
    return s_path[index];
}

int lv_learn_src_file_count(void)
{
    return (int)(sizeof(s_text) / sizeof(s_text[0]));
}
""")
    print("src files embedded: %d" % len(texts))

    if skipped:
        print("skipped %d files (开关关着):" % len(skipped))
        for s, why in skipped[:20]:
            print("  -", s, why)


if __name__ == "__main__":
    main()
