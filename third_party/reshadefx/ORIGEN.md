# ReShade FX (the compiler to SPIR-V and to HLSL)

From ReShade (https://github.com/crosire/reshade, Patrick Mours, BSD-3: see LICENSE.md), at revision
7bf9de8b33bcc76c3177007e65d73c72dd0f34c0 with vkDaedalus's 18 fixes (subprojects/packagefiles/reshade, 0001 to 0018)
already in, as they come in its tree. Only the files of the preprocessor, the parser and the SPIR-V generator; without
changes. OdysseyVK uses them for the viewer's ReShade effects (src/efectos*.cpp).

`effect_codegen_hlsl.cpp` (the HLSL generator) comes from the same tree, unchanged, for the Windows DirectX hook's
in-game effects (src/windows/dx/fx_runtime_d3d11.cpp, docs/PORT-WINDOWS.md): only the Windows build compiles it, and
tools/test_effects_core.sh on Linux. SHA-256 c87b457a0c6fb69a77464dfe1462a617aca84d99f28189cb37a8087249e7da39.
