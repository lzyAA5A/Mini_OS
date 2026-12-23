import sys, time, serial

port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
baud = int(sys.argv[2]) if len(sys.argv) > 2 else 115200
dur = float(sys.argv[3]) if len(sys.argv) > 3 else 8.0
s = serial.Serial(port, baud, timeout=0.1)
t0 = time.time()
buf = b""
send_at = 3.0
sent = False
while time.time() - t0 < dur:
    d = s.read(4096)
    if d:
        buf += d
    if not sent and time.time() - t0 > send_at:
        s.write(b"hello\r")
        sent = True
print(buf.decode("utf-8", "replace"))
s.close()
