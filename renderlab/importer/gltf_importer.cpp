#include <limits>
#include <ranges>

#include "core/vec.h"
#include "gltf_importer.h"

#include "asset/load_batch.h"
#include "core/config.h"
#include "core/log.h"
#include "core/panic.h"
#include "core/string.h"
#include "core/util.h"
#include "core/vector.h"
#include "gpu/system.h"
#include "gpu/type.h"
#include "math/aabb.h"
#include "runtime/runtime.h"
#include "runtime/scope_allocator.h"
#include "stb_image.h"

#include "asset/asset_registry.h"
#include "render/render_scene.h"
#include "scene/world.h"
#include "type.h"
#include "type.shared.hlsl"

#define CGLTF_IMPLEMENTATION
#include "cgltf.h"

namespace renderlab
{
  constexpr auto GLTF_FRONT_FACE = gpu::FrontFace::COUNTER_CLOCKWISE;

  namespace
  {
    auto get_vertex_count(const cgltf_primitive& primitive) -> usize
    {
      return primitive.attributes[0].data->count;
    }

    // Sometimes a glTF bufferview includes unused data at the end (e.g. in skinning.gltf) so we
    // need to compute the correct size of the vertex buffer. Filament automatically infers the size
    // of driver-level vertex buffers from the attribute data (stride, count, offset) and clients
    // are expected to avoid uploading data blobs that exceed this size. Since this information
    // doesn't exist in the glTF we need to compute it manually. This is a bit of a cheat,
    // cgltf_calc_size is private but its implementation file is available in this cpp file.
    auto compute_binding_size(const cgltf_accessor& accessor) -> u32
    {
      const cgltf_size element_size = cgltf_calc_size(accessor.type, accessor.component_type);
      return cast<u32>(accessor.stride * (accessor.count - 1) + element_size);
    }

    auto compute_binding_offset(const cgltf_accessor& accessor) -> u32
    {
      return cast<u32>(accessor.offset + accessor.buffer_view->offset);
    }

    auto try_get_topology(const cgltf_primitive_type in) -> Option<gpu::Topology>
    {
      using namespace soul::gpu;
      switch (in)
      { // NOLINT
      case cgltf_primitive_type_points: return someopt(Topology::POINT_LIST);
      case cgltf_primitive_type_lines: return someopt(Topology::LINE_LIST);
      case cgltf_primitive_type_triangles: return someopt(Topology::TRIANGLE_LIST);
      case cgltf_primitive_type_line_loop:
      case cgltf_primitive_type_line_strip:
      case cgltf_primitive_type_triangle_strip:
      case cgltf_primitive_type_triangle_fan: return nilopt;
      }
      return nilopt;
    }

#define GL_NEAREST                0x2600
#define GL_LINEAR                 0x2601
#define GL_NEAREST_MIPMAP_NEAREST 0x2700
#define GL_LINEAR_MIPMAP_NEAREST  0x2701
#define GL_NEAREST_MIPMAP_LINEAR  0x2702
#define GL_LINEAR_MIPMAP_LINEAR   0x2703
#define GL_REPEAT                 0x2901
#define GL_MIRRORED_REPEAT        0x8370
#define GL_CLAMP_TO_EDGE          0x812F

    auto get_wrap_mode(cgltf_int wrap) -> soul::gpu::TextureWrap
    {
      switch (wrap)
      {
      case GL_REPEAT: return soul::gpu::TextureWrap::REPEAT;
      case GL_MIRRORED_REPEAT: return soul::gpu::TextureWrap::MIRRORED_REPEAT;
      case GL_CLAMP_TO_EDGE: return soul::gpu::TextureWrap::CLAMP_TO_EDGE;
      default: return soul::gpu::TextureWrap::REPEAT;
      }
    }

