#pragma once

#include <algorithm>
#include <functional>
#include <iterator>
#include <limits>
#include <utility>
#include <type_traits>

#include "core/array.h"
#include "core/borrow.h"
#include "core/map_entry.h"
#include "core/objops.h"
#include "core/own_ref.h"
#include "core/string_view.h"
#include "core/type.h"
#include "core/vector.h"

namespace soul
{
  namespace impl
  {
    template <typename KeyT, typename ValT>
    struct BTreeEntryRef
    {
      const KeyT& key;
      ValT& value;

      auto operator->() const -> const BTreeEntryRef*
      {
        return this;
      }
    };

    template <typename KeyT, typename ValT>
    struct BTreeEntryView
    {
      const KeyT& key;
      const ValT& value;

      BTreeEntryView(const Entry<KeyT, ValT>& entry) : key(entry.key), value(entry.value) {}

      BTreeEntryView(BTreeEntryRef<KeyT, ValT> entry) : key(entry.key), value(entry.value) {}
    };

    struct BTreeLess
    {
      template <typename T>
      auto operator()(const T& lhs, const T& rhs) const -> b8
      {
        if constexpr (BorrowTrait<T, StringView>::available)
        {
          return std::ranges::lexicographical_compare(
            borrow<StringView>(lhs), borrow<StringView>(rhs));
        } else if constexpr (same_as<T, StringView>)
        {
          return std::ranges::lexicographical_compare(lhs, rhs);
        } else
        {
          return std::less<>{}(lhs, rhs);
        }
      }
    };
  }

  template <
    typename KeyT,
    typename ValT,
    typename CompareT                 = impl::BTreeLess,
    memory::allocator_type AllocatorT = memory::Allocator>
  class BTreeMap
  {
  public:
    using key_type    = KeyT;
    using mapped_type = ValT;
    using value_type  = Entry<KeyT, ValT>;

  private:
    static constexpr usize NO_NODE     = std::numeric_limits<usize>::max();
    static constexpr usize MIN_ENTRIES = 7;
    static constexpr usize MAX_ENTRIES = 2 * MIN_ENTRIES;

    struct Position
    {
      usize node = NO_NODE;
      usize slot = 0;

      auto operator==(const Position&) const -> b8 = default;
    };

    struct Node
    {
      RawBuffer<value_type, MAX_ENTRIES + 1> entries;
      Array<usize, MAX_ENTRIES + 2> children = {NO_NODE};
      Position parent;
      usize count = 0;

      Node() = default;

      Node(Node&& other) noexcept
          : children(other.children), parent(other.parent), count(std::exchange(other.count, 0))
      {
        uninitialized_relocate_n(other.entries.data(), count, entries.data());
      }

      Node(const Node& other) : children(other.children), parent(other.parent), count(other.count)
      {
        for (usize i = 0; i < count; ++i)
        {
          const auto& entry = other.entries.data()[i];
          soul::construct_at(entries.data() + i, duplicate(entry.key), duplicate(entry.value));
        }
      }

      ~Node()
      {
        soul::destroy_n(entries.data(), count);
      }

      [[nodiscard]]
      auto is_leaf() const -> b8
      {
        return children[0] == NO_NODE;
      }
    };

    SOUL_NO_UNIQUE_ADDRESS CompareT compare_;
    Vector<Node, AllocatorT> nodes_;
    usize root_ = NO_NODE;
    usize size_ = 0;

  public:
    template <b8 IsConstV>
    class Iterator
    {
      friend class BTreeMap;
      template <b8>
      friend class Iterator;

      using MapT     = std::conditional_t<IsConstV, const BTreeMap, BTreeMap>;
      using EntryRef = impl::BTreeEntryRef<KeyT, ValT>;

      MapT* map_ = nullptr;
      Position pos_;

      Iterator(MapT* map, Position pos) : map_(map), pos_(pos) {}

    public:
      using iterator_category = std::bidirectional_iterator_tag;
      using value_type        = BTreeMap::value_type;
      using reference         = std::conditional_t<IsConstV, const value_type&, const EntryRef>;
      using pointer           = std::conditional_t<IsConstV, const value_type*, EntryRef>;
      using difference_type   = std::ptrdiff_t;

      Iterator() = default;

