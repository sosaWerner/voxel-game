// ThreadPool.h - a small fixed-size worker pool (FIFO queue).
//
// Rules that keep it safe:
//  * Jobs must own everything they touch (by value or shared_ptr). They must
//    never hold raw pointers/references into main-thread data.
//  * The destructor stops the workers and JOINS them before returning, and
//    discards jobs that have not started. Declare the pool LAST in any class
//    so it is destroyed FIRST, before the state its jobs might report to.
//  * An exception escaping a job is caught and counted instead of killing the
//    program (jobs should still report their own failures explicitly).
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

class ThreadPool {
public:
    // 0 = pick automatically: hardware threads - 1, but at least 1 (the main
    // thread keeps a core; hardware_concurrency() may legally return 0).
    explicit ThreadPool(unsigned threads = 0) {
        if (threads == 0) {
            const unsigned hc = std::thread::hardware_concurrency();
            threads = hc > 1 ? hc - 1 : 1;
        }
        workers_.reserve(threads);
        for (unsigned i = 0; i < threads; i++) workers_.emplace_back([this] { run(); });
    }

    ~ThreadPool() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
        }
        wake_.notify_all();
        for (std::thread& t : workers_) t.join();
    }

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    void submit(std::function<void()> job) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            queue_.push_back(std::move(job));
        }
        wake_.notify_one();
    }

    unsigned threadCount() const { return static_cast<unsigned>(workers_.size()); }
    uint64_t escapedExceptions() const { return escaped_.load(); }

private:
    void run() {
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                wake_.wait(lock, [this] { return stop_ || !queue_.empty(); });
                if (stop_) return; // unstarted jobs are dropped
                job = std::move(queue_.front());
                queue_.pop_front();
            }
            try { job(); } catch (...) { escaped_++; }
        }
    }

    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::function<void()>> queue_;
    bool stop_ = false;
    std::atomic<uint64_t> escaped_{0};
    std::vector<std::thread> workers_;
};
