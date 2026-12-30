@echo off
setlocal
cd /d "%~dp0"
where cl >nul 2>&1 || (
    echo Run this file from the x64 Native Tools Command Prompt for VS 2026.
    exit /b 1
)
if not exist "bin\x64" mkdir "bin\x64"
pushd "bin\x64"
cl /nologo /EHsc /std:c++17 /W4 /I..\..\audiopassthru\include ..\..\tests\MonitorSplitTests.cpp /Fe:MonitorSplitTests.exe
if errorlevel 1 goto :failed
MonitorSplitTests.exe
if errorlevel 1 goto :failed
cl /nologo /EHsc /std:c++17 /MT /I..\..\audiopassthru\include ..\..\tests\MonitorSplitCheck.cpp ..\..\audiopassthru\src\AudioPassthru\MonitorSplitDevices.cpp ..\..\audiopassthru\src\AudioPassthru\MonitorSplitOutputs.cpp /Fe:FxSound-Split-Check.exe /link ole32.lib uuid.lib
if errorlevel 1 goto :failed
popd
if /i "%~1"=="check" exit /b 0
if not exist "C:\JUCE\modules\juce_core\juce_core.h" (
    echo The FxSound project expects JUCE 9.0.6 at C:\JUCE. See docs\STEREO_SPLIT.md.
    exit /b 1
)
msbuild fxsound\Project\FxSound.sln /m /p:Configuration=Release /p:Platform=x64 /t:Build
if errorlevel 1 exit /b 1
echo Run FxSound.exe from bin\x64 with the official FxSound application closed.
exit /b 0

:failed
popd
exit /b 1
