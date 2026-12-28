$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
    if ($LASTEXITCODE) { throw 'CMake configuration failed' }
    cmake --build build --target task2
    if ($LASTEXITCODE) { throw 'Build failed' }
    # Используем тот же mpiexec, который нашёл CMake при настройке проекта.
    $mpi = (Select-String '^MPI_EXEC:FILEPATH=' build/CMakeCache.txt).Line.Split('=',2)[1]
    $log = @()
    # Сначала десять запусков на шести процессах, затем три прохода по нечётным значениям p.
    foreach ($p in (@(6) * 10 + @(1,3,5,7,9,11,11,9,7,5,3,1,1,3,5,7,9,11))) {
        $line = & $mpi -n $p .\build\task2.exe
        # Добавляем замер в журнал только после проверки размера, числа процессов и совпадения матриц.
        if ($LASTEXITCODE -ne 0 -or $line -notmatch "^n=2048 ranks=$p .* match=1 checksum=") {
            throw "MPI check failed: $line"
        }
        Write-Host $line
        $log += $line
    }
    $log | Set-Content results.txt -Encoding ascii
} finally {
    Pop-Location
}
