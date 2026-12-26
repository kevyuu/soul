#pragma once

#include "core/boolean.h"
#include "core/builtins.h"
#include "core/compiler.h"
#include "core/deque.h"
#include "core/flag_set.h"
#include "core/hash_map.h"
#include "core/matrix.h"
#include "core/meta.h"
#include "core/not_null.h"
#include "core/soa_vector.h"
#include "core/string.h"
#include "core/string_view.h"
#include "core/tuple.h"
#include "core/type_traits.h"
#include "core/vector.h"

#include "handles.h"

using namespace soul::builtin;

namespace renderlab
{
  struct EntityDesc
  {
    soul::StringView name   = ""_str;
    soul::mat4f32 local_transform = soul::mat4f32::Identity();
    EntityId parent_entity_id     = EntityId::Null();
  };

  class EntityView
  {
  private:
    soul::NotNull<soul::String*> name_view_;
    soul::NotNull<soul::mat4f32*> local_transform_view_;
    soul::NotNull<soul::mat4f32*> world_transform_view_;

    template <typename... ComponentTs>
    friend class EntityManager;

    EntityView(
      soul::NotNull<soul::String*> name_view,
      soul::NotNull<soul::mat4f32*> local_transform_view,
      soul::NotNull<soul::mat4f32*> world_transform_view)
        : name_view_(name_view),
          local_transform_view_(local_transform_view),
          world_transform_view_(world_transform_view)
    {
    }

  public:
    auto name_ref() -> soul::String&
    {
      return *name_view_;
    }

    [[nodiscard]]
    auto name_ref() const -> const soul::String&
    {
      return *name_view_;
    }

    auto local_transform_ref() -> soul::mat4f32&
    {
      return *local_transform_view_;
    }

    [[nodiscard]]
    auto local_transform_ref() const -> const soul::mat4f32&
    {
      return *local_transform_view_;
    }

    auto world_transform_ref() -> soul::mat4f32&
    {
      return *world_transform_view_;
    }

    [[nodiscard]]
    auto world_transform_ref() const -> const soul::mat4f32&
    {
      return *world_transform_view_;
    }
  };

  template <typename ComponentT, soul::memory::allocator_type AllocatorT = soul::memory::Allocator>
  class ComponentManager
  {
  private:
    soul::HashMap<EntityId, usize> map_;
    soul::Vector<EntityId, AllocatorT> entities_;
    soul::Vector<ComponentT, AllocatorT> components_;

  public:
    explicit ComponentManager(AllocatorT* allocator = soul::get_default_allocator())
        : map_(allocator), entities_(allocator), components_(allocator)
    {
    }
    void add(EntityId entity_id, soul::OwnRef<ComponentT> component)
    {
      SOUL_ASSERT(0, !map_.contains(entity_id), "Entity already has this component");
      map_.insert(entity_id, entities_.size());
      entities_.push_back(entity_id);
      components_.push_back(std::move(component));
    }

    void remove(EntityId entity_id)
    {
      const auto index = map_[entity_id];
      map_.remove(entity_id);
      entities_.remove(index);
      components_.remove(index);
      if (index < entities_.size())
      {
        map_[entities_[index]] = index;
      }
    }

    auto try_remove(EntityId entity_id) -> b8
    {
      if (!map_.contains(entity_id))
      {
        return false;
      }
      remove(entity_id);
      return true;
    }

    [[nodiscard]]
    auto has_component(EntityId entity_id) const -> b8
    {
      return map_.contains(entity_id);
    }

    auto component_ref(EntityId entity_id) -> ComponentT&
    {
      return components_[map_[entity_id]];
    }

    auto component_ref(EntityId entity_id) const -> const ComponentT&
    {
      return components_[map_[entity_id]];
    }

    [[nodiscard]]
    auto size() const -> usize
    {
      return components_.size();
    }

    template <typename Fn>
    void for_each_with_entity_id(Fn fn)
    {
      for (usize i = 0; i < entities_.size(); i++)
      {
        std::invoke(fn, components_[i], entities_[i]);
      }
    }

    template <typename Fn>
    void for_each_with_entity_id(Fn fn) const
    {
      for (usize i = 0; i < entities_.size(); i++)
      {
        std::invoke(fn, components_[i], entities_[i]);
      }
    }

