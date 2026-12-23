import re, pathlib

src = pathlib.Path(r"F:\1231\cardputer\lib\M5GFX\src\lgfx\Fonts\glcdfont.h").read_text(encoding="utf-8", errors="ignore")
m = re.search(r"static const unsigned char font\[\].*?\{(.*?)\};", src, re.S)
data = [int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(1))]
# Adafruit glcdfont: 256 chars * 5 bytes
assert len(data) >= 0x7F * 5, len(data)
# glcdfont 是 256 字符表(前 32 个为特殊符号)；可打印 ASCII 从 0x20 开始
base = 0x20 * 5
out = ['#pragma once', '// 5x7 ASCII font (0x20..0x7E), column-major, LSB = top row',
       '// Derived from Adafruit GFX glcdfont.h (BSD licensed, (c) 2012 Adafruit Industries)',
       'static const unsigned char mini_font5x7[95][5] = {']
for i in range(95):
    c = 0x20 + i
    row = data[base + i * 5:base + i * 5 + 5]
    out.append('  {%s},  // %r' % (', '.join('0x%02X' % b for b in row), chr(c)))
out.append('};')
pathlib.Path(r"F:\1231\Mini_OS\src\font5x7.h").write_text('\n'.join(out) + '\n', encoding='utf-8')
print("written", len(out), "lines")
