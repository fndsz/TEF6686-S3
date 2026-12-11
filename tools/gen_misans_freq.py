#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
TriRadio-S3 · 生成「频率大字专用」字体 misans_freq48.c（§8.44）
--------------------------------------------------------------------------
需求：屏上 FM/AM 频率大字（101.10 / 108.00 / 27000）原来用 LVGL 内置
lv_font_montserrat_48，与主字库不是同一个字体。用户要求「频率字体也使用
MiSans-Bold-Wide」，于是用同一个 TTF 生成 48px 数字字库。

★ 为什么仍然横向归一 H_SCALE = 1/1.18 ★
Bold-Wide 汉字/数字 advance 是 1.18em。48px 原生宽体下：
    101.10 = 179.3 px（182 容器勉强）
    108.00 = 198.9 px  ★越界 16.9★
    27000  = 183.4 px  ★越界  1.4★
归一到 1em 后分别 151.9 / 168.6 / 155.5 px，全部完整落在 182px 内，
且与 §8.43 的主字库/小字库同字重、同宽度体系，屏上不会「大字比正文宽
18%」显得不协调。MISANS_H_SCALE=1 可生成原生宽体（需同步扩 freqLbl）。

★ 字符集 ★ ASCII 0x20..0x7E 全集（95 字形），与 misans_16m 一致，
改频率格式串 / 加单位 / 加占位符都不会缺字；4bpp 位图约 50 KB。

★ 垂直落位 ★ line_height=52 / base_line=8（freqLbl 容器 y=0..52）。
LVGL: gpos.y = pos.y + (LH-BL) - box_h - ofs_y，本脚本沿用主字库的
ofs_y = ASCENT - y1，48px 下数字顶落在 pos.y+6、底 pos.y+46，上下各留 6px。

用法：
    python3 tools/gen_misans_freq.py
    MISANS_H_SCALE=1 python3 tools/gen_misans_freq.py   # 原生 1.18em 宽体
    MISANS_TTF=/path/other.ttf python3 tools/gen_misans_freq.py
