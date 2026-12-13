// Render an identical SDR frame and depth map through two weave shaders, entirely offscreen.
// Build: c++ -std=c++17 -O2 tools/test_stereo_pace.cpp -o /tmp/test_stereo_pace -lplacebo -lpng
// From the repository root, under the bench lock and an isolated HOME:
// test_stereo_pace DEVICE REFERENCE.frag CANDIDATE.frag [SOURCE.png DEPTH.pgm]
#include <libplacebo/gpu.h>
#include <libplacebo/log.h>
#include <libplacebo/vulkan.h>
#include <png.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

using Bytes = std::vector<uint8_t>;
struct Image { int width = 0, height = 0; Bytes rgba; };
using Vec4 = std::array<float, 4>;
struct Uniforms {
    Vec4 corners[12]{}, res{}, tun[19]{}, desktop[11]{};
};
static_assert(sizeof(Uniforms) == 688); // tun[0] is tun1 in the shader.

static void require(bool ok, const std::string &message) {
    if (!ok) throw std::runtime_error(message);
}

static Image readImage(const char *path) {
    png_image png{};
    png.version = PNG_IMAGE_VERSION;
    require(png_image_begin_read_from_file(&png, path), path);
    png.format = PNG_FORMAT_RGBA;
    Image im{int(png.width), int(png.height), Bytes(PNG_IMAGE_SIZE(png))};
    require(png_image_finish_read(&png, nullptr, im.rgba.data(), 0, nullptr), png.message);
    png_image_free(&png);
    return im;
}

static Image readDepth(const char *path) {
    std::ifstream file(path, std::ios::binary);
    std::string magic;
    int w, h, maxValue;
    require(bool(file >> magic >> w >> h >> maxValue) && magic == "P5" && w > 0 && h > 0 &&
            (maxValue == 255 || maxValue == 65535), "expected a binary PGM depth map");
    file.get();
    Image im{w, h, Bytes(size_t(w) * h * 4)};
    for (size_t i = 0; i < im.rgba.size(); i += 4) {
        im.rgba[i] = file.get(); // The viewer uses the high byte of a 16-bit fixed map.
        if (maxValue == 65535) file.get();
    }
    require(bool(file), "truncated depth map");
    return im;
}

static void synthetic(Image &src, Image &depth) {
    src = {513, 157, Bytes(513 * 157 * 4)};
    depth = {171, 79, Bytes(171 * 79 * 4)};
    for (int y = 0; y < src.height; ++y) for (int x = 0; x < src.width; ++x) {
        uint8_t *c = &src.rgba[4 * (y * src.width + x)];
        c[0] = x * 17 + y; c[1] = x ^ (y * 3); c[2] = (x / 7 + y / 11) % 2 ? 235 : 31; c[3] = 255;
    }
    for (int y = 0; y < depth.height; ++y) for (int x = 0; x < depth.width; ++x) {
        int value = x < 20 ? 0 : x < 65 ? x + y / 4 : x < 100 ? 147 + x % 2 : 220;
        if ((x + y / 3) % 19 == 0) value = 255;
        if ((x - y / 5) % 31 == 0) value = 4;
        depth.rgba[4 * (y * depth.width + x)] = value;
    }
}

static void addGuide(const Image &src, Image &depth) {
    for (int y = 0; y < depth.height; ++y) for (int x = 0; x < depth.width; ++x) {
        int sx = int((x + 0.5) * src.width / depth.width), sy = int((y + 0.5) * src.height / depth.height);
        std::copy_n(&src.rgba[4 * (sy * src.width + sx)], 3, &depth.rgba[4 * (y * depth.width + x) + 1]);
    }
}

static std::string shader(const char *path) {
    std::ifstream file(path);
    require(bool(file), path);
    return {std::istreambuf_iterator<char>(file), {}};
}

enum class PassKind { General, Refine, FullSource, Hdr10 };

static bool fullSourceDraw(const Uniforms &u) {
    return u.tun[1][2] == 1 && u.tun[3][0] == 1 && u.tun[3][3] == 0 &&
           u.tun[9][0] == 0 && u.tun[9][1] == 1 && u.tun[9][2] == 1 &&
           u.tun[2][0] == 0 && u.tun[8][3] == 0 && u.tun[13][2] <= u.tun[13][0] && u.tun[10][1] == 0;
}

struct Fixture {
    pl_log log;
    pl_vulkan vk;
    pl_gpu gpu;
    pl_fmt rgba, hdr;
    pl_tex source, comparison, depth, fine[2], woven[2], pq[2];
    std::array<pl_tex, 11> placeholders{};
    pl_buf ubo;
    pl_pass weave[2], refinement, fullSource, output;
    unsigned fullSourceDraws = 0;
    size_t bytes;