      template <b8 OtherConstV>
        requires(IsConstV && !OtherConstV)
      Iterator(const Iterator<OtherConstV>& other) : map_(other.map_), pos_(other.pos_)
      {
      }

      auto operator==(const Iterator&) const -> b8 = default;

      auto operator*() const -> reference
      {
        auto& entry = map_->nodes_[pos_.node].entries.data()[pos_.slot];
        if constexpr (IsConstV)
        {
          return entry;
        } else
        {
          return {entry.key, entry.value};
        }
      }

      auto operator->() const -> pointer
      {
        if constexpr (IsConstV)
        {
          return &**this;
        } else
        {
          return **this;
        }
      }

      auto operator++() -> Iterator&
      {
        const auto& node = map_->nodes_[pos_.node];
        ++pos_.slot;
        pos_ =
          node.is_leaf() ? map_->next_entry(pos_) : map_->first_entry(node.children[pos_.slot]);
        return *this;
      }

      auto operator++(int) -> Iterator
      {
        auto copy = *this;
        ++*this;
        return copy;
      }

      auto operator--() -> Iterator&
      {
        if (pos_.node == NO_NODE)
        {
          pos_ = map_->last_entry(map_->root_);
        } else if (!map_->nodes_[pos_.node].is_leaf())
        {
          pos_ = map_->last_entry(map_->nodes_[pos_.node].children[pos_.slot]);
        } else
        {
          while (pos_.slot == 0)
          {
            pos_ = map_->nodes_[pos_.node].parent;
          }
          --pos_.slot;
        }
        return *this;
      }

      auto operator--(int) -> Iterator
      {
        auto copy = *this;
        --*this;
        return copy;
      }
    };

    using iterator       = Iterator<false>;
    using const_iterator = Iterator<true>;
    using ConstIterator  = const_iterator;

    explicit BTreeMap(AllocatorT* allocator = get_default_allocator(), CompareT compare = {})
        : compare_(std::move(compare)), nodes_(allocator)
    {
    }

    BTreeMap(BTreeMap&& other) noexcept
        : compare_(std::move(other.compare_)),
          nodes_(std::move(other.nodes_)),
          root_(std::exchange(other.root_, NO_NODE)),
          size_(std::exchange(other.size_, 0))
    {
    }

    auto operator=(BTreeMap&& other) noexcept -> BTreeMap&
    {
      if (this != &other)
      {
        if (get_allocator() != other.get_allocator())
        {
          clear();
          reserve(other.size());
        }
        compare_ = std::move(other.compare_);
        nodes_   = std::move(other.nodes_);
        root_    = std::exchange(other.root_, NO_NODE);
        size_    = std::exchange(other.size_, 0);
      }
      return *this;
    }

    [[nodiscard]]
    static auto WithCapacity(usize capacity, AllocatorT& allocator = *get_default_allocator())
      -> BTreeMap
    {
      BTreeMap map(&allocator);
      map.reserve(capacity);
      return map;
    }

    [[nodiscard]]
    auto clone() const -> BTreeMap
      requires(can_copy_or_clone_v<KeyT> && can_copy_or_clone_v<ValT>)
    {
      return clone(*get_allocator());
    }

    [[nodiscard]]
    auto clone(AllocatorT& allocator) const -> BTreeMap
      requires(can_copy_or_clone_v<KeyT> && can_copy_or_clone_v<ValT>)
    {
      BTreeMap copy(&allocator, compare_);
      copy.reserve(capacity());
      for (const auto& node : nodes_)
      {
        copy.nodes_.emplace_back(node);
      }
      copy.root_ = root_;
      copy.size_ = size_;
      return copy;
    }

    void clone_from(const BTreeMap& other)
      requires(can_copy_or_clone_v<KeyT> && can_copy_or_clone_v<ValT>)
    {
      *this = other.clone(*get_allocator());
    }

    void swap(BTreeMap& other) noexcept
    {
      std::swap(*this, other);
    }

    friend void swap(BTreeMap& lhs, BTreeMap& rhs) noexcept
    {
      lhs.swap(rhs);
    }

    [[nodiscard]]
    auto get_allocator() const -> AllocatorT*
    {
      return nodes_.get_allocator();
    }

    [[nodiscard]]
    auto size() const -> usize
    {
      return size_;
    }

    [[nodiscard]]
    auto empty() const -> b8
    {
      return size_ == 0;
    }

