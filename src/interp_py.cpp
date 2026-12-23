// MiniPython —— Mini_OS 内置的 MicroPython 风格脚本解释器（C++ 子集实现）
// 支持: 变量/算术/比较/逻辑、if/elif/else、while、for-in(range/list/str)、def/return、
//       break/continue/pass、list、字符串、print/len/range/int/float/str/abs/min/max/input/
//       delay/sleep/read_text/write_text/append_text/file_exists、list.append、str.upper/lower
#include "interp_py.h"
#include <Arduino.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_heap_caps.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include <string>
#include <vector>
#include <deque>
#include <map>
#include <memory>
#include "config.h"
#include "term.h"
#include "kbd.h"
#include "screen.h"
#include "vfs.h"
#include "proc.h"
#include "script.h"
#include "sound.h"

struct PyError {
  std::string msg;
  int line;
};

// ---------------------------------------------------------------------------
// 词法
// ---------------------------------------------------------------------------
struct Tok {
  enum Kind { T_END, T_NL, T_INDENT, T_DEDENT, T_NUM, T_STR, T_IDENT, T_OP } k;
  std::string s;
  double num = 0;
  bool isFloat = false;
  int line = 0;
};

static bool isIdentStart(char c) { return isalpha((unsigned char)c) || c == '_'; }
static bool isIdentChar(char c) { return isalnum((unsigned char)c) || c == '_'; }

// 词元用 deque 存放：vector 扩容时要一块「旧+新」翻倍的连续堆（模块解析时最大块常只有 ~86KB，
// 大模块的 token 扩容会 bad_alloc），deque 分块增长不需要大连续块。
static std::deque<Tok> lexPy(const std::string &src) {
  std::deque<Tok> out;
  std::vector<int> indents;
  indents.push_back(0);
  size_t pos = 0;
  int lineNo = 0;
  while (pos < src.size()) {
    lineNo++;
    size_t eol = src.find('\n', pos);
    if (eol == std::string::npos) eol = src.size();
    std::string line = src.substr(pos, eol - pos);
    pos = (eol < src.size()) ? eol + 1 : src.size();
    if (!line.empty() && line.back() == '\r') line.pop_back();
    int ind = 0;
    size_t k = 0;
    while (k < line.size() && (line[k] == ' ' || line[k] == '\t')) {
      ind += (line[k] == '\t') ? 4 : 1;
      k++;
    }
    if (k >= line.size() || line[k] == '#') continue;  // 空行/注释行
    if (ind > indents.back()) {
      indents.push_back(ind);
      Tok t;
      t.k = Tok::T_INDENT;
      t.line = lineNo;
      out.push_back(t);
    } else if (ind < indents.back()) {
      while (indents.size() > 1 && indents.back() > ind) {
        indents.pop_back();
        Tok t;
        t.k = Tok::T_DEDENT;
        t.line = lineNo;
        out.push_back(t);
      }
      if (indents.back() != ind) throw PyError{"inconsistent indentation", lineNo};
    }
    size_t i = k;
    while (i < line.size()) {
      char c = line[i];
      if (c == ' ' || c == '\t') {
        i++;
        continue;
      }
      if (c == '#') break;
      if (isdigit((unsigned char)c)) {
        size_t st = i;
        bool isFloat = false;
        while (i < line.size() && isdigit((unsigned char)line[i])) i++;
        if (i + 1 < line.size() && line[i] == '.' && isdigit((unsigned char)line[i + 1])) {
          isFloat = true;
          i++;
          while (i < line.size() && isdigit((unsigned char)line[i])) i++;
        }
        Tok t;
        t.k = Tok::T_NUM;
        t.s = line.substr(st, i - st);
        t.num = atof(t.s.c_str());
        t.isFloat = isFloat;
        t.line = lineNo;
        out.push_back(t);
        continue;
      }
      if (c == '"' || c == '\'') {
        char q = c;
        i++;
        std::string val;
        bool closed = false;
        while (i < line.size()) {
          char d = line[i++];
          if (d == q) {
            closed = true;
            break;
          }
          if (d == '\\' && i < line.size()) {
            char e = line[i++];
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
            else if (e == '\'')
              val += '\'';
            else
              val += e;
          } else {
            val += d;
          }
        }
        if (!closed) throw PyError{"unterminated string", lineNo};
        Tok t;
        t.k = Tok::T_STR;
        t.s = val;
        t.line = lineNo;
        out.push_back(t);
        continue;
      }
      if (isIdentStart(c)) {
        size_t st = i;
        while (i < line.size() && isIdentChar(line[i])) i++;
        Tok t;
        t.k = Tok::T_IDENT;
        t.s = line.substr(st, i - st);
        t.line = lineNo;
        out.push_back(t);
        continue;
      }
      // 运算符（3 字符优先：**= //=）
      static const char *ops3[] = {"**=", "//="};
      bool matched = false;
      if (i + 2 < line.size()) {
        std::string three = line.substr(i, 3);
        for (auto o : ops3) {
          if (three == o) {
            Tok t;
            t.k = Tok::T_OP;
            t.s = three;
            t.line = lineNo;
            out.push_back(t);
            i += 3;
            matched = true;
            break;
          }
        }
      }
      if (matched) continue;
      static const char *ops2[] = {"==", "!=", "<=", ">=", "//", "+=", "-=", "*=", "/=", "%=", "**"};
      if (i + 1 < line.size()) {
        std::string two = line.substr(i, 2);
        for (auto o : ops2) {
          if (two == o) {
            Tok t;
            t.k = Tok::T_OP;
            t.s = two;
            t.line = lineNo;
            out.push_back(t);
            i += 2;
            matched = true;
            break;
          }
        }
      }
      if (matched) continue;
      static const char *ops1 = "+-*/%<>=()[],:.";
      if (strchr(ops1, c)) {
        Tok t;
        t.k = Tok::T_OP;
        t.s = std::string(1, c);
        t.line = lineNo;
        out.push_back(t);
        i++;
        continue;
      }
      char msg[64];
      snprintf(msg, sizeof(msg), "unexpected character '%c'", c);
      throw PyError{msg, lineNo};
    }
    Tok nl;
    nl.k = Tok::T_NL;
    nl.line = lineNo;
    out.push_back(nl);
  }
  while (indents.size() > 1) {
    indents.pop_back();
    Tok t;
    t.k = Tok::T_DEDENT;
    t.line = lineNo;
    out.push_back(t);
  }
  Tok e;
  e.k = Tok::T_END;
  e.line = lineNo;
  out.push_back(e);
  return out;
}

// ---------------------------------------------------------------------------
// AST
// ---------------------------------------------------------------------------
struct Expr;
struct Stmt;
using EP = std::shared_ptr<Expr>;
using SP = std::shared_ptr<Stmt>;

struct Expr {
  enum Kind { E_NUM, E_STR, E_IDENT, E_LIST, E_BIN, E_UNARY, E_CALL, E_INDEX, E_METHOD, E_ATTR } kind = E_NUM;
  int line = 0;
  long long ival = 0;
  double dval = 0;
  bool isFloat = false;
  std::string sval;
  EP a, b;
  std::vector<EP> args;
};

struct Stmt {
  enum Kind {
    S_EXPR,
    S_ASSIGN,
    S_AUG,
    S_IF,
    S_WHILE,
    S_FOR,
    S_DEF,
    S_RETURN,
    S_BREAK,
    S_CONTINUE,
    S_PASS,
    S_IMPORT,
    S_FROM
  } kind = S_EXPR;
  int line = 0;
  EP expr, value;
  std::string op;
  std::vector<SP> body, orelse;
  std::vector<std::string> params;
  std::vector<EP> paramDefaults;  // def 参数默认值（与 params 等长，nullptr=无默认）
  std::vector<std::string> impNames, impAs;  // import/from 的模块名或成员名 + as 别名
};

// ---------------------------------------------------------------------------
// 语法分析
// ---------------------------------------------------------------------------
class Parser {
 public:
  explicit Parser(std::deque<Tok> toks) : t_(std::move(toks)) {}
  std::vector<SP> parseProgram() {
    std::vector<SP> out;
    while (cur().k != Tok::T_END) {
      skipNl();
      if (cur().k == Tok::T_END) break;
      if (cur().k == Tok::T_DEDENT) {
        advance();
        continue;
      }
      out.push_back(parseStmt());
      skipNl();
    }
    return out;
  }

 private:
  std::deque<Tok> t_;
  size_t pos_ = 0;
  const Tok &cur() const { return t_[pos_]; }
  void advance() {
    if (pos_ + 1 < t_.size()) pos_++;
  }
  bool isOp(const char *o) const { return cur().k == Tok::T_OP && cur().s == o; }
  bool isKw(const char *o) const { return cur().k == Tok::T_IDENT && cur().s == o; }
  void skipNl() {
    while (cur().k == Tok::T_NL) advance();
  }
  void expectOp(const char *o) {
    if (!isOp(o)) throw PyError{std::string("expected '") + o + "'", cur().line};
    advance();
  }
  void expectKw(const char *o) {
    if (!isKw(o)) throw PyError{std::string("expected '") + o + "'", cur().line};
    advance();
  }
  void expectIdent(std::string &name) {
    if (cur().k != Tok::T_IDENT) throw PyError{"expected name", cur().line};
    name = cur().s;
    advance();
  }
  std::string parseDottedName() {
    std::string nm;
    expectIdent(nm);
    while (isOp(".")) {
      advance();
      std::string part;
      expectIdent(part);
      nm += ".";
      nm += part;
    }
    return nm;
  }

  std::vector<SP> parseSuite() {
    std::vector<SP> body;
    if (cur().k == Tok::T_NL) {
      advance();
      if (cur().k != Tok::T_INDENT) throw PyError{"expected indented block", cur().line};
      advance();
      for (;;) {
        skipNl();
        if (cur().k == Tok::T_DEDENT) {
          advance();
          break;
        }
        if (cur().k == Tok::T_END) throw PyError{"unexpected end of file in block", cur().line};
        body.push_back(parseStmt());
        skipNl();
      }
    } else {
      body.push_back(parseStmt());
    }
    return body;
  }

  SP parseIf() {
    auto st = std::make_shared<Stmt>();
    st->kind = Stmt::S_IF;
    st->line = cur().line;
    advance();  // if / elif
    st->expr = parseExpr();
    expectOp(":");
    st->body = parseSuite();
    skipNl();
    if (isKw("elif")) {
      st->orelse.push_back(parseIf());
    } else if (isKw("else")) {
      advance();
      expectOp(":");
      st->orelse = parseSuite();
    }
    return st;
  }

  SP parseStmt() {
    if (cur().k == Tok::T_IDENT) {
      const std::string kw = cur().s;
      if (kw == "if" || kw == "elif") return parseIf();
      if (kw == "while") {
        auto st = std::make_shared<Stmt>();
        st->kind = Stmt::S_WHILE;
        st->line = cur().line;
        advance();
        st->expr = parseExpr();
        expectOp(":");
        st->body = parseSuite();
        return st;
      }
      if (kw == "for") {
        auto st = std::make_shared<Stmt>();
        st->kind = Stmt::S_FOR;
        st->line = cur().line;
        advance();
        std::string var;
        expectIdent(var);
        expectKw("in");
        st->op = var;
        st->expr = parseExpr();
        expectOp(":");
        st->body = parseSuite();
        return st;
      }
      if (kw == "def") {
        auto st = std::make_shared<Stmt>();
        st->kind = Stmt::S_DEF;
        st->line = cur().line;
        advance();
        std::string name;
        expectIdent(name);
        st->op = name;
        expectOp("(");
        if (!isOp(")")) {
          for (;;) {
            std::string p;
            expectIdent(p);
            st->params.push_back(p);
            if (isOp("=")) {
              advance();
              st->paramDefaults.push_back(parseExpr());
            } else {
              st->paramDefaults.push_back(nullptr);
            }
            if (isOp(",")) {
              advance();
              continue;
            }
            break;
          }
        }
        expectOp(")");
        expectOp(":");
        st->body = parseSuite();
        return st;
      }
      if (kw == "return") {
        auto st = std::make_shared<Stmt>();
        st->kind = Stmt::S_RETURN;
        st->line = cur().line;
        advance();
        if (cur().k != Tok::T_NL && cur().k != Tok::T_END && cur().k != Tok::T_DEDENT)
          st->expr = parseExpr();
        return st;
      }
      if (kw == "break") {
        auto st = std::make_shared<Stmt>();
        st->kind = Stmt::S_BREAK;
        st->line = cur().line;
        advance();
        return st;
      }
      if (kw == "continue") {
        auto st = std::make_shared<Stmt>();
        st->kind = Stmt::S_CONTINUE;
        st->line = cur().line;
        advance();
        return st;
      }
      if (kw == "pass") {
        auto st = std::make_shared<Stmt>();
        st->kind = Stmt::S_PASS;
        st->line = cur().line;
        advance();
        return st;
      }
      if (kw == "import") {
        auto st = std::make_shared<Stmt>();
        st->kind = Stmt::S_IMPORT;
        st->line = cur().line;
        advance();
        for (;;) {
          std::string mod = parseDottedName();
          std::string alias;
          if (isKw("as")) {
            advance();
            expectIdent(alias);
          }
          st->impNames.push_back(mod);
          st->impAs.push_back(alias);
          if (isOp(",")) {
            advance();
            continue;
          }
          break;
        }
        return st;
      }
      if (kw == "from") {
        auto st = std::make_shared<Stmt>();
        st->kind = Stmt::S_FROM;
        st->line = cur().line;
        advance();
        st->op = parseDottedName();
        expectKw("import");
        if (isOp("*")) {
          advance();
          st->impNames.push_back("*");
          st->impAs.push_back("");
        } else {
          bool paren = false;
          if (isOp("(")) {
            paren = true;
            advance();
          }
          for (;;) {
            std::string nm;
            expectIdent(nm);
            std::string alias;
            if (isKw("as")) {
              advance();
              expectIdent(alias);
            }
            st->impNames.push_back(nm);
            st->impAs.push_back(alias);
            if (isOp(",")) {
              advance();
              if (paren && isOp(")")) break;
              continue;
            }
            break;
          }
          if (paren) expectOp(")");
        }
        return st;
      }
    }
    // 简单语句：表达式 / 赋值 / 增强赋值
    int ln = cur().line;
    EP e = parseExpr();
    if (isOp("=")) {
      advance();
      EP v = parseExpr();
      if (e->kind != Expr::E_IDENT && e->kind != Expr::E_INDEX)
        throw PyError{"cannot assign to this expression", ln};
      auto st = std::make_shared<Stmt>();
      st->kind = Stmt::S_ASSIGN;
      st->line = ln;
      st->expr = e;
      st->value = v;
      return st;
    }
    static const char *augs[] = {"+=", "-=", "*=", "/=", "%=", "//=", "**="};
    for (auto au : augs) {
      if (isOp(au)) {
        advance();
        EP v = parseExpr();
        if (e->kind != Expr::E_IDENT && e->kind != Expr::E_INDEX)
          throw PyError{"cannot assign to this expression", ln};
        auto st = std::make_shared<Stmt>();
        st->kind = Stmt::S_AUG;
        st->line = ln;
        st->expr = e;
        st->value = v;
        std::string aop(au);
        st->op = aop.substr(0, aop.size() - 1);  // 去掉结尾 '='：**= → **，//= → //
        return st;
      }
    }
    auto st = std::make_shared<Stmt>();
    st->kind = Stmt::S_EXPR;
    st->line = ln;
    st->expr = e;
    return st;
  }

