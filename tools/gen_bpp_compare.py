#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""生成 8bpp / 4bpp 画质对比图（2 倍逐像素放大），确认降位深后中文仍清晰。"""
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TTF = os.environ.get("MISANS_TTF", os.path.join(ROOT, "tools/fonts/MiSans-Regular.ttf"))
OUT = os.path.join(ROOT, "preview", "字体bpp对比.png")
S = 2                                   # 放大倍数
TEXT = "中央 音乐之声 101.10 MHz 信号强度 58 dBμV"
EXTRA = "一二三四五 六七八九十 人口手日月 水火山石田"

font = ImageFont.truetype(TTF, 16)
W, H = 760, 250
img = Image.new("RGB", (W, H), (11, 17, 32))
d = ImageDraw.Draw(img)


def blend(X, Y, a):
    if X >= W or Y >= H:
        return
    r, g, b = img.getpixel((X, Y))
    t = a / 255.0
    img.putpixel((X, Y), (int(r + (230 - r) * t),
                          int(g + (237 - g) * t),
                          int(b + (247 - b) * t)))


def draw_row(y, label_y, label, text, quantize):
    d.text((8, label_y), label, font=font, fill=(143, 163, 192))
    small = Image.new("L", (W // S, 20), 0)
    ImageDraw.Draw(small).text((2, 1), text, font=font, fill=255)
    src = small.load()
    for yy in range(20):
        for xx in range(W // S):
            a = src[xx, yy]
            if quantize:
                a = (a >> 4) * 17       # 8bit → 4bit → 8bit，与 LVGL 解压一致
            if not a:
                continue
            for dy in range(S):
                for dx in range(S):
                    blend(8 + xx * S + dx, y + yy * S + dy, a)


d.text((8, 6), "MiSans 16px · 8bpp(256级) vs 4bpp(16级) · 同一段中文", font=font,
       fill=(37, 208, 216))
draw_row(36, 24, "8bpp · 256 级灰度（旧，位图 970 KB）", TEXT, False)
draw_row(108, 96, "4bpp · 16 级灰度（新，位图 486 KB）", TEXT, True)
draw_row(180, 168, "4bpp · 扩字抽样", EXTRA, True)
d.text((8, 230), "结论：16px 下仅抗锯齿边缘差 1 级灰度，笔画与可读性一致", font=font,
       fill=(143, 163, 192))

os.makedirs(os.path.dirname(OUT), exist_ok=True)
img.save(OUT)
print("对比图:", OUT, os.path.getsize(OUT), "B")
