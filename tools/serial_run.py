import sys, time, serial

# usage: serial_run.py <port> <baud> <planfile> <logfile>
port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
baud = int(sys.argv[2]) if len(sys.argv) > 2 else 115200
plan = sys.argv[3] if len(sys.argv) > 3 else None
logf = sys.argv[4] if len(sys.argv) > 4 else "serial.log"

steps = []
if plan:
    with open(plan, "r", encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            if not line or line.startswith("#"):
                continue
            if line.startswith("WAIT "):
                steps.append(("wait", int(line.split()[1]) / 1000.0))
            elif line.startswith("SEND "):
                steps.append(("send", line[5:]))
            elif line.startswith("RAW "):
                steps.append(("raw", line[4:].encode("utf-8").decode("unicode_escape")))
            elif line.startswith("CTRL "):
                steps.append(("ctrl", int(line.split()[1])))
else:
    steps = [("wait", 2.0)]

s = serial.Serial(port, baud, timeout=0.05)
out = open(logf, "wb")
buf = b""
def pump(t):
    global buf
    t0 = time.time()
    while time.time() - t0 < t:
        d = s.read(4096)
        if d:
            out.write(d)
            out.flush()
            buf += d

for kind, val in steps:
    if kind == "wait":
        pump(val)
    elif kind == "send":
        s.write((val + "\r").encode("utf-8"))
        pump(0.7)
    elif kind == "raw":
        s.write(val.encode("utf-8"))
        pump(0.7)
    elif kind == "ctrl":
        s.write(bytes([val]))
        pump(0.7)
pump(0.5)
s.close()
out.close()
print("done")
