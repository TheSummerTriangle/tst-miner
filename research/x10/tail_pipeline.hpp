// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <exception>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <thread>

namespace x10 {
using Clock = std::chrono::steady_clock;

inline double seconds_since(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

struct Stage {
    Clock::time_point begin{}, end{};

    double seconds() const {
        return std::chrono::duration<double>(end - begin).count();
    }

    double overlap(Stage other) const {
        return std::max(0.0, Stage{std::max(begin, other.begin), std::min(end, other.end)}.seconds());
    }
};

struct TailTiming {
    Stage trim, search;
    double next_trim_overlap_seconds = 0;
    double wait_seconds = 0;
};

inline void check_cancelled(std::stop_token stop) {
    if (stop.stop_requested())
        throw std::runtime_error("X10 graph run cancelled");
}

// As in the CUDA V2 tail, one worker owns the CPU search and the GPU caller
// harvests the oldest tail after the next trim. The two slots are stable
// until harvest. An X10 tail supplies inputs to GPU recovery, so only the
// caller may recover, retry or publish a graph.
template <class Backend>
void run_tails(Backend& backend, unsigned count, bool async, std::stop_token stop) {
    using Attempt = typename Backend::Attempt;
    std::array<std::optional<Attempt>, 2> slots;
    Attempt* pending = nullptr;
    Attempt* searching = nullptr;
    std::exception_ptr worker_error;
    // Destruction joins before the slots or batch backend can be destroyed.
    std::jthread worker;

    auto join = [&] {
        if (!worker.joinable())
            return;
        const auto start = Clock::now();
        worker.join();
        searching->timing.wait_seconds += seconds_since(start);
        if (worker_error)
            std::rethrow_exception(worker_error);
    };

    auto finish = [&](Attempt& attempt) {
        check_cancelled(stop);
        if (!attempt.fault)
            backend.recover(attempt);
        if (attempt.fault) {
            // A deferred fault may arrive after we have parked the next
            // tail. Its copied candidates survive releasing the arena.
            join();
            check_cancelled(stop);
            backend.retry(attempt, stop);
        }
        check_cancelled(stop);
        backend.publish(attempt);
    };

    for (unsigned i = 0; i < count; ++i) {
        check_cancelled(stop);
        const auto slot = async ? i % slots.size() : 0;
        auto& current = slots[slot].emplace(backend.prepare(i, slot));
        if (pending) {
            join();
            pending->timing.next_trim_overlap_seconds =
                pending->timing.search.overlap(current.timing.trim);
        }
        check_cancelled(stop);

        const bool trim_ok = current.fault == 0;
        if (trim_ok && async) {
            searching = &current;
            worker = std::jthread([&backend, attempt = &current, &worker_error, stop] {
                try {
                    backend.search(*attempt, stop);
                } catch (...) {
                    worker_error = std::current_exception();
                }
            });
        } else if (trim_ok) {
            backend.search(current, stop);
        }

        if (pending)
            finish(*pending);
        if (trim_ok && async) {
            pending = &current;
        } else {
            // Finish a known trim fault before starting another fast graph.
            finish(current);
            pending = nullptr;
        }
    }
    join();
    if (pending)
        finish(*pending);
}
} // namespace x10
