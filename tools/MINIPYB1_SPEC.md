# MINIPYB1 — precompiled MiniPython bytecode

Format, instruction set and compile rules for bytecode produced by
`tools/pycomp.py` and executed by `src/interp_py.cpp::run_pyb()`.

Motivation: the device MiniPython interpreter lexes the whole script into a
`std::vector<Tok>` and builds a whole AST before running. For a ~2300 line
script that is ~1 MB of heap, which does not fit in the ESP32-S3's ~150-200 KB
free heap. With MINIPYB1 the script is compiled offline on the PC into a small
bytecode image that is executed **in place** out of the loaded `std::string`
(no token vector, no AST, no code copy).

Reference implementations shipped with this spec:

| file | role |
|---|---|
| `tools/pycomp.py` | offline CPython-ast → MINIPYB1 compiler (the only source of bytecode) |
| `tools/pyb_sim.py` | reference Python VM: same opcodes, operands, Value model, semantics and charges |
| `tools/pyb_selftest.py` | parity harness: MiniPython source (mini_shim) vs bytecode (pycomp+pyb_sim) |
| `tools/pyb_measure.py` | aggregate uint/stack/depth/charge stats over the cc_mini test suite |

Current numbers for `tools/cc_mini.py` (2340 lines, 95 functions, 130 module
globals): **27 147 bytes**, 7639 static instructions, 278 string constants,
131 global slots, 95 functions.

---

## 1. File layout (little-endian)

```
MINIPYB1\n
minver:1.0\n
mem:1024KB\n
DATA\n
u32 nStr;   { u32 len; u8 bytes[len] } * nStr     // constant string table
u32 nGlob;                                        // global slots (names are compile time only)
u32 nFunc;  { u32 entryPC; u32 nParams; u32 nLocals; u32 nameStrIdx; u32 nameLen; } * nFunc
u32 codeLen; u8 code[codeLen]
```

* Header: `py_proc_entry` reads the file as text, charges `size + 512`, and if
  the first 8 bytes are `MINIPYB1` calls `run_pyb()` instead of the parser. The
  first three lines are the usual executable declaration (`parse_exe_decl`), so
  a `.pyb` inherits `minver`/`mem` exactly like a `.py`. `run_pyb` skips header
  lines until a line equals `DATA`.
* **ARGV**: global slot 0 is *always* ARGV (reserved by the compiler even if
  unused). The VM must install the ARGV list into `globals[0]` before executing
  — see §7.1 (this is the one change `run_pyb` needs).
* Strings are byte strings (`std::string`); they may contain NUL and any byte.
  They are referenced by index: `PUSH_STR u16`, `CALL_BUILTIN u16`, and the
  function table's `nameStrIdx` (the last two are string-table **indices**, not
  byte offsets, despite the historical field name `nameOff`). `nameLen` is
  diagnostic only and ignored by the VM.
* Limits enforced by `run_pyb`: `nStr <= 65536`, `nGlob <= 8192`,
  `nFunc <= 2048`, value stack `<= 4096`, call depth `<= 64`.
* Code executes from pc 0. Function bodies live after the module code, each
  starting at its `entryPC`; a function body ends with `PUSH_NONE; RETURN`.
  Module code ends with `HALT`.

## 2. Value model

Same as the AST interpreter (`interp_py.cpp::Value`):

| type | payload |
|---|---|
| `V_NONE` | – |
| `V_INT` | `i` (int64) |
| `V_DOUBLE` | `d` |
| `V_STR` | `s` (bytes) |
| `V_LIST` | `list` (shared_ptr → shared mutable vector — lists are reference values) |
| `V_RANGE` | `r1` = current, `r2` = end, `r3` = step |
| `V_ITER` | iterator: `i` = mode (0 list, 1 str, 2 range); list → `list` + `r1` = index; str → `s` + `r1` = index; range → `r1` = cur, `r2` = end, `r3` = step |

Truthiness, `toStr`, `intOf`, `numOf`, `valsEqual` and `applyBin` are exactly
the AST interpreter's helpers — reuse them, do not reimplement.

## 3. Instruction set

`pc` is advanced by 1 for the opcode plus the operand bytes. Operands are
little-endian; `I8`/`I16` are **signed**.

