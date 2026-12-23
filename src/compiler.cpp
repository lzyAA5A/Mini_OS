// MiniC++ —— Mini_OS 内置的 C++11 子集编译器 + MiniEXE 字节码虚拟机
// 支持: int/char/bool/unsigned/long/short/float/double/auto/void、string 与 const char*、
//       函数(递归)、局部/全局变量、数组、if/else、while、for、return、break/continue、
//       算术/比较/逻辑/三元/赋值/自增自减、cout << ... << endl、cin >> ...
// 不支持: 指针运算/引用语义、类/结构体、模板、异常、lambda、多维数组、位运算
#include "compiler.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <new>
#include <math.h>
#include <esp_timer.h>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include "config.h"
#include "term.h"
#include "kbd.h"
#include "vfs.h"
#include "proc.h"
#include "script.h"

// ===========================================================================
// 词法
// ===========================================================================
struct CTok {
  enum K { END, IDENT, NUM, STR, CHARLIT, OP } k = END;
  std::string s;
  long long ival = 0;
  double dval = 0;
  bool isFloat = false;
  int line = 0;
};

struct CError {
  std::string msg;
  int line;
};

static std::vector<CTok> lexCpp(const std::string &src) {
  std::vector<CTok> out;
  size_t i = 0;
  int line = 1;
  bool lineStart = true;
  while (i < src.size()) {
    char c = src[i];
    if (c == '\n') {
      line++;
      i++;
      lineStart = true;
      continue;
    }
    if (c == '\r') {
      i++;
      continue;
    }
    if (c == ' ' || c == '\t') {
      i++;
      continue;
    }
    if (c == '/' && i + 1 < src.size() && src[i + 1] == '/') {
      while (i < src.size() && src[i] != '\n') i++;
      continue;
    }
    if (c == '/' && i + 1 < src.size() && src[i + 1] == '*') {
      i += 2;
      while (i + 1 < src.size() && !(src[i] == '*' && src[i + 1] == '/')) {
        if (src[i] == '\n') line++;
        i++;
      }
      i = (i + 1 < src.size()) ? i + 2 : src.size();
      continue;
    }
    if (c == '#' && lineStart) {  // 预处理指令：整行忽略
      while (i < src.size() && src[i] != '\n') i++;
      continue;
    }
    lineStart = false;
    if (c == '"') {
      i++;
      std::string val;
      bool closed = false;
      while (i < src.size()) {
        char d = src[i++];
        if (d == '"') {
          closed = true;
          break;
        }
        if (d == '\\' && i < src.size()) {
          char e = src[i++];
          if (e == 'n')
            val += '\n';
          else if (e == 't')
            val += '\t';
          else if (e == 'r')
            val += '\r';
          else if (e == '0')
            val += '\0';
          else if (e == '\\')
            val += '\\';
          else if (e == '"')
            val += '"';
          else
            val += e;
        } else {
          val += d;
        }
      }
      if (!closed) throw CError{"unterminated string", line};
      CTok t;
      t.k = CTok::STR;
      t.s = val;
      t.line = line;
      out.push_back(t);
      continue;
    }
    if (c == '\'') {
      i++;
      long long v = 0;
      if (i < src.size()) {
        char d = src[i++];
        if (d == '\\' && i < src.size()) {
          char e = src[i++];
          if (e == 'n')
            v = '\n';
          else if (e == 't')
            v = '\t';
          else if (e == '0')
            v = 0;
          else if (e == '\\')
            v = '\\';
          else if (e == '\'')
            v = '\'';
          else
            v = (unsigned char)e;
        } else {
          v = (unsigned char)d;
        }
      }
      if (i >= src.size() || src[i] != '\'') throw CError{"unterminated char literal", line};
      i++;
      CTok t;
      t.k = CTok::CHARLIT;
      t.ival = v;
      t.line = line;
      out.push_back(t);
      continue;
    }
    if (isdigit((unsigned char)c)) {
      size_t st = i;
      bool isFloat = false;
      while (i < src.size() && isdigit((unsigned char)src[i])) i++;
      if (i + 1 < src.size() && src[i] == '.' && isdigit((unsigned char)src[i + 1])) {
        isFloat = true;
        i++;
        while (i < src.size() && isdigit((unsigned char)src[i])) i++;
      }
      while (i < src.size() && (src[i] == 'u' || src[i] == 'U' || src[i] == 'l' || src[i] == 'L')) i++;
      CTok t;
      t.k = CTok::NUM;
      t.s = src.substr(st, i - st);
      t.isFloat = isFloat;
      t.dval = atof(t.s.c_str());
      t.ival = isFloat ? (long long)t.dval : strtoll(t.s.c_str(), nullptr, 10);
      t.line = line;
      out.push_back(t);
      continue;
    }
    if (isalpha((unsigned char)c) || c == '_') {
      size_t st = i;
      while (i < src.size() && (isalnum((unsigned char)src[i]) || src[i] == '_')) i++;
      CTok t;
      t.k = CTok::IDENT;
      t.s = src.substr(st, i - st);
      t.line = line;
      out.push_back(t);
      continue;
    }
    // 运算符
    static const char *ops2[] = {"==", "!=", "<=", ">=", "&&", "||", "++", "--", "+=", "-=",
                                 "*=", "/=", "%=", "<<", ">>", "::"};
    if (i + 1 < src.size()) {
      std::string two = src.substr(i, 2);
      bool ok = false;
      for (auto o : ops2)
        if (two == o) {
          ok = true;
          break;
        }
      if (ok) {
        CTok t;
        t.k = CTok::OP;
        t.s = two;
        t.line = line;
        out.push_back(t);
        i += 2;
        continue;
      }
    }
    if (strchr("+-*/%<>=(){}[];,.?:!&", c)) {
      CTok t;
      t.k = CTok::OP;
      t.s = std::string(1, c);
      t.line = line;
      out.push_back(t);
      i++;
      continue;
    }
    char msg[64];
    snprintf(msg, sizeof(msg), "unexpected character '%c'", c);
    throw CError{msg, line};
  }
  CTok e;
  e.k = CTok::END;
  e.line = line;
  out.push_back(e);
  return out;
}

// ===========================================================================
// AST
// ===========================================================================
struct CExpr;
struct CStmt;
using CEP = std::shared_ptr<CExpr>;
using CSP = std::shared_ptr<CStmt>;

struct CExpr {
  enum K {
    NUM_I,
    NUM_D,
    STR,
    IDENT,
    UNARY,
    BINOP,
    ASSIGN,
    AUG,
    TERNARY,
    CALL,
    INDEX,
    INC
  } k = NUM_I;
  int line = 0;
  long long i = 0;
  double d = 0;
  std::string s;  // op / name / string
  CEP a, b, c;
  std::vector<CEP> args;
  bool prefix = true;
};

struct CDecl {
  std::string name;
  bool isStr = false;
  bool isArray = false;
  int size = 1;
  CEP init;
  std::vector<CEP> initList;
};

struct CStmt {
  enum K { BLOCK, DECL, EXPR, IF, WHILE, FOR, RETURN, BREAK, CONTINUE, COUT, CIN, EMPTY } k = EMPTY;
  int line = 0;
  std::vector<CSP> stmts;
  std::vector<CDecl> decls;
  CEP expr;
  CSP body, orelse;
  CSP forInit;
  CEP forCond, forStep;
  bool forHasCond = false, forHasStep = false;
  std::vector<CEP> coutExprs;
  std::vector<bool> coutEndl;
  struct CinT {
    std::string name;
    CEP index;
  };
  std::vector<CinT> cinTargets;
};

struct CFunc {
  std::string name;
  std::vector<std::pair<std::string, bool>> params;  // name, isStr
  bool retStr = false;
  bool retVoid = false;
  int line = 0;
  CSP body;
};

struct CGlobal {
  CDecl decl;
};

struct CProgram {
  std::vector<CGlobal> globals;
  std::vector<CFunc> funcs;
};

// ===========================================================================
// 语法分析
// ===========================================================================
static bool isTypeWord(const std::string &s) {
  static const char *ws[] = {"int",   "long",    "short",  "char",     "bool",   "unsigned",
                             "signed", "float",  "double", "void",     "auto",   "size_t",
                             "string", "const",  "static", "inline",   "constexpr",
                             "mutable", "volatile", "register", "extern"};
  for (auto w : ws)
    if (s == w) return true;
  return false;
}

static bool isTypeStartTok(const CTok &t) {
  if (t.k != CTok::IDENT) return false;
  if (isTypeWord(t.s)) return true;
  return false;
}

class CppParser {
 public:
  explicit CppParser(std::vector<CTok> toks) : t_(std::move(toks)) {}

  CProgram parseProgram() {
    CProgram p;
    for (;;) {
      while (cur().k == CTok::IDENT && cur().s == "using") {
        while (cur().k != CTok::END && !(cur().k == CTok::OP && cur().s == ";")) advance();
        if (cur().k == CTok::OP && cur().s == ";") advance();
      }
      if (cur().k == CTok::END) break;
      if (cur().k == CTok::OP && cur().s == ";") {
        advance();
        continue;
      }
      if (!isTypeStartHere()) {
        throw CError{"expected declaration, got '" + cur().s + "'", cur().line};
      }
      TypeInfo ti = parseTypeSpec();
      if (cur().k != CTok::IDENT) throw CError{"expected name after type", cur().line};
      std::string name = cur().s;
      int line = cur().line;
      if (peek(1).k == CTok::OP && peek(1).s == "(") {
        advance();  // name
        CFunc fn;
        fn.name = name;
        fn.line = line;
        fn.retStr = ti.isStr;
        fn.retVoid = ti.isVoid;
        fn.params = parseParams();
        // 跳过可能的尾部限定符
        while (cur().k == CTok::IDENT && (cur().s == "const" || cur().s == "noexcept")) advance();
        if (cur().k == CTok::OP && cur().s == ";") {  // 原型
          advance();
          continue;
        }
        if (!(cur().k == CTok::OP && cur().s == "{")) throw CError{"expected '{' for function body", cur().line};
        fn.body = parseBlock();
        p.funcs.push_back(fn);
      } else {
        std::vector<CDecl> decls;
        parseDeclList(ti.isStr, decls);
        expectOp(";");
        for (auto &d : decls) p.globals.push_back({d});
      }
    }
    return p;
  }

 private:
  struct TypeInfo {
    bool isStr = false;
    bool isVoid = false;
  };
  std::vector<CTok> t_;
  size_t pos_ = 0;
  const CTok &cur() const { return t_[pos_]; }
  const CTok &peek(size_t n) const { return t_[pos_ + n < t_.size() ? pos_ + n : t_.size() - 1]; }
  bool isTypeStartHere() const {
    if (isTypeStartTok(cur())) return true;
    return cur().k == CTok::IDENT && cur().s == "std" && peek(1).k == CTok::OP &&
           peek(1).s == "::" && peek(2).k == CTok::IDENT && peek(2).s == "string";
  }
  void advance() {
    if (pos_ + 1 < t_.size()) pos_++;
  }
  bool isOp(const char *o) const { return cur().k == CTok::OP && cur().s == o; }
  void expectOp(const char *o) {
    if (!isOp(o)) throw CError{std::string("expected '") + o + "' got '" + cur().s + "'", cur().line};
    advance();
  }

