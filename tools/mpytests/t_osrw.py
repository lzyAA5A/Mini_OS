import os
write_text("A:\\MPYT\\OSTEST1.TXT", "hello")
print("exists1", os.exists("A:\\MPYT\\OSTEST1.TXT"))
print("ren", os.rename("A:\\MPYT\\OSTEST1.TXT", "A:\\MPYT\\OSTEST2.TXT"))
print("exists2", os.exists("A:\\MPYT\\OSTEST2.TXT"))
print("del", os.remove("A:\\MPYT\\OSTEST2.TXT"))
print("gone", os.exists("A:\\MPYT\\OSTEST2.TXT"))
