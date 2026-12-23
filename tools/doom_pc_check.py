"""PC 端预检：用 pyb_sim 跑 doom.pyb 的 test 模式（设备 gfx_* / 文件 / 时钟内建全部打桩）。

目的：在烧录/上传之前抓出运行期错误（NameError、参数个数、越界、save/load 往返失败等）。
用法: python doom_pc_check.py [doom.pyb] [args...]
"""
import os
import sys

sys.path.insert(0, r"F:\1231\Mini_OS\tools")
import pyb_sim  # noqa: E402


class Dev(object):
    def __init__(self):
        self.clock = 0
        self.mode = 0
        self.map = ""
        self.mw = 0
        self.mh = 0
        self.flushes = 0
        self.files = {}
        self.tex = {}
        self.cnt = {}
        self.keys = []
        self.cam = None
        self.printed = []
        self.bad = []
        self.painted = False

    def bump(self, k):
        self.cnt[k] = self.cnt.get(k, 0) + 1

    def is_wall(self, ix, iy):
        if ix < 0 or iy < 0 or ix >= self.mw or iy >= self.mh:
            return True
        c = self.map[iy * self.mw + ix] if iy * self.mw + ix < len(self.map) else "#"
        return not (c == "0" or c == " " or c == ".")

    def walk(self, x, y, r):
        for dx in (-r, r):
            for dy in (-r, r):
                if self.is_wall(int(x + dx), int(y + dy)):
                    return 0
        return 1

    def los(self, x0, y0, x1, y1):
        dx = x1 - x0
        dy = y1 - y0
        n = int(max(abs(dx), abs(dy)) * 24) + 1
        for i in range(1, n):
            t = i / float(n)
            if self.is_wall(int(x0 + dx * t), int(y0 + dy * t)):
                return 0
        return 1


dev = Dev()
orig_builtin = pyb_sim.call_builtin


def stub(name, args, charge, read_line):
    if name == "gfx_mode":
        dev.mode = int(args[0])
        return dev.mode
    if name == "gfx_clear":
        dev.painted = False
        dev.bump("clear")
        return None
    if name == "gfx_flush":
        dev.flushes += 1
        return None
    if name == "gfx_maze_map":
        dev.map = pyb_sim.to_str(args[0])
        dev.mw = int(args[1])
        dev.mh = int(args[2])
        if len(dev.map) != dev.mw * dev.mh:
            raise pyb_sim.PyError("gfx_maze_map: map len %d != %dx%d"
                                  % (len(dev.map), dev.mw, dev.mh))
        dev.bump("map")
        return 1
    if name == "gfx_maze":
        dev.cam = (float(args[0]), float(args[1]), float(args[2]), float(args[3]))
        dev.painted = True
        dev.bump("maze")
        return 20000
    if name == "gfx_billboard":
        dev.bump("bill")
        return 512
    if name == "spr_tex":
        i = int(args[0])
        w = int(args[1])
        h = int(args[2])
        d = pyb_sim.to_str(args[3])
        if len(d) < w * h * 2:
            raise pyb_sim.PyError("spr_tex id=%d: data %d < %d" % (i, len(d), w * h * 2))
        dev.tex[i] = (w, h)
        dev.bump("spr_tex")
        return 1
    if name == "gfx_get":
        x = int(args[0])
        y = int(args[1])
        if not dev.painted:
            return 0
        if 0 <= x < 240 and 0 <= y < 135:
            if y < 60:
                return 0x1907      # 暗蓝天花板 (r5=3,g6=8,b5=7) → '.'
            return 0x7B2A          # 棕墙 (r5=15,g6=25,b5=10) → '#'
    if name == "gfx_text":
        x = int(args[0])
        y = int(args[1])
        s = pyb_sim.to_str(args[2])
        w = len(s) * 8
        if x < 0 or y < 0 or x + w > 240 or y + 8 > 135:
            dev.bad.append("gfx_text out of screen: x=%d y=%d len=%d w=%d (%r) -> %dx%d"
                           % (x, y, len(s), w, s, x + w, y + 8))
        if len(s) > 28:
            dev.bad.append("gfx_text line too long (%d chars > 28): %r" % (len(s), s))
        dev.bump(name)
        return None
    if name in ("gfx_rect", "gfx_line", "gfx_pixel"):
        dev.bump(name)
        return None
    if name == "gfx_walk":
        r = float(args[2]) if len(args) > 2 else 0.24
        return dev.walk(float(args[0]), float(args[1]), r)
    if name == "gfx_los":
        return dev.los(float(args[0]), float(args[1]), float(args[2]), float(args[3]))
    if name == "gfx_cell":
        return 1 if dev.is_wall(int(args[0]), int(args[1])) else 0
    if name == "beep":
        dev.bump("beep")
        return 0
    if name == "keydown":
        return 0
    if name == "getkey":
        return dev.keys.pop(0) if dev.keys else 0
    if name == "ticks_us":
        dev.clock += 100
        return dev.clock
    if name == "sleep_ms":
        dev.clock += int(args[0]) * 1000
        return None
    if name == "write_text":
        dev.files[pyb_sim.to_str(args[0])] = pyb_sim.to_str(args[1])
        return 1
    if name == "read_text":
        p = pyb_sim.to_str(args[0])
        if p not in dev.files:
            raise pyb_sim.PyError("cannot read " + p)
        return dev.files[p]
    if name == "file_exists":
        return 1 if pyb_sim.to_str(args[0]) in dev.files else 0
    if name == "remove":
        dev.files.pop(pyb_sim.to_str(args[0]), None)
        return 1
    if name == "print":
        r = orig_builtin(name, args, charge, read_line)
        return r
    return orig_builtin(name, args, charge, read_line)


pyb_sim.call_builtin = stub


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else r"F:\1231\Mini_OS\tools\apps\doom.pyb"
    args = sys.argv[2:] if len(sys.argv) > 2 else ["test"]
    keys = os.environ.get("DOOM_KEYS", "")
    if keys.strip():
        dev.keys = [int(x) for x in keys.split(",") if x.strip()]
    data = open(path, "rb").read()
    prog = pyb_sim.Program(data)
    rc = pyb_sim.run(prog, ["B:\\GAMES\\DOOM.PY"] + args)
    sys.stdout.write("PCCHECK rc=%d mode=%d flushes=%d cam=%s tex=%s files=%s counts=%s\n"
                     % (rc, dev.mode, dev.flushes, dev.cam, sorted(dev.tex.items()),
                        sorted(dev.files.keys()), sorted(dev.cnt.items())))
    if dev.bad:
        seen = set()
        sys.stdout.write("SCREEN VIOLATIONS (%d):\n" % len(dev.bad))
        for b in dev.bad:
            if b in seen:
                continue
            seen.add(b)
            sys.stdout.write("  " + b + "\n")
        return 1
    sys.stdout.write("screen ok: all gfx_text inside 240x135 and <=28 chars\n")
    return rc


if __name__ == "__main__":
    sys.exit(main())
