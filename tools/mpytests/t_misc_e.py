import keyword, string, operator, errno, stat, os_path
print("kw", keyword.iskeyword("def"), keyword.iskeyword("dof"))
print("string_digits", string.digits)
print("string_len", len(string.hexdigits), len(string.printable))
print("op", operator.add(2, 3), operator.floordiv(7, 2), operator.neg(5))
print("errno", errno.ENOENT, stat.S_IFDIR, stat.S_IFREG)
print("join", os_path.join("A:\\DIR", "x.txt"))
print("splitext", os_path.splitext("readme.txt"))
print("dirbase", os_path.dirname("A:\\DIR\\x.txt"), os_path.basename("A:\\DIR\\x.txt"))
