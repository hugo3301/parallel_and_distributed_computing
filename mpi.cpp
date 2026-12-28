#include "matrix.hpp"
#include <iostream>
#include <thread>
#include <algorithm>
#include <iomanip>
#include <numeric>
#include <mpi.h>

int main(int argc, char** argv) {
    MPI_Init(&argc, &argv);
    int rank = 0, peers = 0;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &peers);
    int n = 0;
    if (rank == 0) try { n = size_arg(argc, argv); }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; }
    MPI_Bcast(&n, 1, MPI_INT, 0, MPI_COMM_WORLD);
    if (!n) { MPI_Finalize(); return 1; }
    // Число элементов и смещение блока каждого процесса.
    std::vector<int> count(peers), off(peers);
    for (int i = 0; i < peers; ++i) {
        count[i] = (n / peers + (i < n % peers)) * n;
        if (i) off[i] = off[i-1] + count[i-1];
    }
    std::vector<Cell> a, b(n*n);
    std::vector<Result> c, ref;
    if (rank == 0) {
        auto pair = inputs(n);
        a = std::move(pair.first);
        b = std::move(pair.second);
        c.resize(n*n);
        ref.resize(n*n);
    }
    std::vector<Cell> local_a(count[rank]);
    std::vector<Result> local_c(count[rank]);
    // Рассылаем транспонированную B и отдельные строки A.
    MPI_Barrier(MPI_COMM_WORLD);
    const double t = MPI_Wtime();
    MPI_Bcast(b.data(), n*n, MPI_INT8_T, 0, MPI_COMM_WORLD);
    Cell dummy_a = 0; Result dummy_c = 0;
    MPI_Scatterv(a.data(), count.data(), off.data(), MPI_INT8_T,
                 local_a.empty() ? &dummy_a : local_a.data(), count[rank], MPI_INT8_T, 0, MPI_COMM_WORLD);
    multiply_rows(local_a.data(), b.data(), local_c.data(), count[rank]/n, n);
    MPI_Gatherv(local_c.empty() ? &dummy_c : local_c.data(), count[rank], MPI_INT32_T, c.data(),
                count.data(), off.data(), MPI_INT32_T, 0, MPI_COMM_WORLD);
    const double local = (MPI_Wtime() - t) * 1000;
    double elapsed = 0;
    MPI_Reduce(&local, &elapsed, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);
    // Завершаем обмен до измерения времени остальных версий.
    MPI_Finalize();
    bool valid = true;
    if (rank == 0) {
        const auto start = Clock::now();
        multiply_rows(a.data(), b.data(), ref.data(), n, n);
        const auto cpu = ms(start, Clock::now());
        valid = c == ref;
        double threads = 0, omp = 0;
        // Сравнение с ЛР1 и ЛР2 на шести физических ядрах.
        if (peers == 6) {
            std::vector<std::thread> workers;
            std::fill(c.begin(), c.end(), 0);
            auto begin = Clock::now();
            for (int i = 0; i < peers; ++i)
                workers.emplace_back(multiply_rows, a.data()+off[i], b.data(),
                                     c.data()+off[i], count[i]/n, n);
            for (auto& worker : workers) worker.join();
            threads = ms(begin, Clock::now());
            if (c != ref) valid = false;
            std::fill(c.begin(), c.end(), 0);
            begin = Clock::now();
            #pragma omp parallel for schedule(static) num_threads(6)
            for (int i = 0; i < n; ++i)
                multiply_rows(a.data()+i*n, b.data(), c.data()+i*n, 1, n);
            omp = ms(begin, Clock::now());
            if (c != ref) valid = false;
        }
        std::cout << std::fixed << std::setprecision(3) << "n=" << n << " ranks=" << peers << " cpu_ms=" << cpu
                  << " mpi_ms=" << elapsed << " threads_ms=" << threads << " omp_ms=" << omp << " match=" << valid
                  << " checksum=" << std::accumulate(ref.begin(), ref.end(), std::int64_t{0}) << '\n';
    }

    return valid ? 0 : 2;
}