    [[nodiscard]]
    auto capacity() const -> usize
    {
      return nodes_.capacity() == 1 ? MAX_ENTRIES : nodes_.capacity() * MIN_ENTRIES;
    }

    void reserve(usize capacity)
    {
      if (capacity > this->capacity())
      {
        nodes_.reserve(capacity <= MAX_ENTRIES ? 1 : 1 + (capacity - 1) / MIN_ENTRIES);
      }
    }

    void clear()
    {
      nodes_.clear();
      root_ = NO_NODE;
      size_ = 0;
    }

    void cleanup()
    {
      clear();
      nodes_.cleanup();
    }

    [[nodiscard]]
    auto begin() -> iterator
    {
      return empty() ? end() : iterator(this, first_entry(root_));
    }

    [[nodiscard]]
    auto begin() const -> const_iterator
    {
      return empty() ? end() : const_iterator(this, first_entry(root_));
    }

    [[nodiscard]]
    auto end() -> iterator
    {
      return iterator(this, {});
    }

    [[nodiscard]]
    auto end() const -> const_iterator
    {
      return const_iterator(this, {});
    }

    [[nodiscard]]
    auto cbegin() const -> const_iterator
    {
      return begin();
    }

    [[nodiscard]]
    auto cend() const -> const_iterator
    {
      return end();
    }

    template <typename QueryT>
    [[nodiscard]]
    auto find(const QueryT& key) -> iterator
    {
      return iterator(this, std::as_const(*this).find(key).pos_);
    }

    template <typename QueryT>
    [[nodiscard]]
    auto find(const QueryT& key) const -> const_iterator
    {
      const auto [pos, found] = search(key);
      return found ? const_iterator(this, pos) : end();
    }

    template <typename QueryT>
    [[nodiscard]]
    auto lower_bound(const QueryT& key) -> iterator
    {
      return iterator(this, next_entry(search(key).pos));
    }

    template <typename QueryT>
    [[nodiscard]]
    auto lower_bound(const QueryT& key) const -> const_iterator
    {
      return const_iterator(this, next_entry(search(key).pos));
    }

    template <typename QueryT>
    [[nodiscard]]
    auto upper_bound(const QueryT& key) -> iterator
    {
      return iterator(this, std::as_const(*this).upper_bound(key).pos_);
    }

    template <typename QueryT>
    [[nodiscard]]
    auto upper_bound(const QueryT& key) const -> const_iterator
    {
      const auto [pos, found] = search(key);
      auto it                 = const_iterator(this, next_entry(pos));
      if (found)
      {
        ++it;
      }
      return it;
    }

    template <typename QueryT>
    [[nodiscard]]
    auto contains(const QueryT& key) const -> b8
    {
      return search(key).found;
    }

    template <typename QueryT>
    [[nodiscard]]
    auto ref(const QueryT& key) const -> const ValT&
    {
      const auto it = find(key);
      SOUL_ASSERT(0, it != end(), "Key not found in BTreeMap");
      return it->value;
    }

    template <typename QueryT>
    [[nodiscard]]
    auto ref(const QueryT& key) -> ValT&
    {
      const auto it = find(key);
      SOUL_ASSERT(0, it != end(), "Key not found in BTreeMap");
      return it->value;
    }

    template <typename QueryT>
    [[nodiscard]]
    auto operator[](const QueryT& key) const -> const ValT&
    {
      return ref(key);
    }

    template <typename QueryT>
    [[nodiscard]]
    auto operator[](const QueryT& key) -> ValT&
    {
      return ref(key);
    }

    void insert(OwnRef<KeyT> key, OwnRef<ValT> value)
    {
      value_type entry{.key = std::move(key), .value = std::move(value)};
      auto [pos, found] = search(entry.key);
      if (found)
      {
        nodes_[pos.node].entries.data()[pos.slot] = std::move(entry);
        return;
      }

      if (size_ == capacity())
      {
        reserve(empty() ? MAX_ENTRIES : size_ + size_ / 2);
      }
      if (empty())
      {
        root_ = add_node();
        pos   = {root_, 0};
      }
      insert_at(pos, std::move(entry));
      ++size_;
      auto index = pos.node;
      while (nodes_[index].count > MAX_ENTRIES)
      {
        index = split(index);
      }
    }