| op | name | operands | semantics |
|---|---|---|---|
| 1 | HALT | – | end the program, exit code 0 |
| 2 | PUSH_NONE | – | push `V_NONE` |
| 3 | PUSH_I8 | s8 | push int |
| 4 | PUSH_I16 | s16 | push int |
| 5 | PUSH_I64 | i64 | push int |
| 6 | PUSH_DBL | f64 | push double |
| 7 | PUSH_STR | u16 strIdx | push string constant (charge `len` if `> 24`) |
| 8 | LOAD_LOCAL | u16 slot | push `locals[slot]` (error `bad local slot` if no frame / out of range) |
| 9 | STORE_LOCAL | u16 slot | pop → `locals[slot]` |
| 10 | LOAD_GLOBAL | u16 slot | push `globals[slot]` (`bad global slot`) |
| 11 | STORE_GLOBAL | u16 slot | pop → `globals[slot]` |
| 12 | MK_LIST | u16 n | pop n values (top = last element), push a new list; charge `32 + 8*n` |
| 13 | GET_INDEX | – | pop idx, pop obj → `obj[idx]` (list/str, negative ok, `IndexError: ... out of range`, else `object is not subscriptable`) |
| 14 | SET_INDEX | – | pop val, pop idx, pop obj → `obj[idx] = val` (list only, same errors) |
| 15 | BIN | u8 bop | pop b, pop a → `applyBin(bops[bop], a, b)`；`bops = + - * / // % == != < > <= >= in **`（0..13；设备/模拟器对 `bop >= 14` 报 `bad BIN op`） |
| 16 | UNARY | u8 uop | pop a → 0 neg (`-a`), 1 pos (push `a` unchanged), 2 not (`truthy ? 0 : 1`) |
| 17 | JUMP | u32 abs | `pc = target` |
| 18 | JMP_IF_FALSE | u32 abs | pop, jump if not truthy |
| 19 | JMP_IF_TRUE | u32 abs | pop, jump if truthy |
| 20 | TO_BOOL | – | pop → push `1`/`0` |
| 21 | CALL_FUNC | u16 fid, u8 argc | argc must equal `nParams` (`TypeError: wrong number of arguments`); args popped in reverse order into `locals[0..nParams-1]`; `depth >= 64` → `RecursionError: too deep`; `depth++`; charge `128` |
| 22 | CALL_BUILTIN | u16 nameStrIdx, u8 argc | pop argc args, call `callBuiltin(name, args, 0, out)`, push result |
| 23 | METHOD | u8 mid, u8 argc | pop argc args then the receiver; mid 0 `append` (list, 1 arg, returns NONE, **no charge**), 1 `upper`, 2 `lower`, 3 `strip` (str, 0 args) |
| 24 | RETURN | – | pop value; **no frame** → end program (exit 0); else restore `retPC`, `depth--` if > 0, uncharge 128, push value |
| 25 | GET_ITER | – | pop value → push iterator; list: **copy** of the elements (snapshot) + index 0; str: `s` + index 0; range: cur/end/step; else `for loop can only iterate range/list/str` |
| 26 | ITER_NEXT | u32 endTarget | peek top (`bad iterator`); if exhausted **pop the iterator** and jump to `endTarget`; else push the next value |
| 27 | DUP | – | duplicate top |
| 28 | POP | – | discard top |

`bops = {"+","-","*","/","//","%","==","!=","<",">","<=",">=","in"}` (index 0..12),
`mnames = {"append","upper","lower","strip"}` (index 0..3).

Stack discipline for `ITER_NEXT` and `RETURN`/`break` (matters for correctness
and for matching the compiler):

* The iterator stays on the stack while the loop body runs. `ITER_NEXT` pops it
  on exhaustion, so the stack is balanced when a loop ends normally.
* `break` inside a `for` loop: the compiler emits `POP` (drop the iterator)
  before the jump to the loop end.
* `continue` inside a `for` loop: jump back to the `ITER_NEXT` instruction (the
  iterator is still on the stack).
