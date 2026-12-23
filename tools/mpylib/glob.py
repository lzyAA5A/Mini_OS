# glob (A:\MPYLIB\glob.py) — 按通配符列文件
#   glob(pattern)  -> 路径列表（排序后）；只对最后一段做通配，如 "A:\\DOCS\\*.TXT"
# 依赖 os.listdir 与 fnmatch.fnmatch（大小写不敏感，适合 FAT/SD）。
import os
import fnmatch


def _cut(s, a, b):
    r = ""
    i = a
    while i < b:
        r = r + s[i]
        i += 1
    return r


def _lastslash(s):
    i = len(s) - 1
    while i >= 0:
        if s[i] == "/" or s[i] == "\\":
            return i
        i -= 1
    return -1


def glob(pathname):
    sep = _lastslash(pathname)
    if sep < 0:
        d = "."
        pat = pathname
        pre = ""
    else:
        d = _cut(pathname, 0, sep)
        if d == "":
            d = "."
        pat = _cut(pathname, sep + 1, len(pathname))
        pre = _cut(pathname, 0, sep + 1)
    r = []
    names = os.listdir(d)
    i = 0
    while i < len(names):
        nm = names[i]
        if fnmatch.fnmatch(nm, pat):
            r.append(pre + nm)
        i += 1
    r.sort()
    return r
