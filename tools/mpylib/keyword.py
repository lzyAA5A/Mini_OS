# keyword (A:\MPYLIB\keyword.py) — Python 关键字表 + iskeyword
# 注意：MiniPython 不支持跨行字面量，列表按行拼接。
keywords = ["False", "None", "True", "and", "as", "assert", "async", "await"]
keywords = keywords + ["break", "class", "continue", "def", "del", "elif", "else", "except"]
keywords = keywords + ["finally", "for", "from", "global", "if", "import", "in", "is"]
keywords = keywords + ["lambda", "nonlocal", "not", "or", "pass", "raise", "return"]
keywords = keywords + ["try", "while", "with", "yield"]


def iskeyword(w):
    return w in keywords
