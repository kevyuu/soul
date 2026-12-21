#include <chrono>
#include "asset/load_batch.h"
#include "runtime/runtime.h"

namespace renderlab
{
  LoadBatch::LoadBatch()
  {
    slots_.init(soul::runtime::get_thread_count() * 2);
  }

  LoadBatch::~LoadBatch()
  {
    cancel_and_wait();
  }

  void LoadBatch::cancel_and_wait()
  {
    cancel();
    std::unique_lock lock(mutex_);
    drained_.wait(
      lock,
      [this]
      {
        return outstanding_ == 0;
      });
  }

  void LoadBatch::add(size_t bytes, soul::Function<void()> prepare, soul::Function<void()> consume)
  {
    pending_.push_back(Job{bytes, std::move(prepare), std::move(consume)});
  }

  void LoadBatch::cancel()
  {
    cancelled_ = true;
    pending_.clear();
  }

  auto LoadBatch::pump() -> bool
  {
    using Clock            = std::chrono::steady_clock;
    const auto deadline    = Clock::now() + std::chrono::milliseconds(4);
    constexpr size_t limit = 256ull << 20;
    bool busy              = false;
    for (auto& slot : slots_)
    {
      if (slot.job.is_some())
      {
        if (!slot.ready.load(std::memory_order_acquire) || Clock::now() >= deadline)
        {
          busy = true;
          continue;
        }
        auto& job = slot.job.some_ref();
        if (!cancelled_)
        {
          job.consume();
        }
        reserved_ -= job.bytes;
        slot.job.reset();
      }

      // Admit one oversized item alone. Never park a worker waiting for upload space.
      if (pending_.empty() || (reserved_ && reserved_ + pending_[0].bytes > limit))
      {
        continue;
      }
      busy     = true;
      slot.job = pending_.pop_front();
      reserved_ += slot.job.some_ref().bytes;
      slot.ready = false;
      {
        std::lock_guard lock(mutex_);
        ++outstanding_;
      }
      soul::runtime::System::get().run_background(
        [this, &slot]
        {
          if (!cancelled_)
          {
            slot.job.some_ref().prepare();
          }
          std::lock_guard lock(mutex_);
          slot.ready.store(true, std::memory_order_release);
          if (--outstanding_ == 0)
          {
            drained_.notify_all();
          }
        });
    }
    return pending_.empty() && !busy;
  }
} // namespace renderlab
