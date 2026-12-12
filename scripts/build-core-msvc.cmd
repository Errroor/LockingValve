@echo off
setlocal
if not defined VCToolsInstallDir (
  echo Run this script from an x64 Native Tools developer shell.
  exit /b 2
)
if not exist build-msvc mkdir build-msvc
cl /nologo /std:c++17 /EHsc /utf-8 /W4 /Iinclude /Ivendor src\core\fem.cpp src\core\project.cpp src\core\boundaries.cpp src\core\criteria.cpp tests\core_tests.cpp /Febuild-msvc\core_tests.exe /Fobuild-msvc\
if errorlevel 1 exit /b 1
build-msvc\core_tests.exe examples
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /utf-8 /W4 /Iinclude /Ivendor src\core\fem.cpp src\core\project.cpp src\core\boundaries.cpp src\core\criteria.cpp tests\boundary_tests.cpp /Febuild-msvc\boundary_tests.exe /Fobuild-msvc\
if errorlevel 1 exit /b 1
build-msvc\boundary_tests.exe examples
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /utf-8 /W4 /Iinclude /Ivendor src\core\fem.cpp src\core\project.cpp src\core\boundaries.cpp src\core\criteria.cpp tests\criteria_tests.cpp /Febuild-msvc\criteria_tests.exe /Fobuild-msvc\
if errorlevel 1 exit /b 1
build-msvc\criteria_tests.exe examples
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /utf-8 /W4 /O2 /Iinclude /Ivendor src\core\fem.cpp src\core\project.cpp src\core\boundaries.cpp src\core\criteria.cpp src\core\solver.cpp tests\solver_tests.cpp /Febuild-msvc\solver_tests.exe /Fobuild-msvc\
if errorlevel 1 exit /b 1
build-msvc\solver_tests.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /utf-8 /W4 /O2 /Iinclude /Ivendor src\core\fem.cpp src\core\project.cpp src\core\boundaries.cpp src\core\criteria.cpp src\core\solver.cpp src\core\comparison.cpp tests\comparison_tests.cpp /Febuild-msvc\comparison_tests.exe /Fobuild-msvc\
if errorlevel 1 exit /b 1
build-msvc\comparison_tests.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /utf-8 /W4 /O2 /Iinclude /Ivendor src\core\fem.cpp src\core\project.cpp src\core\boundaries.cpp src\core\criteria.cpp src\core\solver.cpp src\core\control_points.cpp tests\control_point_tests.cpp /Febuild-msvc\control_point_tests.exe /Fobuild-msvc\
if errorlevel 1 exit /b 1
build-msvc\control_point_tests.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /utf-8 /W4 /O2 /Iinclude /Ivendor src\core\fem.cpp src\core\project.cpp src\core\boundaries.cpp src\core\criteria.cpp src\core\solver.cpp src\core\control_points.cpp src\core\metrics.cpp tests\metrics_tests.cpp /Febuild-msvc\metrics_tests.exe /Fobuild-msvc\
if errorlevel 1 exit /b 1
build-msvc\metrics_tests.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /utf-8 /W4 /O2 /Iinclude /Ivendor src\core\fem.cpp src\core\project.cpp src\core\boundaries.cpp src\core\criteria.cpp src\core\solver.cpp src\core\control_points.cpp src\core\metrics.cpp src\core\constraint_check.cpp tests\constraint_check_tests.cpp /Febuild-msvc\constraint_check_tests.exe /Fobuild-msvc\
if errorlevel 1 exit /b 1
build-msvc\constraint_check_tests.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /utf-8 /W4 /O2 /Iinclude /Ivendor src\core\fem.cpp src\core\project.cpp src\core\boundaries.cpp src\core\criteria.cpp src\core\solver.cpp src\core\control_points.cpp src\core\metrics.cpp src\core\constraint_check.cpp src\core\ranking.cpp tests\ranking_tests.cpp /Febuild-msvc\ranking_tests.exe /Fobuild-msvc\
if errorlevel 1 exit /b 1
build-msvc\ranking_tests.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /utf-8 /W4 /O2 /Iinclude /Ivendor src\core\fem.cpp src\core\project.cpp src\core\boundaries.cpp src\core\criteria.cpp src\core\solver.cpp src\core\control_points.cpp src\core\metrics.cpp src\core\constraint_check.cpp src\core\ranking.cpp src\core\decision.cpp tests\decision_tests.cpp /Febuild-msvc\decision_tests.exe /Fobuild-msvc\
if errorlevel 1 exit /b 1
build-msvc\decision_tests.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /utf-8 /W4 /O2 /Iinclude /Ivendor src\core\fem.cpp src\core\project.cpp src\core\boundaries.cpp src\core\criteria.cpp src\core\solver.cpp src\core\control_points.cpp src\core\metrics.cpp src\core\constraint_check.cpp src\core\ranking.cpp src\core\decision.cpp src\core\csv.cpp tests\csv_tests.cpp /Febuild-msvc\csv_tests.exe /Fobuild-msvc\
if errorlevel 1 exit /b 1
build-msvc\csv_tests.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /utf-8 /W4 /Iinclude /Ivendor src\core\fem.cpp src\core\project.cpp src\core\boundaries.cpp src\core\criteria.cpp src\cli.cpp /Febuild-msvc\lockingvalve_cli.exe /Fobuild-msvc\
exit /b %errorlevel%
