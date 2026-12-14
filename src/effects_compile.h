#pragma once
/* effects_compile.h — an .fx through reshadefx's preprocessor and parser into a module, with the code generator the caller
   gives: SPIR-V for a Vulkan runtime, HLSL for the Windows hook's runtimes (shader model 5.0 for D3D11,
   src/windows/dx/fx_runtime_d3d11.cpp; 3.0 for D3D9, fx_runtime_d3d9.cpp). The macros are effects_core.h's, the same the viewer compiles with (efectos.cpp,
   compilarCon, does these steps itself because its error texts reach the panel as they are).

   Header-only; links against reshadefx. tools/test_effects_core.cpp compiles a test effect with both generators. */
#include "effects_core.h"

#include "effect_codegen.hpp"
#include "effect_module.hpp"
#include "effect_parser.hpp"
#include "effect_preprocessor.hpp"

#include <exception>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace efectos {
namespace core {

struct Compiled {
  bool ok = false;
  std::string error, warnings;
  reshadefx::effect_module module;
  std::map<std::string, std::string> code;   /* entry point → its code: HLSL text, or SPIR-V words as bytes */
};

/* `includeFolders`: where #include looks (the effects folder's Shaders/ tree, folderTree); the .fx's own folder is added */
inline Compiled compile(const std::string &path, const MacroInput &macros, const std::vector<std::pair<std::string, std::string>> &defs,
                        const std::vector<std::string> &includeFolders, reshadefx::codegen &cg) {
  Compiled c;
  try {
    reshadefx::preprocessor pp;
    for (const auto &[name, value] : baseMacros(macros)) pp.add_macro_definition(name, value);
    pp.append_string(kMacroText);
    for (const auto &[name, value] : defs) pp.add_macro_definition(name, value);
    for (const std::string &d : includeFolders) pp.add_include_path(d);
    pp.add_include_path(std::filesystem::path(path).parent_path());
    if (!pp.append_file(path)) {
      c.error = "could not read " + path + ": " + pp.errors();
      return c;
    }
    if (const std::string e = pp.errors(); e.find("error") != std::string::npos && e.find("preprocessor error:") != std::string::npos) {
      c.error = e;
      return c;
    }
    reshadefx::parser parser;
    if (!parser.parse(pp.output(), &cg)) {
      c.error = parser.errors();
      return c;
    }
    c.warnings = parser.errors();
    c.module = cg.module();
    for (const auto &ep : c.module.entry_points) {
      std::string code, assembly, errors;
      if (!cg.assemble_code_for_entry_point(ep.first, code, assembly, errors)) {
        c.error = "could not assemble " + ep.first + ": " + errors;
        return c;
      }
      c.code[ep.first] = std::move(code);
    }
    c.ok = true;
  } catch (const std::exception &e) {
    c.error = e.what();
  }
  return c;
}

/* the generators as each runtime wants them */
inline std::unique_ptr<reshadefx::codegen> hlslGenerator(unsigned shaderModel = 50) {
  /* shader model 5.0 (D3D11 feature level 11.0), or 3.0 for D3D9 (each uniform in float constant registers from c0), no debug
     information, uniforms in the constant buffer */
  return std::unique_ptr<reshadefx::codegen>(reshadefx::create_codegen_hlsl(shaderModel, false, false));
}
inline std::unique_ptr<reshadefx::codegen> spirvGenerator() {
  /* as efectos.cpp: Vulkan SPIR-V, debug information, uniforms in their buffer, no 16 bits, the vertex's Y flipped */
  return std::unique_ptr<reshadefx::codegen>(reshadefx::create_codegen_spirv(true, true, false, false, true, false));
}

}  // namespace core
}  // namespace efectos
