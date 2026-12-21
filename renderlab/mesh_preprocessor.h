#pragma once

#include "type.h"
#include "type.shared.hlsl"

using namespace soul;

namespace renderlab
{
  struct MeshPreprocessor
  {

    struct Result
    {
      Vector<StaticVertexData> vertexes;
      IndexData indexes = IndexData::From(Vector<u32>());
    };

    [[nodiscard]]
    static auto GenerateVertexes(const MeshDesc& desc) -> Result;
  };

  struct PreparedMesh
  {
    MeshPreprocessor::Result geometry;
    MaterialID material_id;
    math::AABB aabb;
  };
} // namespace renderlab