  TypeInfo parseTypeSpec() {
    TypeInfo ti;
    bool sawChar = false, sawStar = false, sawString = false, sawVoid = false;
    for (;;) {
      if (cur().k == CTok::IDENT) {
        const std::string &s = cur().s;
        if (s == "std" && peek(1).s == "::" && peek(2).k == CTok::IDENT && peek(2).s == "string") {
          sawString = true;
          advance();
          advance();
          advance();
          continue;
        }
        if (s == "const" || s == "static" || s == "inline" || s == "constexpr" || s == "mutable" ||
            s == "volatile" || s == "register" || s == "extern") {
          advance();
          continue;
        }
        if (s == "int" || s == "long" || s == "short" || s == "bool" || s == "unsigned" ||
            s == "signed" || s == "auto" || s == "size_t" || s == "float" || s == "double") {
          advance();
          continue;
        }
        if (s == "char") {
          sawChar = true;
          advance();
          continue;
        }
        if (s == "string") {
          sawString = true;
          advance();
          continue;
        }
        if (s == "void") {
          sawVoid = true;
          advance();
          continue;
        }
      }
      break;
    }
    while (isOp("*") || isOp("&")) {
      sawStar = true;
      advance();
    }
    ti.isStr = sawString || (sawChar && sawStar);
    ti.isVoid = sawVoid && !sawStar && !sawString;
    return ti;
  }

  std::vector<std::pair<std::string, bool>> parseParams() {
    std::vector<std::pair<std::string, bool>> params;
    expectOp("(");
    if (isOp(")")) {
      advance();
      return params;
    }
    if (cur().k == CTok::IDENT && cur().s == "void" && peek(1).k == CTok::OP && peek(1).s == ")") {
      advance();
      advance();
      return params;
    }
    for (;;) {
      TypeInfo pt = parseTypeSpec();
      std::string name;
      if (cur().k == CTok::IDENT) {
        name = cur().s;
        advance();
      }
      if (isOp("[")) {  // 数组参数不支持，跳过 []
        advance();
        if (cur().k == CTok::NUM) advance();
        expectOp("]");
      }
      params.push_back({name, pt.isStr});
      if (isOp(",")) {
        advance();
        continue;
      }
      break;
    }
    expectOp(")");
    return params;
  }

  void parseDeclList(bool isStr, std::vector<CDecl> &out) {
    for (;;) {
      CDecl d;
      d.isStr = isStr;
      if (cur().k != CTok::IDENT) throw CError{"expected variable name", cur().line};
      d.name = cur().s;
      advance();
      if (isOp("[")) {
        advance();
        if (cur().k != CTok::NUM || cur().isFloat)
          throw CError{"array size must be an integer literal", cur().line};
        d.size = (int)cur().ival;
        if (d.size <= 0 || d.size > 1024) throw CError{"invalid array size", cur().line};
        d.isArray = true;
        advance();
        expectOp("]");
      }
      if (isOp("=")) {
        advance();
        if (d.isArray) {
          expectOp("{");
          if (!isOp("}")) {
            for (;;) {
              d.initList.push_back(parseExpr());
              if (isOp(",")) {
                advance();
                if (isOp("}")) break;
                continue;
              }
              break;
            }
          }
          expectOp("}");
        } else {
          d.init = parseExpr();
        }
      }
      out.push_back(d);
      if (isOp(",")) {
        advance();
        continue;
      }
      break;
    }
  }

  CSP parseBlock() {
    auto st = std::make_shared<CStmt>();
    st->k = CStmt::BLOCK;
    st->line = cur().line;
    expectOp("{");
    while (!(cur().k == CTok::OP && cur().s == "}")) {
      if (cur().k == CTok::END) throw CError{"unexpected end of file in block", cur().line};
      st->stmts.push_back(parseStmt());
    }
    expectOp("}");
    return st;
  }

  bool isCoutStart() const {
    if (cur().k == CTok::IDENT && cur().s == "cout") return true;
    if (cur().k == CTok::IDENT && cur().s == "std" && peek(1).s == "::" && peek(2).k == CTok::IDENT &&
        peek(2).s == "cout")
      return true;
    return false;
  }
  bool isCinStart() const {
    if (cur().k == CTok::IDENT && cur().s == "cin") return true;
    if (cur().k == CTok::IDENT && cur().s == "std" && peek(1).s == "::" && peek(2).k == CTok::IDENT &&
        peek(2).s == "cin")
      return true;
    return false;
  }
  bool isEndl() const {
    if (cur().k == CTok::IDENT && cur().s == "endl") return true;
    if (cur().k == CTok::IDENT && cur().s == "std" && peek(1).s == "::" && peek(2).k == CTok::IDENT &&
        peek(2).s == "endl")
      return true;
    return false;
  }

  CSP parseStmt() {
    int line = cur().line;
    if (isOp("{")) return parseBlock();
    if (isOp(";")) {
      advance();
      auto s = std::make_shared<CStmt>();
      s->k = CStmt::EMPTY;
      s->line = line;
      return s;
    }
    if (cur().k == CTok::IDENT) {
      const std::string kw = cur().s;
      if (kw == "if") {
        advance();
        expectOp("(");
        auto s = std::make_shared<CStmt>();
        s->k = CStmt::IF;
        s->line = line;
        s->expr = parseExpr();
        expectOp(")");
        s->body = parseStmt();
        if (cur().k == CTok::IDENT && cur().s == "else") {
          advance();
          s->orelse = parseStmt();
        }
        return s;
      }
      if (kw == "while") {
        advance();
        expectOp("(");
        auto s = std::make_shared<CStmt>();
        s->k = CStmt::WHILE;
        s->line = line;
        s->expr = parseExpr();
        expectOp(")");
        s->body = parseStmt();
        return s;
      }
      if (kw == "for") {
        advance();
        expectOp("(");
        auto s = std::make_shared<CStmt>();
        s->k = CStmt::FOR;
        s->line = line;
        if (isOp(";")) {
          advance();
        } else if (isTypeStartHere()) {
          TypeInfo ti = parseTypeSpec();
          auto ini = std::make_shared<CStmt>();
          ini->k = CStmt::DECL;
          ini->line = line;
          parseDeclList(ti.isStr, ini->decls);
          expectOp(";");
          s->forInit = ini;
        } else {
          auto ini = std::make_shared<CStmt>();
          ini->k = CStmt::EXPR;
          ini->line = line;
          ini->expr = parseExpr();
          expectOp(";");
          s->forInit = ini;
        }
        if (!isOp(";")) {
          s->forCond = parseExpr();
          s->forHasCond = true;
        }
        expectOp(";");
        if (!isOp(")")) {
          s->forStep = parseExpr();
          s->forHasStep = true;
        }
        expectOp(")");
        s->body = parseStmt();
        return s;
      }
      if (kw == "return") {
        advance();
        auto s = std::make_shared<CStmt>();
        s->k = CStmt::RETURN;
        s->line = line;
        if (!isOp(";")) s->expr = parseExpr();
        expectOp(";");
        return s;
      }
      if (kw == "break") {
        advance();
        expectOp(";");
        auto s = std::make_shared<CStmt>();
        s->k = CStmt::BREAK;
        s->line = line;
        return s;
      }
      if (kw == "continue") {
        advance();
        expectOp(";");
        auto s = std::make_shared<CStmt>();
        s->k = CStmt::CONTINUE;
        s->line = line;
        return s;
      }
      if (isCoutStart()) {
        if (cur().s == "std") {
          advance();
          advance();
        }
        advance();  // cout
        auto s = std::make_shared<CStmt>();
        s->k = CStmt::COUT;
        s->line = line;
        expectOp("<<");
        for (;;) {
          if (isEndl()) {
            if (cur().s == "std") {
              advance();
              advance();
            }
            advance();
            s->coutEndl.push_back(true);
            s->coutExprs.push_back(nullptr);
          } else {
            s->coutEndl.push_back(false);
            s->coutExprs.push_back(parseExpr());
          }
          if (isOp("<<")) {
            advance();
            continue;
          }
          break;
        }
        expectOp(";");
        return s;
      }
      if (isCinStart()) {
        if (cur().s == "std") {
          advance();
          advance();
        }
        advance();  // cin
        auto s = std::make_shared<CStmt>();
        s->k = CStmt::CIN;
        s->line = line;
        for (;;) {
          expectOp(">>");
          CStmt::CinT ct;
          if (cur().k != CTok::IDENT) throw CError{"cin needs variable", cur().line};
          ct.name = cur().s;
          advance();
          if (isOp("[")) {
            advance();
            ct.index = parseExpr();
            expectOp("]");
          }
          s->cinTargets.push_back(ct);
          if (isOp(">>")) continue;
          break;
        }
        expectOp(";");
        return s;
      }
      if (isTypeStartHere()) {
        TypeInfo ti = parseTypeSpec();
        auto s = std::make_shared<CStmt>();
        s->k = CStmt::DECL;
        s->line = line;
        parseDeclList(ti.isStr, s->decls);
        expectOp(";");
        return s;
      }
    }
    auto s = std::make_shared<CStmt>();
    s->k = CStmt::EXPR;
    s->line = line;
    s->expr = parseExpr();
    expectOp(";");
    return s;
  }

  CEP parseExpr() { return parseAssign(); }

  CEP parseAssign() {
    CEP l = parseTernary();
    if (isOp("=")) {
      int ln = cur().line;
      advance();
      CEP r = parseAssign();
      if (l->k != CExpr::IDENT && l->k != CExpr::INDEX)
        throw CError{"cannot assign to this expression", ln};
      auto e = std::make_shared<CExpr>();
      e->k = CExpr::ASSIGN;
      e->line = ln;
      e->a = l;
      e->b = r;
      return e;
    }
    static const char *augs[] = {"+=", "-=", "*=", "/=", "%="};
    for (auto au : augs) {
      if (isOp(au)) {
        int ln = cur().line;
        advance();
        CEP r = parseAssign();
        if (l->k != CExpr::IDENT) throw CError{"augmented assignment needs variable", ln};
        auto e = std::make_shared<CExpr>();
        e->k = CExpr::AUG;
        e->line = ln;
        e->s = std::string(au).substr(0, 1);
        e->a = l;
        e->b = r;
        return e;
      }
    }
    return l;
  }

  CEP parseTernary() {
    CEP c = parseOr();
    if (isOp("?")) {
      int ln = cur().line;
      advance();
      CEP t = parseExpr();
      expectOp(":");
      CEP f = parseTernary();
      auto e = std::make_shared<CExpr>();
      e->k = CExpr::TERNARY;
      e->line = ln;
      e->a = c;
      e->b = t;
      e->c = f;
      return e;
    }
    return c;
  }

  CEP parseOr() {
    CEP l = parseAnd();
    while (isOp("||")) {
      int ln = cur().line;
      advance();
      CEP r = parseAnd();
      auto e = std::make_shared<CExpr>();
      e->k = CExpr::BINOP;
      e->line = ln;
      e->s = "||";
      e->a = l;
      e->b = r;
      l = e;
    }
    return l;
  }

  CEP parseAnd() {
    CEP l = parseCmp();
    while (isOp("&&")) {
      int ln = cur().line;
      advance();
      CEP r = parseCmp();
      auto e = std::make_shared<CExpr>();
      e->k = CExpr::BINOP;
      e->line = ln;
      e->s = "&&";
      e->a = l;
      e->b = r;
      l = e;
    }
    return l;
  }

  CEP parseCmp() {
    CEP l = parseAdd();
    while (isOp("==") || isOp("!=") || isOp("<") || isOp(">") || isOp("<=") || isOp(">=")) {
      std::string op = cur().s;
      int ln = cur().line;
      advance();
      CEP r = parseAdd();
      auto e = std::make_shared<CExpr>();
      e->k = CExpr::BINOP;
      e->line = ln;
      e->s = op;
      e->a = l;
      e->b = r;
      l = e;
    }
    return l;
  }

  CEP parseAdd() {
    CEP l = parseMul();
    while (isOp("+") || isOp("-")) {
      std::string op = cur().s;
      int ln = cur().line;
      advance();
      CEP r = parseMul();
      auto e = std::make_shared<CExpr>();
      e->k = CExpr::BINOP;
      e->line = ln;
      e->s = op;
      e->a = l;
      e->b = r;
      l = e;
    }
    return l;
  }

  CEP parseMul() {
    CEP l = parseUnary();
    while (isOp("*") || isOp("/") || isOp("%")) {
      std::string op = cur().s;
      int ln = cur().line;
      advance();
      CEP r = parseUnary();
      auto e = std::make_shared<CExpr>();
      e->k = CExpr::BINOP;
      e->line = ln;
      e->s = op;
      e->a = l;
      e->b = r;
      l = e;
    }
    return l;
  }

