#include "compact_mpi.hpp"

#include <chrono>
#include <climits>
#include <cstdint>
#include <stdexcept>
#include <vector>

uint32_t compact_mpi(
    const int32_t* in,
    size_t n,
    int32_t lo,
    int32_t hi,
    int32_t* out,
    uint8_t* mask,
    uint32_t* index,
    PhaseTimes* times,
    MPI_Comm comm
) {
    using clock = std::chrono::steady_clock;

    int rank = 0;
    int process_count = 0;
    MPI_Comm_rank(comm, &rank);
    MPI_Comm_size(comm, &process_count);

    uint64_t global_n = rank == 0 ? static_cast<uint64_t>(n) : 0;
    MPI_Bcast(&global_n, 1, MPI_UINT64_T, 0, comm);
    MPI_Bcast(&lo, 1, MPI_INT32_T, 0, comm);
    MPI_Bcast(&hi, 1, MPI_INT32_T, 0, comm);

    int invalid_arguments = global_n > static_cast<uint64_t>(UINT32_MAX) ||
                            global_n > static_cast<uint64_t>(INT_MAX);
    if (rank == 0 && global_n != 0 &&
        (in == nullptr || out == nullptr || mask == nullptr || index == nullptr)) {
        invalid_arguments = 1;
    }
    MPI_Bcast(&invalid_arguments, 1, MPI_INT, 0, comm);
    if (invalid_arguments) {
        throw std::invalid_argument(
            "compact_mpi wymaga n <= INT_MAX oraz niepustych buforow na randze 0");
    }

    const size_t total_size = static_cast<size_t>(global_n);
    const size_t process_size = static_cast<size_t>(process_count);
    const size_t base_size = total_size / process_size;
    const size_t remainder = total_size % process_size;

    std::vector<int> input_counts(process_size);
    std::vector<int> input_displacements(process_size);
    for (int process = 0; process < process_count; ++process) {
        const size_t p = static_cast<size_t>(process);
        const size_t count = base_size + (p < remainder ? 1 : 0);
        input_counts[p] = static_cast<int>(count);
        input_displacements[p] = static_cast<int>(p * base_size + (p < remainder ? p : remainder));
    }

    const size_t local_size = static_cast<size_t>(input_counts[rank]);
    std::vector<int32_t> local_in(local_size);
    std::vector<uint8_t> local_mask(local_size);
    std::vector<uint32_t> local_index(local_size);

    const auto mask_start = clock::now();
    int32_t dummy_input = 0;
    uint8_t dummy_mask = 0;
    uint32_t dummy_index = 0;
    MPI_Scatterv(
        rank == 0 && total_size != 0 ? in : &dummy_input,
        input_counts.data(),
        input_displacements.data(),
        MPI_INT32_T,
        local_in.empty() ? &dummy_input : local_in.data(),
        input_counts[rank],
        MPI_INT32_T,
        0,
        comm
    );

    for (size_t i = 0; i < local_size; ++i) {
        local_mask[i] = static_cast<uint8_t>(local_in[i] >= lo && local_in[i] <= hi);
    }
    const auto mask_end = clock::now();

    uint32_t local_count = 0;
    for (size_t i = 0; i < local_size; ++i) {
        local_index[i] = local_count;
        local_count += local_mask[i];
    }

    uint32_t global_offset = 0;
    MPI_Exscan(&local_count, &global_offset, 1, MPI_UINT32_T, MPI_SUM, comm);
    if (rank == 0) {
        global_offset = 0;
    }

    uint32_t total_count = 0;
    MPI_Allreduce(&local_count, &total_count, 1, MPI_UINT32_T, MPI_SUM, comm);

    for (size_t i = 0; i < local_size; ++i) {
        local_index[i] += global_offset;
    }

    const auto scan_end = clock::now();

    std::vector<int32_t> local_out(local_count);
    for (size_t i = 0; i < local_size; ++i) {
        if (local_mask[i]) {
            local_out[local_index[i] - global_offset] = local_in[i];
        }
    }

    std::vector<int> output_counts;
    std::vector<int> output_displacements;
    if (rank == 0) {
        output_counts.resize(process_size);
        output_displacements.resize(process_size);
    }
    const int local_output_count = static_cast<int>(local_count);
    MPI_Gather(
        &local_output_count, 1, MPI_INT,
        rank == 0 ? output_counts.data() : nullptr, 1, MPI_INT,
        0, comm
    );

    if (rank == 0) {
        int output_displacement = 0;
        for (int process = 0; process < process_count; ++process) {
            output_displacements[static_cast<size_t>(process)] = output_displacement;
            output_displacement += output_counts[static_cast<size_t>(process)];
        }
    }

    MPI_Gatherv(
        local_mask.empty() ? &dummy_mask : local_mask.data(),
        input_counts[rank],
        MPI_UINT8_T,
        rank == 0 && total_size != 0 ? mask : &dummy_mask,
        input_counts.data(),
        input_displacements.data(),
        MPI_UINT8_T,
        0,
        comm
    );
    MPI_Gatherv(
        local_index.empty() ? &dummy_index : local_index.data(),
        input_counts[rank],
        MPI_UINT32_T,
        rank == 0 && total_size != 0 ? index : &dummy_index,
        input_counts.data(),
        input_displacements.data(),
        MPI_UINT32_T,
        0,
        comm
    );

    int32_t dummy_output = 0;
    MPI_Gatherv(
        local_out.empty() ? &dummy_output : local_out.data(),
        local_output_count,
        MPI_INT32_T,
        rank == 0 && total_count != 0 ? out : &dummy_output,
        rank == 0 ? output_counts.data() : nullptr,
        rank == 0 ? output_displacements.data() : nullptr,
        MPI_INT32_T,
        0,
        comm
    );

    const auto scatter_end = clock::now();

    double local_times[3] = {
        std::chrono::duration<double>(mask_end - mask_start).count(),
        std::chrono::duration<double>(scan_end - mask_end).count(),
        std::chrono::duration<double>(scatter_end - scan_end).count()
    };
    double max_times[3] = {};
    MPI_Allreduce(local_times, max_times, 3, MPI_DOUBLE, MPI_MAX, comm);
    if (times != nullptr) {
        times->mask_s = max_times[0];
        times->scan_s = max_times[1];
        times->scatter_s = max_times[2];
    }

    return total_count;
}