    template <typename Fn>
    void for_each(Fn fn)
    {
      for (usize i = 0; i < entities_.size(); i++)
      {
        std::invoke(fn, components_[i]);
      }
    }

    template <typename Fn>
    void for_each(Fn fn) const
    {
      for (usize i = 0; i < entities_.size(); i++)
      {
        std::invoke(fn, components_[i]);
      }
    }
  };

  struct EntityHierarchyData
  {
    EntityId parent       = EntityId::Null();
    EntityId first_child  = EntityId::Null();
    EntityId prev_sibling = EntityId::Null();
    EntityId next_sibling = EntityId::Null();
  };

  enum EntityStructureTag
  {
    NAME,
    LOCAL_TRANSFORM,
    WORLD_TRANSFORM,
    NORMAL_TRANSFORM,
    ENTITY_HIERARCHY_DATA,
    COUNT
  };

  using EntityStructure =
    soul::Tuple<soul::String, soul::mat4f32, soul::mat4f32, soul::mat4f32, EntityHierarchyData>;

  template <typename... ComponentTs>
  class EntityManager
  {
  public:
    using internal_index_type = u64;
    static_assert(!soul::has_duplicate_type_v<ComponentTs...>);

  private:
    static constexpr u32 MINIMUM_FREE_INDICES = 1024;

    struct Metadata
    {
      internal_index_type internal_index = 0;
      u32 generation                     = 0;
    };

    soul::Vector<Metadata> metadatas_;
    soul::Vector<u64> internal_to_external_;
    soul::Deque<u64> free_indices_;
    soul::SoaVector<EntityStructure> entities_;
    soul::Tuple<ComponentManager<ComponentTs>...> component_managers_;
    EntityId root_entity_;

    [[nodiscard]]
    auto get_internal_index(EntityId entity_id) const -> internal_index_type
    {
      SOUL_ASSERT(0, is_alive(entity_id), "Accessing dead or null EntityId");
      return metadatas_[entity_id.index()].internal_index;
    }

    void unlink_from_parent(EntityId entity_id)
    {
      const auto internal_idx = get_internal_index(entity_id);
      auto& hierarchy         = entities_.ref<ENTITY_HIERARCHY_DATA>(internal_idx);
      const EntityId parent   = hierarchy.parent;
      const EntityId prev     = hierarchy.prev_sibling;
      const EntityId next     = hierarchy.next_sibling;

      if (!prev.is_null())
      {
        entities_.ref<ENTITY_HIERARCHY_DATA>(get_internal_index(prev)).next_sibling = next;
      } else if (!parent.is_null())
      {
        auto& parent_hierarchy = entities_.ref<ENTITY_HIERARCHY_DATA>(get_internal_index(parent));
        if (parent_hierarchy.first_child == entity_id)
        {
          parent_hierarchy.first_child = next;
        }
      }

      if (!next.is_null())
      {
        entities_.ref<ENTITY_HIERARCHY_DATA>(get_internal_index(next)).prev_sibling = prev;
      }

      hierarchy.parent       = EntityId::Null();
      hierarchy.prev_sibling = EntityId::Null();
      hierarchy.next_sibling = EntityId::Null();
    }

    void link_to_parent(EntityId entity_id, EntityId parent_entity_id)
    {
      const auto parent_idx   = get_internal_index(parent_entity_id);
      const auto next_sibling = entities_.ref<ENTITY_HIERARCHY_DATA>(parent_idx).first_child;
      auto& hierarchy         = entities_.ref<ENTITY_HIERARCHY_DATA>(get_internal_index(entity_id));

      hierarchy.parent       = parent_entity_id;
      hierarchy.prev_sibling = EntityId::Null();
      hierarchy.next_sibling = next_sibling;

      entities_.ref<ENTITY_HIERARCHY_DATA>(parent_idx).first_child = entity_id;
      if (!next_sibling.is_null())
      {
        entities_.ref<ENTITY_HIERARCHY_DATA>(get_internal_index(next_sibling)).prev_sibling =
          entity_id;
      }
    }

