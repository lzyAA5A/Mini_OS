import struct
import binascii
b = struct.pack("<i", [5])
print("p1", binascii.hexlify(b), struct.unpack("<i", b))
print("p2", binascii.hexlify(struct.pack(">h", [-2])), struct.unpack(">h", struct.pack(">h", [-2])))
print("p3", binascii.hexlify(struct.pack("<q", [-5])), struct.unpack("<q", struct.pack("<q", [-5])))
print("p4", struct.calcsize("<iihq"), struct.unpack("<ii", struct.pack("<ii", [1, -2])), struct.unpack("<Bx", struct.pack("<Bx", [7])))
print("p5", struct.unpack("<h", struct.pack("<h", [-32768])), struct.unpack("<H", struct.pack("<H", [65535])))
