Import("env")

# 沙箱里 PyInstaller 版 esptool.exe 解压 VCRUNTIME140.dll 会被拒；改用 pioenv 的 pip 版 esptool
ESPTOOL = r"F:\1231\bin\esptool.exe"
env.Replace(OBJCOPY=ESPTOOL)
env.Replace(UPLOADER=ESPTOOL)
