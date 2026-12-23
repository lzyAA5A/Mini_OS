# struct (A:\MPYLIB\struct.py) — 二进制打包/解包（紧凑版，MiniPython）
# MiniPython 不支持 *args/bytes，所以接口用列表传值：
#   pack(fmt, values)   values 是值列表，返回字节串
#   unpack(fmt, data)   返回值的列表（无 tuple）
#   calcsize(fmt)       字节数
# fmt：可选 '<'（小端，默认）或 '>'（大端），再接 b B h H i I q Q x
#   x = 1 字节填充（pack 写 0 / unpack 跳过）
# 限制：不支持浮点格式 'f' 'd'；不支持重复计数（写 'iiii'）；Q 按有符号 64 位。
def _sz(c):
    if c == "b" or c == "B" or c == "x":
        return 1
    if c == "h" or c == "H":
        return 2
    if c == "i" or c == "I":
        return 4
    if c == "q" or c == "Q":
        return 8
    error("struct: bad format char '" + c + "'")


def calcsize(fmt):
    n = 0
    i = 0
    while i < len(fmt):
        c = fmt[i]
        if c != "<" and c != ">" and c != " ":
            n = n + _sz(c)
        i += 1
    return n


def _rv(s):
    r = ""
    i = len(s) - 1
    while i >= 0:
        r = r + s[i]
        i -= 1
    return r


def pack(fmt, values):
    out = ""
    big = 0
    vi = 0
    i = 0
    while i < len(fmt):
        c = fmt[i]
        if c == ">":
            big = 1
        elif c == "<":
            big = 0
        elif c != " ":
            if c == "x":
                out = out + chr(0)
            else:
                s = ""
                if c == "q" or c == "Q":
                    s = pack_i64(int(values[vi]))
                else:
                    w = _sz(c)
                    v = int(values[vi])
                    k = 0
                    while k < w:
                        s = s + chr((v // (256 ** k)) % 256)
                        k += 1
                vi += 1
                if big == 1:
                    s = _rv(s)
                out = out + s
        i += 1
    return out


def unpack(fmt, data):
    out = []
    off = 0
    big = 0
    i = 0
    while i < len(fmt):
        c = fmt[i]
        if c == ">":
            big = 1
        elif c == "<":
            big = 0
        elif c != " ":
            w = _sz(c)
            if c != "x":
                if c == "q" or c == "Q":
                    # 8 字节：最高字节当作有符号字节加在 2^56 上（避免 2^63 溢出）
                    hb = ord(data[off + 7])
                    if big == 1:
                        hb = ord(data[off])
                    v = 0
                    k = 0
                    while k < 7:
                        bi = off + k
                        if big == 1:
                            bi = off + 7 - k
                        v = v + ord(data[bi]) * (256 ** k)
                        k += 1
                    if hb >= 128:
                        hb = hb - 256
                    out.append(v + hb * 72057594037927936)
                else:
                    v = 0
                    k = 0
                    while k < w:
                        bi = off + k
                        if big == 0:
                            bi = off + w - 1 - k
                        v = v * 256 + ord(data[bi])
                        k += 1
                    if c == "b" or c == "h" or c == "i":
                        half = (256 ** w) // 2
                        if v >= half:
                            v = v - 2 * half
                    out.append(v)
            off = off + w
        i += 1
    return out
