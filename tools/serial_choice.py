import serial, sys, time

# usage: serial_choice.py <port> <baud> <answer> <logfile> [seconds]
# Hard-reset via RTS/DTR and answer the SD format prompt "(Y/N)" with <answer>.
port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
baud = int(sys.argv[2]) if len(sys.argv) > 2 else 115200
answer = sys.argv[3] if len(sys.argv) > 3 else "n"
logf = sys.argv[4] if len(sys.argv) > 4 else "serial_choice.log"
secs = float(sys.argv[5]) if len(sys.argv) > 5 else 12.0

s = serial.Serial(port, baud, timeout=0.05)
out = open(logf, "wb")
buf = b""

s.dtr = False
s.rts = True
time.sleep(0.15)
s.rts = False
time.sleep(0.05)

answered = False
t0 = time.time()
while time.time() - t0 < secs:
    d = s.read(4096)
    if d:
        out.write(d)
        out.flush()
        buf += d
    if (not answered) and (b"(Y/N)" in buf):
        time.sleep(0.1)
        s.write((answer + "\r").encode("utf-8"))
        answered = True
        t0 = time.time()
        secs = 30.0  # allow time for f_mkfs on a 32GB card
s.close()
out.close()
print("answered=%s answer=%s" % (answered, answer))
