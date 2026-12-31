#!/usr/bin/env python3
"""
E-Ink 阅读器 4-bit 16级灰度抗锯齿点阵字库生成工具 (EFNT v1)

用法示例:
    python make_font.py C:\\Windows\\Fonts\\simsun.ttc 36 font_song_36.bin
    python make_font.py C:\\Windows\\Fonts\\simkai.ttf 36 font_kai_36.bin
    python make_font.py LXGWWenKai-Regular.ttf 40 font_wenkai_40.bin

生成的 .bin 二进制格式 (小端序 Little-Endian):
  1. 文件头 (16 字节):
     - magic[4]     : "EFNT"
     - version      : uint16 (固定为 1)
     - font_size    : uint16 (字号像素，必须为偶数，如 36、40)
     - glyph_stride : uint16 (单个字模记录总字节数 = 1 + font_size * (font_size / 2))
     - glyph_count  : uint16 (实际包含的字符总数)
     - reserved     : uint32 (保留，填 0)

  2. Unicode 索引表 (65536 * 2 = 131072 字节):
     - uint16 index_table[65536]
     - index_table[codepoint] == 0xFFFF 表示该字未收录
     - 否则该字模在文件中的字节偏移 = 16 + 131072 + idx * glyph_stride

  3. 字模数据区 (共 glyph_count 条记录，每条 glyph_stride 字节):
     - byte[0]        : uint8 advance_x (该字符排版前进宽度，英文/数字自动较窄，中文为 font_size)
     - byte[1..end]   : font_size 行 × (font_size / 2) 字节
                        每字节存 2 个像素：高 4 位为左像素，低 4 位为右像素
                        灰度值 0 = 纯黑，15 = 纯白（与 epdiy 灰度方向一致）
"""

import os
import struct
import sys
from PIL import Image, ImageDraw, ImageFont

MAGIC = b"EFNT"
VERSION = 1
MISSING_INDEX = 0xFFFF


def build_codepoints():
    """收录常用阅读字符集：ASCII + 中文标点 + 全角符号 + CJK 统一汉字 (约 21,500 字)"""
    cps = set()
    # ASCII 可见字符 (空格 ~ ~)
    cps.update(range(0x0020, 0x007F))
    # 常用拉丁补充与破折号/省略号/引号 (—, …, ‘, ’, “, ”, ·, ×, ÷ 等)
    cps.update(range(0x00A0, 0x0100))
    cps.update(range(0x2010, 0x2040))
    # 常用序号与符号 (℃, ①..⑩, ★, ☆ 等)
    cps.update(range(0x2100, 0x2150))
    cps.update(range(0x2460, 0x2474))
    cps.update(range(0x25A0, 0x2606))
    # CJK 标点符号 (、。〈〉《》「」『』【】等)
    cps.update(range(0x3000, 0x3040))
    # CJK 统一表意文字基本区 (20,992 个常用与生僻汉字)
    cps.update(range(0x4E00, 0x9FFF))
    # 全角 ASCII 与中文全角标点 (！＂＃…，．：；？等)
    cps.update(range(0xFF01, 0xFF60))
    # 替代缺字方块 □
    cps.add(0x25A1)
    return sorted(cps)


def pack_glyph_4bit(img, font_size):
    """把 L 模式灰度图 (0=黑, 255=白) 打包为 4-bit 每字节2像素 (0=黑, 15=白)"""
    pixels = img.tobytes()
    stride = font_size // 2
    out = bytearray(font_size * stride)
    pos = 0
    for y in range(font_size):
        row_off = y * font_size
        for x in range(0, font_size, 2):
            g0 = pixels[row_off + x] >> 4       # 0..15 (0=黑, 15=白)
            g1 = pixels[row_off + x + 1] >> 4   # 0..15
            out[pos] = (g0 << 4) | g1
            pos += 1
    return out


def generate_font(ttf_path, font_size, out_path):
    if font_size % 2 != 0 or font_size < 16 or font_size > 96:
        raise ValueError("font_size 必须为 16~96 之间的偶数（推荐 36 或 40）")
    if not os.path.isfile(ttf_path):
        raise FileNotFoundError(f"找不到字体文件: {ttf_path}")

    font = ImageFont.truetype(ttf_path, font_size)
    ascent, descent = font.getmetrics()
    total_h = ascent + descent
    y_base = (font_size - total_h) // 2

    codepoints = build_codepoints()
    glyph_count = len(codepoints)
    if glyph_count >= 0xFFFF:
        raise ValueError("字符数超过 uint16 上限")

    glyph_stride = 1 + font_size * (font_size // 2)
    index_table = [MISSING_INDEX] * 65536

    print(f"字体文件  : {ttf_path}")
    print(f"字号大小  : {font_size}x{font_size} px (4-bit 16级灰度)")
    print(f"收录字符数: {glyph_count} 字")
    print(f"单字字节数: {glyph_stride} B (1B advance_x + {glyph_stride - 1}B 位图)")
    est_mb = (16 + 65536 * 2 + glyph_count * glyph_stride) / (1024 * 1024)
    print(f"预计体积  : {est_mb:.2f} MB")
    print("正在渲染字库，请稍候...")

    glyph_blobs = bytearray(glyph_count * glyph_stride)
    canvas = Image.new("L", (font_size, font_size), 255)
    draw = ImageDraw.Draw(canvas)

    for idx, cp in enumerate(codepoints):
        index_table[cp] = idx
        ch = chr(cp)

        # 清白画布
        draw.rectangle((0, 0, font_size - 1, font_size - 1), fill=255)

        # 计算字符前进宽度
        adv = int(round(font.getlength(ch)))
        if cp == 0x20:  # 半角空格
            adv = max(font_size // 3, adv)
        elif cp == 0x3000:  # 全角空格
            adv = font_size
        adv = max(1, min(font_size, adv))

        # 绘制抗锯齿字形（黑字白底）
        bbox = draw.textbbox((0, y_base), ch, font=font)
        x_draw = 0
        if bbox[0] < 0:
            x_draw = -bbox[0]
        draw.text((x_draw, y_base), ch, font=font, fill=0)

        packed = pack_glyph_4bit(canvas, font_size)
        dst_off = idx * glyph_stride
        glyph_blobs[dst_off] = adv
        glyph_blobs[dst_off + 1 : dst_off + glyph_stride] = packed

        if (idx + 1) % 5000 == 0 or idx + 1 == glyph_count:
            print(f"  进度: {idx + 1}/{glyph_count} ({(idx + 1) * 100 // glyph_count}%)")

    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "wb") as f:
        # 1. 写入 16 字节文件头
        header = struct.pack("<4sHHHHI", MAGIC, VERSION, font_size, glyph_stride, glyph_count, 0)
        f.write(header)
        # 2. 写入 128 KB Unicode 索引表
        f.write(struct.pack("<65536H", *index_table))
        # 3. 写入字模数据区
        f.write(glyph_blobs)

    real_mb = os.path.getsize(out_path) / (1024 * 1024)
    print(f"\n生成完成: {out_path} ({real_mb:.2f} MB)")


def main():
    if len(sys.argv) != 4:
        print("用法: python make_font.py <字体文件路径.ttf/.ttc> <偶数字号如36> <输出路径.bin>")
        print("示例: python make_font.py C:\\Windows\\Fonts\\simkai.ttf 36 font_kai_36.bin")
        sys.exit(1)

    ttf_path = sys.argv[1]
    font_size = int(sys.argv[2])
    out_path = sys.argv[3]
    generate_font(ttf_path, font_size, out_path)


if __name__ == "__main__":
    main()