    auto get_sampler_desc(const cgltf_sampler& srcSampler) -> soul::gpu::SamplerDesc
    {
      soul::gpu::SamplerDesc res;
      res.wrap_u = get_wrap_mode(srcSampler.wrap_s);
      res.wrap_v = get_wrap_mode(srcSampler.wrap_t);
      switch (srcSampler.min_filter)
      {
      case GL_NEAREST: res.min_filter = soul::gpu::TextureFilter::NEAREST; break;
      case GL_LINEAR: res.min_filter = soul::gpu::TextureFilter::LINEAR; break;
      case GL_NEAREST_MIPMAP_NEAREST:
        res.min_filter    = soul::gpu::TextureFilter::NEAREST;
        res.mipmap_filter = soul::gpu::TextureFilter::NEAREST;
        break;
      case GL_LINEAR_MIPMAP_NEAREST:
        res.min_filter    = soul::gpu::TextureFilter::LINEAR;
        res.mipmap_filter = soul::gpu::TextureFilter::NEAREST;
        break;
      case GL_NEAREST_MIPMAP_LINEAR:
        res.min_filter    = soul::gpu::TextureFilter::NEAREST;
        res.mipmap_filter = soul::gpu::TextureFilter::LINEAR;
        break;
      case GL_LINEAR_MIPMAP_LINEAR:
      default:
        res.min_filter    = soul::gpu::TextureFilter::LINEAR;
        res.mipmap_filter = soul::gpu::TextureFilter::LINEAR;
        break;
      }

      switch (srcSampler.mag_filter)
      {
      case GL_NEAREST: res.mag_filter = soul::gpu::TextureFilter::NEAREST; break;
      case GL_LINEAR:
      default: res.mag_filter = soul::gpu::TextureFilter::LINEAR; break;
      }
      return res;
    }

    struct AttributeBuffer
    {
      const byte* data;
      usize data_count;
      usize stride;
      usize type_size;
      usize type_alignment;
    };

    auto create_attribute_buffer(
      NotNull<memory::Allocator*> allocator,
      const cgltf_attribute& src_attribute,
      const cgltf_accessor& accessor) -> AttributeBuffer
    {
      if (
        (accessor.is_sparse != 0) || src_attribute.type == cgltf_attribute_type_tangent ||
        src_attribute.type == cgltf_attribute_type_normal ||
        src_attribute.type == cgltf_attribute_type_position)
      {

        const cgltf_size num_floats = accessor.count * cgltf_num_components(accessor.type);

        f32* generated = allocator->allocate_array<f32>(num_floats);
        cgltf_accessor_unpack_floats(&accessor, generated, num_floats);
        usize type_size = cgltf_num_components(accessor.type) * sizeof(f32);

        return {cast<byte*>(generated), accessor.count, type_size, type_size, sizeof(f32)};
      }

      auto buffer_data = cast<const byte*>(accessor.buffer_view->buffer->data);
      return {
        buffer_data + compute_binding_offset(accessor),
        accessor.count,
        accessor.stride,
        cgltf_calc_size(accessor.type, accessor.component_type),
        cgltf_component_size(accessor.component_type)};
    }

    struct AttributeData
    {
      vec3f32* positions  = nullptr;
      vec3f32* normals    = nullptr;
      vec4f32* tangents   = nullptr;
      vec2f32* tex_coords = nullptr;
      usize vertex_count  = 0;
      math::AABB aabb;
    };