  CEP parseUnary() {
    if (isOp("++") || isOp("--")) {
      std::string op = cur().s;
      int ln = cur().line;
      advance();
      CEP x = parsePostfix();
      if (x->k != CExpr::IDENT) throw CError{"++/-- needs a variable", ln};
      auto e = std::make_shared<CExpr>();
      e->k = CExpr::INC;
      e->line = ln;
      e->s = op;
      e->prefix = true;
      e->a = x;
      return e;
    }
    if (isOp("-") || isOp("+") || isOp("!")) {
      std::string op = cur().s;
      int ln = cur().line;
      advance();
      CEP x = parseUnary();
      auto e = std::make_shared<CExpr>();
      e->k = CExpr::UNARY;
      e->line = ln;
      e->s = op;
      e->a = x;
      return e;
    }
    return parsePostfix();
  }

  CEP parsePostfix() {
    CEP e = parseAtom();
    for (;;) {
      if (isOp("[")) {
        int ln = cur().line;
        advance();
        CEP idx = parseExpr();
        expectOp("]");
        if (e->k != CExpr::IDENT) throw CError{"indexing needs an array name", ln};
        auto x = std::make_shared<CExpr>();
        x->k = CExpr::INDEX;
        x->line = ln;
        x->a = e;
        x->b = idx;
        e = x;
      } else if (isOp("(")) {
        int ln = cur().line;
        if (e->k != CExpr::IDENT) throw CError{"call target must be a function name", ln};
        advance();
        auto call = std::make_shared<CExpr>();
        call->k = CExpr::CALL;
        call->line = ln;
        call->s = e->s;
        if (!isOp(")")) {
          for (;;) {
            call->args.push_back(parseExpr());
            if (isOp(",")) {
              advance();
              continue;
            }
            break;
          }
        }
        expectOp(")");
        e = call;
      } else if (isOp("++") || isOp("--")) {
        if (e->k != CExpr::IDENT) throw CError{"++/-- needs a variable", cur().line};
        auto x = std::make_shared<CExpr>();
        x->k = CExpr::INC;
        x->line = cur().line;
        x->s = cur().s;
        x->prefix = false;
        x->a = e;
        advance();
        e = x;
      } else {
        break;
      }
    }
    return e;
  }

  CEP parseAtom() {
    const CTok &t = cur();
    if (t.k == CTok::NUM) {
      auto e = std::make_shared<CExpr>();
      e->k = t.isFloat ? CExpr::NUM_D : CExpr::NUM_I;
      e->line = t.line;
      e->i = t.ival;
      e->d = t.dval;
      advance();
      return e;
    }
    if (t.k == CTok::CHARLIT) {
      auto e = std::make_shared<CExpr>();
      e->k = CExpr::NUM_I;
      e->line = t.line;
      e->i = t.ival;
      advance();
      return e;
    }
    if (t.k == CTok::STR) {
      auto e = std::make_shared<CExpr>();
      e->k = CExpr::STR;
      e->line = t.line;
      e->s = t.s;
      advance();
      return e;
    }
    if (t.k == CTok::IDENT) {
      if (t.s == "true") {
        auto e = std::make_shared<CExpr>();
        e->k = CExpr::NUM_I;
        e->line = t.line;
        e->i = 1;
        advance();
        return e;
      }
      if (t.s == "false") {
        auto e = std::make_shared<CExpr>();
        e->k = CExpr::NUM_I;
        e->line = t.line;
        e->i = 0;
        advance();
        return e;
      }
      if (t.s == "nullptr" || t.s == "NULL") {
        auto e = std::make_shared<CExpr>();
        e->k = CExpr::NUM_I;
        e->line = t.line;
        e->i = 0;
        advance();
        return e;
      }
      auto e = std::make_shared<CExpr>();
      e->k = CExpr::IDENT;
      e->line = t.line;
      e->s = t.s;
      advance();
      return e;
    }
    if (isOp("(")) {
      advance();
      CEP e = parseExpr();
      expectOp(")");
      return e;
    }
    throw CError{"syntax error near '" + t.s + "'", t.line};
  }
};

// ===========================================================================
// 字节码定义
// ===========================================================================
enum Op : uint8_t {
  OP_PUSH_I64 = 1,
  OP_PUSH_DBL,
  OP_PUSH_STR,
  OP_LD_LOCAL,
  OP_ST_LOCAL,
  OP_LD_GLOBAL,
  OP_ST_GLOBAL,
  OP_LD_ARR_LOCAL,
  OP_ST_ARR_LOCAL,
  OP_ST_ARR_LOCAL_KEEP,
  OP_LD_ARR_GLOBAL,
  OP_ST_ARR_GLOBAL,
  OP_ST_ARR_GLOBAL_KEEP,
  OP_ADD,
  OP_SUB,
  OP_MUL,
  OP_DIV,
  OP_MOD,
  OP_NEG,
  OP_NOT,
  OP_EQ,
  OP_NE,
  OP_LT,
  OP_GT,
  OP_LE,
  OP_GE,
  OP_JMP,
  OP_JZ,
  OP_JNZ,
  OP_CALL,
  OP_RET,
  OP_DUP,
  OP_POP,
  OP_PRINT,
  OP_PRINTNL,
  OP_READ_INT,
  OP_READ_STR,
  OP_HALT,
  // --- 标准库扩展（MINIEXE_EXT_STDLIB.md）---
  OP_PRINTF,   // u8 argc
  OP_MATH1,    // u8 fn
  OP_MATH2,    // u8 fn
  OP_GETCHAR,
  OP_READLINE,
  OP_ASORT,    // u8 kind(0=local,1=global) u16 base
  OP_AREV,     // u8 kind u16 base
  OP_AFIND,    // u8 kind u16 base
  // --- 标准库扩展 2（字符串 / 时间 / 随机 / 数组统计 / 格式化到字符串）---
  OP_SLEN,     // 弹 string → 压 int 长度
  OP_SCHAR,    // 弹 idx, 弹 s → 压 int 字符码（越界 -1）
  OP_SCHR,     // 弹 int → 压 string（1 字节；0 或越界 → 空串）
  OP_SSUB,     // 弹 len, 弹 start, 弹 s → 压 string 子串
  OP_SFIND,    // 弹 sub, 弹 s → 压 int 下标或 -1
  OP_SPRINTF,  // u8 argc：同 printf，但结果压 string（不输出）
  OP_TIME,     // u8 fn：0 = millis() 压 int；1 = delay(ms) 弹 int
  OP_RAND,     // u8 fn：0 = rand() 压 int；1 = srand(seed) 弹 int
  OP_ARRRED    // u8 fn(0 sum, 1 count, 2 min, 3 max) u8 kind u16 base
};

static void putByte(std::vector<uint8_t> &c, uint8_t v) { c.push_back(v); }
static void putU16(std::vector<uint8_t> &c, uint16_t v) {
  c.push_back((uint8_t)(v & 0xFF));
  c.push_back((uint8_t)((v >> 8) & 0xFF));
}
static void putU32(std::vector<uint8_t> &c, uint32_t v) {
  for (int i = 0; i < 4; i++) c.push_back((uint8_t)((v >> (8 * i)) & 0xFF));
}
static void putI32(std::vector<uint8_t> &c, int32_t v) { putU32(c, (uint32_t)v); }
static void putI64(std::vector<uint8_t> &c, int64_t v) {
  uint64_t u = (uint64_t)v;
  for (int i = 0; i < 8; i++) c.push_back((uint8_t)((u >> (8 * i)) & 0xFF));
}
static void putDbl(std::vector<uint8_t> &c, double d) {
  uint64_t u;
  memcpy(&u, &d, 8);
  for (int i = 0; i < 8; i++) c.push_back((uint8_t)((u >> (8 * i)) & 0xFF));
}

// ===========================================================================
// 代码生成
// ===========================================================================
struct VarInfo {
  bool isStr = false;
  bool isArray = false;
  int size = 1;
  bool isGlobal = false;
  int slot = 0;
};

struct LocalScope {
  std::map<std::string, VarInfo> vars;
};

struct CodeGen {
  CProgram &prog;
  std::vector<uint8_t> code;
  std::vector<std::string> strings;
  std::map<std::string, int> strMap;
  std::map<std::string, VarInfo> globals;
  std::map<std::string, int> funcId;
  std::vector<LocalScope> scopes;
  int nextSlot = 0;
  int maxSlot = 0;

  struct LoopCtx {
    std::vector<int> breaks;
    std::vector<int> conts;
    bool contKnown = false;
    int contTarget = 0;
  };
  std::vector<LoopCtx> loops;

  // 函数信息（代码生成后回填）
  struct FuncRT {
    uint32_t entry;
    uint32_t slots;
  };
  std::vector<FuncRT> funcsRT;
  int mainId = -1;

  explicit CodeGen(CProgram &p) : prog(p) {}

  void emit(uint8_t op) { putByte(code, op); }
  void emitU16(uint8_t op, uint16_t v) {
    putByte(code, op);
    putU16(code, v);
  }
  int emitJump(uint8_t op) {
    putByte(code, op);
    int off = (int)code.size();
    putI32(code, 0);
    return off;
  }
  void patchJump(int off, uint32_t target) {
    code[off] = (uint8_t)(target & 0xFF);
    code[off + 1] = (uint8_t)((target >> 8) & 0xFF);
    code[off + 2] = (uint8_t)((target >> 16) & 0xFF);
    code[off + 3] = (uint8_t)((target >> 24) & 0xFF);
  }
  uint32_t here() const { return (uint32_t)code.size(); }
  int strIndex(const std::string &s) {
    auto it = strMap.find(s);
    if (it != strMap.end()) return it->second;
    int id = (int)strings.size();
    strings.push_back(s);
    strMap[s] = id;
    return id;
  }

  VarInfo *lookup(const std::string &name) {
    for (int i = (int)scopes.size() - 1; i >= 0; i--) {
      auto it = scopes[i].vars.find(name);
      if (it != scopes[i].vars.end()) return &it->second;
    }
    auto it = globals.find(name);
    if (it != globals.end()) return &it->second;
    return nullptr;
  }

  void pushScope() { scopes.push_back(LocalScope()); }
  void popScope() { scopes.pop_back(); }

  void compile() {
    // 分配全局槽位
    int gslot = 0;
    for (auto &g : prog.globals) {
      VarInfo v;
      v.isStr = g.decl.isStr;
      v.isArray = g.decl.isArray;
      v.size = g.decl.isArray ? g.decl.size : 1;
      v.isGlobal = true;
      v.slot = gslot;
      gslot += v.size;
      globals[g.decl.name] = v;
    }
    if (gslot > 4000) throw CError{"too many global variables", 0};
    for (size_t i = 0; i < prog.funcs.size(); i++) funcId[prog.funcs[i].name] = (int)i;

    // 全局初始化代码
    for (auto &g : prog.globals) {
      VarInfo &v = globals[g.decl.name];
      if (g.decl.isArray) {
        if ((int)g.decl.initList.size() > v.size) throw CError{"too many initializers", 0};
        for (size_t k = 0; k < g.decl.initList.size(); k++) {
          putByte(code, OP_PUSH_I64);
          putI64(code, (int64_t)k);
          genExpr(g.decl.initList[k]);
          emitU16(OP_ST_ARR_GLOBAL, (uint16_t)v.slot);
        }
      } else if (g.decl.init) {
        genExpr(g.decl.init);
        emitU16(OP_ST_GLOBAL, (uint16_t)v.slot);
      } else if (g.decl.isStr) {
        int si = strIndex("");
        emit(OP_PUSH_STR);
        putU32(code, (uint32_t)si);
        emitU16(OP_ST_GLOBAL, (uint16_t)v.slot);
      }
    }

    // 入口：CALL main; HALT
    int callPos = (int)code.size();
    emit(OP_CALL);
    putU16(code, 0);  // 待回填 main 的函数号
    putByte(code, 0);
    emit(OP_HALT);

    // 编译所有函数
    for (size_t i = 0; i < prog.funcs.size(); i++) {
      if (prog.funcs[i].name == "main") mainId = (int)i;
      CFunc &fn = prog.funcs[i];
      FuncRT rt;
      rt.entry = here();
      scopes.clear();
      nextSlot = 0;
      maxSlot = 0;
      pushScope();
      for (auto &pp : fn.params) {
        VarInfo v;
        v.isStr = pp.second;
        v.isArray = false;
        v.size = 1;
        v.isGlobal = false;
        v.slot = nextSlot++;
        if (nextSlot > maxSlot) maxSlot = nextSlot;
        scopes.back().vars[pp.first] = v;
      }
      genStmt(fn.body.get());
      emit(OP_PUSH_I64);
      putI64(code, 0);
      emit(OP_RET);
      popScope();
      rt.slots = (uint32_t)maxSlot;
      if (maxSlot > 2048) throw CError{"function too many locals", fn.line};
      funcsRT.push_back(rt);
    }
    if (mainId < 0) throw CError{"no int main() function found", 0};
    code[callPos + 1] = (uint8_t)(mainId & 0xFF);
    code[callPos + 2] = (uint8_t)((mainId >> 8) & 0xFF);
  }

