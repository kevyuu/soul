#include <gtest/gtest.h>

#include "ecs.h"
#include "handles.h"
#include "math/math.h"
#include "math/matrix.h"
#include "render/free_list_allocator.h"
#include "util.h"

namespace soul
{
  auto get_default_allocator() -> memory::Allocator*
  {
    static TestAllocator allocator("Test default allocator"_str);
    return &allocator;
  }
}

using namespace soul;
using namespace renderlab;

TEST(FreeListAllocatorTest, AllocateFreeAndCoalesce)
{
  FreeListAllocator alloc(100);
  EXPECT_EQ(alloc.capacity(), 100u);
  EXPECT_EQ(alloc.allocated_count(), 0u);
  EXPECT_EQ(alloc.free_block_count(), 1u);

  const auto a = alloc.allocate(30);
  const auto b = alloc.allocate(40);
  const auto c = alloc.allocate(30);
  ASSERT_TRUE(a.is_some());
  ASSERT_TRUE(b.is_some());
  ASSERT_TRUE(c.is_some());
  EXPECT_EQ(a.some_ref().offset, 0u);
  EXPECT_EQ(b.some_ref().offset, 30u);
  EXPECT_EQ(c.some_ref().offset, 70u);
  EXPECT_EQ(alloc.allocated_count(), 100u);
  EXPECT_FALSE(alloc.allocate(1).is_some());

  alloc.free(a.some_ref());
  alloc.free(c.some_ref());
  EXPECT_EQ(alloc.free_block_count(), 2u);
  EXPECT_EQ(alloc.allocated_count(), 40u);

  alloc.free(b.some_ref());
  EXPECT_EQ(alloc.free_block_count(), 1u);
  EXPECT_EQ(alloc.allocated_count(), 0u);

  const auto full = alloc.allocate(100);
  ASSERT_TRUE(full.is_some());
  EXPECT_EQ(full.some_ref().offset, 0u);
  EXPECT_EQ(full.some_ref().count, 100u);
}

TEST(FreeListAllocatorTest, GrowCoalescesWithTail)
{
  TestAllocator custom_allocator("FreeList custom allocator"_str);
  FreeListAllocator<TestAllocator> alloc(64, &custom_allocator);
  const auto a = alloc.allocate(32);
  ASSERT_TRUE(a.is_some());
  EXPECT_EQ(alloc.free_block_count(), 1u);

  alloc.grow_to(128);
  EXPECT_EQ(alloc.capacity(), 128u);
  EXPECT_EQ(alloc.free_block_count(), 1u);

  const auto b = alloc.allocate(96);
  ASSERT_TRUE(b.is_some());
  EXPECT_EQ(b.some_ref().offset, 32u);
  EXPECT_EQ(b.some_ref().count, 96u);
}

TEST(EntityManagerTest, DestroyHierarchyAndNormalTransform)
{
  struct DummyComp
  {
    int value = 0;
  };

  EntityManager<DummyComp> em;
  const auto e1 = em.create({.name = "A"_str, .local_transform = mat4f32::Identity()});
  const auto e2 = em.create({.name = "B"_str, .local_transform = mat4f32::Identity()});
  const auto e3 = em.create({.name = "C"_str, .local_transform = mat4f32::Identity()});

  em.add_component<DummyComp>(e1, DummyComp{1});
  em.add_component<DummyComp>(e2, DummyComp{2});
  em.add_component<DummyComp>(e3, DummyComp{3});

  em.destroy(e2);
  EXPECT_FALSE(em.is_alive(e2));
  EXPECT_FALSE(em.has_component<DummyComp>(e2));
  EXPECT_TRUE(em.is_alive(e1));
  EXPECT_TRUE(em.is_alive(e3));
  EXPECT_EQ(em.name_ref(e1).cview(), "A"_str);
  EXPECT_EQ(em.name_ref(e3).cview(), "C"_str);
  EXPECT_EQ(em.component_ref<DummyComp>(e1).value, 1);
  EXPECT_EQ(em.component_ref<DummyComp>(e3).value, 3);

  const auto scaled = math::scale(mat4f32::Identity(), vec3f32(2.0f, 4.0f, 1.0f));
  em.set_local_transform(e1, scaled);
  const auto& normal_mat = em.normal_transform_ref(e1);
  EXPECT_NEAR(normal_mat.col(0).x, 0.5f, 1e-5f);
  EXPECT_NEAR(normal_mat.col(1).y, 0.25f, 1e-5f);
  EXPECT_NEAR(normal_mat.col(2).z, 1.0f, 1e-5f);
}
