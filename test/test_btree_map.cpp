#include <algorithm>
#include <map>
#include <memory>
#include <random>
#include <ranges>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "core/btree_map.h"
#include "core/string.h"

#include "util.h"

namespace
{
  using IntMap = soul::BTreeMap<i32, i32>;

  static_assert(soul::ts_clone<IntMap>);
  static_assert(std::ranges::bidirectional_range<IntMap>);
  static_assert(std::ranges::bidirectional_range<const IntMap>);
  static_assert(std::convertible_to<IntMap::iterator, IntMap::const_iterator>);
  static_assert(!std::convertible_to<IntMap::const_iterator, IntMap::iterator>);
  static_assert(std::same_as<decltype((std::declval<IntMap&>().begin()->key)), const i32&>);
  static_assert(std::same_as<decltype((std::declval<IntMap&>().begin()->value)), i32&>);
  static_assert(std::same_as<decltype((std::declval<IntMap&>().cbegin()->value)), const i32&>);
  static_assert(std::same_as<decltype((std::declval<const IntMap&>().find(0)->value)), const i32&>);
  static_assert(std::same_as<decltype(std::declval<const IntMap&>()[0]), const i32&>);

  TEST(TestBTreeMap, LookupAndReplacement)
  {
    IntMap map;
    ASSERT_TRUE(map.empty());
    ASSERT_EQ(map.capacity(), 0);
    ASSERT_EQ(map.begin(), map.end());
    ASSERT_EQ(map.find(0), map.end());
    ASSERT_EQ(map.lower_bound(0), map.end());
    ASSERT_EQ(map.upper_bound(0), map.end());
    map.remove(0);

    map.insert(3, 30);
    map.insert(1, 10);
    map.insert(3, 31);
    map.insert(5, map[1]);
    ASSERT_EQ(map.size(), 3);
    ASSERT_EQ(map[3], 31);
    ASSERT_EQ(map[5], 10);

    map.ref(3) += 1;
    map[1]           = 11;
    const auto& view = map;
    ASSERT_EQ(view[1], 11);
    ASSERT_EQ(view.ref(3), 32);
    ASSERT_TRUE(view.contains(5));
    ASSERT_FALSE(view.contains(4));
    ASSERT_EQ(view.lower_bound(2)->key, 3);
    ASSERT_EQ(view.lower_bound(6), view.end());
    map.remove(4);
    map.remove(3);
    ASSERT_EQ(map.size(), 2);
    ASSERT_EQ(map.find(3), map.end());
  }

  TEST(TestBTreeMap, MutableIteration)
  {
    TestAllocator allocator;
    auto map = IntMap::WithCapacity(512, allocator);
    for (i32 i = 0; i < 512; ++i)
    {
      map.insert(i, 0);
    }

    for (auto& [key, value] : map)
    {
      static_assert(std::same_as<decltype((key)), const i32&>);
      static_assert(std::same_as<decltype((value)), i32&>);
      value = key * 2;
    }
    const auto stop = map.upper_bound(300);
    for (auto it = map.lower_bound(100); it != stop; ++it)
    {
      ++it->value;
    }

    IntMap::const_iterator read = map.begin();
    ASSERT_EQ(read, map.begin());
    ASSERT_EQ(map.end(), map.cend());
    for (i32 i = 0; i < 512; ++i, ++read)
    {
      ASSERT_NE(read, map.cend());
      ASSERT_EQ(read->key, i);
      ASSERT_EQ(read->value, i * 2 + (i >= 100 && i <= 300));
    }
    ASSERT_EQ(read, map.cend());

    stop->value        = 5;
    map.find(7)->value = 42;
    auto last          = map.end();
    (--last)->value    = -1;
    ASSERT_EQ(map[301], 5);
    ASSERT_EQ(map[7], 42);
    ASSERT_EQ(map[511], -1);
    ASSERT_EQ(allocator.allocCount, 1);
  }