    template <typename QueryT>
    void remove(const QueryT& key)
    {
      auto [pos, found] = search(key);
      if (!found)
      {
        return;
      }

      auto& node = nodes_[pos.node];
      if (!node.is_leaf())
      {
        const auto predecessor = last_entry(node.children[pos.slot]);
        node.entries.data()[pos.slot] =
          std::move(nodes_[predecessor.node].entries.data()[predecessor.slot]);
        pos = predecessor;
      }
      erase_at(pos);
      --size_;
      rebalance(pos.node);
    }

  private:
    [[nodiscard]]
    auto first_entry(usize index) const -> Position
    {
      while (!nodes_[index].is_leaf())
      {
        index = nodes_[index].children[0];
      }
      return {index, 0};
    }

    [[nodiscard]]
    auto last_entry(usize index) const -> Position
    {
      while (!nodes_[index].is_leaf())
      {
        index = nodes_[index].children[nodes_[index].count];
      }
      return {index, nodes_[index].count - 1};
    }

    [[nodiscard]]
    auto next_entry(Position pos) const -> Position
    {
      while (pos.node != NO_NODE && pos.slot == nodes_[pos.node].count)
      {
        pos = nodes_[pos.node].parent;
      }
      return pos;
    }

    struct SearchResult
    {
      Position pos;
      b8 found;
    };

    [[nodiscard]]
    auto search(const KeyT& key) const -> SearchResult
    {
      return search(key, std::identity{});
    }

    template <typename QueryT>
      requires(BorrowTrait<KeyT, QueryT>::available)
    [[nodiscard]]
    auto search(const QueryT& key) const -> SearchResult
    {
      return search(key, borrow<QueryT, KeyT>);
    }

    template <typename QueryT, typename ProjectT>
    [[nodiscard]]
    auto search(const QueryT& key, ProjectT project) const -> SearchResult
    {
      const auto get_key = [&](const value_type& entry) -> decltype(auto)
      {
        return project(entry.key);
      };
      auto index = root_;
      while (index != NO_NODE)
      {
        const auto& node    = nodes_[index];
        const auto* entries = node.entries.data();
        const auto* end     = entries + node.count;
        const auto* it  = std::ranges::lower_bound(entries, end, key, std::cref(compare_), get_key);
        const auto slot = cast<usize>(it - entries);
        const auto found = it != end && !compare_(key, get_key(*it));
        if (found || node.is_leaf())
        {
          return {{index, slot}, found};
        }
        index = node.children[slot];
      }
      return {{}, false};
    }

    [[nodiscard]]
    auto add_node() -> usize
    {
      SOUL_ASSERT(1, nodes_.size() < nodes_.capacity());
      nodes_.emplace_back();
      return nodes_.size() - 1;
    }

    void set_child(usize index, usize slot, usize child)
    {
      nodes_[index].children[slot] = child;
      nodes_[child].parent         = {index, slot};
    }

    void insert_at(Position pos, value_type&& entry, usize right = NO_NODE)
    {
      auto& node    = nodes_[pos.node];
      auto* entries = node.entries.data();
      for (usize i = node.count; i > pos.slot; --i)
      {
        soul::relocate_at(entries + i, std::move(entries[i - 1]));
        if (right != NO_NODE)
        {
          set_child(pos.node, i + 1, node.children[i]);
        }
      }
      soul::construct_at(entries + pos.slot, std::move(entry));
      if (right != NO_NODE)
      {
        set_child(pos.node, pos.slot + 1, right);
      }
      ++node.count;
    }

    void erase_at(Position pos)
    {
      auto& node    = nodes_[pos.node];
      auto* entries = node.entries.data();
      soul::destroy_at(entries + pos.slot);
      --node.count;
      for (usize i = pos.slot; i < node.count; ++i)
      {
        soul::relocate_at(entries + i, std::move(entries[i + 1]));
        if (!node.is_leaf())
        {
          set_child(pos.node, i + 1, node.children[i + 2]);
        }
      }
    }

    void append_suffix(usize dst_index, usize src_index, usize first)
    {
      auto& dst = nodes_[dst_index];
      auto& src = nodes_[src_index];
      if (!src.is_leaf())
      {
        for (usize i = first; i <= src.count; ++i)
        {
          set_child(dst_index, dst.count + i - first, src.children[i]);
        }
      }
      const auto count = src.count - first;
      uninitialized_relocate_n(src.entries.data() + first, count, dst.entries.data() + dst.count);
      dst.count += count;
      src.count = first;
    }