    auto create_attribute_data(
      const cgltf_primitive& src_primitive, NotNull<soul::memory::Allocator*> allocator)
      -> AttributeData
    {
      usize vertex_count = get_vertex_count(src_primitive);
      AttributeData attribute_data;
      attribute_data.vertex_count = vertex_count;
      for (cgltf_size attr_index = 0; attr_index < src_primitive.attributes_count; attr_index++)
      {
        const cgltf_attribute& src_attribute = src_primitive.attributes[attr_index];
        const cgltf_accessor& accessor       = *src_attribute.data;

        AttributeBuffer attribute_buffer =
          create_attribute_buffer(allocator, src_attribute, accessor);

        if (src_attribute.type == cgltf_attribute_type_position)
        {

          SOUL_ASSERT(0, sizeof(vec3f32) == attribute_buffer.stride);
          attribute_data.positions = cast<vec3f32*>(attribute_buffer.data);
          attribute_data.aabb =
            math::AABB(vec3f32::FromData(accessor.min), vec3f32::FromData(accessor.max));

        } else if (src_attribute.type == cgltf_attribute_type_tangent)
        {

          SOUL_ASSERT(0, sizeof(vec4f32) == attribute_buffer.stride);
          attribute_data.tangents = cast<vec4f32*>(attribute_buffer.data);

        } else if (src_attribute.type == cgltf_attribute_type_normal)
        {

          SOUL_ASSERT(0, sizeof(vec3f32) == attribute_buffer.stride);
          attribute_data.normals = cast<vec3f32*>(attribute_buffer.data);

        } else if (src_attribute.type == cgltf_attribute_type_texcoord && src_attribute.index == 0)
        {

          const cgltf_size num_floats = accessor.count * cgltf_num_components(accessor.type);
          auto generated              = allocator->allocate_array<float>(num_floats);
          cgltf_accessor_unpack_floats(&accessor, generated, num_floats);
          attribute_data.tex_coords = cast<vec2f32*>(generated);
        }
      }

      return attribute_data;
    }

    auto create_static_vertexes(
      const cgltf_primitive& src_primitive, NotNull<memory::Allocator*> allocator)
      -> soul::Vector<StaticVertexData>
    {
      const auto attribute_data     = create_attribute_data(src_primitive, allocator);
      const auto vertex_count       = get_vertex_count(src_primitive);
      auto static_vertex_from_index = [=](usize i) -> StaticVertexData
      {
        return {
          .position  = attribute_data.positions[i],
          .normal    = attribute_data.normals[i],
          .tangent   = attribute_data.tangents[i],
          .tex_coord = attribute_data.tex_coords[i],
        };
      };
      return soul::Vector<StaticVertexData>::TransformIndex(
        0ull, vertex_count, static_vertex_from_index, allocator);
    }

    template <typename DstT, typename SrcT>
    auto create_index_buffer(const cgltf_accessor& indices, NotNull<memory::Allocator*> allocator)
      -> IndexData
    {
      using Index   = DstT;
      using Indexes = Vector<Index>;

      const auto buffer_data_raw =
        cast<const byte*>(indices.buffer_view->buffer->data) + compute_binding_offset(indices);
      const auto buffer_data = cast<const SrcT*>(buffer_data_raw);

      SOUL_ASSERT(0, indices.stride % sizeof(SrcT) == 0, "Stride must be multiple of source type.");
      const u64 index_stride = indices.stride / sizeof(SrcT);
      auto transform_fn      = [=](usize i)
      {
        return Index(*(buffer_data + index_stride * i));
      };
      return Indexes::TransformIndex(0ull, indices.count, transform_fn, allocator);
    }

    auto create_index_data_from_primitive(
      const cgltf_primitive& src_primitive, NotNull<memory::Allocator*> allocator) -> IndexData
    {
      using IndexType = u32;
      if (src_primitive.indices != nullptr)
      {

        const cgltf_accessor& src_indices = *src_primitive.indices;

        switch (src_primitive.indices->component_type)
        {
        case cgltf_component_type_r_8u:
        {
          return create_index_buffer<u16, u8>(src_indices, allocator);
        }
        case cgltf_component_type_r_16u:
        {
          return create_index_buffer<u16, u16>(src_indices, allocator);
        }
        case cgltf_component_type_r_32u:
        {
          return create_index_buffer<u32, u32>(src_indices, allocator);
        }
        case cgltf_component_type_r_8:
        case cgltf_component_type_r_16:
        case cgltf_component_type_r_32f:
        case cgltf_component_type_invalid:
        default: SOUL_NOT_IMPLEMENTED(); return soul::Vector<u16>(allocator);
        }
      };

      if (src_primitive.attributes_count > 0)
      {

        const usize vertex_count = src_primitive.attributes[0].data->count;
        if (vertex_count < std::numeric_limits<u16>::max())
        {
          return Vector<u16>::From(std::views::iota(u16(0), vertex_count), allocator);
        } else
        {
          return Vector<u32>::From(std::views::iota(u32(0), vertex_count), allocator);
        }
      }

      return Vector<u16>(allocator);
    };

