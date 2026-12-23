import serial, sys, time

# usage: serial_boot.py <port> <baud> <logfile> [seconds]
# Hard-reset via RTS/DTR (ESP32-S3 USB-Serial/JTAG), capture boot output.
# If an SD format prompt "(Y/N)" appears, answer with a safe "n" (never format).
port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
baud = int(sys.argv[2]) if len(sys.argv) > 2 else 115200
logf = sys.argv[3] if len(sys.argv) > 3 else "serial_boot.log"
secs = float(sys.argv[4]) if len(sys.argv) > 4 else 9.0

s = serial.Serial(port, baud, timeout=0.05)
out = open(logf, "wb")
buf = b""

# esptool-style reset: DTR=False, RTS=True -> EN low; RTS=False -> EN high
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
        s.write(b"n\r")
        answered = True
        t0 = time.time()
        secs = 3.0
s.close()
out.close()
print("done, prompt_seen=%s" % answered)
