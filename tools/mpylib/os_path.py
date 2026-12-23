# MiniPython os_path (A:\MPYLIB\os_path.py)
# os.path 的扁平版（MiniPython 不支持包/点号模块名）。
# 多返回值用 2 元素 list 代替 tuple：split/splitext 返回 [head, tail] / [root, ext]。


def _lastslash(p):
    i = len(p) - 1
    while i >= 0:
        if p[i] == "\\" or p[i] == "/":
            return i
        i -= 1
    return -1


def _sub(s, a, b):
    r = ""
    k = a
    while k < b:
        if k >= 0 and k < len(s):
            r = r + s[k]
        k += 1
    return r


def join(a, b):
    if b.startswith("\\") or b.startswith("/"):
        return b
    if len(b) >= 2 and b[1] == ":":
        return b
    if a.endswith("\\") or a.endswith("/"):
        return a + b
    return a + "\\" + b


def split(p):
    i = _lastslash(p)
    if i < 0:
        return ["", p]
    if i == 0:
        return [p[0], _sub(p, 1, len(p))]
    return [_sub(p, 0, i), _sub(p, i + 1, len(p))]


def dirname(p):
    i = _lastslash(p)
    if i < 0:
        return ""
    if i == 0:
        return p[0]
    return _sub(p, 0, i)


def basename(p):
    i = _lastslash(p)
    if i < 0:
        return p
    return _sub(p, i + 1, len(p))


def splitext(p):
    i = _lastslash(p)
    d = len(p) - 1
    while d > i:
        if p[d] == ".":
            return [_sub(p, 0, d), _sub(p, d, len(p))]
        d -= 1
    return [p, ""]


def isabs(p):
    if p.startswith("\\") or p.startswith("/"):
        return True
    if len(p) >= 2 and p[1] == ":":
        return True
    return False


def normpath(p):
    return p


def exists(p):
    return file_exists(p)


def abspath(p):
    if isabs(p):
        return p
    return join(getcwd(), p)
