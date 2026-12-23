import os
print("cwd", os.getcwd())
print("ex", os.exists("A:\\MPYLIB\\math.py"))
names = os.listdir("A:\\MPYLIB")
print("nfiles", len(names) >= 10)
found = 0
i = 0
while i < len(names):
    if names[i].lower() == "math.py":
        found = 1
    i += 1
print("hasmath", found)
print("mkdir", os.mkdir("A:\\MPYT\\TMPD"))
os.chdir("A:\\MPYT")
print("cwd2", os.getcwd())
os.chdir("A:\\")
print("back", os.getcwd())
