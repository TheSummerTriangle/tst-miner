// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone Phase 2H.4 experiment. Compile with nvcc -std=c++20 -O3
// -arch=sm_86 -Iinclude tools/cuda_first_incidence_probe.cu
#include "../src/cuda/kernels.cu"

#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
__device__ void classify(Edge edge, unsigned* witness, Edge* dst, unsigned* counts,
                         unsigned cap, unsigned bits, unsigned* error) {
    auto* slot = witness + edge.u;
    const unsigned observed = atomicCAS(slot, 0u, edge.v + 2);
    if (!observed) return;
    if (observed != 1) {
        const unsigned prior = atomicExch(slot, 1u);
        if (prior != 1) v2_append({edge.u, prior - 2}, dst, counts, cap, bits, 1, error);
    }
    v2_append(edge, dst, counts, cap, bits, 1, error);
}

__global__ void fused_first_pass(Keys keys, unsigned mask, unsigned begin, unsigned count,
                                unsigned* witness, Edge* dst, unsigned* counts,
                                unsigned cap, unsigned bits, unsigned* error) {
    const unsigned i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= count / 64) return;
    const unsigned first = begin + 64 * i;
    Keys state = keys;
    std::uint64_t last = 0;
    for (unsigned j = 0; j < 64; ++j) last = advance(state, first + j);
    state = keys;
    for (unsigned j = 0; j < 64; ++j) {
        auto raw = advance(state, first + j);
        if (j < 63) raw ^= last;
        classify({static_cast<unsigned>(raw) & mask, static_cast<unsigned>(raw >> 32) & mask},
                 witness, dst, counts, cap, bits, error);
    }
}

__global__ void adversarial(unsigned* witness, Edge* dst, unsigned* counts,
                            unsigned cap, unsigned* error) {
    // 1024 parallel copies, a singleton, and a two-edge non-parallel group.
    classify({0, 0}, witness, dst, counts, cap, 5, error);
    if (blockIdx.x == 0 && threadIdx.x == 0) {
        classify({1, 0}, witness, dst, counts, cap, 5, error);
        classify({2, 0}, witness, dst, counts, cap, 5, error);
        classify({2, 1}, witness, dst, counts, cap, 5, error);
    }
}

void check(cudaError_t status) {
    if (status != cudaSuccess) throw std::runtime_error(cudaGetErrorString(status));
}

template<class T> class Buffer {
public:
    explicit Buffer(std::size_t elements) { check(cudaMalloc(&data, elements * sizeof(T))); }
    ~Buffer() { cudaFree(data); }
    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;
    T* data = nullptr;
};

class Event {
public:
    Event() { check(cudaEventCreate(&value)); }
    ~Event() { cudaEventDestroy(value); }
    Event(const Event&) = delete;
    Event& operator=(const Event&) = delete;
    cudaEvent_t value{};
};

void verify_adversarial() {
    Buffer<unsigned> witness(32), status(2);
    Buffer<Edge> output(1027);
    for (unsigned cap : {1027u, 1u}) {
        check(cudaMemset(witness.data, 0, 32 * sizeof(unsigned)));
        check(cudaMemset(status.data, 0, 2 * sizeof(unsigned)));
        adversarial<<<4, 256>>>(witness.data, output.data, status.data, cap, status.data + 1);
        check(cudaGetLastError());
        std::array<unsigned, 2> result{};
        check(cudaMemcpy(result.data(), status.data, sizeof(result), cudaMemcpyDeviceToHost));
        if (result[0] != 1026 || result[1] != (cap == 1))
            throw std::runtime_error("collision or checked overflow discrepancy");
        if (cap == 1) continue;
        std::array<Edge, 1026> edges{};
        check(cudaMemcpy(edges.data(), output.data, sizeof(edges), cudaMemcpyDeviceToHost));
        unsigned copies = 0, a = 0, b = 0;
        for (auto edge : edges) {
            copies += edge.u == 0 && edge.v == 0;
            a += edge.u == 2 && edge.v == 0;
            b += edge.u == 2 && edge.v == 1;
        }
        if (copies != 1024 || a != 1 || b != 1) throw std::runtime_error("parallel-edge mismatch");
    }
}

class Probe {
public:
    Probe(unsigned edge_bits, Keys keys)
        : keys_(keys), n_(1u << edge_bits), local_(std::min(14u, edge_bits)),
          buckets_(n_ >> local_), full_cap_((9u << local_) / 8 - 1),
          out_cap_((3u << local_) / 4 - 1), later_cap_((1u << (local_ - 1)) - 1),
          output_(std::size_t{buckets_} * out_cap_), counts_(2 * buckets_ + 2) {}

