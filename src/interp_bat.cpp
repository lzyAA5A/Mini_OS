#include "interp_bat.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <string>
#include <vector>
#include <map>
#include "config.h"
#include "term.h"
#include "vfs.h"
#include "setupinfo.h"
#include "proc.h"
#include "script.h"
#include "shell.h"
#include "kbd.h"

static std::string upperS(std::string s) {
  for (auto &c : s)
    if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
  return s;
}
static std::string lowerS(std::string s) {
  for (auto &c : s)
    if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
  return s;
}
static std::string trimS(const std::string &s) {
  size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  size_t b = s.find_last_not_of(" \t\r\n");
  return s.substr(a, b - a + 1);
}

static std::vector<std::string> splitLines(const std::string &txt) {
  std::vector<std::string> lines;
  size_t pos = 0;
  while (pos <= txt.size()) {
    size_t nl = txt.find('\n', pos);
    if (nl == std::string::npos) nl = txt.size();
    std::string l = txt.substr(pos, nl - pos);
    if (!l.empty() && l.back() == '\r') l.pop_back();
    lines.push_back(l);
    if (nl == txt.size()) break;
    pos = nl + 1;
  }
  return lines;
}

// 展开 %VAR% 与 %1..%9
static std::string expandVars(const std::string &line, std::map<std::string, std::string> &vars,
                              const std::vector<std::string> &args) {
  std::string out;
  size_t i = 0;
  while (i < line.size()) {
    if (line[i] == '%') {
      size_t j = line.find('%', i + 1);
      if (j != std::string::npos) {
        std::string name = line.substr(i + 1, j - i - 1);
        std::string val;
        if (name.size() == 1 && name[0] >= '0' && name[0] <= '9') {
          int idx = name[0] - '0';
          if (idx == 0)
            val = "";
          else if (idx - 1 < (int)args.size())
            val = args[idx - 1];
        } else {
          auto it = vars.find(upperS(name));
          if (it != vars.end()) val = it->second;
        }
        out += val;
        i = j + 1;
        continue;
      }
    }
    out += line[i++];
  }
  return out;
}

static std::vector<std::string> splitArgs(const std::string &s) {
  std::vector<std::string> out;
  size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) i++;
    if (i >= s.size()) break;
    std::string tok;
    bool q = false;
    while (i < s.size()) {
      char c = s[i];
      if (q) {
        if (c == '"') {
          q = false;
          i++;
        } else {
          tok += c;
          i++;
        }
      } else if (c == '"') {
        q = true;
        i++;
      } else if (c == ' ' || c == '\t') {
        break;
      } else {
        tok += c;
        i++;
      }
    }
    out.push_back(tok);
  }
  return out;
}

static void pauseKey() {
  term_printf("Press any key to continue...\n");
  term_flush();
  for (;;) {
    KeyEvent ev;
    if (kbd_get(&ev, 50)) return;
  }
}

