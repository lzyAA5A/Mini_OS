# minver:1.0 mem:64KB
print("argc", len(ARGV))
print("arg1", ARGV[1])
print("arg2", ARGV[2])
s = join([chr(65), chr(66), chr(67)])
print("join", s)
b = pack_u32(305419896)
print("u32len", len(b))
b8 = pack_i64(-2)
print("i64len", len(b8))
print("same", pack_double(1.5) == pack_double(1.5))
write_text("B:\\BIN\\T.BIN", join([chr(0), chr(1), chr(255), chr(65)]))
t = read_text("B:\\BIN\\T.BIN")
print("binlen", len(t))
x = 0
for i in range(4):
    x = x + i
print("sum", x)
