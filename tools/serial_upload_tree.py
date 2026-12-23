"""Upload a local directory tree to Mini_OS over serial (MD per dir + RECV per file).

Usage: serial_upload_tree.py <port> <baud> <localDir> <remoteDir> [log]

Mirrors localDir's structure under remoteDir (created level by level with MD).
Uses serial_put.attempt for each file (RECV protocol) with retries; prints a
summary and returns non-zero if any file failed.
"""
import os
import sys
import time

try:
    import serial
except Exception as e:  # pragma: no cover
    print("pyserial missing:", e)
    sys.exit(2)

import serial_put


def send_cmd(s, line, wait=2.0):
    s.reset_input_buffer()
    s.write((line + "\r").encode("utf-8"))
    buf = b""
    t0 = time.time()
    while time.time() - t0 < wait:
        d = s.read(4096)
        if d:
            buf += d
            if b">" in buf:
                break
        else:
            time.sleep(0.02)
    return buf


def put_file(s, data, remote, log, attempts=5):
    last = ""
    for _ in range(attempts):
        ok, why = serial_put.attempt(s, data, remote, log)
        if ok:
            return True, ""
        last = why
        time.sleep(0.5)
    return False, last


def split_parts(rpath):
    return [p for p in rpath.replace("/", "\\").split("\\") if p]


def make_remote_dirs(s, rdir, made):
    parts = split_parts(rdir)
    cur = ""
    for p in parts:
        if p.endswith(":"):
            cur = p
            continue
        cur = (cur + "\\" + p) if cur else p
        if cur in made:
            continue
        send_cmd(s, "MD " + cur, 2.0)
        made.add(cur)


def main():
    if len(sys.argv) < 5:
        print("usage: serial_upload_tree.py <port> <baud> <localDir> <remoteDir> [log]")
        return 2
    port, baud, local, remote = sys.argv[1], int(sys.argv[2]), sys.argv[3], sys.argv[4]
    logf = sys.argv[5] if len(sys.argv) > 5 else None
    s = serial.Serial(port, baud, timeout=0.05)
    log = open(logf, "ab") if logf else None
    made = set()
    okcnt = 0
    fail = []
    total_bytes = 0
    try:
        time.sleep(0.3)
        send_cmd(s, "", 2.0)
        for root, dirs, names in os.walk(local):
            dirs.sort()
            names.sort()
            rel = os.path.relpath(root, local)
            rdir = remote if rel == "." else remote.rstrip("\\/") + "\\" + rel.replace("/", "\\")
            make_remote_dirs(s, rdir, made)
            for name in names:
                lpath = os.path.join(root, name)
                if not os.path.isfile(lpath):
                    continue
                with open(lpath, "rb") as f:
                    data = f.read()
                rpath = rdir.rstrip("\\/") + "\\" + name
                ok, why = put_file(s, data, rpath, log)
                if ok:
                    okcnt += 1
                    total_bytes += len(data)
                    if okcnt % 10 == 0:
                        print("UPLOADED %d files, %d bytes (last %s)" % (okcnt, total_bytes, rpath), flush=True)
                else:
                    fail.append((rpath, why))
                    print("UPLOAD %s FAIL %s" % (rpath, why), flush=True)
                    send_cmd(s, "", 1.5)
        print("SUMMARY ok=%d fail=%d bytes=%d" % (okcnt, len(fail), total_bytes), flush=True)
        for rpath, why in fail[:20]:
            print("  FAILED %s %s" % (rpath, why), flush=True)
        return 0 if not fail else 1
    finally:
        s.close()
        if log:
            log.close()


if __name__ == "__main__":
    sys.exit(main())
