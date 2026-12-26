# Third-party notice: Effekseer

## Provenance

| Field | Value |
| --- | --- |
| Project | Effekseer |
| Upstream | https://github.com/effekseer/Effekseer |
| Release | **1.80.7** |
| Git tag | `1807` |
| Commit | `b87d1a2e3ff3731ba25cad34f8d8abeae382b21f` |
| Retrieved | shallow clone of the tag into `Dev/Cpp` of the upstream repository |
| License | MIT (see `licenses/LICENSE-Effekseer-MIT.txt`) |

## What is vendored

```
src/Effekseer/                 <- upstream Dev/Cpp/Effekseer (umbrella headers + Effekseer/ sources)
src/EffekseerRendererCommon/   <- upstream Dev/Cpp/EffekseerRendererCommon
src/3rdParty/stb_effekseer/    <- upstream Dev/Cpp/3rdParty/stb_effekseer/stb_image_effekseer.h
licenses/                      <- upstream LICENSE files
```

The relative layout of the upstream `Dev/Cpp` tree is preserved (including the
`EffekseerRendererCommon/EffekseerRendererCommon` nesting and the `../3rdParty` include that
`EffekseerRenderer.PngTextureLoader.cpp` performs).

## Local changes

| File | Change | Why |
| --- | --- | --- |
| `src/Effekseer/Effekseer/Effekseer.Manager.cpp` | `[this, &chunks, chunkOffset, chunkStep]` -> `[&chunks, chunkOffset, chunkStep]` in `ManagerImplemented::DoUpdate` | The capture is unused (the lambda only reads `chunks` and the two integers). MSVC 19.51 reports `C5233` for it and O3DE compiles with `/we5233` (warning-as-error) *after* the target's own options, so `/W0 /wd5233` cannot suppress it. Removing the capture is the fix upstream would take; re-check on the next Effekseer upgrade. |

No other upstream file is modified.

## What is NOT vendored, and why

| Excluded | Reason |
| --- | --- |
| `Dev/Cpp/EffekseerRendererDX12`, `...Vulkan`, `...LLGI` | This gem supplies its own Atom RHI backend; the official DX12/Vulkan modules are LLGI wrappers and would introduce a competing graphics abstraction |
| `Dev/Cpp/3rdParty/LLGI`, `glslang`, `flatbuffers`, `imgui`, `glfw`, `Boxer`, `spdlog`, `zlib`, `libpng`, `libgd`, `OpenSoundMixer` | Only needed by the excluded backends, the editor/tool, or the network subsystem |
| `Dev/Editor`, `Dev/Cpp/Viewer`, `Dev/Cpp/TakeScreenshots`, `Tool` | The official designer is not bundled; see `Docs/EditorWorkflow.md` |
| `Effekseer/Network/*` sources | **Compiled** with `__EFFEKSEER_NETWORK_ENABLED__` for the designer live link. They need the flatbuffers headers that Effekseer vendors at `Dev/Cpp/3rdParty/flatbuffers`; that exact copy is vendored at `Gems/Effekseer/3rdParty/flatbuffers` (see its README). Sockets come from the OS (`ws2_32` on Windows) |
| Upstream CMake files | Replaced by `Gems/Effekseer/3rdParty/CMakeLists.txt`, which builds only the two libraries the gem needs and disables warnings-as-errors for them |

## Build settings

`EffekseerStatic` and `EffekseerRendererCommonStatic` are plain static libraries built from explicit
source lists, with Effekseer's include folders marked `SYSTEM` and `/W0 /WX-` (MSVC) or `-w` so
upstream warnings do not fail the engine build. `stb_image_effekseer` is compiled through
`EffekseerRenderer.PngTextureLoader.cpp` as upstream intends (the `STB_IMAGE_EFFEKSEER_IMPLEMENTATION`
define lives in that file).

## Upgrading

1. Pick a released tag (do not track `master`); record tag/commit here.
2. Re-copy `Dev/Cpp/Effekseer`, `Dev/Cpp/EffekseerRendererCommon` and
   `Dev/Cpp/3rdParty/stb_effekseer/stb_image_effekseer.h` into `src/`, preserving layout.
3. Diff the backend contract consumed by `Code/Source/Rendering`:
   `EffekseerRendererCommon/EffekseerRenderer.Renderer.h`, `.StandardRenderer.h`,
   `.RenderStateBase.h`, `.CommonUtils.h`, and the node renderer base headers. Any change to the
   hooks listed in `Docs/Architecture.md` section 3 must be reflected in `EffekseerAtomRenderer`.
4. Rebuild; the compiler errors will point at renamed hooks. Re-cook assets (bump
   `EffekseerEffectBuilderWorker::BuilderVersion`) if the compiled effect format changed.
5. Re-run the tests and the Asset Processor validation in `Docs/Testing.md`.
