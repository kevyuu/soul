#pragma once

#include "core/result.h"
#include "gpu/type.h"

namespace soul::gpu::impl
{
  struct CompiledShader
  {
    ShaderStage stage;
    String entry_point;
    Vector<u32> code;
  };

  auto compile_program(const ProgramDesc& desc) -> Result<Vector<CompiledShader>, Error>;
} // namespace soul::gpu::impl
