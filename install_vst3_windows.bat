@echo off
echo Installing VoxLock.vst3 to C:\Program Files\Common Files\VST3 ...
if not exist "C:\Program Files\Common Files\VST3" mkdir "C:\Program Files\Common Files\VST3"
xcopy /E /I /Y "%~dp0dist\windows\VoxLock.vst3" "C:\Program Files\Common Files\VST3\VoxLock.vst3"
if %errorlevel% equ 0 (
    echo.
    echo [SUCCESS] VoxLock.vst3 installed! Open your DAW and rescan VST3 plugins.
) else (
    echo.
    echo [ERROR] Please right-click install_vst3_windows.bat and choose "Run as administrator".
)
pause
