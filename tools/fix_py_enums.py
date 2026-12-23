import re, pathlib
p = pathlib.Path(r"F:\1231\Mini_OS\src\interp_py.cpp")
s = p.read_text(encoding="utf-8")
s = s.replace(
    "enum Kind { NUM, STR, IDENT, LIST, BIN, UNARY, CALL, INDEX, METHOD } kind = NUM;",
    "enum Kind { E_NUM, E_STR, E_IDENT, E_LIST, E_BIN, E_UNARY, E_CALL, E_INDEX, E_METHOD } kind = E_NUM;",
)
for a, b in [("NUM", "E_NUM"), ("STR", "E_STR"), ("IDENT", "E_IDENT"), ("LIST", "E_LIST"),
             ("BIN", "E_BIN"), ("UNARY", "E_UNARY"), ("CALL", "E_CALL"), ("INDEX", "E_INDEX"),
             ("METHOD", "E_METHOD")]:
    s = s.replace("Expr::" + a, "Expr::" + b)
s = s.replace(
    "enum Type { NONE, INT, DOUBLE, STR, LIST, RANGE } t = NONE;",
    "enum Type { V_NONE, V_INT, V_DOUBLE, V_STR, V_LIST, V_RANGE } t = V_NONE;",
)
for a, b in [("NONE", "V_NONE"), ("INT", "V_INT"), ("DOUBLE", "V_DOUBLE"),
             ("STR", "V_STR"), ("LIST", "V_LIST"), ("RANGE", "V_RANGE")]:
    s = s.replace("Value::" + a, "Value::" + b)
s = s.replace(
    "enum Kind { EXPR, ASSIGN, AUG, IF, WHILE, FOR, DEF, RETURN, BREAK, CONTINUE, PASS } kind = EXPR;",
    "enum Kind { S_EXPR, S_ASSIGN, S_AUG, S_IF, S_WHILE, S_FOR, S_DEF, S_RETURN, S_BREAK, S_CONTINUE, S_PASS } kind = S_EXPR;",
)
for a, b in [("EXPR", "S_EXPR"), ("ASSIGN", "S_ASSIGN"), ("AUG", "S_AUG"), ("IF", "S_IF"),
             ("WHILE", "S_WHILE"), ("FOR", "S_FOR"), ("DEF", "S_DEF"), ("RETURN", "S_RETURN"),
             ("BREAK", "S_BREAK"), ("CONTINUE", "S_CONTINUE"), ("PASS", "S_PASS")]:
    s = s.replace("Stmt::" + a, "Stmt::" + b)
# unqualified uses inside Value setters
s = s.replace("x.t = INT;", "x.t = V_INT;")
s = s.replace("x.t = DOUBLE;", "x.t = V_DOUBLE;")
s = s.replace("x.t = STR;", "x.t = V_STR;")
s = s.replace("x.t = LIST;", "x.t = V_LIST;")
p.write_text(s, encoding="utf-8")
print("patched")
