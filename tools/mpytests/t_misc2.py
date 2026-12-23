import string, operator, errno, stat, keyword
print("string_digits", string.digits)
print("string_len", len(string.hexdigits), len(string.printable))
print("op", operator.add(2, 3), operator.floordiv(7, 2), operator.neg(5))
print("errno", errno.ENOENT, stat.S_IFDIR, stat.S_IFREG)
print("kw", keyword.iskeyword("def"), keyword.iskeyword("dof"))
