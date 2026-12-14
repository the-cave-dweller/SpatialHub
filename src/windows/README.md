# src/windows

The Windows platform layer: the Windows side of the interfaces in `src/*.h`, with the same file names as `src/linux`
where the interface is the same. The plan, the seams and the milestones are in
[docs/PORT-WINDOWS.md](../../docs/PORT-WINDOWS.md).

| Path | What it is | State |
|---|---|---|
| `plataforma.cpp` | `plataforma.h`: processes, opening addresses, the executable's path | done (from the out-of-tree `windows-port`, v1.63) |
| `anticheat.cpp`, `anticheat_env.h` | `anticheat.h` on Windows: Steam's folder from the registry, the catalog file and `curl.exe`; the deciding is the shared core `capa/anticheat.h` (`hookAllowed`), which the launcher and the hook also ask | written; core tested by `prueba_anticheat` |
| `stubs/` | seams that link and answer "not available": notify, bandeja, mpris, scaler, ircam, idle | replaced one by one by real files next to `plataforma.cpp` |
| `capture.h`, `capture.cpp`, `capture_slots.h` | the Windows Graphics Capture frame source (`frame_source.h`'s Wgc): WGC or Desktop Duplication copied into textures shared with Vulkan; the WGC loop from Codex's native viewer | written; `capture_slots.h` tested on Linux; measured with `tools/windows/wgc_probe.cpp` |
| `dx/` | our own DirectX hook (M5): DXGI/D3D11/D3D12 hooks, the launcher's injection, the proxy `dxgi.dll`, the in-game ReShade FX runtime (D3D11) and the viewer's import of the hook's frames | written; passes `tools/windows/syntax_check.sh`, not yet compiled by MSVC |

Built by `cmake/platform-windows.cmake` (`-DSPATIALHUB_PLATFORM=windows`, the default on a Windows host) and by the
`Build on Windows` workflow. A real implementation goes beside `plataforma.cpp` with the interface's name (for example
`capture.cpp` for `capture.h`) and its stub is deleted in the same commit.

Codex's `codex/windows-*` branches also add files here (a standalone launcher, a D3D11 viewer and tests under `tests/`).
Their names do not overlap with these; how each piece is folded in is in the plan's table.
