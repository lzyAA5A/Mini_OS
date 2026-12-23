"""Upload all files of a local directory (flat) to a Mini_OS remote directory.

Usage: serial_put_dir.py <port> <baud> <remoteDir> <localDir> [log]

Creates remoteDir with `MD` (ignored if it exists) and uploads every file in
localDir using serial_put.attempt (RECV protocol). Fails loudly on any file.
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


def main():
    if len(sys.argv) < 5:
        print("usage: serial_put_dir.py <port> <baud> <remoteDir> <localDir> [log]")
        return 2
    port, baud, remote, local = sys.argv[1], int(sys.argv[2]), sys.argv[3], sys.argv[4]
    logf = sys.argv[5] if len(sys.argv) > 5 else None
    names = sorted(os.listdir(local))
    files = [n for n in names if os.path.isfile(os.path.join(local, n))]
    s = serial.Serial(port, baud, timeout=0.05)
    log = open(logf, "ab") if logf else None
    okcnt = 0
    fail = []
    try:
        time.sleep(0.3)
        send_cmd(s, "MD " + remote, 2.0)
        for idx, name in enumerate(files):
            path = os.path.join(local, name)
            with open(path, "rb") as f:
                data = f.read()
            rpath = remote.rstrip("\\/") + "\\" + name
            ok, why = put_file(s, data, rpath, log)
            if ok:
                okcnt += 1
                print("UPLOAD %s %d bytes OK" % (rpath, len(data)))
            else:
                fail.append((rpath, why))
                print("UPLOAD %s FAIL %s" % (rpath, why))
                # 设备可能还没回到提示符：发个空行同步
                send_cmd(s, "", 1.5)
        print("SUMMARY ok=%d fail=%d" % (okcnt, len(fail)))
        return 0 if not fail else 1
    finally:
        s.close()
        if log:
            log.close()


if __name__ == "__main__":
    sys.exit(main())
