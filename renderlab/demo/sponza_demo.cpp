#include "sponza_demo.h"

#include "math/matrix.h"
#include "math/quaternion.h"
#include "type.h"

namespace renderlab
{
  auto SponzaDemo::asset_path() const -> Path
  {
    return Path::From("C:/Users/kevin/Dev/asset/AIUE_vol1_06.glb"_str);
  }

  void SponzaDemo::configure_scene(NotNull<World*> world)
  {
    light_entity_id_ = world->create_entity(
      EntityDesc{
        .name            = "Light"_str,
        .local_transform = mat4f32::Identity(),
        .parent_entity_id =
          light_entity_id_.is_null() ? world->root_entity_id() : light_entity_id_,
      });
    const vec3f32 light_color = vec3f32(218.0f / 255.0f, 210.0f / 255.0f, 167.0f / 255.0f);
    world->add_light(light_entity_id_, LightComponent::Directional(light_color, 50.0_f32));
    const auto light_quat = math::quat_euler_angles(vec3f32(1.237f, 1.088f, -2.824f));
    const auto light_transform_mat =
      math::compose_transform(vec3f32(1.0_f32), light_quat, vec3f32(1.0_f32));
    world->set_world_transform(light_entity_id_, light_transform_mat);

    const auto camera_quat = math::quat_euler_angles(vec3f32(0.049f, 1.180f, 0.0f));
    const auto camera_transform_mat =
      math::compose_transform(vec3f32(9.944_f32, 0.979f, 0.963f), camera_quat, vec3f32(1.0f));
    const auto camera_entity_id = world->render_camera_entity_id();
    world->set_world_transform(camera_entity_id, camera_transform_mat);
  }
} // namespace renderlab