    template <typename Fn>
    void update_world_transform_recursive_impl(
      EntityId entity_id, const soul::mat4f32& parent_transform, Fn&& on_updated)
    {
      const auto idx            = get_internal_index(entity_id);
      const auto world          = soul::math::mul(parent_transform, entities_.ref<LOCAL_TRANSFORM>(idx));
      entities_.ref<WORLD_TRANSFORM>(idx)  = world;
      entities_.ref<NORMAL_TRANSFORM>(idx) = soul::math::transpose(soul::math::inverse(world));
      on_updated(entity_id);

      EntityId child = entities_.ref<ENTITY_HIERARCHY_DATA>(idx).first_child;
      while (!child.is_null())
      {
        update_world_transform_recursive_impl(child, world, on_updated);
        child = entities_.ref<ENTITY_HIERARCHY_DATA>(get_internal_index(child)).next_sibling;
      }
    }

  public:
    explicit EntityManager(soul::memory::Allocator* allocator = soul::get_default_allocator())
        : metadatas_(allocator),
          internal_to_external_(allocator),
          free_indices_(allocator),
          entities_(allocator),
          component_managers_(ComponentManager<ComponentTs>(allocator)...),
          root_entity_(EntityId::Create(0, 0))
    {
      metadatas_.push_back(Metadata{
        .internal_index = 0,
        .generation     = 0,
      });
      internal_to_external_.push_back(0);

      entities_.push_back(
        soul::String::From("Root Entity"_str),
        soul::mat4f32::Identity(),
        soul::mat4f32::Identity(),
        soul::mat4f32::Identity(),
        EntityHierarchyData{
          .parent       = EntityId::Null(),
          .first_child  = EntityId::Null(),
          .prev_sibling = EntityId::Null(),
          .next_sibling = EntityId::Null(),
        });
    }

    [[nodiscard]]
    auto create(const EntityDesc& desc) -> EntityId
    {
      const u64 internal_index = entities_.size();

      const u64 external_id = [&]() -> u64
      {
        if (free_indices_.size() > MINIMUM_FREE_INDICES)
        {
          const u64 recycled               = free_indices_.pop_front();
          metadatas_[recycled].internal_index = internal_index;
          return recycled;
        }
        const u64 id = metadatas_.size();
        metadatas_.push_back(Metadata{
          .internal_index = internal_index,
          .generation     = 0,
        });
        return id;
      }();

      const auto entity_id = EntityId::Create(external_id, metadatas_[external_id].generation);

      const auto parent_entity_id =
        desc.parent_entity_id.is_null() ? root_entity_ : desc.parent_entity_id;
      const auto parent_structure_index = get_internal_index(parent_entity_id);
      const auto parent_world_transform = entities_.ref<WORLD_TRANSFORM>(parent_structure_index);
      const auto world_transform        = soul::math::mul(parent_world_transform, desc.local_transform);

      entities_.push_back(
        soul::String::From(desc.name),
        desc.local_transform,
        world_transform,
        soul::math::transpose(soul::math::inverse(world_transform)),
        EntityHierarchyData{});
      internal_to_external_.push_back(external_id);

      link_to_parent(entity_id, parent_entity_id);
      return entity_id;
    }

    [[nodiscard]]
    auto root_entity_id() const -> EntityId
    {
      return root_entity_;
    }

    template <typename ComponentT>
      requires(soul::get_type_count_v<ComponentT, ComponentTs...> == 1)
    void add_component(EntityId entity_id, soul::OwnRef<ComponentT> component)
    {
      SOUL_ASSERT(0, is_alive(entity_id), "Adding component to dead EntityId");
      auto& component_manager =
        component_managers_.template ref<soul::get_type_index_v<ComponentT, ComponentTs...>>();
      component_manager.add(entity_id, std::move(component));
    }

    template <typename ComponentT>
      requires(soul::get_type_count_v<ComponentT, ComponentTs...> == 1)
    void remove_component(EntityId entity_id)
    {
      auto& component_manager =
        component_managers_.template ref<soul::get_type_index_v<ComponentT, ComponentTs...>>();
      component_manager.remove(entity_id);
    }

    template <typename ComponentT>
    [[nodiscard]]
    auto has_component(EntityId entity_id) const -> b8
    {
      if (!is_alive(entity_id))
      {
        return false;
      }
      const auto& component_manager =
        component_managers_.template ref<soul::get_type_index_v<ComponentT, ComponentTs...>>();
      return component_manager.has_component(entity_id);
    }

