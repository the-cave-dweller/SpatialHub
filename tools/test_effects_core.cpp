/* test_effects_core.cpp — the effects' platform-neutral part (src/effects_core.h, effects_uniforms.h, effects_compile.h)
   shared by the viewer's Vulkan chain and the Windows hook's in-game runtime: settings read and written, the route plan,
   folders and textures, the macros (the viewer's must stay exactly what they were), and a test effect compiled to SPIR-V
   and to HLSL with its uniform buffer filled. tools/test_effects_core.sh builds it with reshadefx. */
#include "../src/effects_compile.h"
#include "../src/effects_uniforms.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

static int g_failed = 0, g_checks = 0;
#define CHECK(x)                                                                    \
  do {                                                                              \
    g_checks++;                                                                     \
    if (!(x)) g_failed++, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

using namespace efectos;
namespace fs = std::filesystem;

namespace {

const char *kSettings =
    "# OdysseyVK: the ReShade effects of game 1091500 (written by the panel; like vkBasalt's)\n"
    "puestos = si\n"
    "shaderbeam = no\n"
    "shaderbeam.hz = 75,5\n"
    "effects = CRT:LUT-RA : Clarity\n"
    "disabledEffects = LUT-RA\n"
    "effectRoute[CRT] = game\n"
    "effectRoute[Clarity] = viewer\n"
    "effectRoute[Bad] = sideways\n"
    "CRT.Gamma = 2.493\n"
    "CRT.Angle[1] = 0.029\n"
    "CRT@PI = 3.1415927\n"
    "  # a comment\n"
    "garbage line\n";

void settings() {
  CHECK(core::trimmed(" \t a b \r\n") == "a b");
  CHECK(core::trimmed("") == "" && core::trimmed("   ") == "");
  CHECK(core::number("1,5", 9.0f) == 1.5f && core::number("x", 9.0f) == 9.0f);
  std::istringstream in(kSettings);
  Ajustes a;
  core::parse(in, a);
  CHECK(a.puestos);
  CHECK(a.haz.enabledChoice && !a.haz.puesto && a.haz.hz == 75.5f);
  CHECK(a.lista.size() == 3);
  if (a.lista.size() == 3) {
    CHECK(a.lista[0].nombre == "CRT" && a.lista[0].activo && a.lista[0].route == EffectRoute::Game);
    CHECK(a.lista[1].nombre == "LUT-RA" && !a.lista[1].activo && a.lista[1].route == EffectRoute::Inherit);
    CHECK(a.lista[2].nombre == "Clarity" && a.lista[2].route == EffectRoute::Viewer);
    CHECK(a.lista[0].valor("Gamma") && *a.lista[0].valor("Gamma") == "2.493");
    CHECK(a.lista[0].valor("Angle[1]") && !a.lista[0].valor("Angle[0]"));
    CHECK(a.lista[0].defs.size() == 1 && a.lista[0].defs[0].first == "PI");
  }
  CHECK(a.algoQueAplicar());
  CHECK(a.buscar("Clarity") && !a.buscar("Bad"));
  /* written and read again: the same */
  const std::string t = core::text("of game 1091500", a);
  CHECK(t.rfind("# OdysseyVK: the ReShade effects of game 1091500 (written by the panel", 0) == 0);
  std::istringstream back(t);
  Ajustes b;
  core::parse(back, b);
  CHECK(b.puestos == a.puestos && b.lista.size() == a.lista.size() && b.haz == a.haz);
  for (size_t i = 0; i < a.lista.size() && i < b.lista.size(); i++)
    CHECK(b.lista[i].nombre == a.lista[i].nombre && b.lista[i].activo == a.lista[i].activo && b.lista[i].route == a.lista[i].route &&
          b.lista[i].valores == a.lista[i].valores && b.lista[i].defs == a.lista[i].defs);
  CHECK(core::text("x", b) == core::text("x", a));
  a.puestos = false;
  CHECK(!a.algoQueAplicar());
}

void routes() {
  std::vector<Efecto> chain(3);
  chain[0].nombre = "A", chain[1].nombre = "B", chain[2].nombre = "C";
  const std::map<std::string, std::string> files{{"A", "/s/A.fx"}, {"B", "/s/B.fx"}, {"C", "/s/C.fx"}};
  /* inherited Game: all to the game; the hook's own runtime has the depth, so nothing is held back for it */
  EffectPartition p = core::plan(chain, EffectRoute::Game, files, {});
  CHECK(p.valid() && p.game.size() == 3 && p.viewer.empty());
  /* the Linux layer has no depth: a depth effect stops the inherited prefix */
  p = core::plan(chain, EffectRoute::Game, files, {"B"});
  CHECK(p.valid() && p.game == std::vector<std::string>{"A"} && p.viewer == (std::vector<std::string>{"B", "C"}));
  /* an explicit Game after a viewer effect breaks the order */
  chain[0].route = EffectRoute::Viewer, chain[1].route = EffectRoute::Game;
  p = core::plan(chain, EffectRoute::Inherit, files, {});
  CHECK(!p.valid() && p.issue == EffectRouteIssue::ChainOrder && p.effect == "B");
  /* missing file */
  chain[0].route = EffectRoute::Game, chain[1].route = EffectRoute::Inherit;
  p = core::plan(chain, EffectRoute::Viewer, {{"B", "/s/B.fx"}}, {});
  CHECK(!p.valid() && p.issue == EffectRouteIssue::GameUnavailable && p.effect == "A");
}

void macros() {
  /* the viewer's macros, exactly as efectos.cpp's macrosBase defined them before they moved (3.5) */
  const std::vector<std::pair<std::string, std::string>> before = {
      {"__RESHADE__", "60800"}, {"__RESHADE_PERFORMANCE_MODE__", "0"}, {"__RESHADE_PERMUTATION__", "0"}, {"__RENDERER__", "0x20000"},
      {"__VENDOR__", "0x10de"}, {"__DEVICE__", "0"}, {"__APPLICATION__", "0"}, {"BUFFER_WIDTH", "1920"}, {"BUFFER_HEIGHT", "1080"},
      {"BUFFER_RCP_WIDTH", "(1.0 / BUFFER_WIDTH)"}, {"BUFFER_RCP_HEIGHT", "(1.0 / BUFFER_HEIGHT)"}, {"BUFFER_COLOR_FORMAT", "28"},
      {"BUFFER_COLOR_DEPTH", "8"}, {"BUFFER_COLOR_BIT_DEPTH", "8"}, {"BUFFER_COLOR_SPACE", "1"},
      {"RESHADE_DEPTH_INPUT_IS_REVERSED", "1"}, {"RESHADE_DEPTH_INPUT_IS_UPSIDE_DOWN", "0"}, {"RESHADE_DEPTH_INPUT_IS_MIRRORED", "0"},
      {"RESHADE_DEPTH_INPUT_IS_LOGARITHMIC", "0"}, {"RESHADE_DEPTH_LINEARIZATION_FAR_PLANE", "1000.0"}, {"RESHADE_DEPTH_MULTIPLIER", "1"}};
  core::MacroInput viewer;
  viewer.width = 1920, viewer.height = 1080;
  CHECK(core::baseMacros(viewer) == before);
  CHECK(std::strstr(core::kMacroText, "#define tex2Dgather3 tex2DgatherA\n") && std::strstr(core::kMacroText, "#define ddy_coarse(x) ddy(x)\n"));
  /* the hook's: D3D11, the game's own depth, normal Z */
  core::MacroInput game;
  game.renderer = core::kRendererD3D11, game.width = 2560, game.height = 1440, game.depthReversed = false;
  const auto m = core::baseMacros(game);
  CHECK(m[3].second == "0xb000" && m[7].second == "2560" && m[15].second == "0");
  CHECK(m[11].second == "28" && m[13].second == "8");
  /* a 10-bit back buffer (UE4's default), as ReShade names it */
  game.colorFormat = 24, game.colorBits = 10;
  const auto ten = core::baseMacros(game);
  CHECK(ten[11] == std::make_pair(std::string("BUFFER_COLOR_FORMAT"), std::string("24")) && ten[12].second == "10" && ten[13].second == "10");
}

void folders(const fs::path &root) {
  fs::create_directories(root / "Shaders" / "pack");
  fs::create_directories(root / "Textures" / "luts");
  std::ofstream(root / "Shaders" / "A.fx") << "//";
  std::ofstream(root / "Shaders" / "pack" / "A.fx") << "//";   /* the nearer one wins */
  std::ofstream(root / "Shaders" / "pack" / "B.fx") << "//";
  std::ofstream(root / "Shaders" / "pack" / "note.txt") << "//";
  std::ofstream(root / "Textures" / "luts" / "lut.png") << "x";
  std::ofstream(root / "Shaders" / "pack" / "near.png") << "x";
  const auto shaders = core::folderTree((root / "Shaders").string());
  CHECK(shaders.size() == 2 && shaders[0] == (root / "Shaders").string());
  const auto fx = core::fxFiles(shaders);
  CHECK(fx.size() == 2 && fx.at("A") == (root / "Shaders" / "A.fx").string() && fx.count("B"));
  const auto textures = core::folderTree((root / "Textures").string());
  auto exists = [](const std::string &p) { std::error_code ec; return fs::is_regular_file(p, ec); };
  int walked = 0;
  auto lazy = [&] { walked++; return shaders; };
  CHECK(core::findTexture("lut.png", textures, lazy, exists) == (root / "Textures" / "luts").string() + "/lut.png");
  CHECK(walked == 0);   /* found among the textures: the shaders were not walked */
  CHECK(core::findTexture("near.png", textures, lazy, exists) == (root / "Shaders" / "pack").string() + "/near.png");
  CHECK(core::findTexture("none.png", textures, lazy, exists).empty());
  CHECK(core::findTexture((root / "Textures" / "luts" / "lut.png").string(), {}, lazy, exists) == (root / "Textures" / "luts" / "lut.png").string());
  CHECK(core::folderTree((root / "nothing").string()).empty());
}

const char *kEffect = R"(
uniform float Strength < ui_type = "slider"; ui_min = 0.0; ui_max = 2.0; > = 0.5;
uniform float2 Offset = float2(0.1, 0.2);
uniform bool Invert = false;
uniform int Steps = 3;
uniform float Timer < source = "timer"; >;
uniform int Frame < source = "framecount"; >;
uniform bool DepthReady < source = "bufready_depth"; >;
texture BackBufferTex : COLOR;
texture DepthTex : DEPTH;
sampler BackBuffer { Texture = BackBufferTex; };
sampler DepthBuffer { Texture = DepthTex; };
texture HalfTex { Width = BUFFER_WIDTH / 2; Height = BUFFER_HEIGHT / 2; Format = RGBA16F; };
sampler Half { Texture = HalfTex; AddressU = BORDER; };
void VS(in uint id : SV_VertexID, out float4 pos : SV_Position, out float2 uv : TEXCOORD)
{
  uv = float2((id == 2) ? 2.0 : 0.0, (id == 1) ? 2.0 : 0.0);
  pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}
float4 PSHalf(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target { return tex2D(BackBuffer, uv + Offset) * Strength; }
float4 PSMain(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
  float4 c = tex2D(Half, uv) + tex2D(DepthBuffer, uv).r * (DepthReady ? 1.0 : 0.0);
  if (Invert) c = 1.0 - c;
  return c + Timer * 0.0 + Frame * 0.0 + Steps * 0.0;
}
technique Test { pass P0 { VertexShader = VS; PixelShader = PSHalf; RenderTarget = HalfTex; } pass P1 { VertexShader = VS; PixelShader = PSMain; } }
)";

const reshadefx::uniform *uniformNamed(const reshadefx::effect_module &m, const char *n) {
  for (const auto &u : m.uniforms)
    if (u.name == n) return &u;
  return nullptr;
}

void compiled(const fs::path &root) {
  const fs::path fx = root / "Shaders" / "Test.fx";
  std::ofstream(fx) << kEffect;
  core::MacroInput in;
  in.renderer = core::kRendererD3D11, in.width = 1920, in.height = 1080, in.depthReversed = false;
  auto hlsl = core::hlslGenerator();
  const core::Compiled h = core::compile(fx.string(), in, {}, core::folderTree((root / "Shaders").string()), *hlsl);
  if (!h.ok) std::printf("  hlsl: %s\n", h.error.c_str());
  CHECK(h.ok);
  CHECK(h.module.techniques.size() == 1 && h.module.techniques[0].passes.size() == 2);
  /* each pass names its entry points by their unique names, and each has its own code */
  for (const auto &ps : h.module.techniques[0].passes) CHECK(h.code.count(ps.vs_entry_point) && h.code.count(ps.ps_entry_point));
  const std::string psMain = h.module.techniques[0].passes[1].ps_entry_point;
  if (h.code.count(psMain)) {
    CHECK(h.code.at(psMain).find("cbuffer _Globals") != std::string::npos);
    CHECK(h.code.at(psMain).find("Texture2D") != std::string::npos);
    CHECK(h.code.at(psMain).find(psMain) != std::string::npos);
  }
  /* the textures: COLOR and DEPTH have no image of their own; HalfTex is half the back buffer, a render target */
  int color = 0, depth = 0, own = 0;
  for (const auto &t : h.module.textures) {
    color += t.semantic == "COLOR", depth += t.semantic == "DEPTH";
    if (t.semantic.empty()) {
      own++;
      CHECK(t.width == 960 && t.height == 540 && t.render_target);
    }
  }
  CHECK(color == 1 && depth == 1 && own == 1);
  /* each pass binds its textures at t-registers and its samplers at s-registers (shader model 5) */
  const auto &p1 = h.module.techniques[0].passes[1];
  CHECK(!p1.texture_bindings.empty() && !p1.sampler_bindings.empty());
  CHECK(p1.render_target_names[0].empty());   /* to the back buffer */
  CHECK(h.module.techniques[0].passes[0].render_target_names[0] == "HalfTex" ||
        h.module.techniques[0].passes[0].render_target_names[0].find("HalfTex") != std::string::npos);
  /* the uniform buffer: HLSL's packing; the settings' values over the .fx's own */
  const reshadefx::uniform *strength = uniformNamed(h.module, "Strength"), *offset = uniformNamed(h.module, "Offset"),
                           *steps = uniformNamed(h.module, "Steps"), *frame = uniformNamed(h.module, "Frame"),
                           *ready = uniformNamed(h.module, "DepthReady"), *timer = uniformNamed(h.module, "Timer");
  CHECK(strength && offset && steps && frame && ready && timer);
  if (strength && offset && steps && frame && ready && timer) {
    std::vector<uint8_t> data(uniforms::bufferSize(h.module), 0);
    CHECK(data.size() % 16 == 0 && data.size() >= h.module.total_uniform_size);
    Efecto e;
    e.nombre = "Test";
    e.fijar("Strength", "1.25");
    e.fijar("Offset[1]", "0.75");
    uniforms::fillValues(data, h.module, e);
    float f = 0.0f;
    std::memcpy(&f, data.data() + strength->offset, 4);
    CHECK(f == 1.25f);
    std::memcpy(&f, data.data() + offset->offset, 4);
    CHECK(std::fabs(f - 0.1f) < 1e-6f);   /* the .fx's initializer */
    std::memcpy(&f, data.data() + offset->offset + 4, 4);
    CHECK(f == 0.75f);
    int32_t n = 0;
    std::memcpy(&n, data.data() + steps->offset, 4);
    CHECK(n == 3);
    uniforms::Frame fr;
    fr.sinceStart = 2.0, fr.count = 41, fr.depthReady = true;
    std::mt19937 rng(1);
    uniforms::fillSources(data, h.module, fr, rng);
    std::memcpy(&f, data.data() + timer->offset, 4);
    CHECK(f == 2000.0f);
    std::memcpy(&n, data.data() + frame->offset, 4);
    CHECK(n == 41);
    uint32_t b = 0;
    std::memcpy(&b, data.data() + ready->offset, 4);
    CHECK(b == 1u);
    CHECK(uniforms::hasSources(h.module));
  }
  /* the same effect for the viewer: SPIR-V, and the same uniforms */
  auto spirv = core::spirvGenerator();
  core::MacroInput v;
  v.width = 1920, v.height = 1080;
  const core::Compiled s = core::compile(fx.string(), v, {}, {}, *spirv);
  CHECK(s.ok);
  CHECK(s.module.uniforms.size() == h.module.uniforms.size());
  if (s.ok && !s.module.techniques.empty() && s.module.techniques[0].passes.size() == 2) {
    const std::string spvMain = s.module.techniques[0].passes[1].ps_entry_point;
    CHECK(s.code.count(spvMain) && s.code.at(spvMain).size() % 4 == 0 && s.code.at(spvMain).size() > 100);
  }
  /* an error comes back as an error */
  std::ofstream(root / "Shaders" / "Broken.fx") << "float4 PS( : SV_Target { }";
  auto again = core::hlslGenerator();
  const core::Compiled bad = core::compile((root / "Shaders" / "Broken.fx").string(), in, {}, {}, *again);
  CHECK(!bad.ok && !bad.error.empty());
  auto third = core::hlslGenerator();
  CHECK(!core::compile((root / "Shaders" / "Missing.fx").string(), in, {}, {}, *third).ok);
}

}  // namespace

int main() {
  settings();
  routes();
  macros();
  const fs::path root = fs::temp_directory_path() / ("effects-core-" + std::to_string((long long)std::hash<std::string>{}(__TIME__)));
  std::error_code ec;
  fs::remove_all(root, ec);
  folders(root);
  compiled(root);
  fs::remove_all(root, ec);
  std::printf("test_effects_core: %d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
