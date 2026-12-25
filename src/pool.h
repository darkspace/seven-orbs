// Minimal fork-join thread pool: run(n, f) calls f(begin, end) over [0, n) in chunks.
#pragma once
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

class Pool {
public:
    explicit Pool(int helpers) {
        for (int i = 0; i < helpers; i++) th.emplace_back([this] { loop(); });
    }
    ~Pool() {
        { std::lock_guard<std::mutex> l(mu); quit = true; gen++; }
        cv.notify_all();
        for (auto& t : th) t.join();
    }
    void run(int n, int chunk, const std::function<void(int, int)>& f) {
        if (n <= chunk || th.empty()) { if (n > 0) f(0, n); return; }
        {
            std::lock_guard<std::mutex> l(mu);
            fn = &f; total = n; step = chunk; next = 0; busy = (int)th.size(); gen++;
        }
        cv.notify_all();
        work();
        std::unique_lock<std::mutex> l(mu);
        done.wait(l, [this] { return busy == 0; });
        fn = nullptr;
    }
private:
    void work() {
        for (;;) {
            int b = next.fetch_add(step);
            if (b >= total) return;
            (*fn)(b, std::min(total, b + step));
        }
    }
    void loop() {
        unsigned seen = 0;
        for (;;) {
            {
                std::unique_lock<std::mutex> l(mu);
                cv.wait(l, [&] { return gen != seen; });
                seen = gen;
                if (quit) return;
            }
            work();
            std::lock_guard<std::mutex> l(mu);
            if (--busy == 0) done.notify_one();
        }
    }
    std::vector<std::thread> th;
    std::mutex mu;
    std::condition_variable cv, done;
    const std::function<void(int, int)>* fn = nullptr;
    std::atomic<int> next{0};
    int total = 0, step = 1, busy = 0;
    unsigned gen = 0;
    bool quit = false;
};