  EP parseExpr() { return parseOr(); }
  EP parseOr() {
    EP l = parseAnd();
    while (isKw("or")) {
      int ln = cur().line;
      advance();
      EP r = parseAnd();
      auto e = std::make_shared<Expr>();
      e->kind = Expr::E_BIN;
      e->line = ln;
      e->sval = "or";
      e->a = l;
      e->b = r;
      l = e;
    }
    return l;
  }
  EP parseAnd() {
    EP l = parseNot();
    while (isKw("and")) {
      int ln = cur().line;
      advance();
      EP r = parseNot();
      auto e = std::make_shared<Expr>();
      e->kind = Expr::E_BIN;
      e->line = ln;
      e->sval = "and";
      e->a = l;
      e->b = r;
      l = e;
    }
    return l;
  }
  EP parseNot() {
    if (isKw("not")) {
      int ln = cur().line;
      advance();
      EP x = parseNot();
      auto e = std::make_shared<Expr>();
      e->kind = Expr::E_UNARY;
      e->line = ln;
      e->sval = "not";
      e->a = x;
      return e;
    }
    return parseCmp();
  }
  EP parseCmp() {
    EP l = parseAdd();
    // 收集比较链（a < b < c），支持 Python 链式比较语义：(a<b) and (b<c)
    struct CmpStep {
      std::string op;
      EP rhs;
      int line;
    };
    std::vector<CmpStep> steps;
    for (;;) {
      std::string op;
      int ln = cur().line;
      if (isOp("==") || isOp("!=") || isOp("<") || isOp(">") || isOp("<=") || isOp(">=")) {
        op = cur().s;
        advance();
      } else if (isKw("in")) {
        op = "in";
        advance();
      } else {
        break;
      }
      EP r = parseAdd();
      steps.push_back(CmpStep{op, r, ln});
    }
    if (steps.empty()) return l;
    auto mkCmp = [](const std::string &op, EP a, EP b, int ln) -> EP {
      auto e = std::make_shared<Expr>();
      e->kind = Expr::E_BIN;
      e->line = ln;
      e->sval = op;
      e->a = a;
      e->b = b;
      return e;
    };
    EP res = mkCmp(steps[0].op, l, steps[0].rhs, steps[0].line);
    EP prev = steps[0].rhs;  // 中间项会被重复求值（无副作用表达式结果一致）
    for (size_t i = 1; i < steps.size(); i++) {
      EP cmp = mkCmp(steps[i].op, prev, steps[i].rhs, steps[i].line);
      auto e = std::make_shared<Expr>();
      e->kind = Expr::E_BIN;
      e->line = steps[i].line;
      e->sval = "and";
      e->a = res;
      e->b = cmp;
      res = e;
      prev = steps[i].rhs;
    }
    return res;
  }
  EP parseAdd() {
    EP l = parseMul();
    while (isOp("+") || isOp("-")) {
      std::string op = cur().s;
      int ln = cur().line;
      advance();
      EP r = parseMul();
      auto e = std::make_shared<Expr>();
      e->kind = Expr::E_BIN;
      e->line = ln;
      e->sval = op;
      e->a = l;
      e->b = r;
      l = e;
    }
    return l;
  }
  EP parseMul() {
    EP l = parseUnary();
    while (isOp("*") || isOp("/") || isOp("//") || isOp("%")) {
      std::string op = cur().s;
      int ln = cur().line;
      advance();
      EP r = parseUnary();
      auto e = std::make_shared<Expr>();
      e->kind = Expr::E_BIN;
      e->line = ln;
      e->sval = op;
      e->a = l;
      e->b = r;
      l = e;
    }
    return l;
  }
  EP parseUnary() {
    if (isOp("-") || isOp("+")) {
      std::string op = cur().s;
      int ln = cur().line;
      advance();
      EP x = parseUnary();
      auto e = std::make_shared<Expr>();
      e->kind = Expr::E_UNARY;
      e->line = ln;
      e->sval = op;
      e->a = x;
      return e;
    }
    return parsePow();
  }
  // 幂运算：比一元负号结合更紧、右结合（-2**2 == -4，2**3**2 == 512，2**-1 == 0.5）
  EP parsePow() {
    EP l = parsePostfix();
    if (isOp("**")) {
      int ln = cur().line;
      advance();
      EP r = parseUnary();
      auto e = std::make_shared<Expr>();
      e->kind = Expr::E_BIN;
      e->line = ln;
      e->sval = "**";
      e->a = l;
      e->b = r;
      return e;
    }
    return l;
  }
  std::vector<EP> parseArgs() {
    std::vector<EP> args;
    expectOp("(");
    if (!isOp(")")) {
      for (;;) {
        args.push_back(parseExpr());
        if (isOp(",")) {
          advance();
          if (isOp(")")) break;
          continue;
        }
        break;
      }
    }
    expectOp(")");
    return args;
  }
  EP parsePostfix() {
    EP e = parseAtom();
    for (;;) {
      if (isOp("(")) {
        int ln = cur().line;
        auto args = parseArgs();
        auto c = std::make_shared<Expr>();
        c->kind = Expr::E_CALL;
        c->line = ln;
        c->a = e;
        c->args = args;
        e = c;
      } else if (isOp("[")) {
        int ln = cur().line;
        advance();
        EP idx = parseExpr();
        expectOp("]");
        auto c = std::make_shared<Expr>();
        c->kind = Expr::E_INDEX;
        c->line = ln;
        c->a = e;
        c->b = idx;
        e = c;
      } else if (isOp(".")) {
        int ln = cur().line;
        advance();
        std::string m;
        expectIdent(m);
        if (isOp("(")) {
          auto args = parseArgs();
          auto c = std::make_shared<Expr>();
          c->kind = Expr::E_METHOD;
          c->line = ln;
          c->a = e;
          c->sval = m;
          c->args = args;
          e = c;
        } else {
          auto c = std::make_shared<Expr>();
          c->kind = Expr::E_ATTR;
          c->line = ln;
          c->a = e;
          c->sval = m;
          e = c;
        }
      } else {
        break;
      }
    }
    return e;
  }
  EP parseAtom() {
    const Tok &t = cur();
    if (t.k == Tok::T_NUM) {
      auto e = std::make_shared<Expr>();
      e->kind = Expr::E_NUM;
      e->line = t.line;
      e->isFloat = t.isFloat;
      e->dval = t.num;
      e->ival = (long long)t.num;
      advance();
      return e;
    }
    if (t.k == Tok::T_STR) {
      auto e = std::make_shared<Expr>();
      e->kind = Expr::E_STR;
      e->line = t.line;
      e->sval = t.s;
      advance();
      return e;
    }
    if (t.k == Tok::T_IDENT) {
      auto e = std::make_shared<Expr>();
      e->kind = Expr::E_IDENT;
      e->line = t.line;
      e->sval = t.s;
      advance();
      return e;
    }
    if (isOp("(")) {
      advance();
      EP e = parseExpr();
      expectOp(")");
      return e;
    }
    if (isOp("[")) {
      int ln = t.line;
      advance();
      auto e = std::make_shared<Expr>();
      e->kind = Expr::E_LIST;
      e->line = ln;
      if (!isOp("]")) {
        for (;;) {
          e->args.push_back(parseExpr());
          if (isOp(",")) {
            advance();
            if (isOp("]")) break;
            continue;
          }
          break;
        }
      }
      expectOp("]");
      return e;
    }
    throw PyError{"syntax error: unexpected token '" + t.s + "'", t.line};
  }
};

// ---------------------------------------------------------------------------
// 值与求值
// ---------------------------------------------------------------------------
struct Value {
  enum Type : uint8_t { V_NONE, V_INT, V_DOUBLE, V_STR, V_LIST, V_RANGE, V_ITER, V_MODULE } t = V_NONE;
  uint8_t sub = 0;  // V_ITER 的迭代模式（0 列表 / 1 字符串 / 2 range），占用原填充字节
  // 数值与范围共用一块存储（Value 从 96B 缩到 80B：解释器/编译器大量小 list
  // 的每个元素就是一个 Value，省 16B/元素对 176KB 堆很关键）
  union {
    long long i;
    double d;
    struct {
      long long r1, r2, r3;
    } rg;
  };
  std::string s;
  std::shared_ptr<std::vector<Value>> list;
  Value() {
    t = V_NONE;
    rg.r1 = 0;
    rg.r2 = 0;
    rg.r3 = 1;
  }
  static Value none() { return Value(); }
  static Value mkint(long long v) {
    Value x;
    x.t = V_INT;
    x.i = v;
    return x;
  }
  static Value mkdouble(double v) {
    Value x;
    x.t = V_DOUBLE;
    x.d = v;
    return x;
  }
  static Value mkstr(const std::string &v) {
    Value x;
    x.t = V_STR;
    x.s = v;
    return x;
  }
  static Value mklist() {
    Value x;
    x.t = V_LIST;
    x.list = std::make_shared<std::vector<Value>>();
    return x;
  }
  static Value mkmod(const std::string &name) {
    Value x;
    x.t = V_MODULE;
    x.s = name;
    return x;
  }
};

struct Scope {
  Scope *parent;
  std::map<std::string, Value> vars;
  explicit Scope(Scope *p = nullptr) : parent(p) {}
  Value *find(const std::string &n) {
    auto it = vars.find(n);
    if (it != vars.end()) return &it->second;
    if (parent) return parent->find(n);
    return nullptr;
  }
  void set(const std::string &n, const Value &v) {
    Value *p = find(n);
    if (p)
      *p = v;
    else
      vars[n] = v;
  }
  void setLocal(const std::string &n, const Value &v) { vars[n] = v; }
};

struct PyFunc {
  std::vector<std::string> params;
  std::vector<SP> body;
  std::vector<EP> defaults;  // 默认参数表达式（与 params 对齐，空=无默认）
  Scope *globals = nullptr;  // 函数定义所在模块的全局作用域
  std::map<std::string, PyFunc> *funcMap = nullptr;  // 函数定义所在模块的函数表
};

struct PyModule {
  std::string name;
  std::string path;
  std::shared_ptr<Scope> globals;
  std::map<std::string, PyFunc> funcs;
};

struct Flow {
  int kind = 0;  // 0 normal, 1 break, 2 continue, 3 return
  Value val;
  static Flow normal() { return Flow(); }
  static Flow ret(const Value &v) {
    Flow f;
    f.kind = 3;
    f.val = v;
    return f;
  }
};

// 图形模式（gfx_* 内建）：gfx_tex 设置的 RGB565 纹理，gfx_sphere 按经纬度采样
static std::string s_gfx_tex;
static int s_gfx_tex_w = 0, s_gfx_tex_h = 0;
static uint32_t s_gfx_tex_ver = 0;
// gfx_sphere 逐像素缓存：球面坐标/光照只依赖 (cx,cy,r,纹理)，每帧只做经度平移查表
static std::vector<uint16_t> s_sph_idx;    // 胞元内 ty*tw + tx0；0xFFFF=球外
static std::vector<uint8_t> s_sph_shade;   // 0..255 亮度
static int s_sph_cx = -1, s_sph_cy = -1, s_sph_r = -1, s_sph_tw = -1, s_sph_th = -1;
static uint32_t s_sph_ver = 0;

// gfx_maze_map / gfx_maze：3D 迷宫（类 Windows 3D Maze 屏保）——网格 + 相机，射线投射渲染到帧缓冲
static std::string s_maze_map;   // 每格 1 字节：'1'/'#' = 墙，其余 = 通路
static int s_maze_mw = 0, s_maze_mh = 0;
static bool s_maze_tex_init = false;
static uint16_t s_maze_deftex[32 * 32];  // 内置砖墙纹理（无 gfx_tex 时用）
static uint16_t s_maze_mip1[16 * 16];    // 2×2 平均（中距）
static uint16_t s_maze_mip2[8 * 8];      // 4×4 平均（远距）——mip 化，远处不再逐像素闪
// Doom 风格 2.5D：最后一帧 gfx_maze 的逐列深度（精灵遮挡用）+ 相机快照
static float s_zcol[PANEL_W];
static float s_cam_cx = 0.0f, s_cam_cy = 0.0f, s_cam_ang = 0.0f, s_cam_horizon = 67.5f;
static int s_cam_w = 0, s_cam_h = 0;
static bool s_cam_valid = false;
// 精灵纹理（公告板）：最多 8 个，w,h ≤ 64，RGB565 小端；像素 0x0000 = 透明
#define GFX_MAX_SPR 8
#define SPR_MIN_TY 0.45f  // 精灵最小绘制距离（避免贴脸时纹理被放大成整屏色带）
static std::vector<uint16_t> s_spr_tex[GFX_MAX_SPR];
static int s_spr_w[GFX_MAX_SPR];
static int s_spr_h[GFX_MAX_SPR];
// 精灵着色缓冲（惰性堆分配，按纹理尺寸 tw*th）：不放静态 .bss，开机堆更宽裕
static std::vector<uint16_t> s_spr_shade;

