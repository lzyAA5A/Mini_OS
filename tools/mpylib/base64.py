# base64 (A:\MPYLIB\base64.py) — RFC 4648 标准字母表
# 字符串按字节语义（1 字符 = 1 字节）。
#   b64encode(data) / b64decode(s)
#   urlsafe_b64encode / urlsafe_b64decode（+ / 换成 - _）
_B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"


def b64encode(data):
    r = ""
    i = 0
    n = len(data)
    while i + 2 < n:
        a = ord(data[i])
        b = ord(data[i + 1])
        c = ord(data[i + 2])
        r = r + _B64[a // 4] + _B64[(a % 4) * 16 + b // 16]
        r = r + _B64[(b % 16) * 4 + c // 64] + _B64[c % 64]
        i += 3
    rem = n - i
    if rem == 1:
        a = ord(data[i])
        r = r + _B64[a // 4] + _B64[(a % 4) * 16] + "=="
    elif rem == 2:
        a = ord(data[i])
        b = ord(data[i + 1])
        r = r + _B64[a // 4] + _B64[(a % 4) * 16 + b // 16] + _B64[(b % 16) * 4] + "="
    return r


def b64decode(s):
    out = ""
    i = 0
    n = len(s)
    while i + 3 < n:
        c0 = s[i]
        c1 = s[i + 1]
        c2 = s[i + 2]
        c3 = s[i + 3]
        if c0 == "=" or c1 == "=":
            break
        v0 = _B64.find(c0)
        v1 = _B64.find(c1)
        if v0 < 0 or v1 < 0:
            error("ValueError: invalid base64 string")
        out = out + chr(v0 * 4 + v1 // 16)
        if c2 != "=":
            v2 = _B64.find(c2)
            if v2 < 0:
                error("ValueError: invalid base64 string")
            out = out + chr((v1 % 16) * 16 + v2 // 4)
            if c3 != "=":
                v3 = _B64.find(c3)
                if v3 < 0:
                    error("ValueError: invalid base64 string")
                out = out + chr((v2 % 4) * 64 + v3)
        i += 4
    return out


def urlsafe_b64encode(data):
    return b64encode(data).replace("+", "-").replace("/", "_")


def urlsafe_b64decode(s):
    return b64decode(s.replace("-", "+").replace("_", "/"))
