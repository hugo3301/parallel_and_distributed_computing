cmake_minimum_required(VERSION 3.20)
project(mpi_lab3 LANGUAGES CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Select a 64-bit compiler")
endif()
find_package(OpenMP REQUIRED)
# Microsoft MPI: системная установка или локальный комплект SDK и Runtime.
set(MSMPI_ROOT "$ENV{LOCALAPPDATA}/Programs/MSMPI-10.1.1/Library" CACHE PATH "Microsoft MPI prefix")
find_path(MPI_INCLUDE mpi.h HINTS "$ENV{MSMPI_INC}" "${MSMPI_ROOT}/include"
    "C:/Program Files (x86)/Microsoft SDKs/MPI/Include" REQUIRED)
find_library(MPI_LIB msmpi HINTS "$ENV{MSMPI_LIB64}" "${MSMPI_ROOT}/lib"
    "C:/Program Files (x86)/Microsoft SDKs/MPI/Lib/x64" REQUIRED)
find_program(MPI_EXEC mpiexec HINTS "$ENV{MSMPI_BIN}" "${MSMPI_ROOT}/bin"
    "C:/Program Files/Microsoft MPI/Bin" REQUIRED)

add_executable(task2 mpi.cpp matrix.hpp)
target_compile_features(task2 PRIVATE cxx_std_17)
if(MSVC)
    target_compile_options(task2 PRIVATE /utf-8 /Od)
else()
    target_compile_options(task2 PRIVATE -O0 -fno-tree-vectorize -Wall -Wextra)
endif()
set_target_properties(task2 PROPERTIES EXPORT_COMPILE_COMMANDS ON)
target_include_directories(task2 PRIVATE "${MPI_INCLUDE}")
target_link_libraries(task2 PRIVATE "${MPI_LIB}" OpenMP::OpenMP_CXX)

get_filename_component(MPI_BIN "${MPI_EXEC}" DIRECTORY)
if(EXISTS "${MPI_BIN}/msmpi.dll")
    add_custom_command(TARGET task2 POST_BUILD COMMAND ${CMAKE_COMMAND} -E
        copy_if_different "${MPI_BIN}/msmpi.dll" "$<TARGET_FILE_DIR:task2>" VERBATIM)
endif()

function(mpi_run target processes)
    add_custom_target(${target}
        COMMAND "${MPI_EXEC}" -n ${processes} "$<TARGET_FILE:task2>"
        DEPENDS task2 VERBATIM)
endfunction()

mpi_run(run 6)
foreach(p RANGE 1 11 2)
    mpi_run(run${p} ${p})
endforeach()
