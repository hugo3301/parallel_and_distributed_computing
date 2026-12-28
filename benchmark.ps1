param([switch]$Resume)
$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try {
    cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
    if($LASTEXITCODE){throw 'configure'}
    cmake --build build --target jacobi
    if($LASTEXITCODE){throw 'build'}
    $mpi=(Select-String '^MPI_EXEC:FILEPATH=' build/CMakeCache.txt).Line.Split('=',2)[1]
    New-Item -ItemType Directory -Force results | Out-Null
    Set-Location results
    function Invoke-JacobiSeries($method,$size,$workers,$interval=1){
        $id="${method}_${size}_${workers}_${interval}"
        # При возобновлении нужны и десять замеров, и поле температур последнего запуска.
        if($Resume -and (Test-Path "$id.csv") -and (Test-Path "$id.bin") -and (Import-Csv "$id.csv").Count -eq 10){return}
        Write-Host "$id $(Get-Date -Format HH:mm:ss)"
        $parameters=@($method,$size,$workers,10,'0.001',10000,100,$interval)
        if($method -eq 'mpi'){
            $opts=@()
            if($workers -eq 12){$opts=@("-affinity")}
            & $mpi @opts -n $workers ..\build\jacobi.exe @parameters > "$id.txt"
        } else {
            & ..\build\jacobi.exe @parameters > "$id.txt"
        }
        if($LASTEXITCODE){throw $id}
        Get-Content "$id.txt" -Tail 1
        if($size -le 256 -and $interval -eq 1 -and $method -ne 'seq'){
            # Сравниваем содержимое всей сетки с последовательной версией через хеши бинарных файлов.
            if((Get-FileHash "$id.bin").Hash -ne (Get-FileHash "seq_${size}_1_1.bin").Hash){throw "Mismatch $id"}
        }
    }
    foreach($size in 128,256,512,1024){
        Invoke-JacobiSeries seq $size 1
        foreach($workers in 1..12){Invoke-JacobiSeries omp $size $workers}
        foreach($workers in 1..12){Invoke-JacobiSeries mpi $size $workers}
        if($size -eq 256){
            # На одной сетке с шестью исполнителями отдельно проверяем расписание, collapse и интервал K.
            Invoke-JacobiSeries dynamic $size 6
            Invoke-JacobiSeries collapse $size 6
            Invoke-JacobiSeries omp $size 6 10
            Invoke-JacobiSeries mpi $size 6 10
        }
    }
} finally {Pop-Location}

