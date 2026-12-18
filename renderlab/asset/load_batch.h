#pragma once
#include <atomic>
#include <functional>
#include <list>
#include <mutex>
#include <condition_variable>

namespace renderlab
{
  // Main-thread scheduler. prepare runs on Soul workers, consume runs during pump().
  class LoadBatch
  {
    struct Job
    {
      size_t bytes;
      std::function<void()> prepare;
      std::function<void()> consume;
      std::atomic<bool> ready = false;
    };

    std::list<Job> pending_, running_;
    std::mutex mutex_;
    std::condition_variable drained_;
    size_t outstanding_          = 0;
    size_t reserved_             = 0;
    std::atomic<bool> cancelled_ = false;

  public:
    ~LoadBatch();
    void add(size_t bytes, std::function<void()> prepare, std::function<void()> consume);
    void cancel();
    void cancel_and_wait();
    auto pump() -> bool;
  };
} // namespace renderlab
