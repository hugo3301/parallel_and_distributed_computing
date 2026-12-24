cmake_minimum_required(VERSION 3.16)
project(openmp_lab2 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
#поиск в системе поддержки openmp или оставновка
find_package(OpenMP REQUIRED)
find_package(Threads REQUIRED)
add_executable(task1 task1.cpp)
add_executable(task2 task2.cpp)
foreach(task task1 task2)
#подключает к цели флаги и библиотеки OpenMP
target_link_libraries(${task} PRIVATE OpenMP::OpenMP_CXX Threads::Threads)
# оптимизация и автоматическая векторизация отключены.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  target_compile_options(${task} PRIVATE -O0 -g -fno-tree-vectorize -Wall -Wextra)
else()
  message(FATAL_ERROR "Use the MSYS2 UCRT64 GCC toolchain, as in lab 1")
endif()
endforeach()
