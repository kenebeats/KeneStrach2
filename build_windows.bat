@echo off
setlocal
cd /d "%~dp0"

where cmake >nul 2>nul || (echo [ERROR] CMake 3.22+ not found. Open "x64 Native Tools Command Prompt for VS" or install CMake. & goto :fail)
where git >nul 2>nul || (echo [ERROR] Git not found. It is needed to download JUCE. & goto :fail)

echo === 1/4 Configure (first run downloads JUCE 9.0.6) ===
cmake -S . -B build -A x64 || goto :fail

echo === 2/4 Build ===
cmake --build build --config Release --parallel || goto :fail

echo === 3/4 Tests ===
ctest --test-dir build -C Release --output-on-failure || goto :fail

echo === 4/4 Installer ===
set "ISCC="
for %%D in ("%ProgramFiles(x86)%\Inno Setup 6" "%ProgramFiles%\Inno Setup 6" "%LOCALAPPDATA%\Programs\Inno Setup 6" "%ProgramFiles(x86)%\Inno Setup 7" "%ProgramFiles%\Inno Setup 7") do (
    if exist "%%~D\ISCC.exe" set "ISCC=%%~D\ISCC.exe"
)

if not defined ISCC (
    echo [WARNING] Inno Setup not found: KENE_Setup.exe was NOT created.
    echo           Install it from https://jrsoftware.org/isdl.php and run this script again.
) else (
    "%ISCC%" Installer\KENE_Setup.iss || goto :fail
    echo Installer: %CD%\Installer\Output\KENE_Setup.exe
)

echo.
echo VST3: %CD%\build\KeneScratchGenerator_artefacts\Release\VST3\KENE Scratch Generator.vst3
pause
exit /b 0

:fail
echo.
echo BUILD FAILED - see the messages above.
pause
exit /b 1
