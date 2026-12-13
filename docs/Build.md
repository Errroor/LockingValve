# Сборка LockingValve на Windows x64

## Подготовка

Установите инструменты для разработки классических приложений на C++ в Visual Studio 2022 или Build Tools, MSVC x64 и Windows SDK. Нужны CMake от 3.21, Ninja, Qt 6 для MSVC x64 с Widgets, Svg, Concurrent и Test, Python 3 и Microsoft MPI SDK вместе с Microsoft MPI Runtime. Версия Qt в команде ниже служит примером. Путь должен вести к каталогу установленного комплекта с файлом `bin\windeployqt.exe`.

Распакуйте исходники в отдельную папку. Корень проекта содержит CMakeLists.txt, scripts, src и tests. Старый кэш CMake с другого компьютера использовать нельзя. Откройте **x64 Native Tools Command Prompt for VS 2022** в корне исходников. При наличии нескольких MPI проверьте, что первым найден Microsoft MPI.

```bat
set "QT_ROOT=C:\Qt\6.12.1\msvc2022_64"
set "PATH=C:\Qt\Tools\CMake_64\bin;C:\Qt\Tools\Ninja;%PATH%"
where cl cmake ninja python mpiexec
scripts\build-windows.cmd
```

Сценарий настраивает Release с Ninja, собирает приложение и решатели, запускает CTest, устанавливает их и копирует зависимости Qt через windeployqt. После успешного завершения запустите

```bat
build-qt\app\lockingvalve.exe
```

При переносе приложения сохраните весь каталог app вместе с плагинами и решателями. На целевом компьютере требуется MS-MPI Runtime для параллельного запуска. Если SDK отсутствует, для отдельной последовательной сборки вызовите `scripts\build-windows.cmd -DLOCKINGVALVE_BUILD_MPI=OFF` с чистым каталогом сборки и установки. В этом варианте сравнение с MPI недоступно.

## Повторная проверка

```bat
set "PATH=%QT_ROOT%\bin;%PATH%"
ctest --test-dir build-qt --output-on-failure
python tests\nir\verify.py
python tests\nir\model_checks.py
python tests\nir\reference.py
python tests\nir\benchmark.py
python tests\nir\benchmark_eight.py
```

Запускайте проверки НИР из корня проекта после сборки с MPI. Скрипты ожидают файлы heat_serial.exe и heat_mpi.exe в build-qt и обновляют протоколы *_latest в корне. Для сохранения прежних протоколов используйте отдельную копию. Последний скрипт требует восемь доступных процессов и файлы предыдущего замера. Для независимого решения нужны NumPy и для разреженного LU SciPy. Эти пакеты используются только проверочным скриптом. Для снимков задайте `LOCKINGVALVE_REVIEW_DIRECTORY` с новым каталогом и `QT_SCALE_FACTOR` равным 1, 1.25 или 1.5, затем выполните `build-qt\gui_tests.exe femMainWorkflowComparesSavesAndExportsPhysicalNodes`.

Для снимков объемной модели укажите переменную LV_VIEW_SHOTS с путем к существующей папке и выполните `build-qt\gui_tests.exe femGeometryPreview valvePlaybackAndLivePreview`. Для проверки без физического дисплея задайте `QT_QPA_PLATFORM=offscreen`. [Ранее выполненные проверки Linux](Verification-FEM.md).
