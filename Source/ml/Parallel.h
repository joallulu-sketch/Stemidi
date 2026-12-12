// Low-priority parallel loop shared by the ML stages (no JUCE dependency).
#pragma once
#include <algorithm>
#include <atomic>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#elif defined (__APPLE__)
 #include <pthread.h>
 #include <sys/qos.h>
#else
 #include <sys/resource.h>
#endif

namespace a2m::ml
{
inline void lowerThisThreadPriority()
{
   #if defined (_WIN32)
    SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
   #elif defined (__APPLE__)
    pthread_set_qos_class_self_np (QOS_CLASS_UTILITY, 0);
   #else
    setpriority (PRIO_PROCESS, 0, 10);
   #endif
}

// Runs fn(i) for i in [0, n) on up to `threads` low-priority threads (the caller is one of them).
inline void parallelFor (int n, int threads, const std::function<void (int)>& fn)
{
    threads = std::clamp (threads, 1, std::max (1, n));
    std::atomic<int> next { 0 };
    std::exception_ptr error;
    std::mutex errLock;
    auto worker = [&]
    {
        lowerThisThreadPriority();
        for (;;)
        {
            const int i = next++;
            if (i >= n) return;
            try { fn (i); }
            catch (...)
            {
                std::lock_guard<std::mutex> lk (errLock);
                if (! error) error = std::current_exception();
                next = n;
                return;
            }
        }
    };
    std::vector<std::thread> pool;
    for (int t = 1; t < threads; ++t) pool.emplace_back (worker);
    worker();
    for (auto& t : pool) t.join();
    if (error) std::rethrow_exception (error);
}
} // namespace a2m::ml