static inline uint16_t mazePk(int r, int g, int b) {
  if (r < 0) r = 0;
  if (r > 255) r = 255;
  if (g < 0) g = 0;
  if (g > 255) g = 255;
  if (b < 0) b = 0;
  if (b > 255) b = 255;
  return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

static void mazeMakeDefTex() {
  // 低对比、无逐像素噪声的砖墙：砖 16×16、错缝 8、砖缝 2px（高对比+逐像素噪声会随相机移动闪色）
  for (int y = 0; y < 32; y++) {
    for (int x = 0; x < 32; x++) {
      int row = y >> 4;                 // 砖行 0/1
      int off = (row & 1) ? 8 : 0;      // 错缝
      int bx = (x + off) & 15;
      int by = y & 15;
      int r, g, b;
      if (by < 2 || bx < 2) {
        r = 94;
        g = 84;
        b = 72;
      } else {
        int bid = (((x + off) >> 4) * 3 + row) & 7;  // 每块砖固定色差（砖内恒定 → 不闪）
        int v = (bid * 5) & 15;
        r = 122 + v;
        g = 100 + v;
        b = 80 + v;
        int d = 14 - by;
        if (d > 0) {  // 砖面上亮下暗的平滑渐变
          r += d / 3;
          g += d / 3;
          b += d / 4;
        }
      }
      s_maze_deftex[y * 32 + x] = mazePk(r, g, b);
    }
  }
  for (int y = 0; y < 16; y++) {
    for (int x = 0; x < 16; x++) {
      int r = 0, g = 0, b = 0;
      for (int dy = 0; dy < 2; dy++) {
        for (int dx = 0; dx < 2; dx++) {
          uint16_t c = s_maze_deftex[(y * 2 + dy) * 32 + x * 2 + dx];
          r += ((c >> 11) & 31) * 255 / 31;
          g += ((c >> 5) & 63) * 255 / 63;
          b += (c & 31) * 255 / 31;
        }
      }
      s_maze_mip1[y * 16 + x] = mazePk(r / 4, g / 4, b / 4);
    }
  }
  for (int y = 0; y < 8; y++) {
    for (int x = 0; x < 8; x++) {
      int r = 0, g = 0, b = 0;
      for (int dy = 0; dy < 2; dy++) {
        for (int dx = 0; dx < 2; dx++) {
          uint16_t c = s_maze_mip1[(y * 2 + dy) * 16 + x * 2 + dx];
          r += ((c >> 11) & 31) * 255 / 31;
          g += ((c >> 5) & 63) * 255 / 63;
          b += (c & 31) * 255 / 31;
        }
      }
      s_maze_mip2[y * 8 + x] = mazePk(r / 4, g / 4, b / 4);
    }
  }
}

// 射线投射渲染；返回写入的墙像素数（<0 = 失败）
static long long mazeRender(float cx, float cy, float ang, float pitch) {
  const int W = g_screen.width(), H = g_screen.height();
  if (s_maze_mw <= 0 || s_maze_mh <= 0 || s_maze_map.empty()) return -1;
  const char *map = s_maze_map.data();
  const int mw = s_maze_mw, mh = s_maze_mh;
  int tw, th;
  const uint16_t *tex;
  bool builtinTex = false;
  if (s_gfx_tex_w > 0 && s_gfx_tex_h > 0 && s_gfx_tex.size() >= (size_t)4) {
    tw = s_gfx_tex_w;
    th = s_gfx_tex_h;
    tex = (const uint16_t *)s_gfx_tex.data();
  } else {
    if (!s_maze_tex_init) {
      mazeMakeDefTex();
      s_maze_tex_init = true;
    }
    tw = 32;
    th = 32;
    tex = s_maze_deftex;
    builtinTex = true;
  }
  uint16_t *fb = g_screen.fb();
  // 天花板/地板竖直渐变背景（horizon 随 pitch 偏移）
  float horizon = (float)H * 0.5f + pitch;
  if (horizon < 1.0f) horizon = 1.0f;
  if (horizon > (float)H - 2.0f) horizon = (float)H - 2.0f;
  float ceilSpan = horizon > 0.5f ? horizon : 0.5f;
  float floorSpan = (float)H - horizon > 0.5f ? (float)H - horizon : 0.5f;
  for (int y = 0; y < H; y++) {
    int r, g, b;
    if ((float)y < horizon) {
      float t = (horizon - (float)y) / ceilSpan;
      r = 10 + (int)(t * 16.0f);
      g = 14 + (int)(t * 20.0f);
      b = 28 + (int)(t * 28.0f);
    } else {
      float t = ((float)y - horizon) / floorSpan;
      r = 46 - (int)(t * 28.0f);
      g = 38 - (int)(t * 24.0f);
      b = 30 - (int)(t * 20.0f);
    }
    if (r < 0) r = 0;
    if (g < 0) g = 0;
    if (b < 0) b = 0;
    uint16_t c = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
    uint16_t *row = fb + (size_t)y * (size_t)W;
    for (int x = 0; x < W; x++) row[x] = c;
  }
  const float dirX = cosf(ang), dirY = sinf(ang);
  const float planeX = -dirY * 0.66f, planeY = dirX * 0.66f;
  // 相机快照 + z 缓冲初始化（精灵用）
  s_cam_cx = cx;
  s_cam_cy = cy;
  s_cam_ang = ang;
  s_cam_horizon = horizon;
  s_cam_w = W;
  s_cam_h = H;
  s_cam_valid = true;
  for (int x = 0; x < W && x < PANEL_W; x++) s_zcol[x] = 1e9f;
  long long wallpx = 0;
  for (int x = 0; x < W; x++) {
    float camX = 2.0f * (float)x / (float)W - 1.0f;
    float rdx = dirX + planeX * camX;
    float rdy = dirY + planeY * camX;
    int mapX = (int)floorf(cx), mapY = (int)floorf(cy);
    float ddx = (rdx > -1e-6f && rdx < 1e-6f) ? 1e30f : fabsf(1.0f / rdx);
    float ddy = (rdy > -1e-6f && rdy < 1e-6f) ? 1e30f : fabsf(1.0f / rdy);
    int stepX = rdx < 0.0f ? -1 : 1;
    int stepY = rdy < 0.0f ? -1 : 1;
    float sdx = (rdx < 0.0f) ? (cx - (float)mapX) * ddx : ((float)(mapX + 1) - cx) * ddx;
    float sdy = (rdy < 0.0f) ? (cy - (float)mapY) * ddy : ((float)(mapY + 1) - cy) * ddy;
    int side = 0;
    bool hit = false;
    for (int it = 0; it < 96; it++) {
      if (sdx < sdy) {
        sdx += ddx;
        mapX += stepX;
        side = 0;
      } else {
        sdy += ddy;
        mapY += stepY;
        side = 1;
      }
      if (mapX < 0 || mapY < 0 || mapX >= mw || mapY >= mh) {
        hit = true;
        break;
      }
      char c = map[(size_t)mapY * (size_t)mw + (size_t)mapX];
      if (c != '0' && c != ' ' && c != '.') {
        hit = true;
        break;
      }
    }
    if (!hit) continue;
    float perp = (side == 0) ? (sdx - ddx) : (sdy - ddy);
    if (perp < 0.02f) perp = 0.02f;
    if (x < PANEL_W) s_zcol[x] = perp;  // 精灵遮挡深度
    float lineH = (float)H / perp;
    if (lineH > (float)H * 6.0f) lineH = (float)H * 6.0f;
    float ytop = horizon - lineH * 0.5f;
    int y0 = (int)ytop;
    int y1 = (int)(horizon + lineH * 0.5f);
    // 柔和光照：远处不再压到全黑，侧向墙只暗 12%（高对比 / 硬边 = 移动时闪色）
    float sh = 1.25f - perp * 0.26f;
    if (sh > 1.0f) sh = 1.0f;
    if (sh < 0.40f) sh = 0.40f;
    if (side == 1) sh *= 0.88f;
    int s8 = (int)(sh * 256.0f);
    float wallX = (side == 0) ? (cy + perp * rdy) : (cx + perp * rdx);
    wallX -= floorf(wallX);
    // 纹理 mip 混合：近处 32×32，中距 16×16，远处 8×8，级间线性混合（避免亮度跳变）
    const uint16_t *tA, *tB;
    int wA, hA, wB, hB, wb;
    if (builtinTex) {
      float lod = (perp - 1.0f) * 1.25f;
      if (lod < 0.0f) lod = 0.0f;
      if (lod > 2.0f) lod = 2.0f;
      int li = (int)lod;
      if (li > 1) li = 1;
      wb = (int)((lod - (float)li) * 256.0f);
      if (li == 0) {
        tA = s_maze_deftex;
        wA = hA = 32;
        tB = s_maze_mip1;
        wB = hB = 16;
      } else {
        tA = s_maze_mip1;
        wA = hA = 16;
        tB = s_maze_mip2;
        wB = hB = 8;
      }
    } else {
      tA = tB = tex;
      wA = wB = tw;
      hA = hB = th;
      wb = 0;
    }
    int txA = (int)(wallX * (float)wA);
    if (txA < 0) txA = 0;
    if (txA >= wA) txA = wA - 1;
    if (side == 0 && rdx > 0.0f) txA = wA - 1 - txA;
    if (side == 1 && rdy < 0.0f) txA = wA - 1 - txA;
    int txB = txA;
    if (wb != 0) {
      txB = (int)(wallX * (float)wB);
      if (txB < 0) txB = 0;
      if (txB >= wB) txB = wB - 1;
      if (side == 0 && rdx > 0.0f) txB = wB - 1 - txB;
      if (side == 1 && rdy < 0.0f) txB = wB - 1 - txB;
      // 混合带收窄：只有级间中间带做双采样，靠近某一级就直接用该级（省 ~40% 采样）
      if (wb < 40) {
        wb = 0;
      } else if (wb > 216) {
        tA = tB;
        wA = wB;
        hA = hB;
        txA = txB;
        wb = 0;
      }
    }
    int ys = y0 < 0 ? 0 : y0;
    int ye = y1 > H - 1 ? H - 1 : y1;
    if (ys > ye) continue;
    float inv = 1.0f / lineH;
    float vn = ((float)ys - ytop) * inv;  // 归一化贴图纵坐标 0..1
    if (wb == 0) {
      for (int y = ys; y <= ye; y++) {
        int tyA = (int)(vn * (float)hA);
        if (tyA < 0) tyA = 0;
        if (tyA >= hA) tyA = hA - 1;
        uint16_t c = tA[tyA * wA + txA];
        vn += inv;
        int r5 = (((c >> 11) & 31) * s8) >> 8;
        if (r5 > 31) r5 = 31;
        int g6 = (((c >> 5) & 63) * s8) >> 8;
        if (g6 > 63) g6 = 63;
        int b5 = ((c & 31) * s8) >> 8;
        if (b5 > 31) b5 = 31;
        fb[(size_t)y * (size_t)W + (size_t)x] = (uint16_t)((r5 << 11) | (g6 << 5) | b5);
        wallpx++;
      }
    } else {
      int ia = 256 - wb;
      for (int y = ys; y <= ye; y++) {
        int tyA = (int)(vn * (float)hA);
        if (tyA < 0) tyA = 0;
        if (tyA >= hA) tyA = hA - 1;
        int tyB = (int)(vn * (float)hB);
        if (tyB < 0) tyB = 0;
        if (tyB >= hB) tyB = hB - 1;
        uint16_t c = tA[tyA * wA + txA];
        uint16_t cB = tB[tyB * wB + txB];
        vn += inv;
        int r5 = (((c >> 11) & 31) * ia + ((cB >> 11) & 31) * wb) >> 8;
        int g6 = (((c >> 5) & 63) * ia + ((cB >> 5) & 63) * wb) >> 8;
        int b5 = ((c & 31) * ia + (cB & 31) * wb) >> 8;
        r5 = (r5 * s8) >> 8;
        if (r5 > 31) r5 = 31;
        g6 = (g6 * s8) >> 8;
        if (g6 > 63) g6 = 63;
        b5 = (b5 * s8) >> 8;
        if (b5 > 31) b5 = 31;
        fb[(size_t)y * (size_t)W + (size_t)x] = (uint16_t)((r5 << 11) | (g6 << 5) | b5);
        wallpx++;
      }
    }
  }
  return wallpx;
}

// 公告板精灵（Doom 风格 2.5D 敌人/道具）：必须在 gfx_maze 之后调用（用它的相机与 z 缓冲）。
// id: 0..7（spr_tex 定义的纹理）；wx,wy: 世界坐标；hworld: 世界高度（1.0 = 与墙同高）；
// yoff: 离地高度（世界单位，0 = 脚贴地）。返回写入像素数（<0 = 未定义纹理/无相机）。
static long long spriteRender(int id, float wx, float wy, float hworld, float yoff) {
  if (id < 0 || id >= GFX_MAX_SPR) return -1;
  const int tw = s_spr_w[id], th = s_spr_h[id];
  if (tw <= 0 || th <= 0 || s_spr_tex[id].empty()) return -1;
  if (!s_cam_valid) return -1;
  const int W = g_screen.width(), H = g_screen.height();
  if (s_cam_w != W || s_cam_h != H) return -1;
  const uint16_t *tex = s_spr_tex[id].data();
  if (hworld <= 0.0f) return 0;
  const float dirX = cosf(s_cam_ang), dirY = sinf(s_cam_ang);
  const float planeX = -dirY * 0.66f, planeY = dirX * 0.66f;
  const float relX = wx - s_cam_cx, relY = wy - s_cam_cy;
  const float invDet = 1.0f / (planeX * dirY - dirX * planeY);
  const float tx = invDet * (dirY * relX - dirX * relY);
  const float ty = invDet * (-planeY * relX + planeX * relY);
  if (ty < 0.05f) return 0;  // 在身后
  // 尺寸钳制：贴到脸上（ty→0）时 unit=H/ty 会膨胀到几十倍屏高，纹理的几行被拉成整屏色带，
  // 走一步色带就换一批颜色（用户看到的"墙每走一步都在变色"）。视觉尺寸用 tyS ≥ SPR_MIN_TY，
  // 遮挡判定与光照仍用真实 ty。
  const float tyS = ty < SPR_MIN_TY ? SPR_MIN_TY : ty;
  const float unit = (float)H / tyS;          // 每世界单位像素（纵向）
  const float floorY = s_cam_horizon + unit * 0.5f;
  const float ybase = floorY - unit * yoff;   // 精灵底部屏幕 y
  const float ytop = ybase - unit * hworld;   // 精灵顶部屏幕 y
  const int drawH = (int)(unit * hworld);
  const float sworld = hworld * (float)tw / (float)th;
  const int drawW = (int)(sworld * (float)W * 0.5f / tyS);
  if (drawW <= 0 || drawH <= 0) return 0;
  const int sx = (int)((float)W * 0.5f * (1.0f + tx / tyS));
  const int x0 = sx - drawW / 2, x1 = x0 + drawW;
  int ys = (int)ytop, ye = (int)ybase;
  if (ys < 0) ys = 0;
  if (ye > H - 1) ye = H - 1;
  if (ys > ye || x1 <= 0 || x0 >= W) return 0;
  // 与墙一致的柔和光照
  float sh = 1.25f - ty * 0.26f;
  if (sh > 1.0f) sh = 1.0f;
  if (sh < 0.40f) sh = 0.40f;
  const int s8 = (int)(sh * 256.0f);
  // 先整张纹理按当前距离着色到缓冲：像素循环里不再做 3 通道乘法（近处大精灵省 ~3 倍时间）
  const int ntex = tw * th;
  if ((int)s_spr_shade.size() < ntex) s_spr_shade.resize((size_t)ntex);
  uint16_t *stex = s_spr_shade.data();
  for (int i = 0; i < ntex; i++) {
    uint16_t c = tex[i];
    if (c == 0) {
      stex[i] = 0;
      continue;
    }
    int r5 = (((c >> 11) & 31) * s8) >> 8;
    if (r5 > 31) r5 = 31;
    int g6 = (((c >> 5) & 63) * s8) >> 8;
    if (g6 > 63) g6 = 63;
    int b5 = ((c & 31) * s8) >> 8;
    if (b5 > 31) b5 = 31;
    stex[i] = (uint16_t)((r5 << 11) | (g6 << 5) | b5);
  }
  uint16_t *fb = g_screen.fb();
  long long px = 0;
  const float vstep = (float)th / (float)drawH;
  const float ustep = (float)tw / (float)drawW;
  float uf = 0.0f;
  for (int x = x0; x < x1; x++, uf += ustep) {
    if (x < 0 || x >= W) continue;
    if (x < PANEL_W && ty >= s_zcol[x]) continue;  // 被墙挡住
    int u = (int)uf;
    if (u < 0) u = 0;
    if (u >= tw) u = tw - 1;
    float vn = ((float)ys - ytop) * vstep;
    uint16_t *drow = fb + (size_t)ys * (size_t)W + (size_t)x;
    for (int y = ys; y <= ye; y++, vn += vstep, drow += W) {
      int v = (int)vn;
      if (v < 0) v = 0;
      if (v >= th) v = th - 1;
      uint16_t c = stex[v * tw + u];
      if (c == 0) continue;  // 透明
      *drow = c;
      px++;
    }
  }
  return px;
}

// 网格碰撞/LOS 辅助（C 侧，脚本做 AI 时不再逐格在解释器里循环）
static bool mazeIsWallCell(int ix, int iy) {
  if (ix < 0 || iy < 0 || ix >= s_maze_mw || iy >= s_maze_mh) return true;
  char c = s_maze_map[(size_t)iy * (size_t)s_maze_mw + (size_t)ix];
  return !(c == '0' || c == ' ' || c == '.');
}

// 半径 r 的圆（用四角近似）是否完全在通路上
static int mazeWalk(float x, float y, float r) {
  if (r < 0.0f) r = 0.0f;
  if (mazeIsWallCell((int)floorf(x - r), (int)floorf(y - r))) return 0;
  if (mazeIsWallCell((int)floorf(x + r), (int)floorf(y - r))) return 0;
  if (mazeIsWallCell((int)floorf(x - r), (int)floorf(y + r))) return 0;
  if (mazeIsWallCell((int)floorf(x + r), (int)floorf(y + r))) return 0;
  return 1;
}

// 网格 DDA 视线：1 = 两点间无墙，0 = 被挡
static int mazeLos(float x0, float y0, float x1, float y1) {
  if (s_maze_mw <= 0 || s_maze_map.empty()) return 0;
  const int mw = s_maze_mw, mh = s_maze_mh;
  int mx = (int)floorf(x0), my = (int)floorf(y0);
  int ex = (int)floorf(x1), ey = (int)floorf(y1);
  if (mx == ex && my == ey) return 1;
  float dx = x1 - x0, dy = y1 - y0;
  int sx = dx < 0.0f ? -1 : 1, sy = dy < 0.0f ? -1 : 1;
  float ddx = (dx > -1e-6f && dx < 1e-6f) ? 1e30f : fabsf(1.0f / dx);
  float ddy = (dy > -1e-6f && dy < 1e-6f) ? 1e30f : fabsf(1.0f / dy);
  // 交点的 t（0..1 段参数）= 世界距离 / 段长
  float sdx = (dx > -1e-6f && dx < 1e-6f)
                  ? 1e30f
                  : ((dx < 0.0f ? (x0 - (float)mx) : ((float)(mx + 1) - x0)) / fabsf(dx));
  float sdy = (dy > -1e-6f && dy < 1e-6f)
                  ? 1e30f
                  : ((dy < 0.0f ? (y0 - (float)my) : ((float)(my + 1) - y0)) / fabsf(dy));
  for (int it = 0; it < 256; it++) {
    if (sdx < sdy) {
      if (sdx > 1.0f) return 1;
      sdx += ddx;
      mx += sx;
    } else {
      if (sdy > 1.0f) return 1;
      sdy += ddy;
      my += sy;
    }
    if (mx == ex && my == ey) return 1;
    if (mx < 0 || my < 0 || mx >= mw || my >= mh) return 0;
    char c = s_maze_map[(size_t)my * (size_t)mw + (size_t)mx];
    if (c != '0' && c != ' ' && c != '.') return 0;
  }
  return 1;
}

// 释放全部精灵纹理与相机状态（脚本开始/结束时调用）
static void spriteResetAll() {
  for (int i = 0; i < GFX_MAX_SPR; i++) {
    std::vector<uint16_t>().swap(s_spr_tex[i]);
    s_spr_w[i] = 0;
    s_spr_h[i] = 0;
  }
  std::vector<uint16_t>().swap(s_spr_shade);
  s_cam_valid = false;
  for (int x = 0; x < PANEL_W; x++) s_zcol[x] = 1e9f;
}

class Interp {
 public:
  Proc *p = nullptr;
  std::map<std::string, PyFunc> funcs;
  Scope globals;
  std::map<std::string, std::shared_ptr<PyModule>> mods;  // import 缓存（模块名 → 模块）
  std::map<std::string, PyFunc> *curFuncs = nullptr;       // 当前作用域的函数表（顶层= &funcs）
  Scope *defScope = nullptr;                               // def 的归属作用域（顶层/模块全局）
  std::string scriptDir;                                   // 当前脚本所在目录（带尾部反斜杠，可空）
  int depth = 0;
  int lineNo = 0;

  [[noreturn]] void err(const std::string &msg, int line) { throw PyError{msg, line}; }

  static bool truthy(const Value &v) {
    switch (v.t) {
      case Value::V_NONE:
        return false;
      case Value::V_INT:
        return v.i != 0;
      case Value::V_DOUBLE:
        return v.d != 0.0;
      case Value::V_STR:
        return !v.s.empty();
      case Value::V_LIST:
        return v.list && !v.list->empty();
      case Value::V_RANGE: {
        long long cnt = 0;
        if (v.rg.r3 > 0) cnt = (v.rg.r2 - v.rg.r1 + v.rg.r3 - 1) / v.rg.r3;
        else if (v.rg.r3 < 0) cnt = (v.rg.r1 - v.rg.r2 + (-v.rg.r3) - 1) / (-v.rg.r3);
        return cnt > 0;
      }
      case Value::V_ITER:
        return true;
      case Value::V_MODULE:
        return true;
    }
    return false;
  }

  std::string toStr(const Value &v) {
    char buf[64];
    switch (v.t) {
      case Value::V_NONE:
        return "None";
      case Value::V_INT:
        snprintf(buf, sizeof(buf), "%lld", v.i);
        return buf;
      case Value::V_DOUBLE:
        snprintf(buf, sizeof(buf), "%g", v.d);
        return buf;
      case Value::V_STR:
        return v.s;
      case Value::V_LIST: {
        std::string r = "[";
        if (v.list) {
          for (size_t k = 0; k < v.list->size(); k++) {
            if (k) r += ", ";
            r += toStr((*v.list)[k]);
          }
        }
        r += "]";
        return r;
      }
      case Value::V_RANGE:
        return "range(...)";
      case Value::V_ITER:
        return "iter(...)";
      case Value::V_MODULE:
        return "<module '" + v.s + "'>";
    }
    return "";
  }

  bool isNum(const Value &v) { return v.t == Value::V_INT || v.t == Value::V_DOUBLE; }
  double numOf(const Value &v, int line) {
    if (v.t == Value::V_INT) return (double)v.i;
    if (v.t == Value::V_DOUBLE) return v.d;
    err("expected number", line);
  }
  long long intOf(const Value &v, int line) {
    if (v.t == Value::V_INT) return v.i;
    if (v.t == Value::V_DOUBLE) return (long long)v.d;
    if (v.t == Value::V_STR) return strtoll(v.s.c_str(), nullptr, 10);
    err("expected int", line);
  }
  bool valsEqual(const Value &a, const Value &b) {
    if (a.t == b.t) {
      switch (a.t) {
        case Value::V_NONE:
          return true;
        case Value::V_INT:
          return a.i == b.i;
        case Value::V_DOUBLE:
          return a.d == b.d;
        case Value::V_STR:
          return a.s == b.s;
        case Value::V_LIST: {
          if (!a.list || !b.list) return false;
          if (a.list->size() != b.list->size()) return false;
          for (size_t k = 0; k < a.list->size(); k++)
            if (!valsEqual((*a.list)[k], (*b.list)[k])) return false;
          return true;
        }
        case Value::V_RANGE:
          return a.rg.r1 == b.rg.r1 && a.rg.r2 == b.rg.r2 && a.rg.r3 == b.rg.r3;
        case Value::V_ITER:
          return false;
        case Value::V_MODULE:
          return false;
      }
    }
    if (isNum(a) && isNum(b)) return numOf(a, lineNo) == numOf(b, lineNo);
    return false;
  }

  // MINIPYB1 的 METHOD opcode 用（id 与 tools/pycomp.py 的 METHODS 表一致）；
  // 语义与源码解释器里 E_METHOD 的实现保持同名同义（字节码脚本与源码脚本行为一致）。
  Value pybMethod(Value obj, int mid, const std::vector<Value> &args) {
    if (mid == 0) {  // append
      if (obj.t != Value::V_LIST || !obj.list || args.size() != 1)
        err("unknown method 'append'", 0);
      obj.list->push_back(args[0]);
      return Value::none();
    }
    if (mid >= 1 && mid <= 10) {
      if (obj.t != Value::V_STR) err("unknown method (string expected)", 0);
      const std::string &s = obj.s;
      if (mid == 1) {  // upper
        std::string r = s;
        for (auto &c : r)
          if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
        return Value::mkstr(r);
      }
      if (mid == 2) {  // lower
        std::string r = s;
        for (auto &c : r)
          if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
        return Value::mkstr(r);
      }
      if (mid == 3) {  // strip
        size_t a = s.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) return Value::mkstr("");
        size_t b = s.find_last_not_of(" \t\r\n");
        return Value::mkstr(s.substr(a, b - a + 1));
      }
      if (mid == 4) {  // split([sep])
        auto l = Value::mklist();
        if (args.empty()) {
          size_t i = 0;
          while (i < s.size()) {
            while (i < s.size() && strchr(" \t\r\n", s[i])) i++;
            size_t st = i;
            while (i < s.size() && !strchr(" \t\r\n", s[i])) i++;
            if (i > st) l.list->push_back(Value::mkstr(s.substr(st, i - st)));
          }
        } else {
          std::string sep = toStr(args[0]);
          if (sep.empty()) {
            for (size_t i = 0; i < s.size(); i++)
              l.list->push_back(Value::mkstr(std::string(1, s[i])));
          } else {
            size_t i = 0;
            for (;;) {
              size_t q = s.find(sep, i);
              if (q == std::string::npos) {
                l.list->push_back(Value::mkstr(s.substr(i)));
                break;
              }
              l.list->push_back(Value::mkstr(s.substr(i, q - i)));
              i = q + sep.size();
            }
          }
        }
        if (l.list->size() > 2) pm_charge(p, 32 + 8 * l.list->size());
        return l;
      }
      if (mid == 5) {  // find(sub[, start])
        if (args.empty() || args.size() > 2) err("find() takes 1..2 arguments", 0);
        std::string sub = toStr(args[0]);
        size_t st = args.size() == 2 ? (size_t)intOf(args[1], 0) : 0;
        if (st > s.size()) return Value::mkint(-1);
        size_t q = s.find(sub, st);
        return Value::mkint(q == std::string::npos ? -1 : (long long)q);
      }
      if (mid == 6) {  // replace(old, new)
        if (args.size() != 2) err("replace() takes 2 arguments", 0);
        std::string o = toStr(args[0]), nw = toStr(args[1]), r;
        if (o.empty()) {
          r = s;
        } else {
          size_t i = 0;
          for (;;) {
            size_t q = s.find(o, i);
            if (q == std::string::npos) {
              r += s.substr(i);
              break;
            }
            r += s.substr(i, q - i);
            r += nw;
            i = q + o.size();
          }
        }
        if (r.size() > 24) pm_charge(p, r.size());
        return Value::mkstr(r);
      }
      if (mid == 7 || mid == 8) {  // startswith / endswith
        if (args.size() != 1) err("startswith/endswith take 1 argument", 0);
        std::string sub = toStr(args[0]);
        bool r;
        if (mid == 7)
          r = s.size() >= sub.size() && s.compare(0, sub.size(), sub) == 0;
        else
          r = s.size() >= sub.size() &&
              s.compare(s.size() - sub.size(), sub.size(), sub) == 0;
        return Value::mkint(r ? 1 : 0);
      }
      if (mid == 9) {  // isdigit
        bool r = !s.empty();
        for (char c : s)
          if (c < '0' || c > '9') r = false;
        return Value::mkint(r ? 1 : 0);
      }
      // mid == 10: join(list)
      if (args.size() != 1 || args[0].t != Value::V_LIST || !args[0].list)
        err("join(list)", 0);
      std::string r;
      for (size_t k = 0; k < args[0].list->size(); k++) {
        if (k) r += s;
        r += toStr((*args[0].list)[k]);
      }
      if (r.size() > 24) pm_charge(p, r.size());
      return Value::mkstr(r);
    }
    if (obj.t != Value::V_LIST || !obj.list) err("unknown method (list expected)", 0);
    std::vector<Value> &L = *obj.list;
    if (mid == 11) {  // pop([i])
      if (L.empty()) err("IndexError: pop from empty list", 0);
      long long n = (long long)L.size();
      long long i = args.empty() ? n - 1 : intOf(args[0], 0);
      if (i < 0) i += n;
      if (i < 0 || i >= n) err("IndexError: pop index out of range", 0);
      Value v = L[(size_t)i];
      L.erase(L.begin() + i);
      return v;
    }
    if (mid == 12) {  // insert(i, v)
      if (args.size() != 2) err("insert() takes 2 arguments", 0);
      long long n = (long long)L.size();
      long long i = intOf(args[0], 0);
      if (i < 0) i += n;
      if (i < 0) i = 0;
      if (i > n) i = n;
      L.insert(L.begin() + i, args[1]);
      return Value::none();
    }
    if (mid == 13) {  // clear
      L.clear();
      return Value::none();
    }
    if (mid == 14) {  // reverse
      size_t n = L.size();
      for (size_t a = 0; a + 1 < n; a++, n--) {
        Value t = L[a];
        L[a] = L[n - 1];
        L[n - 1] = t;
      }
      return Value::none();
    }
    if (mid == 15) {  // sort
      for (size_t a = 1; a < L.size(); a++) {
        Value key = L[a];
        long long j = (long long)a - 1;
        while (j >= 0) {
          Value cur = L[(size_t)j];
          bool gt;
          if (cur.t == Value::V_STR && key.t == Value::V_STR)
            gt = cur.s > key.s;
          else
            gt = numOf(cur, 0) > numOf(key, 0);
          if (!gt) break;
          L[(size_t)j + 1] = cur;
          j--;
        }
        L[(size_t)j + 1] = key;
      }
      return Value::none();
    }
    if (mid == 16) {  // extend
      if (args.size() != 1 || args[0].t != Value::V_LIST || !args[0].list)
        err("extend(list)", 0);
      L.insert(L.end(), args[0].list->begin(), args[0].list->end());
      return Value::none();
    }
    if (mid == 17) {  // count
      if (args.size() != 1) err("count() takes 1 argument", 0);
      long long c = 0;
      for (auto &x : L)
        if (valsEqual(x, args[0])) c++;
      return Value::mkint(c);
    }
    if (mid == 18) {  // remove
      if (args.size() != 1) err("remove() takes 1 argument", 0);
      for (size_t k = 0; k < L.size(); k++) {
        if (valsEqual(L[k], args[0])) {
          L.erase(L.begin() + (long)k);
          return Value::none();
        }
      }
      err("ValueError: list.remove(x): x not in list", 0);
    }
    // mid == 19: index
    if (args.size() != 1) err("index() takes 1 argument", 0);
    for (size_t k = 0; k < L.size(); k++)
      if (valsEqual(L[k], args[0])) return Value::mkint((long long)k);
    err("ValueError: value not in list", 0);
    return Value::none();
  }

  Value applyBin(const std::string &op, const Value &a, const Value &b, int line) {
    if (op == "+") {
      if (a.t == Value::V_STR && b.t == Value::V_STR) {
        std::string s = a.s + b.s;
        if (s.size() > 24) pm_charge(p, s.size());
        return Value::mkstr(s);
      }
      if (a.t == Value::V_LIST && b.t == Value::V_LIST) {
        auto l = Value::mklist();
        if (a.list) l.list->insert(l.list->end(), a.list->begin(), a.list->end());
        if (b.list) l.list->insert(l.list->end(), b.list->begin(), b.list->end());
        pm_charge(p, 32 + 8 * l.list->size());
        return l;
      }
      if (isNum(a) && isNum(b)) {
        if (a.t == Value::V_INT && b.t == Value::V_INT) return Value::mkint(a.i + b.i);
        return Value::mkdouble(numOf(a, line) + numOf(b, line));
      }
      err("unsupported '+' operands", line);
    }
    if (op == "-") {
      if (isNum(a) && isNum(b)) {
        if (a.t == Value::V_INT && b.t == Value::V_INT) return Value::mkint(a.i - b.i);
        return Value::mkdouble(numOf(a, line) - numOf(b, line));
      }
      err("unsupported '-' operands", line);
    }
    if (op == "*") {
      if (a.t == Value::V_STR && b.t == Value::V_INT) {
        std::string s;
        for (long long k = 0; k < b.i; k++) s += a.s;
        if (s.size() > 24) pm_charge(p, s.size());
        return Value::mkstr(s);
      }
      if (a.t == Value::V_INT && b.t == Value::V_STR) {
        std::string s;
        for (long long k = 0; k < a.i; k++) s += b.s;
        if (s.size() > 24) pm_charge(p, s.size());
        return Value::mkstr(s);
      }
      if (isNum(a) && isNum(b)) {
        if (a.t == Value::V_INT && b.t == Value::V_INT) return Value::mkint(a.i * b.i);
        return Value::mkdouble(numOf(a, line) * numOf(b, line));
      }
      err("unsupported '*' operands", line);
    }
    if (op == "/") {
      double y = numOf(b, line);
      if (y == 0.0) err("division by zero", line);
      return Value::mkdouble(numOf(a, line) / y);
    }
    if (op == "**") {
      if (!isNum(a) || !isNum(b)) err("unsupported '**' operands", line);
      if (a.t == Value::V_INT && b.t == Value::V_INT && b.i >= 0) {
        // 整数幂按平方-乘法（溢出则退回 double）
        long long r = 1, base = a.i, ex = b.i;
        bool ovf = false;
        while (ex > 0) {
          if (ex & 1) {
            if (__builtin_mul_overflow(r, base, &r)) {
              ovf = true;
              break;
            }
          }
          ex >>= 1;
          if (ex > 0 && __builtin_mul_overflow(base, base, &base)) {
            ovf = true;
            break;
          }
        }
        if (!ovf) return Value::mkint(r);
      }
      return Value::mkdouble(pow(numOf(a, line), numOf(b, line)));
    }
    if (op == "//") {
      if (a.t == Value::V_INT && b.t == Value::V_INT) {
        if (b.i == 0) err("division by zero", line);
        long long q = a.i / b.i;
        if ((a.i % b.i != 0) && ((a.i < 0) != (b.i < 0))) q--;
        return Value::mkint(q);
      }
      double y = numOf(b, line);
      if (y == 0.0) err("division by zero", line);
      return Value::mkdouble(floor(numOf(a, line) / y));
    }
    if (op == "%") {
      if (a.t == Value::V_INT && b.t == Value::V_INT) {
        if (b.i == 0) err("division by zero", line);
        long long r = a.i % b.i;
        if (r != 0 && ((r < 0) != (b.i < 0))) r += b.i;
        return Value::mkint(r);
      }
      double y = numOf(b, line);
      if (y == 0.0) err("division by zero", line);
      double x = numOf(a, line);
      return Value::mkdouble(x - floor(x / y) * y);
    }
    if (op == "==") return Value::mkint(valsEqual(a, b) ? 1 : 0);
    if (op == "!=") return Value::mkint(valsEqual(a, b) ? 0 : 1);
    if (op == "<" || op == ">" || op == "<=" || op == ">=") {
      double x, y;
      if (a.t == Value::V_STR && b.t == Value::V_STR) {
        int c = a.s.compare(b.s);
        if (op == "<") return Value::mkint(c < 0);
        if (op == ">") return Value::mkint(c > 0);
        if (op == "<=") return Value::mkint(c <= 0);
        return Value::mkint(c >= 0);
      }
      x = numOf(a, line);
      y = numOf(b, line);
      if (op == "<") return Value::mkint(x < y);
      if (op == ">") return Value::mkint(x > y);
      if (op == "<=") return Value::mkint(x <= y);
      return Value::mkint(x >= y);
    }
    if (op == "in") {
      if (b.t == Value::V_STR) {
        if (a.t != Value::V_STR) err("'in' needs string", line);
        return Value::mkint(b.s.find(a.s) != std::string::npos ? 1 : 0);
      }
      if (b.t == Value::V_LIST) {
        if (!b.list) return Value::mkint(0);
        for (auto &x : *b.list)
          if (valsEqual(x, a)) return Value::mkint(1);
        return Value::mkint(0);
      }
      err("unsupported 'in' operand", line);
    }
    err("unknown operator " + op, line);
  }

  Value eval(EP e, Scope *sc) {
    if (!e) return Value::none();
    switch (e->kind) {
      case Expr::E_NUM:
        return e->isFloat ? Value::mkdouble(e->dval) : Value::mkint(e->ival);
      case Expr::E_STR: {
        if (e->sval.size() > 24) pm_charge(p, e->sval.size());
        return Value::mkstr(e->sval);
      }
      case Expr::E_IDENT: {
        if (e->sval == "True") return Value::mkint(1);
        if (e->sval == "False") return Value::mkint(0);
        if (e->sval == "None") return Value::none();
        Value *v = sc ? sc->find(e->sval) : nullptr;
        if (!v) {
          if (globals.vars.count(e->sval)) return globals.vars[e->sval];
          err("NameError: " + e->sval + " is not defined", e->line);
        }
        return *v;
      }
      case Expr::E_LIST: {
        auto l = Value::mklist();
        for (auto &x : e->args) l.list->push_back(eval(x, sc));
        pm_charge(p, 32 + 8 * l.list->size());
        return l;
      }
      case Expr::E_UNARY: {
        Value a = eval(e->a, sc);
        if (e->sval == "not") return Value::mkint(truthy(a) ? 0 : 1);
        if (a.t == Value::V_INT) return Value::mkint(e->sval == "-" ? -a.i : a.i);
        if (a.t == Value::V_DOUBLE) return Value::mkdouble(e->sval == "-" ? -a.d : a.d);
        err("bad unary operand", e->line);
      }
      case Expr::E_BIN: {
        if (e->sval == "and") {
          Value a = eval(e->a, sc);
          if (!truthy(a)) return Value::mkint(0);
          return Value::mkint(truthy(eval(e->b, sc)) ? 1 : 0);
        }
        if (e->sval == "or") {
          Value a = eval(e->a, sc);
          if (truthy(a)) return Value::mkint(1);
          return Value::mkint(truthy(eval(e->b, sc)) ? 1 : 0);
        }
        Value a = eval(e->a, sc);
        Value b = eval(e->b, sc);
        return applyBin(e->sval, a, b, e->line);
      }
      case Expr::E_INDEX: {
        Value obj = eval(e->a, sc);
        Value idx = eval(e->b, sc);
        long long i = intOf(idx, e->line);
        if (obj.t == Value::V_LIST) {
          if (!obj.list) err("bad list", e->line);
          long long n = (long long)obj.list->size();
          if (i < 0) i += n;
          if (i < 0 || i >= n) err("IndexError: list index out of range", e->line);
          return (*obj.list)[i];
        }
        if (obj.t == Value::V_STR) {
          long long n = (long long)obj.s.size();
          if (i < 0) i += n;
          if (i < 0 || i >= n) err("IndexError: string index out of range", e->line);
          return Value::mkstr(std::string(1, obj.s[i]));
        }
        err("object is not subscriptable", e->line);
      }
      case Expr::E_METHOD: {
        Value obj = eval(e->a, sc);
        std::vector<Value> args;
        for (auto &x : e->args) args.push_back(eval(x, sc));
        if (obj.t == Value::V_MODULE) return callModuleFunc(obj.s, e->sval, args, e->line);
        if (obj.t == Value::V_LIST && obj.list) {
          if (e->sval == "append") {
            if (args.size() != 1) err("append() takes 1 argument", e->line);
            obj.list->push_back(args[0]);
            return Value::none();
          }
          if (e->sval == "pop") {
            if (obj.list->empty()) err("IndexError: pop from empty list", e->line);
            long long n = (long long)obj.list->size();
            long long i = args.empty() ? n - 1 : intOf(args[0], e->line);
            if (i < 0) i += n;
            if (i < 0 || i >= n) err("IndexError: pop index out of range", e->line);
            Value v = (*obj.list)[(size_t)i];
            obj.list->erase(obj.list->begin() + i);
            return v;
          }
          if (e->sval == "insert") {
            if (args.size() != 2) err("insert() takes 2 arguments", e->line);
            long long n = (long long)obj.list->size();
            long long i = intOf(args[0], e->line);
            if (i < 0) i += n;
            if (i < 0) i = 0;
            if (i > n) i = n;
            obj.list->insert(obj.list->begin() + i, args[1]);
            return Value::none();
          }
          if (e->sval == "extend") {
            if (args.size() != 1 || args[0].t != Value::V_LIST || !args[0].list)
              err("extend(list)", e->line);
            obj.list->insert(obj.list->end(), args[0].list->begin(), args[0].list->end());
            return Value::none();
          }
          if (e->sval == "remove") {
            if (args.size() != 1) err("remove() takes 1 argument", e->line);
            for (size_t k = 0; k < obj.list->size(); k++) {
              if (valsEqual((*obj.list)[k], args[0])) {
                obj.list->erase(obj.list->begin() + (long)k);
                return Value::none();
              }
            }
            err("ValueError: list.remove(x): x not in list", e->line);
          }
          if (e->sval == "reverse") {
            if (!args.empty()) err("reverse() takes 0 arguments", e->line);
            size_t n = obj.list->size();
            for (size_t a = 0; a + 1 < n; a++, n--) {
              Value tmp = (*obj.list)[a];
              (*obj.list)[a] = (*obj.list)[n - 1];
              (*obj.list)[n - 1] = tmp;
            }
            return Value::none();
          }
          if (e->sval == "sort") {
            if (!args.empty()) err("sort() takes 0 arguments", e->line);
            for (size_t a = 1; a < obj.list->size(); a++) {
              Value key = (*obj.list)[a];
              long long j = (long long)a - 1;
              while (j >= 0) {
                Value cur = (*obj.list)[(size_t)j];
                bool gt;
                if (cur.t == Value::V_STR && key.t == Value::V_STR)
                  gt = cur.s > key.s;
                else
                  gt = numOf(cur, e->line) > numOf(key, e->line);
                if (!gt) break;
                (*obj.list)[(size_t)j + 1] = cur;
                j--;
              }
              (*obj.list)[(size_t)j + 1] = key;
            }
            return Value::none();
          }
          if (e->sval == "index") {
            if (args.size() != 1) err("index() takes 1 argument", e->line);
            for (size_t k = 0; k < obj.list->size(); k++)
              if (valsEqual((*obj.list)[k], args[0])) return Value::mkint((long long)k);
            err("ValueError: value not in list", e->line);
          }
          if (e->sval == "count") {
            if (args.size() != 1) err("count() takes 1 argument", e->line);
            long long c = 0;
            for (auto &x : *obj.list)
              if (valsEqual(x, args[0])) c++;
            return Value::mkint(c);
          }
          if (e->sval == "clear") {
            obj.list->clear();
            return Value::none();
          }
        }
        if (obj.t == Value::V_STR) {
          if (e->sval == "upper") {
            std::string s = obj.s;
            for (auto &c : s)
              if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
            return Value::mkstr(s);
          }
          if (e->sval == "lower") {
            std::string s = obj.s;
            for (auto &c : s)
              if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
            return Value::mkstr(s);
          }
          if (e->sval == "strip" || e->sval == "lstrip" || e->sval == "rstrip") {
            std::string s = obj.s;
            const char *ws = " \t\r\n";
            size_t a = 0, b = s.size();
            if (e->sval != "rstrip") {
              a = s.find_first_not_of(ws);
              if (a == std::string::npos) return Value::mkstr("");
            }
            if (e->sval != "lstrip") {
              b = s.find_last_not_of(ws);
              if (b == std::string::npos) return Value::mkstr("");
              b++;
            }
            return Value::mkstr(s.substr(a, b - a));
          }
          if (e->sval == "split") {
            auto l = Value::mklist();
            std::string s = obj.s;
            if (args.empty()) {
              size_t i = 0;
              while (i < s.size()) {
                while (i < s.size() && strchr(" \t\r\n", s[i])) i++;
                size_t st = i;
                while (i < s.size() && !strchr(" \t\r\n", s[i])) i++;
                if (i > st) l.list->push_back(Value::mkstr(s.substr(st, i - st)));
              }
            } else {
              std::string sep = toStr(args[0]);
              if (sep.empty()) {
                for (size_t i = 0; i < s.size(); i++)
                  l.list->push_back(Value::mkstr(std::string(1, s[i])));
              } else {
                size_t i = 0;
                for (;;) {
                  size_t p = s.find(sep, i);
                  if (p == std::string::npos) {
                    l.list->push_back(Value::mkstr(s.substr(i)));
                    break;
                  }
                  l.list->push_back(Value::mkstr(s.substr(i, p - i)));
                  i = p + sep.size();
                }
              }
            }
            pm_charge(p, 32 + 8 * l.list->size());
            return l;
          }
          if (e->sval == "join") {
            if (args.size() != 1 || args[0].t != Value::V_LIST || !args[0].list)
              err("join(list)", e->line);
            std::string r;
            for (size_t k = 0; k < args[0].list->size(); k++) {
              if (k) r += obj.s;
              r += toStr((*args[0].list)[k]);
            }
            if (r.size() > 24) pm_charge(p, r.size());
            return Value::mkstr(r);
          }
          if (e->sval == "find") {
            if (args.size() < 1 || args.size() > 2) err("find() takes 1..2 arguments", e->line);
            std::string sub = toStr(args[0]);
            size_t start = args.size() == 2 ? (size_t)intOf(args[1], e->line) : 0;
            if (start > obj.s.size()) return Value::mkint(-1);
            size_t p = obj.s.find(sub, start);
            return Value::mkint(p == std::string::npos ? -1 : (long long)p);
          }
          if (e->sval == "replace") {
            if (args.size() != 2) err("replace() takes 2 arguments", e->line);
            std::string oldS = toStr(args[0]), newS = toStr(args[1]);
            std::string r;
            if (oldS.empty()) {
              r = obj.s;
            } else {
              size_t i = 0;
              for (;;) {
                size_t p = obj.s.find(oldS, i);
                if (p == std::string::npos) {
                  r += obj.s.substr(i);
                  break;
                }
                r += obj.s.substr(i, p - i);
                r += newS;
                i = p + oldS.size();
              }
            }
            if (r.size() > 24) pm_charge(p, r.size());
            return Value::mkstr(r);
          }
          if (e->sval == "startswith" || e->sval == "endswith") {
            if (args.size() != 1) err(e->sval + "() takes 1 argument", e->line);
            std::string sub = toStr(args[0]);
            bool r;
            if (e->sval == "startswith")
              r = obj.s.size() >= sub.size() && obj.s.compare(0, sub.size(), sub) == 0;
            else
              r = obj.s.size() >= sub.size() &&
                  obj.s.compare(obj.s.size() - sub.size(), sub.size(), sub) == 0;
            return Value::mkint(r ? 1 : 0);
          }
          if (e->sval == "isdigit") {
            bool r = !obj.s.empty();
            for (char c : obj.s)
              if (c < '0' || c > '9') r = false;
            return Value::mkint(r ? 1 : 0);
          }
        }
        err("unknown method '" + e->sval + "'", e->line);
      }
      case Expr::E_ATTR: {
        Value obj = eval(e->a, sc);
        if (obj.t == Value::V_MODULE) return moduleAttr(obj.s, e->sval, e->line);
        err("AttributeError: cannot access attribute '" + e->sval + "'", e->line);
      }
      case Expr::E_CALL: {
        if (!e->a) err("unsupported call target", e->line);
        std::vector<Value> args;
        for (auto &x : e->args) args.push_back(eval(x, sc));
        if (e->a->kind == Expr::E_ATTR) {
          Value obj = eval(e->a->a, sc);
          if (obj.t == Value::V_MODULE) return callModuleFunc(obj.s, e->a->sval, args, e->line);
          err("unsupported call target", e->line);
        }
        if (e->a->kind != Expr::E_IDENT) err("unsupported call target", e->line);
        std::string name = e->a->sval;
        Value out;
        if (callBuiltin(name, args, e->line, out)) return out;
        std::map<std::string, PyFunc> *fm = curFuncs ? curFuncs : &funcs;
        auto it = fm->find(name);
        if (it == fm->end()) err("NameError: function '" + name + "' is not defined", e->line);
        return callUser(it->second, args, e->line);
      }
    }
    return Value::none();
  }

  Value callUser(PyFunc &fn, std::vector<Value> &args, int line) {
    if ((int)args.size() > (int)fn.params.size())
      err("TypeError: wrong number of arguments", line);
    if (depth >= 64) err("RecursionError: too deep", line);
    depth++;
    pm_charge(p, 128);
    Scope *g = fn.globals ? fn.globals : &globals;
    // 默认参数补齐（表达式在定义作用域求值）
    for (size_t k = args.size(); k < fn.params.size(); k++) {
      if (k >= fn.defaults.size() || !fn.defaults[k])
        err("TypeError: wrong number of arguments", line);
      args.push_back(eval(fn.defaults[k], g));
    }
    Scope local(g);
    for (size_t k = 0; k < fn.params.size(); k++) local.setLocal(fn.params[k], args[k]);
    std::map<std::string, PyFunc> *prevFuncs = curFuncs;
    if (fn.funcMap) curFuncs = fn.funcMap;
    Flow f = execBlock(fn.body, &local);
    curFuncs = prevFuncs;
    depth--;
    pm_uncharge(p, 128);
    if (f.kind == 3) return f.val;
    return Value::none();
  }

  // ---- import 支持：模块加载/缓存/属性与函数分派 ----
  std::shared_ptr<PyModule> loadModule(const std::string &name, int line) {
    auto it = mods.find(name);
    if (it != mods.end()) return it->second;
    if (name.find('.') != std::string::npos)
      err("ImportError: dotted module name '" + name + "' is not supported", line);
    std::string path;
    bool found = false;
    if (!scriptDir.empty()) {
      std::string cand = vfs_resolve((scriptDir + name + ".py").c_str());
      if (!cand.empty() && vfs_exists(cand.c_str())) {
        path = cand;
        found = true;
      }
    }
    static const char *dirs[] = {"A:\\MPYLIB\\", "B:\\MPYLIB\\"};
    for (int k = 0; k < 2 && !found; k++) {
      std::string cand = vfs_resolve((std::string(dirs[k]) + name + ".py").c_str());
      if (!cand.empty() && vfs_exists(cand.c_str())) {
        path = cand;
        found = true;
      }
    }
    if (!found)
      err("ImportError: module '" + name + "' not found (search: script dir, A:\\MPYLIB\\, B:\\MPYLIB\\)",
          line);
    bool ok = false;
    std::string src = vfs_read_all(path.c_str(), &ok);
    if (!ok) err("ImportError: cannot read " + path, line);
    pm_charge(p, src.size() + 512);
    std::vector<SP> prog;
    try {
      // 词法/语法放在内层作用域：parse 完立刻释放 token（执行期不再占内存）
      std::deque<Tok> toks = lexPy(src);
      Parser ps(std::move(toks));
      prog = ps.parseProgram();
    } catch (PyError &e) {
      err("ImportError: syntax error in module '" + name + "' (" + e.msg + ")", e.line);
    }
    auto m = std::make_shared<PyModule>();
    m->name = name;
    m->path = path;
    m->globals = std::make_shared<Scope>(nullptr);
    mods[name] = m;  // 先登记，处理模块间相互 import
    std::map<std::string, PyFunc> *prevFuncs = curFuncs;
    Scope *prevDef = defScope;
    curFuncs = &m->funcs;
    defScope = m->globals.get();
    try {
      execBlock(prog, m->globals.get());
    } catch (PyError &e) {
      mods.erase(name);
      curFuncs = prevFuncs;
      defScope = prevDef;
      err("ImportError: failed to load module '" + name + "' (" + m->path + "): " + e.msg, e.line);
    }
    curFuncs = prevFuncs;
    defScope = prevDef;
    return m;
  }

  Value moduleAttr(const std::string &modName, const std::string &attr, int line) {
    auto mi = mods.find(modName);
    if (mi == mods.end()) err("ImportError: module '" + modName + "' is not loaded", line);
    PyModule &m = *mi->second;
    Value *v = m.globals ? m.globals->find(attr) : nullptr;
    if (v) return *v;
    if (m.funcs.count(attr))
      err("AttributeError: '" + attr + "' is a function; call it (module '" + modName + "')", line);
    err("AttributeError: module '" + modName + "' has no attribute '" + attr + "'", line);
  }

  Value callModuleFunc(const std::string &modName, const std::string &fnName,
                       std::vector<Value> &args, int line) {
    auto mi = mods.find(modName);
    if (mi == mods.end()) err("ImportError: module '" + modName + "' is not loaded", line);
    PyModule &m = *mi->second;
    auto fi = m.funcs.find(fnName);
    if (fi != m.funcs.end()) return callUser(fi->second, args, line);
    Value *v = m.globals ? m.globals->find(fnName) : nullptr;
    if (v) err("TypeError: '" + fnName + "' is not callable (module '" + modName + "')", line);
    err("AttributeError: module '" + modName + "' has no attribute '" + fnName + "'", line);
  }

  static bool cmpVal(const Value &a, const Value &b, int line) {
    (void)line;
    (void)a;
    (void)b;
    return true;
  }

  bool callBuiltin(const std::string &name, std::vector<Value> &args, int line, Value &out) {
    if (name == "print") {
      std::string line;
      for (size_t k = 0; k < args.size(); k++) {
        if (k) line += ' ';
        line += toStr(args[k]);
      }
      line += '\n';
      term_puts(line.c_str());  // term_puts 内部加整行锁：多任务并发打印不会互相插入
      out = Value::none();
      return true;
    }
    if (name == "len") {
      if (args.size() != 1) err("len() takes 1 argument", line);
      const Value &v = args[0];
      if (v.t == Value::V_STR) {
        out = Value::mkint((long long)v.s.size());
        return true;
      }
      if (v.t == Value::V_LIST) {
        out = Value::mkint(v.list ? (long long)v.list->size() : 0);
        return true;
      }
      if (v.t == Value::V_RANGE) {
        long long cnt = 0;
        if (v.rg.r3 > 0) cnt = (v.rg.r2 - v.rg.r1 + v.rg.r3 - 1) / v.rg.r3;
        else if (v.rg.r3 < 0) cnt = (v.rg.r1 - v.rg.r2 + (-v.rg.r3) - 1) / (-v.rg.r3);
        out = Value::mkint(cnt);
        return true;
      }
      err("len() unsupported type", line);
    }
    if (name == "range") {
      long long a = 0, b = 0, st = 1;
      if (args.size() == 1) {
        b = intOf(args[0], line);
      } else if (args.size() == 2) {
        a = intOf(args[0], line);
        b = intOf(args[1], line);
      } else if (args.size() == 3) {
        a = intOf(args[0], line);
        b = intOf(args[1], line);
        st = intOf(args[2], line);
      } else {
        err("range() takes 1..3 arguments", line);
      }
      if (st == 0) err("range() step cannot be 0", line);
      Value v;
      v.t = Value::V_RANGE;
      v.rg.r1 = a;
      v.rg.r2 = b;
      v.rg.r3 = st;
      out = v;
      return true;
    }
    if (name == "int") {
      if (args.size() != 1) err("int() takes 1 argument", line);
      out = Value::mkint(intOf(args[0], line));
      return true;
    }
    if (name == "float") {
      if (args.size() != 1) err("float() takes 1 argument", line);
      if (args[0].t == Value::V_STR) {
        const char *cs = args[0].s.c_str();
        char *endp = nullptr;
        double d = strtod(cs, &endp);
        if (endp == cs) err("float(): invalid string", line);
        out = Value::mkdouble(d);
        return true;
      }
      out = Value::mkdouble(numOf(args[0], line));
      return true;
    }
    if (name == "str") {
      std::string s = args.empty() ? "" : toStr(args[0]);
      if (s.size() > 24) pm_charge(p, s.size());
      out = Value::mkstr(s);
      return true;
    }
    if (name == "abs") {
      if (args.size() != 1) err("abs() takes 1 argument", line);
      if (args[0].t == Value::V_INT) out = Value::mkint(args[0].i < 0 ? -args[0].i : args[0].i);
      else out = Value::mkdouble(fabs(numOf(args[0], line)));
      return true;
    }
    if (name == "min" || name == "max") {
      if (args.size() < 2) err(name + "() needs at least 2 arguments", line);
      bool wantMax = (name == "max");
      Value best = args[0];
      for (size_t k = 1; k < args.size(); k++) {
        bool greater;
        if (best.t == Value::V_STR && args[k].t == Value::V_STR)
          greater = args[k].s > best.s;
        else
          greater = numOf(args[k], line) > numOf(best, line);
        if ((wantMax && greater) || (!wantMax && !greater)) best = args[k];
      }
      out = best;
      return true;
    }
    if (name == "input") {
      if (!args.empty()) {
        std::string pr = toStr(args[0]);
        for (char c : pr) term_putc(c);
        term_flush();
      }
      std::string line2 = readLineEcho();
      if (line2.size() > 24) pm_charge(p, line2.size());
      out = Value::mkstr(line2);
      return true;
    }
    if (name == "delay" || name == "sleep") {
      if (args.size() != 1) err(name + "() takes 1 argument", line);
      double v = numOf(args[0], line);
      if (name == "sleep")
        vTaskDelay(pdMS_TO_TICKS((uint32_t)(v * 1000.0)));
      else
        vTaskDelay(pdMS_TO_TICKS((uint32_t)v));
      out = Value::none();
      return true;
    }
    if (name == "read_text") {
      if (args.size() != 1 || args[0].t != Value::V_STR) err("read_text(path)", line);
      bool ok = false;
      std::string d = vfs_resolve(args[0].s.c_str());
      std::string t = vfs_read_all(d.c_str(), &ok);
      if (!ok) err("cannot read " + args[0].s, line);
      if (t.size() > 24) pm_charge(p, t.size());
      out = Value::mkstr(t);
      return true;
    }
    if (name == "write_text" || name == "append_text") {
      if (args.size() != 2 || args[0].t != Value::V_STR) err(name + "(path, text)", line);
      std::string d = vfs_resolve(args[0].s.c_str());
      std::string t = toStr(args[1]);
      bool ok = (name == "write_text") ? vfs_write_all(d.c_str(), t.data(), t.size())
                                       : vfs_append(d.c_str(), t.data(), t.size());
      out = Value::mkint(ok ? 1 : 0);
      return true;
    }
    if (name == "file_exists") {
      if (args.size() != 1 || args[0].t != Value::V_STR) err("file_exists(path)", line);
      std::string d = vfs_resolve(args[0].s.c_str());
      out = Value::mkint((!d.empty() && vfs_exists(d.c_str())) ? 1 : 0);
      return true;
    }
    if (name == "chr") {
      if (args.size() != 1) err("chr() takes 1 argument", line);
      long long v = intOf(args[0], line);
      char c = (char)(v & 0xFF);
      out = Value::mkstr(std::string(1, c));
      return true;
    }
    if (name == "join") {
      if (args.size() != 1 || args[0].t != Value::V_LIST || !args[0].list) err("join(list)", line);
      std::string r;
      for (auto &x : *args[0].list) r += toStr(x);
      if (r.size() > 24) pm_charge(p, r.size());
      out = Value::mkstr(r);
      return true;
    }
    if (name == "pack_u32") {
      if (args.size() != 1) err("pack_u32(n)", line);
      uint32_t v = (uint32_t)intOf(args[0], line);
      char b[4] = {(char)(v & 0xFF), (char)((v >> 8) & 0xFF), (char)((v >> 16) & 0xFF),
                   (char)((v >> 24) & 0xFF)};
      out = Value::mkstr(std::string(b, 4));
      return true;
    }
    if (name == "pack_i64") {
      if (args.size() != 1) err("pack_i64(n)", line);
      uint64_t v = (uint64_t)intOf(args[0], line);
      char b[8];
      for (int k = 0; k < 8; k++) b[k] = (char)((v >> (8 * k)) & 0xFF);
      out = Value::mkstr(std::string(b, 8));
      return true;
    }
    if (name == "pack_double") {
      if (args.size() != 1) err("pack_double(x)", line);
      double d = numOf(args[0], line);
      char b[8];
      memcpy(b, &d, 8);
      out = Value::mkstr(std::string(b, 8));
      return true;
    }
    if (name == "error") {
      std::string m = args.empty() ? std::string("error") : toStr(args[0]);
      err(m, line);
    }
    // ---- 标准库支撑内建（A:\MPYLIB 模块用；这些名字是全局内建，调用时优先于同名脚本函数）----
    if (name == "sqrt" || name == "exp" || name == "log" || name == "log10" || name == "sin" ||
        name == "cos" || name == "tan" || name == "asin" || name == "acos" || name == "atan" ||
        name == "floor" || name == "ceil" || name == "fabs" || name == "trunc") {
      if (args.size() != 1) err(name + "() takes 1 argument", line);
      double x = numOf(args[0], line);
      double r = 0;
      if (name == "sqrt")
        r = sqrt(x);
      else if (name == "exp")
        r = exp(x);
      else if (name == "log")
        r = log(x);
      else if (name == "log10")
        r = log10(x);
      else if (name == "sin")
        r = sin(x);
      else if (name == "cos")
        r = cos(x);
      else if (name == "tan")
        r = tan(x);
      else if (name == "asin")
        r = asin(x);
      else if (name == "acos")
        r = acos(x);
      else if (name == "atan")
        r = atan(x);
      else if (name == "floor")
        r = floor(x);
      else if (name == "ceil")
        r = ceil(x);
      else if (name == "fabs")
        r = fabs(x);
      else
        r = trunc(x);
      out = Value::mkdouble(r);
      return true;
    }
    if (name == "pow" || name == "fmod" || name == "atan2" || name == "copysign") {
      if (args.size() != 2) err(name + "() takes 2 arguments", line);
      double x = numOf(args[0], line), y = numOf(args[1], line);
      double r = 0;
      if (name == "pow")
        r = pow(x, y);
      else if (name == "fmod")
        r = fmod(x, y);
      else if (name == "atan2")
        r = atan2(x, y);
      else
        r = copysign(x, y);
      out = Value::mkdouble(r);
      return true;
    }
    if (name == "isfinite" || name == "isinf" || name == "isnan") {
      if (args.size() != 1) err(name + "() takes 1 argument", line);
      double x = numOf(args[0], line);
      bool r = name == "isfinite" ? (isfinite(x) != 0) : (name == "isinf" ? (isinf(x) != 0) : (isnan(x) != 0));
      out = Value::mkint(r ? 1 : 0);
      return true;
    }
    if (name == "ord") {
      if (args.size() != 1 || args[0].t != Value::V_STR || args[0].s.size() != 1)
        err("ord() expects a 1-character string", line);
      out = Value::mkint((long long)(unsigned char)args[0].s[0]);
      return true;
    }
    // time（供 time.py 模块包装；esp_timer 微秒计数为 64 位，ms 为整数毫秒）
    if (name == "ticks_ms") {
      if (!args.empty()) err("ticks_ms() takes 0 arguments", line);
      out = Value::mkint((long long)(esp_timer_get_time() / 1000));
      return true;
    }
    if (name == "ticks_us") {
      if (!args.empty()) err("ticks_us() takes 0 arguments", line);
      out = Value::mkint((long long)esp_timer_get_time());
      return true;
    }
    if (name == "ticks_add" || name == "ticks_diff") {
      if (args.size() != 2) err(name + "(a, b) takes 2 arguments", line);
      long long a = intOf(args[0], line), b = intOf(args[1], line);
      out = Value::mkint(name == "ticks_add" ? a + b : a - b);
      return true;
    }
    if (name == "sleep_ms") {
      if (args.size() != 1) err("sleep_ms(ms) takes 1 argument", line);
      long long ms = intOf(args[0], line);
      if (ms > 0) vTaskDelay(pdMS_TO_TICKS((uint32_t)ms));
      out = Value::none();
      return true;
    }
    if (name == "sleep_us") {
      if (args.size() != 1) err("sleep_us(us) takes 1 argument", line);
      long long us = intOf(args[0], line);
      if (us >= 2000)
        vTaskDelay(pdMS_TO_TICKS((uint32_t)(us / 1000)));
      else if (us > 0)
        delayMicroseconds((unsigned int)us);
      out = Value::none();
      return true;
    }
    if (name == "time") {
      if (!args.empty()) err("time() takes 0 arguments", line);
      out = Value::mkdouble((double)esp_timer_get_time() / 1000000.0);
      return true;
    }
    // random：urandom(n) → n 字节随机串（设备真随机源 esp_fill_random）
    if (name == "urandom") {
      if (args.size() != 1) err("urandom(n) takes 1 argument", line);
      long long n = intOf(args[0], line);
      if (n < 0 || n > 4096) err("urandom: bad size", line);
      std::string s((size_t)n, '\0');
      if (n > 0) esp_fill_random((void *)&s[0], (size_t)n);
      out = Value::mkstr(s);
      return true;
    }
    // os：文件系统操作（vfs 封装；返回 1/0 表示成功/失败）
    if (name == "listdir") {
      if (args.size() != 1 || args[0].t != Value::V_STR) err("listdir(path)", line);
      std::string d = args[0].s.empty() || args[0].s == "." ? std::string(vfs_cwd())
                                                             : vfs_resolve(args[0].s.c_str());
      if (d.empty()) err(std::string("OSError: ") + vfs_last_error(), line);
      Value l = Value::mklist();
      bool ok = vfs_list(
          d.c_str(),
          [](const char *nm, size_t, bool, void *ctx) {
            std::vector<Value> *v = (std::vector<Value> *)ctx;
            v->push_back(Value::mkstr(nm));
          },
          l.list.get());
      if (!ok) err("OSError: cannot list " + d, line);
      pm_charge(p, 32 + 8 * l.list->size());
      out = l;
      return true;
    }
    if (name == "remove") {
      if (args.size() != 1 || args[0].t != Value::V_STR) err("remove(path)", line);
      std::string d = vfs_resolve(args[0].s.c_str());
      bool ok = !d.empty() && vfs_remove(d.c_str());
      out = Value::mkint(ok ? 1 : 0);
      return true;
    }
    if (name == "rename") {
      if (args.size() != 2 || args[0].t != Value::V_STR || args[1].t != Value::V_STR)
        err("rename(old, new)", line);
      std::string a = vfs_resolve(args[0].s.c_str()), b = vfs_resolve(args[1].s.c_str());
      bool ok = !a.empty() && !b.empty() && vfs_rename(a.c_str(), b.c_str());
      out = Value::mkint(ok ? 1 : 0);
      return true;
    }
    if (name == "mkdir") {
      if (args.size() != 1 || args[0].t != Value::V_STR) err("mkdir(path)", line);
      std::string d = vfs_resolve(args[0].s.c_str());
      bool ok = !d.empty() && vfs_mkdir(d.c_str());
      out = Value::mkint(ok ? 1 : 0);
      return true;
    }
    if (name == "chdir") {
      if (args.size() != 1 || args[0].t != Value::V_STR) err("chdir(path)", line);
      bool ok = vfs_chdir(args[0].s.c_str());
      out = Value::mkint(ok ? 1 : 0);
      return true;
    }
    if (name == "getcwd") {
      out = Value::mkstr(vfs_cwd());
      return true;
    }
    if (name == "heap_free") {
      out = Value::mkint((long long)esp_get_free_heap_size());
      return true;
    }
    if (name == "heap_total") {
      out = Value::mkint((long long)heap_caps_get_total_size(MALLOC_CAP_DEFAULT));
      return true;
    }
    // 文本屏幕直写 + 键盘直读（贪吃蛇等交互脚本用；一切皆文件的 A:\dev\screen / console 仍可用）
    if (name == "getkey") {
      KeyEvent ev;
      memset(&ev, 0, sizeof(ev));
      if (!kbd_get(&ev, 0)) {
        out = Value::mkint(0);
        return true;
      }
      long long v = 0;
      if (ev.code == KC_CHAR)
        v = (long long)(unsigned char)ev.ch;
      else if (ev.code == KC_ENTER)
        v = 13;
      else if (ev.code == KC_BS)
        v = 8;
      else if (ev.code == KC_TAB)
        v = 9;
      else if (ev.code == KC_ESC)
        v = 27;
      else if (ev.code == KC_UP)
        v = 301;
      else if (ev.code == KC_DOWN)
        v = 302;
      else if (ev.code == KC_LEFT)
        v = 303;
      else if (ev.code == KC_RIGHT)
        v = 304;
      else if (ev.code >= KC_F1 && ev.code <= KC_F12)
        v = 310 + (ev.code - KC_F1);
      out = Value::mkint(v);
      return true;
    }
    if (name == "scr_cols") {
      out = Value::mkint(g_screen.cols());
      return true;
    }
    if (name == "scr_rows") {
      out = Value::mkint(g_screen.rows());
      return true;
    }
    if (name == "scr_clear") {
      int n = g_screen.cols() * g_screen.rows();
      TextCell *cells = g_screen.cells();
      for (int i = 0; i < n; i++) {
        cells[i].ch = ' ';
        cells[i].fg = 0xFFFF;
        cells[i].bg = 0;
      }
      out = Value::none();
      return true;
    }
    if (name == "scr_put") {
      if (args.size() != 5) err("scr_put(col,row,ch,fg,bg)", line);
      long long c = intOf(args[0], line), r = intOf(args[1], line);
      long long ch = intOf(args[2], line), fg = intOf(args[3], line), bg = intOf(args[4], line);
      if (c >= 0 && r >= 0 && c < g_screen.cols() && r < g_screen.rows()) {
        TextCell &t = g_screen.cells()[r * g_screen.cols() + c];
        t.ch = (uint16_t)ch;
        t.fg = (uint16_t)fg;
        t.bg = (uint16_t)bg;
      }
      out = Value::none();
      return true;
    }
    if (name == "scr_text") {
      if (args.size() != 5) err("scr_text(col,row,text,fg,bg)", line);
      long long c = intOf(args[0], line), r = intOf(args[1], line);
      std::string s = toStr(args[2]);
      long long fg = intOf(args[3], line), bg = intOf(args[4], line);
      for (size_t k = 0; k < s.size(); k++) {
        long long cc = c + (long long)k;
        if (cc >= 0 && r >= 0 && cc < g_screen.cols() && r < g_screen.rows()) {
          TextCell &t = g_screen.cells()[r * g_screen.cols() + cc];
          t.ch = (uint16_t)(unsigned char)s[k];
          t.fg = (uint16_t)fg;
          t.bg = (uint16_t)bg;
        }
      }
      out = Value::none();
      return true;
    }
    // 图形模式（帧缓冲 240x135 RGB565；display_mode=graph 或脚本里 gfx_mode(1)）
    if (name == "gfx_w") {
      out = Value::mkint(g_screen.width());
      return true;
    }
    if (name == "gfx_h") {
      out = Value::mkint(g_screen.height());
      return true;
    }
    if (name == "gfx_mode") {
      if (args.size() != 1) err("gfx_mode(mode)  0=text 1=graph", line);
      DisplayMode m = intOf(args[0], line) ? DM_GRAPH : DM_TEXT;
      g_screen.setMode(m);
      if (m == DM_GRAPH)
        g_screen.clearFb(0);
      else
        g_screen.commit();
      out = Value::mkint((long long)(int)m);
      return true;
    }
    if (name == "gfx_clear") {
      if (args.size() != 1) err("gfx_clear(color)", line);
      g_screen.clearFb((uint16_t)intOf(args[0], line));
      out = Value::none();
      return true;
    }
    if (name == "gfx_pixel") {
      if (args.size() != 3) err("gfx_pixel(x,y,color)", line);
      g_screen.drawPixel((int)intOf(args[0], line), (int)intOf(args[1], line),
                         (uint16_t)intOf(args[2], line));
      out = Value::none();
      return true;
    }
    if (name == "gfx_get") {
      if (args.size() != 2) err("gfx_get(x,y)", line);
      int gx = (int)intOf(args[0], line), gy = (int)intOf(args[1], line);
      if (gx < 0 || gy < 0 || gx >= g_screen.width() || gy >= g_screen.height()) {
        out = Value::mkint(0);
        return true;
      }
      out = Value::mkint((long long)g_screen.fb()[(size_t)gy * g_screen.width() + (size_t)gx]);
      return true;
    }
    if (name == "gfx_rect") {
      if (args.size() != 5) err("gfx_rect(x,y,w,h,color)", line);
      g_screen.fillRect((int)intOf(args[0], line), (int)intOf(args[1], line),
                        (int)intOf(args[2], line), (int)intOf(args[3], line),
                        (uint16_t)intOf(args[4], line));
      out = Value::none();
      return true;
    }
    if (name == "gfx_line") {
      if (args.size() != 5) err("gfx_line(x0,y0,x1,y1,color)", line);
      int x0 = (int)intOf(args[0], line), y0 = (int)intOf(args[1], line);
      int x1 = (int)intOf(args[2], line), y1 = (int)intOf(args[3], line);
      uint16_t c = (uint16_t)intOf(args[4], line);
      int dx = x1 - x0;
      if (dx < 0) dx = -dx;
      int dy = y1 - y0;
      if (dy < 0) dy = -dy;
      int sx = x0 < x1 ? 1 : -1;
      int sy = y0 < y1 ? 1 : -1;
      int ee = dx - dy;
      for (;;) {
        g_screen.drawPixel(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = ee * 2;
        if (e2 > -dy) {
          ee -= dy;
          x0 += sx;
        }
        if (e2 < dx) {
          ee += dx;
          y0 += sy;
        }
      }
      out = Value::none();
      return true;
    }
    if (name == "gfx_text") {
      if (args.size() != 5) err("gfx_text(x,y,text,fg,bg)", line);
      int gx = (int)intOf(args[0], line), gy = (int)intOf(args[1], line);
      std::string s = toStr(args[2]);
      uint16_t fg = (uint16_t)intOf(args[3], line), bg = (uint16_t)intOf(args[4], line);
      for (size_t k = 0; k < s.size(); k++)
        g_screen.drawGlyphPx(gx + (int)k * 8, gy, (uint8_t)(unsigned char)s[k], fg, bg);
      out = Value::none();
      return true;
    }
    if (name == "gfx_flush") {
      g_screen.flush();
      out = Value::none();
      return true;
    }
    if (name == "gfx_tex") {
      if (args.size() != 3) err("gfx_tex(w,h,data)", line);
      long long w = intOf(args[0], line), h = intOf(args[1], line);
      if (args[2].t != Value::V_STR) err("gfx_tex: data must be string", line);
      const std::string &d = args[2].s;
      if (w <= 0 || h <= 0 || w > 512 || h > 256 || d.size() < (size_t)w * (size_t)h * 2)
        err("gfx_tex: bad w/h/data size", line);
      s_gfx_tex_w = (int)w;
      s_gfx_tex_h = (int)h;
      s_gfx_tex.assign(d.data(), (size_t)w * (size_t)h * 2);
      s_gfx_tex_ver++;
      out = Value::none();
      return true;
    }
    if (name == "gfx_sphere") {
      if (args.size() != 4) err("gfx_sphere(cx,cy,r,rot)", line);
      if (s_gfx_tex_w <= 0 || s_gfx_tex_h <= 0)
        err("gfx_sphere: no texture (call gfx_tex(w,h,data) first)", line);
      int cx = (int)intOf(args[0], line), cy = (int)intOf(args[1], line);
      long long rl = intOf(args[2], line);
      if (rl <= 0 || rl > 240) err("gfx_sphere: bad radius", line);
      float rot = (float)numOf(args[3], line);
      int R = (int)rl;
      float rf = (float)R, R2 = rf * rf;
      const float kPi = 3.141592653589793f, kHalfPi = 1.570796326794897f,
                  kTwoPi = 6.283185307179586f;
      const int tw = s_gfx_tex_w, th = s_gfx_tex_h;
      const uint16_t *tex = (const uint16_t *)s_gfx_tex.data();
      const float lx = -0.42f, ly = -0.55f, lz = 0.72f;  // 左上前方光
      const float ct = 0.9393727f, st = 0.3428978f;      // 23 度轴倾角附近（0.35 rad）
      int x0 = cx - R, x1 = cx + R, y0 = cy - R, y1 = cy + R;
      if (x0 < 0) x0 = 0;
      if (y0 < 0) y0 = 0;
      if (x1 >= g_screen.width()) x1 = g_screen.width() - 1;
      if (y1 >= g_screen.height()) y1 = g_screen.height() - 1;
      if (x1 < x0 || y1 < y0) {
        out = Value::mkint(0);
        return true;
      }
      int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
      size_t np = (size_t)bw * (size_t)bh;
      bool cacheOk = s_sph_ver == s_gfx_tex_ver && s_sph_cx == cx && s_sph_cy == cy &&
                     s_sph_r == R && s_sph_tw == tw && s_sph_th == th &&
                     s_sph_idx.size() == np && s_sph_shade.size() == np;
      if (!cacheOk) {
        // 建逐像素缓存（球面坐标/光照与旋转无关，只建一次）；堆不够/最大连续块不够就退回逐像素直算
        if (esp_get_free_heap_size() >= np * 3 + 16384 &&
            heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT) >= np * 2 + 8192) {
          s_sph_idx.assign(np, 0xFFFF);
          s_sph_shade.assign(np, 0);
          for (int y = y0; y <= y1; y++) {
            float dy = (float)(y - cy);
            for (int x = x0; x <= x1; x++) {
              float dx = (float)(x - cx);
              float d2 = dx * dx + dy * dy;
              if (d2 > R2) continue;
              float nz = sqrtf(R2 - d2) / rf;
              float nx = dx / rf, ny = dy / rf;
              float ny2 = ny * ct + nz * st;
              float nz2 = nz * ct - ny * st;
              if (ny2 > 1.0f) ny2 = 1.0f;
              if (ny2 < -1.0f) ny2 = -1.0f;
              float lat = asinf(ny2);
              float lon = atan2f(nx, nz2);
              if (lon < 0.0f) lon += kTwoPi;
              int tx0 = (int)(lon / kTwoPi * (float)tw);
              if (tx0 < 0) tx0 = 0;
              if (tx0 >= tw) tx0 = tw - 1;
              float v = 1.0f - (lat + kHalfPi) / kPi;
              int ty = (int)(v * (float)th);
              if (ty < 0) ty = 0;
              if (ty >= th) ty = th - 1;
              float ndl = nx * lx + ny * ly + nz * lz;
              if (ndl < 0.0f) ndl = 0.0f;
              float sh = 0.22f + 0.9f * ndl;
              int s8 = (int)(sh * 255.0f + 0.5f);
              if (s8 > 255) s8 = 255;
              size_t p = (size_t)(y - y0) * (size_t)bw + (size_t)(x - x0);
              s_sph_idx[p] = (uint16_t)(ty * tw + tx0);
              s_sph_shade[p] = (uint8_t)s8;
            }
          }
          s_sph_cx = cx;
          s_sph_cy = cy;
          s_sph_r = R;
          s_sph_tw = tw;
          s_sph_th = th;
          s_sph_ver = s_gfx_tex_ver;
          cacheOk = true;
        }
      }
      long long cnt = 0;
      if (cacheOk) {
        // 旋转 = 经度平移 k 个纹理列
        int k = (int)((long long)(rot / kTwoPi * (float)tw) % tw);
        if (k < 0) k += tw;
        for (int y = 0; y < bh; y++) {
          uint16_t *frow = g_screen.fb() + (size_t)(y0 + y) * g_screen.width() + (size_t)x0;
          const uint16_t *irow = &s_sph_idx[(size_t)y * (size_t)bw];
          const uint8_t *srow = &s_sph_shade[(size_t)y * (size_t)bw];
          for (int x = 0; x < bw; x++) {
            uint16_t e = irow[x];
            if (e == 0xFFFF) continue;
            int ty = e / tw;
            int tx = (int)(e - ty * tw) + k;
            if (tx >= tw) tx -= tw;
            uint16_t c = tex[ty * tw + tx];
            int s8 = srow[x];
            int r5 = (((c >> 11) & 31) * s8) >> 8;
            int g6 = (((c >> 5) & 63) * s8) >> 8;
            int b5 = ((c & 31) * s8) >> 8;
            frow[x] = (uint16_t)((r5 << 11) | (g6 << 5) | b5);
            cnt++;
          }
        }
      } else {
        // 无缓存兜底：逐像素直算
        for (int y = y0; y <= y1; y++) {
          float dy = (float)(y - cy);
          for (int x = x0; x <= x1; x++) {
            float dx = (float)(x - cx);
            float d2 = dx * dx + dy * dy;
            if (d2 > R2) continue;
            float nz = sqrtf(R2 - d2) / rf;
            float nx = dx / rf, ny = dy / rf;
            float ny2 = ny * ct + nz * st;
            float nz2 = nz * ct - ny * st;
            if (ny2 > 1.0f) ny2 = 1.0f;
            if (ny2 < -1.0f) ny2 = -1.0f;
            float lat = asinf(ny2);
            float lon = atan2f(nx, nz2) + rot;
            while (lon < 0.0f) lon += kTwoPi;
            while (lon >= kTwoPi) lon -= kTwoPi;
            int tx = (int)(lon / kTwoPi * (float)tw);
            if (tx < 0) tx = 0;
            if (tx >= tw) tx = tw - 1;
            float v = 1.0f - (lat + kHalfPi) / kPi;
            int ty = (int)(v * (float)th);
            if (ty < 0) ty = 0;
            if (ty >= th) ty = th - 1;
            uint16_t c = tex[ty * tw + tx];
            float ndl = nx * lx + ny * ly + nz * lz;
            if (ndl < 0.0f) ndl = 0.0f;
            float sh = 0.22f + 0.9f * ndl;
            int r5 = (int)(((c >> 11) & 31) * sh);
            int g6 = (int)(((c >> 5) & 63) * sh);
            int b5 = (int)((c & 31) * sh);
            if (r5 > 31) r5 = 31;
            if (g6 > 63) g6 = 63;
            if (b5 > 31) b5 = 31;
            g_screen.drawPixel(x, y, (uint16_t)((r5 << 11) | (g6 << 5) | b5));
            cnt++;
          }
        }
      }
      out = Value::mkint(cnt);
      return true;
    }
    if (name == "gfx_maze_map") {
      if (args.size() != 3) err("gfx_maze_map(map,w,h)", line);
      if (args[0].t != Value::V_STR) err("gfx_maze_map: map must be string", line);
      long long w = intOf(args[1], line), h = intOf(args[2], line);
      if (w <= 0 || h <= 0 || w > 200 || h > 200 ||
          args[0].s.size() < (size_t)w * (size_t)h)
        err("gfx_maze_map: bad w/h/map size", line);
      s_maze_mw = (int)w;
      s_maze_mh = (int)h;
      s_maze_map.assign(args[0].s.data(), (size_t)w * (size_t)h);
      out = Value::mkint(1);
      return true;
    }
    if (name == "gfx_maze") {
      if (args.size() != 4) err("gfx_maze(cx,cy,ang,pitch)", line);
      if (s_maze_mw <= 0 || s_maze_map.empty())
        err("gfx_maze: no maze (call gfx_maze_map(map,w,h) first)", line);
      float cx = (float)numOf(args[0], line), cy = (float)numOf(args[1], line);
      float ang = (float)numOf(args[2], line);
      float pitch = (float)numOf(args[3], line);
      long long n = mazeRender(cx, cy, ang, pitch);
      if (n < 0) err("gfx_maze: render failed", line);
      out = Value::mkint(n);
      return true;
    }
    if (name == "spr_tex") {
      if (args.size() != 4) err("spr_tex(id,w,h,data)", line);
      long long id = intOf(args[0], line);
      long long w = intOf(args[1], line), h = intOf(args[2], line);
      if (id < 0 || id >= GFX_MAX_SPR) err("spr_tex: id out of range 0..7", line);
      if (args[3].t != Value::V_STR) err("spr_tex: data must be string", line);
      const std::string &d = args[3].s;
      if (w <= 0 || h <= 0 || w > 64 || h > 64 || d.size() < (size_t)w * (size_t)h * 2)
        err("spr_tex: bad w/h/data size (w,h <= 64)", line);
      s_spr_tex[id].resize((size_t)w * (size_t)h);
      memcpy(s_spr_tex[id].data(), d.data(), (size_t)w * (size_t)h * 2);
      s_spr_w[id] = (int)w;
      s_spr_h[id] = (int)h;
      out = Value::mkint(1);
      return true;
    }
    if (name == "gfx_billboard") {
      if (args.size() != 5) err("gfx_billboard(id,wx,wy,h,yoff)", line);
      if (!s_cam_valid) err("gfx_billboard: call gfx_maze first", line);
      long long id = intOf(args[0], line);
      float wx = (float)numOf(args[1], line), wy = (float)numOf(args[2], line);
      float hw = (float)numOf(args[3], line);
      float yo = (float)numOf(args[4], line);
      long long n = spriteRender((int)id, wx, wy, hw, yo);
      if (n < 0) err("gfx_billboard: sprite not defined (call spr_tex first)", line);
      out = Value::mkint(n);
      return true;
    }
    if (name == "gfx_cell") {
      if (args.size() != 2) err("gfx_cell(x,y)", line);
      if (s_maze_mw <= 0 || s_maze_map.empty()) err("gfx_cell: no maze (call gfx_maze_map first)", line);
      int ix = (int)floorf((float)numOf(args[0], line));
      int iy = (int)floorf((float)numOf(args[1], line));
      out = Value::mkint(mazeIsWallCell(ix, iy) ? 1 : 0);
      return true;
    }
    if (name == "gfx_los") {
      if (args.size() != 4) err("gfx_los(x0,y0,x1,y1)", line);
      if (s_maze_mw <= 0 || s_maze_map.empty()) err("gfx_los: no maze (call gfx_maze_map first)", line);
      float x0 = (float)numOf(args[0], line), y0 = (float)numOf(args[1], line);
      float x1 = (float)numOf(args[2], line), y1 = (float)numOf(args[3], line);
      out = Value::mkint(mazeLos(x0, y0, x1, y1) ? 1 : 0);
      return true;
    }
    if (name == "gfx_walk") {
      if (args.size() < 2 || args.size() > 3) err("gfx_walk(x,y[,r])", line);
      if (s_maze_mw <= 0 || s_maze_map.empty()) err("gfx_walk: no maze (call gfx_maze_map first)", line);
      float wx = (float)numOf(args[0], line), wy = (float)numOf(args[1], line);
      float r = (args.size() == 3) ? (float)numOf(args[2], line) : 0.24f;
      out = Value::mkint(mazeWalk(wx, wy, r) ? 1 : 0);
      return true;
    }
    if (name == "beep") {
      if (args.size() != 2) err("beep(freq,ms)", line);
      long long f = intOf(args[0], line), ms = intOf(args[1], line);
      sound_beep((int)f, (int)ms);
      out = Value::mkint(sound_volume());
      return true;
    }
    if (name == "volume") {
      out = Value::mkint(sound_volume());
      return true;
    }
    if (name == "keydown") {
      if (args.size() != 1) err("keydown(code)", line);
      out = Value::mkint(kbd_down((int)intOf(args[0], line)) ? 1 : 0);
      return true;
    }
    if (name == "scr_flush") {
      if (g_screen.mode() == DM_TEXT) {
        g_screen.commit();
      } else {
        int cols = g_screen.cols(), rows = g_screen.rows();
        TextCell *cells = g_screen.cells();
        for (int i = 0; i < cols * rows; i++) {
          TextCell &t = cells[i];
          g_screen.putCell(i % cols, i / cols, t.ch, t.fg, t.bg);
        }
        g_screen.flush();
      }
      out = Value::none();
      return true;
    }
    return false;
  }

  static std::string readLineEcho() {
    std::string line;
    for (;;) {
      KeyEvent ev;
      if (!kbd_get(&ev, 50)) {
        vTaskDelay(pdMS_TO_TICKS(1));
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
    return line;
  }

  Flow execBlock(const std::vector<SP> &body, Scope *sc) {
    for (auto &s : body) {
      Flow f = exec(s, sc);
      if (f.kind != 0) return f;
    }
    return Flow::normal();
  }

  Flow exec(SP s, Scope *sc) {
    if (!s) return Flow::normal();
    proc_check_kill(p);
    lineNo = s->line;
    switch (s->kind) {
      case Stmt::S_PASS:
        return Flow::normal();
      case Stmt::S_EXPR:
        eval(s->expr, sc);
        return Flow::normal();
      case Stmt::S_ASSIGN: {
        Value v = eval(s->value, sc);
        if (s->expr->kind == Expr::E_IDENT) {
          sc->set(s->expr->sval, v);
        } else {
          Value obj = eval(s->expr->a, sc);
          Value idx = eval(s->expr->b, sc);
          long long i = intOf(idx, s->line);
          if (obj.t == Value::V_LIST && obj.list) {
            long long n = (long long)obj.list->size();
            if (i < 0) i += n;
            if (i < 0 || i >= n) err("IndexError: list assignment out of range", s->line);
            (*obj.list)[i] = v;
          } else {
            err("cannot assign to index", s->line);
          }
        }
        return Flow::normal();
      }
      case Stmt::S_AUG: {
        Value cur;
        if (s->expr->kind == Expr::E_IDENT) {
          Value *v = sc->find(s->expr->sval);
          if (!v) err("NameError: " + s->expr->sval + " is not defined", s->line);
          cur = *v;
        } else {
          Value obj = eval(s->expr->a, sc);
          Value idx = eval(s->expr->b, sc);
          long long i = intOf(idx, s->line);
          if (obj.t == Value::V_LIST && obj.list) {
            long long n = (long long)obj.list->size();
            if (i < 0) i += n;
            if (i < 0 || i >= n) err("IndexError: list index out of range", s->line);
            cur = (*obj.list)[i];
          } else {
            err("cannot assign to index", s->line);
          }
        }
        Value rhs = eval(s->value, sc);
        Value nv = applyBin(s->op, cur, rhs, s->line);
        if (s->expr->kind == Expr::E_IDENT) {
          sc->set(s->expr->sval, nv);
        } else {
          Value obj = eval(s->expr->a, sc);
          Value idx = eval(s->expr->b, sc);
          long long i = intOf(idx, s->line);
          if (obj.t == Value::V_LIST && obj.list) {
            long long n = (long long)obj.list->size();
            if (i < 0) i += n;
            (*obj.list)[i] = nv;
          } else {
            err("cannot assign to index", s->line);
          }
        }
        return Flow::normal();
      }
      case Stmt::S_IF: {
        if (truthy(eval(s->expr, sc))) return execBlock(s->body, sc);
        if (!s->orelse.empty()) return execBlock(s->orelse, sc);
        return Flow::normal();
      }
      case Stmt::S_WHILE: {
        while (truthy(eval(s->expr, sc))) {
          proc_check_kill(p);
          Flow f = execBlock(s->body, sc);
          if (f.kind == 1) break;
          if (f.kind == 2) continue;
          if (f.kind == 3) return f;
        }
        return Flow::normal();
      }
      case Stmt::S_FOR: {
        Value iter = eval(s->expr, sc);
        if (iter.t == Value::V_LIST) {
          if (!iter.list) return Flow::normal();
          // 复制一份元素，避免迭代时修改
          std::vector<Value> items = *iter.list;
          for (auto &item : items) {
            proc_check_kill(p);
            sc->set(s->op, item);
            Flow f = execBlock(s->body, sc);
            if (f.kind == 1) break;
            if (f.kind == 2) continue;
            if (f.kind == 3) return f;
          }
          return Flow::normal();
        }
        if (iter.t == Value::V_STR) {
          for (char c : iter.s) {
            proc_check_kill(p);
            sc->set(s->op, Value::mkstr(std::string(1, c)));
            Flow f = execBlock(s->body, sc);
            if (f.kind == 1) break;
            if (f.kind == 2) continue;
            if (f.kind == 3) return f;
          }
          return Flow::normal();
        }
        if (iter.t == Value::V_RANGE) {
          if (iter.rg.r3 == 0) return Flow::normal();
          for (long long v = iter.rg.r1; (iter.rg.r3 > 0) ? (v < iter.rg.r2) : (v > iter.rg.r2); v += iter.rg.r3) {
            proc_check_kill(p);
            sc->set(s->op, Value::mkint(v));
            Flow f = execBlock(s->body, sc);
            if (f.kind == 1) break;
            if (f.kind == 2) continue;
            if (f.kind == 3) return f;
          }
          return Flow::normal();
        }
        err("for loop can only iterate range/list/str", s->line);
      }
      case Stmt::S_DEF: {
        PyFunc fn;
        fn.params = s->params;
        fn.body = s->body;
        fn.defaults = s->paramDefaults;
        fn.globals = defScope ? defScope : &globals;
        fn.funcMap = curFuncs ? curFuncs : &funcs;
        (*fn.funcMap)[s->op] = fn;
        return Flow::normal();
      }
      case Stmt::S_IMPORT: {
        for (size_t k = 0; k < s->impNames.size(); k++) {
          loadModule(s->impNames[k], s->line);
          std::string bind = s->impAs[k].empty() ? s->impNames[k] : s->impAs[k];
          sc->set(bind, Value::mkmod(s->impNames[k]));
        }
        return Flow::normal();
      }
      case Stmt::S_FROM: {
        std::shared_ptr<PyModule> m = loadModule(s->op, s->line);
        std::map<std::string, PyFunc> *fm = curFuncs ? curFuncs : &funcs;
        for (size_t k = 0; k < s->impNames.size(); k++) {
          const std::string &nm = s->impNames[k];
          if (nm == "*") {
            for (auto &kv : m->funcs) (*fm)[kv.first] = kv.second;
            if (m->globals)
              for (auto &kv : m->globals->vars) sc->set(kv.first, kv.second);
            continue;
          }
          std::string bind = s->impAs[k].empty() ? nm : s->impAs[k];
          auto fi = m->funcs.find(nm);
          if (fi != m->funcs.end()) {
            (*fm)[bind] = fi->second;
            continue;
          }
          Value *v = m->globals ? m->globals->find(nm) : nullptr;
          if (v) {
            sc->set(bind, *v);
            continue;
          }
          err("ImportError: cannot import name '" + nm + "' from '" + s->op + "'", s->line);
        }
        return Flow::normal();
      }
      case Stmt::S_RETURN: {
        Value v = s->expr ? eval(s->expr, sc) : Value::none();
        return Flow::ret(v);
      }
      case Stmt::S_BREAK: {
        Flow f;
        f.kind = 1;
        return f;
      }
      case Stmt::S_CONTINUE: {
        Flow f;
        f.kind = 2;
        return f;
      }
    }
    return Flow::normal();
  }
};

// ---------------------------------------------------------------------------
// MiniPython 预编译字节码（MINIPYB1）执行器
//   PC 端工具 tools/pycomp.py 把 MiniPython 源码编译成字节码（见 tools/MINIPYB1_SPEC.md），
//   设备端直接执行，避免在 512KB SRAM 上解析/存储整份脚本的 token 与 AST。
// ---------------------------------------------------------------------------
static void setupArgv(Interp &in, ScriptArg *arg) {
  Value av = Value::mklist();
  av.list->push_back(Value::mkstr(arg->path));
  const std::string &rest = arg->args;
  size_t i = 0;
  while (i < rest.size()) {
    while (i < rest.size() && (rest[i] == ' ' || rest[i] == '\t')) i++;
    size_t st = i;
    while (i < rest.size() && rest[i] != ' ' && rest[i] != '\t') i++;
    if (i > st) av.list->push_back(Value::mkstr(rest.substr(st, i - st)));
  }
  in.globals.setLocal("ARGV", av);
}

struct PybFunc {
  uint32_t entry;
  uint32_t nParams;
  uint32_t nLocals;
  uint32_t nameIdx;
};

static int run_pyb(Proc *p, const std::string &data, Interp &in) {
  if (data.compare(0, 8, "MINIPYB1") != 0) throw PyError{"bad bytecode magic", 0};
  size_t pos = 0;
  bool dataFound = false;
  while (pos < data.size()) {
    size_t nl = data.find('\n', pos);
    if (nl == std::string::npos) throw PyError{"bad bytecode header", 0};
    std::string line = data.substr(pos, nl - pos);
    pos = nl + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line == "DATA") {
      dataFound = true;
      break;
    }
  }
  if (!dataFound) throw PyError{"bytecode header missing DATA", 0};

  auto rdU32 = [&]() -> uint32_t {
    if (pos + 4 > data.size()) throw PyError{"truncated bytecode", 0};
    uint32_t v = (uint32_t)(unsigned char)data[pos] | ((uint32_t)(unsigned char)data[pos + 1] << 8) |
                 ((uint32_t)(unsigned char)data[pos + 2] << 16) |
                 ((uint32_t)(unsigned char)data[pos + 3] << 24);
    pos += 4;
    return v;
  };

  uint32_t nStr = rdU32();
  if (nStr > 65536) throw PyError{"too many bytecode strings", 0};
  struct SRef {
    size_t off;
    uint32_t len;
  };
  std::vector<SRef> strs(nStr);
  for (uint32_t i = 0; i < nStr; i++) {
    uint32_t len = rdU32();
    if (pos + len > data.size()) throw PyError{"truncated bytecode strings", 0};
    strs[i].off = pos;
    strs[i].len = len;
    pos += len;
  }
  auto getStr = [&](uint32_t idx) -> std::string {
    if (idx >= strs.size()) throw PyError{"bad bytecode string index", 0};
    return data.substr(strs[idx].off, strs[idx].len);
  };
  uint32_t nGlob = rdU32();
  if (nGlob > 8192) throw PyError{"too many bytecode globals", 0};
  uint32_t nFunc = rdU32();
  if (nFunc > 2048) throw PyError{"too many bytecode functions", 0};
  std::vector<PybFunc> funcs(nFunc);
  for (uint32_t i = 0; i < nFunc; i++) {
    funcs[i].entry = rdU32();
    funcs[i].nParams = rdU32();
    funcs[i].nLocals = rdU32();
    uint32_t nameOff = rdU32();
    (void)rdU32();  // nameLen（仅调试用）
    funcs[i].nameIdx = nameOff;
  }
  uint32_t codeLen = rdU32();
  if (pos + codeLen > data.size()) throw PyError{"truncated bytecode code", 0};
  const unsigned char *code = (const unsigned char *)data.data() + pos;

  std::vector<Value> globals(nGlob, Value::none());
  // pycomp 约定：全局槽 0 恒为 ARGV（setupArgv 已放进 in.globals["ARGV"]）
  if (nGlob > 0) {
    Value *av = in.globals.find("ARGV");
    if (av) globals[0] = *av;
  }
  struct Frame {
    uint32_t retPC;
    std::vector<Value> locals;
  };
  std::vector<Frame> frames;
  std::vector<Value> stack;
  uint32_t pc = 0;

  auto pop = [&]() -> Value {
    if (stack.empty()) throw PyError{"bytecode stack underflow", 0};
    Value v = stack.back();
    stack.pop_back();
    return v;
  };
  auto push = [&](const Value &v) { stack.push_back(v); };
  auto rU8 = [&]() -> uint8_t {
    if (pc >= codeLen) throw PyError{"bytecode pc out of range", 0};
    return code[pc++];
  };
  auto rU16 = [&]() -> uint16_t {
    if (pc + 2 > codeLen) throw PyError{"truncated bytecode", 0};
    uint16_t v = (uint16_t)code[pc] | ((uint16_t)code[pc + 1] << 8);
    pc += 2;
    return v;
  };
  auto rU32c = [&]() -> uint32_t {
    if (pc + 4 > codeLen) throw PyError{"truncated bytecode", 0};
    uint32_t v = (uint32_t)code[pc] | ((uint32_t)code[pc + 1] << 8) |
                 ((uint32_t)code[pc + 2] << 16) | ((uint32_t)code[pc + 3] << 24);
    pc += 4;
    return v;
  };
  auto rI64 = [&]() -> int64_t {
    if (pc + 8 > codeLen) throw PyError{"truncated bytecode", 0};
    uint64_t u = 0;
    for (int i = 0; i < 8; i++) u |= ((uint64_t)code[pc + i]) << (8 * i);
    pc += 8;
    return (int64_t)u;
  };
  auto rDbl = [&]() -> double {
    if (pc + 8 > codeLen) throw PyError{"truncated bytecode", 0};
    uint64_t u = 0;
    for (int i = 0; i < 8; i++) u |= ((uint64_t)code[pc + i]) << (8 * i);
    pc += 8;
    double d;
    memcpy(&d, &u, 8);
    return d;
  };
  auto jumpTo = [&](uint32_t t) {
    if (t > codeLen) throw PyError{"bad jump target", 0};
    pc = t;
  };

  static const char *bops[] = {"+", "-", "*",  "/",  "//", "%",  "==",
                               "!=", "<", ">", "<=", ">=", "in", "**"};

  for (;;) {
    proc_check_kill(p);
    if (pc >= codeLen) break;
    uint8_t op = rU8();
    switch (op) {
      case 1:  // HALT
        return 0;
      case 2:  // PUSH_NONE
        push(Value::none());
        break;
      case 3: {  // PUSH_I8
        int8_t v = (int8_t)rU8();
        push(Value::mkint(v));
        break;
      }
      case 4: {  // PUSH_I16
        int16_t v = (int16_t)rU16();
        push(Value::mkint(v));
        break;
      }
      case 5: {  // PUSH_I64
        int64_t v = rI64();
        push(Value::mkint((long long)v));
        break;
      }
      case 6: {  // PUSH_DBL
        double d = rDbl();
        push(Value::mkdouble(d));
        break;
      }
      case 7: {  // PUSH_STR
        uint16_t idx = rU16();
        std::string s = getStr(idx);
        if (s.size() > 24) pm_charge(p, s.size());
        push(Value::mkstr(s));
        break;
      }
      case 8: {  // LOAD_LOCAL
        uint16_t s = rU16();
        if (frames.empty() || s >= frames.back().locals.size())
          throw PyError{"bad local slot", 0};
        push(frames.back().locals[s]);
        break;
      }
      case 9: {  // STORE_LOCAL
        uint16_t s = rU16();
        if (frames.empty() || s >= frames.back().locals.size())
          throw PyError{"bad local slot", 0};
        frames.back().locals[s] = pop();
        break;
      }
      case 10: {  // LOAD_GLOBAL
        uint16_t s = rU16();
        if (s >= globals.size()) throw PyError{"bad global slot", 0};
        push(globals[s]);
        break;
      }
      case 11: {  // STORE_GLOBAL
        uint16_t s = rU16();
        if (s >= globals.size()) throw PyError{"bad global slot", 0};
        globals[s] = pop();
        break;
      }
      case 12: {  // MK_LIST
        uint16_t n = rU16();
        Value l = Value::mklist();
        for (uint16_t k = 0; k < n; k++) l.list->push_back(Value::none());
        for (uint16_t k = n; k > 0; k--) (*l.list)[k - 1] = pop();
        pm_charge(p, 32 + 8 * (size_t)n);
        push(l);
        break;
      }
      case 13: {  // GET_INDEX
        Value idx = pop();
        Value obj = pop();
        long long i = in.intOf(idx, 0);
        if (obj.t == Value::V_LIST) {
          if (!obj.list) throw PyError{"bad list", 0};
          long long n = (long long)obj.list->size();
          if (i < 0) i += n;
          if (i < 0 || i >= n) throw PyError{"IndexError: list index out of range", 0};
          push((*obj.list)[(size_t)i]);
        } else if (obj.t == Value::V_STR) {
          long long n = (long long)obj.s.size();
          if (i < 0) i += n;
          if (i < 0 || i >= n) throw PyError{"IndexError: string index out of range", 0};
          push(Value::mkstr(std::string(1, obj.s[(size_t)i])));
        } else {
          throw PyError{"object is not subscriptable", 0};
        }
        break;
      }
      case 14: {  // SET_INDEX
        Value val = pop();
        Value idx = pop();
        Value obj = pop();
        if (obj.t != Value::V_LIST || !obj.list) throw PyError{"object is not subscriptable", 0};
        long long i = in.intOf(idx, 0);
        long long n = (long long)obj.list->size();
        if (i < 0) i += n;
        if (i < 0 || i >= n) throw PyError{"IndexError: list index out of range", 0};
        (*obj.list)[(size_t)i] = val;
        break;
      }
      case 15: {  // BIN
        uint8_t bop = rU8();
        if (bop >= 14) throw PyError{"bad BIN op", 0};
        Value b = pop();
        Value a = pop();
        push(in.applyBin(bops[bop], a, b, 0));
        break;
      }
      case 16: {  // UNARY
        uint8_t uop = rU8();
        Value a = pop();
        if (uop == 0) {
          if (a.t == Value::V_INT)
            push(Value::mkint(-a.i));
          else if (a.t == Value::V_DOUBLE)
            push(Value::mkdouble(-a.d));
          else
            throw PyError{"unsupported unary '-' operand", 0};
        } else if (uop == 1) {
          push(a);
        } else if (uop == 2) {
          push(Value::mkint(in.truthy(a) ? 0 : 1));
        } else {
          throw PyError{"bad UNARY op", 0};
        }
        break;
      }
      case 17: {  // JUMP
        jumpTo(rU32c());
        break;
      }
      case 18: {  // JMP_IF_FALSE
        uint32_t t = rU32c();
        Value v = pop();
        if (!in.truthy(v)) jumpTo(t);
        break;
      }
      case 19: {  // JMP_IF_TRUE
        uint32_t t = rU32c();
        Value v = pop();
        if (in.truthy(v)) jumpTo(t);
        break;
      }
      case 20: {  // TO_BOOL
        Value v = pop();
        push(Value::mkint(in.truthy(v) ? 1 : 0));
        break;
      }
      case 21: {  // CALL_FUNC
        uint16_t fid = rU16();
        uint8_t argc = rU8();
        if (fid >= funcs.size()) throw PyError{"bad function id", 0};
        PybFunc &fn = funcs[fid];
        if ((uint32_t)argc != fn.nParams)
          throw PyError{"TypeError: wrong number of arguments", 0};
        std::vector<Value> args(argc);
        for (int k = (int)argc - 1; k >= 0; k--) args[k] = pop();
        if (in.depth >= 64) throw PyError{"RecursionError: too deep", 0};
        in.depth++;
        pm_charge(p, 128);
        Frame f;
        f.retPC = pc;
        uint32_t nl = fn.nLocals < fn.nParams ? fn.nParams : fn.nLocals;
        f.locals.assign(nl, Value::none());
        for (uint32_t k = 0; k < fn.nParams; k++) f.locals[k] = args[k];
        frames.push_back(std::move(f));
        if (fn.entry > codeLen) throw PyError{"bad function entry", 0};
        pc = fn.entry;
        break;
      }
      case 22: {  // CALL_BUILTIN
        uint16_t ni = rU16();
        uint8_t argc = rU8();
        std::string name = getStr(ni);
        std::vector<Value> args(argc);
        for (int k = (int)argc - 1; k >= 0; k--) args[k] = pop();
        Value out;
        if (!in.callBuiltin(name, args, 0, out))
          throw PyError{"NameError: function '" + name + "' is not defined", 0};
        push(out);
        break;
      }
      case 23: {  // METHOD
        uint8_t mid = rU8();
        uint8_t argc = rU8();
        if (mid >= 20) throw PyError{"bad method id", 0};
        std::vector<Value> args(argc);
        for (int k = (int)argc - 1; k >= 0; k--) args[k] = pop();
        Value obj = pop();
        push(in.pybMethod(obj, (int)mid, args));
        break;
      }
      case 24: {  // RETURN
        Value v = pop();
        if (frames.empty()) return 0;
        Frame f = std::move(frames.back());
        frames.pop_back();
        if (in.depth > 0) in.depth--;
        pm_uncharge(p, 128);
        jumpTo(f.retPC);
        push(v);
        break;
      }
      case 25: {  // GET_ITER
        Value v = pop();
        Value it;
        it.t = Value::V_ITER;
        if (v.t == Value::V_LIST) {
          it.sub = 0;
          it.list = std::make_shared<std::vector<Value>>();
          if (v.list) it.list->insert(it.list->end(), v.list->begin(), v.list->end());
          it.rg.r1 = 0;
        } else if (v.t == Value::V_STR) {
          it.sub = 1;
          it.s = v.s;
          it.rg.r1 = 0;
        } else if (v.t == Value::V_RANGE) {
          it.sub = 2;
          it.rg.r1 = v.rg.r1;
          it.rg.r2 = v.rg.r2;
          it.rg.r3 = v.rg.r3;
        } else {
          throw PyError{"for loop can only iterate range/list/str", 0};
        }
        push(it);
        break;
      }
      case 26: {  // ITER_NEXT
        uint32_t endTarget = rU32c();
        if (endTarget > codeLen) throw PyError{"bad jump target", 0};
        if (stack.empty() || stack.back().t != Value::V_ITER) throw PyError{"bad iterator", 0};
        Value &it = stack.back();
        if (it.sub == 0) {
          if (!it.list || it.rg.r1 >= (long long)it.list->size()) {
            stack.pop_back();
            pc = endTarget;
          } else {
            Value v = (*it.list)[(size_t)it.rg.r1];
            it.rg.r1++;
            push(v);
          }
        } else if (it.sub == 1) {
          if (it.rg.r1 >= (long long)it.s.size()) {
            stack.pop_back();
            pc = endTarget;
          } else {
            std::string ch(1, it.s[(size_t)it.rg.r1]);
            it.rg.r1++;
            push(Value::mkstr(ch));
          }
        } else {
          if ((it.rg.r3 > 0 && it.rg.r1 >= it.rg.r2) || (it.rg.r3 < 0 && it.rg.r1 <= it.rg.r2)) {
            stack.pop_back();
            pc = endTarget;
          } else {
            long long cur = it.rg.r1;
            it.rg.r1 += it.rg.r3;
            push(Value::mkint(cur));
          }
        }
        break;
      }
      case 27: {  // DUP
        if (stack.empty()) throw PyError{"bytecode stack underflow", 0};
        Value v = stack.back();
        push(v);
        break;
      }
      case 28:  // POP
        (void)pop();
        break;
      default:
        throw PyError{"bad bytecode opcode", 0};
    }
    if (stack.size() > 500) throw PyError{"bytecode stack overflow", 0};
    // 长编译不能饿死 idle 任务（否则任务看门狗 5s 触发）：每 8192 条指令让出 1 tick
    static uint32_t wdtCnt = 0;
    if ((++wdtCnt & 0x1FFF) == 0) vTaskDelay(pdMS_TO_TICKS(1));
  }
  return 0;
}

// ===========================================================================
// REPL（交互式 MiniPython 终端）：`REPL` 命令 / PYEDIT 的 Ctrl+T 终端
//   >>> 提示一行一条语句（纯表达式会直接打印结果）；以 ':' 或 '\' 结尾的行
//   进入续行（... 提示，空行结束）。Ctrl+C 取消当前行，Ctrl+D 退出。
//   变量 / 函数 / import 的模块都留在同一个 Interp 里（跨行持久）。
// ===========================================================================
static std::vector<std::string> s_replHist;

// 读一行（回显 / 退格 / 上下历史）。返回 1=有行 2=EOF(Ctrl+D) 0=Ctrl+C 取消
static int replReadLine(Proc *p, std::string &out) {
  out.clear();
  int hpos = (int)s_replHist.size();
  for (;;) {
    proc_check_kill(p);
    KeyEvent ev;
    if (!kbd_get(&ev, 50)) {
      vTaskDelay(1);
      continue;
    }
    if (ev.code == KC_CHAR) {
      if (ev.mods & KM_CTRL) {
        char lc = ev.ch;
        if (lc >= 'A' && lc <= 'Z') lc = (char)(lc - 'A' + 'a');
        if (lc == 'd') {
          if (out.empty()) return 2;
          continue;
        }
        if (lc == 'c') {
          term_puts("^C\n");
          return 0;
        }
        continue;
      }
      if (ev.ch >= 0x20 && ev.ch <= 0x7E && out.size() < 240) {
        out += ev.ch;
        term_putc(ev.ch);
        term_flush();
      }
      continue;
    }
    if (ev.code == KC_ENTER) {
      term_putc('\n');
      term_flush();
      return 1;
    }
    if (ev.code == KC_BS) {
      if (!out.empty()) {
        out.pop_back();
        term_putc('\b');
        term_putc(' ');
        term_putc('\b');
        term_flush();
      }
      continue;
    }
    if (ev.code == KC_UP || ev.code == KC_DOWN) {
      if (s_replHist.empty()) continue;
      int nh = hpos;
      if (ev.code == KC_UP) {
        if (nh > 0) nh--;
      } else {
        if (nh < (int)s_replHist.size()) nh++;
      }
      if (nh == hpos) continue;
      for (size_t k = 0; k < out.size(); k++) {
        term_putc('\b');
        term_putc(' ');
        term_putc('\b');
      }
      hpos = nh;
      out = (hpos >= (int)s_replHist.size()) ? std::string() : s_replHist[(size_t)hpos];
      for (char c : out) term_putc(c);
      term_flush();
      continue;
    }
  }
}

// 该行是否让输入继续（以 ':' 或 '\' 结尾）
static bool replLineContinues(const std::string &s) {
  std::string t = s;
  while (!t.empty() && (t.back() == ' ' || t.back() == '\t' || t.back() == '\r')) t.pop_back();
  if (t.empty()) return false;
  return t.back() == ':' || t.back() == '\\';
}

int repl_proc_entry(Proc *p, void *argv) {
  (void)argv;
  // 与 py_proc_entry 一致：先释放上一个脚本的图形纹理 / 球面缓存
  s_gfx_tex.clear();
  s_gfx_tex.shrink_to_fit();
  s_gfx_tex_w = 0;
  s_gfx_tex_h = 0;
  std::vector<uint16_t>().swap(s_sph_idx);
  std::vector<uint8_t>().swap(s_sph_shade);
  s_sph_cx = -1;
  s_sph_cy = -1;
  s_sph_r = -1;
  s_sph_tw = -1;
  s_sph_th = -1;
  s_maze_map.clear();
  s_maze_map.shrink_to_fit();
  s_maze_mw = 0;
  s_maze_mh = 0;
  spriteResetAll();
  s_replHist.clear();
  term_puts("MiniPython REPL (Ctrl+D or exit() quits)\n");
  Interp in;
  in.p = p;
  in.curFuncs = &in.funcs;
  in.defScope = &in.globals;
  in.scriptDir = "A:\\";
  for (;;) {
    std::string line;
    term_puts(">>> ");
    int r = replReadLine(p, line);
    if (r == 2) break;
    if (r == 0) continue;
    std::string src = line;
    while (replLineContinues(src)) {
      std::string l2;
      term_puts("... ");
      int r2 = replReadLine(p, l2);
      if (r2 == 2 || r2 == 0) {
        src.clear();
        break;
      }
      if (l2.empty()) break;  // 空行结束一段
      src += "\n";
      src += l2;
    }
    if (src.empty()) continue;
    if (s_replHist.empty() || s_replHist.back() != line) {
      s_replHist.push_back(line);
      if (s_replHist.size() > 32) s_replHist.erase(s_replHist.begin());
    }
    {
      std::string t = line;
      while (!t.empty() && (t.back() == ' ' || t.back() == '\t')) t.pop_back();
      if (t == "exit" || t == "exit()" || t == "quit" || t == "quit()") break;
    }
    size_t charged = src.size() + 256;
    pm_charge(p, charged);
    try {
      std::vector<SP> prog;
      {
        // 内层作用域：token 表 parse 完就释放
        std::deque<Tok> toks = lexPy(src);
        Parser ps(std::move(toks));
        prog = ps.parseProgram();
      }
      if (prog.size() == 1 && prog[0]->kind == Stmt::S_EXPR) {
        Value v = in.eval(prog[0]->expr, &in.globals);
        if (v.t != Value::V_NONE) {
          std::string s = in.toStr(v);
          for (char c : s) term_putc(c);
          term_putc('\n');
          term_flush();
        }
      } else {
        in.execBlock(prog, &in.globals);
      }
    } catch (PyError &e) {
      term_setColor(COL_RED);
      term_printf("ERROR: %s (line %d)\n", e.msg.c_str(), e.line);
      term_setColor(COL_WHITE);
      term_flush();
    } catch (std::bad_alloc &) {
      term_setColor(COL_RED);
      term_printf("ERROR: out of memory (heap) free=%u largest=%u\n",
                  (unsigned)esp_get_free_heap_size(),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT));
      term_setColor(COL_WHITE);
      term_flush();
    }
    pm_uncharge(p, charged);
  }
  term_flush();
  return 0;
}

