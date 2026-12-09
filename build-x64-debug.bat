@echo off
setlocal

rem ============================================================
rem  AquaWave - Debug x64 build
rem  Adjust VS_PATH if your Visual Studio 2022 edition differs
rem  (Community / Professional / Enterprise).
rem ============================================================
set "VS_PATH=C:\Program Files\Microsoft Visual Studio\2022\Community"
set "QTDIR=C:\Qt\Qt5.14.2\5.14.2\msvc2017_64"
set "ICPP_COMPILER17=C:\Users\AquaCreatura\oneapi-compat\"
set "QtMsBuild=C:\Users\AquaCreatura\AppData\Local\Microsoft\VisualStudio\17.0_647d641a\Extensions\wudrobhs.slq\QtMSBuild"
set "TBB_BIN=C:\Program Files (x86)\Intel\oneAPI\tbb\latest\bin"
set "PATH=%QTDIR%\bin;C:\Program Files\CMake\bin;%PATH%"

call "%VS_PATH%\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1

rem --- Build QWindowKit dependency (Debug + Release) ---
if not exist "%~dp0third_party\qwindowkit\build\out\lib\Debug\QWKCored.lib" (
    "C:\Program Files\CMake\bin\cmake.exe" -G "Visual Studio 17 2022" -A x64 ^
        -DQWINDOWKIT_BUILD_EXAMPLES=OFF -DQWINDOWKIT_BUILD_TESTS=OFF ^
        "-DCMAKE_PREFIX_PATH=%QTDIR%" ^
        "%~dp0third_party\qwindowkit" -B "%~dp0third_party\qwindowkit\build"
    "%VS_PATH%\MSBuild\Current\Bin\MSBuild.exe" "%~dp0third_party\qwindowkit\build\qwindowkit.sln" /p:Configuration=Debug   /p:Platform=x64 /m /v:minimal
    "%VS_PATH%\MSBuild\Current\Bin\MSBuild.exe" "%~dp0third_party\qwindowkit\build\qwindowkit.sln" /p:Configuration=Release /p:Platform=x64 /m /v:minimal
)

rem --- Build AquaWave ---
"%VS_PATH%\MSBuild\Current\Bin\MSBuild.exe" "%~dp0AquaWave.sln" /p:Configuration=Debug /p:Platform=x64 /p:QtVsProjectSettings=true /p:QtToolsPath=%QTDIR%\bin /m /v:minimal
set "rc=%errorlevel%"

rem --- Deploy runtime DLLs next to the exe ---
if "%rc%"=="0" (
    set "OUT=%~dp0x64\Debug"
    for %%f in (Qt5Cored Qt5Guid Qt5Widgetsd Qt5Svgd Qt5Xmld Qt5Networkd) do copy /y "%QTDIR%\bin\%%f.dll" "%OUT%\" >nul
    copy /y "%TBB_BIN%\tbb12.dll" "%OUT%\" >nul
    copy /y "%~dp0third_party\qwindowkit\build\out\bin\Debug\QWKCored.dll"   "%OUT%\" >nul
    copy /y "%~dp0third_party\qwindowkit\build\out\bin\Debug\QWKWidgetsd.dll" "%OUT%\" >nul
    if not exist "%OUT%\platforms" mkdir "%OUT%\platforms"
    if not exist "%OUT%\styles"    mkdir "%OUT%\styles"
    if not exist "%OUT%\imageformats" mkdir "%OUT%\imageformats"
    copy /y "%QTDIR%\plugins\platforms\qwindowsd.dll" "%OUT%\platforms\" >nul
    copy /y "%QTDIR%\plugins\styles\qwindowsvistastyled.dll" "%OUT%\styles\" >nul
    rem JPEG/GIF/ICO are Qt image-format PLUGINS (PNG is built into QtGui core).
    rem Without qjpegd.dll the splash, the chart placeholder and the JPG chart
    rem backgrounds all load as null images -> nothing is shown.
    copy /y "%QTDIR%\plugins\imageformats\qjpegd.dll" "%OUT%\imageformats\" >nul
    copy /y "%QTDIR%\plugins\imageformats\qgifd.dll"  "%OUT%\imageformats\" >nul
    copy /y "%QTDIR%\plugins\imageformats\qicod.dll"  "%OUT%\imageformats\" >nul
    echo Result: "%OUT%\AquaWave.exe"
)

echo.
echo exit code: %rc%
pause
exit /b %rc%