  TEST(TestBTreeMap, ContiguousStorageAndReuse)
  {
    TestAllocator allocator;
    constexpr i32 COUNT = 4096;
    auto map            = IntMap::WithCapacity(COUNT, allocator);
    ASSERT_GE(map.capacity(), COUNT);
    map.reserve(COUNT);
    ASSERT_EQ(allocator.allocCount, 1);
    const auto base     = reinterpret_cast<uintptr_t>(TestAllocator::lastAllocation);
    const auto capacity = map.capacity();
    for (i32 i = 0; i < COUNT; ++i)
    {
      map.insert(i, -i);
    }
    for (i32 i = 0; i < COUNT; ++i)
    {
      const auto address = reinterpret_cast<uintptr_t>(&map[i]);
      ASSERT_GE(address, base);
      ASSERT_LT(address, base + allocator.allocVolume);
      ASSERT_EQ(map[i], -i);
    }

    for (i32 i = 0; i < COUNT; ++i)
    {
      map.remove(i);
    }
    ASSERT_TRUE(map.empty());
    ASSERT_EQ(map.begin(), map.end());
    for (i32 i = COUNT; i > 0; --i)
    {
      map.insert(i, i);
    }
    for (i32 i = COUNT; i > 0; --i)
    {
      ASSERT_EQ(map[i], i);
      map.remove(i);
    }
    ASSERT_TRUE(map.empty());
    map.insert(1, 2);
    map.clear();
    ASSERT_TRUE(map.empty());
    ASSERT_EQ(map.capacity(), capacity);
    ASSERT_EQ(allocator.allocCount, 1);
    ASSERT_EQ(allocator.freeCount, 0);
    map.cleanup();
    ASSERT_EQ(map.capacity(), 0);
    ASSERT_EQ(allocator.freeCount, 1);
    map.insert(7, 42);
    ASSERT_EQ(map[7], 42);
  }

  TEST(TestBTreeMap, GrowthAndAliasedInput)
  {
    TestAllocator allocator;
    IntMap map(&allocator);
    map.reserve(0);
    ASSERT_EQ(allocator.allocCount, 0);
    map.insert(0, 42);
    const auto capacity = map.capacity();
    for (usize i = 1; i < capacity; ++i)
    {
      map.insert(static_cast<i32>(i), 0);
    }
    map.insert(0, 43);
    ASSERT_EQ(allocator.allocCount, 1);
    map.insert(-1, map[0]);
    ASSERT_EQ(map[-1], 43);
    ASSERT_GT(map.capacity(), capacity);
    const auto grown_capacity = map.capacity();
    map.clear();
    ASSERT_EQ(map.capacity(), grown_capacity);
  }

  TEST(TestBTreeMap, BorrowedStringKeys)
  {
    soul::BTreeMap<soul::String, i32> map;
    map.insert(soul::String("pear"_str), 1);
    map.insert(soul::String("peach"_str), 2);
    map.insert(soul::String("pea"_str), 3);
    const auto pear = soul::StringView("pear");
    ASSERT_EQ(map.begin()->value, 3);
    ASSERT_EQ(map.lower_bound(soul::StringView("peab"))->value, 2);
    ASSERT_EQ(map[pear], 1);
    map.remove(pear);
    ASSERT_FALSE(map.contains(pear));
  }

  void verify_contents(const IntMap& map, const std::map<i32, i32>& expected)
  {
    ASSERT_EQ(map.size(), expected.size());
    ASSERT_GE(map.capacity(), map.size());
    auto it = map.cbegin();
    for (const auto& [key, value] : expected)
    {
      ASSERT_NE(it, map.cend());
      ASSERT_EQ(it->key, key);
      ASSERT_EQ(it->value, value);
      ASSERT_EQ(map.find(key), it);
      ++it;
    }
    ASSERT_EQ(it, map.cend());
    for (const auto& [key, value] : expected | std::views::reverse)
    {
      --it;
      ASSERT_EQ(it->key, key);
      ASSERT_EQ(it->value, value);
    }
    ASSERT_EQ(it, map.cbegin());
  }