int py_proc_entry(Proc *p, void *argv) {
  ScriptArg *arg = (ScriptArg *)argv;
  if (!arg) return 1;
  bool ok = false;
  std::string src = vfs_read_all(arg->path.c_str(), &ok);
  if (!ok) {
    term_printf("ERROR: cannot read %s\n", arg->path.c_str());
    term_flush();
    return 1;
  }
  // 软内存计费：源码/字节码本身先计入
  pm_charge(p, src.size() + 512);
  // 上一个脚本的图形纹理/球面缓存释放
  s_gfx_tex.clear();
  s_gfx_tex.shrink_to_fit();
  s_gfx_tex_w = 0;
  s_gfx_tex_h = 0;
  std::vector<uint16_t>().swap(s_sph_idx);
  std::vector<uint8_t>().swap(s_sph_shade);
  s_sph_cx = -1;
  s_sph_cy = -1;
  s_sph_r = -1;
  s_maze_map.clear();
  s_maze_map.shrink_to_fit();
  s_maze_mw = 0;
  s_maze_mh = 0;
  spriteResetAll();
  try {
    Interp in;
    in.p = p;
    in.curFuncs = &in.funcs;
    in.defScope = &in.globals;
    {
      const std::string &ap = arg->path;
      size_t sl = ap.find_last_of("\\/");
      if (sl != std::string::npos) in.scriptDir = ap.substr(0, sl + 1);
    }
    setupArgv(in, arg);
    if (src.compare(0, 8, "MINIPYB1") == 0) {
      // 预编译 MiniPython 字节码（PC 端 tools/pycomp.py 生成）
      run_pyb(p, src, in);
    } else {
      std::vector<SP> prog;
      {
        // 内层作用域：token 表 parse 完就释放，别占着堆跑整个脚本
        std::deque<Tok> toks = lexPy(src);
        Parser ps(std::move(toks));
        prog = ps.parseProgram();
      }
      in.execBlock(prog, &in.globals);
    }
  } catch (PyError &e) {
    term_setColor(COL_RED);
    term_printf("ERROR: %s (line %d)\n", e.msg.c_str(), e.line);
    term_setColor(COL_WHITE);
    term_flush();
    return 1;
  } catch (std::bad_alloc &) {
    term_setColor(COL_RED);
    term_printf("ERROR: out of memory (heap) free=%u largest=%u\n",
                (unsigned)esp_get_free_heap_size(),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT));
    term_setColor(COL_WHITE);
    term_flush();
    return 1;
  }
  term_flush();
  return 0;
}
