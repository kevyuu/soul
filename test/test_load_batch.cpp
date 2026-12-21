#include <gtest/gtest.h>
#include "app/app.h"
#include "asset/load_batch.h"

namespace soul
{
  auto get_default_allocator() -> memory::Allocator*
  {
    return runtime::get_context_allocator();
  }
} // namespace soul

using namespace soul;

TEST(LoadBatch, FrameIsolationAndCancellation)
{
  app::AppRuntime runtime_context;
  std::atomic<bool> started = false, release = false;
  bool consumed = false;
  renderlab::LoadBatch batch;
  batch.add(
    1,
    [&]
    {
      auto* scratch     = runtime::get_temp_allocator();
      auto* value       = scratch->allocate_array<int>(1);
      *value            = 42;
      const auto marker = scratch->get_marker();
      started           = true;
      while (!release)
      {
        std::this_thread::yield();
      }
      EXPECT_EQ(*value, 42);
      EXPECT_EQ(scratch->get_marker(), marker);
      EXPECT_NE(runtime::get_thread_id(), 0);
    },
    [&]
    {
      consumed = true;
    });
  EXPECT_FALSE(batch.pump());
  while (!started)
  {
    std::this_thread::yield();
  }
  for (int i = 0; i < 10; ++i)
  {
    runtime::begin_frame();
    runtime::run_and_wait_task(runtime::create_task());
  }
  batch.cancel();
  release = true;
  while (!batch.pump())
  {
    std::this_thread::yield();
  }
  EXPECT_FALSE(consumed);
}

TEST(LoadBatch, OversizedJobRunsAloneAndDeliversOnMainThread)
{
  app::AppRuntime runtime_context;
  renderlab::LoadBatch batch;
  std::atomic<bool> uploaded = false;
  int total                  = 0;
  batch.add(
    512ull << 20,
    [] {},
    [&]
    {
      uploaded = true;
    });
  for (int i = 0; i < 100; ++i)
  {
    batch.add(
      1024,
      [&]
      {
        EXPECT_TRUE(uploaded);
      },
      [&]
      {
        EXPECT_EQ(runtime::get_thread_id(), 0);
        ++total;
      });
  }
  while (!batch.pump())
  {
    runtime::begin_frame();
  }
  EXPECT_EQ(total, 100);
}

TEST(LoadBatch, ParallelJobsDrainOnDestruction)
{
  app::AppRuntime runtime_context;
  if (runtime::get_thread_count() < 4)
  {
    GTEST_SKIP() << "Two background workers required";
  }
  std::atomic<int> entered = 0, finished = 0;
  std::atomic<bool> release = false;
  {
    renderlab::LoadBatch batch;
    for (int i = 0; i < 2; ++i)
    {
      batch.add(
        1,
        [&]
        {
          ++entered;
          while (!release)
          {
            std::this_thread::yield();
          }
          ++finished;
        },
        [] { FAIL() << "Cancelled work must not be published"; });
    }
    EXPECT_FALSE(batch.pump());
    while (entered != 2)
    {
      std::this_thread::yield();
    }
    release = true;
  }
  EXPECT_EQ(finished, 2);
}
