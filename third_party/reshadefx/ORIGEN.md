# ReShade FX (only the compiler to SPIR-V)

From ReShade (https://github.com/crosire/reshade, Patrick Mours, BSD-3: see LICENSE.md), at revision
7bf9de8b33bcc76c3177007e65d73c72dd0f34c0 with vkDaedalus's 18 fixes (subprojects/packagefiles/reshade, 0001 to 0018)
already in, as they come in its tree. Only the files of the preprocessor, the parser and the SPIR-V generator; without
changes. OdysseyVK uses them for the viewer's ReShade effects (src/efectos*.cpp).
