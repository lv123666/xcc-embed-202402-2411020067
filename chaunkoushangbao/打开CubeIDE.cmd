@echo off
rem Open STM32CubeIDE so the project can be imported with the IDE flow.
rem Import: File > Import > General > Existing Projects into Workspace,
rem         root directory = this folder (the one containing .project).
setlocal
set "IDE=E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\stm32cubeide.exe"

if not exist "%IDE%" (
  echo [X] STM32CubeIDE not found: %IDE%
  echo     Edit this file and point IDE at stm32cubeide.exe.
  pause
  exit /b 1
)

echo Opening STM32CubeIDE...
echo.
echo Then: File ^> Import ^> General ^> Existing Projects into Workspace
echo       Select root directory: "%~dp0"
echo       ^(do NOT pick only the .ioc, and do not regenerate code over Core\^)
echo.
start "" "%IDE%"
exit /b 0
