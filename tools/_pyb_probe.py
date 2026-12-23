p = "B:\\TESTS\\X.CPP"
print("len", len(p))
print("idx", p[0], p[2], p[13])
n = 0
for ii in range(len(p)):
    n = n + 1
print("for", n)


def base_of(s):
    last = -1
    for ii in range(len(s)):
        c = s[ii]
        if c == "\\" or c == "/":
            last = ii
    out = ""
    for ii in range(last + 1, len(s)):
        out = out + s[ii]
    return out


print("base", base_of(p))
q = ["a", "bcd"]
print("list", len(q), q[1])
