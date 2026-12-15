@echo off
setlocal
cd /d "%~dp0" || exit /b 1
for %%i in (cmake ctest ninja g++ windres objdump) do (
    where %%i.exe >nul 2>&1 || (
        echo Missing %%i.exe. Install CMake, Ninja and x64 MinGW-w64 ^(POSIX, UCRT^).
        exit /b 1
    )
)

set "dir=build\mingw-x64"
cmake -S . -B "%dir%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++ -DCMAKE_RC_COMPILER=windres -DBUILD_TESTING=ON || exit /b 1
cmake --build "%dir%" --parallel || exit /b 1
ctest --test-dir "%dir%" --output-on-failure --no-tests=error || exit /b 1
cmake --install "%dir%" --prefix dist || exit /b 1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\verify-portable.ps1" || exit /b 1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\verify-portable.ps1" -Path "%~dp0dist\AudioDeviceSwitcherLite.exe" || exit /b 1
echo Portable EXEs: "%~dp0dist\AudioDeviceSwitcher.exe" and "%~dp0dist\AudioDeviceSwitcherLite.exe"
