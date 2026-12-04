cmake_minimum_required(VERSION 3.10.0)
project(simd_threads LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Без оптимизации во всех конфигурациях сборки.
set(CMAKE_CXX_FLAGS_DEBUG "-O0 -g")
set(CMAKE_CXX_FLAGS_RELEASE "-O0 -DNDEBUG")
set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "-O0 -g -DNDEBUG")
set(CMAKE_CXX_FLAGS_MINSIZEREL "-O0 -DNDEBUG")

find_package(Threads REQUIRED)

add_executable(simd_threads
    main.cpp
    single.cpp
    threads.cpp
    threads_simd.cpp
    matrix.cpp
)

target_link_libraries(simd_threads PRIVATE Threads::Threads)

# Отключаем автовекторизацию, чтобы отдельно сравнить обычный цикл и ручной SIMD.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(simd_threads PRIVATE
        -fno-tree-vectorize)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(simd_threads PRIVATE
        -fno-vectorize -fno-slp-vectorize)
endif()

# AVX2 включён атрибутом target только у sum_range_simd в threads_simd.cpp.