    template <typename ComponentT>
    [[nodiscard]]
    auto component_ref(EntityId entity_id) -> ComponentT&
    {
      SOUL_ASSERT(0, is_alive(entity_id), "Accessing component on dead EntityId");
      auto& component_manager =
        component_managers_.template ref<soul::get_type_index_v<ComponentT, ComponentTs...>>();
      return component_manager.component_ref(entity_id);
    }

    template <typename ComponentT>
    [[nodiscard]]
    auto component_ref(EntityId entity_id) const -> const ComponentT&
    {
      SOUL_ASSERT(0, is_alive(entity_id), "Accessing component on dead EntityId");
      const auto& component_manager =
        component_managers_.template ref<soul::get_type_index_v<ComponentT, ComponentTs...>>();
      return component_manager.component_ref(entity_id);
    }

    [[nodiscard]]
    auto is_alive(EntityId entity_id) const -> b8
    {
      if (entity_id.is_null())
      {
        return false;
      }
      const u64 idx = entity_id.index();
      return idx < metadatas_.size() && metadatas_[idx].generation == entity_id.generation();
    }

    void destroy(EntityId entity_id)
    {
      SOUL_ASSERT(0, is_alive(entity_id), "Destroying dead or null EntityId");
      SOUL_ASSERT(0, entity_id != root_entity_, "Cannot destroy root entity");

      unlink_from_parent(entity_id);

      (component_managers_.template ref<soul::get_type_index_v<ComponentTs, ComponentTs...>>()
         .try_remove(entity_id),
       ...);

      const u64 ext_idx      = entity_id.index();
      const u64 internal_idx = metadatas_[ext_idx].internal_index;
      metadatas_[ext_idx].generation++;

      entities_.remove(internal_idx);
      internal_to_external_.remove(internal_idx);
      if (internal_idx < internal_to_external_.size())
      {
        const u64 moved_ext_idx             = internal_to_external_[internal_idx];
        metadatas_[moved_ext_idx].internal_index = internal_idx;
      }
      free_indices_.push_back(ext_idx);
    }

    void reparent(EntityId entity_id, EntityId new_parent_id)
    {
      SOUL_ASSERT(0, is_alive(entity_id), "Reparenting dead EntityId");
      SOUL_ASSERT(0, entity_id != root_entity_, "Cannot reparent root entity");
      const EntityId target_parent = new_parent_id.is_null() ? root_entity_ : new_parent_id;
      SOUL_ASSERT(0, is_alive(target_parent), "New parent is dead");

      const soul::mat4f32 current_world = world_transform_ref(entity_id);
      unlink_from_parent(entity_id);
      link_to_parent(entity_id, target_parent);
      set_world_transform(entity_id, current_world);
    }

    auto name_ref(EntityId entity_id) -> soul::String&
    {
      return entities_.ref<NAME>(get_internal_index(entity_id));
    }

    [[nodiscard]]
    auto name_ref(EntityId entity_id) const -> const soul::String&
    {
      return entities_.ref<NAME>(get_internal_index(entity_id));
    }

    auto world_transform_ref(EntityId entity_id) -> soul::mat4f32&
    {
      return entities_.ref<WORLD_TRANSFORM>(get_internal_index(entity_id));
    }

    [[nodiscard]]
    auto world_transform_ref(EntityId entity_id) const -> const soul::mat4f32&
    {
      return entities_.ref<WORLD_TRANSFORM>(get_internal_index(entity_id));
    }

    [[nodiscard]]
    auto normal_transform_ref(EntityId entity_id) const -> const soul::mat4f32&
    {
      return entities_.ref<NORMAL_TRANSFORM>(get_internal_index(entity_id));
    }

    auto local_transform_ref(EntityId entity_id) -> soul::mat4f32&
    {
      return entities_.ref<LOCAL_TRANSFORM>(get_internal_index(entity_id));
    }

    [[nodiscard]]
    auto local_transform_ref(EntityId entity_id) const -> const soul::mat4f32&
    {
      return entities_.ref<LOCAL_TRANSFORM>(get_internal_index(entity_id));
    }