    auto get_entity_name(const cgltf_node& entity, StringView default_entity_name) -> StringView
    {
      if (entity.name != nullptr)
      {
        return StringView(entity.name);
      }
      if ((entity.mesh != nullptr) && (entity.mesh->name != nullptr))
      {
        return StringView(entity.mesh->name);
      }
      if ((entity.light != nullptr) && (entity.light->name != nullptr))
      {
        return StringView(entity.light->name);
      }
      if ((entity.camera != nullptr) && (entity.camera->name != nullptr))
      {
        return StringView(entity.camera->name);
      }
      return default_entity_name;
    }

  } // namespace

  auto GLTFImporter::material_texture(
    const cgltf_texture* src_texture, gpu::TextureFormat format, ImportContext import_context)
    -> TextureAssetId
  {
    if (src_texture == nullptr)
    {
      return TextureAssetId::Null();
    }
    const auto cgltf_texture_index = src_texture - import_context.asset->textures;
    const auto& ids                = texture_map_[cgltf_texture_index];
    return format == gpu::TextureFormat::SRGBA8 ? ids.srgb : ids.linear;
  }

  auto GLTFImporter::create_material(
    const cgltf_material& src_material, ImportContext import_context) -> MaterialAssetId
  {

    const auto mr_config = src_material.pbr_metallic_roughness;
    MaterialAssetDesc material_desc;
    material_desc.name =
      src_material.name == nullptr ? "Unnamed"_str : StringView(src_material.name);

    material_desc.base_color_factor = vec4f32(
      mr_config.base_color_factor[0],
      mr_config.base_color_factor[1],
      mr_config.base_color_factor[2],
      mr_config.base_color_factor[3]);
    material_desc.roughness_factor = mr_config.roughness_factor;
    material_desc.metallic_factor  = mr_config.metallic_factor;
    const auto emissive_strength   = src_material.has_emissive_strength != 0
                                       ? src_material.emissive_strength.emissive_strength
                                       : 0;

    material_desc.emissive_factor =
      vec3f32::FromData(src_material.emissive_factor) * emissive_strength;

    cgltf_texture_view base_color_texture         = mr_config.base_color_texture;
    cgltf_texture_view metallic_roughness_texture = mr_config.metallic_roughness_texture;
    cgltf_texture_view normal_texture             = src_material.normal_texture;
    cgltf_texture_view emissive_texture           = src_material.emissive_texture;

    material_desc.base_color_texture =
      material_texture(base_color_texture.texture, gpu::TextureFormat::SRGBA8, import_context);
    material_desc.metallic_roughness_texture = material_texture(
      metallic_roughness_texture.texture, gpu::TextureFormat::RGBA8, import_context);
    material_desc.normal_texture =
      material_texture(normal_texture.texture, gpu::TextureFormat::RGBA8, import_context);
    material_desc.emissive_texture =
      material_texture(emissive_texture.texture, gpu::TextureFormat::SRGBA8, import_context);

    const auto cgltf_material_index     = cast<u32>(&src_material - import_context.asset->materials);
    const auto material_id              = import_context.asset_registry->create_material(material_desc);
    material_map_[cgltf_material_index] = material_id;
    return material_id;
  };

