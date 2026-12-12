# Сборка Windows и проверка

Проверенный стек: Windows x64, MSVC v143 14.44 (Visual Studio 2026), C++17, Qt 6.10.3 MSVC 2022 x64, CMake 4.4.5, Ninja 1.13.2, MS-MPI 10.1 SDK/Runtime. Часть инструментов была установлена ранее; в этой доработке установка новых библиотек не выполнялась.

Из корня проекта в cmd:

```bat
scripts\build-windows.cmd
```

Сценарий ищет VS через vswhere, вызывает vcvarsall x64, собирает Release, запускает CTest, устанавливает приложение и выполняет windeployqt. По умолчанию инструменты лежат в `%LOCALAPPDATA%\LockingValveTools`, Qt можно задать переменной QT_ROOT. LOCKINGVALVE_OUTPUT выбирает папку установки, например `build-qt/nir-preview`. CMAKE_TRY_COMPILE_CONFIGURATION=Release применяется также к пробе компилятора MPI.

Для новой машины требуются C++ Build Tools, CMake/Ninja, Qt Widgets/Svg/Concurrent/Test и MS-MPI SDK. При переносе папку установленного приложения нужно сохранять целиком. Программа не устанавливает MS-MPI незаметно. Без SDK можно явно собрать `-DLOCKINGVALVE_BUILD_MPI=OFF`; интерфейс сообщит о недоступности MPI.

Цели: lockingvalve, lockingvalve_solver, lockingvalve_mpi, lockingvalve_mpi_host, lockingvalve_cli, heat_serial, heat_mpi. Шаблон НИР: `lockingvalve_cli nir examples/nir-project.json`.

Проверки исходного комплекта НИР после сборки:

```bat
python tests\nir\verify.py
python tests\nir\model_checks.py
python tests\nir\reference.py
python tests\nir\benchmark.py
python tests\nir\benchmark_eight.py
```

Первые два теста используют стандартную библиотеку Python. Независимая матричная проверка требует NumPy; при наличии SciPy использует sparse LU и исходные сетки 16×24/32×48, иначе явно отмеченный плотный NumPy-эталон на 4×6/8×12. SciPy в проверенной среде отсутствует. Это тестовая зависимость, приложение от Python не зависит.

GUI проверяется Qt Test в offscreen, масштаб отдельного процесса задаётся QT_SCALE_FACTOR=1/1.25/1.5. LOCKINGVALVE_REVIEW_DIRECTORY включает сохранение реальных Qt-снимков. Такая проверка не заменяет просмотр на целевом рабочем столе инженером.

[Фактические результаты](NIR-Integration-Status.md) · [Производительность](verification/nir-2026-12-12/Performance.md).
