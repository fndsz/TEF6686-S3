#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
TriRadio-S3 · 生成 LVGL 8.4 中文子集字体 misans_16.c
--------------------------------------------------------------------------
把「ASCII + 常用汉字 + 常用标点 + 工程源码里出现的全部字符」用 MiSans
渲染成灰度位图，输出 LVGL 原生 lv_font_fmt_txt 格式（PLAIN，非压缩）。

★ 位深度（MISANS_BPP）★  默认 4，为的是放进 3MB APP 分区
  4（默认） 16 级灰度。位图约 486 KB，比 8bpp 省 ~474 KB；
            16px 中文抗锯齿几乎看不出差别，4010 个字形一个不少。
            LVGL 官方支持 bpp=4，会在 get_bitmap 里自动展开成 A8。
  8         256 级灰度。位图约 970 KB，画质略好，但完整工程编译出来
            约 3.42 MB，超过 Arduino 默认 3MB app0 → 必须换 4MB 分区表。

★ 字集模式（MISANS_CHARSET）★
  common（默认）  GB2312 一级汉字 3755 个 —— 是国家《现代汉语常用字表》
                  3500 字的超集，任意简体中文台名/SSID/备注基本都能显示。
                  加上常用标点、源码扫描字符，约 4010 字形。
  full            GB2312 全部 6763 汉字（含二级生僻字）。4bpp 下位图约
                  0.86 MB，仍在 20-bit bitmap_index（<1MB）限内；
                  8bpp 下约 1.72 MB 会超限，需 MISANS_LARGE=1 +
                  lv_conf.h 的 LV_FONT_FMT_TXT_LARGE 改成 1。
  source          旧行为：只扫源码（约 879 字形），用于回退对比。

★ 追加自定义字 ★
    MISANS_EXTRA="曦鑫淼龘龍灣臺" python3 tools/gen_misans_font.py
  适合台名里有繁体/生僻字/日文假名时按需补，不必整包换字集。

用法：
    python3 tools/gen_misans_font.py                      # 4bpp + common（交付默认）
    MISANS_BPP=8 python3 tools/gen_misans_font.py        # 换回 256 级灰度
    MISANS_TTF=/path/MiSans-Regular.ttf python3 tools/gen_misans_font.py
    MISANS_CHARSET=full python3 tools/gen_misans_font.py

