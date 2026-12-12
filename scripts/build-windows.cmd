@echo off
setlocal
chcp 65001 >nul
set "VSLANG=1033"
set "taskTools=%LOCALAPPDATA%\LockingValveTools"
if not defined QT_ROOT set "QT_ROOT=%taskTools%\Qt\6.10.3\msvc2022_64"
if not defined LOCKINGVALVE_OUTPUT set "LOCKINGVALVE_OUTPUT=build-qt/app"
set "taskCmake=%taskTools%\python\Lib\site-packages\cmake\data\bin\cmake.exe"
set "taskCtest=%taskTools%\python\Lib\site-packages\cmake\data\bin\ctest.exe"
set "taskNinja=%taskTools%\python\Scripts\ninja.exe"
if not exist "%taskCmake%" exit /b 2
if not exist "%QT_ROOT%\bin\qmake.exe" exit /b 2
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.14.44.17.14.x86.x64 -property installationPath`) do set "taskVs=%%i"
if not defined taskVs (
  echo Compatible MSVC v143 14.44 was not found.
  exit /b 2
)
call "%taskVs%\VC\Auxiliary\Build\vcvarsall.bat" x64 -vcvars_ver=14.44
if errorlevel 1 exit /b 1
pushd "%~dp0.."
"%taskCmake%" -S . -B build-qt -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release "-DCMAKE_PREFIX_PATH=%QT_ROOT%" "-DCMAKE_MAKE_PROGRAM=%taskNinja%" "-DPython3_EXECUTABLE=%taskTools%\python\Scripts\python.exe" %*
if errorlevel 1 exit /b 1
"%taskCmake%" --build build-qt --parallel 4
if errorlevel 1 exit /b 1
"%taskCtest%" --test-dir build-qt --output-on-failure
if errorlevel 1 exit /b 1
"%taskCmake%" --install build-qt --prefix "%LOCKINGVALVE_OUTPUT%"
if errorlevel 1 exit /b 1
"%QT_ROOT%\bin\windeployqt.exe" --release --no-translations --no-opengl-sw --no-system-d3d-compiler "%LOCKINGVALVE_OUTPUT%/lockingvalve.exe"
if errorlevel 1 exit /b 1
popd
exit /b 0