  void genDecl(const CDecl &d) {
    VarInfo v;
    v.isStr = d.isStr;
    v.isArray = d.isArray;
    v.size = d.isArray ? d.size : 1;
    v.isGlobal = false;
    v.slot = nextSlot;
    nextSlot += v.size;
    if (nextSlot > maxSlot) maxSlot = nextSlot;
    if (nextSlot > 2048) throw CError{"too many local slots", 0};
    scopes.back().vars[d.name] = v;
    if (d.isArray) {
      if ((int)d.initList.size() > v.size) throw CError{"too many initializers", 0};
      for (size_t k = 0; k < d.initList.size(); k++) {
        putByte(code, OP_PUSH_I64);
        putI64(code, (int64_t)k);
        genExpr(d.initList[k]);
        emitU16(OP_ST_ARR_LOCAL, (uint16_t)v.slot);
      }
      if (!d.initList.empty()) {
        // 注：因为元素初始化可能产生表达式副作用，逐元素写入即可
      }
    } else if (d.init) {
      genExpr(d.init);
      emitU16(OP_ST_LOCAL, (uint16_t)v.slot);
    } else if (d.isStr) {
      int si = strIndex("");
      emit(OP_PUSH_STR);
      putU32(code, (uint32_t)si);
      emitU16(OP_ST_LOCAL, (uint16_t)v.slot);
    }
  }

  void genStmt(CStmt *s) {
    if (!s) return;
    switch (s->k) {
      case CStmt::EMPTY:
        return;
      case CStmt::BLOCK:
        pushScope();
        for (auto &x : s->stmts) genStmt(x.get());
        popScope();
        return;
      case CStmt::DECL:
        for (auto &d : s->decls) genDecl(d);
        return;
      case CStmt::EXPR:
        genExpr(s->expr);
        emit(OP_POP);
        return;
      case CStmt::IF: {
        genExpr(s->expr);
        int jz = emitJump(OP_JZ);
        genStmt(s->body.get());
        if (s->orelse) {
          int jmp = emitJump(OP_JMP);
          patchJump(jz, here());
          genStmt(s->orelse.get());
          patchJump(jmp, here());
        } else {
          patchJump(jz, here());
        }
        return;
      }
      case CStmt::WHILE: {
        uint32_t start = here();
        genExpr(s->expr);
        int jz = emitJump(OP_JZ);
        LoopCtx ctx;
        ctx.contKnown = true;
        ctx.contTarget = (int)start;
        loops.push_back(ctx);
        genStmt(s->body.get());
        LoopCtx done = loops.back();
        loops.pop_back();
        emit(OP_JMP);
        putI32(code, (int32_t)start);
        uint32_t end = here();
        patchJump(jz, end);
        for (int off : done.breaks) patchJump(off, end);
        return;
      }
      case CStmt::FOR: {
        pushScope();
        if (s->forInit) genStmt(s->forInit.get());
        uint32_t condStart = here();
        int jz = -1;
        if (s->forHasCond) {
          genExpr(s->forCond);
          jz = emitJump(OP_JZ);
        }
        LoopCtx ctx;
        ctx.contKnown = false;
        loops.push_back(ctx);
        genStmt(s->body.get());
        LoopCtx done = loops.back();
        loops.pop_back();
        uint32_t stepStart = here();
        for (int off : done.conts) patchJump(off, stepStart);
        if (s->forHasStep) {
          genExpr(s->forStep);
          emit(OP_POP);
        }
        emit(OP_JMP);
        putI32(code, (int32_t)condStart);
        uint32_t end = here();
        if (jz >= 0) patchJump(jz, end);
        for (int off : done.breaks) patchJump(off, end);
        popScope();
        return;
      }
      case CStmt::RETURN:
        if (s->expr)
          genExpr(s->expr);
        else {
          putByte(code, OP_PUSH_I64);
          putI64(code, 0);
        }
        emit(OP_RET);
        return;
      case CStmt::BREAK: {
        if (loops.empty()) throw CError{"break outside loop", s->line};
        int off = emitJump(OP_JMP);
        loops.back().breaks.push_back(off);
        return;
      }
      case CStmt::CONTINUE: {
        if (loops.empty()) throw CError{"continue outside loop", s->line};
        if (loops.back().contKnown) {
          emit(OP_JMP);
          putI32(code, (int32_t)loops.back().contTarget);
        } else {
          int off = emitJump(OP_JMP);
          loops.back().conts.push_back(off);
        }
        return;
      }
      case CStmt::COUT: {
        for (size_t i = 0; i < s->coutExprs.size(); i++) {
          if (s->coutEndl[i]) {
            emit(OP_PRINTNL);
          } else {
            genExpr(s->coutExprs[i]);
            emit(OP_PRINT);
          }
        }
        return;
      }
      case CStmt::CIN: {
        for (auto &ct : s->cinTargets) {
          VarInfo *v = lookup(ct.name);
          if (!v) throw CError{"undeclared variable: " + ct.name, s->line};
          bool isStr = v->isStr && !v->isArray;
          if (ct.index) {
            genExpr(ct.index);
            emit(isStr ? OP_READ_STR : OP_READ_INT);
            emitU16(v->isGlobal ? OP_ST_ARR_GLOBAL : OP_ST_ARR_LOCAL, (uint16_t)v->slot);
          } else {
            emit(isStr ? OP_READ_STR : OP_READ_INT);
            emitU16(v->isGlobal ? OP_ST_GLOBAL : OP_ST_LOCAL, (uint16_t)v->slot);
          }
        }
        return;
      }
      default:
        return;
    }
  }

  static int math1Id(const std::string &n) {
    static const char *names[] = {"sqrt", "fabs", "floor", "ceil", "round", "trunc",
                                  "sin", "cos", "tan", "asin", "acos", "atan",
                                  "exp", "log", "log10", "sinh", "cosh", "tanh",
                                  "log2", "cbrt"};
    for (int i = 0; i < 20; i++)
      if (n == names[i]) return i;
    return -1;
  }
  static int math2Id(const std::string &n) {
    static const char *names[] = {"pow", "fmod", "atan2"};
    for (int i = 0; i < 3; i++)
      if (n == names[i]) return i;
    return -1;
  }

  // 标准库内建函数（printf / 数学 / getchar / readline / 数组算法）。
  // 只有在程序没有定义同名函数时才会走到这里。
  void genBuiltinCall(CEP e) {
    const std::string &nm = e->s;
    int nargs = (int)e->args.size();
    if (nm == "printf") {
      if (nargs < 1 || nargs > 8) throw CError{"printf needs 1..8 arguments", e->line};
      for (auto &a : e->args) genExpr(a);
      emit(OP_PRINTF);
      putByte(code, (uint8_t)nargs);
      return;
    }
    int m1 = math1Id(nm);
    if (m1 >= 0) {
      if (nargs != 1) throw CError{nm + " needs 1 argument", e->line};
      genExpr(e->args[0]);
      emit(OP_MATH1);
      putByte(code, (uint8_t)m1);
      return;
    }
    int m2 = math2Id(nm);
    if (m2 >= 0) {
      if (nargs != 2) throw CError{nm + " needs 2 arguments", e->line};
      genExpr(e->args[0]);
      genExpr(e->args[1]);
      emit(OP_MATH2);
      putByte(code, (uint8_t)m2);
      return;
    }
    if (nm == "getchar") {
      if (nargs != 0) throw CError{"getchar takes no arguments", e->line};
      emit(OP_GETCHAR);
      return;
    }
    if (nm == "readline") {
      if (nargs != 0) throw CError{"readline takes no arguments", e->line};
      emit(OP_READLINE);
      return;
    }
    if (nm == "sprintf") {
      if (nargs < 1 || nargs > 8) throw CError{"sprintf needs 1..8 arguments", e->line};
      for (auto &a : e->args) genExpr(a);
      emit(OP_SPRINTF);
      putByte(code, (uint8_t)nargs);
      return;
    }
    // 字符串内建：slen(s) / schar(s,i) / chr(i) / ssub(s,start,len) / sfind(s,sub)
    {
      int need = -1;
      uint8_t sop = 0;
      if (nm == "slen") {
        need = 1;
        sop = OP_SLEN;
      } else if (nm == "schar") {
        need = 2;
        sop = OP_SCHAR;
      } else if (nm == "chr") {
        need = 1;
        sop = OP_SCHR;
      } else if (nm == "ssub") {
        need = 3;
        sop = OP_SSUB;
      } else if (nm == "sfind") {
        need = 2;
        sop = OP_SFIND;
      }
      if (sop) {
        if (nargs != need)
          throw CError{nm + (need == 1 ? " needs 1 argument"
                                      : " needs " + std::to_string(need) + " arguments"),
                       e->line};
        for (auto &a : e->args) genExpr(a);
        emit(sop);
        return;
      }
    }
    if (nm == "millis") {
      if (nargs != 0) throw CError{"millis takes no arguments", e->line};
      emit(OP_TIME);
      putByte(code, 0);
      return;
    }
    if (nm == "delay") {
      if (nargs != 1) throw CError{"delay needs 1 argument", e->line};
      genExpr(e->args[0]);
      emit(OP_TIME);
      putByte(code, 1);
      return;
    }
    if (nm == "rand") {
      if (nargs != 0) throw CError{"rand takes no arguments", e->line};
      emit(OP_RAND);
      putByte(code, 0);
      return;
    }
    if (nm == "srand") {
      if (nargs != 1) throw CError{"srand needs 1 argument", e->line};
      genExpr(e->args[0]);
      emit(OP_RAND);
      putByte(code, 1);
      return;
    }
    if (nm == "exit") {
      if (nargs != 1) throw CError{"exit needs 1 argument", e->line};
      genExpr(e->args[0]);
      emit(OP_HALT);
      return;
    }
    if (nm == "assert") {
      if (nargs != 1) throw CError{"assert needs 1 argument", e->line};
      genExpr(e->args[0]);
      int jnz = emitJump(OP_JNZ);
      int si = strIndex("Assertion failed (line " + std::to_string(e->line) + ")\n");
      emit(OP_PUSH_STR);
      putU32(code, (uint32_t)si);
      emit(OP_PRINT);
      emit(OP_PUSH_I64);
      putI64(code, 1);
      emit(OP_HALT);
      patchJump(jnz, here());
      emit(OP_PUSH_I64);
      putI64(code, 0);
      return;
    }
    if (nm == "arrsum" || nm == "arrcount" || nm == "arrmin" || nm == "arrmax") {
      int fn = (nm == "arrsum") ? 0 : (nm == "arrcount") ? 1 : (nm == "arrmin") ? 2 : 3;
      int want = (fn == 1) ? 3 : 2;
      if (nargs != want)
        throw CError{nm + (want == 2 ? " needs 2 arguments" : " needs 3 arguments"), e->line};
      if (e->args[0]->k != CExpr::IDENT)
        throw CError{nm + ": first argument must be an array name", e->line};
      VarInfo *v = lookup(e->args[0]->s);
      if (!v) throw CError{"undeclared array: " + e->args[0]->s, e->line};
      if (!v->isArray) throw CError{"not an array: " + e->args[0]->s, e->line};
      genExpr(e->args[1]);
      if (fn == 1) genExpr(e->args[2]);
      emit(OP_ARRRED);
      putByte(code, (uint8_t)fn);
      putByte(code, (uint8_t)(v->isGlobal ? 1 : 0));
      putU16(code, (uint16_t)v->slot);
      return;
    }
    if (nm == "sort" || nm == "reverse" || nm == "find") {
      int want = (nm == "find") ? 3 : 2;
      if (nargs != want)
        throw CError{nm + " needs " + std::to_string(want) + " arguments", e->line};
      if (e->args[0]->k != CExpr::IDENT)
        throw CError{nm + ": first argument must be an array name", e->line};
      VarInfo *v = lookup(e->args[0]->s);
      if (!v) throw CError{"undeclared array: " + e->args[0]->s, e->line};
      if (!v->isArray) throw CError{"not an array: " + e->args[0]->s, e->line};
      if (nm == "find") {
        genExpr(e->args[1]);
        genExpr(e->args[2]);
        emit(OP_AFIND);
      } else {
        genExpr(e->args[1]);
        emit(nm == "sort" ? OP_ASORT : OP_AREV);
      }
      putByte(code, (uint8_t)(v->isGlobal ? 1 : 0));
      putU16(code, (uint16_t)v->slot);
      return;
    }
    throw CError{"unknown function: " + nm, e->line};
  }

