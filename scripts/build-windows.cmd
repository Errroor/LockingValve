@rem Собирает приложение для Windows, запускает тесты и копирует файлы Qt в папку готовой программы.

@echo off
setlocal
chcp 65001 >nul
set "VSLANG=1033"
set "taskTools=%LOCALAPPDATA%\LockingValveTools"
if not defined QT_ROOT set "QT_ROOT=%taskTools%\Qt\6.10.3\msvc2022_64"
if not defined LOCKINGVALVE_OUTPUT set "LOCKINGVALVE_OUTPUT=build-qt/app"
if not exist "%QT_ROOT%\bin\windeployqt.exe" (
  echo Set QT_ROOT to your Qt 6 MSVC x64 directory.
  exit /b 2
)
if not defined VSCMD_VER (
  for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "taskVs=%%i"
  if not defined taskVs (
    echo Use the x64 Native Tools Command Prompt for Visual Studio.
    exit /b 2
  )
)
if defined taskVs call "%taskVs%\VC\Auxiliary\Build\vcvarsall.bat" x64
if errorlevel 1 exit /b 1
if exist "%taskTools%\python\Scripts\python.exe" set "PATH=%taskTools%\python\Lib\site-packages\cmake\data\bin;%taskTools%\python\Scripts;%PATH%"
set "PATH=%QT_ROOT%\bin;%PATH%"
@rem До настройки проекта проверяем, что доступны компилятор и средства сборки.
for %%t in (cl.exe cmake.exe ctest.exe ninja.exe python.exe) do (
  where %%t >nul 2>nul || (
    echo Missing %%t. Check your PATH.
    exit /b 2
  )
)
pushd "%~dp0.." || exit /b 1
cmake -S . -B build-qt -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release "-DCMAKE_PREFIX_PATH=%QT_ROOT%" -DLOCKINGVALVE_BUILD_MPI=ON %* || goto failed
cmake --build build-qt --parallel 4 || goto failed
@rem Установку выполняем только после успешного прохождения тестов.
ctest --test-dir build-qt --output-on-failure || goto failed
cmake --install build-qt --prefix "%LOCKINGVALVE_OUTPUT%" || goto failed
"%QT_ROOT%\bin\windeployqt.exe" --release --no-translations --no-opengl-sw --no-system-d3d-compiler "%LOCKINGVALVE_OUTPUT%\lockingvalve.exe" || goto failed
echo Ready: %LOCKINGVALVE_OUTPUT%\lockingvalve.exe
popd
exit /b 0
:failed
popd
exit /b 1