    pl_tex texture(pl_fmt fmt, int w, int h, const uint8_t *data = nullptr) {
        pl_tex_params p{};
        p.w = w; p.h = h; p.format = fmt; p.sampleable = true;
        p.renderable = !data; p.host_readable = !data; p.initial_data = data;
        pl_tex tex = pl_tex_create(gpu, &p);
        require(tex, "texture creation failed");
        return tex;
    }

    pl_pass pipeline(const char *path, PassKind kind) {
        const bool pqPass = kind == PassKind::Hdr10;
        pl_desc desc[11]{};
        const char *names[] = {"uSrc", "uCorrA", "uCorrB", "WeaveParams", "uDepth", "uFino", "uSal",
                               "uPack", "uPackNear", "uRearWindow", "uComparisonSource"};
        for (int i = 0; i < 11; ++i) {
            desc[i].name = pqPass ? "img" : names[i];
            desc[i].type = i == 3 ? PL_DESC_BUF_UNIFORM : PL_DESC_SAMPLED_TEX;
            desc[i].binding = i;
        }
        const auto vs = shader("shaders/weave.vert");
        auto fs = shader(path);
        if (kind == PassKind::Refine) fs.insert(fs.find('\n') + 1, "#define SPATIALHUB_REFINE_PASS 1\n");
        if (kind == PassKind::FullSource) fs.insert(fs.find('\n') + 1, "#define SPATIALHUB_FULL_SOURCE_WEAVE 1\n");
        pl_pass_params p{};
        p.type = PL_PASS_RASTER; p.vertex_type = PL_PRIM_TRIANGLE_LIST;
        p.vertex_shader = vs.c_str(); p.glsl_shader = fs.c_str(); p.vertex_stride = sizeof(float);
        p.descriptors = desc; p.num_descriptors = pqPass ? 1 : 11;
        p.target_format = pqPass ? hdr : rgba;
        p.push_constants_size = pqPass ? 3 * sizeof(float) : 0;
        pl_pass pass = pl_pass_create(gpu, &p);
        require(pass, std::string("pass creation failed: ") + path);
        return pass;
    }

    Fixture(const char *device, char **paths, const Image &src, const Image &map) {
        pl_log_params lp{};
        lp.log_cb = pl_log_simple; lp.log_priv = stderr; lp.log_level = PL_LOG_WARN;
        log = pl_log_create(PL_API_VER, &lp);
        auto opts = pl_vulkan_default_params;
        opts.device_name = device;
        vk = pl_vulkan_create(log, &opts);
        require(vk, "requested Vulkan device unavailable");
        gpu = vk->gpu;
        rgba = pl_find_named_fmt(gpu, "rgba8");
        hdr = nullptr;
        for (int i = 0; i < gpu->num_formats; ++i) {
            const pl_fmt fmt = gpu->formats[i];
            if (fmt->type == PL_FMT_UNORM && fmt->num_components == 4 &&
                fmt->component_depth[0] == 10 && fmt->component_depth[1] == 10 &&
                fmt->component_depth[2] == 10 && fmt->component_depth[3] == 2 &&
                (fmt->caps & PL_FMT_CAP_HOST_READABLE) && (fmt->caps & PL_FMT_CAP_RENDERABLE)) {
                hdr = fmt;
                break;
            }
        }
        require(rgba && hdr, "RGBA8 and HDR10 targets required");
        std::cout << "SDR input " << rgba->name << ", HDR10 target " << hdr->name << std::endl;
        source = texture(rgba, src.width, src.height, src.rgba.data());
        comparison = texture(rgba, src.width, src.height, src.rgba.data());
        depth = texture(rgba, map.width, map.height, map.rgba.data());
        const uint8_t gray[] = {127, 127, 127, 255};
        for (int i : {1, 2, 5, 6, 7, 8, 9}) placeholders[i] = texture(rgba, 1, 1, gray);
        for (int i = 0; i < 2; ++i) {
            fine[i] = texture(rgba, src.width, src.height);
            woven[i] = texture(rgba, src.width, src.height);
            pq[i] = texture(hdr, src.width, src.height);
            weave[i] = pipeline(paths[i], PassKind::General);
        }
        refinement = pipeline(paths[1], PassKind::Refine);
        fullSource = pipeline(paths[1], PassKind::FullSource);
        output = pipeline("shaders/native_out.frag", PassKind::Hdr10);
        pl_buf_params bp{};
        bp.size = sizeof(Uniforms); bp.uniform = true; bp.host_writable = true;
        ubo = pl_buf_create(gpu, &bp);
        require(ubo, "uniform buffer creation failed");
        bytes = src.rgba.size();
    }

