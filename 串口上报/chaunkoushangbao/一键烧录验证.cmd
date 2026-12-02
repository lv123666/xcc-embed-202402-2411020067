@echo off
rem One click: build -> flash with CMSIS-DAP -> verify the text link over USART1.
rem Optional: pass a COM port, e.g.  一键烧录验证.cmd COM5
setlocal
cd /d "%~dp0"

set "MAKE=E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.make.win32_2.2.200.202604021615\tools\bin\make.exe"
set "TOOLCHAIN=E:/stm32IDE/STM32CubeIDE_2.2.0/STM32CubeIDE/plugins/com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.14.3.rel1.win32_1.0.100.202602081740/tools"

if not exist "%MAKE%" (
  echo [X] make.exe not found: %MAKE%
  echo     Edit this file and point MAKE at your STM32CubeIDE install.
  goto :fail
)

echo === 1/3 build ===
"%MAKE%" "TOOLCHAIN=%TOOLCHAIN%" -j8
if errorlevel 1 goto :fail

echo.
echo === 2/3 flash + 3/3 serial check ===
where python >nul 2>nul
if errorlevel 1 (
  echo [X] python not found in PATH; install Python 3 or flash with CubeIDE.
  goto :fail
)
python "tools\flash_verify.py" %*
if errorlevel 1 goto :fail

echo.
echo [PASS] compiled, flashed (Verified OK) and answered BOOT/PING/TIME?/ENV?
echo        Now check by eye: LCD text, 7-segment time, PE0/PE1/PE2 keys.
pause
exit /b 0

:fail
echo.
echo [FAIL] see the messages above. Nothing was proven about the running firmware.
pause
exit /b 1