  void genExpr(CEP e) {
    if (!e) {
      putByte(code, OP_PUSH_I64);
      putI64(code, 0);
      return;
    }
    switch (e->k) {
      case CExpr::NUM_I:
        putByte(code, OP_PUSH_I64);
        putI64(code, (int64_t)e->i);
        return;
      case CExpr::NUM_D:
        putByte(code, OP_PUSH_DBL);
        putDbl(code, e->d);
        return;
      case CExpr::STR: {
        int si = strIndex(e->s);
        emit(OP_PUSH_STR);
        putU32(code, (uint32_t)si);
        return;
      }
      case CExpr::IDENT: {
        VarInfo *v = lookup(e->s);
        if (!v) throw CError{"undeclared variable: " + e->s, e->line};
        if (v->isArray) throw CError{"array needs an index: " + e->s, e->line};
        emitU16(v->isGlobal ? OP_LD_GLOBAL : OP_LD_LOCAL, (uint16_t)v->slot);
        return;
      }
      case CExpr::UNARY: {
        genExpr(e->a);
        if (e->s == "-")
          emit(OP_NEG);
        else if (e->s == "!")
          emit(OP_NOT);
        return;
      }
      case CExpr::BINOP: {
        if (e->s == "&&") {
          genExpr(e->a);
          int jz1 = emitJump(OP_JZ);
          genExpr(e->b);
          int jz2 = emitJump(OP_JZ);
          putByte(code, OP_PUSH_I64);
          putI64(code, 1);
          int jmp = emitJump(OP_JMP);
          uint32_t falseL = here();
          patchJump(jz1, falseL);
          patchJump(jz2, falseL);
          putByte(code, OP_PUSH_I64);
          putI64(code, 0);
          patchJump(jmp, here());
          return;
        }
        if (e->s == "||") {
          genExpr(e->a);
          int jnz1 = emitJump(OP_JNZ);
          genExpr(e->b);
          int jnz2 = emitJump(OP_JNZ);
          putByte(code, OP_PUSH_I64);
          putI64(code, 0);
          int jmp = emitJump(OP_JMP);
          uint32_t trueL = here();
          patchJump(jnz1, trueL);
          patchJump(jnz2, trueL);
          putByte(code, OP_PUSH_I64);
          putI64(code, 1);
          patchJump(jmp, here());
          return;
        }
        genExpr(e->a);
        genExpr(e->b);
        uint8_t op = OP_ADD;
        if (e->s == "+")
          op = OP_ADD;
        else if (e->s == "-")
          op = OP_SUB;
        else if (e->s == "*")
          op = OP_MUL;
        else if (e->s == "/")
          op = OP_DIV;
        else if (e->s == "%")
          op = OP_MOD;
        else if (e->s == "==")
          op = OP_EQ;
        else if (e->s == "!=")
          op = OP_NE;
        else if (e->s == "<")
          op = OP_LT;
        else if (e->s == ">")
          op = OP_GT;
        else if (e->s == "<=")
          op = OP_LE;
        else if (e->s == ">=")
          op = OP_GE;
        else
          throw CError{"unsupported operator " + e->s, e->line};
        emit(op);
        return;
      }
      case CExpr::ASSIGN: {
        if (e->a->k == CExpr::IDENT) {
          VarInfo *v = lookup(e->a->s);
          if (!v) throw CError{"undeclared variable: " + e->a->s, e->line};
          if (v->isArray) throw CError{"cannot assign to array", e->line};
          genExpr(e->b);
          emit(OP_DUP);
          emitU16(v->isGlobal ? OP_ST_GLOBAL : OP_ST_LOCAL, (uint16_t)v->slot);
          return;
        }
        // 数组元素赋值
        if (e->a->k == CExpr::INDEX && e->a->a->k == CExpr::IDENT) {
          VarInfo *v = lookup(e->a->a->s);
          if (!v || !v->isArray) throw CError{"index target is not an array", e->line};
          genExpr(e->a->b);
          genExpr(e->b);
          emitU16(v->isGlobal ? OP_ST_ARR_GLOBAL_KEEP : OP_ST_ARR_LOCAL_KEEP,
                  (uint16_t)v->slot);
          return;
        }
        throw CError{"bad assignment target", e->line};
      }
      case CExpr::AUG: {
        VarInfo *v = lookup(e->a->s);
        if (!v) throw CError{"undeclared variable: " + e->a->s, e->line};
        if (v->isArray) throw CError{"cannot assign to array", e->line};
        emitU16(v->isGlobal ? OP_LD_GLOBAL : OP_LD_LOCAL, (uint16_t)v->slot);
        genExpr(e->b);
        uint8_t op = OP_ADD;
        if (e->s == "+")
          op = OP_ADD;
        else if (e->s == "-")
          op = OP_SUB;
        else if (e->s == "*")
          op = OP_MUL;
        else if (e->s == "/")
          op = OP_DIV;
        else if (e->s == "%")
          op = OP_MOD;
        emit(op);
        emit(OP_DUP);
        emitU16(v->isGlobal ? OP_ST_GLOBAL : OP_ST_LOCAL, (uint16_t)v->slot);
        return;
      }
      case CExpr::TERNARY: {
        genExpr(e->a);
        int jz = emitJump(OP_JZ);
        genExpr(e->b);
        int jmp = emitJump(OP_JMP);
        patchJump(jz, here());
        genExpr(e->c);
        patchJump(jmp, here());
        return;
      }
      case CExpr::CALL: {
        auto it = funcId.find(e->s);
        if (it == funcId.end()) {
          genBuiltinCall(e);
          return;
        }
        if (e->args.size() > 200) throw CError{"too many arguments", e->line};
        for (auto &a : e->args) genExpr(a);
        emit(OP_CALL);
        putU16(code, (uint16_t)it->second);
        putByte(code, (uint8_t)e->args.size());
        return;
      }
      case CExpr::INDEX: {
        if (e->a->k != CExpr::IDENT) throw CError{"index base must be an array", e->line};
        VarInfo *v = lookup(e->a->s);
        if (!v) throw CError{"undeclared array: " + e->a->s, e->line};
        if (!v->isArray) throw CError{"not an array: " + e->a->s, e->line};
        genExpr(e->b);
        emitU16(v->isGlobal ? OP_LD_ARR_GLOBAL : OP_LD_ARR_LOCAL, (uint16_t)v->slot);
        return;
      }
      case CExpr::INC: {
        VarInfo *v = lookup(e->a->s);
        if (!v) throw CError{"undeclared variable: " + e->a->s, e->line};
        if (v->isArray) throw CError{"cannot inc array", e->line};
        uint8_t op = (e->s == "++") ? OP_ADD : OP_SUB;
        if (e->prefix) {
          emitU16(v->isGlobal ? OP_LD_GLOBAL : OP_LD_LOCAL, (uint16_t)v->slot);
          putByte(code, OP_PUSH_I64);
          putI64(code, 1);
          emit(op);
          emit(OP_DUP);
          emitU16(v->isGlobal ? OP_ST_GLOBAL : OP_ST_LOCAL, (uint16_t)v->slot);
        } else {
          emitU16(v->isGlobal ? OP_LD_GLOBAL : OP_LD_LOCAL, (uint16_t)v->slot);
          emitU16(v->isGlobal ? OP_LD_GLOBAL : OP_LD_LOCAL, (uint16_t)v->slot);
          putByte(code, OP_PUSH_I64);
          putI64(code, 1);
          emit(op);
          emitU16(v->isGlobal ? OP_ST_GLOBAL : OP_ST_LOCAL, (uint16_t)v->slot);
        }
        return;
      }
    }
  }
};

// ===========================================================================
// 编译器进程入口
// ===========================================================================
static std::string stripExtToExe(const std::string &disp) {
  size_t slash = disp.find_last_of("\\/");
  size_t dot = disp.find_last_of('.');
  if (dot == std::string::npos || (slash != std::string::npos && dot < slash))
    return disp + ".EXE";
  return disp.substr(0, dot) + ".EXE";
}
static std::string baseOfPath(const std::string &p) {
  size_t i = p.find_last_of("\\/");
  return (i == std::string::npos) ? p : p.substr(i + 1);
}

int cc_proc_entry(Proc *p, void *argv) {
  ScriptArg *arg = (ScriptArg *)argv;
  if (!arg) return 1;
  bool ok = false;
  std::string src = vfs_read_all(arg->path.c_str(), &ok);
  if (!ok) {
    term_printf("ERROR: cannot read %s\n", arg->path.c_str());
    term_flush();
    return 1;
  }
  ExeDecl decl = parse_exe_decl(src.substr(0, 512));
  try {
    std::vector<CTok> toks = lexCpp(src);
    pm_charge(p, src.size() + toks.size() * 24 + 1024);
    CppParser parser(std::move(toks));
    CProgram prog = parser.parseProgram();
    CodeGen cg(prog);
    cg.compile();
    pm_charge(p, cg.code.size() * 2 + cg.strings.size() * 32 + 512);

    // 序列化 MiniEXE
    std::string out = "MINIEXE1\n";
    char hdr[96];
    snprintf(hdr, sizeof(hdr), "minver:%.2f\nmem:%dKB\nDATA\n", (double)decl.minver, decl.mem_kb);
    out += hdr;
    auto putU32s = [&](uint32_t v) {
      for (int i = 0; i < 4; i++) out.push_back((char)((v >> (8 * i)) & 0xFF));
    };
    putU32s((uint32_t)cg.strings.size());
    for (auto &s : cg.strings) {
      putU32s((uint32_t)s.size());
      out += s;
    }
    putU32s((uint32_t)cg.globals.empty() ? 0u : 0u);  // 只记录总数（非数组全局计 1 槽）
    // 计算全局槽位总数
    uint32_t gcount = 0;
    for (auto &kv : cg.globals) {
      (void)kv;
    }
    // 直接由代码中使用的槽位数推断不准，改为遍历 prog.globals
    gcount = 0;
    for (auto &g : prog.globals) gcount += (uint32_t)(g.decl.isArray ? g.decl.size : 1);
    // 重新写全局数（上面刚写了个 0，先删掉 4 字节再写）
    out.resize(out.size() - 4);
    putU32s(gcount);
    putU32s((uint32_t)cg.funcsRT.size());
    for (auto &f : cg.funcsRT) {
      putU32s(f.entry);
      putU32s(f.slots);
    }
    putU32s((uint32_t)cg.code.size());
    out.append((const char *)cg.code.data(), cg.code.size());

    pm_charge(p, out.size());
    std::string dst = stripExtToExe(arg->path);
    if (!vfs_write_all(dst.c_str(), out.data(), out.size())) {
      term_setColor(COL_RED);
      term_printf("ERROR: cannot write %s\n", dst.c_str());
      term_setColor(COL_WHITE);
      term_flush();
      return 1;
    }
    term_printf("Compiled %s -> %s (%u bytes)\n", baseOfPath(arg->path).c_str(),
                baseOfPath(dst).c_str(), (unsigned)out.size());
    term_flush();
    return 0;
  } catch (CError &e) {
    term_setColor(COL_RED);
    term_printf("Compile error: %s (line %d)\n", e.msg.c_str(), e.line);
    term_setColor(COL_WHITE);
    term_flush();
    return 1;
  }
}