  static auto prepare_mesh(const cgltf_primitive& src_primitive) -> PreparedMesh
  {
    runtime::ScopeAllocator scope_allocator("glTF primitive"_str);
    const auto index_data     = create_index_data_from_primitive(src_primitive, &scope_allocator);
    const auto attribute_data = create_attribute_data(src_primitive, &scope_allocator);

    static_assert(ts_copy<u16IndexSpan>);
    static_assert(ts_copy<u32IndexSpan>);
    const auto indexes = index_data.visit(
      [](const auto& data) -> IndexSpan
      {
        return data.cspan();
      });
    const MeshDesc desc{
      .topology     = try_get_topology(src_primitive.type).unwrap(),
      .front_face   = GLTF_FRONT_FACE,
      .vertex_count = attribute_data.vertex_count,
      .positions =
        {
          .data      = attribute_data.positions,
          .frequency = MeshDesc::AttributeFrequency::VERTEX,
        },
      .normals =
        {
          .data      = attribute_data.normals,
          .frequency = MeshDesc::AttributeFrequency::VERTEX,
        },
      .tangents =
        {
          .data      = attribute_data.tangents,
          .frequency = MeshDesc::AttributeFrequency::VERTEX,
        },
      .tex_coords =
        {
          .data      = attribute_data.tex_coords,
          .frequency = MeshDesc::AttributeFrequency::VERTEX,
        },
      .indexes = indexes,
      .aabb    = attribute_data.aabb,
    };
    return {MeshPreprocessor::GenerateVertexes(desc), {}, desc.aabb};
  }

  auto GLTFImporter::create_entity(const cgltf_node& src_node, ImportContext import_context)
    -> EntityId
  {
    if (entity_map_.contains(&src_node))
    {
      return entity_map_[&src_node];
    }

    const auto parent_entity_id = src_node.parent == nullptr
                                    ? EntityId::Null()
                                    : create_entity(*src_node.parent, import_context);

    const auto local_transform = [](const cgltf_node& src_node) -> mat4f32
    {
      if (src_node.has_matrix != 0)
      {
        const auto transform = mat4f32::FromColumnMajorData(src_node.matrix);
        return transform;
      } else
      {
        const auto translation = vec3f32::FromData(src_node.translation);
        const auto rotation    = math::quatf32::FromData(src_node.rotation);
        const auto scale       = vec3f32::FromData(src_node.scale);
        const auto transform   = math::compose_transform(translation, rotation, scale);
        return transform;
      }
    }(src_node);

    EntityId entity_id = import_context.world->create_entity({
      .name             = get_entity_name(src_node, "Unnamed"_str),
      .local_transform  = local_transform,
      .parent_entity_id = parent_entity_id,
    });

    entity_map_.insert(&src_node, entity_id);

    if (src_node.mesh != nullptr)
    {
      const auto mesh_index = src_node.mesh - import_context.asset->meshes;
      RenderableComponent component;
      component.mesh_id = mesh_map_[mesh_index];
      import_context.world->add_renderable(entity_id, component);
    }

    return entity_id;
  }

  struct GLTFImporter::State
  {
    struct Image
    {
      const cgltf_texture* texture = nullptr; // null for the environment
      gpu::TextureFormat format    = gpu::TextureFormat::COUNT;
      String file;
      const stbi_uc* data = nullptr;
      int length          = 0;
      int width = 0, height = 0;
      std::unique_ptr<void, decltype(&stbi_image_free)> pixels{nullptr, stbi_image_free};
      gpu::TextureID uploaded;

      void read_dimensions()
      {
        int channels;
        if (data)
        {
          stbi_info_from_memory(data, length, &width, &height, &channels);
        } else if (file.size() != 0)
        {
          stbi_info(file.c_str(), &width, &height, &channels);
        }
      }

      void decode()
      {
        int channels;
        if (!texture)
        {
          pixels.reset(stbi_loadf(file.c_str(), &width, &height, &channels, 4));
        } else if (data)
        {
          pixels.reset(stbi_load_from_memory(data, length, &width, &height, &channels, 4));
        } else if (file.size() != 0)
        {
          pixels.reset(stbi_load(file.c_str(), &width, &height, &channels, 4));
        }
      }
    };

