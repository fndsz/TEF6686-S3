#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""§8.43 字体效果对比：旧 Regular / 新 Bold-Wide 归一 / 原生 Bold-Wide。
每个短文案都画进 138px 的「屏上标签框」里，第 2 行严格按字库生成规则
逐字渲染（A8 位图横向缩放 + advance 同步缩放），即烧录后的实际效果。
原生宽体最后一行会明显越出框，直观说明为何默认做横向归一。"""
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT  = os.path.join(ROOT, "preview", "字体对比_Bold-Wide.png")
REG  = "/usr/share/fonts/truetype/misans/MiSans-Regular.ttf"
WIDE = os.path.join(ROOT, "tools/fonts/MiSans-Bold-Wide.ttf")
K    = 1000.0 / 1180.0
SIZE = 16
BOX  = 138                     # 屏上固定标签宽度（曲目 / 台名 / 播放行…）

GROUPS = [
    ("旧 MiSans-Regular 16px",         REG,  1.0, (143, 160, 190)),
    ("新 MiSans-Bold-Wide 归一 16px", WIDE, K,   (37, 208, 216)),
    ("原生 Bold-Wide 1.18em（未接）", WIDE, 1.0, (167, 139, 250)),
]
SAMPLES = ["101.10 MHz", "中央 音乐之声", "等待 WiFi 03:24"]

W, H = 820, 640
img = Image.new("RGB", (W, H), (12, 24, 38))
d = ImageDraw.Draw(img)
title = ImageFont.truetype(REG, 20)
small = ImageFont.truetype(REG, 13)
d.text((24, 14), "TriRadio-S3 · 字体效果与 138px 标签宽度对比（README §8.43）",
       font=title, fill=(230, 237, 247))
d.text((24, 40), "白框 = 屏上 138px 标签；第 3 组原生宽体最后一行越框，故默认接入第 2 组",
       font=small, fill=(143, 160, 190))

X0 = 190
def draw_text(f, k, color, text, x, y):
    for ch in text:
        x0, y0, x1, y1 = f.getbbox(ch)
        w, h = max(0, x1 - x0), max(0, y1 - y0)
        adv = f.getlength(ch)
        if w and h:
            glyph = Image.new("L", (w + 4, h + 4), 0)
            ImageDraw.Draw(glyph).text((2 - x0, 2 - y0), ch, font=f, fill=255)
            crop = glyph.crop((2, 2, 2 + w, 2 + h))
            if k != 1.0:
                crop = crop.resize((max(1, round(w * k)), h), Image.Resampling.LANCZOS)
            img.paste(color, (int(round(x + x0 * k)), int(round(y + y0))), crop)
        x += adv * k
    return x - X0

for gi, (label, ttf, k, color) in enumerate(GROUPS):
    gy = 72 + gi * 182
    d.rounded_rectangle((16, gy, W - 16, gy + 170), radius=8, fill=(20, 36, 54))
    d.text((26, gy + 8), label, font=small, fill=color)
    f = ImageFont.truetype(ttf, SIZE)
    for si, text in enumerate(SAMPLES):
        y = gy + 34 + si * 44
        # 138px 标签框
        d.rectangle((X0, y - 3, X0 + BOX, y + 21), outline=(95, 115, 140), width=1)
        width = draw_text(f, k, color, text, float(X0), y)
        d.text((26, y + 1), "%d" % (si + 1), font=small, fill=(110, 130, 155))
        ok = width <= BOX
        d.text((X0 + BOX + 12, y + 1), "%.1f px %s" % (width, "OK" if ok else "越界"),
               font=small, fill=(37, 208, 216) if ok else (255, 107, 61))

d.text((24, H - 28),
       "字库：misans_16.c 4010 字形 4bpp 485.6 KB · misans_16m.c 118 字形 9.0 KB · 汉字 advance 恒 16px",
       font=small, fill=(143, 160, 190))
img.save(OUT)
print("输出", OUT, img.size)
