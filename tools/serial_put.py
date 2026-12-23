"""Serial file upload for Mini_OS (shell RECV command, chunk-ACK protocol).

Usage: serial_put.py <port> <baud> <remotePath> <localFile> [logfile]

Sends `RECV <remotePath> <bytes>` to the device shell, waits for "READY", then
streams the file in 256-byte chunks; the device ACKs every chunk with 'K'
(after writing it to flash), so a slow FFat write cannot overflow the
USB-Serial/JTAG receive FIFO. Waits for "RECV ok" / "RECV error" at the end.
Retries the whole transfer (up to 4 attempts) when the device reports a short
read / missing ACK; each attempt restarts with `w` (truncate) on the device.
"""
import sys
import time

try:
    import serial
except Exception as e:  # pragma: no cover
    print("pyserial missing:", e)
    sys.exit(2)

CHUNK = 256
ACK_TIMEOUT = 8.0


def attempt(s, data, remote, log):
    s.reset_input_buffer()
    s.write(("RECV %s %d\r" % (remote, len(data))).encode("utf-8"))
    buf = b""
    t0 = time.time()
    while time.time() - t0 < 10.0:
        d = s.read(4096)
        if d:
            if log:
                log.write(d)
                log.flush()
            buf += d
            if b"READY" in buf:
                break
    else:
        return False, "NO READY: %r" % buf[-120:]
    time.sleep(0.05)
    i = 0
    while i < len(data):
        chunk = data[i:i + CHUNK]
        s.write(chunk)
        i += len(chunk)
        # 逐字节读 ACK（s.read(1) 一到就返回；read(4096) 会等满 50ms 超时，每个块白等 50ms）
        acked = False
        tail = b""
        t0 = time.time()
        while time.time() - t0 < ACK_TIMEOUT:
            b1 = s.read(1)
            if not b1:
                continue
            if log:
                log.write(b1)
                log.flush()
            if b1 == b"K":
                acked = True
                break
            tail = (tail + b1)[-32:]
            if b"RECV error" in tail or b"RECV ok" in tail:
                return False, "EARLY END: %r" % tail
        if not acked:
            return False, "NO ACK at %d/%d" % (i, len(data))
    out = b""
    t0 = time.time()
    while time.time() - t0 < 25.0:
        d = s.read(4096)
        if d:
            if log:
                log.write(d)
                log.flush()
            out += d
            if b"RECV ok" in out or b"RECV error" in out:
                break
    if b"RECV ok" in out:
        # 校验设备报的数字就是我们要发的字节数（防止半截文件被当成功）
        try:
            txt = out.split(b"RECV ok", 1)[1]
            got = int(txt.split(b" bytes", 1)[0].strip())
        except Exception:
            return False, "cannot parse RECV ok: %r" % out[-120:]
        if got != len(data):
            return False, "SIZE MISMATCH: device %d != local %d" % (got, len(data))
        return True, ""
    return False, repr(out[-160:])


def main():
    if len(sys.argv) < 5:
        print("usage: serial_put.py <port> <baud> <remote> <local> [log]")
        return 2
    port = sys.argv[1]
    baud = int(sys.argv[2])
    remote = sys.argv[3]
    local = sys.argv[4]
    logf = sys.argv[5] if len(sys.argv) > 5 else None
    with open(local, "rb") as f:
        data = f.read()
    s = serial.Serial(port, baud, timeout=0.05)
    log = open(logf, "ab") if logf else None
    try:
        time.sleep(0.3)
        last = ""
        for k in range(4):
            ok, why = attempt(s, data, remote, log)
            if ok:
                print("UPLOAD %s %d bytes OK" % (remote, len(data)))
                return 0
            last = why
            print("UPLOAD %s attempt %d failed: %s" % (remote, k + 1, why))
            time.sleep(0.6)
        print("UPLOAD %s %d bytes FAIL" % (remote, len(data)))
        print(last)
        return 1
    finally:
        s.close()
        if log:
            log.close()


if __name__ == "__main__":
    sys.exit(main())