// ===========================================================================
// 虚拟机
// ===========================================================================
struct VMError {
  std::string msg;
};

struct VVal {
  enum T { I, D, S } t = I;
  long long i = 0;
  double d = 0;
  std::string s;
  static VVal mi(long long v) {
    VVal x;
    x.t = I;
    x.i = v;
    return x;
  }
  static VVal md(double v) {
    VVal x;
    x.t = D;
    x.d = v;
    return x;
  }
  static VVal ms(const std::string &v) {
    VVal x;
    x.t = S;
    x.s = v;
    return x;
  }
};

static bool vmTruthy(const VVal &v) {
  if (v.t == VVal::I) return v.i != 0;
  if (v.t == VVal::D) return v.d != 0.0;
  return !v.s.empty();
}
static double vmNum(const VVal &v, const char *what) {
  if (v.t == VVal::I) return (double)v.i;
  if (v.t == VVal::D) return v.d;
  throw VMError{std::string("expected number for ") + what};
}
static bool vmIsNum(const VVal &v) { return v.t == VVal::I || v.t == VVal::D; }
static bool vmEq(const VVal &a, const VVal &b) {
  if (vmIsNum(a) && vmIsNum(b)) return vmNum(a, "==") == vmNum(b, "==");
  if (a.t == VVal::S && b.t == VVal::S) return a.s == b.s;
  return false;
}

// 通用顺序比较（sort 用）：同类型字符串按字典序，数值按 double，混合类型报错。
static int vmCmp(const VVal &a, const VVal &b, const char *what) {
  if (a.t == VVal::S && b.t == VVal::S)
    return a.s < b.s ? -1 : (a.s == b.s ? 0 : 1);
  if (vmIsNum(a) && vmIsNum(b)) {
    double x = vmNum(a, what), y = vmNum(b, what);
    return x < y ? -1 : (x == y ? 0 : 1);
  }
  throw VMError{std::string(what) + ": mixed types"};
}

// printf 格式化：argv[0] 是格式串，argv[1..] 是参数。out 非空时写入字符串（sprintf），
// 否则输出到终端；返回输出字节数。
// 支持：%% 以及 %[flags -+0# ][width<=3][.prec<=3][length l/h/z/j/t/L]<d i u x X c s f F e E g G>
static void vmPrintfPiece(const std::string &cfmt, int kind, const VVal &v, long long *count,
                          std::string *out) {
  char small[256];
  auto run = [&](char *b, size_t sz) -> int {
    switch (kind) {
      case 0: return snprintf(b, sz, cfmt.c_str(), (long long)v.i);
      case 1: return snprintf(b, sz, cfmt.c_str(), (unsigned long long)v.i);
      case 2: return snprintf(b, sz, cfmt.c_str(), (unsigned long long)v.i);
      case 3: return snprintf(b, sz, cfmt.c_str(), (unsigned long long)v.i);
      case 4: return snprintf(b, sz, cfmt.c_str(), (int)v.i);
      case 5: return snprintf(b, sz, cfmt.c_str(), v.s.c_str());
      default: return snprintf(b, sz, cfmt.c_str(), v.d);
    }
  };
  auto sink = [&](const char *b, int len) {
    for (int k = 0; k < len; k++) {
      if (out)
        out->push_back(b[k]);
      else
        term_putc(b[k]);
      (*count)++;
    }
  };
  int need = run(small, sizeof(small));
  if (need < 0) throw VMError{"printf: bad format specifier"};
  if (need < (int)sizeof(small)) {
    sink(small, need);
    return;
  }
  std::vector<char> big((size_t)need + 1);
  run(big.data(), big.size());
  sink(big.data(), need);
}

static long long vmDoPrintf(const std::vector<VVal> &argv, std::string *out) {
  if (argv.empty() || argv[0].t != VVal::S) throw VMError{"printf: format not a string"};
  const std::string &fmt = argv[0].s;
  size_t ai = 1;
  long long count = 0;
  size_t i = 0;
  auto putChar = [&](char ch) {
    if (out)
      out->push_back(ch);
    else
      term_putc(ch);
  };
  while (i < fmt.size()) {
    char c = fmt[i++];
    if (c != '%') {
      putChar(c);
      count++;
      continue;
    }
    if (i >= fmt.size()) throw VMError{"printf: bad format specifier"};
    if (fmt[i] == '%') {
      putChar('%');
      count++;
      i++;
      continue;
    }
    std::string spec = "%";
    while (i < fmt.size() && strchr("-+0 #", fmt[i]) != nullptr) spec += fmt[i++];
    int wd = 0;
    while (i < fmt.size() && isdigit((unsigned char)fmt[i]) != 0 && wd < 3) {
      spec += fmt[i++];
      wd++;
    }
    if (i < fmt.size() && fmt[i] == '.') {
      spec += fmt[i++];
      int pd = 0;
      while (i < fmt.size() && isdigit((unsigned char)fmt[i]) != 0 && pd < 3) {
        spec += fmt[i++];
        pd++;
      }
      if (pd == 0) spec += '0';
    }
    while (i < fmt.size() && strchr("lhzjtL", fmt[i]) != nullptr) i++;
    if (i >= fmt.size()) throw VMError{"printf: bad format specifier"};
    char conv = fmt[i++];
    if (ai >= argv.size()) throw VMError{"printf: not enough arguments"};
    const VVal &v = argv[ai++];
    VVal nv = v;
    int kind = -1;
    if (conv == 'd' || conv == 'i') {
      if (vmIsNum(v))
        nv = (v.t == VVal::I) ? v : VVal::mi((long long)v.d);
      else
        throw VMError{"expected number for printf"};
      spec += "lld";
      kind = 0;
    } else if (conv == 'u') {
      if (vmIsNum(v))
        nv = (v.t == VVal::I) ? v : VVal::mi((long long)v.d);
      else
        throw VMError{"expected number for printf"};
      spec += "llu";
      kind = 1;
    } else if (conv == 'x') {
      if (vmIsNum(v))
        nv = (v.t == VVal::I) ? v : VVal::mi((long long)v.d);
      else
        throw VMError{"expected number for printf"};
      spec += "llx";
      kind = 2;
    } else if (conv == 'X') {
      if (vmIsNum(v))
        nv = (v.t == VVal::I) ? v : VVal::mi((long long)v.d);
      else
        throw VMError{"expected number for printf"};
      spec += "llX";
      kind = 3;
    } else if (conv == 'c') {
      if (vmIsNum(v))
        nv = (v.t == VVal::I) ? v : VVal::mi((long long)v.d);
      else
        throw VMError{"expected number for printf"};
      spec += "c";
      kind = 4;
    } else if (conv == 's') {
      if (v.t != VVal::S) throw VMError{"printf: %s expects string"};
      spec += "s";
      kind = 5;
    } else if (conv == 'f' || conv == 'F' || conv == 'e' || conv == 'E' || conv == 'g' ||
               conv == 'G') {
      if (vmIsNum(v))
        nv = VVal::md(vmNum(v, "printf"));
      else
        throw VMError{"expected number for printf"};
      spec += conv;
      kind = 6;
    } else {
      throw VMError{"printf: bad format specifier"};
    }
    vmPrintfPiece(spec, kind, nv, &count, out);
  }
  return count;
}

struct VFuncRT {
  uint32_t entry;
  uint32_t slots;
};

// rand()/srand() 的 LCG 状态（与 tools/vm_sim.py 的算法完全一致）
static uint32_t s_vm_rand = 1u;

static uint32_t rdU32(const std::string &d, size_t &pos) {
  if (pos + 4 > d.size()) throw VMError{"truncated EXE"};
  uint32_t v = 0;
  for (int i = 0; i < 4; i++) v |= ((uint32_t)(unsigned char)d[pos + i]) << (8 * i);
  pos += 4;
  return v;
}

