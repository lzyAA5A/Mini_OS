import pathlib
p = pathlib.Path(r"F:\1231\Mini_OS\src\compiler.cpp")
s = p.read_text(encoding="utf-8")
s = s.replace("    BIN,\n", "    BINOP,\n")
s = s.replace("CExpr::BIN", "CExpr::BINOP")
p.write_text(s, encoding="utf-8")
print("ok")