    Path path;
    NotNull<World*> world;
    NotNull<AssetRegistry*> asset_registry;
    bool environment;
    std::unique_ptr<cgltf_data, decltype(&cgltf_free)> asset{nullptr, cgltf_free};
    Vector<Image> images;
    Vector<Vector<PreparedMesh>> meshes;
    size_t primitive_count = 0, uploaded = 0, missing = 0;
    std::atomic<size_t> decoded = 0, processed = 0;
    const char* parse_error = nullptr;
    const char* failure     = nullptr;
    bool parsed = false, finalizing = false;
    LoadBatch batch;

    State(
      const Path& source,
      NotNull<World*> target_world,
      NotNull<AssetRegistry*> target_registry,
      bool hdr)
        : path(source.clone()), world(target_world), asset_registry(target_registry), environment(hdr)
    {
    }

    auto parse() -> const char*
    {
      cgltf_options options{};
      cgltf_data* raw     = nullptr;
      const auto filename = path.string();
      if (cgltf_parse_file(&options, filename.c_str(), &raw) != cgltf_result_success)
      {
        return "Cannot open or parse the glTF file.";
      }
      asset.reset(raw);
      if (cgltf_load_buffers(&options, raw, filename.c_str()) != cgltf_result_success)
      {
        return "Cannot read glTF buffers. Check external .bin files.";
      }
      if (
        !raw->scenes_count || !raw->meshes_count || cgltf_validate(raw) != cgltf_result_success ||
        std::none_of(
          raw->nodes,
          raw->nodes + raw->nodes_count,
          [](const auto& n)
          {
            return n.mesh != nullptr;
          }))
      {
        return "Invalid or empty glTF scene.";
      }

      auto formats = Vector<u8>::FillN(raw->textures_count, 0);
      auto use     = [&](const cgltf_texture* texture, gpu::TextureFormat format)
      {
        if (texture)
        {
          formats[texture - raw->textures] |= format == gpu::TextureFormat::SRGBA8 ? 1 : 2;
        }
      };
      for (const auto& mat : u64span(raw->materials, raw->materials_count))
      {
        const auto& pbr = mat.pbr_metallic_roughness;
        use(pbr.base_color_texture.texture, gpu::TextureFormat::SRGBA8);
        use(pbr.metallic_roughness_texture.texture, gpu::TextureFormat::RGBA8);
        use(mat.normal_texture.texture, gpu::TextureFormat::RGBA8);
        use(mat.emissive_texture.texture, gpu::TextureFormat::SRGBA8);
      }
      for (size_t i = 0; i < formats.size(); ++i)
      {
        for (unsigned bit : {1u, 2u})
        {
          if (!(formats[i] & bit))
          {
            continue;
          }
          auto& image        = images.emplace_back();
          image.texture      = &raw->textures[i];
          image.format       = bit == 1 ? gpu::TextureFormat::SRGBA8 : gpu::TextureFormat::RGBA8;
          const auto* source = image.texture->image;
          if (!source)
          {
            continue;
          }
          if (const auto* view = source->buffer_view)
          {
            if (view->size > INT_MAX)
            {
              continue;
            }
            image.data   = cgltf_buffer_view_data(view);
            image.length = int(view->size);
          } else if (source->uri && std::strncmp(source->uri, "data:", 5) != 0)
          {
            auto uri = String::From(source->uri);
            uri.resize(cgltf_decode_uri(uri.data()));
            image.file =
              String::From((path.parent_path() / Path::From(uri.cview())).string().c_str());
          }
        }
      }
      if (environment)
      {
        images.emplace_back().file = "resources/textures/hdri/farm_sunset_8k.hdr"_str;
      }

      meshes.resize(raw->meshes_count);
      for (size_t i = 0; i < meshes.size(); ++i)
      {
        const auto& mesh = raw->meshes[i];
        if (!mesh.primitives_count)
        {
          return "Empty mesh group.";
        }
        meshes[i].resize(mesh.primitives_count);
        primitive_count += mesh.primitives_count;
        for (const auto& p : u64span(mesh.primitives, mesh.primitives_count))
        {
          if (
            p.type != cgltf_primitive_type_triangles || !p.attributes_count ||
            (p.indices && (!p.indices->buffer_view || p.indices->is_sparse)))
          {
            return "Expected triangle meshes with ordinary indices.";
          }
          const auto count = p.indices ? p.indices->count : get_vertex_count(p);
          if (!count || count % 3)
          {
            return "Invalid triangle index count.";
          }
          bool positions = false, normals = false, uv = false;
          for (const auto& a : u64span(p.attributes, p.attributes_count))
          {
            if (!a.data->buffer_view && !a.data->is_sparse)
            {
              return "Missing vertex data.";
            }
            if (a.type == cgltf_attribute_type_position)
            {
              positions = a.data->type == cgltf_type_vec3;
            }
            if (a.type == cgltf_attribute_type_normal)
            {
              normals = a.data->type == cgltf_type_vec3;
            }
            if (a.type == cgltf_attribute_type_texcoord && !a.index)
            {
              uv = a.data->type == cgltf_type_vec2;
            }
            if (a.type == cgltf_attribute_type_tangent && a.data->type != cgltf_type_vec4)
            {
              return "Invalid tangent data.";
            }
          }
          if (!positions || !normals || !uv)
          {
            return "Meshes require positions, normals and UVs.";
          }
        }
      }
      for (auto& image : images)
      {
        image.read_dimensions();
      }
      return primitive_count ? nullptr : "No mesh primitives found.";
    }