* `return` inside `for` loop(s): the compiler emits one `POP` per enclosing
  `for` loop of the current function **before** evaluating the return value, so
  a function never leaves iterators on the stack. (This is what keeps
  `depth`/stack small — missing POPs show up as iterators leaking into the
  caller's stack.)

Stack heights are bounded by the expression nesting of the source: the worst
measured over the 53 test files is **21** slots, so `4096` is far above what the
compiler produces.

## 4. Builtins

`CALL_BUILTIN` uses the same `callBuiltin()` as the AST interpreter — the name
set is `print, len, range, int, float, str, abs, min, max, input, delay, sleep,
read_text, write_text, append_text, file_exists, chr, join, pack_u32, pack_i64,
pack_double, error`. An unknown name is `NameError: function 'x' is not defined`.

Charges that exist in the bytecode VM (mirroring the AST interpreter):

| event | charge |
|---|---|
| loading the bytecode | `src.size() + 512` (done in `py_proc_entry`) |
| `PUSH_STR` with `len > 24` | `len` |
| `MK_LIST n` | `32 + 8*n` |
| `applyBin` string concat / `str*int` result `> 24` | `len` |
| `applyBin` list+list | `32 + 8*len` |
| `CALL_FUNC` | `+128`, `-128` on `RETURN` |
| `METHOD append` | `0` |
| builtin `str()`, `join()`, `read_text()`, `input()` result `> 24` | `len` |

Measured peak charge for the compiler itself (`cc_mini.pyb`): **54 012 bytes**
worst case over the test suite, against the declared `mem:1024KB`.

## 5. Compile rules (what `pycomp.py` guarantees)

1. **Name resolution is static**, and matches MiniPython's dynamic scope rule
   (assignment updates an existing global, otherwise creates a local):
   * `globals` = every name that is an `Assign` / `AugAssign` / `For` target at
     module level (including inside top-level `if`/`for`/`while` bodies), in
     first-appearance order → slot `1..n`; **slot 0 is ARGV**.
   * each function's `locals` = its parameters (slots `0..nParams-1`) followed by
     every name assigned in its body that is **not** a global, in
     first-appearance order.
   * `Name` load: local → `LOAD_LOCAL`, else global → `LOAD_GLOBAL`, else a
     compile error. `Name` store: local → `STORE_LOCAL`, else global, else error.
   * Function names are not variables; calls resolve by name (`CALL_FUNC`).
   * No nested `def` (compile error) — with no nested defs, static resolution is
     exactly equivalent to the interpreter's scope chain.
   * Duplicate function names are a compile error (the AST interpreter would
     silently keep the last one).
2. **`and` / `or`** return `0`/`1` and short-circuit (device semantics):
   * `A and B ...` → `<A>; JMP_IF_FALSE Lf; <B>; ...; TO_BOOL; JUMP Le; Lf: PUSH_I8 0; Le:`
   * `A or B ...` → `<A>; JMP_IF_TRUE Lt; <B>; ...; TO_BOOL; JUMP Le; Lt: PUSH_I8 1; Le:`
3. **Comparisons** `== != < > <= >= in` → `BIN 6..12`. **Chained comparisons**
   (`a < b < c`) compile to a short-circuit `and` chain: each step emits
   `c_expr(vals[i]); c_expr(vals[i+1]); BIN op`, non-final steps `JMP_IF_FALSE land`,
   and `land` pushes `0` (the middle operand expression is re-emitted, i.e. evaluated
   twice). Unsupported: `is`, `not in`, bitwise/shift, slicing, dict/tuple/
   set, comprehensions, f-strings, lambdas, classes, try/except, `del`, imports,
   `x if c else y`, keyword/starred arguments, default arguments and `global`/
   `nonlocal` are compile errors.
4. **Multiple targets** `a = b = e`: evaluate `e` once, `DUP; STORE a; STORE b`.
   Subscript targets only as the single target: `obj; idx; val; SET_INDEX`.
5. **Augmented assignment** is supported for plain names only (`+= -= *= /= %= //= **=` → `x += e` →
   `LOAD x; <e>; BIN; STORE x`); `arr[i] += 1` is a compile error (the AST
   interpreter would evaluate the index twice — not used by cc_mini).
6. **Loops**: `while` = `start: <cond>; JMP_IF_FALSE end; <body>; JUMP start`,
   `continue` jumps to `start`. `for` = `<iterable>; GET_ITER; start:
   ITER_NEXT end; STORE target; <body>; JUMP start; end:`. `while/else` and
   `for/else` are compile errors.
7. **Module code** is the top-level statements in source order; a module-level
   `def` emits nothing (its body is compiled into the function table, in
   definition order = function id order). Module code ends with `HALT`; each
   function body ends with `PUSH_NONE; RETURN`.
8. A leading string-literal statement (docstring) in a block is skipped, like
   CPython would.
9. Integer constants always use the shortest opcode (`I8`, `I16`, `I64`);
   identical string constants share one string-table entry.
10. Runtime errors carry line `0` (there is no line table in the image).

## 6. Handy tools

```
python pycomp.py cc_mini.py                 # -> cc_mini.pyb   (+ --stats)
python pycomp.py cc_mini.py --map           # + cc_mini.pyb.map (pc -> source line) and .map.gmap (slot -> name)
python pyb_sim.py cc_mini.pyb file.cpp      # run the bytecode compiler
python pyb_sim.py cc_mini.pyb --disasm      # dump instructions
python pyb_sim.py cc_mini.pyb f.cpp --stats # PYB_STATS size instrs stack depth charge_peak charge_end ops
python pyb_sim.py cc_mini.pyb f.cpp --map cc_mini.pyb.map --cover   # pc/line + opcode coverage on error
PYB_TRACE=1 python pyb_sim.py ...           # tail trace, disasm around the faulting pc, globals dump
python pyb_selftest.py                      # source vs bytecode semantics parity (11 probes)
python pyb_measure.py                       # instrs/stack/depth/charge per test
python cc_test.py --pyb                     # 53 MiniC++ tests with the compiler as bytecode
python cc_test.py --compare                 # same + byte-identical .EXE check against source mode
```

## 7. C++ port checklist

### 7.1 The one required change in `run_pyb`

`globals[]` is a plain `std::vector<Value>`; `setupArgv()` only fills
`in.globals.vars["ARGV"]`, which the bytecode VM never reads. Install ARGV into
slot 0:

```cpp
std::vector<Value> globals(nGlob, Value::none());
if (nGlob > 0) {
  auto it = in.globals.vars.find("ARGV");
  if (it != in.globals.vars.end()) globals[0] = it->second;
}
```

Without it `cc_mini.pyb` dies immediately at `if len(ARGV) < 2` with
`len() unsupported type`. Everything else in the current `run_pyb` matches this
spec (opcodes 1..28, operand order, stack effects, charges, error strings).

### 7.2 Checklist

1. Magic check on 8 bytes `MINIPYB1`, then skip header lines until exactly
   `DATA` (strip a trailing `\r`).
2. Read `nStr`, then `{ len, bytes }` — keep `(offset, len)` into the loaded
   buffer, do not copy the table.
3. `nGlob` → `globals(nGlob, none)`; **install ARGV at slot 0**.
4. `nFunc` entries: `entryPC, nParams, nLocals, nameStrIdx, nameLen`.
5. `codeLen` + code pointer into the same buffer; `pc` is a byte offset.
6. Operand reads must bounds-check (`truncated bytecode`, `bytecode pc out of
   range`, `bad jump target` when `target > codeLen`).
7. `CALL_FUNC`: `argc == nParams`, pop args in reverse, frame locals =
   `max(nLocals, nParams)` `none`s, `depth` limit 64, `charge 128`.
8. `RETURN` with an empty frame stack ends the program **with exit code 0**
   (the top-level `RETURN` path), otherwise restore `retPC`, `uncharge 128`,
   push the value.
9. `GET_ITER` on a list must **snapshot** the elements (copy) — matches the VM
   and keeps iteration stable if the body appends to the list.
10. `ITER_NEXT` must **pop the iterator on exhaustion** (the compiler relies on
    it for stack balance).
11. `METHOD`/`CALL_BUILTIN`/`GET_INDEX`/`SET_INDEX` error texts as in §3.
12. Keep `proc_check_kill(p)` at the top of the dispatch loop.
13. Reuse `in.applyBin`, `in.truthy`, `in.intOf`, `in.callBuiltin`,
    `pm_charge`/`pm_uncharge` — do not duplicate the semantics.

### 7.3 Things to be careful about

* **`and`/`or`**: the bytecode VM implements the device's 0/1 semantics. The PC
  `mini_shim.py` (CPython) returns the *operand* instead — a known shim gap;
  cc_mini only uses `and`/`or` in conditions, so it never shows up there.
* **`for` over a list snapshots** the elements (copy at `GET_ITER`); a list
  grows during iteration only for `for i in range(len(L))` + `L.append(...)`
  patterns, which is what cc_mini does.
* **`break`/`continue`/`return` leave no iterator on the stack** — the compiler
  inserts the `POP`s. If you write your own emitter, keep that invariant, or the
  caller's stack slowly fills with dead iterators (that was the only bug found
  in the compiler during bring-up).
* **Recursion**: every MiniPython function call is one VM frame, and the parser
  in `cc_mini.py` is recursive descent (precedence climbing in `p_bin`), so
  source nesting depth translates to call depth 1:1. Worst measured: **38**
  (t19_deep.cpp) against the device limit of 64. Raising the limit to 96 would
  give the compiler more headroom for deeply nested user programs.
* **Integer encoding**: `PUSH_I8/I16` operands are signed; `-128` is `0x80`.
* **String constants are bytes**, not UTF-8 text: `pycomp.py` reads the source
  as latin-1, so 1 char == 1 byte and a non-latin1 character in a string
  literal is a compile error.
* `write_text`/`read_text` paths inside cc_mini (`B:\LIB\`, `A:\LIB\`, source
  dir) are resolved by the device VFS; on the PC by `mini_shim.resolve()`
  (case-insensitive, `B:\LIB\X`/`A:\LIB\X` → `tools/cclib`, `tools/devfiles/LIB`).
