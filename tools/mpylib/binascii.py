# binascii (A:\MPYLIB\binascii.py) — 十六进制编解码
# 字符串按字节语义：1 个字符 = 1 个字节（字符码 0..255，chr/ord 互转）。
#   hexlify(data) -> 小写十六进制字符串
#   unhexlify(s)  -> 字节串（非法输入抛 ValueError）
#   b2a_hex / a2b_hex 为 MicroPython 兼容别名
_HEXD = "0123456789abcdef"
_HEXU = "0123456789ABCDEF"


def _hv(ch):
    i = _HEXD.find(ch)
    if i >= 0:
        return i
    return _HEXU.find(ch)


def hexlify(data):
    r = ""
    i = 0
    n = len(data)
    while i < n:
        c = ord(data[i])
        if c < 0 or c > 255:
            error("ValueError: byte value out of range 0..255")
        r = r + _HEXD[c // 16] + _HEXD[c % 16]
        i += 1
    return r


def unhexlify(s):
    n = len(s)
    if n % 2 != 0:
        error("ValueError: odd-length hex string")
    r = ""
    i = 0
    while i < n:
        hi = _hv(s[i])
        lo = _hv(s[i + 1])
        if hi < 0 or lo < 0:
            error("ValueError: non-hex digit in hex string")
        r = r + chr(hi * 16 + lo)
        i += 2
    return r


def b2a_hex(data):
    return hexlify(data)


def a2b_hex(s):
    return unhexlify(s)