int bat_proc_entry(Proc *p, void *argv) {
  ScriptArg *arg = (ScriptArg *)argv;
  if (!arg) return 1;
  bool ok = false;
  std::string src = vfs_read_all(arg->path.c_str(), &ok);
  if (!ok) {
    term_printf("ERROR: cannot read %s\n", arg->path.c_str());
    term_flush();
    return 1;
  }
  // 软内存计费：脚本本身占用申明内存
  pm_charge(p, src.size() + 256);

  std::vector<std::string> lines = splitLines(src);
  std::map<std::string, std::string> vars;
  vars["CD"] = vfs_cwd();
  vars["NAME"] = g_setup.name;
  vars["CORES"] = std::to_string(g_setup.cores);
  vars["MEMSIZE"] = std::to_string(g_setup.memsize);
  vars["SYSTEMVER"] = "1.0";
  vars["MACW"] = g_setup.macw;
  vars["MACB"] = g_setup.macb;
  std::vector<std::string> args = splitArgs(arg->args);

  // 预扫描标签
  std::map<std::string, int> labels;
  for (int i = 0; i < (int)lines.size(); i++) {
    std::string l = trimS(lines[i]);
    if (l.size() > 1 && l[0] == ':' && l[1] != ':') {
      labels[upperS(trimS(l.substr(1)))] = i;
    }
  }

  bool echoOn = true;
  int pc = 0;
  int exitCode = 0;
  int guard = 0;
  while (pc < (int)lines.size()) {
    proc_check_kill(p);
    if (++guard > 100000) {
      term_printf("ERROR: batch too many steps\n");
      term_flush();
      return 1;
    }
    std::string raw = lines[pc++];
    std::string l = trimS(raw);
    if (l.empty()) continue;
    if (l[0] == ':' && l.size() > 1 && l[1] != ':') continue;  // 标签
    if (l[0] == ':' && l.size() > 1 && l[1] == ':') continue;  // :: 注释
    bool quiet = false;
    if (l[0] == '@') {
      quiet = true;
      l = trimS(l.substr(1));
    }
    if (l.empty()) continue;
    std::string up = upperS(l);

    // REM
    if (up == "REM" || up.rfind("REM ", 0) == 0) continue;

    // @echo off / echo on/off
    if (up == "ECHO OFF") {
      echoOn = false;
      continue;
    }
    if (up == "ECHO ON") {
      echoOn = true;
      continue;
    }

    if (!quiet && echoOn && up.rfind("ECHO ", 0) != 0 && up != "ECHO") {
      // 与 DOS 类似：显示命令行本身
      term_printf("%s\n", expandVars(l, vars, args).c_str());
    }

    // SET VAR=VALUE
    if (up.rfind("SET ", 0) == 0) {
      std::string rest = l.substr(4);
      size_t eq = rest.find('=');
      if (eq != std::string::npos) {
        std::string name = upperS(trimS(rest.substr(0, eq)));
        std::string val = expandVars(trimS(rest.substr(eq + 1)), vars, args);
        vars[name] = val;
      }
      continue;
    }

    // IF ...
    if (up.rfind("IF ", 0) == 0) {
      std::string rest = trimS(l.substr(3));
      bool negate = false;
      if (upperS(rest).rfind("NOT ", 0) == 0) {
        negate = true;
        rest = trimS(rest.substr(4));
      }
      std::string rup = upperS(rest);
      bool cond = false;
      std::string cmd;
      if (rup.rfind("EXIST ", 0) == 0) {
        // IF EXIST path cmd...
        std::string r = trimS(rest.substr(6));
        size_t sp = r.find_first_of(" \t");
        std::string path = (sp == std::string::npos) ? r : r.substr(0, sp);
        cmd = (sp == std::string::npos) ? "" : trimS(r.substr(sp + 1));
        path = expandVars(path, vars, args);
        std::string d = vfs_resolve(path.c_str());
        cond = !d.empty() && vfs_exists(d.c_str());
      } else if (rup.rfind("DEFINED ", 0) == 0) {
        std::string r = trimS(rest.substr(8));
        size_t sp = r.find_first_of(" \t");
        std::string name = (sp == std::string::npos) ? r : r.substr(0, sp);
        cmd = (sp == std::string::npos) ? "" : trimS(r.substr(sp + 1));
        cond = vars.find(upperS(name)) != vars.end();
      } else {
        // IF "a"=="b" cmd
        size_t pos = 0;
        // 找比较符：== 或 EQU (case-insens)
        size_t eq = rest.find("==");
        if (eq != std::string::npos) {
          std::string a = trimS(rest.substr(0, eq));
          std::string bAndCmd = trimS(rest.substr(eq + 2));
          // b 可能是带引号字符串
          std::string b;
          size_t cstart = 0;
          if (!bAndCmd.empty() && (bAndCmd[0] == '"')) {
            size_t close = bAndCmd.find('"', 1);
            if (close != std::string::npos) {
              b = bAndCmd.substr(1, close - 1);
              cstart = close + 1;
            } else {
              size_t sp = bAndCmd.find_first_of(" \t");
              b = (sp == std::string::npos) ? bAndCmd : bAndCmd.substr(0, sp);
              cstart = (sp == std::string::npos) ? bAndCmd.size() : sp;
            }
          } else {
            size_t sp = bAndCmd.find_first_of(" \t");
            b = (sp == std::string::npos) ? bAndCmd : bAndCmd.substr(0, sp);
            cstart = (sp == std::string::npos) ? bAndCmd.size() : sp;
          }
          cmd = trimS(bAndCmd.substr(cstart));
          if (a.size() >= 2 && a.front() == '"' && a.back() == '"') a = a.substr(1, a.size() - 2);
          a = expandVars(a, vars, args);
          b = expandVars(b, vars, args);
          cond = (a == b);
        } else {
          cmd = "";
        }
      }
      if (negate) cond = !cond;
      if (cond && !cmd.empty()) {
        // 递归执行 IF 命令：合并回执行逻辑（简化：直接当命令行处理）
        std::string expanded = expandVars(cmd, vars, args);
        std::string cup = upperS(expanded);
        if (cup.rfind("SET ", 0) == 0) {
          std::string r2 = expanded.substr(4);
          size_t eq = r2.find('=');
          if (eq != std::string::npos)
            vars[upperS(trimS(r2.substr(0, eq)))] = trimS(r2.substr(eq + 1));
        } else if (cup.rfind("GOTO ", 0) == 0) {
          std::string lab = upperS(trimS(expanded.substr(5)));
          if (lab == "EOF") break;
          auto it = labels.find(lab);
          if (it != labels.end()) pc = it->second;
        } else if (cup == "EXIT") {
          break;
        } else {
          shell_exec_line(expanded);
        }
      }
      continue;
    }

    // GOTO
    if (up.rfind("GOTO ", 0) == 0) {
      std::string lab = upperS(trimS(l.substr(5)));
      if (lab == "EOF") break;
      auto it = labels.find(lab);
      if (it == labels.end()) {
        term_printf("ERROR: label not found: %s\n", lab.c_str());
        term_flush();
        return 1;
      }
      pc = it->second;
      continue;
    }

    if (up == "PAUSE") {
      pauseKey();
      continue;
    }
    if (up == "EXIT" || up.rfind("EXIT ", 0) == 0) {
      if (up.size() > 5) exitCode = atoi(l.substr(5).c_str());
      break;
    }
    if (up == "CLS") {
      term_clear();
      continue;
    }

    // 其余交给 shell 执行
    std::string expanded = expandVars(l, vars, args);
    shell_exec_line(expanded);
  }
  term_flush();
  return exitCode;
}
