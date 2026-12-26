#include "materials.h"

#include "editor/store.h"

#include <algorithm>
#include <bit>
#include <deque>
#include <string>
#include <vector>
#include <unordered_set>

namespace renderlab::gui
{
  namespace
  {
    using Choice = app::Gui::Choice;

    template <class Id>
    struct Choices
    {
      std::vector<Id> ids;
      std::vector<Choice> rows;

      void add(Id id, Choice choice)
      {
        ids.push_back(id);
        rows.push_back(choice);
      }

      auto index(Id id) const -> int
      {
        const auto it = std::ranges::find(ids, id);
        return it == ids.end() ? -1 : int(it - ids.begin());
      }
    };

    auto preview(const AssetRegistry& assets, TextureAssetId id) -> gpu::TextureID
    {
      return assets.is_valid_texture(id) ? assets.get_gpu_texture(id) : gpu::TextureID::Null();
    }
  }

  void MaterialInspector::draw(app::Gui& gui, EditorStore& store, EntityId entity)
  {
    const auto& assets   = store.asset_registry_cref();
    const auto& comp     = *store.world_cref().try_get_renderable(entity).some_ref();
    const auto& defaults = assets.mesh_cref(comp.mesh_id).default_materials;
    if (defaults.empty())
    {
      return;
    }
    gui.push_id(entity.to_underlying());
    int slot = 0;
    if (defaults.size() > 1)
    {
      slot = std::clamp(gui.stored_int("slot"_str), 0, int(defaults.size()) - 1);
      gui.push_id(int(comp.mesh_id.index()));
      const bool changed = gui.slider("Material slot"_str, &slot, 0, int(defaults.size()) - 1);
      gui.pop_id();
      if (changed)
      {
        gui.store_int("slot"_str, slot);
      }
    }

    const auto override_id = slot < comp.material_overrides.size() ? comp.material_overrides[slot]
                                                                   : MaterialAssetId::Null();
    const auto actual      = override_id.is_null() ? defaults[slot] : override_id;
    std::deque<std::string> names;
    const auto material_choice = [&](MaterialAssetId id) -> Choice
    {
      if (!assets.is_valid_material(id))
      {
        return {"None"_str};
      }
      const auto& mat   = assets.material_cref(id);
      const auto c      = mat.base_color_factor;
      const vec3f32 tint{c.x, c.y, c.z};
      const auto prefix = id == defaults[slot] ? "Default / " : "";
      names.push_back(prefix + std::string(mat.name.c_str()) + "  #" + std::to_string(id.index()));
      return {
        StringView(names.back().c_str()), preview(assets, mat.base_color_texture), tint, true};
    };
    gui.push_id(slot);
    MaterialAssetId next = actual;
    const auto current   = material_choice(actual);
    if (gui.begin_dropdown("Material"_str, current))
    {
      Choices<MaterialAssetId> materials;
      assets.for_each_material(
        [&](MaterialAssetId id, const MaterialAsset&)
        {
          materials.add(id, material_choice(id));
        });
      int selected = materials.index(actual);
      if (gui.search_results(picker_, materials.rows, &selected))
      {
        next = materials.ids[selected];
      }
      gui.end_dropdown();
    }
    bool reset = false;
    if (!override_id.is_null())
    {
      reset = gui.small_button_right("Restore mesh default"_str);
    }
    if (next != actual || reset)
    {
      if (reset)
      {
        next = defaults[slot];
      }
      store.set_material_override(
        entity, slot, next == defaults[slot] ? MaterialAssetId::Null() : next);
    } else if (assets.is_valid_material(actual))
    {
      const auto& m = assets.material_cref(actual);
      MaterialAssetDesc desc{
        .name                       = m.name.cview(),
        .base_color_texture         = m.base_color_texture,
        .metallic_roughness_texture = m.metallic_roughness_texture,
        .normal_texture             = m.normal_texture,
        .emissive_texture           = m.emissive_texture,
        .base_color_factor          = m.base_color_factor,
        .metallic_factor            = m.metallic_factor,
        .roughness_factor           = m.roughness_factor,
        .emissive_factor            = m.emissive_factor};
      const auto field = [&](const char* label, TextureAssetId& id, bool srgb)
      {
        const auto texture_choice =
          [&](TextureAssetId map, const MaterialAsset& source, const char* channel) -> Choice
        {
          if (!assets.is_valid_texture(map))
          {
            return {"None"_str};
          }
          const auto handle = assets.get_gpu_texture(map);
          const auto name   = assets.get_gpu_system()->texture_name_view(handle);
          std::string text(name.data(), name.size());
          if (text.empty() || text == "Texture")
          {
            text = std::string(source.name.c_str()) + " / " + channel;
          }
          names.push_back(text + "  #" + std::to_string(map.index()));
          return {StringView(names.back().c_str()), handle};
        };
        const auto before = id;
        const auto choice = texture_choice(id, m, label);
        if (gui.begin_dropdown(StringView(label), choice))
        {
          Choices<TextureAssetId> maps;
          maps.add(TextureAssetId::Null(), {"None"_str});
          std::unordered_set<u64> seen;
          assets.for_each_material(
            [&](MaterialAssetId, const MaterialAsset& source)
            {
              const auto add = [&](TextureAssetId map, const char* channel)
              {
                if (assets.is_valid_texture(map) && seen.insert(map.to_underlying()).second)
                {
                  maps.add(map, texture_choice(map, source, channel));
                }
              };
              if (srgb)
              {
                add(source.base_color_texture, "Color");
                add(source.emissive_texture, "Emissive");
              } else
              {
                add(source.normal_texture, "Normal");
                add(source.metallic_roughness_texture, "Metal/Rough");
              }
            });
          int index = maps.index(id);
          if (gui.search_results(picker_, maps.rows, &index))
          {
            id = maps.ids[index];
          }
          gui.end_dropdown();
        }
        const auto payload_type = srgb ? "RL_SRGB" : "RL_LINEAR";
        auto key                = id.to_underlying();
        if (gui.texture_drop(payload_type, preview(assets, id), &key))
        {
          const auto dropped = std::bit_cast<TextureAssetId>(key);
          if (assets.is_valid_texture(dropped))
          {
            id = dropped;
          }
        }
        return id != before;
      };
      bool changed = field("Base color", desc.base_color_texture, true);
      changed |= field("Metal / Rough", desc.metallic_roughness_texture, false);
      changed |= field("Normal", desc.normal_texture, false);
      changed |= field("Emissive", desc.emissive_texture, true);
      if (changed)
      {
        store.set_local_material(entity, slot, desc);
      }
    }
    gui.pop_id();
    gui.pop_id();
  }
}