    void run(bool trial, void* arena, bool report) {
        auto* input_counts = counts_.data;
        auto* output_counts = input_counts + buckets_;
        auto* error = output_counts + buckets_;
        auto* removed = error + 1;
        check(cudaEventRecord(start_.value));
        check(cudaMemsetAsync(counts_.data, 0, (2 * buckets_ + 2) * sizeof(unsigned)));
        auto* witness = static_cast<unsigned*>(arena);
        auto* input = static_cast<Edge*>(arena);
        if (trial) check(cudaMemsetAsync(witness, 0, std::size_t{n_} * sizeof(unsigned)));
        const unsigned chunk = std::min(n_, 1u << 20);
        for (unsigned begin = 0; begin < n_; begin += chunk) {
            const unsigned blocks = (chunk / 64 + 255) / 256;
            if (trial) {
                fused_first_pass<<<blocks, 256>>>(keys_, n_ - 1, begin, chunk, witness,
                                                output_.data, output_counts, out_cap_, local_, error);
            } else {
                tst_v2_generate<<<blocks, 256>>>(keys_.s[0], keys_.s[1], keys_.s[2], keys_.s[3],
                                                n_ - 1, begin, chunk, input, input_counts,
                                                full_cap_, local_, error);
            }
            check(cudaGetLastError());
            if ((begin / chunk + 1) % 32 == 0) check(cudaStreamSynchronize(nullptr));
        }
        if (!trial) {
            check(cudaEventRecord(generated_.value));
            check(cudaStreamSynchronize(nullptr));
            verify_status();
            tst_v2_trim<<<buckets_, 256>>>(input, output_.data, input_counts, output_counts,
                                         full_cap_, out_cap_, local_, 0, 0, error, removed);
            check(cudaGetLastError());
        }
        check(cudaEventRecord(end_.value));
        check(cudaEventSynchronize(end_.value));
        verify_status();
        if (!report) return;
        float total = 0, generation = 0;
        check(cudaEventElapsedTime(&total, start_.value, end_.value));
        if (!trial) check(cudaEventElapsedTime(&generation, start_.value, generated_.value));
        const auto counts = populations(output_counts, out_cap_);
        std::cout << (trial ? "trial" : "control") << " total_ms=" << total
                  << " gen_ms=" << generation << " survivors="
                  << std::accumulate(counts.begin(), counts.end(), std::uint64_t{0}) << '\n';
    }

    void screen() {
        const auto full_slots = std::size_t{buckets_} * full_cap_;
        std::vector<std::uint64_t> expected;
        std::vector<unsigned> first_counts, second_counts;
        {
            Buffer<Edge> arena(full_slots);
            run(false, arena.data, false);
            run(true, arena.data, false);
            for (unsigned pair = 0; pair < (n_ == (1u << 29) ? 3u : 1u); ++pair) {
                run(pair % 2 != 0, arena.data, true);
                run(pair % 2 == 0, arena.data, true);
            }
            run(false, arena.data, false);
            first_counts = populations(counts_.data + buckets_, out_cap_);
            expected.reserve(static_cast<std::size_t>(std::accumulate(first_counts.begin(),
                             first_counts.end(), std::uint64_t{0})));
            visit_buckets(output_.data, out_cap_, first_counts, [&](const auto& keys) {
                expected.insert(expected.end(), keys.begin(), keys.end());
            });
            second_counts = second_pass(arena.data);
        }
        // Reuse the witness allocation as the U destination after pass one.
        Buffer<unsigned> arena(n_);
        run(true, arena.data, false);
        const auto actual = populations(counts_.data + buckets_, out_cap_);
        if (actual != first_counts) throw std::runtime_error("first-pass bucket population mismatch");
        auto position = expected.cbegin();
        visit_buckets(output_.data, out_cap_, actual, [&](const auto& keys) {
            if (!std::equal(keys.begin(), keys.end(), position))
                throw std::runtime_error("first-pass endpoint multiset mismatch");
            position += keys.size();
        });
        if (second_pass(reinterpret_cast<Edge*>(arena.data)) != second_counts)
            throw std::runtime_error("second-pass bucket population mismatch");
        std::cout << "exact_first_pass=" << expected.size()
                  << " second_pass=" << std::accumulate(second_counts.begin(), second_counts.end(), std::uint64_t{0})
                  << " second_pass_largest_bucket=" << *std::max_element(second_counts.begin(), second_counts.end());
        print_trial_bytes();
    }

