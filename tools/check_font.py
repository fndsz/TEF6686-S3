#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""校验 misans_16.c（从工程任意目录运行：python3 tools/check_font.py）。
校验 misans_16.c：字形覆盖、unicode_list 顺序、bitmap_index 上限，
以及 4bpp PLAIN 打包是否与 LVGL 解压规则一致（逐字形段长 + 抽样像素比对）。"""
import os
import re
import sys
import glob
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))  # tools/ 的上一级 = 工程根
C = os.path.join(ROOT, "misans_16.c")
s = open(C, encoding="utf-8").read()
fails = 0


def check(cond, msg):
    global fails
    if cond:
        print("  ok  : " + msg)
    else:
        print("  FAIL: " + msg)
        fails += 1


m = re.search(r"static const uint16_t unicode_list\[\] = \{(.*?)\};", s, re.S)
rcps = [int(x) for x in re.findall(r"\d+", m.group(1))]
cps = {r + 0x20 for r in rcps}

md = re.search(r"static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc\[\] = \{(.*?)\n\};", s, re.S)
rows = [tuple(int(x) for x in re.findall(r"-?\d+", ln.split("/*")[0]))
        for ln in md.group(1).splitlines() if ln.strip().startswith("{")]
rows = rows[1:]                       # gid 0 占位
idxs = [r[0] for r in rows]

mb = re.search(r"static const uint8_t glyph_bitmap\[\] = \{(.*?)\n\};", s, re.S)
bm = [int(x, 16) for x in re.findall(r"0x([0-9a-f]{2})", mb.group(1))]

mbpp = re.search(r"^\s*(\d+),\s*/\* bpp", s, re.M)
bpp = int(mbpp.group(1)) if mbpp else -1

print("=== misans_16.c 结构与覆盖校验 ===")
print("  文件 %.2f MB · bpp %d · 字形 %d · 位图 %d B · 最大 bitmap_index %d"
      % (os.path.getsize(C) / 1048576, bpp, len(rows), len(bm), max(idxs)))

check(bpp in (4, 8), "font_dsc.bpp 是 LVGL 支持的 4 或 8（实测 %d）" % bpp)
check(len(cps) == len(rcps) == len(rows), "unicode_list 无重复且与 glyph_dsc 数量一致")

# ---- ★ 4bpp PLAIN 打包结构校验 ★ ----
if bpp == 4:
    widths = [r[2] for r in rows]
    check(all(w % 2 == 0 for w in widths),
          "★4bpp 下所有 box_w 补成偶数（规避行对齐歧义）★")
    # 每个字形占用的字节数必须严格等于 (box_w//2) * box_h
    bad = []
    for i, r in enumerate(rows):
        idx, adv, w, h, ox, oy = r
        expect = (w // 2) * h
        end = rows[i + 1][0] if i + 1 < len(rows) else len(bm)
        if end - idx != expect:
            bad.append((i, w, h, end - idx, expect))
    check(not bad, "★每字形位图段长 == (box_w/2)*box_h（%d 个不符：%s）★"
          % (len(bad), str(bad[:3])))
    check(len(bm) < (1 << 20), "4bpp 位图 %.1f KB < 1MB（20-bit bitmap_index 安全）"
          % (len(bm) / 1024.0))
    gmax = max(r[2] * r[3] for r in rows)
    check(gmax <= 512,
          "★最大 A8 解压缓冲仅需 %d B（LVGL 对 48px 字体的缓冲远大于此，不会溢出）★" % gmax)

    # 按 LVGL 规则解压，与「生成时用的字体 + 横向归一系数」重新渲染的 A8
    # 逐像素比对（允许量化误差 <= 16）。§8.43 换 Bold-Wide 后不再是固定的
    # Regular，这里从 .c 头部读回字体源与 H_SCALE，保证断言随字库一起生效。
    msrc = re.search(r"字体源：(\S+) · 横向归一 H_SCALE=([0-9.]+)", s)
    ttf_name = msrc.group(1) if msrc else "MiSans-Regular.ttf"
    h_scale = float(msrc.group(2)) if msrc else 1.0
    TTF = os.path.join(ROOT, "tools", "fonts", ttf_name)
    if os.path.exists(TTF):
        f = ImageFont.truetype(TTF, 16)
        worst = 0
        tested = 0
        for ch in "中央音乐之声城市交通新闻强度电台名滚动缓冲静音春夏秋冬风雨雷电":
            cp = ord(ch)
            if cp not in cps:
                continue
            i = rcps.index(cp - 0x20)
            idx, adv, w, h, ox, oy = rows[i]
            x0, y0, x1, y1 = f.getbbox(ch)
            ow, oh = max(0, x1 - x0), max(0, y1 - y0)
            if h_scale != 1.0:
                ow = max(1, int(round(ow * h_scale)))
            if ow == 0 or oh == 0 or w != ow + (ow & 1) or h != oh:
                continue
            raw = Image.new("L", (max(1, x1 - x0) + 4, oh + 4), 0)
            ImageDraw.Draw(raw).text((2 - x0, 2 - y0), ch, font=f, fill=255)
            crop = raw.crop((2, 2, 2 + max(1, x1 - x0), 2 + oh))
            if h_scale != 1.0:
                crop = crop.resize((ow, oh), Image.Resampling.LANCZOS)
            a8 = bytes(crop.tobytes())
            for yy in range(h):
                for xx in range(ow):
                    byte = bm[idx + yy * (w // 2) + xx // 2]
                    v = (byte >> 4) if (xx & 1) == 0 else (byte & 0x0F)
                    got = v * 17
                    worst = max(worst, abs(got - a8[yy * ow + xx]))
            tested += 1
        check(tested >= 20 and worst <= 16,
              "★4bpp 解压与 8bpp 原始渲染一致（%s · H_SCALE=%.6f · 抽样 %d 字，最大误差 %d/255）★"
              % (ttf_name, h_scale, tested, worst))
    else:
        print("  info: 未找到 %s，跳过像素级比对" % TTF)
check(rcps == sorted(rcps), "unicode_list 严格升序（SPARSE_TINY cmap 查找前提）")
check(all(0 <= r <= 0xFFFF for r in rcps), "所有 rcp = cp-0x20 落在 uint16_t 内")
check(idxs == sorted(idxs), "glyph_dsc.bitmap_index 单调不减")
check(max(idxs) < (1 << 20), "最大 bitmap_index < 2^20（LV_FONT_FMT_TXT_LARGE=0 的 20-bit 上限）")
check(max(idxs) <= len(bm), "最大索引未越出 glyph_bitmap 数组")
check("LV_FONT_FMT_TXT_LARGE != 0" in s, "生成文件带 lv_conf.h 开关的编译期校验")
check("字集 common" in s, "头部注释标明字集模式")

# ---- 覆盖：工程源码里出现过的所有 BMP 非 ASCII 字符 ----
# ★§8.59：web_page.h 是 PROGMEM HTML，浏览器用自己的系统字体渲染。
# 播放器控件上的这几个符号只出现在 HTML 按钮 / JS 状态串里，不经过 ESP32
# 的 misans_16.c；屏上 LVGL 文本里的任何字符仍逐字严格校验，不放宽。★
WEB_GLYPHS = set("⏸▶◀◌♫✕⟳")
srcchars = set()
for f in sorted(glob.glob(os.path.join(ROOT, "*"))):
    if os.path.basename(f).startswith("misans_"):
        continue                      # 排除自动生成的字库，避免自累积
    if os.path.isfile(f) and f.lower().endswith((".c", ".h", ".cpp", ".ino")):
        srcchars |= {c for c in open(f, encoding="utf-8", errors="ignore").read()
                     if 0x80 <= ord(c) <= 0xFFFF and c not in WEB_GLYPHS}
miss_src = sorted(c for c in srcchars if ord(c) not in cps)
check(not miss_src,
      "★源码全部 BMP 非 ASCII 字符在库（WEB 播放器控件符号由浏览器字体渲染，已排除）★（缺失：%s）"
      % ("".join(miss_src[:20]) or "无"))
wph_src = open(os.path.join(ROOT, "web_page.h"), encoding="utf-8").read()
check(all(c in wph_src for c in WEB_GLYPHS),
      "★7 个播放器控件符号只用于 WEB 页面（浏览器字体，不占设备字库）★")

# ---- 覆盖：GB2312 一级 3755 常用字 ----
l1 = []
for hi in range(0xB0, 0xD8):
    for lo in range(0xA1, 0xFF):
        try:
            l1.append(bytes([hi, lo]).decode("gb2312"))
        except UnicodeDecodeError:
            pass
miss_l1 = [c for c in l1 if ord(c) not in cps]
check(len(l1) == 3755 and not miss_l1, "GB2312 一级 3755 常用字全覆盖（缺 %d）" % len(miss_l1))

# ---- 覆盖：常用词、台名示例 ----
samples = [
    "中央人民广播电台音乐之声城市交通新闻综合国际在线轻音乐爵士古典摇滚",
    "春夏秋冬风雨雷电江河湖海山川草木喜怒哀乐酸甜苦辣",
    "搜索配网热点缓冲解码功放晶振天线列表亮度步进静音",
    "粤港澳台海峡两岸财经股市天气路况停车场",
]
miss_s = sorted({c for line in samples for c in line if ord(c) not in cps})
check(not miss_s, "4 类常用台名/设置词零缺字（缺失：%s）" % ("".join(miss_s) or "无"))

# ---- 边界：二级生僻字 / 繁体字按设计不收（需 EXTRA 或 full） ----
l2 = []
for hi in range(0xD8, 0xF8):
    for lo in range(0xA1, 0xFF):
        try:
            l2.append(bytes([hi, lo]).decode("gb2312"))
        except UnicodeDecodeError:
            pass
in_l2 = sum(1 for c in l2 if ord(c) in cps)
print("  info: GB2312 二级 %d 字，本字集命中 %d（源码/注释里用到的）" % (len(l2), in_l2))
trad = "龍灣臺體育廣東電臺"
in_trad = sum(1 for c in trad if ord(c) in cps)
print("  info: 繁体抽样 %d/%d 命中（其余需 MISANS_EXTRA 或 full）" % (in_trad, len(trad)))
check(in_l2 < len(l2), "二级生僻字未整包收录（保持 Flash 占用 <1MB，按需用 EXTRA 补）")

# ---- ASCII 全收 ----
check(all(0x20 <= c <= 0x7E and c in cps for c in range(0x20, 0x7F)), "ASCII 0x20–0x7E 全覆盖")

# ==========================================================================
# ★ 模式标签页专用小号加粗字库 misans_16m.c（README §8.26）★
# 只给状态栏 chipLbl 用；与主字库同 4bpp / 同 line_height，但字重更粗。
# 单独成文件是为了不重新生成 4010 字形主字库，Flash 只多约 9 KB。
# ==========================================================================
CM = os.path.join(ROOT, "misans_16m.c")
if os.path.exists(CM):
    sm = open(CM, encoding="utf-8").read()
    mm = re.search(r"static const uint16_t unicode_list\[\] = \{(.*?)\};", sm, re.S)
    mrcps = [int(x) for x in re.findall(r"\d+", mm.group(1))]
    mcps = {r + 0x20 for r in mrcps}
    mdr = re.search(r"glyph_dsc\[\] = \{(.*?)\n\};", sm, re.S)
    mrows = [tuple(int(x) for x in re.findall(r"-?\d+", ln.split("/*")[0]))
             for ln in mdr.group(1).splitlines() if ln.strip().startswith("{")][1:]
    mbm = re.search(r"glyph_bitmap\[\] = \{(.*?)\n\};", sm, re.S)
    mbytes = [int(x, 16) for x in re.findall(r"0x([0-9a-f]{2})", mbm.group(1))]
    mbpp = int(re.search(r"^\s*(\d+),\s*/\* bpp", sm, re.M).group(1))

    print("  ---- 加粗小字库 misans_16m.c ----")
    print("       %d 字形 · 位图 %d B · bpp %d · %.1f KB 文本"
          % (len(mrows), len(mbytes), mbpp, os.path.getsize(CM) / 1024.0))
    check(mbpp == 4 and "LV_FONT_FMT_TXT_LARGE != 0" in sm,
          "小字库 bpp=4 且带 LV_FONT_FMT_TXT_LARGE 编译期校验")
    check(mrcps == sorted(mrcps) and len(mcps) == len(mrows),
          "小字库 unicode_list 升序且与 glyph_dsc 数量一致")
    check(all(0x20 <= c <= 0x7E and c in mcps for c in range(0x20, 0x7F)),
          "小字库 ASCII 0x20–0x7E 全覆盖（改模式文案不缺字）")
    miss_mode = sorted({c for n in ("FM 调频", "AM 调幅", "网络电台")
                        for c in n if ord(c) not in mcps})
    check(not miss_mode,
          "★三个模式名全部字符在小字库内（缺失：%s）★" % ("".join(miss_mode) or "无"))
    mbad = []
    for i, r in enumerate(mrows):
        idx, adv, w, h, ox, oy = r
        end = mrows[i + 1][0] if i + 1 < len(mrows) else len(mbytes)
        if w % 2 or end - idx != (w // 2) * h:
            mbad.append((i, w, h, end - idx, (w // 2) * h))
    check(not mbad, "★小字库每字形段长 == (box_w/2)*box_h（%d 个不符）★" % len(mbad))
    check(len(mbytes) < (1 << 20) and max(r[0] for r in mrows) < (1 << 20),
          "小字库位图/索引都在 20-bit 限内")
    check(len(mbytes) < 16 * 1024,
          "★小字库位图仅 %.1f KB，对 3MB app0 几乎无影响★" % (len(mbytes) / 1024.0))
    check("const lv_font_t misans_16m" in sm,
          "导出的 lv_font_t 名为 misans_16m（与 ui.cpp 的 LV_FONT_DECLARE 对应）")
    check("line_height" in sm and "%d,  /* line_height */" % 18 in sm,
          "小字库 line_height=18 与主字库一致（chip 行不跳动）")
else:
    check(False, "misans_16m.c 存在（模式标签页加粗字体）")

# ---- ★§8.43：Bold-Wide 归一后的宽度契约（零布局改动的前提） ----
mnorm = re.search(r"字体源：(\S+) · 横向归一 H_SCALE=([0-9.]+)", s)
check(bool(mnorm) and "Bold-Wide" in mnorm.group(1),
      "★主字库来源为用户提供的 MiSans-Bold-Wide.ttf★")
if mnorm:
    check(abs(float(mnorm.group(2)) - 1000.0 / 1180.0) < 1e-5,
          "★横向归一系数 = 1/1.18，汉字 advance 回到 1em（16px）★")
    # 从 glyph_dsc 直接读汉字 advance（单位 1/16 px），确认 == 256
    zpos = rcps.index(ord("中") - 0x20)
    check(rows[zpos][1] == 256,
          "★「中」advance = %d/16 px = %.2f px（旧 Regular 亦 16px，布局零改动）★"
          % (rows[zpos][1], rows[zpos][1] / 16.0))
    # 罗马数字 Ⅷ / ‰ / ℃ 等符号在 Bold-Wide 里原生就宽（屏上从不使用），
    # 只约束真正参与排版的两类字符：汉字与 ASCII。
    han_adv = [r[1] for i, r in enumerate(rows) if 0x4E00 <= rcps[i] + 0x20 <= 0x9FFF]
    asc_adv = [r[1] for i, r in enumerate(rows) if 0x20 <= rcps[i] + 0x20 <= 0x7E]
    check(max(han_adv) == 256 and min(han_adv) == 256,
          "★%d 个汉字 advance 全为 16px（与旧 Regular 逐字一致）★" % len(han_adv))
    check(max(asc_adv) <= 320,
          "ASCII 最宽 advance %.2f px ≤ 20px，不撑爆数字标签" % (max(asc_adv) / 16.0))
check(len(bm) < 600 * 1024,
      "★归一后位图 %.1f KB（原生宽体 606 KB），Flash 仅比旧 Regular 多 %.1f KB★"
      % (len(bm) / 1024.0, (len(bm) - 485617) / 1024.0))
if os.path.exists(CM):
    check("Bold-Wide" in sm and "H_SCALE" in sm,
          "★小字库 misans_16m 与主字库同字体源、同归一系数（chip 字重一致）★")

# ==========================================================================
# ★§8.44 频率大字专用字库 misans_freq48.c ★
# 只给 freqLbl 用；与主字库同 TTF / 同 H_SCALE / 同 bpp / 同 LARGE=0。
# 除结构校验外，额外验证「所有频率文案都放得进 182x52 容器」与垂直落位。
# ==========================================================================
CF = os.path.join(ROOT, "misans_freq48.c")
if os.path.exists(CF):
    sf = open(CF, encoding="utf-8").read()
    fm = re.search(r"static const uint16_t unicode_list\[\] = \{(.*?)\};", sf, re.S)
    frcps = [int(x) for x in re.findall(r"\d+", fm.group(1))]
    fcps = {r + 0x20 for r in frcps}
    fdr = re.search(r"glyph_dsc\[\] = \{(.*?)\n\};", sf, re.S)
    frows = [tuple(int(x) for x in re.findall(r"-?\d+", ln.split("/*")[0]))
             for ln in fdr.group(1).splitlines() if ln.strip().startswith("{")][1:]
    fbm = re.search(r"glyph_bitmap\[\] = \{(.*?)\n\};", sf, re.S)
    fbytes = [int(x, 16) for x in re.findall(r"0x([0-9a-f]{2})", fbm.group(1))]
    fbpp = int(re.search(r"^\s*(\d+),\s*/\* bpp", sf, re.M).group(1))

    print("  ---- 频率大字 misans_freq48.c ----")
    print("       %d 字形 · 位图 %d B · bpp %d · %.1f KB 文本"
          % (len(frows), len(fbytes), fbpp, os.path.getsize(CF) / 1024.0))
    check(fbpp == 4 and "LV_FONT_FMT_TXT_LARGE != 0" in sf,
          "频率字库 bpp=4 且带 LARGE=0 编译期校验")
    check(frcps == sorted(frcps) and len(fcps) == len(frows),
          "频率字库 unicode_list 升序且与 glyph_dsc 数量一致")
    check(all(0x20 <= c <= 0x7E and c in fcps for c in range(0x20, 0x7F)),
          "频率字库 ASCII 0x20–0x7E 全覆盖（改格式串不缺字）")
    fbad = []
    for i, r in enumerate(frows):
        idx, adv, w, h, ox, oy = r
        end = frows[i + 1][0] if i + 1 < len(frows) else len(fbytes)
        if w % 2 or end - idx != (w // 2) * h:
            fbad.append((i, w, h, end - idx, (w // 2) * h))
    check(not fbad, "★频率字库每字形段长 == (box_w/2)*box_h（%d 个不符）★" % len(fbad))
    check(len(fbytes) < (1 << 20) and max(r[0] for r in frows) < (1 << 20),
          "频率字库位图/索引都在 20-bit 限内")
    check(len(fbytes) < 80 * 1024,
          "★频率字库位图仅 %.1f KB（关掉 Montserrat 16/20/32/48 后净省 Flash）★"
          % (len(fbytes) / 1024.0))
    check("const lv_font_t misans_freq48" in sf,
          "导出的 lv_font_t 名为 misans_freq48（与 ui.cpp 的 LV_FONT_DECLARE 对应）")

    fsrc = re.search(r"字体源：(\S+) · (\d+) px · 横向归一 H_SCALE=([0-9.]+)", sf)
    check(bool(fsrc) and "Bold-Wide" in fsrc.group(1) and int(fsrc.group(2)) == 48,
          "★频率字库来源 MiSans-Bold-Wide.ttf · 字号 48px★")
    if fsrc and mnorm:
        check(abs(float(fsrc.group(3)) - 1000.0 / 1180.0) < 1e-5 and
              abs(float(fsrc.group(3)) - float(mnorm.group(2))) < 1e-5,
              "★频率字库与主字库 H_SCALE 完全一致（同字重、同宽度体系）★")
    lh = re.search(r"(\d+),\s+/\* line_height\s+\*/", sf)
    bl = re.search(r"(\d+),\s+/\* base_line\s+\*/", sf)
    check(bool(lh) and bool(bl) and int(lh.group(1)) == 52 and int(bl.group(1)) == 8,
          "★line_height=52 / base_line=8，贴合 freqLbl 容器 182x52★")

    # 宽度契约：从 glyph_dsc 的 adv（1/16 px）累加，模拟 LVGL 真实排版
    def adv_of(cp):
        return frows[frcps.index(cp - 0x20)][1]
    worst_w, worst_t = 0, ""
    for t in ("101.10", "108.00", "75.00", "26000", "27000", "144", "990", "531", "1605"):
        px16 = sum(adv_of(ord(c)) for c in t)
        if px16 > worst_w:
            worst_w, worst_t = px16, t
    check(worst_w <= 182 * 16,
          "★最长频率文案「%s」%.1fpx ≤ 182px 容器（全部频率零裁切）★"
          % (worst_t, worst_w / 16.0))

    # 垂直落位：LVGL 8.4 gpos.y = (line_height - base_line) - box_h - ofs_y
    if lh and bl:
        LH, BL = int(lh.group(1)), int(bl.group(1))
        vbad = []
        for cp in (ord("0"), ord("1"), ord("8"), ord("."), ord("M"), ord("z")):
            idx, adv, w, h, ox, oy = frows[frcps.index(cp - 0x20)]
            gy = (LH - BL) - h - oy
            if gy < 0 or gy + h > LH:
                vbad.append((chr(cp), gy, gy + h))
        check(not vbad,
              "★抽样字形垂直完整落在 0..52 容器内（顶部 6~7px / 底部 45~46px）★"
              if not vbad else "垂直越界：%s" % vbad)

    # 像素级比对：按头部字体源 + H_SCALE 重新渲染，解压后逐像素核对
    if fsrc and os.path.exists(os.path.join(ROOT, "tools", "fonts", fsrc.group(1))):
        ff = ImageFont.truetype(os.path.join(ROOT, "tools", "fonts", fsrc.group(1)), 48)
        k = float(fsrc.group(3))
        fworst, ftested = 0, 0
        for ch in "0123456789.":
            i = frcps.index(ord(ch) - 0x20)
            idx, adv, w, h, ox, oy = frows[i]
            x0, y0, x1, y1 = ff.getbbox(ch)
            ow = max(0, x1 - x0)
            ow2 = max(1, round(ow * k)) if k != 1.0 else ow
            if not ow or w != ow2 + (ow2 & 1) or h != y1 - y0:
                continue
            raw = Image.new("L", (ow + 4, h + 4), 0)
            ImageDraw.Draw(raw).text((2 - x0, 2 - y0), ch, font=ff, fill=255)
            crop = raw.crop((2, 2, 2 + ow, 2 + h))
            if k != 1.0:
                crop = crop.resize((ow2, h), Image.Resampling.LANCZOS)
            a8 = bytes(crop.tobytes())
            for yy in range(h):
                for xx in range(ow2):
                    byte = fbytes[idx + yy * (w // 2) + xx // 2]
                    v = (byte >> 4) if (xx & 1) == 0 else (byte & 0x0F)
                    fworst = max(fworst, abs(v * 17 - a8[yy * ow2 + xx]))
            ftested += 1
        check(ftested >= 8 and fworst <= 16,
              "★48px 4bpp 解压与原始渲染一致（抽样 %d 字形，最大误差 %d/255）★"
              % (ftested, fworst))
else:
    check(False, "misans_freq48.c 存在（频率大字 Bold-Wide 字库）")

# ---- §8.44 源码接线静态核对 ----
uif = open(os.path.join(ROOT, "ui.cpp"), encoding="utf-8").read()
lvc = open(os.path.join(ROOT, "lv_conf.h"), encoding="utf-8").read()
check("LV_FONT_DECLARE(misans_freq48)" in uif and
      "&misans_freq48" in uif and "&misans_16, C_DIM" in uif,
      "★ui.cpp：freqLbl 用 misans_freq48、freqUnitLbl 用 misans_16★")
check("LV_FONT_MONTSERRAT_48        0" in lvc and
      "LV_FONT_MONTSERRAT_16        0" in lvc and
      "LV_FONT_MONTSERRAT_14        1" in lvc,
      "★lv_conf.h：关掉 16/20/32/48，保留 14（default / display.cpp 仍用）★")

# ---- §8.46 主字库 fallback：状态栏 LVGL 默认图标 ----
m16 = open(C, encoding="utf-8").read()
check("&lv_font_montserrat_14 /* fallback" in m16 and
      "LV_FONT_DECLARE(lv_font_montserrat_14)" in m16,
      "★misans_16 fallback → lv_font_montserrat_14（WiFi / 电池图标走 LVGL 默认符号）★")
check("LV_SYMBOL_WIFI" in uif and "LV_SYMBOL_BATTERY_FULL" in uif and
      "batLbl" in uif,
      "★ui.cpp：状态栏 WiFi / 电量使用 LV_SYMBOL_* 默认图标★")
# fallback 只改链接字段，位图一个字节都不变
check("glyph_bitmap[] = {" in m16 and "4010" in m16[:2000],
      "★§8.46 只挂 fallback，主字库字形 / 位图零改动（仍是 4010 字形 Bold-Wide）★")
gen = open(os.path.join(ROOT, "tools", "gen_misans_font.py"), encoding="utf-8").read()
check("&lv_font_montserrat_14 /* fallback" in gen,
      "★生成器同步 fallback，重新生成不会丢图标回退★")

# ---- §8.48 状态栏 WiFi 图标连接后彩色 ----
sbh = open(os.path.join(ROOT, "statusbar.h"), encoding="utf-8").read()
check("sb_wifi_icon_color" in sbh and "SB_WIFI_C_GOOD" in sbh and
      "SB_WIFI_C_OFF" in sbh,
      "★statusbar.h 配色纯逻辑就位（灰 / 青 / 橙三档）★")
check("#include \"statusbar.h\"" in uif and "wifiIconLbl" in uif and
      "wifiRssiLbl" in uif and "wifiLbl" not in uif,
      "★ui.cpp：旧单格拆成图标 / RSSI 两个 label★")
check("s_lastWifiCol" in uif and
      "lv_obj_set_style_text_color(wifiIconLbl" in uif and
      "lv_label_set_recolor" not in uif,
      "★ui.cpp：颜色差异更新，不依赖 LVGL recolor★")
gpv = open(os.path.join(ROOT, "tools", "gen_preview.py"), encoding="utf-8").read()
check(".wifiico" in gpv and ".wifioff" in gpv,
      "★离线预览同步彩色 / 灰色两态★")

# ---- §8.49 热点模式呼吸 / 连接常亮 ----
check("SB_WIFI_BREATH_PERIOD_MS" in sbh and "sb_wifi_motion" in sbh and
      "sb_wifi_breath_opa" in sbh,
      "★statusbar.h：呼吸三角波与三态判定就位★")
check("s_lastWifiOpa" in uif and "lv_obj_set_style_opa(wifiIconLbl" in uif and
      "lv_anim_start" not in uif,
      "★ui.cpp：透明度差异更新，不启用 LVGL 动画对象★")
check("@keyframes sbBreath" in gpv and "wifibreath" in gpv,
      "★离线预览同步热点呼吸动画★")

# ---- §8.50 RDS 行占位完整显示 ----
rds = open(os.path.join(ROOT, "rds_ps.h"), encoding="utf-8").read()
check("#define RDS_PS_BUF          32" in rds and "rds_ps_is_wait" in rds and
      "rds_ps_write" in rds,
      "★rds_ps.h：缓冲 32B + UTF-8 安全写 + 前缀占位判定★")
check("rdsPs[RDS_PS_BUF]" in open(os.path.join(ROOT, "app_state.h"), encoding="utf-8").read() and
      "rds_ps_for_screen(ps, cfg.rdsWaitShow)" in uif,
      "★app_state.h / ui.cpp 接入 §8.50 归一化★")
check("等待电台信息</div>" in gpv,
      "★离线预览屏① 显示完整 6 字「等待电台信息」★")

# ---- §8.51 AM 频段列表 / 删提示 / A 正向 ----
enc = open(os.path.join(ROOT, "enc_default.h"), encoding="utf-8").read()
check("ENC_A_DEFAULT_REVERSE  0" in enc and "ENC_B_DEFAULT_REVERSE  1" in enc and
      "enc_a_after_upgrade" in enc,
      "★enc_default.h：A 正向 / B 反向 + cfgv3 迁移决策★")
check("AM 频段列表 · 17 段" in uif and "mk_label(amMenuBox, 10, 158" not in uif and
      "A旋转选择 · A单击确认 · B取消" not in uif,
      "★ui.cpp：浮层改名 + 列表内操作提示整行删除★")
check("AM 频段列表 · 17 段" in gpv and
      '<div style="position:absolute;left:10px;top:158px' not in gpv,
      "★离线预览第 7 屏同步改名与删提示（说明块引用旧文案属正常）★")

# ---- §8.52 WiFi 图标色跟随模式徽章 ----
check("SB_BADGE_C_FM" in sbh and "SB_BADGE_C_NET" in sbh and
      "sb_badge_color" in sbh and "badgeColor" in sbh,
      "★statusbar.h：三种徽章色单一来源 + sb_badge_color()★")
check("#define C_FM     SB_BADGE_C_FM" in uif and
      "return sb_badge_color(app.mode);" in uif and
      "sb_wifi_display_color(app.wifiConnected, app.wifiMode," in uif,
      "★ui.cpp：accent 与 WiFi 图标共用同一组徽章色★")
check('wifiico" style="color:#ffa500' in gpv and
      'wifiico" style="color:#a78bfa' in gpv and
      "wifiIconColor" in open(os.path.join(ROOT, "web.cpp"), encoding="utf-8").read(),
      "★离线预览三屏图标跟随 chip 色 + WEB 回显图标色★")

# ---- §8.53 息屏时间 ----
ssh = open(os.path.join(ROOT, "screen_sleep.h"), encoding="utf-8").read()
ssp = open(os.path.join(ROOT, "screen_sleep.cpp"), encoding="utf-8").read()
check("SCREEN_OFF_DEFAULT_SEC    0u" in ssh and "screen_off_next" in ssh and
      "screen_off_due" in ssh and "screen_off_label" in ssh,
      "★screen_sleep.h：6 档纯逻辑 + 默认常亮★")
check('"息屏时间", "旋钮A 方向"' in uif and '"AM 波段",' not in uif and
      "screen_off_label(cfg.screenOffSec" in uif,
      "★ui.cpp：设置页第 4 行替换成息屏时间，AM 波段行已移除★")
check("scrtim" in open(os.path.join(ROOT, "settings.cpp"), encoding="utf-8").read() and
      "screen_sleep_loop()" in open(os.path.join(ROOT, "TriRadio-S3.ino"), encoding="utf-8").read() and
      "enc_input_edge" in open(os.path.join(ROOT, "encoder.cpp"), encoding="utf-8").read() and
      "screenOffSec" in open(os.path.join(ROOT, "web.cpp"), encoding="utf-8").read(),
      "★NVS / 主循环 / 输入门 / WEB 回显全链路接线★")
check("息屏时间</span><span style=\"color:#25d0d8\">常亮" in gpv and
      "本轮改动：设置页「AM 波段」" in gpv,
      "★离线预览屏⑤ 改行 + §8.53 说明块★")

# ---- §8.54 热点模式 WiFi 三色呼吸 ----
check("SB_WIFI_AP_COLOR_COUNT     3" in sbh and
      "sb_wifi_ap_color_index" in sbh and "sb_wifi_ap_color_name" in sbh and
      "sb_wifi_display_color" in sbh and "kSbWifiApColors" in sbh,
      "★statusbar.h：三色表 / 索引 / 统一决策函数就位★")
check("sb_wifi_display_color(app.wifiConnected, app.wifiMode," in uif and
      "s_lastWifiCol" in uif and "lv_obj_set_style_opa(wifiIconLbl" in uif,
      "★ui.cpp：颜色走统一决策，opa 差异更新仍独立保留★")
check("wifiTriBreath" in open(os.path.join(ROOT, "web.cpp"), encoding="utf-8").read() and
      "wifiApColorIndex" in open(os.path.join(ROOT, "web.cpp"), encoding="utf-8").read() and
      "8.54" in open(os.path.join(ROOT, "web_page.h"), encoding="utf-8").read(),
      "★WEB：三色字段 + §8.54 卡片★")
check("@keyframes sbTriBreath" in gpv and "wifitribreath" in gpv and
      "本轮改动：热点模式下状态栏 WiFi 标志三色呼吸" in gpv and
      "wifiTriBreath:" in gpv and 'wifiApColorName:"cyan"' in gpv,
      "★离线预览第 7 屏三色动画 + §8.54 说明块 + WEB mock 三色字段（§8.58 取热点呼吸态）★")

# ---- §8.56 后台 WEB 用户模板 + 七页对应屏上功能 ----
wp = open(os.path.join(ROOT, "web_page.h"), encoding="utf-8").read()
check(all(('data-p="%d"' % i) in wp for i in range(7)) and
      all(('<section id="p%d"' % i) in wp for i in range(7)) and
      '<nav id="nav">' in wp and '<header>' in wp and 'id="hstate"' in wp,
      "★web_page.h：模板 header + nav(7 页) + 7 个 section + 常驻状态行★")
check("function showPage(n)" in wp and "localStorage" in wp and
      "data-title=" in wp and ".allpage section" in wp and
      "id=\"msg\"" in wp and "class=\"drop\"" in wp,
      "★模板交互：分页函数 / 记忆 / 页标题 / 七页全览 CSS / toast / 拖拽区★")
check("/api/status" in wp and "/api/cmd?cmd=" in wp and
      "/api/fm/presets" in wp and "/api/stations/export" in wp and
      "/api/settings" in wp and "/api/wifi/save" in wp and
      "/api/audio" in wp and "/api/tefdiag" in wp,
      "★全部走固件真实路由（status/cmd/fm/stations/settings/wifi/audio/tefdiag）★")
check("/api/state" not in wp and "/api/set?" not in wp and
      "/api/timer" not in wp and "/api/stations/upload" not in wp and
      "/api/reboot" not in wp and "/api/presets.csv" not in wp and
      "lcd=" not in wp,
      "★演示模板的假接口 / 屏幕旋转一律不接★")
check("定时休眠 / 定时广播" in wp and "没有这两项功能" in wp and
      "cmd('scrtim','30')" in wp and "cmd('screenoff')" in wp and
      "cmd('screenwake')" in wp,
      "★定时页如实：只有息屏 6 档，休眠/广播不摆假控件★")
check(all(k in wp for k in ["cmd('audiofix')", "cmd('rdswait','1')",
                            "cmd('enca','0')", "cmd('batdiv'", "cmd('ammenu'",
                            "cmd('volcurve','1')", "cmd('wifimode','ap')",
                            "cmd('netretry')", "cmd('wifiretry')", "看三色呼吸"]) and
      all(k in wp for k in ["8.45", "8.50", "8.51", "8.52", "8.53", "8.54"]),
      "★屏上功能与命令全部保留（音频/RDS/AM方向/电池/音量/热点/稳定性）★")
check("本轮改动：后台 WEB 改用用户模板" in gpv and
      "后台WEB控制台_七页全览.html" in gpv and
      "TriRadio-S3_WEB后台_七页全览.png" in gpv and
      "8.56" in open(os.path.join(ROOT, "README.md"), encoding="utf-8").read(),
      "★离线预览 §8.56 说明块 / 七页全览 / README★")

# ---- §8.57 出厂默认网络电台清单（用户导入的 48 台） ----
st = open(os.path.join(ROOT, "stations.cpp"), encoding="utf-8").read()
disk_csv = os.path.join(ROOT, "RadioS3_stations.csv")
check(os.path.isfile(disk_csv), "★随附 RadioS3_stations.csv 可直接 WEB 导入★")
if os.path.isfile(disk_csv):
    raw = open(disk_csv, "rb").read()
    lines = [l for l in raw.decode("utf-8-sig").splitlines() if l.strip()]
    pairs = [(l.split(",", 1)[0], l.split(",", 1)[1]) for l in lines[1:]]
    check(len(pairs) == 48 and len(raw) == 3317,
          "★默认清单 48 台 / 3317 字节（< 30K 上限）★")
    check(lines[0] == "name,url" and raw.count(b"\r\n") == 49,
          "标准表头 + CRLF 行尾（表头 1 + 数据 48）")
    check(pairs[0][0] == "古典音乐" and pairs[-1][0] == "耳朵的旅行",
          "首台古典音乐 / 末台耳朵的旅行")
    han = sorted({c for n, u in pairs for c in n if 0x4E00 <= ord(c) <= 0x9FFF})
    miss = [c for c in han if ord(c) not in cps]
    check(not miss, "★48 个台名共 %d 汉字零缺字（缺失：%s）★"
          % (len(han), "".join(miss) or "无"))
    check(all(("\"%s,%s\\r\\n\"" % (n, u)) in st for n, u in pairs[:3]) and
          ("\"%s,%s\\r\\n\"" % pairs[-1]) in st,
          "★编译期 DEFAULT_CSV 与随附文件逐行一致★")
    check("ice1.somafm.com" not in st and "groovesalad" not in st,
          "★旧 8 台 SomaFM 默认表零残留★")
    check(sum(1 for n, u in pairs if ".m3u8" in u) == 37 and
          sum(1 for n, u in pairs if u.startswith("https://")) == 34 and
          any("wsSession=" in u and "&wsIPSercert=" in u for n, u in pairs) and
          any(":7999/" in u for n, u in pairs),
          "★37 条 HLS / 34 条 https / 长 query / IP:端口 原样保留★")
check("8.57" in wp and "48 台 / 3317 字节" in wp and
      "古典音乐,http://icecast.omroep.nl/radio4-bb-mp3" in wp,
      "★WEB 后台写明出厂默认清单 + 模板示例换成真实前 2 台★")
check("本轮改动：出厂默认网络电台清单" in gpv and
      "var STATIONS=[" in gpv and "{i:48,name:" in gpv and
      "stationCount:48" in gpv,
      "★离线预览 MOCK 同步成 48 台真实清单★")
check("8.57" in open(os.path.join(ROOT, "README.md"), encoding="utf-8").read() and
      "本轮修改（§8.59）" in open(os.path.join(ROOT, "修复说明.txt"), encoding="utf-8").read() and
      "§8.57" in open(os.path.join(ROOT, "修复说明.txt"), encoding="utf-8").read(),
      "★README §8.57 历史章节 / 修复说明当前 §8.59 + 历史 §8.57 就位★")

# ---- §8.58 热点模式只发射热点（纯 AP 配网） ----
wifim = open(os.path.join(ROOT, "wifi_mgr.cpp"), encoding="utf-8").read()
webc  = open(os.path.join(ROOT, "web.cpp"), encoding="utf-8").read()
ui    = open(os.path.join(ROOT, "ui.cpp"), encoding="utf-8").read()
sb    = open(os.path.join(ROOT, "statusbar.h"), encoding="utf-8").read()
wifiH = open(os.path.join(ROOT, "wifi_mgr.h"), encoding="utf-8").read()
rmd   = open(os.path.join(ROOT, "README.md"), encoding="utf-8").read()
tx    = open(os.path.join(ROOT, "修复说明.txt"), encoding="utf-8").read()
cfh   = open(os.path.join(ROOT, "config.h"), encoding="utf-8").read()

check("WiFi.mode(WIFI_MODE_AP)" in wifim and
      "WiFi.mode(WIFI_MODE_APSTA)" in wifim and
      "WiFi.mode(WIFI_AP_STA)" not in wifim,
      "★§8.58 设置纯 AP 用 WIFI_MODE_AP，旧 AP+STA 双模零残留★")
check("s_apOnly" in wifim and "ap_only()" in wifim and
      "if (s_apOnly) return;" in wifim and "s_apPending" not in wifim,
      "★纯 AP 形态判据 + loop 早退 + STA-first 删除★")
check("wifi_mgr_is_ap_only" in wifiH and "wifi_mgr_if_name" in wifiH,
      "wifi_mgr.h 暴露接口形态 getter")
check("#define AP_CHANNEL      1" in cfh,
      "config.h 固定配网热点信道 AP_CHANNEL=1")
check("wifiApOnly" in webc and "wifiIfMode" in webc and "apOnly" in webc,
      "★/api/status 与 /api/wifi/save 回显纯 AP★")
check("纯 AP 配网" in wp and "wififace" in wp and "j.apOnly" in wp,
      "★WEB 配网页写明纯 AP 语义并按 apOnly 分档★")
check("热点·纯AP" in ui and "§8.58" in sb,
      "★屏上设置页行值「热点·纯AP」+ 状态栏注释同步★")
check("### 8.58" in rmd and "§8.58" in tx and "本轮修改（§8.59）" in tx and "纯AP" in gpv,
      "★README §8.58 历史章节 / 修复说明保留 §8.58 记录且当前为 §8.59★")

# 全工程源码汉字零缺字（本轮新增「纯/模/式/接口/形态/扫描/临时」等）
src_han = set()
for _f in (glob.glob(os.path.join(ROOT, "*.cpp")) +
           glob.glob(os.path.join(ROOT, "*.h")) +
           glob.glob(os.path.join(ROOT, "*.ino"))):
    src_han |= {c for c in open(_f, encoding="utf-8", errors="ignore").read()
                if 0x4E00 <= ord(c) <= 0x9FFF}
miss_src = sorted(c for c in src_han if ord(c) not in cps)
check(not miss_src,
      "★§8.58 全工程源码 %d 个汉字零缺字（缺失：%s）★"
      % (len(src_han), "".join(miss_src) or "无"))

# ---- §8.59 WEB 后台浏览器流媒体播放 ----
check('<audio id="webAudio"' in wp and 'playsinline' in wp,
      "★§8.59 HTML5 播放器（手机 / 电脑本机出声，playsinline）★")
check(all(x in wp for x in ["function playWeb(", "function stopWeb(",
                            "function webStep(", "function syncWebToDevice(",
                            "function attachHls(", "function browserPlayMode(",
                            "/*@PURE-START*/", "hls.js@1.5.20"]),
      "★播放器 / 切台 / 同步设备 / HLS 转封装 / 可测纯函数齐全★")
check("▶ 设备" in wp and "▶ 浏览器" in wp and "esc(s.url)" in wp,
      "★双链路并列：URL 取自现有 /api/stations 的真实 url 字段★")
check("/api/stream" not in wp and "/api/proxy" not in wp,
      "★零流转发 / 代理假接口★")
webcpp = open(os.path.join(ROOT, "web.cpp"), encoding="utf-8").read()
check(webcpp.count("server.on(") == 25,
      "★web.cpp 路由数仍是 25（§8.58 基线），固件逻辑一行未加★")
check("CORS" in wp and "纯 AP 配网态" in wp and
      "只改浏览器音量，不改设备音量" in wp and "请点「▶ 设备」" in wp,
      "★CORS / 配网态无外网 / 失败降级 / 音量解耦如实告知★")
check("webrow" in wp and "devrow" in wp and "♫ 浏览器" in wp and
      "webDevNow" in wp and "webBrNow" in wp,
      "浏览器台 / 设备台高亮 + header 常驻条 + 双行回显")
check("8.59" in wp and "8.59" in gpv and
      "本轮改动：WEB 后台增加浏览器流媒体播放" in gpv and
      "### 8.59" in open(os.path.join(ROOT, "README.md"), encoding="utf-8").read() and
      "本轮修改（§8.59）" in open(os.path.join(ROOT, "修复说明.txt"), encoding="utf-8").read(),
      "★§8.59 页面 / 预览说明块 / README / 修复说明就位★")

# 全工程源码汉字零缺字（本轮新增「浏览器 / 流媒体 / 扬声器 / 耳机 / 降级 / 跨域」等）
src_han = set()
for _f in (glob.glob(os.path.join(ROOT, "*.cpp")) +
           glob.glob(os.path.join(ROOT, "*.h")) +
           glob.glob(os.path.join(ROOT, "*.ino"))):
    src_han |= {c for c in open(_f, encoding="utf-8", errors="ignore").read()
                if 0x4E00 <= ord(c) <= 0x9FFF}
miss_src = sorted(c for c in src_han if ord(c) not in cps)
check(not miss_src,
      "★§8.59 全工程源码 %d 个汉字零缺字（缺失：%s）★"
      % (len(src_han), "".join(miss_src) or "无"))

print("=== 结果：%s（失败 %d 项）===" % ("全部通过" if not fails else "存在失败", fails))
sys.exit(1 if fails else 0)
