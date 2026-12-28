cmake_minimum_required(VERSION 3.20)
project(jacobi_lab6 LANGUAGES CXX)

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


add_executable(jacobi main.cpp common.hpp)
target_compile_features(jacobi PRIVATE cxx_std_17)
target_compile_options(jacobi PRIVATE -O1 -mavx2 -Wall -Wextra)
target_include_directories(jacobi PRIVATE "${MPI_INCLUDE}")
target_link_libraries(jacobi PRIVATE "${MPI_LIB}" OpenMP::OpenMP_CXX)
get_filename_component(MPI_BIN "${MPI_EXEC}" DIRECTORY)
if(EXISTS "${MPI_BIN}/msmpi.dll")
  add_custom_command(TARGET jacobi POST_BUILD COMMAND ${CMAKE_COMMAND} -E
      copy_if_different "${MPI_BIN}/msmpi.dll" "$<TARGET_FILE_DIR:jacobi>" VERBATIM)
endif()
add_custom_target(run COMMAND "$<TARGET_FILE:jacobi>" omp 128 6 1 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" DEPENDS jacobi)
