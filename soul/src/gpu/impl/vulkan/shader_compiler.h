#pragma once

#include "core/result.h"
#include "gpu/type.h"

namespace slang
{
  struct IGlobalSession;
  struct ISession;
  struct SessionDesc;
} // namespace slang

namespace soul::gpu::impl
{
  struct CompiledShader
  {
    ShaderStage stage;
    String entry_point;
    Vector<u32> code;
  };

  auto create_shader_session(
    slang::IGlobalSession& global, slang::SessionDesc config, slang::ISession** session) -> bool;

  auto compile_program(const ProgramDesc& desc) -> Result<Vector<CompiledShader>, Error>;
} // namespace soul::gpu::impl
