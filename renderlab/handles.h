#pragma once

#include "core/rid.h"

using namespace soul;

namespace renderlab
{
  using TextureAssetId  = RID<struct TextureAssetTag>;
  using MaterialAssetId = RID<struct MaterialAssetTag>;
  using MeshAssetId     = RID<struct MeshAssetTag>;

  using RenderMeshId     = RID<struct RenderMeshTag>;
  using RenderMaterialId = RID<struct RenderMaterialTag>;
  using RenderInstanceId = RID<struct RenderInstanceTag>;
  using RenderLightId    = RID<struct RenderLightTag>;

  using EntityId = RID<struct EntityTag>;
}