  TEST(TestBTreeMap, RandomOperationsMatchOrderedMap)
  {
    IntMap map;
    std::map<i32, i32> expected;
    std::mt19937 random(42);
    std::uniform_int_distribution<i32> keys(-1500, 1500);
    for (i32 i = 0; i < 20000; ++i)
    {
      const auto key = keys(random);
      if (random() % 2 == 0)
      {
        map.insert(key, i);
        expected.insert_or_assign(key, i);
      } else
      {
        map.remove(key);
        expected.erase(key);
      }
      ASSERT_EQ(map.size(), expected.size());
      ASSERT_EQ(map.contains(key), expected.contains(key));
      const auto it  = map.lower_bound(key);
      const auto ref = expected.lower_bound(key);
      ASSERT_EQ(it == map.end(), ref == expected.end());
      if (it != map.end())
      {
        ASSERT_EQ(it->key, ref->first);
        ASSERT_EQ(it->value, ref->second);
      }
      const auto upper          = map.upper_bound(key);
      const auto expected_upper = expected.upper_bound(key);
      ASSERT_EQ(upper == map.end(), expected_upper == expected.end());
      if (upper != map.end())
      {
        ASSERT_EQ(upper->key, expected_upper->first);
      }
      if (i % 500 == 0)
      {
        verify_contents(map, expected);
      }
    }
    verify_contents(map, expected);

    std::vector<i32> remaining;
    for (const auto& entry : map)
    {
      remaining.push_back(entry.key);
    }
    std::shuffle(remaining.begin(), remaining.end(), random);
    for (const auto key : remaining)
    {
      map.remove(key);
      expected.erase(key);
      if (expected.size() % 100 == 0)
      {
        verify_contents(map, expected);
      }
    }
    ASSERT_TRUE(map.empty());
  }

  TEST(TestBTreeMap, CloneMoveAndSwap)
  {
    TestAllocator first;
    TestAllocator second;
    using Map = soul::BTreeMap<TestObject, TestObject>;
    {
      Map map(&first);
      for (i32 i = 0; i < 1000; ++i)
      {
        map.insert(TestObject(i), TestObject(i * 2));
      }
      map.reserve(4000);
      map.insert(TestObject(7), TestObject(77));
      for (i32 i = 0; i < 600; ++i)
      {
        map.remove(TestObject(i));
      }
      ASSERT_EQ(TestObject::s_diagnostic.obj_count, 800);

      auto copy = map.clone();
      ASSERT_EQ(copy.get_allocator(), &first);
      copy[TestObject(777)].x = -1;
      ASSERT_EQ(map[TestObject(777)].x, 1554);
      Map other(&second);
      other.clone_from(map);
      ASSERT_EQ(other.get_allocator(), &second);
      auto moved = std::move(map);
      ASSERT_TRUE(map.empty());
      map.insert(TestObject(1), TestObject(2));
      swap(map, moved);
      ASSERT_EQ(moved.size(), 1);
      ASSERT_EQ(map.size(), 400);

      swap(other, moved);
      ASSERT_EQ(other.get_allocator(), &second);
      ASSERT_EQ(other.size(), 1);
      ASSERT_EQ(moved.get_allocator(), &first);
      ASSERT_EQ(moved.size(), 400);
      ASSERT_GE(moved.capacity(), moved.size());
      moved.clear();

      other = std::move(copy);
      ASSERT_TRUE(copy.empty());
      ASSERT_EQ(other.get_allocator(), &second);
      ASSERT_EQ(other[TestObject(777)].x, -1);
      for (i32 i = 600; i < 1000; ++i)
      {
        ASSERT_EQ(map[TestObject(i)].x, i * 2);
        ASSERT_EQ(other[TestObject(i)].x, i == 777 ? -1 : i * 2);
      }
      map.clear();
      other.cleanup();
      ASSERT_EQ(TestObject::s_diagnostic.obj_count, 0);
    }
    ASSERT_TRUE(TestObject::IsClear());
    ASSERT_EQ(first.allocCount, first.freeCount);
    ASSERT_EQ(second.allocCount, second.freeCount);
  }

  TEST(TestBTreeMap, CustomOrderAndMoveOnlyValues)
  {
    using Map = soul::BTreeMap<i32, std::unique_ptr<i32>, std::greater<>>;
    static_assert(!soul::can_clone_v<Map>);
    Map map;
    for (i32 i = 0; i < 300; ++i)
    {
      map.insert(i, std::make_unique<i32>(i));
    }
    map.remove(150);
    ASSERT_EQ(map.begin()->key, 299);
    ASSERT_EQ(map.lower_bound(150)->key, 149);
    ASSERT_EQ(*map[123], 123);
    for (auto& entry : map | std::views::reverse)
    {
      entry.value = std::make_unique<i32>(-entry.key);
    }
    ASSERT_EQ(*map[123], -123);
  }
}