    void schedule()
    {
      parsed  = true;
      failure = parse_error;
      if (failure)
      {
        return;
      }
      for (auto& image : images)
      {
        const size_t bytes = size_t(image.width) * image.height * (image.texture ? 4 : 16);
        batch.add(
          bytes,
          [this, &image]
          {
            image.decode();
            ++decoded;
          },
          [this, &image]
          {
            const byte white[] = {255, 255, 255, 255};
            const float sky[]  = {1, 1, 1, 1};
            if (!image.pixels)
            {
              ++missing;
            }
            const auto size  = image.pixels ? vec2u32(image.width, image.height) : vec2u32(1);
            const auto* data = static_cast<const byte*>(image.pixels.get());
            if (image.texture)
            {
              image.uploaded = asset_registry->upload_gpu_texture(
                {.name      = image.texture->name ? StringView(image.texture->name) : "Texture"_str,
                 .format    = image.format,
                 .dimension = size,
                 .data      = data ? data : white});
            } else
            {
              image.uploaded = asset_registry->get_render_scene()->upload_environment(
                size, data ? data : reinterpret_cast<const byte*>(sky));
            }
            image.pixels.reset();
            ++uploaded;
          });
      }
      for (size_t i = 0; i < meshes.size(); ++i)
      {
        for (size_t j = 0; j < meshes[i].size(); ++j)
        {
          const auto& p    = asset->meshes[i].primitives[j];
          const auto count = p.indices ? p.indices->count : get_vertex_count(p);
          batch.add(
            count * (sizeof(StaticVertexData) + sizeof(u32)),
            [this, i, j, &p]
            {
              meshes[i][j] = prepare_mesh(p);
              ++processed;
            },
            [] {});
        }
      }
    }
  };

  GLTFImporter::GLTFImporter(
    const Path& path,
    NotNull<World*> world,
    NotNull<AssetRegistry*> asset_registry,
    bool load_environment)
      : state_(std::make_unique<State>(path, world, asset_registry, load_environment))
  {
    auto& s = *state_;
    s.batch.add(
      0,
      [&s]
      {
        s.parse_error = s.parse();
      },
      [&s]
      {
        s.schedule();
      });
  }

  GLTFImporter::~GLTFImporter()
  {
    auto& s = *state_;
    s.batch.cancel_and_wait();
    for (auto& image : s.images)
    {
      if (!image.uploaded.is_null())
      {
        s.asset_registry->get_gpu_system()->destroy_texture(image.uploaded);
      }
    }
  }