int vm_proc_entry(Proc *p, void *argv) {
  ScriptArg *arg = (ScriptArg *)argv;
  if (!arg) return 1;
  bool ok = false;
  std::string data = vfs_read_all(arg->path.c_str(), &ok);
  if (!ok) {
    term_printf("ERROR: cannot read %s\n", arg->path.c_str());
    term_flush();
    return 1;
  }
  pm_charge(p, data.size() + 1024);
  try {
    // 头部文本行
    if (data.compare(0, 8, "MINIEXE1") != 0) throw VMError{"bad EXE magic"};
    size_t pos = 0;
    bool dataFound = false;
    while (pos < data.size()) {
      size_t nl = data.find('\n', pos);
      if (nl == std::string::npos) throw VMError{"bad EXE header"};
      std::string line = data.substr(pos, nl - pos);
      pos = nl + 1;
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (line == "DATA") {
        dataFound = true;
        break;
      }
    }
    if (!dataFound) throw VMError{"EXE header missing DATA"};

    uint32_t nStr = rdU32(data, pos);
    if (nStr > 4096) throw VMError{"too many strings"};
    std::vector<std::string> strings;
    for (uint32_t i = 0; i < nStr; i++) {
      uint32_t len = rdU32(data, pos);
      if (pos + len > data.size()) throw VMError{"truncated string table"};
      strings.push_back(data.substr(pos, len));
      pos += len;
    }
    uint32_t nGlob = rdU32(data, pos);
    if (nGlob > 4000) throw VMError{"too many globals"};
    std::vector<VVal> globals(nGlob, VVal::mi(0));
    uint32_t nFunc = rdU32(data, pos);
    if (nFunc > 512) throw VMError{"too many functions"};
    std::vector<VFuncRT> funcs(nFunc);
    for (uint32_t i = 0; i < nFunc; i++) {
      funcs[i].entry = rdU32(data, pos);
      funcs[i].slots = rdU32(data, pos);
    }
    uint32_t codeLen = rdU32(data, pos);
    if (pos + codeLen > data.size()) throw VMError{"truncated code"};
    std::vector<uint8_t> code(data.begin() + pos, data.begin() + pos + codeLen);

    std::vector<VVal> stack;
    struct Frame {
      std::vector<VVal> locals;
      uint32_t retPC;
    };
    std::vector<Frame> frames;
    uint32_t pc = 0;
    bool halted = false;
    long long exitCode = 0;
    std::vector<std::string> inToks;
    size_t inPos = 0;

    auto pop = [&]() -> VVal {
      if (stack.empty()) throw VMError{"stack underflow"};
      VVal v = stack.back();
      stack.pop_back();
      return v;
    };
    auto nextInputToken = [&]() -> std::string {
      while (inPos >= inToks.size()) {
        // 读一行
        std::string line;
        for (;;) {
          KeyEvent ev;
          if (!kbd_get(&ev, 50)) {
            vTaskDelay(1);
            continue;
          }
          if (ev.code == KC_CHAR) {
            if (line.size() < 200) {
              line += ev.ch;
              term_putc(ev.ch);
              term_flush();
            }
          } else if (ev.code == KC_ENTER) {
            term_putc('\n');
            term_flush();
            break;
          } else if (ev.code == KC_BS) {
            if (!line.empty()) {
              line.pop_back();
              term_putc('\b');
              term_putc(' ');
              term_putc('\b');
              term_flush();
            }
          }
        }
        inToks.clear();
        inPos = 0;
        std::string cur;
        for (char c : line) {
          if (c == ' ' || c == '\t') {
            if (!cur.empty()) {
              inToks.push_back(cur);
              cur.clear();
            }
          } else {
            cur += c;
          }
        }
        if (!cur.empty()) inToks.push_back(cur);
      }
      std::string t = inToks[inPos++];
      if (t.size() > 100) pm_charge(p, t.size());
      return t;
    };

    auto readU16 = [&]()->uint16_t {
      if (pc + 2 > code.size()) throw VMError{"truncated instruction"};
      uint16_t v = code[pc] | ((uint16_t)code[pc + 1] << 8);
      pc += 2;
      return v;
    };
    auto readU32 = [&]()->uint32_t {
      if (pc + 4 > code.size()) throw VMError{"truncated instruction"};
      uint32_t v = 0;
      for (int i = 0; i < 4; i++) v |= ((uint32_t)code[pc + i]) << (8 * i);
      pc += 4;
      return v;
    };
    auto readI64 = [&]()->int64_t {
      if (pc + 8 > code.size()) throw VMError{"truncated instruction"};
      uint64_t u = 0;
      for (int i = 0; i < 8; i++) u |= ((uint64_t)code[pc + i]) << (8 * i);
      pc += 8;
      return (int64_t)u;
    };
    auto push = [&](const VVal &v) {
      if (stack.size() > 512) throw VMError{"stack overflow"};
      stack.push_back(v);
    };

    while (!halted) {
      proc_check_kill(p);
      if (pc >= code.size()) throw VMError{"pc out of range"};
      uint8_t op = code[pc++];
      switch (op) {
        case OP_PUSH_I64: {
          int64_t v = readI64();
          push(VVal::mi((long long)v));
          break;
        }
        case OP_PUSH_DBL: {
          if (pc + 8 > code.size()) throw VMError{"truncated instruction"};
          uint64_t u = 0;
          for (int i = 0; i < 8; i++) u |= ((uint64_t)code[pc + i]) << (8 * i);
          pc += 8;
          double d;
          memcpy(&d, &u, 8);
          push(VVal::md(d));
          break;
        }
        case OP_PUSH_STR: {
          uint32_t si = readU32();
          if (si >= strings.size()) throw VMError{"bad string index"};
          if (strings[si].size() > 24) pm_charge(p, strings[si].size());
          push(VVal::ms(strings[si]));
          break;
        }
        case OP_LD_LOCAL: {
          uint16_t s = readU16();
          if (frames.empty() || s >= frames.back().locals.size()) throw VMError{"bad local slot"};
          push(frames.back().locals[s]);
          break;
        }
        case OP_ST_LOCAL: {
          uint16_t s = readU16();
          if (frames.empty() || s >= frames.back().locals.size()) throw VMError{"bad local slot"};
          frames.back().locals[s] = pop();
          break;
        }
        case OP_LD_GLOBAL: {
          uint16_t s = readU16();
          if (s >= globals.size()) throw VMError{"bad global slot"};
          push(globals[s]);
          break;
        }
        case OP_ST_GLOBAL: {
          uint16_t s = readU16();
          if (s >= globals.size()) throw VMError{"bad global slot"};
          globals[s] = pop();
          break;
        }
        case OP_LD_ARR_LOCAL: {
          uint16_t base = readU16();
          VVal idx = pop();
          if (idx.t != VVal::I) throw VMError{"array index not int"};
          long long k = idx.i;
          if (frames.empty() || k < 0 || base + k >= (long long)frames.back().locals.size())
            throw VMError{"array index out of range"};
          push(frames.back().locals[base + k]);
          break;
        }
        case OP_ST_ARR_LOCAL: {
          uint16_t base = readU16();
          VVal val = pop();
          VVal idx = pop();
          if (idx.t != VVal::I) throw VMError{"array index not int"};
          long long k = idx.i;
          if (frames.empty() || k < 0 || base + k >= (long long)frames.back().locals.size())
            throw VMError{"array index out of range"};
          frames.back().locals[base + k] = val;
          break;
        }
        case OP_ST_ARR_LOCAL_KEEP: {
          uint16_t base = readU16();
          VVal val = pop();
          VVal idx = pop();
          if (idx.t != VVal::I) throw VMError{"array index not int"};
          long long k = idx.i;
          if (frames.empty() || k < 0 || base + k >= (long long)frames.back().locals.size())
            throw VMError{"array index out of range"};
          frames.back().locals[base + k] = val;
          push(val);
          break;
        }
        case OP_LD_ARR_GLOBAL: {
          uint16_t base = readU16();
          VVal idx = pop();
          if (idx.t != VVal::I) throw VMError{"array index not int"};
          long long k = idx.i;
          if (k < 0 || base + k >= (long long)globals.size())
            throw VMError{"array index out of range"};
          push(globals[base + k]);
          break;
        }
        case OP_ST_ARR_GLOBAL: {
          uint16_t base = readU16();
          VVal val = pop();
          VVal idx = pop();
          if (idx.t != VVal::I) throw VMError{"array index not int"};
          long long k = idx.i;
          if (k < 0 || base + k >= (long long)globals.size())
            throw VMError{"array index out of range"};
          globals[base + k] = val;
          break;
        }
        case OP_ST_ARR_GLOBAL_KEEP: {
          uint16_t base = readU16();
          VVal val = pop();
          VVal idx = pop();
          if (idx.t != VVal::I) throw VMError{"array index not int"};
          long long k = idx.i;
          if (k < 0 || base + k >= (long long)globals.size())
            throw VMError{"array index out of range"};
          globals[base + k] = val;
          push(val);
          break;
        }
        case OP_ADD: {
          VVal b = pop(), a = pop();
          if (a.t == VVal::S && b.t == VVal::S) {
            std::string s = a.s + b.s;
            if (s.size() > 24) pm_charge(p, s.size());
            push(VVal::ms(s));
          } else if (a.t == VVal::I && b.t == VVal::I) {
            push(VVal::mi(a.i + b.i));
          } else if (vmIsNum(a) && vmIsNum(b)) {
            push(VVal::md(vmNum(a, "+") + vmNum(b, "+")));
          } else {
            throw VMError{"unsupported '+' operands"};
          }
          break;
        }
        case OP_SUB: {
          VVal b = pop(), a = pop();
          if (a.t == VVal::I && b.t == VVal::I)
            push(VVal::mi(a.i - b.i));
          else
            push(VVal::md(vmNum(a, "-") - vmNum(b, "-")));
          break;
        }
        case OP_MUL: {
          VVal b = pop(), a = pop();
          if (a.t == VVal::I && b.t == VVal::I)
            push(VVal::mi(a.i * b.i));
          else
            push(VVal::md(vmNum(a, "*") * vmNum(b, "*")));
          break;
        }
        case OP_DIV: {
          VVal b = pop(), a = pop();
          double y = vmNum(b, "/");
          if (y == 0.0) throw VMError{"division by zero"};
          if (a.t == VVal::I && b.t == VVal::I && (a.i % b.i) == 0)
            push(VVal::mi(a.i / b.i));
          else
            push(VVal::md(vmNum(a, "/") / y));
          break;
        }
        case OP_MOD: {
          VVal b = pop(), a = pop();
          if (a.t != VVal::I || b.t != VVal::I) throw VMError{"% needs integers"};
          if (b.i == 0) throw VMError{"modulo by zero"};
          push(VVal::mi(a.i % b.i));
          break;
        }
        case OP_NEG: {
          VVal a = pop();
          if (a.t == VVal::I)
            push(VVal::mi(-a.i));
          else if (a.t == VVal::D)
            push(VVal::md(-a.d));
          else
            throw VMError{"bad '-' operand"};
          break;
        }
        case OP_NOT: {
          VVal a = pop();
          push(VVal::mi(vmTruthy(a) ? 0 : 1));
          break;
        }
        case OP_EQ: {
          VVal b = pop(), a = pop();
          push(VVal::mi(vmEq(a, b) ? 1 : 0));
          break;
        }
        case OP_NE: {
          VVal b = pop(), a = pop();
          push(VVal::mi(vmEq(a, b) ? 0 : 1));
          break;
        }
        case OP_LT:
        case OP_GT:
        case OP_LE:
        case OP_GE: {
          VVal b = pop(), a = pop();
          int c;
          if (a.t == VVal::S && b.t == VVal::S) {
            c = a.s < b.s ? -1 : (a.s == b.s ? 0 : 1);
          } else {
            double x = vmNum(a, "compare"), y = vmNum(b, "compare");
            c = x < y ? -1 : (x == y ? 0 : 1);
          }
          bool r = false;
          if (op == OP_LT) r = c < 0;
          else if (op == OP_GT) r = c > 0;
          else if (op == OP_LE) r = c <= 0;
          else r = c >= 0;
          push(VVal::mi(r ? 1 : 0));
          break;
        }
        case OP_JMP: {
          pc = readU32();
          break;
        }
        case OP_JZ: {
          uint32_t t = readU32();
          VVal a = pop();
          if (!vmTruthy(a)) pc = t;
          break;
        }
        case OP_JNZ: {
          uint32_t t = readU32();
          VVal a = pop();
          if (vmTruthy(a)) pc = t;
          break;
        }
        case OP_CALL: {
          uint16_t fid = readU16();
          uint8_t argc = code[pc++];
          if (fid >= funcs.size()) throw VMError{"bad function index"};
          if (frames.size() >= 32) throw VMError{"call depth exceeded"};
          if (funcs[fid].slots > 64) pm_charge(p, (int)funcs[fid].slots * 8);
          Frame fr;
          try {
            fr.locals.assign(funcs[fid].slots, VVal::mi(0));
          } catch (std::bad_alloc &) {
            throw VMError{"out of memory: call frame too large"};
          }
          for (int k = (int)argc - 1; k >= 0; k--) {
            if (stack.empty()) throw VMError{"missing call arguments"};
            if (k < (int)fr.locals.size()) fr.locals[k] = pop();
            else pop();
          }
          fr.retPC = pc;
          frames.push_back(fr);
          pc = funcs[fid].entry;
          break;
        }
        case OP_RET: {
          VVal rv = pop();
          if (frames.empty()) throw VMError{"ret without frame"};
          Frame fr = frames.back();
          frames.pop_back();
          push(rv);
          pc = fr.retPC;
          break;
        }
        case OP_DUP: {
          if (stack.empty()) throw VMError{"dup on empty stack"};
          push(stack.back());
          break;
        }
        case OP_POP: {
          pop();
          break;
        }
        case OP_PRINT: {
          VVal v = pop();
          char buf[64];
          if (v.t == VVal::I) {
            snprintf(buf, sizeof(buf), "%lld", v.i);
            for (const char *q = buf; *q; q++) term_putc(*q);
          } else if (v.t == VVal::D) {
            snprintf(buf, sizeof(buf), "%g", v.d);
            for (const char *q = buf; *q; q++) term_putc(*q);
          } else {
            for (char c : v.s) term_putc(c);
          }
          break;
        }
        case OP_PRINTNL: {
          term_putc('\n');
          term_flush();
          break;
        }
        case OP_READ_INT: {
          std::string t = nextInputToken();
          push(VVal::mi(strtoll(t.c_str(), nullptr, 10)));
          break;
        }
        case OP_READ_STR: {
          std::string t = nextInputToken();
          if (t.size() > 24) pm_charge(p, t.size());
          push(VVal::ms(t));
          break;
        }
        case OP_PRINTF: {
          uint8_t argn = code[pc++];
          if (argn < 1 || argn > 8) throw VMError{"printf: bad arg count"};
          std::vector<VVal> argv(argn);
          for (int k = (int)argn - 1; k >= 0; k--) {
            if (stack.empty()) throw VMError{"missing printf arguments"};
            argv[k] = pop();
          }
          long long cnt = vmDoPrintf(argv, nullptr);
          term_flush();
          push(VVal::mi(cnt));
          break;
        }
        case OP_MATH1: {
          uint8_t fn = code[pc++];
          double x = vmNum(pop(), "math");
          double r = 0;
          switch (fn) {
            case 0: r = sqrt(x); break;
            case 1: r = fabs(x); break;
            case 2: r = floor(x); break;
            case 3: r = ceil(x); break;
            case 4: r = round(x); break;
            case 5: r = trunc(x); break;
            case 6: r = sin(x); break;
            case 7: r = cos(x); break;
            case 8: r = tan(x); break;
            case 9: r = asin(x); break;
            case 10: r = acos(x); break;
            case 11: r = atan(x); break;
            case 12: r = exp(x); break;
            case 13: r = log(x); break;
            case 14: r = log10(x); break;
            case 15: r = sinh(x); break;
            case 16: r = cosh(x); break;
            case 17: r = tanh(x); break;
            case 18: r = log2(x); break;
            case 19: r = cbrt(x); break;
            default: throw VMError{"bad math op"};
          }
          push(VVal::md(r));
          break;
        }
        case OP_MATH2: {
          uint8_t fn = code[pc++];
          double b = vmNum(pop(), "math");
          double a = vmNum(pop(), "math");
          double r = 0;
          if (fn == 0)
            r = pow(a, b);
          else if (fn == 1)
            r = fmod(a, b);
          else if (fn == 2)
            r = atan2(a, b);
          else
            throw VMError{"bad math op"};
          push(VVal::md(r));
          break;
        }
        case OP_GETCHAR: {
          for (;;) {
            proc_check_kill(p);
            KeyEvent ev;
            if (!kbd_get(&ev, 50)) {
              vTaskDelay(1);
              continue;
            }
            if (ev.code == KC_CHAR) {
              term_putc(ev.ch);
              term_flush();
              push(VVal::mi((long long)(unsigned char)ev.ch));
              break;
            }
            if (ev.code == KC_ENTER) {
              term_putc('\n');
              term_flush();
              push(VVal::mi(10));
              break;
            }
            if (ev.code == KC_BS) {
              term_putc('\b');
              term_putc(' ');
              term_putc('\b');
              term_flush();
              push(VVal::mi(8));
              break;
            }
          }
          break;
        }
        case OP_READLINE: {
          std::string line;
          for (;;) {
            proc_check_kill(p);
            KeyEvent ev;
            if (!kbd_get(&ev, 50)) {
              vTaskDelay(1);
              continue;
            }
            if (ev.code == KC_CHAR) {
              if (line.size() < 200) {
                line += ev.ch;
                term_putc(ev.ch);
                term_flush();
              }
            } else if (ev.code == KC_ENTER) {
              term_putc('\n');
              term_flush();
              break;
            } else if (ev.code == KC_BS) {
              if (!line.empty()) {
                line.pop_back();
                term_putc('\b');
                term_putc(' ');
                term_putc('\b');
                term_flush();
              }
            }
          }
          if (line.size() > 24) pm_charge(p, line.size());
          push(VVal::ms(line));
          break;
        }
        case OP_ASORT:
        case OP_AREV: {
          uint8_t kind = code[pc++];
          uint16_t base = readU16();
          VVal nv = pop();
          if (nv.t != VVal::I) throw VMError{"array count not int"};
          long long n = nv.i;
          std::vector<VVal> *arr = nullptr;
          if (kind == 0) {
            if (frames.empty()) throw VMError{"array not found"};
            arr = &frames.back().locals;
          } else {
            arr = &globals;
          }
          if (n < 0 || (long long)base + n > (long long)arr->size())
            throw VMError{std::string(op == OP_ASORT ? "sort" : "reverse") +
                          ": range out of bounds"};
          if (op == OP_ASORT) {
            for (long long i = 1; i < n; i++) {
              VVal cur = (*arr)[base + i];
              long long j = i - 1;
              while (j >= 0 && vmCmp((*arr)[base + j], cur, "sort") > 0) {
                (*arr)[base + j + 1] = (*arr)[base + j];
                j--;
              }
              (*arr)[base + j + 1] = cur;
            }
          } else {
            for (long long i = 0; i < n / 2; i++) {
              VVal t = (*arr)[base + i];
              (*arr)[base + i] = (*arr)[base + n - 1 - i];
              (*arr)[base + n - 1 - i] = t;
            }
          }
          push(VVal::mi(0));
          break;
        }
        case OP_AFIND: {
          uint8_t kind = code[pc++];
          uint16_t base = readU16();
          VVal key = pop();
          VVal nv = pop();
          if (nv.t != VVal::I) throw VMError{"array count not int"};
          long long n = nv.i;
          std::vector<VVal> *arr = nullptr;
          if (kind == 0) {
            if (frames.empty()) throw VMError{"array not found"};
            arr = &frames.back().locals;
          } else {
            arr = &globals;
          }
          if (n < 0 || (long long)base + n > (long long)arr->size())
            throw VMError{"find: range out of bounds"};
          long long found = -1;
          for (long long i = 0; i < n; i++) {
            if (vmEq((*arr)[base + i], key)) {
              found = i;
              break;
            }
          }
          push(VVal::mi(found));
          break;
        }
        case OP_SLEN: {
          VVal a = pop();
          if (a.t != VVal::S) throw VMError{"slen: expected string"};
          push(VVal::mi((long long)a.s.size()));
          break;
        }
        case OP_SCHAR: {
          VVal idx = pop(), s = pop();
          if (s.t != VVal::S) throw VMError{"schar: expected string"};
          if (idx.t != VVal::I) throw VMError{"schar: index must be int"};
          long long k = idx.i;
          if (k < 0 || k >= (long long)s.s.size())
            push(VVal::mi(-1));
          else
            push(VVal::mi((long long)(unsigned char)s.s[(size_t)k]));
          break;
        }
        case OP_SCHR: {
          VVal a = pop();
          if (!vmIsNum(a)) throw VMError{"chr: expected number"};
          long long k = (a.t == VVal::I) ? a.i : (long long)a.d;
          if (k >= 1 && k <= 255)
            push(VVal::ms(std::string(1, (char)k)));
          else
            push(VVal::ms(std::string()));
          break;
        }
        case OP_SSUB: {
          VVal lenv = pop(), starv = pop(), sv = pop();
          if (sv.t != VVal::S) throw VMError{"ssub: expected string"};
          if (lenv.t != VVal::I || starv.t != VVal::I)
            throw VMError{"ssub: start/len must be int"};
          long long st = starv.i, ln = lenv.i;
          long long n = (long long)sv.s.size();
          if (st < 0) st = 0;
          if (ln < 0) ln = 0;
          if (st > n) st = n;
          if (st + ln > n) ln = n - st;
          std::string r = sv.s.substr((size_t)st, (size_t)ln);
          if (r.size() > 24) pm_charge(p, r.size());
          push(VVal::ms(r));
          break;
        }
        case OP_SFIND: {
          VVal sub = pop(), sv = pop();
          if (sv.t != VVal::S) throw VMError{"sfind: expected string"};
          if (sub.t != VVal::S) throw VMError{"sfind: expected string"};
          size_t pos = sv.s.find(sub.s);
          push(VVal::mi(pos == std::string::npos ? -1 : (long long)pos));
          break;
        }
        case OP_SPRINTF: {
          uint8_t argn = code[pc++];
          if (argn < 1 || argn > 8) throw VMError{"sprintf: bad arg count"};
          std::vector<VVal> argv(argn);
          for (int k = (int)argn - 1; k >= 0; k--) {
            if (stack.empty()) throw VMError{"missing sprintf arguments"};
            argv[k] = pop();
          }
          std::string res;
          vmDoPrintf(argv, &res);
          if (res.size() > 24) pm_charge(p, res.size());
          push(VVal::ms(res));
          break;
        }
        case OP_TIME: {
          uint8_t fn = code[pc++];
          if (fn == 0) {
            push(VVal::mi((long long)(esp_timer_get_time() / 1000)));
          } else if (fn == 1) {
            VVal a = pop();
            if (!vmIsNum(a)) throw VMError{"delay: expected number"};
            long long ms = (a.t == VVal::I) ? a.i : (long long)a.d;
            if (ms > 0) vTaskDelay(pdMS_TO_TICKS((uint32_t)ms));
            push(VVal::mi(0));  // 语句表达式会被 POP；保证栈平衡
          } else {
            throw VMError{"bad time fn"};
          }
          break;
        }
        case OP_RAND: {
          uint8_t fn = code[pc++];
          if (fn == 0) {
            s_vm_rand = s_vm_rand * 1103515245u + 12345u;
            push(VVal::mi((long long)((s_vm_rand >> 16) & 0x7FFF)));
          } else if (fn == 1) {
            VVal a = pop();
            if (!vmIsNum(a)) throw VMError{"srand: expected number"};
            s_vm_rand = (uint32_t)(a.t == VVal::I ? a.i : (long long)a.d);
            push(VVal::mi(0));  // 语句表达式会被 POP；保证栈平衡
          } else {
            throw VMError{"bad rand fn"};
          }
          break;
        }
        case OP_ARRRED: {
          uint8_t fn = code[pc++];
          uint8_t kind = code[pc++];
          uint16_t base = readU16();
          VVal key;
          if (fn == 1) key = pop();
          VVal nv = pop();
          if (nv.t != VVal::I) throw VMError{"array count not int"};
          long long n = nv.i;
          std::vector<VVal> *arr = nullptr;
          const char *what = (fn == 0)   ? "arrsum"
                             : (fn == 1) ? "arrcount"
                             : (fn == 2) ? "arrmin"
                                         : "arrmax";
          if (kind == 0) {
            if (frames.empty()) throw VMError{"array not found"};
            arr = &frames.back().locals;
          } else {
            arr = &globals;
          }
          if (n < 0 || (long long)base + n > (long long)arr->size())
            throw VMError{std::string(what) + ": range out of bounds"};
          if (fn == 0) {  // sum
            VVal acc = VVal::mi(0);
            for (long long i = 0; i < n; i++) {
              VVal e = (*arr)[base + i];
              if (acc.t == VVal::I && e.t == VVal::I)
                acc = VVal::mi(acc.i + e.i);
              else
                acc = VVal::md(vmNum(acc, what) + vmNum(e, what));
            }
            push(acc);
          } else if (fn == 1) {  // count
            long long c = 0;
            for (long long i = 0; i < n; i++)
              if (vmEq((*arr)[base + i], key)) c++;
            push(VVal::mi(c));
          } else {  // min / max
            if (n <= 0) throw VMError{std::string(what) + ": empty array"};
            VVal best = (*arr)[base];
            for (long long i = 1; i < n; i++) {
              int c = vmCmp((*arr)[base + i], best, what);
              if (fn == 2 ? (c < 0) : (c > 0)) best = (*arr)[base + i];
            }
            push(best);
          }
          break;
        }
        case OP_HALT: {
          halted = true;
          if (!stack.empty()) {
            VVal v = stack.back();
            if (v.t == VVal::I) exitCode = v.i;
            else if (v.t == VVal::D) exitCode = (long long)v.d;
          }
          break;
        }
        default:
          throw VMError{"bad opcode"};
      }
    }
    term_flush();
    return (int)exitCode;
  } catch (VMError &e) {
    term_setColor(COL_RED);
    term_printf("Runtime error: %s\n", e.msg.c_str());
    term_setColor(COL_WHITE);
    term_flush();
    return 1;
  } catch (std::bad_alloc &) {
    term_setColor(COL_RED);
    term_printf("Runtime error: out of memory\n");
    term_setColor(COL_WHITE);
    term_flush();
    return 1;
  }
}
