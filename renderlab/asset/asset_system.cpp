#include <chrono>
#include "asset/load_batch.h"
#include "runtime/runtime.h"

namespace renderlab
{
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

  void LoadBatch::add(size_t bytes, std::function<void()> prepare, std::function<void()> consume)
  {
    auto& job   = pending_.emplace_back();
    job.bytes   = bytes;
    job.prepare = std::move(prepare);
    job.consume = std::move(consume);
  }

  void LoadBatch::cancel()
  {
    cancelled_ = true;
    pending_.clear();
  }

  auto LoadBatch::pump() -> bool
  {
    using Clock         = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::milliseconds(4);
    for (auto it = running_.begin(); it != running_.end();)
    {
      if (!it->ready.load(std::memory_order_acquire))
      {
        ++it;
        continue;
      }
      if (!cancelled_)
      {
        it->consume();
      }
      reserved_ -= it->bytes;
      it = running_.erase(it);
      if (Clock::now() >= deadline)
      {
        break;
      }
    }

    // Admit one oversized item alone. Never park a worker waiting for upload space.
    constexpr size_t limit = 256ull << 20;
    const size_t slots     = soul::runtime::get_thread_count() * 2;
    while (!pending_.empty() && running_.size() < slots)
    {
      auto& job = pending_.front();
      if (!running_.empty() && reserved_ + job.bytes > limit)
      {
        break;
      }
      reserved_ += job.bytes;
      running_.splice(running_.end(), pending_, pending_.begin());
      {
        std::lock_guard lock(mutex_);
        ++outstanding_;
      }
      soul::runtime::System::get().run_background(
        [this, &job]
        {
          if (!cancelled_)
          {
            job.prepare();
          }
          std::lock_guard lock(mutex_);
          job.ready.store(true, std::memory_order_release);
          if (--outstanding_ == 0)
          {
            drained_.notify_all();
          }
        });
    }
    return pending_.empty() && running_.empty();
  }
} // namespace renderlab
