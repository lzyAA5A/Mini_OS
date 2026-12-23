# minver:1.0 mem:1024KB
# MiniC++ compiler -- port of src/compiler.cpp (lexCpp / CppParser / CodeGen /
# stripExtToExe / cc_proc_entry / parse_exe_decl) into the MiniPython subset.
# Put on the SD card as B:\BIN\CC.PY and run  CC <source.cpp> : it writes
# <source>.EXE (MINIEXE1) which vm_proc_entry runs.
#
# Written strictly inside the MiniPython subset: no dict, no tuple, no slicing,
# no class, no default args, no try/except, no bitwise operators, no f-strings.
# All module level names are UPPERCASE and all function locals are lowercase, so
# a function never accidentally creates a local instead of writing the global.
#
# Structure (kept memory-flat on purpose -- the ESP32 has no PSRAM):
#   * the lexer is streaming (a 16-token ring of parallel lists, no token array)
#   * bytecode is kept as <=24 byte string chunks (patching rewrites one chunk)
#   * the expression AST is a small recycled node pool: statements are parsed
#     and generated in one pass, only the current statement's nodes are live
#   * the top level is walked three times:
#        pass 1 (s_program)  allocates global slots + the function table, skips
#                            bodies by counting braces
#        pass 2 (c_program)  emits the global initialiser code, skips bodies
#        pass 3 (p_funcbody) re-lexes each body from its saved offset and emits
#                            it (so globals come first, then CALL main;HALT)
#     this keeps the exact layout compiler.cpp produces:
#        [global init code][CALL main][HALT][function bodies in definition order]
#   * recursion depth stays under ~45 frames (MiniPython aborts at 64): the
#     precedence chain is iterative (p_bin precedence climbing) and long
#     left-associative operator chains are flattened in g_expr.

# ---------------------------------------------------------------------------
# token kinds
# ---------------------------------------------------------------------------
K_END = 0
K_IDENT = 1
K_NUMI = 2
K_STR = 3
K_CHAR = 4
K_OP = 5
K_NUMF = 6

# expression node kinds
EK_NUMI = 0
EK_NUMD = 1
EK_STR = 2
EK_IDENT = 3
EK_UNARY = 4
EK_BIN = 5
EK_ASSIGN = 6
EK_AUG = 7
EK_TERN = 8
EK_CALL = 9
EK_INDEX = 10
EK_INC = 11

# bytecode opcodes (must match enum Op in src/compiler.cpp)
OP_PUSH_I64 = 1
OP_PUSH_DBL = 2
OP_PUSH_STR = 3
OP_LD_LOCAL = 4
OP_ST_LOCAL = 5
OP_LD_GLOBAL = 6
OP_ST_GLOBAL = 7
OP_LD_ARR_LOCAL = 8
OP_ST_ARR_LOCAL = 9
OP_ST_ARR_LOCAL_KEEP = 10
OP_LD_ARR_GLOBAL = 11
OP_ST_ARR_GLOBAL = 12
OP_ST_ARR_GLOBAL_KEEP = 13
OP_ADD = 14
OP_SUB = 15
OP_MUL = 16
OP_DIV = 17
OP_MOD = 18
OP_NEG = 19
OP_NOT = 20
OP_EQ = 21
OP_NE = 22
OP_LT = 23
OP_GT = 24
OP_LE = 25
OP_GE = 26
OP_JMP = 27
OP_JZ = 28
OP_JNZ = 29
OP_CALL = 30
OP_RET = 31
OP_DUP = 32
OP_POP = 33
OP_PRINT = 34
OP_PRINTNL = 35
OP_READ_INT = 36
OP_READ_STR = 37
OP_HALT = 38
OP_PRINTF = 39
OP_MATH1 = 40
OP_MATH2 = 41
OP_GETCHAR = 42
OP_READLINE = 43
OP_ASORT = 44
OP_AREV = 45
OP_AFIND = 46
OP_SLEN = 47
OP_SCHAR = 48
OP_SCHR = 49
OP_SSUB = 50
OP_SFIND = 51
OP_SPRINTF = 52
OP_TIME = 53
OP_RAND = 54
OP_ARRRED = 55

# compiler builtins (opcode fn numbers, see MINIEXE_EXT_STDLIB.md)
# note: the word tables below are space-separated STRINGS (not lists) -
# a 100-char string costs ~110 B, the same table as a list of Values costs
# 1.3-2.6 KB on the device (80 B per slot + vector capacity doubling).
MATHS1 = "sqrt fabs floor ceil round trunc sin cos tan asin acos atan exp log log10 sinh cosh tanh log2 cbrt"
MATHS2 = "pow fmod atan2"
INC_SEEN = []

GID_OFF = 500000
NOTFOUND = -1

TYPEWORDS = ",int,long,short,char,bool,unsigned,signed,float,double,void,auto,size_t,string,const,static,inline,constexpr,mutable,volatile,register,extern,"
QUALS = ",const,static,inline,constexpr,mutable,volatile,register,extern,"
NUMTYPE = ",int,long,short,bool,unsigned,signed,auto,size_t,float,double,"
COPS2 = ",==,!=,<=,>=,&&,||,++,--,+=,-=,*=,/=,%=,<<,>>,::,"
COPS1 = "+-*/%<>=(){}[];,.?:!&"
BUILTIN_HDRS = ",iostream,string,cstdio,cstdlib,cmath,stdio.h,stdlib.h,string.h,math.h,algorithm,vector,std.h,cstring,cctype,ctime,climits,cassert,cstdint,ctype.h,time.h,limits.h,assert.h,stdint.h,"

# ---------------------------------------------------------------------------
# module state
# ---------------------------------------------------------------------------
SRC = ""
SLEN = 0
LXP = 0
LXL = 1
LXS = 1
TK_K = []
TK_S = []
TK_I = []
TK_P = []
TKP = 0

CB = []
CCH = 64
CPOS = 0
STRS = []

GNAME = []
GFL = []
GPK = []
NGLOB = 0

FNAME = []
# 每个函数 2 个 int（list 容量翻倍：6 个 int/函数在 36 函数时占 20.5 KB，
# 2 个只占 10.3 KB）：
#   FINT[fid*2+0] = line + param0*1e6 + bodyP*1e12
#   FINT[fid*2+1] = bodyL + enter*1e6 + slots*1e12
# enter: 0 = 未生成/未入队，1 = 已入队待生成，>=5 = 已生成（函数体至少从
# 偏移 5 开始：全局初始化 + CALL main(4) + HALT(1)），故不再需要可达性队列
FINT = []

# 形参：PNAMES 是一条拼接起来的大字符串，PPK[pid] 打包
#   isstr + len*2 + start*200 + (next+1)*200000000
PNAMES = ""
PPK = []

VNAME = []
VFL = []
VPK = []
VN = 0
SCVARS = []
SCDEPTH = 0
NEXTSLOT = 0
MAXSLOT = 0

EX_KL = []
EX_S = []
EX_AB = []
EX_CN = []
EN = 0
EBASE = 0

LC_DEPTH = 0
LC_BRK = []
LC_CON = []
LC_KN = []
LC_TGT = []
LC_LB = []
LC_LC = []

BBUF = []
BCT = ""
BCTL = []
CHARB = ""
TY_STR = 0
TY_VOID = 0
MINVER = 100
MEMKB = 60
BOM_BYTES = chr(239) + chr(187) + chr(191)

# ---------------------------------------------------------------------------
# errors
# ---------------------------------------------------------------------------
def serr(msg, ln):
    error("Compile error: " + msg + " (source line " + str(ln) + ")")


# ---------------------------------------------------------------------------
# chunked string builder (avoids quadratic charges on string concatenation)
# ---------------------------------------------------------------------------
def bb_new():
    BBUF = []
    BCT = ""
    BCTL = []


def bb_add(s):
    n = len(s)
    if n == 0:
        return
    # 每个 BBUF 条目 = 一个 MiniPython 列表元素（Value 80B + 长字符串），所以
    # 条目越大越省堆。小块（≤24 字符）先攒进 BCT 字符串（≤24 字符的拼接不计费），
    # 攒满 24 字符塞进 BCTL；BCTL 满 4 块（≈96 字符）就 join 成一个大条目放进
    # BBUF（一次计费 96 字节，约 1 字节/字符，和旧方案同量级）。
    # 7.4KB 源：BBUF ≈ 77 条 × 185B ≈ 14KB（旧方案 440 条 × 113B ≈ 50KB）。
    if n > 24:
        if BCT != "":
            BCTL.append(BCT)
            BCT = ""
        if len(BCTL) > 0:
            j = join(BCTL)
            BBUF.append(j)
            BCTL = []
        BBUF.append(s)
        return
    if len(BCT) + n > 24:
        BCTL.append(BCT)
        BCT = ""
        if len(BCTL) >= 4:
            j = join(BCTL)
            BBUF.append(j)
            BCTL = []
    BCT = BCT + s


def bb_get():
    if BCT != "":
        BCTL.append(BCT)
        BCT = ""
    if len(BCTL) > 0:
        j = join(BCTL)
        BBUF.append(j)
        BCTL = []
    out = join(BBUF)
    BBUF = []
    BCT = ""
    BCTL = []
    return out


