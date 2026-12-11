#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
TriRadio-S3 · 生成「模式标签页专用」小号加粗字体 misans_16m.c
--------------------------------------------------------------------------
需求：状态栏左上角那个随模式切换的 chip（FM 调频 / AM 调幅 / 网络电台）
文字居中并「适当加粗」。主字库 misans_16 是 MiSans-Regular，只有 Regular
一个字重；为整包换成 Medium 会重新生成 4010 字形、把刚压到 93% 的
Flash 又撑回去，完全不划算。

所以这里只做一个**独立的小字体**：
  · 字符 = ASCII 0x20..0x7E + 三个模式名用到的全部汉字（约 102 个字形）
  · 4bpp PLAIN，与主字库同格式、同 20-bit bitmap_index 约定
  · 位图约 10 KB，`misans_16.c` 一个字节都不用改
  · lv_font_t 名字 misans_16m，ui.cpp 里 LV_FONT_DECLARE 后仅 chipLbl 使用

字重来源（按优先级自动选）：
  1) MISANS_MEDIUM_TTF 环境变量
  2) tools/fonts/MiSans-Medium.ttf
  3) 常见系统路径 /usr/share/fonts/truetype/misans/MiSans-Medium.ttf
  4) 都没有 → 回退 MiSans-Regular + Pillow stroke_width=1 描边模拟
     （视觉接近 Medium，仍明显比 Regular 粗；生成的 .c 头部会注明用了哪种）

用法：
    python3 tools/gen_misans_medium.py
    MISANS_MEDIUM_TTF=/path/MiSans-Medium.ttf python3 tools/gen_misans_medium.py