  void GLTFImporter::cancel()
  {
    state_->failure = "Import cancelled.";
    state_->batch.cancel();
  }

  auto GLTFImporter::poll() -> bool
  {
    auto& s = *state_;
    if (!s.batch.pump())
    {
      return false;
    }
    if (s.failure)
    {
      return true;
    }
    if (!s.finalizing)
    {
      s.finalizing = true;
      return false;
    }
    commit();
    return true;
  }

  auto GLTFImporter::error() const -> const char*
  {
    return state_->failure;
  }

  auto GLTFImporter::warnings() const -> size_t
  {
    return state_->missing;
  }

  auto GLTFImporter::progress() const -> float
  {
    auto& s = *state_;
    if (!s.parsed)
    {
      return 0;
    }
    auto ratio = [](size_t done, size_t total)
    {
      return total ? float(done) / total : 1.f;
    };
    return .05f + .45f * ratio(s.decoded, s.images.size()) +
           .30f * ratio(s.processed, s.primitive_count) + .15f * ratio(s.uploaded, s.images.size());
  }

  auto GLTFImporter::status() const -> String
  {
    auto& s = *state_;
    if (s.failure)
    {
      return "Cancelling..."_str;
    }
    if (!s.parsed)
    {
      return "Reading scene and buffers..."_str;
    }
    if (s.finalizing)
    {
      return "Finalizing scene..."_str;
    }
    return String::Format(
      "Textures {}/{}   Mesh primitives {}/{}   Uploads {}/{}",
      s.decoded.load(),
      s.images.size(),
      s.processed.load(),
      s.primitive_count,
      s.uploaded,
      s.images.size());
  }

  void GLTFImporter::commit()
  {
    auto& s     = *state_;
    auto* asset = s.asset.get();
    const ImportContext context{asset, s.world, s.asset_registry};
    texture_map_.resize(asset->textures_count);
    for (auto& image : s.images)
    {
      if (!image.texture)
      {
        s.asset_registry->get_render_scene()->set_environment(image.uploaded);
      } else
      {
        auto& ids = texture_map_[image.texture - asset->textures];
        auto& id  = image.format == gpu::TextureFormat::SRGBA8 ? ids.srgb : ids.linear;
        const auto name = image.texture->name ? StringView(image.texture->name) : "Texture"_str;
        id        = s.asset_registry->adopt_texture(name, image.uploaded);
      }
      image.uploaded = {};
    }
    material_map_.resize(asset->materials_count);
    for (const auto& material : u64span(asset->materials, asset->materials_count))
    {
      create_material(material, context);
    }
    MaterialAssetId fallback = MaterialAssetId::Null();
    mesh_map_.resize(asset->meshes_count);
    for (size_t i = 0; i < s.meshes.size(); ++i)
    {
      auto& group      = s.meshes[i];
      const auto& mesh = asset->meshes[i];
      Vector<MaterialAssetId> sub_materials;
      sub_materials.reserve(group.size());
      for (size_t j = 0; j < group.size(); ++j)
      {
        auto* material = mesh.primitives[j].material;
        if (!material && fallback.is_null())
        {
          fallback = s.asset_registry->create_material(
            {.name = "Fallback"_str, .base_color_factor = vec4f32(1), .roughness_factor = 1});
        }
        sub_materials.push_back(material ? material_map_[material - asset->materials] : fallback);
      }
      mesh_map_[i] = s.asset_registry->create_mesh(
        mesh.name ? StringView(mesh.name) : "Unnamed"_str,
        {group.data(), cast<u32>(group.size())},
        {sub_materials.data(), cast<u32>(sub_materials.size())});
      group.clear();
    }
    for (const auto& node : u64span(asset->nodes, asset->nodes_count))
    {
      create_entity(node, context);
    }
  }
} // namespace renderlab