def bb_u32(v):
    bb_add(chr(v % 256) + chr((v // 256) % 256) + chr((v // 65536) % 256) + chr((v // 16777216) % 256))


# ---------------------------------------------------------------------------
# code buffer: list of <=24 byte string chunks (patching by chunk rewrite)
# ---------------------------------------------------------------------------
def em(b):
    n = len(CB)
    if n == 0:
        CB.append(chr(b))
    else:
        last = CB[n - 1]
        if len(last) >= CCH:
            CB.append(chr(b))
        else:
            CB[n - 1] = last + chr(b)
    CPOS = CPOS + 1


def capp(s):
    m = len(s)
    i = 0
    while i < m:
        if len(CB) == 0:
            CB.append("")
        last = CB[len(CB) - 1]
        room = CCH - len(last)
        if room <= 0:
            CB.append("")
            continue
        take = m - i
        if take > room:
            take = room
        add = ""
        for k in range(take):
            add = add + s[i + k]
        CB[len(CB) - 1] = last + add
        i = i + take
    CPOS = CPOS + m


def em16(op, v):
    em(op)
    em(v % 256)
    em((v // 256) % 256)


def em32v(v):
    em(v % 256)
    em((v // 256) % 256)
    em((v // 65536) % 256)
    em((v // 16777216) % 256)


def em_u16(v):
    em(v % 256)
    em((v // 256) % 256)


def emj(op):
    em(op)
    off = CPOS
    em(0)
    em(0)
    em(0)
    em(0)
    return off


def em_i64v(v):
    x = v
    for ii in range(8):
        b = x % 256
        em(b)
        x = (x - b) // 256


def setb(o, v):
    ci = o // CCH
    co = o % CCH
    ch = CB[ci]
    nn = ""
    for k in range(len(ch)):
        if k == co:
            nn = nn + chr(v)
        else:
            nn = nn + ch[k]
    CB[ci] = nn


def patch(off, tgt):
    setb(off, tgt % 256)
    setb(off + 1, (tgt // 256) % 256)
    setb(off + 2, (tgt // 65536) % 256)
    setb(off + 3, (tgt // 16777216) % 256)


def str_index(s):
    for ii in range(len(STRS)):
        if STRS[ii] == s:
            return ii
    STRS.append(s)
    return len(STRS) - 1


# ---------------------------------------------------------------------------
# character helpers
# ---------------------------------------------------------------------------
def chtoi(c):
    for ii in range(len(CHARB)):
        if CHARB[ii] == c:
            return ii
    return -1


def is_alpha_ch(c):
    if c >= "a" and c <= "z":
        return 1
    if c >= "A" and c <= "Z":
        return 1
    return 0


def is_word_ch(c):
    if is_alpha_ch(c) != 0:
        return 1
    if c >= "0" and c <= "9":
        return 1
    if c == "_":
        return 1
    return 0


def build_charb():
    bb_new()
    for ii in range(256):
        bb_add(chr(ii))
    CHARB = bb_get()


# ---------------------------------------------------------------------------
# lexer (streaming, with a small lookahead token buffer)
# ---------------------------------------------------------------------------
def reset_lex():
    LXP = 0
    LXL = 1
    LXS = 1
    TK_K = []
    TK_S = []
    TK_I = []
    TK_P = []
    TKP = 0


def lx_emit(k, ln, s, iv, dv, ps):
    TK_K.append(k * 100000 + ln)
    TK_S.append(s)
    TK_I.append(iv)
    TK_P.append(ps)


def lx_token():
    n = SLEN
    while 1:
        if LXP >= n:
            lx_emit(K_END, LXL, "", 0, 0.0, LXP)
            return
        c = SRC[LXP]
        if c == "\n":
            LXL = LXL + 1
            LXP = LXP + 1
            LXS = 1
            continue
        if c == "\r":
            LXP = LXP + 1
            continue
        if c == " " or c == "\t":
            LXP = LXP + 1
            continue
        if c == "/":
            if LXP + 1 < n:
                c2 = SRC[LXP + 1]
                if c2 == "/":
                    while LXP < n:
                        if SRC[LXP] == "\n":
                            break
                        LXP = LXP + 1
                    continue
                if c2 == "*":
                    LXP = LXP + 2
                    while LXP + 1 < n:
                        if SRC[LXP] == "*" and SRC[LXP + 1] == "/":
                            break
                        if SRC[LXP] == "\n":
                            LXL = LXL + 1
                        LXP = LXP + 1
                    if LXP + 1 < n:
                        LXP = LXP + 2
                    else:
                        LXP = n
                    continue
        if c == "#" and LXS == 1:
            while LXP < n:
                if SRC[LXP] == "\n":
                    break
                LXP = LXP + 1
            continue
        LXS = 0
        tokpos = LXP
        if c == "\"":
            LXP = LXP + 1
            cl = []
            closed = 0
            while LXP < n:
                d = SRC[LXP]
                LXP = LXP + 1
                if d == "\"":
                    closed = 1
                    break
                if d == "\\" and LXP < n:
                    e = SRC[LXP]
                    LXP = LXP + 1
                    if e == "n":
                        cl.append(chr(10))
                    elif e == "t":
                        cl.append(chr(9))
                    elif e == "r":
                        cl.append(chr(13))
                    elif e == "0":
                        cl.append(chr(0))
                    elif e == "\\":
                        cl.append(chr(92))
                    elif e == "\"":
                        cl.append(chr(34))
                    else:
                        cl.append(e)
                else:
                    cl.append(d)
            if closed == 0:
                serr("unterminated string", LXL)
            lx_emit(K_STR, LXL, join(cl), 0, 0.0, tokpos)
            return
        if c == "'":
            LXP = LXP + 1
            v = 0
            if LXP < n:
                d = SRC[LXP]
                LXP = LXP + 1
                if d == "\\" and LXP < n:
                    e = SRC[LXP]
                    LXP = LXP + 1
                    if e == "n":
                        v = 10
                    elif e == "t":
                        v = 9
                    elif e == "0":
                        v = 0
                    elif e == "\\":
                        v = 92
                    elif e == "'":
                        v = 39
                    else:
                        v = chtoi(e)
                else:
                    v = chtoi(d)
            if LXP >= n:
                serr("unterminated char literal", LXL)
            if SRC[LXP] != "'":
                serr("unterminated char literal", LXL)
            LXP = LXP + 1
            lx_emit(K_CHAR, LXL, "", v, 0.0, tokpos)
            return
        if c >= "0" and c <= "9":
            st = LXP
            isf = 0
            while LXP < n:
                cc = SRC[LXP]
                if cc >= "0" and cc <= "9":
                    LXP = LXP + 1
                else:
                    break
            if LXP + 1 < n:
                if SRC[LXP] == "." and SRC[LXP + 1] >= "0" and SRC[LXP + 1] <= "9":
                    isf = 1
                    LXP = LXP + 1
                    while LXP < n:
                        cc = SRC[LXP]
                        if cc >= "0" and cc <= "9":
                            LXP = LXP + 1
                        else:
                            break
            endnum = LXP
            while LXP < n:
                sc = SRC[LXP]
                if sc == "u" or sc == "U" or sc == "l" or sc == "L":
                    LXP = LXP + 1
                else:
                    break
            if isf == 0:
                iv = 0
                for kk in range(st, endnum):
                    iv = iv * 10 + int(SRC[kk])
                lx_emit(K_NUMI, LXL, "", iv, 0.0, tokpos)
            else:
                tot = 0
                fcnt = 0
                seendot = 0
                for kk in range(st, endnum):
                    ch = SRC[kk]
                    if ch == ".":
                        seendot = 1
                    else:
                        tot = tot * 10 + int(ch)
                        if seendot == 1:
                            fcnt = fcnt + 1
                dv = tot / 1
                if fcnt > 0:
                    p = 1.0
                    for kk in range(fcnt):
                        p = p * 10.0
                    dv = tot / p
                lx_emit(K_NUMF, LXL, pack_double(dv), 0, 0.0, tokpos)
            return
        if is_alpha_ch(c) != 0 or c == "_":
            st = LXP
            LXP = LXP + 1
            while LXP < n:
                cc = SRC[LXP]
                if is_word_ch(cc) != 0:
                    LXP = LXP + 1
                else:
                    break
            nm = ""
            for kk in range(st, LXP):
                nm = nm + SRC[kk]
            lx_emit(K_IDENT, LXL, nm, 0, 0.0, tokpos)
            return
        if LXP + 1 < n:
            two = SRC[LXP] + SRC[LXP + 1]
            if word_in(two, COPS2) != 0:
                LXP = LXP + 2
                lx_emit(K_OP, LXL, two, 0, 0.0, tokpos)
                return
        if c in COPS1:
            LXP = LXP + 1
            lx_emit(K_OP, LXL, c, 0, 0.0, tokpos)
            return
        serr("unexpected character '" + c + "'", LXL)


def tk_need(nn):
    while len(TK_K) <= TKP + nn:
        lx_token()


def tk_adv():
    TKP = TKP + 1
    if TKP >= 5:
        # compact early: the ring never exceeds 8 entries (cap 8 = 696 B per
        # list on the device instead of 16 = 1336 B)
        nk = []
        ns = []
        ni = []
        np = []
        for ii in range(TKP, len(TK_K)):
            nk.append(TK_K[ii])
            ns.append(TK_S[ii])
            ni.append(TK_I[ii])
            np.append(TK_P[ii])
        TK_K = nk
        TK_S = ns
        TK_I = ni
        TK_P = np
        TKP = 0


def tk_k():
    tk_need(0)
    return TK_K[TKP] // 100000


def tk_ln():
    tk_need(0)
    return TK_K[TKP] % 100000


def tk_s():
    tk_need(0)
    return TK_S[TKP]


def tk_iv():
    tk_need(0)
    return TK_I[TKP]


def tk_p():
    tk_need(0)
    return TK_P[TKP]


def tk_kn(nn):
    tk_need(nn)
    return TK_K[TKP + nn] // 100000


def tk_sn(nn):
    tk_need(nn)
    return TK_S[TKP + nn]


def is_op(o):
    tk_need(0)
    if TK_K[TKP] // 100000 != K_OP:
        return 0
    if TK_S[TKP] == o:
        return 1
    return 0


def is_kw(w):
    tk_need(0)
    if TK_K[TKP] // 100000 != K_IDENT:
        return 0
    if TK_S[TKP] == w:
        return 1
    return 0


def expect_op(o):
    if is_op(o) == 0:
        serr("expected '" + o + "' got '" + tk_s() + "'", tk_ln())
    tk_adv()


# ---------------------------------------------------------------------------
# variable tables
# ---------------------------------------------------------------------------
def find_global(nm):
    # last declaration wins (std::map operator[] overwrites), like compiler.cpp
    ii = len(GNAME) - 1
    while ii >= 0:
        if GNAME[ii] == nm:
            return ii
        ii = ii - 1
    return -1


def find_func(nm):
    ii = len(FNAME) - 1
    while ii >= 0:
        if FNAME[ii] == nm:
            return ii
        ii = ii - 1
    return -1


# --- packed function records (see the FINT comment) ------------------------
def f_line(fid):
    return FINT[fid * 2] % 1000000


def f_par0(fid):
    return (FINT[fid * 2] // 1000000) % 1000000 - 1


def f_bodyp(fid):
    return FINT[fid * 2] // 1000000000000


def f_bodyl(fid):
    return FINT[fid * 2 + 1] % 1000000


def f_enter(fid):
    return (FINT[fid * 2 + 1] // 1000000) % 1000000


def f_slots(fid):
    return FINT[fid * 2 + 1] // 1000000000000


def f_set_enter(fid, v):
    # keeps bodyL; only valid while slots == 0
    FINT[fid * 2 + 1] = FINT[fid * 2 + 1] % 1000000 + v * 1000000


def f_set_slots(fid, v):
    # keeps bodyL and enter
    FINT[fid * 2 + 1] = FINT[fid * 2 + 1] % 1000000000000 + v * 1000000000000


# --- packed parameter records (see the PPK comment) ------------------------
def ppk_str(pid):
    return PPK[pid] % 2


def ppk_len(pid):
    return (PPK[pid] // 2) % 100


def ppk_start(pid):
    return (PPK[pid] // 200) % 1000000


def ppk_next(pid):
    return PPK[pid] // 200000000 - 1


def push_scope():
    if SCDEPTH >= len(SCVARS):
        SCVARS.append([])
    else:
        SCVARS[SCDEPTH] = []
    SCDEPTH = SCDEPTH + 1


def pop_scope():
    SCDEPTH = SCDEPTH - 1


def scope_decl(vid):
    SCVARS[SCDEPTH - 1].append(vid)


def add_local(nm, isstr, isarr, size):
    v = VN
    VN = VN + 1
    fl = isstr + isarr * 2
    pk = size + NEXTSLOT * 4096
    if v < len(VNAME):
        VNAME[v] = nm
        VFL[v] = fl
        VPK[v] = pk
    else:
        VNAME.append(nm)
        VFL.append(fl)
        VPK.append(pk)
    NEXTSLOT = NEXTSLOT + size
    if NEXTSLOT > MAXSLOT:
        MAXSLOT = NEXTSLOT
    return v


def lookup(nm):
    d = SCDEPTH - 1
    while d >= 0:
        lst = SCVARS[d]
        ii = len(lst) - 1
        while ii >= 0:
            if VNAME[lst[ii]] == nm:
                return lst[ii]
            ii = ii - 1
        d = d - 1
    gi = find_global(nm)
    if gi >= 0:
        return GID_OFF + gi
    return NOTFOUND


def v_isstr(v):
    if v >= GID_OFF:
        return GFL[v - GID_OFF] % 2
    return VFL[v] % 2


def v_isarr(v):
    if v >= GID_OFF:
        return (GFL[v - GID_OFF] // 2) % 2
    return (VFL[v] // 2) % 2


def v_size(v):
    if v >= GID_OFF:
        return GPK[v - GID_OFF] % 4096
    return VPK[v] % 4096


def v_slot(v):
    if v >= GID_OFF:
        return GPK[v - GID_OFF] // 4096
    return VPK[v] // 4096


def v_isglob(v):
    if v >= GID_OFF:
        return 1
    return 0


# ---------------------------------------------------------------------------
# expression node pool (recycled per statement via EN / EBASE)
# ---------------------------------------------------------------------------
def ex_k(e):
    return EX_KL[e] // 20000000


def ex_ln(e):
    return (EX_KL[e] // 2) % 10000000


def ex_flag(e):
    return EX_KL[e] % 2


def ex_a(e):
    return (EX_AB[e] // 65536) - 1


def ex_b(e):
    return (EX_AB[e] % 65536) - 1


def ex_c(e):
    return (EX_CN[e] // 65536) - 1


def ex_n(e):
    return (EX_CN[e] % 65536) - 1


def ex_seta(e, v):
    EX_AB[e] = (v + 1) * 65536 + (EX_AB[e] % 65536)


def ex_setb(e, v):
    EX_AB[e] = (EX_AB[e] // 65536) * 65536 + (v + 1)


def ex_setc(e, v):
    EX_CN[e] = (v + 1) * 65536 + (EX_CN[e] % 65536)


def ex_setn(e, v):
    EX_CN[e] = (EX_CN[e] // 65536) * 65536 + (v + 1)


def xnew(kind, ln):
    # EX_KL packs kind*2e7 + line*2 + flag (flag: INC prefix / unused);
    # NUMI keeps its literal as the 8-byte pack_i64() string in EX_S, so the
    # separate EX_V list is gone (one 80 B-per-slot list less on the device)
    i = EN
    EN = EN + 1
    kl = kind * 20000000 + ln * 2
    if i < len(EX_KL):
        EX_KL[i] = kl
        EX_S[i] = ""
        EX_AB[i] = 0
        EX_CN[i] = 0
    else:
        EX_KL.append(kl)
        EX_S.append("")
        EX_AB.append(0)
        EX_CN.append(0)
    return i


# ---------------------------------------------------------------------------
# type spec / expression parser
# ---------------------------------------------------------------------------
def word_in(w, t):
    # t is a COMMA-separated table; the delimiters make the substring test
    # exact (no false prefix/suffix hits) and it costs 1 BIN op instead of a
    # mini-loop - the loop version was 45% of all compile instructions.
    if len(w) == 0:
        return 0
    return ("," + w + ",") in t


def is_type_start():
    if tk_k() == K_IDENT:
        if word_in(tk_s(), TYPEWORDS) != 0:
            return 1
        if tk_s() == "std" and tk_sn(1) == "::" and tk_kn(2) == K_IDENT and tk_sn(2) == "string":
            return 1
    return 0


def p_typespec():
    sawchar = 0
    sawstar = 0
    sawstr = 0
    sawvoid = 0
    while 1:
        if tk_k() == K_IDENT:
            s = tk_s()
            if s == "std" and tk_sn(1) == "::" and tk_kn(2) == K_IDENT and tk_sn(2) == "string":
                sawstr = 1
                tk_adv()
                tk_adv()
                tk_adv()
                continue
            if word_in(s, QUALS) != 0:
                tk_adv()
                continue
            if word_in(s, NUMTYPE) != 0:
                tk_adv()
                continue
            if s == "char":
                sawchar = 1
                tk_adv()
                continue
            if s == "string":
                sawstr = 1
                tk_adv()
                continue
            if s == "void":
                sawvoid = 1
                tk_adv()
                continue
        break
    while is_op("*") != 0 or is_op("&") != 0:
        sawstar = 1
        tk_adv()
    TY_STR = 0
    if sawstr != 0:
        TY_STR = 1
    if sawchar != 0 and sawstar != 0:
        TY_STR = 1
    TY_VOID = 0
    if sawvoid != 0 and sawstar == 0 and sawstr == 0:
        TY_VOID = 1


def binprec(o):
    if o == "||":
        return 1
    if o == "&&":
        return 2
    if o == "==" or o == "!=" or o == "<" or o == ">" or o == "<=" or o == ">=":
        return 3
    if o == "+" or o == "-":
        return 4
    if o == "*" or o == "/" or o == "%":
        return 5
    return 0


def p_assign():
    l = p_ternary()
    if is_op("=") != 0:
        ln = tk_ln()
        tk_adv()
        r = p_assign()
        lk = ex_k(l)
        if lk != EK_IDENT and lk != EK_INDEX:
            serr("cannot assign to this expression", ln)
        e = xnew(EK_ASSIGN, ln)
        ex_seta(e, l)
        ex_setb(e, r)
        return e
    if is_op("+=") != 0 or is_op("-=") != 0 or is_op("*=") != 0 or is_op("/=") != 0 or is_op("%=") != 0:
        ln = tk_ln()
        op = tk_s()
        tk_adv()
        r = p_assign()
        if ex_k(l) != EK_IDENT:
            serr("augmented assignment needs variable", ln)
        e = xnew(EK_AUG, ln)
        EX_S[e] = op
        ex_seta(e, l)
        ex_setb(e, r)
        return e
    return l


def p_ternary():
    c = p_bin(1)
    if is_op("?") != 0:
        ln = tk_ln()
        tk_adv()
        te = p_assign()
        expect_op(":")
        fe = p_ternary()
        e = xnew(EK_TERN, ln)
        ex_seta(e, c)
        ex_setb(e, te)
        ex_setc(e, fe)
        return e
    return c


def p_bin(minp):
    l = p_unary()
    while 1:
        if tk_k() != K_OP:
            break
        o = tk_s()
        pr = binprec(o)
        if pr == 0:
            break
        if pr < minp:
            break
        ln = tk_ln()
        tk_adv()
        r = p_bin(pr + 1)
        e = xnew(EK_BIN, ln)
        EX_S[e] = o
        ex_seta(e, l)
        ex_setb(e, r)
        l = e
    return l


def p_unary():
    if is_op("++") != 0 or is_op("--") != 0:
        o = tk_s()
        ln = tk_ln()
        tk_adv()
        x = p_postfix()
        if ex_k(x) != EK_IDENT:
            serr("++/-- needs a variable", ln)
        e = xnew(EK_INC, ln)
        EX_S[e] = o
        EX_KL[e] = EX_KL[e] + 1
        ex_seta(e, x)
        return e
    if is_op("-") != 0 or is_op("+") != 0 or is_op("!") != 0:
        o = tk_s()
        ln = tk_ln()
        tk_adv()
        x = p_unary()
        e = xnew(EK_UNARY, ln)
        EX_S[e] = o
        ex_seta(e, x)
        return e
    return p_postfix()


def p_postfix():
    e = p_atom()
    while 1:
        if is_op("[") != 0:
            ln = tk_ln()
            tk_adv()
            idx = p_assign()
            expect_op("]")
            if ex_k(e) != EK_IDENT:
                serr("indexing needs an array name", ln)
            x = xnew(EK_INDEX, ln)
            ex_seta(x, e)
            ex_setb(x, idx)
            e = x
            continue
        if is_op("(") != 0:
            ln = tk_ln()
            if ex_k(e) != EK_IDENT:
                serr("call target must be a function name", ln)
            nm = EX_S[e]
            tk_adv()
            call = xnew(EK_CALL, ln)
            EX_S[call] = nm
            first = -1
            last = -1
            if is_op(")") == 0:
                while 1:
                    a = p_assign()
                    if first < 0:
                        first = a
                    else:
                        ex_setn(last, a)
                    last = a
                    if is_op(",") != 0:
                        tk_adv()
                        continue
                    break
            expect_op(")")
            ex_seta(call, first)
            e = call
            continue
        if is_op("++") != 0 or is_op("--") != 0:
            if ex_k(e) != EK_IDENT:
                serr("++/-- needs a variable", tk_ln())
            x = xnew(EK_INC, tk_ln())
            EX_S[x] = tk_s()
            ex_seta(x, e)
            tk_adv()
            e = x
            continue
        break
    return e


def p_atom():
    k = tk_k()
    if k == K_NUMI or k == K_CHAR:
        e = xnew(EK_NUMI, tk_ln())
        EX_S[e] = pack_i64(tk_iv())
        tk_adv()
        return e
    if k == K_NUMF:
        e = xnew(EK_NUMD, tk_ln())
        EX_S[e] = tk_s()
        tk_adv()
        return e
    if k == K_STR:
        e = xnew(EK_STR, tk_ln())
        EX_S[e] = tk_s()
        tk_adv()
        return e
    if k == K_IDENT:
        s = tk_s()
        ln = tk_ln()
        if s == "true":
            e = xnew(EK_NUMI, ln)
            EX_S[e] = pack_i64(1)
            tk_adv()
            return e
        if s == "false":
            e = xnew(EK_NUMI, ln)
            EX_S[e] = pack_i64(0)
            tk_adv()
            return e
        if s == "nullptr" or s == "NULL":
            e = xnew(EK_NUMI, ln)
            EX_S[e] = pack_i64(0)
            tk_adv()
            return e
        e = xnew(EK_IDENT, ln)
        EX_S[e] = s
        tk_adv()
        return e
    if is_op("(") != 0:
        tk_adv()
        e = p_assign()
        expect_op(")")
        return e
    serr("syntax error near '" + tk_s() + "'", tk_ln())
    return -1


# ---------------------------------------------------------------------------
# code generation for expressions
# ---------------------------------------------------------------------------
def g_binop_emit(op, ln):
    if op == "+":
        em(OP_ADD)
    elif op == "-":
        em(OP_SUB)
    elif op == "*":
        em(OP_MUL)
    elif op == "/":
        em(OP_DIV)
    elif op == "%":
        em(OP_MOD)
    elif op == "==":
        em(OP_EQ)
    elif op == "!=":
        em(OP_NE)
    elif op == "<":
        em(OP_LT)
    elif op == ">":
        em(OP_GT)
    elif op == "<=":
        em(OP_LE)
    elif op == ">=":
        em(OP_GE)
    else:
        serr("unsupported operator " + op, ln)


def arg_count(e):
    cnt = 0
    a = ex_a(e)
    while a >= 0:
        cnt = cnt + 1
        a = ex_n(a)
    return cnt


def arg_at(e, i):
    a = ex_a(e)
    while i > 0 and a >= 0:
        a = ex_n(a)
        i = i - 1
    return a


def idx_in(w, t):
    # index of word w in the space-separated table t (-1 when absent)
    m = len(w)
    n = len(t)
    if m == 0:
        return -1
    i = 0
    cnt = 0
    while i < n:
        j = i
        while j < n:
            if t[j] == " ":
                break
            j = j + 1
        if j - i == m:
            ok = 1
            k = 0
            while k < m:
                if t[i + k] != w[k]:
                    ok = 0
                    break
                k = k + 1
            if ok != 0:
                return cnt
        cnt = cnt + 1
        i = j + 1
    return -1


def g_arrcall(e, nm, ln, need, what):
    # sort / reverse / find: first argument must name a declared array
    if arg_count(e) != need:
        serr(what, ln)
    a0 = ex_a(e)
    if ex_k(a0) != EK_IDENT:
        serr(nm + ": first argument must be an array name", ln)
    an = EX_S[a0]
    v = lookup(an)
    if v < 0:
        serr("undeclared array: " + an, ln)
    if v_isarr(v) == 0:
        serr("not an array: " + an, ln)
    kind = 0
    if v_isglob(v) != 0:
        kind = 1
    g_expr(arg_at(e, 1))
    if need == 3:
        g_expr(arg_at(e, 2))
        em(OP_AFIND)
    elif nm == "sort":
        em(OP_ASORT)
    else:
        em(OP_AREV)
    em(kind)
    em_u16(v_slot(v))


def g_arrred(e, nm, fn, ln, need):
    # arrsum / arrcount / arrmin / arrmax: first argument must name a declared array
    if arg_count(e) != need:
        if need == 2:
            serr(nm + " needs 2 arguments", ln)
        else:
            serr(nm + " needs 3 arguments", ln)
    a0 = ex_a(e)
    if ex_k(a0) != EK_IDENT:
        serr(nm + ": first argument must be an array name", ln)
    an = EX_S[a0]
    v = lookup(an)
    if v < 0:
        serr("undeclared array: " + an, ln)
    if v_isarr(v) == 0:
        serr("not an array: " + an, ln)
    kind = 0
    if v_isglob(v) != 0:
        kind = 1
    g_expr(arg_at(e, 1))
    if need == 3:
        g_expr(arg_at(e, 2))
    em(OP_ARRRED)
    em(fn)
    em(kind)
    em_u16(v_slot(v))


def g_strarg(e, nm, ln, need, op):
    if arg_count(e) != need:
        if need == 1:
            serr(nm + " needs 1 argument", ln)
        else:
            serr(nm + " needs " + str(need) + " arguments", ln)
    a = ex_a(e)
    while a >= 0:
        g_expr(a)
        a = ex_n(a)
    em(op)


def g_builtin_call(e, nm, ln):
    # returns 1 when nm is a compiler builtin and code was emitted
    if nm == "printf":
        cnt = arg_count(e)
        if cnt < 1 or cnt > 8:
            serr("printf needs 1..8 arguments", ln)
        a = ex_a(e)
        while a >= 0:
            g_expr(a)
            a = ex_n(a)
        em(OP_PRINTF)
        em(cnt)
        return 1
    if nm == "sprintf":
        cnt = arg_count(e)
        if cnt < 1 or cnt > 8:
            serr("sprintf needs 1..8 arguments", ln)
        a = ex_a(e)
        while a >= 0:
            g_expr(a)
            a = ex_n(a)
        em(OP_SPRINTF)
        em(cnt)
        return 1
    if nm == "getchar":
        if arg_count(e) != 0:
            serr("getchar takes no arguments", ln)
        em(OP_GETCHAR)
        return 1
    if nm == "readline":
        if arg_count(e) != 0:
            serr("readline takes no arguments", ln)
        em(OP_READLINE)
        return 1
    if nm == "slen":
        g_strarg(e, nm, ln, 1, OP_SLEN)
        return 1
    if nm == "schar":
        g_strarg(e, nm, ln, 2, OP_SCHAR)
        return 1
    if nm == "chr":
        g_strarg(e, nm, ln, 1, OP_SCHR)
        return 1
    if nm == "ssub":
        g_strarg(e, nm, ln, 3, OP_SSUB)
        return 1
    if nm == "sfind":
        g_strarg(e, nm, ln, 2, OP_SFIND)
        return 1
    if nm == "millis":
        if arg_count(e) != 0:
            serr("millis takes no arguments", ln)
        em(OP_TIME)
        em(0)
        return 1
    if nm == "delay":
        if arg_count(e) != 1:
            serr("delay needs 1 argument", ln)
        g_expr(arg_at(e, 0))
        em(OP_TIME)
        em(1)
        return 1
    if nm == "rand":
        if arg_count(e) != 0:
            serr("rand takes no arguments", ln)
        em(OP_RAND)
        em(0)
        return 1
    if nm == "srand":
        if arg_count(e) != 1:
            serr("srand needs 1 argument", ln)
        g_expr(arg_at(e, 0))
        em(OP_RAND)
        em(1)
        return 1
    if nm == "arrsum":
        g_arrred(e, nm, 0, ln, 2)
        return 1
    if nm == "arrcount":
        g_arrred(e, nm, 1, ln, 3)
        return 1
    if nm == "arrmin":
        g_arrred(e, nm, 2, ln, 2)
        return 1
    if nm == "arrmax":
        g_arrred(e, nm, 3, ln, 2)
        return 1
    if nm == "exit":
        if arg_count(e) != 1:
            serr("exit needs 1 argument", ln)
        g_expr(arg_at(e, 0))
        em(OP_HALT)
        return 1
    if nm == "assert":
        if arg_count(e) != 1:
            serr("assert needs 1 argument", ln)
        g_expr(arg_at(e, 0))
        jnz = emj(OP_JNZ)
        si = str_index("Assertion failed (line " + str(ln) + ")\n")
        em(OP_PUSH_STR)
        em32v(si)
        em(OP_PRINT)
        em(OP_PUSH_I64)
        em_i64v(1)
        em(OP_HALT)
        patch(jnz, CPOS)
        em(OP_PUSH_I64)
        em_i64v(0)
        return 1
    fi = idx_in(nm, MATHS1)
    if fi >= 0:
        if arg_count(e) != 1:
            serr(nm + " needs 1 argument", ln)
        g_expr(arg_at(e, 0))
        em(OP_MATH1)
        em(fi)
        return 1
    fi = idx_in(nm, MATHS2)
    if fi >= 0:
        if arg_count(e) != 2:
            serr(nm + " needs 2 arguments", ln)
        g_expr(arg_at(e, 0))
        g_expr(arg_at(e, 1))
        em(OP_MATH2)
        em(fi)
        return 1
    if nm == "sort":
        g_arrcall(e, nm, ln, 2, "sort needs 2 arguments")
        return 1
    if nm == "reverse":
        g_arrcall(e, nm, ln, 2, "reverse needs 2 arguments")
        return 1
    if nm == "find":
        g_arrcall(e, nm, ln, 3, "find needs 3 arguments")
        return 1
    return 0


def g_expr(e):
    # NOTE: this function is the deepest frame of the compiler: every call
    # costs nLocals*80 B on the device, so the branches deliberately REUSE a
    # small set of local names (e, k, nm, v, op, j1, j2, j3, lb, ops, rights,
    # ii, a = 13 slots instead of 23).  Do not add new local names here.
    if e < 0:
        em(OP_PUSH_I64)
        em_i64v(0)
        return
    k = ex_k(e)
    if k == EK_NUMI:
        em(OP_PUSH_I64)
        capp(EX_S[e])
        return
    if k == EK_NUMD:
        em(OP_PUSH_DBL)
        capp(EX_S[e])
        return
    if k == EK_STR:
        nm = str_index(EX_S[e])
        em(OP_PUSH_STR)
        em32v(nm)
        return
    if k == EK_IDENT:
        nm = EX_S[e]
        v = lookup(nm)
        if v < 0:
            serr("undeclared variable: " + nm, ex_ln(e))
        if v_isarr(v) != 0:
            serr("array needs an index: " + nm, ex_ln(e))
        if v_isglob(v) != 0:
            em16(OP_LD_GLOBAL, v_slot(v))
        else:
            em16(OP_LD_LOCAL, v_slot(v))
        return
    if k == EK_UNARY:
        g_expr(ex_a(e))
        if EX_S[e] == "-":
            em(OP_NEG)
        elif EX_S[e] == "!":
            em(OP_NOT)
        return
    if k == EK_BIN:
        op = EX_S[e]
        if op == "&&":
            g_expr(ex_a(e))
            j1 = emj(OP_JZ)
            g_expr(ex_b(e))
            j2 = emj(OP_JZ)
            em(OP_PUSH_I64)
            em_i64v(1)
            j3 = emj(OP_JMP)
            lb = CPOS
            patch(j1, lb)
            patch(j2, lb)
            em(OP_PUSH_I64)
            em_i64v(0)
            patch(j3, CPOS)
            return
        if op == "||":
            g_expr(ex_a(e))
            j1 = emj(OP_JNZ)
            g_expr(ex_b(e))
            j2 = emj(OP_JNZ)
            em(OP_PUSH_I64)
            em_i64v(0)
            j3 = emj(OP_JMP)
            lb = CPOS
            patch(j1, lb)
            patch(j2, lb)
            em(OP_PUSH_I64)
            em_i64v(1)
            patch(j3, CPOS)
            return
        ops = []
        rights = []
        a = e
        while ex_k(a) == EK_BIN:
            op = EX_S[a]
            if op == "&&" or op == "||":
                break
            ops.append(op)
            rights.append(ex_b(a))
            a = ex_a(a)
        g_expr(a)
        ii = len(ops) - 1
        while ii >= 0:
            g_expr(rights[ii])
            g_binop_emit(ops[ii], ex_ln(e))
            ii = ii - 1
        return
    if k == EK_ASSIGN:
        a = ex_a(e)
        if ex_k(a) == EK_IDENT:
            nm = EX_S[a]
            v = lookup(nm)
            if v < 0:
                serr("undeclared variable: " + nm, ex_ln(e))
            if v_isarr(v) != 0:
                serr("cannot assign to array", ex_ln(e))
            g_expr(ex_b(e))
            em(OP_DUP)
            if v_isglob(v) != 0:
                em16(OP_ST_GLOBAL, v_slot(v))
            else:
                em16(OP_ST_LOCAL, v_slot(v))
            return
        if ex_k(a) == EK_INDEX:
            if ex_k(ex_a(a)) == EK_IDENT:
                nm = EX_S[ex_a(a)]
                v = lookup(nm)
                if v < 0:
                    serr("index target is not an array", ex_ln(e))
                if v_isarr(v) == 0:
                    serr("index target is not an array", ex_ln(e))
                g_expr(ex_b(a))
                g_expr(ex_b(e))
                if v_isglob(v) != 0:
                    em16(OP_ST_ARR_GLOBAL_KEEP, v_slot(v))
                else:
                    em16(OP_ST_ARR_LOCAL_KEEP, v_slot(v))
                return
        serr("bad assignment target", ex_ln(e))
        return
    if k == EK_AUG:
        nm = EX_S[ex_a(e)]
        v = lookup(nm)
        if v < 0:
            serr("undeclared variable: " + nm, ex_ln(e))
        if v_isarr(v) != 0:
            serr("cannot assign to array", ex_ln(e))
        if v_isglob(v) != 0:
            em16(OP_LD_GLOBAL, v_slot(v))
        else:
            em16(OP_LD_LOCAL, v_slot(v))
        g_expr(ex_b(e))
        op = EX_S[e]
        if op == "+=":
            em(OP_ADD)
        elif op == "-=":
            em(OP_SUB)
        elif op == "*=":
            em(OP_MUL)
        elif op == "/=":
            em(OP_DIV)
        elif op == "%=":
            em(OP_MOD)
        else:
            serr("unsupported operator " + op, ex_ln(e))
        em(OP_DUP)
        if v_isglob(v) != 0:
            em16(OP_ST_GLOBAL, v_slot(v))
        else:
            em16(OP_ST_LOCAL, v_slot(v))
        return
    if k == EK_TERN:
        g_expr(ex_a(e))
        j1 = emj(OP_JZ)
        g_expr(ex_b(e))
        j2 = emj(OP_JMP)
        patch(j1, CPOS)
        g_expr(ex_c(e))
        patch(j2, CPOS)
        return
    if k == EK_CALL:
        nm = EX_S[e]
        v = find_func(nm)
        if v < 0:
            if g_builtin_call(e, nm, ex_ln(e)) != 0:
                return
            serr("unknown function: " + nm, ex_ln(e))
        ii = 0
        a = ex_a(e)
        while a >= 0:
            ii = ii + 1
            a = ex_n(a)
        if ii > 200:
            serr("too many arguments", ex_ln(e))
        a = ex_a(e)
        while a >= 0:
            g_expr(a)
            a = ex_n(a)
        em(OP_CALL)
        em(v % 256)
        em((v // 256) % 256)
        em(ii)
        if f_enter(v) == 0:
            f_set_enter(v, 1)
        return
    if k == EK_INDEX:
        if ex_k(ex_a(e)) != EK_IDENT:
            serr("index base must be an array", ex_ln(e))
        nm = EX_S[ex_a(e)]
        v = lookup(nm)
        if v < 0:
            serr("undeclared array: " + nm, ex_ln(e))
        if v_isarr(v) == 0:
            serr("not an array: " + nm, ex_ln(e))
        g_expr(ex_b(e))
        if v_isglob(v) != 0:
            em16(OP_LD_ARR_GLOBAL, v_slot(v))
        else:
            em16(OP_LD_ARR_LOCAL, v_slot(v))
        return
    if k == EK_INC:
        nm = EX_S[ex_a(e)]
        v = lookup(nm)
        if v < 0:
            serr("undeclared variable: " + nm, ex_ln(e))
        if v_isarr(v) != 0:
            serr("cannot inc array", ex_ln(e))
        k = 0
        if EX_S[e] == "++":
            k = 1
        if ex_flag(e) == 1:
            g_emit_ld(v)
            em(OP_PUSH_I64)
            em_i64v(1)
            if k != 0:
                em(OP_ADD)
            else:
                em(OP_SUB)
            em(OP_DUP)
            g_emit_st(v)
        else:
            g_emit_ld(v)
            g_emit_ld(v)
            em(OP_PUSH_I64)
            em_i64v(1)
            if k != 0:
                em(OP_ADD)
            else:
                em(OP_SUB)
            g_emit_st(v)
        return
    serr("internal: bad expr node", ex_ln(e))


def g_emit_ld(v):
    if v_isglob(v) != 0:
        em16(OP_LD_GLOBAL, v_slot(v))
    else:
        em16(OP_LD_LOCAL, v_slot(v))


def g_emit_st(v):
    if v_isglob(v) != 0:
        em16(OP_ST_GLOBAL, v_slot(v))
    else:
        em16(OP_ST_LOCAL, v_slot(v))


# ---------------------------------------------------------------------------
# loop context stack
# ---------------------------------------------------------------------------
def lc_push(known, tgt):
    if LC_DEPTH >= len(LC_BRK):
        LC_BRK.append([])
        LC_CON.append([])
        LC_KN.append(known)
        LC_TGT.append(tgt)
    else:
        LC_BRK[LC_DEPTH] = []
        LC_CON[LC_DEPTH] = []
        LC_KN[LC_DEPTH] = known
        LC_TGT[LC_DEPTH] = tgt
    LC_DEPTH = LC_DEPTH + 1


def lc_pop():
    LC_DEPTH = LC_DEPTH - 1
    LC_LB = LC_BRK[LC_DEPTH]
    LC_LC = LC_CON[LC_DEPTH]


# ---------------------------------------------------------------------------
# statements (parsed and generated in one pass)
# ---------------------------------------------------------------------------
def is_cout_start():
    if is_kw("cout") != 0:
        return 1
    if is_kw("std") != 0 and tk_sn(1) == "::" and tk_kn(2) == K_IDENT and tk_sn(2) == "cout":
        return 1
    return 0


def is_cin_start():
    if is_kw("cin") != 0:
        return 1
    if is_kw("std") != 0 and tk_sn(1) == "::" and tk_kn(2) == K_IDENT and tk_sn(2) == "cin":
        return 1
    return 0


def is_endl():
    if is_kw("endl") != 0:
        return 1
    if is_kw("std") != 0 and tk_sn(1) == "::" and tk_kn(2) == K_IDENT and tk_sn(2) == "endl":
        return 1
    return 0


def g_stmt():
    ln = tk_ln()
    if is_op("{") != 0:
        tk_adv()
        push_scope()
        while is_op("}") == 0:
            if tk_k() == K_END:
                serr("unexpected end of file in block", tk_ln())
            g_stmt()
        expect_op("}")
        pop_scope()
        return
    if is_op(";") != 0:
        tk_adv()
        return
    if tk_k() == K_IDENT:
        kw = tk_s()
        if kw == "if":
            g_if()
            return
        if kw == "while":
            g_while()
            return
        if kw == "for":
            g_for()
            return
        if kw == "return":
            g_return()
            return
        if kw == "break":
            tk_adv()
            expect_op(";")
            if LC_DEPTH == 0:
                serr("break outside loop", ln)
            off = emj(OP_JMP)
            LC_BRK[LC_DEPTH - 1].append(off)
            return
        if kw == "continue":
            tk_adv()
            expect_op(";")
            if LC_DEPTH == 0:
                serr("continue outside loop", ln)
            if LC_KN[LC_DEPTH - 1] != 0:
                em(OP_JMP)
                em32v(LC_TGT[LC_DEPTH - 1])
            else:
                off = emj(OP_JMP)
                LC_CON[LC_DEPTH - 1].append(off)
            return
        if is_cout_start() != 0:
            g_cout()
            return
        if is_cin_start() != 0:
            g_cin(ln)
            return
    if is_type_start() != 0:
        p_typespec()
        g_decl_list(TY_STR, 0)
        expect_op(";")
        return
    EN = EBASE
    e = p_assign()
    expect_op(";")
    g_expr(e)
    em(OP_POP)


def g_if():
    tk_adv()
    expect_op("(")
    EN = EBASE
    e = p_assign()
    expect_op(")")
    g_expr(e)
    jz = emj(OP_JZ)
    g_stmt()
    if is_kw("else") != 0:
        tk_adv()
        jmp = emj(OP_JMP)
        patch(jz, CPOS)
        g_stmt()
        patch(jmp, CPOS)
    else:
        patch(jz, CPOS)


def g_while():
    tk_adv()
    expect_op("(")
    start = CPOS
    EN = EBASE
    e = p_assign()
    expect_op(")")
    g_expr(e)
    jz = emj(OP_JZ)
    lc_push(1, start)
    g_stmt()
    lc_pop()
    em(OP_JMP)
    em32v(start)
    end = CPOS
    patch(jz, end)
    brk = LC_LB
    for ii in range(len(brk)):
        patch(brk[ii], end)


def g_for():
    tk_adv()
    expect_op("(")
    push_scope()
    if is_op(";") != 0:
        tk_adv()
    elif is_type_start() != 0:
        p_typespec()
        g_decl_list(TY_STR, 0)
        expect_op(";")
    else:
        EN = EBASE
        e0 = p_assign()
        expect_op(";")
        g_expr(e0)
        em(OP_POP)
    condStart = CPOS
    jz = -1
    if is_op(";") == 0:
        EN = EBASE
        ec = p_assign()
        g_expr(ec)
        jz = emj(OP_JZ)
    expect_op(";")
    savedbase = EBASE
    hasstep = 0
    stepnode = -1
    if is_op(")") == 0:
        EN = EBASE
        stepnode = p_assign()
        hasstep = 1
    expect_op(")")
    EBASE = EN
    lc_push(0, 0)
    g_stmt()
    lc_pop()
    stepStart = CPOS
    con = LC_LC
    for ii in range(len(con)):
        patch(con[ii], stepStart)
    if hasstep != 0:
        g_expr(stepnode)
        em(OP_POP)
    em(OP_JMP)
    em32v(condStart)
    end = CPOS
    if jz >= 0:
        patch(jz, end)
    brk = LC_LB
    for ii in range(len(brk)):
        patch(brk[ii], end)
    pop_scope()
    EBASE = savedbase


def g_return():
    tk_adv()
    if is_op(";") == 0:
        EN = EBASE
        e = p_assign()
        g_expr(e)
    else:
        em(OP_PUSH_I64)
        em_i64v(0)
    expect_op(";")
    em(OP_RET)


def g_cout():
    if is_kw("std") != 0:
        tk_adv()
        tk_adv()
    tk_adv()
    expect_op("<<")
    while 1:
        if is_endl() != 0:
            if is_kw("std") != 0:
                tk_adv()
                tk_adv()
            tk_adv()
            em(OP_PRINTNL)
        else:
            EN = EBASE
            e = p_assign()
            g_expr(e)
            em(OP_PRINT)
        if is_op("<<") != 0:
            tk_adv()
            continue
        break
    expect_op(";")


def g_cin(ln):
    if is_kw("std") != 0:
        tk_adv()
        tk_adv()
    tk_adv()
    while 1:
        expect_op(">>")
        if tk_k() != K_IDENT:
            serr("cin needs variable", tk_ln())
        nm = tk_s()
        tk_adv()
        idxnode = -1
        if is_op("[") != 0:
            tk_adv()
            EN = EBASE
            idxnode = p_assign()
            expect_op("]")
        v = lookup(nm)
        if v < 0:
            serr("undeclared variable: " + nm, ln)
        isstr = 0
        if v_isstr(v) != 0 and v_isarr(v) == 0:
            isstr = 1
        if idxnode >= 0:
            g_expr(idxnode)
            if isstr != 0:
                em(OP_READ_STR)
            else:
                em(OP_READ_INT)
            if v_isglob(v) != 0:
                em16(OP_ST_ARR_GLOBAL, v_slot(v))
            else:
                em16(OP_ST_ARR_LOCAL, v_slot(v))
        else:
            if isstr != 0:
                em(OP_READ_STR)
            else:
                em(OP_READ_INT)
            if v_isglob(v) != 0:
                em16(OP_ST_GLOBAL, v_slot(v))
            else:
                em16(OP_ST_LOCAL, v_slot(v))
        if is_op(">>") != 0:
            continue
        break
    expect_op(";")


# ---------------------------------------------------------------------------
# declarations
# ---------------------------------------------------------------------------
def g_decl_list(isstr, isglob):
    while 1:
        if tk_k() != K_IDENT:
            serr("expected variable name", tk_ln())
        nm = tk_s()
        tk_adv()
        isarr = 0
        size = 1
        if is_op("[") != 0:
            tk_adv()
            if tk_k() != K_NUMI:
                serr("array size must be an integer literal", tk_ln())
            size = tk_iv()
            if size <= 0 or size > 1024:
                serr("invalid array size", tk_ln())
            isarr = 1
            tk_adv()
            expect_op("]")
        slot = 0
        if isglob != 0:
            gi = find_global(nm)
            if gi < 0:
                serr("internal: unknown global: " + nm, tk_ln())
            slot = GPK[gi] // 4096
            isarr = (GFL[gi] // 2) % 2
            size = GPK[gi] % 4096
            isstr = GFL[gi] % 2
        else:
            vid = add_local(nm, isstr, isarr, size)
            scope_decl(vid)
            if NEXTSLOT > 2048:
                serr("too many local slots", 0)
            slot = v_slot(vid)
        if isarr != 0:
            if is_op("=") != 0:
                tk_adv()
                expect_op("{")
                cnt = 0
                if is_op("}") == 0:
                    while 1:
                        if cnt >= size:
                            serr("too many initializers", 0)
                        em(OP_PUSH_I64)
                        em_i64v(cnt)
                        EN = EBASE
                        ex = p_assign()
                        g_expr(ex)
                        if isglob != 0:
                            em16(OP_ST_ARR_GLOBAL, slot)
                        else:
                            em16(OP_ST_ARR_LOCAL, slot)
                        cnt = cnt + 1
                        if is_op(",") != 0:
                            tk_adv()
                            if is_op("}") != 0:
                                break
                            continue
                        break
                expect_op("}")
        else:
            if is_op("=") != 0:
                tk_adv()
                EN = EBASE
                ex = p_assign()
                g_expr(ex)
                if isglob != 0:
                    em16(OP_ST_GLOBAL, slot)
                else:
                    em16(OP_ST_LOCAL, slot)
            elif isstr != 0:
                si = str_index("")
                em(OP_PUSH_STR)
                em32v(si)
                if isglob != 0:
                    em16(OP_ST_GLOBAL, slot)
                else:
                    em16(OP_ST_LOCAL, slot)
        if is_op(",") != 0:
            tk_adv()
            continue
        break


# ---------------------------------------------------------------------------
# top level scan (pass 1): collects globals + function table, skips bodies
# ---------------------------------------------------------------------------
def skip_braces():
    expect_op("{")
    d = 1
    while d > 0:
        if tk_k() == K_END:
            serr("unexpected end of file in block", tk_ln())
        if is_op("{") != 0:
            d = d + 1
        elif is_op("}") != 0:
            d = d - 1
        tk_adv()


def skip_to_sep():
    b = 0
    p = 0
    k = 0
    while 1:
        if tk_k() == K_END:
            break
        if tk_k() == K_OP:
            c = tk_s()
            if c == "{":
                b = b + 1
            elif c == "}":
                b = b - 1
            elif c == "(":
                p = p + 1
            elif c == ")":
                p = p - 1
            elif c == "[":
                k = k + 1
            elif c == "]":
                k = k - 1
            elif c == "," and b == 0 and p == 0 and k == 0:
                break
            elif c == ";" and b == 0 and p == 0 and k == 0:
                break
        tk_adv()


def s_decl_list(isstr):
    while 1:
        if tk_k() != K_IDENT:
            serr("expected variable name", tk_ln())
        nm = tk_s()
        tk_adv()
        isarr = 0
        size = 1
        if is_op("[") != 0:
            tk_adv()
            if tk_k() != K_NUMI:
                serr("array size must be an integer literal", tk_ln())
            size = tk_iv()
            if size <= 0 or size > 1024:
                serr("invalid array size", tk_ln())
            isarr = 1
            tk_adv()
            expect_op("]")
        GNAME.append(nm)
        GFL.append(isstr + isarr * 2)
        GPK.append(size + NGLOB * 4096)
        NGLOB = NGLOB + size
        if is_op("=") != 0:
            tk_adv()
            skip_to_sep()
        if is_op(",") != 0:
            tk_adv()
            continue
        break


def s_func(nm, ln, isstr, isvoid):
    expect_op("(")
    first = -1
    last = -1
    if is_op(")") != 0:
        tk_adv()
    elif is_kw("void") != 0 and tk_kn(1) == K_OP and tk_sn(1) == ")":
        tk_adv()
        tk_adv()
    else:
        while 1:
            p_typespec()
            pstr = TY_STR
            pname = ""
            if tk_k() == K_IDENT:
                pname = tk_s()
                tk_adv()
            if is_op("[") != 0:
                tk_adv()
                if tk_k() == K_NUMI:
                    tk_adv()
                expect_op("]")
            if len(pname) > 99:
                serr("parameter name too long", ln)
            pid = len(PPK)
            PPK.append(pstr + len(pname) * 2 + len(PNAMES) * 200)
            PNAMES = PNAMES + pname
            if first < 0:
                first = pid
            else:
                PPK[last] = PPK[last] + (pid + 1) * 200000000
            last = pid
            if is_op(",") != 0:
                tk_adv()
                continue
            break
        expect_op(")")
    while is_kw("const") != 0 or is_kw("noexcept") != 0:
        tk_adv()
    if is_op(";") != 0:
        # prototype: no function id, body ignored
        tk_adv()
        return
    if is_op("{") == 0:
        serr("expected '{' for function body", tk_ln())
    FNAME.append(nm)
    FINT.append(ln + (first + 1) * 1000000 + tk_p() * 1000000000000)
    FINT.append(tk_ln())
    skip_braces()


def s_program():
    while 1:
        while is_kw("using") != 0:
            while 1:
                if tk_k() == K_END:
                    break
                if is_op(";") != 0:
                    break
                tk_adv()
            if is_op(";") != 0:
                tk_adv()
        if tk_k() == K_END:
            break
        if is_op(";") != 0:
            tk_adv()
            continue
        if is_type_start() == 0:
            serr("expected declaration, got '" + tk_s() + "'", tk_ln())
        p_typespec()
        if tk_k() != K_IDENT:
            serr("expected name after type", tk_ln())
        nm = tk_s()
        ln = tk_ln()
        if tk_kn(1) == K_OP and tk_sn(1) == "(":
            tk_adv()
            s_func(nm, ln, TY_STR, TY_VOID)
        else:
            s_decl_list(TY_STR)
            expect_op(";")


# ---------------------------------------------------------------------------
# top level codegen (pass 2): emits global initialisers, skips function bodies
# ---------------------------------------------------------------------------
def c_program():
    while 1:
        while is_kw("using") != 0:
            while 1:
                if tk_k() == K_END:
                    break
                if is_op(";") != 0:
                    break
                tk_adv()
            if is_op(";") != 0:
                tk_adv()
        if tk_k() == K_END:
            break
        if is_op(";") != 0:
            tk_adv()
            continue
        if is_type_start() == 0:
            serr("expected declaration, got '" + tk_s() + "'", tk_ln())
        p_typespec()
        if tk_k() != K_IDENT:
            serr("expected name after type", tk_ln())
        if tk_kn(1) == K_OP and tk_sn(1) == "(":
            tk_adv()
            while is_op(")") == 0:
                if tk_k() == K_END:
                    serr("expected ')' in parameter list", tk_ln())
                tk_adv()
            tk_adv()
            while is_kw("const") != 0 or is_kw("noexcept") != 0:
                tk_adv()
            if is_op(";") != 0:
                tk_adv()
            elif is_op("{") != 0:
                skip_braces()
            else:
                serr("expected '{' for function body", tk_ln())
        else:
            g_decl_list(TY_STR, 1)
            expect_op(";")


# ---------------------------------------------------------------------------
# function bodies (pass 3, after the layout head is known)
# ---------------------------------------------------------------------------
def p_funcbody(fid):
    f_set_enter(fid, CPOS)
    VN = 0
    NEXTSLOT = 0
    MAXSLOT = 0
    SCDEPTH = 0
    LXP = f_bodyp(fid)
    LXL = f_bodyl(fid)
    LXS = 0
    TK_K = []
    TK_S = []
    TK_I = []
    TK_P = []
    TKP = 0
    push_scope()
    pid = f_par0(fid)
    while pid >= 0:
        nlen = ppk_len(pid)
        nst = ppk_start(pid)
        pnm = ""
        for kk in range(nst, nst + nlen):
            pnm = pnm + PNAMES[kk]
        vid = add_local(pnm, ppk_str(pid), 0, 1)
        scope_decl(vid)
        pid = ppk_next(pid)
    g_stmt()
    em(OP_PUSH_I64)
    em_i64v(0)
    em(OP_RET)
    pop_scope()
    f_set_slots(fid, MAXSLOT)
    if MAXSLOT > 2048:
        serr("function too many locals", f_line(fid))


# ---------------------------------------------------------------------------
# preprocessing: #include expansion
# ---------------------------------------------------------------------------
def dir_of(p):
    last = -1
    for ii in range(len(p)):
        c = p[ii]
        if c == "\\" or c == "/":
            last = ii
    if last < 0:
        return ""
    out = ""
    for ii in range(last + 1):
        out = out + p[ii]
    return out


def base_of(p):
    last = -1
    for ii in range(len(p)):
        c = p[ii]
        if c == "\\" or c == "/":
            last = ii
    out = ""
    for ii in range(last + 1, len(p)):
        out = out + p[ii]
    return out


def strip_ext_exe(p):
    slash = -1
    dot = -1
    for ii in range(len(p)):
        c = p[ii]
        if c == "\\" or c == "/":
            slash = ii
        elif c == ".":
            dot = ii
    if dot < 0:
        return p + ".EXE"
    if slash >= 0 and dot < slash:
        return p + ".EXE"
    out = ""
    for ii in range(dot):
        out = out + p[ii]
    return out + ".EXE"


def is_builtin_hdr(nm):
    low = ""
    for ii in range(len(nm)):
        low = low + nm[ii].lower()
    if word_in(low, BUILTIN_HDRS) != 0:
        return 1
    return 0


def match_word_at(text, p, j, w):
    m = len(w)
    if p + m > j:
        return 0
    for t in range(m):
        if text[p + t] != w[t]:
            return 0
    if p + m < j:
        if is_word_ch(text[p + m]) != 0:
            return 0
    return 1


def lower_str(s):
    out = ""
    for ii in range(len(s)):
        out = out + s[ii].lower()
    return out


def inc_seen_has(key):
    ii = len(INC_SEEN) - 1
    while ii >= 0:
        if INC_SEEN[ii] == key:
            return 1
        ii = ii - 1
    return 0


def try_hdr(path, cand):
    # returns cand when it exists, else path unchanged
    if path != "":
        return path
    if file_exists(cand) != 0:
        return cand
    return path


def do_include(nm, cl, dirp, depth):
    hasdot = 0
    for ii in range(len(nm)):
        if nm[ii] == ".":
            hasdot = 1
    path = ""
    if cl == "\"":
        path = try_hdr(path, dirp + nm)
        if hasdot == 0:
            path = try_hdr(path, dirp + nm + ".H")
    # C 风格 <xxx.h> 先找 C 前缀的 C++ 头（B:\LIB\cxxx.h：CCTYPE.H / CSTRING.H / ...），
    # 这样 <string.h> 拿到的是 C 函数（CSTRING.H），而 <string> 是 C++ 封装（STRING.H）
    if path == "" and hasdot != 0:
        if nm[len(nm) - 1] == "h" or nm[len(nm) - 1] == "H":
            cnm = "c" + nm
            path = try_hdr(path, "B:\\LIB\\" + cnm)
            path = try_hdr(path, "A:\\LIB\\" + cnm)
    path = try_hdr(path, "B:\\LIB\\" + nm)
    if hasdot == 0:
        path = try_hdr(path, "B:\\LIB\\" + nm + ".H")
    path = try_hdr(path, "A:\\LIB\\" + nm)
    if hasdot == 0:
        path = try_hdr(path, "A:\\LIB\\" + nm + ".H")
    if path == "":
        if is_builtin_hdr(nm) != 0:
            return
        error("Compile error: include file not found: " + nm)
    if depth >= 8:
        error("Compile error: include nesting too deep: " + nm)
    key = lower_str(path)
    if inc_seen_has(key) != 0:
        return
    INC_SEEN.append(key)
    inc = read_text(path)
    preprocess(inc, dir_of(path), depth + 1)


def preprocess(text, dirp, depth):
    n = len(text)
    i = 0
    if n >= 3:
        if text[0] + text[1] + text[2] == BOM_BYTES:
            i = 3
    while i < n:
        j = i
        while j < n:
            if text[j] == "\n":
                break
            j = j + 1
        k = i
        while k < j:
            cc = text[k]
            if cc == " " or cc == "\t":
                k = k + 1
            else:
                break
        
        handled = 0
        if k < j:
            if text[k] == "#":
                p = k + 1
                while p < j:
                    cc = text[p]
                    if cc == " " or cc == "\t":
                        p = p + 1
                    else:
                        break
                if match_word_at(text, p, j, "include") != 0:
                    q = p + 7
                    while q < j:
                        cc = text[q]
                        if cc == " " or cc == "\t":
                            q = q + 1
                        else:
                            break
                    if q < j:
                        cl = text[q]
                        if cl == "<" or cl == "\"":
                            if cl == "<":
                                ce = ">"
                            else:
                                ce = "\""
                            r = q + 1
                            nm = ""
                            while r < j:
                                if text[r] == ce:
                                    break
                                nm = nm + text[r]
                                r = r + 1
                            if r < j and len(nm) > 0:
                                do_include(nm, cl, dirp, depth)
                                handled = 1
        if handled == 0:
            for c in range(i, j):
                ch = text[c]
                if ch != "\r":
                    bb_add(ch)
            bb_add("\n")
        else:
            bb_add("\n")
        i = j + 1


# ---------------------------------------------------------------------------
# executable declaration scan (mirrors parse_exe_decl in src/proc.cpp)
# ---------------------------------------------------------------------------
def sfind(h, tok, fromp):
    n = len(h)
    m = len(tok)
    i = fromp
    while i + m <= n:
        ok = 1
        for j in range(m):
            if h[i + j] != tok[j]:
                ok = 0
                break
        if ok != 0:
            return i
        i = i + 1
    return -1


def read_decl_val(h, tok):
    p = sfind(h, tok, 0)
    if p < 0:
        return ""
    p = p + len(tok)
    while p < len(h):
        cc = h[p]
        if cc == " " or cc == "\t":
            p = p + 1
        else:
            break
    if p >= len(h):
        return ""
    if h[p] != ":" and h[p] != "=":
        return ""
    p = p + 1
    while p < len(h):
        cc = h[p]
        if cc == " " or cc == "\t":
            p = p + 1
        else:
            break
    val = ""
    while p < len(h):
        cc = h[p]
        if cc == " " or cc == "\t" or cc == "\r" or cc == "\n" or cc == ";" or cc == ",":
            break
        val = val + cc
        p = p + 1
    return val


def parse_atoi(s):
    n = len(s)
    i = 0
    while i < n:
        cc = s[i]
        if cc == " " or cc == "\t":
            i = i + 1
        else:
            break
    neg = 0
    if i < n:
        if s[i] == "-":
            neg = 1
            i = i + 1
        elif s[i] == "+":
            i = i + 1
    v = 0
    while i < n:
        cc = s[i]
        if cc >= "0" and cc <= "9":
            v = v * 10 + int(cc)
            i = i + 1
        else:
            break
    if neg != 0:
        v = 0 - v
    return v


def parse_hundredths(s):
    n = len(s)
    i = 0
    while i < n:
        cc = s[i]
        if cc == " " or cc == "\t":
            i = i + 1
        else:
            break
    neg = 0
    if i < n:
        if s[i] == "-":
            neg = 1
            i = i + 1
        elif s[i] == "+":
            i = i + 1
    ip = 0
    fp = 0
    fcnt = 0
    seen = 0
    while i < n:
        cc = s[i]
        if cc >= "0" and cc <= "9":
            if seen == 0:
                ip = ip * 10 + int(cc)
            elif fcnt < 2:
                fp = fp * 10 + int(cc)
                fcnt = fcnt + 1
            i = i + 1
        elif cc == "." and seen == 0:
            seen = 1
            i = i + 1
        else:
            break
    while fcnt < 2:
        fp = fp * 10
        fcnt = fcnt + 1
    v = ip * 100 + fp
    if neg != 0:
        v = 0 - v
    return v


def scan_decl(text):
    lim = len(text)
    if lim > 512:
        lim = 512
    bb_new()
    for ii in range(lim):
        bb_add(text[ii].lower())
    h = bb_get()
    MINVER = 100
    MEMKB = 60
    v = read_decl_val(h, "minver")
    if v != "":
        hv = parse_hundredths(v)
        if hv > 0:
            MINVER = hv
    v2 = read_decl_val(h, "mem")
    if v2 != "":
        kb = parse_atoi(v2)
        if kb > 0:
            if kb > 1024:
                kb = 1024
            if kb < 4:
                kb = 4
            MEMKB = kb


# ---------------------------------------------------------------------------
# MINIEXE1 serialisation
# ---------------------------------------------------------------------------
def two_digits(x):
    return str(x // 10) + str(x % 10)


def serialize():
    bb_new()
    bb_add("MINIEXE1\n")
    bb_add("minver:" + str(MINVER // 100) + "." + two_digits(MINVER % 100) + "\n")
    bb_add("mem:" + str(MEMKB) + "KB\n")
    bb_add("DATA\n")
    bb_u32(len(STRS))
    for ii in range(len(STRS)):
        s = STRS[ii]
        bb_u32(len(s))
        bb_add(s)
    STRS = []
    bb_u32(NGLOB)
    bb_u32(len(FNAME))
    for ii in range(len(FNAME)):
        bb_u32(f_enter(ii))
        bb_u32(f_slots(ii))
    bb_u32(CPOS)
    for ii in range(len(CB)):
        bb_add(CB[ii])
    return bb_get()


# ---------------------------------------------------------------------------
# driver
# ---------------------------------------------------------------------------
def main():
    if len(ARGV) < 2:
        error("usage: CC file.cpp")
    sp = ARGV[1]
    text = read_text(sp)
    build_charb()
    scan_decl(text)
    bb_new()
    preprocess(text, dir_of(sp), 0)
    SRC = bb_get()
    SLEN = len(SRC)
    if SLEN >= 1000000:
        # FINT packs the body offset in 6 decimal digits (see the FINT comment)
        serr("source too large", 0)
    reset_lex()
    s_program()
    if NGLOB > 4000:
        serr("too many global variables", 0)
    reset_lex()
    EBASE = 0
    EN = 0
    c_program()
    callpos = CPOS
    em(OP_CALL)
    em(0)
    em(0)
    em(0)
    em(OP_HALT)
    EBASE = 0
    EN = 0
    mid = find_func("main")
    if mid < 0:
        serr("no int main() function found", 0)
    # 可达性：只生成 main 及它（递归）用到的函数体；没被用到的头文件函数
    # 只放一个 stub（PUSH 0; RET）——省代码体积和编译期内存。
    # "已入队"标记即 FINT 的 enter 字段 = 1（见 FINT 注释），不再单开队列。
    f_set_enter(mid, 1)
    pend = 1
    while pend != 0:
        nxt = -1
        for fi in range(len(FNAME)):
            if f_enter(fi) == 1:
                nxt = fi
                break
        if nxt < 0:
            pend = 0
        else:
            p_funcbody(nxt)
    for fi in range(len(FNAME)):
        if f_enter(fi) == 0:
            f_set_enter(fi, CPOS)
            em(OP_PUSH_I64)
            em_i64v(0)
            em(OP_RET)
    setb(callpos + 1, mid % 256)
    setb(callpos + 2, (mid // 256) % 256)
    # release the tables that codegen no longer needs before serialising
    EX_KL = []
    EX_S = []
    EX_AB = []
    EX_CN = []
    VNAME = []
    VFL = []
    VPK = []
    SCVARS = []
    PNAMES = ""
    PPK = []
    GNAME = []
    GFL = []
    GPK = []
    TK_K = []
    TK_S = []
    TK_I = []
    TK_P = []
    CHARB = ""
    BUILTIN_HDRS = ""
    COPS2 = ""
    NUMTYPE = ""
    QUALS = ""
    INC_SEEN = []
    MATHS1 = ""
    MATHS2 = ""
    out = serialize()
    dst = strip_ext_exe(sp)
    okw = write_text(dst, out)
    if okw == 0:
        error("cannot write " + dst)
    print("Compiled " + base_of(sp) + " -> " + base_of(dst) + " (" + str(len(out)) + " bytes)")
    return 0


main()
