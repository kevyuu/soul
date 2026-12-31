#include "gpu/impl/vulkan/shader_compiler.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <slang.h>
#include <slang-com-ptr.h>

namespace soul::gpu::impl
{
  namespace
  {
    using Slang::ComPtr;
    using CompileResult = Result<Vector<CompiledShader>, Error>;

    constexpr auto STAGES = FlagMap<ShaderStage, SlangStage>::FromKeyValues({
      {ShaderStage::VERTEX, SLANG_STAGE_VERTEX},
      {ShaderStage::FRAGMENT, SLANG_STAGE_FRAGMENT},
      {ShaderStage::COMPUTE, SLANG_STAGE_COMPUTE},
      {ShaderStage::GEOMETRY, SLANG_STAGE_GEOMETRY},
      {ShaderStage::RAYGEN, SLANG_STAGE_RAY_GENERATION},
      {ShaderStage::CLOSEST_HIT, SLANG_STAGE_CLOSEST_HIT},
      {ShaderStage::MISS, SLANG_STAGE_MISS},
    });

    using Option                                   = slang::CompilerOptionName;
    constexpr slang::CompilerOptionEntry OPTIONS[] = {
      {Option::ForceCLayout, {.intValue0 = 1}},
      {Option::VulkanUseEntryPointName, {.intValue0 = 1}},
      {Option::Optimization, {.intValue0 = SLANG_OPTIMIZATION_LEVEL_MAXIMAL}},
      {Option::EmitSpirvMethod, {.intValue0 = SLANG_EMIT_SPIRV_DIRECTLY}},
      // Bindless arrays intentionally alias a binding for different resource types.
      {Option::DisableWarning,
       {.kind = slang::CompilerOptionValueKind::String, .stringValue0 = "39001"}},
    };

    auto check_slang(SlangResult result, const ComPtr<slang::IBlob>& diagnostics) -> bool
    {
      if (diagnostics)
      {
        std::fwrite(diagnostics->getBufferPointer(), 1, diagnostics->getBufferSize(), stderr);
      }
      return SLANG_SUCCEEDED(result);
    }
  } // namespace

  auto create_shader_session(
    slang::IGlobalSession& global, slang::SessionDesc config, slang::ISession** session) -> bool
  {
    slang::TargetDesc target;
    target.format                                   = SLANG_SPIRV;
    target.profile                                  = global.findProfile("spirv_1_6");
    const slang::CompilerOptionEntry capabilities[] = {
      {Option::Capability, {.intValue0 = global.findCapability("spvRayQueryKHR")}},
    };
    target.compilerOptionEntries    = capabilities;
    target.compilerOptionEntryCount = std::size(capabilities);
    config.targets                  = &target;
    config.targetCount              = 1;
    config.defaultMatrixLayoutMode  = SLANG_MATRIX_LAYOUT_ROW_MAJOR;
    config.compilerOptionEntries    = OPTIONS;
    config.compilerOptionEntryCount = std::size(OPTIONS);
    return SLANG_SUCCEEDED(global.createSession(config, session));
  }

  auto compile_program(const ProgramDesc& desc) -> CompileResult
  {
    // Reuse the standard library per thread. Each program gets a fresh module cache
    // so reloading an edited file or changing shader defines cannot reuse stale code.
    thread_local ComPtr<slang::IGlobalSession> global;
    if (!global && SLANG_FAILED(slang::createGlobalSession(global.writeRef())))
    {
      return CompileResult::Err(Error(ErrorKind::OTHER, "Failed to initialize Slang"_str));
    }

    std::vector<std::string> paths;
    std::vector<const char*> search_paths;
    paths.reserve(desc.search_paths.size());
    for (const auto& path : desc.search_paths)
    {
      paths.push_back(path.generic_string());
      search_paths.push_back(paths.back().c_str());
    }
    std::vector<slang::PreprocessorMacroDesc> defines;
    for (const auto& define : desc.shader_defines)
    {
      defines.push_back({define.key.c_str(), define.value.c_str()});
    }

    slang::SessionDesc config;
    config.searchPaths            = search_paths.data();
    config.searchPathCount        = static_cast<SlangInt>(search_paths.size());
    config.preprocessorMacros     = defines.data();
    config.preprocessorMacroCount = static_cast<SlangInt>(defines.size());
    ComPtr<slang::ISession> session;
    if (!create_shader_session(*global.get(), config, session.writeRef()))
    {
      return CompileResult::Err(Error(ErrorKind::OTHER, "Failed to create Slang session"_str));
    }

    std::string source;
    for (const auto& input : desc.sources)
    {
      if (input.has_value<ShaderFile>())
      {
        const auto& path = input.ref<ShaderFile>().path;
        source += "\n#include \"" + path.generic_string() + "\"\n";
      } else
      {
        const auto& text = input.ref<ShaderString>().source;
        source.append(text.data(), text.size());
        source += '\n';
      }
    }

    ComPtr<slang::IBlob> diagnostics;
    auto* module = session->loadModuleFromSourceString(
      "soul_program", "soul_program.slang", source.c_str(), diagnostics.writeRef());
    if (!check_slang(module ? SLANG_OK : SLANG_FAIL, diagnostics))
    {
      return CompileResult::Err(Error(ErrorKind::OTHER, "Failed to load Slang module"_str));
    }

    Vector<CompiledShader> shaders;
    for (const auto& entry : desc.entry_points)
    {
      if (entry.name.size() == 0)
      {
        continue;
      }
      auto name = String::From(entry.name);
      ComPtr<slang::IEntryPoint> point;
      if (!check_slang(
            module->findAndCheckEntryPoint(
              name.c_str(), STAGES[entry.stage], point.writeRef(), diagnostics.writeRef()),
            diagnostics))
      {
        return CompileResult::Err(Error(ErrorKind::OTHER, "Invalid Slang entry point"_str));
      }

      slang::IComponentType* components[] = {module, point.get()};
      ComPtr<slang::IComponentType> program;
      ComPtr<slang::IComponentType> linked;
      ComPtr<slang::IBlob> code;
      if (
        !check_slang(
          session->createCompositeComponentType(
            components, std::size(components), program.writeRef(), diagnostics.writeRef()),
          diagnostics) ||
        !check_slang(program->link(linked.writeRef(), diagnostics.writeRef()), diagnostics) ||
        !check_slang(
          linked->getEntryPointCode(0, 0, code.writeRef(), diagnostics.writeRef()), diagnostics))
      {
        return CompileResult::Err(Error(ErrorKind::OTHER, "Slang SPIR-V compilation failed"_str));
      }
      if (!code || code->getBufferSize() == 0 || code->getBufferSize() % sizeof(u32) != 0)
      {
        return CompileResult::Err(Error(ErrorKind::OTHER, "Invalid Slang SPIR-V output"_str));
      }
      auto words = Vector<u32>::WithSize(code->getBufferSize() / sizeof(u32));
      std::memcpy(words.data(), code->getBufferPointer(), code->getBufferSize());
      shaders.push_back(CompiledShader{entry.stage, std::move(name), std::move(words)});
    }
    return CompileResult::Ok(std::move(shaders));
  }
} // namespace soul::gpu::impl
