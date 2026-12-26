#include <gtest/gtest.h>

#include "core/rid.h"
#include "core/sparse_pool.h"
#include "core/string.h"
#include "util.h"

namespace soul
{
  auto get_default_allocator() -> memory::Allocator*
  {
    static TestAllocator allocator("Test default allocator"_str);
    return &allocator;
  }
} // namespace soul

using namespace soul;

using TestRid = RID<struct TestRidTag>;

TEST(SparsePoolTest, CreateDestroyGenerationsAndReuse)
{
  SparsePool<int, TestRid> pool;
  EXPECT_TRUE(pool.empty());
  EXPECT_EQ(pool.size(), 0u);
  EXPECT_EQ(pool.slot_count(), 0u);

  const auto h1 = pool.create(10);
  const auto h2 = pool.create(20);
  const auto h3 = pool.create(30);
  EXPECT_EQ(pool.size(), 3u);
  EXPECT_EQ(pool.slot_count(), 3u);
  EXPECT_TRUE(pool.is_exist(h1));
  EXPECT_TRUE(pool.is_exist(h2));
  EXPECT_TRUE(pool.is_exist(h3));
  EXPECT_EQ(pool.ref(h1), 10);
  EXPECT_EQ(pool.ref(h2), 20);
  EXPECT_EQ(pool.ref(h3), 30);

  // Destroy middle element -> generation increments immediately and handle becomes invalid.
  pool.destroy(h2);
  EXPECT_FALSE(pool.is_exist(h2));
  EXPECT_EQ(pool.try_get(h2), nullptr);
  EXPECT_EQ(pool.size(), 2u);
  EXPECT_TRUE(pool.is_exist(h1));
  EXPECT_TRUE(pool.is_exist(h3));

  // Destroy non-existent / stale handle via try_destroy returns false.
  EXPECT_FALSE(pool.try_destroy(h2));
  EXPECT_FALSE(pool.is_exist(TestRid::Null()));

  // Reusing freed slot gets a new generation while old handle stays invalid.
  pool.destroy(h1);
  // Fill remaining initial capacity to force reuse of freed slots.
  Vector<TestRid> created;
  for (int i = 0; i < 12; ++i)
  {
    created.push_back(pool.create(100 + i));
  }
  EXPECT_FALSE(pool.is_exist(h1));
  EXPECT_FALSE(pool.is_exist(h2));
  EXPECT_TRUE(pool.is_exist(h3));
  EXPECT_EQ(pool.ref(h3), 30);

  // Verify every newly created handle is live and holds its expected value.
  for (int i = 0; i < 12; ++i)
  {
    ASSERT_TRUE(pool.is_exist(created[i]));
    EXPECT_EQ(pool.cref(created[i]), 100 + i);
  }
}

TEST(SparsePoolTest, NonTrivialRelocationAndForEach)
{
  SparsePool<String, TestRid> pool;
  Vector<TestRid> handles;
  for (int i = 0; i < 32; ++i)
  {
    handles.push_back(pool.create(String::Format("item_{}", i)));
  }

  // Destroy even indices, leaving odd indices live.
  for (int i = 0; i < 32; i += 2)
  {
    pool.destroy(handles[i]);
  }
  EXPECT_EQ(pool.size(), 16u);

  // Trigger growth/relocation with non-trivial String values.
  pool.reserve(128);
  EXPECT_EQ(pool.size(), 16u);

  u64 visited = 0;
  pool.for_each(
    [&](TestRid rid, const String& s)
    {
      EXPECT_TRUE(pool.is_exist(rid));
      EXPECT_EQ(s.cview(), String::Format("item_{}", rid.index()).cview());
      ++visited;
    });
  EXPECT_EQ(visited, 16u);

  // Clear invalidates all existing handles.
  pool.clear();
  EXPECT_TRUE(pool.empty());
  EXPECT_EQ(pool.slot_count(), 0u);
  for (int i = 0; i < 32; ++i)
  {
    EXPECT_FALSE(pool.is_exist(handles[i]));
  }
}
