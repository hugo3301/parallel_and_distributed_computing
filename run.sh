#!/bin/bash
set -eu
exe=$(mktemp)
trap 'rm -f "$exe"' EXIT
mpic++.openmpi -O3 -march=native -std=c++17 -fopenmp mpi.cpp -o "$exe"
export OMP_DYNAMIC=false
for p in 6 6 6 6 6 6 6 6 6 6 1 3 5 7 9 11 12; do
    line=$(mpiexec.openmpi --oversubscribe --bind-to none -n "$p" "$exe" "${1:-4096}")
    [[ "$line" == *" ranks=$p "* && "$line" == *" match=1" ]] || exit 1
    echo "$line"
done