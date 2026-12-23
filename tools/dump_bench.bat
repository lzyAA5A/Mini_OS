@echo off
rem Dump the bench.cpp object to disassembly so the kernel instruction counts can be checked.
rem Output: <project>\_bench.dis (full disassembly), <project>\_bench.fn (kernel symbol index)
setlocal
set OBJ=%~dp0..\.pio\build\minios\src\bench.cpp.o
set OUT=%~dp0..\_bench.dis
set IDX=%~dp0..\_bench.fn
set OD="F:\1231\.piohome\packages\toolchain-xtensa-esp-elf\bin\xtensa-esp32s3-elf-objdump.exe"
if not exist %OBJ% (
  echo bench.cpp.o not found: build first ^(platformio run -d F:\1231\Mini_OS^)
  exit /b 1
)
%OD% -d --no-show-raw-insn "%OBJ%" > "%OUT%" 2>&1
findstr /n "k_" "%OUT%" > "%IDX%" 2>&1
echo wrote %OUT% and %IDX%