如需换字号/改字体：改 SIZE 与 TTF；再同步 ui.cpp 里的 line_height 假设。
"""
import os
import sys
import glob
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "misans_16.c")
PREVIEW = os.environ.get("FONT_PREVIEW", os.path.join(ROOT, "preview", "字体自检图.png"))
# ★§8.43 默认字体源：用户提供的 MiSans-Bold-Wide.ttf（收录在 tools/fonts/）。
#   若想回到旧版 Regular，MISANS_TTF=/usr/share/fonts/truetype/misans/MiSans-Regular.ttf
#   MISANS_H_SCALE=1 可关闭横向归一，得到原生 1.18em 宽体（会撑爆 138px 标签，
#   需要同步适配 ui.cpp 的标签宽度，见 README §8.43 的适配清单）。
TTF = os.environ.get("MISANS_TTF", os.path.join(ROOT, "tools", "fonts", "MiSans-Bold-Wide.ttf"))
SIZE = 16

# ★ 横向归一（§8.43）★
# Bold-Wide 汉字 advance = 1.18em（16px 字号下 18.88px），而屏上所有标签
# （138px 曲目/台名、52px 标尺刻度、34px 静音徽章…）都是按 1em 汉字排的。
# 直接换原生宽体会让 20+ 处文案越界。这里把位图与 advance 一起按
# 1/1.18 横向缩放：★保留 Bold 的字形粗细与轮廓，宽度回到 1em★，
# 于是 ui.cpp 的坐标/宽度/滚动判据一个字节都不用改。
# 归一化后 ASCII 数字 ≈10.8px（旧 Regular 10.1px），仍在所有容器容差内。
_WIDE_SCALE = 1000.0 / 1180.0        # 0.8474576…
_hs = os.environ.get("MISANS_H_SCALE", "").strip()
H_SCALE = float(_hs) if _hs else (_WIDE_SCALE if "Bold-Wide" in os.path.basename(TTF) else 1.0)
if not (0.5 <= H_SCALE <= 1.0):
    sys.exit("MISANS_H_SCALE 需在 0.5..1.0，收到 %r" % _hs)
BPP = int(os.environ.get("MISANS_BPP", "4"))
if BPP not in (4, 8):
    sys.exit("MISANS_BPP 只能是 4 或 8，收到：%r" % BPP)
LINE_HEIGHT = 18
BASE_LINE = 4
RANGE_START = 0x20
RANGE_LEN = 0xFFE0          # 0x20 .. 0xFFFF（共 0xFFE0 个码位），rcp 可存进 uint16_t

CHARSET = os.environ.get("MISANS_CHARSET", "common").strip().lower()
EXTRA = os.environ.get("MISANS_EXTRA", "")
LARGE = os.environ.get("MISANS_LARGE", "0").strip() == "1"
# LV_FONT_FMT_TXT_LARGE=0 时 bitmap_index 是 uint32_t:20，位图最大 1 MB-1
BITMAP_LIMIT = (1 << 20) - 1 if not LARGE else (1 << 31) - 1

# 常用中文标点 / 符号（GB2312 符号区的精华，约 90 个）
# 台名、SSID、备注里最常见的全角标点、箭头、数学符号、单位符号
PUNCT = (
    "，。、；：？！“”‘’（）【】《》〈〉「」『』〔〕〖〗—…·～"
    "－＋±×÷＝≠≈≡≤≥＜＞∞∑∏√∫∠⊥∥∧∨∩∪∈∵∴"
    "°℃‰§№☆★○●◎◇◆□■△▲※→←↑↓↔〓♂♀"
    "① ② ③ ④ ⑤ ⑥ ⑦ ⑧ ⑨ ⑩"
    "ⅠⅡⅢⅣⅤⅥⅦⅧⅨⅩ"
    "ΑΒΓΔΕΖΗΘΙΚΛΜΝΞΟΠΡΣΤΥΦΧΨΩ"
    "αβγδεζηθικλμνξοπρστυφχψω"
)


def gb2312_hanzi(first_hi=0xB0, last_hi=0xD7):
    """枚举 GB2312 汉字区。一级 0xB0..0xD7 = 3755 字；含二级到 0xF7 = 6763 字。"""
    out = []
    for hi in range(first_hi, last_hi + 1):
        for lo in range(0xA1, 0xFF):
            try:
                out.append(bytes([hi, lo]).decode("gb2312"))
            except UnicodeDecodeError:
                pass
    return out


def scan_source_chars():
    """扫描工程源码里出现过的全部 BMP 字符（含注释），保证屏上/注释一个不缺。

    ★ 必须排除 misans_16.c 本身 ★
    字库文件的 glyph_dsc 注释里含几千个汉字，若把它也当源码扫进去，
    「source 回退」会把上一次生成的整包字又收回来，形成自累积，
    MISANS_CHARSET=source 永远退不回小字库。"""
    chars = set(chr(c) for c in range(0x20, 0x7F))   # ASCII 永远全收
    exts = (".c", ".h", ".cpp", ".ino")
    for path in sorted(glob.glob(os.path.join(ROOT, "*"))):
        name = os.path.basename(path)
        if name.startswith("misans_") or name.endswith("_font.c"):
            continue
        if not os.path.isfile(path) or not path.lower().endswith(exts):
            continue
        try:
            text = open(path, encoding="utf-8", errors="ignore").read()
        except OSError:
            continue
        for ch in text:
            cp = ord(ch)
            # SPARSE_TINY 的 unicode_list 存 cp-0x20，必须 <= 0xFFFF，
            # 且排除 C0 控制字符；emoji(>0xFFFF) 一律跳过
            if 0x20 <= cp <= 0xFFFF:
                chars.add(ch)
    return chars


def collect_chars():
    chars = scan_source_chars()
    if CHARSET == "common":
        chars |= set(gb2312_hanzi(0xB0, 0xD7))     # 常用 3755 字
    elif CHARSET == "full":
        chars |= set(gb2312_hanzi(0xB0, 0xF7))     # 全部 6763 字
    elif CHARSET == "source":
        pass                                       # 只扫源码，旧行为
    else:
        sys.exit("MISANS_CHARSET 只能是 common / full / source，收到：%r" % CHARSET)
    if CHARSET != "source":
        chars |= set(PUNCT.replace(" ", ""))       # 去掉排版用的空格
    for ch in EXTRA:
        if 0x20 <= ord(ch) <= 0xFFFF:
            chars.add(ch)
    # unicode_list 必须按码位升序；同时排除代理区（Pillow 无法渲染）
    return sorted((c for c in chars if not (0xD800 <= ord(c) <= 0xDFFF)),
                  key=ord)


ASCENT, _DESCENT = ImageFont.truetype(TTF, SIZE).getmetrics()


def pack_4bpp(data8, w, h):
    """8bpp A8 → LVGL PLAIN 4bpp 位图。

    LVGL / lv_font_conv 的规则：位图按「行」存放，每行
        row_bytes = ceil(box_w * bpp / 8)
    字节，行内像素从高位到低位（MSB first）依次填 bpp 位。
    bpp=4 时第 x 个像素占字节 x//2 的高 4 位(x 偶) / 低 4 位(x 奇)。

    ★ 这里把 box_w 强制补成偶数 ★
    这样 row_bytes = box_w/2 精确整除，无论 LVGL 内部用 floor 还是 ceil
    算每行字节数都是同一个值，彻底规避行对齐实现差异。补出来的一列是
    全透明像素，adv_w / ofs_x 都不变，肉眼结果完全一致。
    """
    we = w + (w & 1)                    # 偶数化
    row_bytes = we // 2
    out = bytearray(row_bytes * h)
    for y in range(h):
        src = y * w
        dst = y * row_bytes
        for x in range(w):
            v = data8[src + x] >> 4     # 0..255 → 0..15
            if (x & 1) == 0:
                out[dst + x // 2] = v << 4
            else:
                out[dst + x // 2] |= v
        # x == w（奇数宽时补的那列）保持 0
    return bytes(out), we


def unpack_4bpp(packed, w, h):
    """按 LVGL 规则解压回 8bpp，仅用于 PC 端自检渲染。"""
    row_bytes = w // 2
    out = bytearray(w * h)
    for y in range(h):
        src = y * row_bytes
        dst = y * w
        for x in range(w):
            b = packed[src + x // 2]
            v = (b >> 4) if (x & 1) == 0 else (b & 0x0F)
            out[dst + x] = v * 17        # 0..15 → 0..255
    return bytes(out)


def render(font, ch):
    """返回 (bitmap, box_w, box_h, ofs_x, ofs_y, adv_w_8_4)
    bitmap 是「已经按 font_dsc.bpp 打包好」的字节流。
    ★§8.43：H_SCALE != 1 时把 A8 位图与 advance 一起横向缩放。★"""
    x0, y0, x1, y1 = font.getbbox(ch)
    w, h = max(0, x1 - x0), max(0, y1 - y0)
    adv = font.getlength(ch) * 16
    if w == 0 or h == 0:
        return b"", 0, 0, 0, 0, int(round(adv * H_SCALE))
    img = Image.new("L", (w + 4, h + 4), 0)
    ImageDraw.Draw(img).text((2 - x0, 2 - y0), ch, font=font, fill=255)
    a8 = img.crop((2, 2, 2 + w, 2 + h))
    if H_SCALE != 1.0:
        w2 = max(1, int(round(w * H_SCALE)))
        a8 = a8.resize((w2, h), Image.Resampling.LANCZOS)
        w = w2
        x0 = int(round(x0 * H_SCALE))
    data8 = bytes(a8.tobytes())
    adv = int(round(adv * H_SCALE))

    # ★ 字体错位根因修复 ★
    # LVGL 8.4: gpos.y = pos.y + (line_height - base_line) - box_h - ofs_y
    # PIL 的 getbbox y 是相对「ascender 顶」的坐标，基线在 y = ASCENT。
    # 要让字形基线落在 pos.y + (line_height - base_line)，需：
    #     ofs_y = ASCENT - y1        （旧版误写成 -y1，少了整个 ASCENT）
    # 旧值对 '中'(y1=19, ASCENT=17) 得 ofs_y=-19 → gpos.y = pos.y+17，
    # 汉字整个被推到 label 下缘之外，只剩一两条断裂笔画，看起来就是
    # 「中文重叠/被横线划掉」。修后 gpos.y = pos.y+0，框完整落在 18px 行内。
    if BPP == 4:
        packed, bw = pack_4bpp(data8, w, h)
        return packed, bw, h, x0, ASCENT - y1, adv
    return data8, w, h, x0, ASCENT - y1, adv


def c_bytes(data):
    """紧凑输出：每字节 '0xNN,'（5 字符）、每行 24 字节。
    3900 字形时位图约 0.95 MB，紧凑格式能把 .c 文本压到 ~5 MB，
    Arduino IDE 编译大数组明显更快。"""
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
        sys.exit("找不到 MiSans 字体：%s（可用 MISANS_TTF 指定）" % TTF)
    font = ImageFont.truetype(TTF, SIZE)
    chars = collect_chars()
    bitmap = bytearray()
    dscs = []
    glyphs = []
    for ch in chars:
        data, w, h, ox, oy, adv = render(font, ch)
        idx = len(bitmap)
        bitmap += data
        dscs.append((idx, adv, w, h, ox, oy))
        glyphs.append((ord(ch), idx, w, h, ox, oy, adv, data))

    # ★ 20-bit bitmap_index 上限保护 ★
    # LV_FONT_FMT_TXT_LARGE=0 时 lv_font_fmt_txt_glyph_dsc_t.bitmap_index
    # 是 uint32_t:20，位图超过 0xFFFFF 会被静默截断 → 后面的字形全部错位。
    if len(bitmap) > BITMAP_LIMIT:
        sys.exit(
            "位图 %d 字节超过上限 %d（字集=%s, bpp=%d, LARGE=%s）\n"
            "  · 优先把 MISANS_BPP 设成 4（默认），位图直接减半且字形一个不少\n"
            "  · 或设 MISANS_LARGE=1，并把 lv_conf.h 的 LV_FONT_FMT_TXT_LARGE\n"
            "    改成 1；注意固件会更大，可能需要 4MB app0 分区表。"
            % (len(bitmap), BITMAP_LIMIT, CHARSET, BPP, int(LARGE)))

    hanzi = sum(1 for c in chars if "\u4e00" <= c <= "\u9fff")
    out = []
    out.append("/* 自动生成，请勿手改：python3 tools/gen_misans_font.py */")
    out.append("/* MiSans %d px · %d bpp 灰度 · %d 个字形（汉字 %d）· 字集 %s · LVGL 8.4 lv_font_fmt_txt PLAIN */"
               % (SIZE, BPP, len(chars), hanzi, CHARSET))
    out.append("/* 覆盖：ASCII + GB2312 %s + 常用标点 + 工程源码扫描字符%s */"
               % ("一级常用 3755 字" if CHARSET == "common" else
                  ("全部 6763 字" if CHARSET == "full" else "无（仅源码）"),
                  (" + EXTRA" if EXTRA else "")))
    out.append("/* ★§8.43 字体源：%s · 横向归一 H_SCALE=%.6f（汉字回到 1em）★ */"
               % (os.path.basename(TTF), H_SCALE))
    out.append("/* 位图 %d 字节 (%.2f MB) · bitmap_index %s · 改 UI 文案或想补字请重新生成 */"
               % (len(bitmap), len(bitmap) / 1048576.0,
                  "32-bit (LARGE=1)" if LARGE else "20-bit (LARGE=0, <1MB)"))
    if BPP == 4:
        out.append("/* ★ 4bpp PLAIN 打包规则 ★ 按行存放，每行 ceil(box_w*4/8) 字节；")
        out.append("   行内像素 MSB first（x 偶占高 4 位，x 奇占低 4 位）。")
        out.append("   box_w 一律补成偶数（右侧补 1 列全透明），使每行字节数精确整除，")
        out.append("   规避不同 LVGL 版本 floor/ceil 行对齐差异。LVGL 会在")
        out.append("   lv_font_get_bitmap_fmt_txt() 里自动展开成 A8，调用方无感。 */")
    out.append("/* 提示：字库是编译期静态的，运行时 CSV 导入的繁体/生僻字若不在表内，")
    out.append("   用 MISANS_EXTRA=\"那几个字\" 重新生成，或 MISANS_CHARSET=full。 */")
    out.append("#include \"lvgl.h\"")
    out.append("/* ★§8.46：LV_SYMBOL_* 图标码点在 U+F2xx 私有区，MiSans-Bold-Wide 没有这些")
    out.append(" * 字形。挂到 LV_FONT_DEFAULT（lv_font_montserrat_14，自带 LVGL 内置符号段），")
    out.append(" * 缺字时 LVGL 自动回退 → 状态栏 WiFi / 电池图标用 LVGL 默认图标，")
    out.append(" * 汉字与数字仍全部走 Bold-Wide，字重体系零回退。 */")
    out.append("LV_FONT_DECLARE(lv_font_montserrat_14);")
    out.append("")
    out.append("#if LV_FONT_FMT_TXT_LARGE != %d" % int(LARGE))
    out.append("#error \"misans_16 由 MISANS_LARGE=%d 生成，需要 lv_conf.h 的 LV_FONT_FMT_TXT_LARGE == %d\""
               % (int(LARGE), int(LARGE)))
    out.append("#endif")
    out.append("")
    out.append("static const uint8_t glyph_bitmap[] = {")
    out.append(c_bytes(bitmap))
    out.append("};")
    out.append("")
    out.append("static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {")
    out.append("    {0, 0, 0, 0, 0, 0}, /* gid 0 保留：LVGL 用 0 表示未找到 */")
    for i, (idx, adv, w, h, ox, oy) in enumerate(dscs):
        # 注释只写 U+码位（纯 ASCII）：4000 行里塞中文会增大文件、在
        # Windows 非 UTF-8 代码页下可能乱码，还会让源码扫描自我累积。
        out.append("    {%d, %d, %d, %d, %d, %d}, /* U+%04X */"
                   % (idx, adv, w, h, ox, oy, ord(chars[i])))
    out.append("};")
    out.append("")
    out.append("/* SPARSE_TINY：unicode_list 存 rcp = cp - 0x20，必须升序 */")
    out.append("static const uint16_t unicode_list[] = {")
    for i in range(0, len(chars), 16):
        out.append("    " + ", ".join(str(ord(c) - RANGE_START) for c in chars[i:i + 16]) + ",")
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
    out.append("const lv_font_t misans_16 = {")
    out.append("    lv_font_get_glyph_dsc_fmt_txt,")
    out.append("    lv_font_get_bitmap_fmt_txt,")
    out.append("    %d,  /* line_height */" % LINE_HEIGHT)
    out.append("    %d,  /* base_line   */" % BASE_LINE)
    out.append("    0,   /* subpx */")
    out.append("    -2,  /* underline_position */")
    out.append("    1,   /* underline_thickness */")
    out.append("    &font_dsc,")
    out.append("    &lv_font_montserrat_14 /* fallback ★§8.46 LVGL 默认图标★ */")
    out.append("#if LV_USE_USER_DATA")
    out.append("    , NULL /* user_data：LV_USE_USER_DATA=1 时 lv_font_t 多一个字段 */")
    out.append("#endif")
    out.append("};")
    open(OUT, "w", encoding="utf-8").write("\n".join(out) + "\n")

    # ---- 用生成的数据按 LVGL 绘制公式做一次自检渲染 ----
    os.makedirs(os.path.dirname(PREVIEW), exist_ok=True)
    CW, CH = 640, 200
    canvas = Image.new("RGB", (CW, CH), (11, 17, 32))
    px = canvas.load()
    lines = ["FM 调频 101.10 MHz  信号强度 58 dBμV  ST",
             "AM / 中波  步进 9 kHz · 无 RDS · 模拟直出至功放前混音",
             "网络电台 节目列表 (8)  缓冲进度 78%  旋钮A 调谐/切换 · 旋钮B 音量/静音",
             "扩字抽样：春夏秋冬 风雨雷电 江河湖海 山川草木 喜怒哀乐 酸甜苦辣"]
    by_cp = {g[0]: g for g in glyphs}
    for li, line in enumerate(lines):
        x, y0 = 8, 10 + li * 38
        for ch in line:
            g = by_cp.get(ord(ch))
            if not g:
                x += 8
                continue
            _, idx, w, h, ox, oy, adv, data = g
            gy = y0 + (LINE_HEIGHT - BASE_LINE) - h - oy
            gx = x + ox
            # 自检必须走「LVGL 会走的那条路」：bpp=4 时先按 LVGL 规则
            # 解压回 A8，再按绘制公式画。若打包规则错了，这张图立刻会
            # 变成乱码/花屏，不会等到烧录才发现。
            pix = unpack_4bpp(data, w, h) if (BPP == 4 and w and h) else data
            for yy in range(max(0, h)):
                for xx in range(max(0, w)):
                    a = pix[yy * w + xx]
                    X, Y = gx + xx, gy + yy
                    if 0 <= X < CW and 0 <= Y < CH and a:
                        r, gg, b = px[X, Y]
                        t = a / 255.0
                        px[X, Y] = (int(r + (230 - r) * t), int(gg + (237 - gg) * t), int(b + (247 - b) * t))
            x += adv / 16.0
    canvas.save(PREVIEW)
    print("字集 %s · bpp %d · 字符 %d 个（汉字 %d）· 位图 %d 字节 (%.2f MB, 上限 %d) · "
          "输出 %s (%.2f MB) · 自检图 %s"
          % (CHARSET, BPP, len(chars), hanzi, len(bitmap), len(bitmap) / 1048576.0,
             BITMAP_LIMIT, OUT, os.path.getsize(OUT) / 1048576.0, PREVIEW))


if __name__ == "__main__":
    main()
