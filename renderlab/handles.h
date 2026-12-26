#pragma once

#include "core/rid.h"

namespace renderlab
{
  using TextureAssetId  = soul::RID<struct TextureAssetTag>;
  using MaterialAssetId = soul::RID<struct MaterialAssetTag>;
  using MeshAssetId     = soul::RID<struct MeshAssetTag>;

  using RenderMeshId     = soul::RID<struct RenderMeshTag>;
  using RenderMaterialId = soul::RID<struct RenderMaterialTag>;
  using RenderInstanceId = soul::RID<struct RenderInstanceTag>;
  using RenderLightId    = soul::RID<struct RenderLightTag>;

  using EntityId = soul::RID<struct EntityTag>;
}
