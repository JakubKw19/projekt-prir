#include "compact.hpp"
#include "compact_mpi.hpp"
#include "generate.hpp"

#include <mpi.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {

struct TestCase {
    std::string name;
    int32_t lo;
    int32_t hi;
    std::vector<int32_t> input;
};

std::vector<int32_t> oracle(const std::vector<int32_t>& input, int32_t lo, int32_t hi) {
    std::vector<int32_t> output;
    for (int32_t value : input) {
        if (value >= lo && value <= hi) {
            output.push_back(value);
        }
    }
    return output;
}

bool run_case(const TestCase* test, int rank, MPI_Comm comm) {
    const std::vector<int32_t> empty_input;
    const std::vector<int32_t>& input = rank == 0 ? test->input : empty_input;
    const size_t n = rank == 0 ? input.size() : 0;

    std::vector<int32_t> output(n);
    std::vector<uint8_t> mask(n);
    std::vector<uint32_t> index(n);
    PhaseTimes times{};

    const uint32_t count = compact_mpi(
        n == 0 ? nullptr : input.data(),
        n,
        rank == 0 ? test->lo : 0,
        rank == 0 ? test->hi : 0,
        n == 0 ? nullptr : output.data(),
        n == 0 ? nullptr : mask.data(),
        n == 0 ? nullptr : index.data(),
        rank == 0 ? &times : nullptr,
        comm
    );

    int passed = 1;
    if (rank == 0) {
        const std::vector<int32_t> expected = oracle(input, test->lo, test->hi);
        uint32_t sum = 0;
        bool valid_scan = true;
        for (size_t i = 0; i < n; ++i) {
            if (mask[i] > 1 || index[i] != sum) {
                valid_scan = false;
                break;
            }
            sum += mask[i];
        }
        const bool valid_output =
            count == expected.size() &&
            std::equal(expected.begin(), expected.end(), output.begin());
        passed = valid_scan && sum == count && valid_output;
        std::cout << (passed ? "OK: " : "BLAD: ") << test->name
                  << " (dopasowania=" << count << ")\n";
        if (!passed) {
            std::fprintf(stderr, "Niepoprawny wynik lub skan MPI.\n");
        }
        if (test->name == "milion elementow") {
            std::cout << "Czasy MPI (maksimum rangi): maska=" << times.mask_s
                      << " s, skan=" << times.scan_s
                      << " s, scatter=" << times.scatter_s << " s\n";
        }
    }
    MPI_Bcast(&passed, 1, MPI_INT, 0, comm);
    return passed != 0;
}

}  // namespace

int main(int argc, char** argv) {
    MPI_Init(&argc, &argv);
    int rank = 0;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);

    std::vector<TestCase> tests;
    if (rank == 0) {
        tests.push_back({"pusta tablica", 0, 10, {}});
        tests.push_back({"wszystkie zachowane", 5, 5, {5, 5, 5, 5}});
        tests.push_back({"brak dopasowan", 10, 20, {1, 2, 3, 4}});
        tests.push_back({"lo wieksze od hi", 5, 1, {1, 2, 3, 4}});
        tests.push_back({"stabilna kolejnosc", 2, 2, {2, 9, 2, 2, 1}});

        TestCase uneven{"rozmiar niepodzielny", -10, 10, std::vector<int32_t>(4097)};
        fill_random(uneven.input.data(), uneven.input.size(), 7u, -50, 50);
        tests.push_back(std::move(uneven));

        TestCase large{"milion elementow", 0, 99, std::vector<int32_t>(1000000)};
        fill_random(large.input.data(), large.input.size(), 42u, 0, 999);
        tests.push_back(std::move(large));
    }

    int test_count = rank == 0 ? static_cast<int>(tests.size()) : 0;
    MPI_Bcast(&test_count, 1, MPI_INT, 0, MPI_COMM_WORLD);

    bool all_passed = true;
    for (int i = 0; i < test_count; ++i) {
        const TestCase* test = rank == 0 ? &tests[static_cast<size_t>(i)] : nullptr;
        all_passed = run_case(test, rank, MPI_COMM_WORLD) && all_passed;
    }

    if (rank == 0) {
        std::cout << "MPI: " << (all_passed ? "WSZYSTKIE TESTY OK" : "BLAD") << "\n";
    }
    MPI_Finalize();
    return all_passed ? 0 : 1;
}