    void screen_trial_allocation() {
        Buffer<unsigned> arena(n_);
        for (unsigned i = 0; i < 3; ++i) {
            run(true, arena.data, true);
            const auto counts = second_pass(reinterpret_cast<Edge*>(arena.data));
            std::cout << "second_pass=" << std::accumulate(counts.begin(), counts.end(), std::uint64_t{0});
            print_trial_bytes();
        }
    }

private:
    void print_trial_bytes() const {
        std::cout << " trial_stage_bytes=" << std::size_t{n_} * sizeof(unsigned)
                    + std::size_t{buckets_} * out_cap_ * sizeof(Edge)
                    + (2 * buckets_ + 2) * sizeof(unsigned) << '\n';
    }

    void verify_status() const {
        unsigned error = 0;
        check(cudaMemcpy(&error, counts_.data + 2 * buckets_, sizeof(error), cudaMemcpyDeviceToHost));
        if (error) throw std::runtime_error("bucket overflow");
    }

    std::vector<unsigned> populations(unsigned* source, unsigned cap) const {
        std::vector<unsigned> counts(buckets_);
        check(cudaMemcpy(counts.data(), source, counts.size() * sizeof(unsigned), cudaMemcpyDeviceToHost));
        if (*std::max_element(counts.begin(), counts.end()) > cap)
            throw std::runtime_error("oversized bucket");
        return counts;
    }

    std::vector<unsigned> second_pass(Edge* dst) {
        check(cudaMemsetAsync(counts_.data, 0, buckets_ * sizeof(unsigned)));
        auto* error = counts_.data + 2 * buckets_;
        check(cudaMemsetAsync(error + 1, 0, sizeof(unsigned)));
        tst_v2_trim<<<buckets_, 256>>>(output_.data, dst, counts_.data + buckets_, counts_.data,
                                      out_cap_, later_cap_, local_, 1, 0, error, error + 1);
        check(cudaGetLastError());
        verify_status();
        return populations(counts_.data, later_cap_);
    }

    template<class Visit>
    void visit_buckets(const Edge* source, unsigned cap, const std::vector<unsigned>& counts, Visit visit) {
        constexpr unsigned group = 128;
        std::vector<Edge> slab(std::size_t{std::min(group, buckets_)} * cap);
        std::vector<std::uint64_t> keys;
        keys.reserve(cap);
        for (unsigned first = 0; first < buckets_; first += group) {
            const unsigned batch = std::min(group, buckets_ - first);
            check(cudaMemcpy(slab.data(), source + std::size_t{first} * cap,
                             std::size_t{batch} * cap * sizeof(Edge), cudaMemcpyDeviceToHost));
            for (unsigned row = 0; row < batch; ++row) {
                keys.clear();
                for (unsigned j = 0; j < counts[first + row]; ++j) {
                    const auto edge = slab[std::size_t{row} * cap + j];
                    keys.push_back((std::uint64_t{edge.v} << 32) | edge.u);
                }
                std::sort(keys.begin(), keys.end());
                visit(keys);
            }
        }
    }

    Keys keys_;
    unsigned n_, local_, buckets_, full_cap_, out_cap_, later_cap_;
    Buffer<Edge> output_;
    Buffer<unsigned> counts_;
    Event start_, generated_, end_;
};
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 2 || argc > 3 || (argc == 3 && std::string(argv[2]) != "--trial-only"))
            throw std::invalid_argument("usage: probe EDGE_BITS (16 or 29) [--trial-only]");
        const std::string argument(argv[1]);
        std::size_t consumed = 0;
        const unsigned bits = static_cast<unsigned>(std::stoi(argument, &consumed));
        if (consumed != argument.size()) throw std::invalid_argument("invalid edge bits");
        if (bits != 16 && bits != 29) throw std::invalid_argument("expected 16 or 29 edge bits");
        // derive_keys(synthetic_job(0, 41, {bits}).pre_pow, 41); bits do not enter the hash.
        const Keys keys{{0xf38efe784999cb36ULL, 0x195d253d19c3d171ULL,
                         0x641eeb1857e97a85ULL, 0x6e26746e2ffcea4cULL}};
        verify_adversarial();
        std::cout << "edge_bits=" << bits << " duplicate_and_overflow=pass\n";
        Probe probe(bits, keys);
        if (argc == 3) probe.screen_trial_allocation();
        else probe.screen();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