    ~Fixture() {
        pl_gpu_finish(gpu);
        for (int i = 0; i < 2; ++i) {
            pl_pass_destroy(gpu, &weave[i]);
            pl_tex_destroy(gpu, &fine[i]); pl_tex_destroy(gpu, &woven[i]); pl_tex_destroy(gpu, &pq[i]);
        }
        pl_pass_destroy(gpu, &fullSource); pl_pass_destroy(gpu, &output); pl_pass_destroy(gpu, &refinement); pl_buf_destroy(gpu, &ubo);
        pl_tex_destroy(gpu, &source); pl_tex_destroy(gpu, &comparison); pl_tex_destroy(gpu, &depth);
        for (auto &tex : placeholders) pl_tex_destroy(gpu, &tex);
        pl_vulkan_destroy(&vk); pl_log_destroy(&log);
    }

    void draw(int version, const Uniforms &u, pl_tex target, pl_timer timer = nullptr) {
        bool encode = target == pq[version];
        pl_desc_binding slots[11]{};
        for (int i = 0; i < 11; ++i) {
            slots[i].object = placeholders[i]; slots[i].sample_mode = PL_TEX_SAMPLE_LINEAR;
        }
        slots[0].object = encode ? woven[version] : source;
        slots[3].object = ubo; slots[4].object = depth;
        if (target != fine[version]) slots[5].object = fine[version];
        slots[10].object = comparison;
        pl_buf_write(gpu, ubo, 0, &u, sizeof(u));
        float vertices[3]{}, push[] = {0.025f, 2.2f, 0.0f};
        pl_pass_run_params p{};
        p.pass = weave[version];
        if (encode) p.pass = output;
        else if (version == 1 && target == fine[1]) p.pass = refinement;
        else if (version == 1 && fullSourceDraw(u)) {
            p.pass = fullSource;
            ++fullSourceDraws;
        }
        p.target = target; p.desc_bindings = slots;
        p.push_constants = encode ? push : nullptr; p.vertex_count = 3; p.vertex_data = vertices; p.timer = timer;
        pl_pass_run(gpu, &p);
    }

    Bytes read(pl_tex t) const {
        Bytes out(bytes / 4 * t->params.format->texel_size);
        pl_tex_transfer_params p{};
        p.tex = t; p.ptr = out.data();
        require(pl_tex_download(gpu, &p), "readback failed");
        return out;
    }

    void compare(const char *label, pl_tex (&textures)[2]) const {
        const auto a = read(textures[0]), b = read(textures[1]);
        size_t different = 0;
        const size_t stride = textures[0]->params.format->texel_size;
        for (size_t i = 0; i < a.size(); i += stride)
            if (!std::equal(a.begin() + i, a.begin() + i + stride, b.begin() + i)) ++different;
        std::cout << label << ": " << different << " different pixels of " << bytes / 4 << std::endl;
        require(!different, "image mismatch");
        require(*std::max_element(a.begin(), a.end()) != *std::min_element(a.begin(), a.end()), "empty readback");
    }

    void profile(Uniforms pre, Uniforms u) {
        std::vector<double> times[2][2];
        // ABBA, then BAAB. Use GPU timestamps, synchronize between draws, and discard warm-up.
        for (int v : {0, 1, 0, 1, 1, 0, 1, 0, 0, 1}) {
            for (int stage = 0; stage < 2; ++stage) {
                pl_timer t = pl_timer_create(gpu);
                require(t, "GPU timestamps unavailable");
                draw(v, stage ? u : pre, stage ? woven[v] : fine[v], t);
                pl_gpu_finish(gpu);
                uint64_t ns = pl_timer_query(gpu, t);
                pl_timer_destroy(gpu, &t);
                require(ns, "missing GPU timestamp");
                times[v][stage].push_back(double(ns) * 1e-6);
            }
        }
        for (int v = 0; v < 2; ++v) for (int stage = 0; stage < 2; ++stage) {
            auto &t = times[v][stage];
            t.erase(t.begin()); std::sort(t.begin(), t.end());
            std::printf("%s %s GPU ms median %.3f [%.3f, %.3f]\n", v ? "candidate" : "reference",
                        stage ? "weave" : "refine", (t[1] + t[2]) / 2, t.front(), t.back());
        }
    }
};

static Uniforms parameters(int w, int h) {
    Uniforms u{};
    for (int i = 0; i < 4; ++i) {
        float x = (i % 2) * w, y = (i / 2) * h;
        u.corners[i] = {0.12f, -0.08f, 0, 0};
        u.corners[4 + i] = {0.04f, -0.02f, 0, 0};
        float phase = 0.45f * x - 0.16f * y;
        u.corners[8 + i] = {phase, phase + 0.15f, phase + 0.30f, 0};
    }
    u.res = {float(w), float(h), 10, 0};
    u.tun[0] = {0, 1, 1, 0}; u.tun[1] = {0.568f, 1, 1, 0};
    u.tun[3] = {1, w < 1000 ? 23.0f / w : 0.00104f + 0.23f * 0.00972f, 0.55f, 0};
    u.tun[4] = {0.25f, 12.67f, 9.98f, 0.004f};
    u.tun[6] = {1, 1, 0, 0}; u.tun[7][3] = 1;
    u.tun[8] = {0.23f, -1, 0.4f, 0}; u.tun[9] = {0, 1, 1, 4};
    u.tun[15] = {0.9f, 0.07f, 0.03f, 1}; u.tun[16] = {0.04f, 0.94f, 0.02f, 0};
    u.tun[17] = {0.01f, 0.07f, 0.92f, 0};
    return u;
}

