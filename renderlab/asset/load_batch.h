#pragma once
#include <atomic>
#include <mutex>
#include "core/deque.h"
#include "core/fixed_vector.h"
#include "core/function.h"
#include "core/option.h"
#include <condition_variable>

namespace renderlab
{
  // Main-thread scheduler. prepare runs on Soul workers, consume runs during pump().
  class LoadBatch
  {
    struct Job
    {
      size_t bytes;
      soul::Function<void()> prepare;
      soul::Function<void()> consume;
    };

    // Workers hold slot references across frames. The slot addresses must stay stable.
    struct Slot
    {
      soul::Option<Job> job;
      std::atomic<bool> ready = false;
    };

    soul::Deque<Job> pending_;
    soul::FixedVector<Slot> slots_;
    std::mutex mutex_;
    std::condition_variable drained_;
    size_t outstanding_          = 0;
    size_t reserved_             = 0;
    std::atomic<bool> cancelled_ = false;

  public:
    LoadBatch();
    ~LoadBatch();
    void add(size_t bytes, soul::Function<void()> prepare, soul::Function<void()> consume);
    void cancel();
    void cancel_and_wait();
    auto pump() -> bool;
  };
} // namespace renderlab
