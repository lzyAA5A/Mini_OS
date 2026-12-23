# fnmatch (A:\MPYLIB\fnmatch.py) — 通配符匹配
#   fnmatch(name, pat)      大小写不敏感（Windows/FAT 风格，适合 A:/B: 路径）
#   fnmatchcase(name, pat)  大小写敏感
#   filter(names, pat)      返回 names 里匹配 pat 的列表
# 支持 * ? 与 [abc] [a-z] [!xy]（`]` 必需闭合，未闭合按普通字符处理前会报错）
def _match(n, ni, p, pi):
    while pi < len(p):
        pc = p[pi]
        if pc == "*":
            while pi < len(p) and p[pi] == "*":
                pi += 1
            if pi >= len(p):
                return True
            while ni <= len(n):
                if _match(n, ni, p, pi):
                    return True
                ni += 1
            return False
        if pc == "?":
            if ni >= len(n):
                return False
            ni += 1
            pi += 1
            continue
        if pc == "[":
            if ni >= len(n):
                return False
            j = pi + 1
            neg = False
            if j < len(p):
                if p[j] == "!" or p[j] == "^":
                    neg = True
                    j += 1
            matched = False
            first = True
            while j < len(p):
                if p[j] == "]" and first == False:
                    break
                first = False
                if j + 2 < len(p) and p[j + 1] == "-" and p[j + 2] != "]":
                    lo = ord(p[j])
                    hi = ord(p[j + 2])
                    c = ord(n[ni])
                    if c >= lo and c <= hi:
                        matched = True
                    j += 3
                else:
                    if p[j] == n[ni]:
                        matched = True
                    j += 1
            if j >= len(p):
                return False
            if matched == neg:
                return False
            ni += 1
            pi = j + 1
            continue
        if ni >= len(n):
            return False
        if n[ni] != pc:
            return False
        ni += 1
        pi += 1
    return ni == len(n)


def fnmatchcase(name, pat):
    return _match(name, 0, pat, 0)


def fnmatch(name, pat):
    return _match(name.lower(), 0, pat.lower(), 0)


def filter(names, pat):
    r = []
    i = 0
    while i < len(names):
        if fnmatch(names[i], pat):
            r.append(names[i])
        i += 1
    return r
