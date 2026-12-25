#pragma once

namespace soul
{
  template <typename KeyT, typename ValueT>
  struct Entry
  {
    KeyT key;
    ValueT value;

    struct GetKeyOp
    {
      auto operator()(const Entry& entry) const -> const KeyT&
      {
        return entry.key;
      }
    };
  };
} // namespace soul
