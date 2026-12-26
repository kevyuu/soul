#include "pica_pica_demo.h"

#include "math/matrix.h"
#include "math/quaternion.h"
#include "type.h"

namespace renderlab
{
  auto PicaPicaDemo::asset_path() const -> Path
  {
    return Path::From("resources/gltf/pica_pica.gltf"_str);
  }

  void PicaPicaDemo::configure_scene(NotNull<World*> world)
  {
    light_entity_id_ = world->create_entity(
      EntityDesc{
        .name            = "Light"_str,
        .local_transform = mat4f32::Identity(),
        .parent_entity_id =
          light_entity_id_.is_null() ? world->root_entity_id() : light_entity_id_,
      });
    world->add_light(
      light_entity_id_, LightComponent::Directional({1.0_f32, 1.0_f32, 1.0_f32}, 1.0_f32));
    const auto light_quat = math::quat_euler_angles(vec3f32(-1.429f, -0.0f, 0.269f));
    const auto light_transform_mat =
      math::compose_transform(vec3f32(1.0_f32), light_quat, vec3f32(1.0_f32));
    world->set_world_transform(light_entity_id_, light_transform_mat);
  }
} // namespace renderlab
