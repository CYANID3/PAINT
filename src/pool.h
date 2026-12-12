#pragma once
// Небольшой пул потоков: делит диапазон строк между ядрами (смешивающие кисти считаются на процессоре).
#include <algorithm>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

class Pool {
public:
    static Pool& get() { static Pool p; return p; }

    // f(begin, end) для кусков [0, n); ждёт, пока все куски будут готовы
    void run(int n, const std::function<void(int, int)>& f) {
        int parts = std::min<int>((int)th.size() + 1, std::max(1, n / 8));
        if (parts <= 1) { f(0, n); return; }
        {
            std::lock_guard<std::mutex> lk(m);
            job = &f; total = n; chunks = parts; nextChunk = 1; pending = parts - 1; ++gen;
        }
        cv.notify_all();
        f(0, n / parts);   // первый кусок — в этом потоке
        work();
        std::unique_lock<std::mutex> lk(m);
        done.wait(lk, [&] { return pending == 0; });
        job = nullptr;
    }

    ~Pool() {
        { std::lock_guard<std::mutex> lk(m); quit = true; ++gen; }
        cv.notify_all();
        for (auto& t : th) t.join();
    }

private:
    std::vector<std::thread> th;
    std::mutex m;
    std::condition_variable cv, done;
    const std::function<void(int, int)>* job = nullptr;
    int total = 0, chunks = 0, nextChunk = 0, pending = 0;
    unsigned gen = 0;
    bool quit = false;

    Pool() {
        unsigned hc = std::thread::hardware_concurrency();
        int n = std::clamp<int>(hc ? (int)hc - 1 : 1, 0, 7);
        for (int i = 0; i < n; ++i) th.emplace_back([this] { loop(); });
    }

    // взять следующий кусок и посчитать его
    void work() {
        for (;;) {
            int k;
            const std::function<void(int, int)>* f;
            int n, c;
            {
                std::lock_guard<std::mutex> lk(m);
                if (!job || nextChunk >= chunks) return;
                k = nextChunk++; f = job; n = total; c = chunks;
            }
            (*f)((int)((long long)n * k / c), (int)((long long)n * (k + 1) / c));
            std::lock_guard<std::mutex> lk(m);
            if (--pending == 0) done.notify_all();
        }
    }

    void loop() {
        unsigned seen = 0;
        for (;;) {
            {
                std::unique_lock<std::mutex> lk(m);
                cv.wait(lk, [&] { return quit || gen != seen; });
                if (quit) return;
                seen = gen;
            }
            work();
        }
    }
};
