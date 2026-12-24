# ЛР3. Распределённые вычисления с MPI, вариант 6

Задания 2 и 3. Умножение матриц 4096 × 4096. Входные данные int8_t, результат int32_t.

## Запуск в Windows

Нужны MSYS2 UCRT64 с g++ и mingw32-make в PATH, CMake 3.20 или новее, Microsoft MPI Runtime и SDK, процессор x64 с AVX2. Для локального комплекта вместо системной установки можно указать при конфигурации `-DMSMPI_ROOT="путь к каталогу с bin, include и lib"`.

Откройте каталог с CMakeLists.txt в VS Code и нажмите **Ctrl+Shift+B**. Задача собирает Release и запускает шесть MPI-процессов. Для навигации по заголовкам используются расширения Microsoft C/C++ и CMake Tools.

Те же действия в PowerShell

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target run
```

Запуск build\task2.exe напрямую создаёт один процесс. Цель run вызывает mpiexec.exe с параметром -n 6. Для десяти измерений после конфигурации выполните

```powershell
1..10 | ForEach-Object { cmake --build build --config Release --target run }
```

## Факультативное задание

Для шести физических ядер p меняется от 1 до 12 с шагом 2.

```powershell
1,3,5,7,9,11 | ForEach-Object { cmake --build build --config Release --target "run$_" }
```

## Результаты

Серия для отчёта выполнена с MSVC 19.51 до перехода на MinGW. Для повторения этой сборки в Visual Studio используйте отдельный каталог: `cmake -S . -B build-msvc -A x64`, затем `cmake --build build-msvc --config Release --target run`.

В results.txt сохранены 10 запусков на шести процессах и шесть точек для графика. Время дано в миллисекундах. cpu_ms — один поток, mpi_ms — максимальное время процесса с учётом рассылки и сбора данных. Время сборки проекта и запуска mpiexec в замеры не входит.

При шести процессах программа также проверяет std::thread и OpenMP. При других значениях p поля threads_ms и omp_ms равны нулю. Значение match=1 означает, что все выполненные реализации совпали с однопоточной по каждому элементу.