    [[nodiscard]]
    auto split(usize index) -> usize
    {
      if (index == root_)
      {
        root_ = add_node();
        set_child(root_, 0, index);
      }
      const auto right = add_node();
      append_suffix(right, index, MIN_ENTRIES + 1);
      auto& left   = nodes_[index];
      auto* median = left.entries.data() + MIN_ENTRIES;
      insert_at(left.parent, std::move(*median), right);
      soul::destroy_at(median);
      --left.count;
      return left.parent.node;
    }

    void remove_node(usize index)
    {
      if (index != nodes_.size() - 1)
      {
        auto& moved = nodes_[index];
        soul::destroy_at(&moved);
        soul::construct_at(&moved, std::move(nodes_.back()));
        if (moved.parent.node == NO_NODE)
        {
          root_ = index;
        } else
        {
          nodes_[moved.parent.node].children[moved.parent.slot] = index;
        }
        if (!moved.is_leaf())
        {
          for (usize i = 0; i <= moved.count; ++i)
          {
            nodes_[moved.children[i]].parent.node = index;
          }
        }
      }
      nodes_.pop_back();
    }

    void borrow_left(usize index, usize sibling, Position separator)
    {
      auto& left  = nodes_[sibling];
      auto& entry = nodes_[separator.node].entries.data()[separator.slot];
      insert_at({index, 0}, std::move(entry), nodes_[index].children[0]);
      if (!left.is_leaf())
      {
        set_child(index, 0, left.children[left.count]);
      }
      entry = std::move(left.entries.data()[left.count - 1]);
      erase_at({sibling, left.count - 1});
    }

    void borrow_right(usize index, usize sibling, Position separator)
    {
      auto& right = nodes_[sibling];
      auto& entry = nodes_[separator.node].entries.data()[separator.slot];
      insert_at({index, nodes_[index].count}, std::move(entry), right.children[0]);
      if (!right.is_leaf())
      {
        set_child(sibling, 0, right.children[1]);
      }
      entry = std::move(right.entries.data()[0]);
      erase_at({sibling, 0});
    }

    [[nodiscard]]
    auto merge(Position separator) -> usize
    {
      auto& parent     = nodes_[separator.node];
      const auto left  = parent.children[separator.slot];
      const auto right = parent.children[separator.slot + 1];
      insert_at({left, nodes_[left].count}, std::move(parent.entries.data()[separator.slot]));
      append_suffix(left, right, 0);
      erase_at(separator);

      const auto parent_index = separator.node == nodes_.size() - 1 ? right : separator.node;
      remove_node(right);
      return parent_index;
    }

    void rebalance(usize index)
    {
      while (index != root_ && nodes_[index].count < MIN_ENTRIES)
      {
        const auto [parent_index, slot] = nodes_[index].parent;
        const auto& parent              = nodes_[parent_index];
        if (slot > 0 && nodes_[parent.children[slot - 1]].count > MIN_ENTRIES)
        {
          borrow_left(index, parent.children[slot - 1], {parent_index, slot - 1});
          return;
        }
        if (slot < parent.count && nodes_[parent.children[slot + 1]].count > MIN_ENTRIES)
        {
          borrow_right(index, parent.children[slot + 1], {parent_index, slot});
          return;
        }
        index = merge({parent_index, slot == 0 ? 0 : slot - 1});
      }

      if (nodes_[root_].count == 0)
      {
        const auto old_root = root_;
        root_               = nodes_[old_root].children[0];
        if (root_ != NO_NODE)
        {
          nodes_[root_].parent = {};
        }
        remove_node(old_root);
      }
    }
  };
}

template <typename K, typename V, template <typename> typename T, template <typename> typename U>
struct std::basic_common_reference<soul::impl::BTreeEntryRef<K, V>, soul::Entry<K, V>, T, U>
{
  using type = soul::impl::BTreeEntryView<K, V>;
};

template <typename K, typename V, template <typename> typename T, template <typename> typename U>
struct std::basic_common_reference<soul::Entry<K, V>, soul::impl::BTreeEntryRef<K, V>, T, U>
{
  using type = soul::impl::BTreeEntryView<K, V>;
};