    template <typename Fn>
    void set_world_transform(EntityId entity_id, const soul::mat4f32& world_transform, Fn&& on_updated)
    {
      const auto& hierarchy_data  = hierarchy_data_ref(entity_id);
      const auto parent_entity_id = hierarchy_data.parent;
      const auto parent_transform = parent_entity_id.is_null()
                                      ? soul::mat4f32::Identity()
                                      : world_transform_ref(parent_entity_id);
      local_transform_ref(entity_id) =
        soul::math::mul(soul::math::inverse(parent_transform), world_transform);
      update_world_transform_recursive_impl(entity_id, parent_transform, on_updated);
    }

    void set_world_transform(EntityId entity_id, const soul::mat4f32& world_transform)
    {
      set_world_transform(entity_id, world_transform, [](EntityId) {});
    }

    template <typename Fn>
    void set_local_transform(EntityId entity_id, const soul::mat4f32& local_transform, Fn&& on_updated)
    {
      local_transform_ref(entity_id) = local_transform;
      const auto& hierarchy_data     = hierarchy_data_ref(entity_id);
      const auto parent_entity_id    = hierarchy_data.parent;
      const auto parent_transform    = parent_entity_id.is_null()
                                         ? soul::mat4f32::Identity()
                                         : world_transform_ref(parent_entity_id);
      update_world_transform_recursive_impl(entity_id, parent_transform, on_updated);
    }

    void set_local_transform(EntityId entity_id, const soul::mat4f32& local_transform)
    {
      set_local_transform(entity_id, local_transform, [](EntityId) {});
    }

    [[nodiscard]]
    auto hierarchy_data_ref(EntityId entity_id) const -> const EntityHierarchyData&
    {
      return entities_.ref<ENTITY_HIERARCHY_DATA>(get_internal_index(entity_id));
    }

    [[nodiscard]]
    auto entity_view(EntityId entity_id) -> EntityView
    {
      const auto internal_index  = get_internal_index(entity_id);
      auto* name_view            = &entities_.ref<NAME>(internal_index);
      auto* local_transform_view = &entities_.ref<LOCAL_TRANSFORM>(internal_index);
      auto* world_transform_view = &entities_.ref<WORLD_TRANSFORM>(internal_index);
      return EntityView(name_view, local_transform_view, world_transform_view);
    }

    [[nodiscard]]
    auto entity_count() const -> usize
    {
      return entities_.size();
    }

    [[nodiscard]]
    auto is_empty() const -> b8
    {
      return entities_.empty();
    }

    template <typename ComponentT, typename Fn>
    void for_each_component(Fn fn)
    {
      static_assert(
        soul::get_type_count_v<ComponentT, ComponentTs...> == 1,
        "Component is not registered within EntityManager");

      auto& component_manager =
        component_managers_.template ref<soul::get_type_index_v<ComponentT, ComponentTs...>>();
      component_manager.for_each(fn);
    }

    template <typename ComponentT, typename Fn>
    void for_each_component(Fn fn) const
    {
      static_assert(
        soul::get_type_count_v<ComponentT, ComponentTs...> == 1,
        "Component is not registered within EntityManager");

      const auto& component_manager =
        component_managers_.template ref<soul::get_type_index_v<ComponentT, ComponentTs...>>();
      component_manager.for_each(fn);
    }

    template <typename ComponentT, typename Fn>
    void for_each_component_with_entity_id(Fn fn)
    {
      static_assert(
        soul::get_type_count_v<ComponentT, ComponentTs...> == 1,
        "Component is not registered within EntityManager");

      auto& component_manager =
        component_managers_.template ref<soul::get_type_index_v<ComponentT, ComponentTs...>>();
      component_manager.for_each_with_entity_id(fn);
    }

    template <typename ComponentT, typename Fn>
    void for_each_component_with_entity_id(Fn fn) const
    {
      static_assert(
        soul::get_type_count_v<ComponentT, ComponentTs...> == 1,
        "Component is not registered within EntityManager");

      const auto& component_manager =
        component_managers_.template ref<soul::get_type_index_v<ComponentT, ComponentTs...>>();
      component_manager.for_each_with_entity_id(fn);
    }
  };

} // namespace renderlab