int main(int argc, char **argv) try {
    require(argc == 4 || argc == 6, "usage: test_stereo_pace DEVICE REFERENCE.frag CANDIDATE.frag [SOURCE.png DEPTH.pgm]");
    Image src, map;
    if (argc == 6) { src = readImage(argv[4]); map = readDepth(argv[5]); }
    else synthetic(src, map);
    addGuide(src, map);
    Fixture f(argv[1], argv + 2, src, map);
    auto u = parameters(src.width, src.height);
    auto pre = u;
    pre.tun[3][3] = 3; pre.tun[9][2] = 0;
    for (int v = 0; v < 2; ++v) f.draw(v, pre, f.fine[v]);
    f.compare("packed refined depth, edge coverage and ownership", f.fine);
    Bytes left;
    for (int probe : {14, 16, 17, 0}) {
        u.tun[5][3] = float(probe);
        for (int v = 0; v < 2; ++v) f.draw(v, u, f.woven[v]);
        f.compare(probe == 14 ? "displacement and holes" : probe == 16 ? "left eye" : probe == 17 ? "right eye" : "woven color", f.woven);
        if (probe == 16) left = f.read(f.woven[0]);
        if (probe == 17) require(left != f.read(f.woven[0]), "the two eye views match each other");
    }
    for (int v = 0; v < 2; ++v) f.draw(v, u, f.pq[v]);
    f.compare("packed HDR10 output", f.pq);
    f.profile(pre, u);
    auto compareView = [&](const char *label, Uniforms state, bool expectFullSource) {
        unsigned previous = f.fullSourceDraws;
        for (int version = 0; version < 2; ++version) f.draw(version, state, f.woven[version]);
        require(f.fullSourceDraws == previous + (expectFullSource ? 1u : 0u), std::string(label) + ": incorrect pass");
        f.compare(label, f.woven);
    };
    auto alt = u;
    alt.tun[11] = {1, 2.75f, 0.4f, 0.7f}; alt.tun[12] = {-2.2f, 1, 1, 0};
    compareView("ShaderBeam", alt, true);
    alt = u;
    alt.tun[8][0] = 0.75f; alt.tun[17][3] = -0.37f;
    compareView("two-axis head motion", alt, true);
    alt.tun[1][3] = 1; alt.tun[2][2] = 1;
    compareView("swapped eyes with a flipped source", alt, true);
    alt = u;
    alt.tun[8][0] = 0;
    alt.tun[11] = {1, 1, 0, 1}; alt.tun[12] = {-2.2f, 1, 1, 0};
    alt.tun[15] = {0.733f, 0.046f, 0.011f, 1}; alt.tun[16] = {0.261f, 0.933f, 0.076f, 0};
    alt.tun[17] = {0.006f, 0.021f, 0.913f, 0};
    compareView("centered head and 165 Hz ShaderBeam", alt, true);
    for (int v = 0; v < 2; ++v) f.draw(v, alt, f.pq[v]);
    f.compare("centered ShaderBeam packed HDR10", f.pq);
    alt = u; alt.tun[1][2] = 0; alt.tun[10][1] = 1; alt.tun[10][2] = 0.5f;
    compareView("flat depth preview", alt, false);
    alt = u; alt.tun[10][1] = 2;
    compareView("compact map over stereo", alt, false);
    alt = u; alt.tun[9][2] = 0; alt.tun[1][3] = 1;
    compareView("unrefined swapped eyes", alt, false);
    alt = u; alt.tun[9][0] = 1; alt.tun[10][3] = 1.65f;
    compareView("half-width source", alt, false);
    alt = u; alt.tun[2][0] = 0.12f; alt.tun[8][3] = 0.03f;
    compareView("player strips", alt, false);
    alt = u; alt.tun[13] = {0.1f, 0.3f, 0.4f, 0.55f};
    compareView("player thumbnail", alt, false);
    alt = u; alt.tun[3][3] = 1;
    compareView("source copy", alt, false);
    alt = u; alt.tun[3] = {0, 0, 0, 2}; alt.tun[9][1] = 0; alt.tun[9][2] = 0;
    compareView("converter waiting for its first depth map", alt, false);
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
