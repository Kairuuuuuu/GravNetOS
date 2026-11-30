@echo off
REM ============================================================================
REM GravNet OS - Windows Build Script (Open Watcom C/C++ v2 + QEMU)
REM Usage:
REM   build.bat         - Compile bootloader + kernel and create gravnet.img
REM   build.bat run     - Build and boot gravnet.img in QEMU
REM   build.bat clean   - Remove build artifacts
REM ============================================================================
setlocal

if /I "%1"=="clean" (
    del /Q *.obj *.bin *.exe *.map *.img 2>nul
    echo Cleaned build artifacts.
    exit /b 0
)

where wasm >nul 2>&1 || (
    echo Error: Open Watcom 'wasm' not found in PATH.
    echo Run this from the Open Watcom Command Prompt, or run owsetenv.bat first.
    exit /b 1
)
where wcc >nul 2>&1 || (
    echo Error: Open Watcom 'wcc' not found in PATH.
    exit /b 1
)
where wlink >nul 2>&1 || (
    echo Error: Open Watcom 'wlink' not found in PATH.
    exit /b 1
)

echo [1/4] Assembling Stage-1 Bootloader (boot.asm)...
wasm -0 -zq boot.asm -fo=boot.obj
if %errorlevel% neq 0 exit /b 1
wlink FORMAT RAW BIN OPTION QUIET FILE boot.obj NAME boot.bin
if %errorlevel% neq 0 exit /b 1

echo [2/4] Assembling 16-bit kernel and hardware ISR modules...
wasm -0 -zq kentry.asm -fo=kentry.obj
if %errorlevel% neq 0 exit /b 1
wasm -0 -zq io_kbd_asm.asm -fo=io_kbd_asm.obj
if %errorlevel% neq 0 exit /b 1
wasm -0 -zq mem_mgt_asm.asm -fo=mem_mgt_asm.obj
if %errorlevel% neq 0 exit /b 1

echo [3/4] Compiling freestanding 16-bit C modules (Small Model, cdecl)...
wcc -0 -ms -ecc -s -zl -os -zq kernel.c -fo=kernel.obj
if %errorlevel% neq 0 exit /b 1
wcc -0 -ms -ecc -s -zl -os -zq time_mgt.c -fo=time_mgt.obj
if %errorlevel% neq 0 exit /b 1
wcc -0 -ms -ecc -s -zl -os -zq io_kbd.c -fo=io_kbd.obj
if %errorlevel% neq 0 exit /b 1
wcc -0 -ms -ecc -s -zl -os -zq mem_mgt.c -fo=mem_mgt.obj
if %errorlevel% neq 0 exit /b 1
wcc -0 -ms -ecc -s -zl -os -zq file_mgt.c -fo=file_mgt.obj
if %errorlevel% neq 0 exit /b 1

echo [4/4] Linking kernel.exe and building gravnet.img...
wlink FORMAT DOS OPTION DOSSEG, NODEFAULTLIBS, QUIET, MAP=kernel.map NAME kernel.exe FILE kentry.obj, kernel.obj, time_mgt.obj, io_kbd.obj, io_kbd_asm.obj, mem_mgt.obj, mem_mgt_asm.obj, file_mgt.obj
if %errorlevel% neq 0 exit /b 1

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$ErrorActionPreference='Stop';" ^
  "$d=(Get-Location).Path;" ^
  "$b=[IO.File]::ReadAllBytes((Join-Path $d 'boot.bin'));" ^
  "$k=[IO.File]::ReadAllBytes((Join-Path $d 'kernel.exe'));" ^
  "if($b.Length -ne 512){throw 'boot.bin must be 512 bytes'};" ^
  "if($b[510] -ne 0x55 -or $b[511] -ne 0xAA){throw 'Missing 0xAA55 signature'};" ^
  "if($k[0] -ne 0x4D -or $k[1] -ne 0x5A){throw 'Invalid MZ header'};" ^
  "if($k.Length -gt 32768){throw 'kernel.exe exceeds 32 KB limit'};" ^
  "$img=New-Object byte[] 1474560;" ^
  "[Array]::Copy($b,0,$img,0,512);" ^
  "[Array]::Copy($k,0,$img,512,$k.Length);" ^
  "[IO.File]::WriteAllBytes((Join-Path $d 'gravnet.img'),$img);" ^
  "Write-Host ('Built gravnet.img (1474560 bytes): boot=512B, kernel=' + $k.Length + 'B')"
if errorlevel 1 exit /b 1

if /I "%1"=="run" (
    echo Launching GravNet OS in QEMU...
    qemu-system-i386 -fda gravnet.img -boot a -rtc base=localtime
)

endlocal