"""
import os
import sys
import re
import glob
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "misans_16m.c")
PREVIEW = os.path.join(ROOT, "preview", "字体加粗对比.png")
REGULAR = os.environ.get("MISANS_TTF",
                         os.path.join(ROOT, "tools/fonts/MiSans-Regular.ttf"))
SIZE = 16
BPP = 4
LINE_HEIGHT = 18          # 与主字库 misans_16 完全一致，保证 chip 行不跳动
BASE_LINE = 4
RANGE_START = 0x20
RANGE_LEN = 0xFFE0

# ★§8.43：与主字库一致，优先用用户提供的 MiSans-Bold-Wide.ttf，
# 并把 1.18em 宽体横向归一到 1em（84 chip 容器按 1em 排版）。
# MISANS_H_SCALE=1 可关掉归一拿到原生宽体。
_WIDE_SCALE = 1000.0 / 1180.0
_hs = os.environ.get("MISANS_H_SCALE", "").strip()

# 模式 chip 的全部可能文案（与 config.h 的 mode_name() 保持一致）
MODE_NAMES = ("FM 调频", "AM 调幅", "网络电台")


WIDE_TTF = os.path.join(ROOT, "tools/fonts/MiSans-Bold-Wide.ttf")
H_SCALE = float(_hs) if _hs else (_WIDE_SCALE if os.path.exists(WIDE_TTF) else 1.0)


def resolve_font():
    """返回 (ttf_path, is_real_weight, is_wide)。"""
    env = os.environ.get("MISANS_MEDIUM_TTF")
    cands = []
    if env:
        cands.append(env)
    else:
        # ★§8.43 没有显式指定时，优先新字体，保证 chip 与主字库同一字重★
        cands.append(WIDE_TTF)
    cands += [
        os.path.join(ROOT, "tools/fonts/MiSans-Medium.ttf"),
        "/usr/share/fonts/truetype/misans/MiSans-Medium.ttf",
        "/usr/share/fonts/truetype/misans/MiSans-Semibold.ttf",
    ]
    for p in cands:
        if p and os.path.exists(p):
            return p, True, ("Bold-Wide" in os.path.basename(p))
    if not os.path.exists(REGULAR):
        sys.exit("找不到 MiSans-Regular.ttf：%s" % REGULAR)
    return REGULAR, False, False


def collect_chars():
    chars = {chr(c) for c in range(0x20, 0x7F)}   # ASCII 全集，以后改文案不缺字
    for name in MODE_NAMES:
        chars |= set(name)
    # 顺便把源码里新写的中文注释也纳入（避免字库自累积，只取这几个常用字）
    chars |= set("模式标签页居中适当加粗立体声单声道")
    return sorted((c for c in chars if 0x20 <= ord(c) <= 0xFFFF
                   and not (0xD800 <= ord(c) <= 0xDFFF)), key=ord)


def pack_4bpp(data8, w, h):
    """与 gen_misans_font.py 完全相同的 LVGL PLAIN 4bpp 打包规则。
    按行存放，每行 ceil(box_w*4/8) 字节，行内 MSB first；
    box_w 补成偶数，规避不同 LVGL 版本 floor/ceil 行对齐差异。"""
    we = w + (w & 1)
    row_bytes = we // 2
    out = bytearray(row_bytes * h)
    for y in range(h):
        src, dst = y * w, y * row_bytes
        for x in range(w):
            v = data8[src + x] >> 4
            if (x & 1) == 0:
                out[dst + x // 2] = v << 4
            else:
                out[dst + x // 2] |= v
    return bytes(out), we


def unpack_4bpp(packed, w, h):
    row_bytes = w // 2
    out = bytearray(w * h)
    for y in range(h):
        src, dst = y * row_bytes, y * w
        for x in range(w):
            b = packed[src + x // 2]
            v = (b >> 4) if (x & 1) == 0 else (b & 0x0F)
            out[dst + x] = v * 17
    return bytes(out)


def c_bytes(data):
    lines, cur = [], []
    for b in data:
        cur.append("0x%02x" % b)
        if len(cur) == 24:
            lines.append("    " + ",".join(cur) + ",")
            cur = []
    if cur:
        lines.append("    " + ",".join(cur) + ",")
    return "\n".join(lines) if lines else "    0x00,"


def render(font, ch, fake):
    """返回 (packed, box_w, box_h, ofs_x, ofs_y, adv_w_8_4, a8_for_preview)
    ★§8.43：H_SCALE != 1 时把 A8 位图与 advance 一起横向归一到 1em。★"""
    sw = 1 if fake else 0
    x0, y0, x1, y1 = font.getbbox(ch, stroke_width=sw)
    w, h = max(0, x1 - x0), max(0, y1 - y0)
    adv = font.getlength(ch) * 16
    ASCENT = font.getmetrics()[0]
    if w == 0 or h == 0:
        return b"", 0, 0, 0, 0, int(round(adv * H_SCALE)), b""
    pad = 4
    img = Image.new("L", (w + pad * 2, h + pad * 2), 0)
    d = ImageDraw.Draw(img)
    if fake:
        d.text((pad - x0, pad - y0), ch, font=font, fill=255,
               stroke_width=1, stroke_fill=255)
    else:
        d.text((pad - x0, pad - y0), ch, font=font, fill=255)
    crop = img.crop((pad, pad, pad + w, pad + h))
    if H_SCALE != 1.0:
        w2 = max(1, int(round(w * H_SCALE)))
        crop = crop.resize((w2, h), Image.Resampling.LANCZOS)
        w = w2
        x0 = int(round(x0 * H_SCALE))
    a8 = bytes(crop.tobytes())
    adv = int(round(adv * H_SCALE))
    packed, bw = pack_4bpp(a8, w, h)
    # 对比图按 box_w（偶数补齐后）逐像素取 a8，这里补一列全透明，
    # 长度与 bw*h 对齐；正好对应 LVGL 解压 A8 后的缓冲布局。
    if bw != w:
        a8_pad = bytearray(bw * h)
        for y in range(h):
            a8_pad[y * bw:y * bw + w] = a8[y * w:(y + 1) * w]
        a8 = bytes(a8_pad)
    return packed, bw, h, x0, ASCENT - y1, adv, a8


def main():
    ttf, real_medium, is_wide = resolve_font()
    global H_SCALE
    if _hs:
        H_SCALE = float(_hs)                 # 显式指定优先
    elif not is_wide:
        H_SCALE = 1.0                        # 旧 Medium/Regular 不该被压缩
    font = ImageFont.truetype(ttf, SIZE)
    fake = not real_medium
    chars = collect_chars()
    bitmap = bytearray()
    dscs = []
    glyphs = []
    for ch in chars:
        packed, w, h, ox, oy, adv, a8 = render(font, ch, fake)
        idx = len(bitmap)
        bitmap += packed
        dscs.append((idx, adv, w, h, ox, oy))
        glyphs.append((ord(ch), idx, w, h, ox, oy, adv, a8))

    if len(bitmap) > (1 << 20) - 1:
        sys.exit("位图 %d B 超过 20-bit bitmap_index 上限" % len(bitmap))
    # 结构自检：每字形段长必须严格等于 (box_w/2)*box_h
    for i, (idx, adv, w, h, ox, oy) in enumerate(dscs):
        end = dscs[i + 1][0] if i + 1 < len(dscs) else len(bitmap)
        if w % 2 or end - idx != (w // 2) * h:
            sys.exit("字形 %d (U+%04X) 段长不符：%d != %d"
                     % (i, ord(chars[i]), end - idx, (w // 2) * h))

    hanzi = sum(1 for c in chars if "\u4e00" <= c <= "\u9fff")
    src = "%s(%s) · H_SCALE=%.6f" % ("Bold-Wide" if is_wide else "MiSans-Medium",
                                    os.path.basename(ttf), H_SCALE) if real_medium \
        else "MiSans-Regular + stroke_width=1 描边（等效 Medium）"
    out = []
    out.append("/* 自动生成，请勿手改：python3 tools/gen_misans_medium.py */")
    out.append("/* TriRadio-S3 · 模式标签页专用小号加粗字体 misans_16m · LVGL 8.4 lv_font_fmt_txt PLAIN */")
    out.append("/* 字重来源：%s */" % src)
    out.append("/* 仅 %d 个字形（汉字 %d）：ASCII + 三个模式名 + 状态中文，4bpp 位图 %d B */"
               % (len(chars), hanzi, len(bitmap)))
    out.append("/* 与主字库 misans_16 同格式、同 bpp、同 line_height=18 / base_line=4，")
    out.append("   同字体源与横向归一系数（§8.43），字重明显更粗。只给状态栏模式 chip 用。 */")
    out.append("/* 单独成文件的目的：换字重不重新生成 4010 字形主字库，Flash 只多约 %d KB。 */"
               % ((len(bitmap) + 1023) // 1024))
    out.append("#include \"lvgl.h\"")
    out.append("")
    out.append("#if LV_FONT_FMT_TXT_LARGE != 0")
    out.append("#error \"misans_16m 需要 lv_conf.h 的 LV_FONT_FMT_TXT_LARGE == 0\"")
    out.append("#endif")
    out.append("")
    out.append("static const uint8_t glyph_bitmap[] = {")
    out.append(c_bytes(bitmap))
    out.append("};")
    out.append("")
    out.append("static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {")
    out.append("    {0, 0, 0, 0, 0, 0}, /* gid 0 保留 */")
    for i, (idx, adv, w, h, ox, oy) in enumerate(dscs):
        out.append("    {%d, %d, %d, %d, %d, %d}, /* U+%04X */"
                   % (idx, adv, w, h, ox, oy, ord(chars[i])))
    out.append("};")
    out.append("")
    out.append("/* SPARSE_TINY：unicode_list 存 rcp = cp - 0x20，必须升序 */")
    out.append("static const uint16_t unicode_list[] = {")
    for i in range(0, len(chars), 16):
        out.append("    " + ", ".join(str(ord(c) - RANGE_START)
                                      for c in chars[i:i + 16]) + ",")
    out.append("};")
    out.append("")
    out.append("static const lv_font_fmt_txt_cmap_t cmaps[] = {")
    out.append("    {%d, %d, 1, unicode_list, NULL, %d, LV_FONT_FMT_TXT_CMAP_SPARSE_TINY}"
               % (RANGE_START, RANGE_LEN, len(chars)))
    out.append("};")
    out.append("")
    out.append("static const lv_font_fmt_txt_dsc_t font_dsc = {")
    out.append("    glyph_bitmap, glyph_dsc, cmaps, NULL, 0,")
    out.append("    1,   /* cmap_num   */")
    out.append("    %d,   /* bpp        */" % BPP)
    out.append("    0,   /* kern_classes */")
    out.append("    0,   /* bitmap_format: PLAIN */")
    out.append("    NULL /* cache */")
    out.append("};")
    out.append("")
    out.append("const lv_font_t misans_16m = {")
    out.append("    lv_font_get_glyph_dsc_fmt_txt,")
    out.append("    lv_font_get_bitmap_fmt_txt,")
    out.append("    %d,  /* line_height */" % LINE_HEIGHT)
    out.append("    %d,  /* base_line   */" % BASE_LINE)
    out.append("    0,   /* subpx */")
    out.append("    -2,  /* underline_position */")
    out.append("    1,   /* underline_thickness */")
    out.append("    &font_dsc,")
    out.append("    NULL /* fallback */")
    out.append("#if LV_USE_USER_DATA")
    out.append("    , NULL /* user_data */")
    out.append("#endif")
    out.append("};")
    open(OUT, "w", encoding="utf-8").write("\n".join(out) + "\n")

    # ---- 对比图：Regular 主字库 vs 加粗小字库，三个模式名各一行 ----
    os.makedirs(os.path.dirname(PREVIEW), exist_ok=True)
    reg = ImageFont.truetype(REGULAR, SIZE)
    CW, CH = 720, 210
    canvas = Image.new("RGB", (CW, CH), (11, 17, 32))
    d = ImageDraw.Draw(canvas)
    d.text((8, 6), "模式标签页字重对照 · 主字库 Regular vs 专用加粗字库 misans_16m",
           font=reg, fill=(37, 208, 216))
    by_cp = {g[0]: g for g in glyphs}
    for row, name in enumerate(MODE_NAMES):
        y0 = 40 + row * 56
        # 上：Regular（直接用 PIL 画，代表主字库效果）
        d.text((8, y0 - 16), "Regular（主字库）", font=reg, fill=(143, 163, 192))
        d.text((8, y0 + 2), name, font=reg, fill=(230, 237, 247))
        # 下：加粗（按生成的数据 + LVGL 绘制公式逐像素画）
        d.text((300, y0 - 16), "加粗（misans_16m）", font=reg, fill=(143, 163, 192))
        x = 300
        for ch in name:
            g = by_cp.get(ord(ch))
            if not g:
                x += 8
                continue
            _, idx, w, h, ox, oy, adv, a8 = g
            gy = y0 + 2 + (LINE_HEIGHT - BASE_LINE) - h - oy
            gx = x + ox
            for yy in range(h):
                for xx in range(w):
                    a = a8[yy * w + xx]
                    X, Y = int(gx + xx), int(gy + yy)   # adv/16 是 float，坐标必须取整
                    if 0 <= X < CW and 0 <= Y < CH and a:
                        r, gg, b = canvas.getpixel((X, Y))
                        t = a / 255.0
                        canvas.putpixel((X, Y), (int(r + (230 - r) * t),
                                                 int(gg + (237 - gg) * t),
                                                 int(b + (247 - b) * t)))
            x += adv / 16.0
    d.text((8, 190), "字重来源：%s · 仅 %d 字形 / 位图 %d B，主字库一字未改"
           % (src, len(chars), len(bitmap)), font=reg, fill=(143, 163, 192))
    canvas.save(PREVIEW)

    print("字重 %s · 字形 %d（汉字 %d）· 4bpp 位图 %d B (%.1f KB) · 输出 %s (%d B) · 对比图 %s"
          % (src, len(chars), hanzi, len(bitmap), len(bitmap) / 1024.0,
             OUT, os.path.getsize(OUT), PREVIEW))


if __name__ == "__main__":
    main()
