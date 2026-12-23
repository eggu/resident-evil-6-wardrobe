// A loop over a texture's rows on several threads: painting a stocking is the same work for every texel. Pure.
#pragma once
#include <algorithm>
#include <atomic>
#include <system_error>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

// f(y) for every y in 0..rows-1, in any order and from several threads at once: f writes its own row only and does not
// throw. The caller works too, so it all runs even when no thread can be started (a 32-bit game short of memory).
template <typename F> inline void each_row(int rows, F f) {
    const int kChunk = 8, kMost = 8; // a few rows at a time: the legs fill some rows and not others
    std::atomic<int> next{0};
    auto work = [&] {
        for (int from; (from = next.fetch_add(kChunk)) < rows;)
            for (int y = from; y < std::min(from + kChunk, rows); y++)
                f(y);
    };
    int cores = (int)std::thread::hardware_concurrency(), n = std::min({cores - 2, kMost, rows / (kChunk * 2)}); // two for the game
#ifdef _WIN32
    int priority = GetThreadPriority(GetCurrentThread()); // the parts worker's: below the game's own threads
#endif
    std::vector<std::thread> others;
    others.reserve(n > 1 ? (size_t)n - 1 : 0);
    try {
        for (int i = 1; i < n; i++)
            others.emplace_back([&] {
#ifdef _WIN32
                SetThreadPriority(GetCurrentThread(), priority);
#endif
                work();
            });
    } catch (const std::system_error &) { // fewer threads, then
    }
    work();
    for (std::thread &t : others)
        t.join();
}