"""
import os
import sys
import re
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT  = os.path.join(ROOT, "misans_freq48.c")
PREVIEW = os.path.join(ROOT, "preview", "字体对比_频率大字.png")
TTF  = os.environ.get("MISANS_TTF",
                      os.path.join(ROOT, "tools", "fonts", "MiSans-Bold-Wide.ttf"))
SIZE = 48
BPP  = 4
LINE_HEIGHT = 52          # 与 freqLbl 容器 (10,0,182,52) 完全贴合
BASE_LINE   = 8
RANGE_START = 0x20
RANGE_LEN   = 0xFFE0
FONT_NAME   = "misans_freq48"

_WIDE_SCALE = 1000.0 / 1180.0
_hs = os.environ.get("MISANS_H_SCALE", "").strip()
H_SCALE = float(_hs) if _hs else (_WIDE_SCALE if "Bold-Wide" in os.path.basename(TTF) else 1.0)
if not (0.5 <= H_SCALE <= 1.0):
    sys.exit("MISANS_H_SCALE 需在 0.5..1.0，收到 %r" % _hs)


def collect_chars():
    """ASCII 全集：频率格式串 %lu.%02lu / %lu 只会用到数字与点，但收全集
    可保证以后加 '-' 占位、':' 分隔、单位缩写都不缺字。"""
    return [chr(c) for c in range(0x20, 0x7F)]


def pack_4bpp(data8, w, h):
    """与 gen_misans_font.py 完全相同的 LVGL PLAIN 4bpp 打包：
    按行存放，每行 box_w/2 字节，行内 MSB first；box_w 补成偶数。"""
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


def render(font, ch):
    """返回 (packed, box_w, box_h, ofs_x, ofs_y, adv_w_8_4, a8)"""
    x0, y0, x1, y1 = font.getbbox(ch)
    w, h = max(0, x1 - x0), max(0, y1 - y0)
    adv = font.getlength(ch) * 16
    ASCENT = font.getmetrics()[0]
    if w == 0 or h == 0:
        return b"", 0, 0, 0, 0, int(round(adv * H_SCALE)), b""
    pad = 4
    img = Image.new("L", (w + pad * 2, h + pad * 2), 0)
    ImageDraw.Draw(img).text((pad - x0, pad - y0), ch, font=font, fill=255)
    crop = img.crop((pad, pad, pad + w, pad + h))
    if H_SCALE != 1.0:
        w2 = max(1, int(round(w * H_SCALE)))
        crop = crop.resize((w2, h), Image.Resampling.LANCZOS)
        w = w2
        x0 = int(round(x0 * H_SCALE))
    a8 = bytes(crop.tobytes())
    packed, bw = pack_4bpp(a8, w, h)
    adv = int(round(adv * H_SCALE))
    return packed, bw, h, x0, ASCENT - y1, adv, a8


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


def main():
    if not os.path.exists(TTF):
        sys.exit("找不到字体：%s" % TTF)
    font = ImageFont.truetype(TTF, SIZE)
    chars = collect_chars()
    bitmap = bytearray()
    dscs, glyphs = [], []
    for ch in chars:
        data, w, h, ox, oy, adv, a8 = render(font, ch)
        idx = len(bitmap)
        bitmap += data
        dscs.append((idx, adv, w, h, ox, oy))
        glyphs.append((ord(ch), idx, w, h, ox, oy, adv, a8))

    if len(bitmap) > (1 << 20) - 1:
        sys.exit("位图 %d B 超过 20-bit bitmap_index 上限" % len(bitmap))
    for i, (idx, adv, w, h, ox, oy) in enumerate(dscs):
        end = dscs[i + 1][0] if i + 1 < len(dscs) else len(bitmap)
        if w % 2 or end - idx != (w // 2) * h:
            sys.exit("字形 %d (U+%04X) 段长不符：%d != %d"
                     % (i, ord(chars[i]), end - idx, (w // 2) * h))

    out = []
    out.append("/* 自动生成，请勿手改：python3 tools/gen_misans_freq.py */")
    out.append("/* TriRadio-S3 · 频率大字专用字体 misans_freq48 · LVGL 8.4 lv_font_fmt_txt PLAIN */")
    out.append("/* 字体源：%s · %d px · 横向归一 H_SCALE=%.6f · 字集 ASCII 0x20-0x7E */"
               % (os.path.basename(TTF), SIZE, H_SCALE))
    out.append("/* 仅 %d 个字形，4bpp 位图 %d B · line_height=%d / base_line=%d（贴合 freqLbl 182x52） */"
               % (len(chars), len(bitmap), LINE_HEIGHT, BASE_LINE))
    out.append("/* 与 misans_16 / misans_16m 同 TTF、同 H_SCALE、同 bpp / LARGE=0 约定；")
    out.append("   只给 freqLbl（FM/AM 频率大字）使用，其余界面仍用 misans_16。 */")
    out.append("#include \"lvgl.h\"")
    out.append("")
    out.append("#if LV_FONT_FMT_TXT_LARGE != 0")
    out.append("#error \"misans_freq48 需要 lv_conf.h 的 LV_FONT_FMT_TXT_LARGE == 0\"")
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
    out.append("const lv_font_t %s = {" % FONT_NAME)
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

    # ---- 自检预览：严格按 LVGL 绘制公式把频率文案画进 182x52 容器 ----
    samples = ["101.10", "108.00", "27000", "75.00"]
    CW, CH = 290, 4 * 74 + 66
    canvas = Image.new("RGB", (CW, CH), (12, 24, 38))
    px = canvas.load()
    dr = ImageDraw.Draw(canvas)
    dr.text((10, 8), "misans_freq48 · 182x52 容器落位自检（§8.44）",
            font=ImageFont.truetype(TTF, 13), fill=(230, 237, 247))
    for row, text in enumerate(samples):
        y0 = 40 + row * 74
        dr.rectangle((10, y0, 10 + 182, y0 + 52), outline=(95, 115, 140), width=1)
        x = 10.0
        total = 0.0
        for ch in text:
            i = chars.index(ch)
            _, idx, w, h, ox, oy, adv, _a8 = glyphs[i]
            gy = y0 + (LINE_HEIGHT - BASE_LINE) - h - oy
            gx = int(round(x + ox))
            # 用打包后的位图按 LVGL 规则解压（与 check_font.py 同一套）
            packed = bitmap[idx:idx + (w // 2) * h]
            pix = unpack_4bpp(bytes(packed), w, h)
            for yy in range(h):
                for xx in range(w):
                    a = pix[yy * w + xx]
                    X, Y = gx + xx, int(round(gy)) + yy
                    if 0 <= X < CW and 0 <= Y < CH and a:
                        r, g, b = px[X, Y]
                        t = a / 255.0
                        px[X, Y] = (int(r + (37 - r) * t),
                                    int(g + (208 - g) * t),
                                    int(b + (216 - b) * t))
            x += adv / 16.0
            total += adv / 16.0
        ok = total <= 182
        dr.text((10 + 182 + 6, y0 + 18), "%.0fpx %s" % (total, "OK" if ok else "越界"),
                font=ImageFont.truetype(TTF, 12),
                fill=(37, 208, 216) if ok else (255, 107, 61))
    canvas.save(PREVIEW)
    print("%s · %d px · H_SCALE=%.6f · 字形 %d · 位图 %d B (%.1f KB) · "
          "输出 %s (%.1f KB) · 自检图 %s"
          % (os.path.basename(TTF), SIZE, H_SCALE, len(chars), len(bitmap),
             len(bitmap) / 1024.0, os.path.basename(OUT),
             os.path.getsize(OUT) / 1024.0, os.path.basename(PREVIEW)))


if __name__ == "__main__":
    main()
