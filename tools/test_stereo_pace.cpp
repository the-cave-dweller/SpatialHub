// Render an identical SDR frame and depth map through two weave shaders, entirely offscreen.
// Build: c++ -std=c++17 -O2 tools/test_stereo_pace.cpp -o /tmp/test_stereo_pace -lplacebo -lpng
// From the repository root, under the bench lock and an isolated HOME:
// test_stereo_pace DEVICE REFERENCE.frag CANDIDATE.frag [SOURCE.png DEPTH.pgm | --desktop [80x56.rgba] | --edges]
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
#include "../src/desk_see_through.h"
#include <vector>

using Bytes = std::vector<uint8_t>;
struct Image { int width = 0, height = 0; Bytes rgba; };
using Vec4 = std::array<float, 4>;
struct Uniforms {
    Vec4 corners[12]{}, res{}, tun[19]{}, desktop[15]{};
};
static_assert(sizeof(Uniforms) == 752); // tun[0] is tun1 in the shader.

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
    std::string body{std::istreambuf_iterator<char>(file), {}};
    const std::string inc = "#include \"see_drag.glsl\"";
    if (const auto at = body.find(inc); at != std::string::npos) {
        body.replace(at, inc.size(), shader("shaders/see_drag.glsl"));
        const std::string ext = "#extension GL_GOOGLE_include_directive : require";
        body.erase(body.find(ext), ext.size());
    }
    return body;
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
    std::array<pl_tex, 14> placeholders{};
    pl_buf ubo;
    pl_pass weave[2], refinement, fullSource, output;
    unsigned fullSourceDraws = 0;
    size_t bytes;
    bool desktop = false;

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
        pl_desc desc[14]{};
        const char *names[] = {"uSrc", "uCorrA", "uCorrB", "WeaveParams", "uDepth", "uFino", "uSal",
                               "uPack", "uPackNear", "uRearWindow", "uComparisonSource", "uBackdrop", "uSeeThrough", "uBackdropAverage"};
        for (int i = 0; i < 14; ++i) {
            desc[i].name = pqPass ? "img" : names[i];
            desc[i].type = i == 3 ? PL_DESC_BUF_UNIFORM : PL_DESC_SAMPLED_TEX;
            desc[i].binding = i;
        }
        const auto vs = shader("shaders/weave.vert");
        auto fs = shader(path);
        if (kind == PassKind::Refine) fs.insert(fs.find('\n') + 1, "#define SPATIALHUB_REFINE_PASS 1\n");
        if (kind == PassKind::FullSource) fs.insert(fs.find('\n') + 1, "#define SPATIALHUB_FULL_SOURCE_WEAVE 1\n");
        if (desktop && kind == PassKind::FullSource)
            fs.insert(fs.find('\n') + 1, "#define SPATIALHUB_DESKTOP_WEAVE 1\n");
        pl_pass_params p{};
        p.type = PL_PASS_RASTER; p.vertex_type = PL_PRIM_TRIANGLE_LIST;
        p.vertex_shader = vs.c_str(); p.glsl_shader = fs.c_str(); p.vertex_stride = sizeof(float);
        p.descriptors = desc; p.num_descriptors = pqPass ? 1 : 14;
        p.target_format = pqPass ? hdr : rgba;
        p.push_constants_size = pqPass ? 3 * sizeof(float) : 0;
        pl_constant scenes{PL_VAR_UINT, 0, 0};
        uint32_t on = 1;
        if (desktop && (kind == PassKind::General || kind == PassKind::FullSource)) {
            p.constants = &scenes; p.num_constants = 1; p.constant_data = &on;
        }
        pl_pass pass = pl_pass_create(gpu, &p);
        require(pass, std::string("pass creation failed: ") + path);
        return pass;
    }

    Fixture(const char *device, char **paths, const Image &src, const Image &map, bool scenes = false) : desktop(scenes) {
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
        for (int i : {1, 2, 5, 6, 7, 8, 9, 11, 12, 13}) placeholders[i] = texture(rgba, 1, 1, gray);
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
        pl_desc_binding slots[14]{};
        for (int i = 0; i < 14; ++i) {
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
        else if (version == 1 && fullSourceDraw(u) && (!desktop || (u.desktop[14][2] <= u.desktop[14][0] && !u.tun[18][0]))) {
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

// First expose a ten-pixel strip on either side of a stationary window. Then
// move only vertically. The rear window's red ramp encodes the true source
// row, independent of how far the ray traveled before crossing the edge.
static void edgeTest(const char *device, char **paths) {
    constexpr int w = 160, h = 160, l = 48, r = 112, t = 40, b = 120;
    constexpr int front = 199, rear = 99, dx = 10, strip = 32;
    // Eight levels per pixel distinguish a quarter-row shift from rounding.
    constexpr float slope = 8.0f;
    const auto row = [](float y) { return std::clamp(128 + slope*(y-h/2), 0.0f, 255.0f); };
    Image src{w,h,Bytes(4*w*h)}, fine = src, mask = src;
    for (int y=0; y<h; ++y) for (int x=0; x<w; ++x) {
        const bool face = x>=l && x<r && y>=t && y<b;
        const int k = 4*(y*w+x);
        src.rgba[k] = face ? 20 : row(y);
        src.rgba[k+1] = face ? 240 : 60;
        src.rgba[k+3] = 255;
        fine.rgba[k] = face ? front : rear;
        // A hard depth discontinuity, with distinct owner IDs. In the
        // coverage map a lone opaque rear app is 2, the overlap is 0.
        fine.rgba[k+2] = face && (x==l || x==r-1 || y==t || y==b-1) ? 255 : 0;
        fine.rgba[k+3] = face ? 255 : 1;
        mask.rgba[k] = face ? 0 : 2;
    }
    Fixture f(device, paths, src, fine, true);
    pl_tex_destroy(f.gpu, &f.placeholders[12]);
    f.placeholders[12] = f.texture(f.rgba,w,h,mask.rgba.data());
    auto u = parameters(w,h);
    u.tun[3] = {1, float(dx*255)/(w*(front-rear)), front/255.0f, 0};
    u.tun[4] = {0,0,0,0};
    u.tun[8] = {0,-1,0,0};
    u.tun[9] = {0,1,1,5};
    u.tun[15][3] = 0;
    u.desktop[9] = {float(l)/w,float(t)/h,float(r-l)/w,float(b-t)/h};
    u.desktop[11] = {1,0,0,h};
    int failures = 0;
    for (int v : {0,1}) {
        // Upload the two planes exactly, isolating weaving from map refinement.
        pl_tex_destroy(f.gpu, &f.fine[v]);
        f.fine[v] = f.texture(f.rgba,w,h,fine.rgba.data());
        for (int mode : {0,1,2,3}) {
            // In the last case keep the horizontal lean fixed and vary
            // only height. The rear pivot in the top-left grid cell makes
            // the tilt exceed the old atlas-match tolerance in some rows.
            const bool tilted = mode==3;
            u.desktop[10] = {0,tilted ? 1.f : 0.f,0,0};
            // Atlas side strips are transposed. Only the valid atlas can
            // contain the green marker hidden under the foreground.
            Image atlas{h,2*strip,Bytes(4*h*2*strip,255)};
            for (int side : {0,1}) {
                const int origin = (side ? r : l)-strip/2;
                u.desktop[side] = mode==1 ? Vec4{} : Vec4{float(origin)/w,0,float(strip)/w,1};
                u.desktop[5+side] = mode==1 ? Vec4{} : Vec4{1,0.5f,side*0.5f,rear/255.0f};
                for (int x=origin; x<origin+strip; ++x) for (int y=0; y<h; ++y) {
                    const int k = 4*((side*strip+x-origin)*h+y);
                    atlas.rgba[k] = row(y);
                    atlas.rgba[k+1] = mode==2 ? 250 : x>=l && x<r ? 180 : 60;
                    atlas.rgba[k+2] = 0;
                }
            }
            u.desktop[4] = mode==1 ? Vec4{} : Vec4{float(l)/w,float(t)/h,float(r)/w,float(b)/h};
            pl_tex_destroy(f.gpu, &f.placeholders[9]);
            f.placeholders[9] = f.texture(f.rgba,atlas.width,atlas.height,atlas.rgba.data());
            int errors=0, checks=0, maxError=0, guardErrors=0;
            for (int eye : {-1,1}) for (float dy : {0.f,0.25f,0.75f,3.f,5.5f,-0.25f,-0.75f,-3.f,-5.5f}) {
                u.tun[5][3] = eye<0 ? 16 : 17;
                u.tun[17][3] = dy/dx;
                u.tun[8][0] = tilted ? 0.3f*eye : 0.f;
                f.draw(v,u,f.woven[v]);
                const auto out = f.read(f.woven[v]);
                for (int y=h/2-9; y<h/2+9; ++y) for (int d=-2; d<dx+2; ++d) {
                    const int x = eye<0 ? l-1-d : r+d;
                    const int k = 4*(y*w+x);
                    // With 13 exposed pixels sample ten strictly inside
                    // the gap. Solve the tilted rear plane for the source row.
                    if (tilted && (d<1 || d>dx)) continue;
                    const bool gap = d>=0 && (tilted || d<dx);
                    const float slopeY = tilted ? dy*0.033f*0.60f*255/(front-rear) : 0.f;
                    const float sy = (y-dy+slopeY*(0.5f/h-0.5f/15))/(1-slopeY/h);
                    const int expected = d<0 ? 20 : std::lround(row(sy));
                    const int green = d<0 ? 240 : gap && (mode==0 || tilted) ? 180 : 60;
                    const int error = std::abs(int(out[k])-expected);
                    if (gap) {
                        ++checks;
                        errors += error>1;
                        maxError = std::max(maxError,error);
                    }
                    guardErrors += (!gap && error>1) || std::abs(int(out[k+1])-green)>1;
                }
            }
            std::cout << paths[v] << " rear atlas " << (mode==0 ? "valid" : mode==1 ? "absent" : mode==2 ? "rejected" : "tilted")
                      << " strip errors " << errors << "/" << checks << ", max row error " << maxError/slope
                      << " px, guard errors " << guardErrors << std::endl;
            if (v) failures += errors + guardErrors;
        }
    }
    require(!failures, "rear-window edge projection failed");
}

// Simulate a 4K desktop's 2:1 depth sampling on a small, odd-aligned frame. The upper
// half is translucent and the lower half opaque. The reference is direct compositing
// from a desktop shifted before the window is drawn, without any hole filling.
static void desktopTest(const char *device, char **paths, const char *clipPath) {
    constexpr int w = 320, h = 224, l = 81, r = 239, t = 65, b = 159;
    const auto inside = [](int x, int y) { return x >= l && x < r && y >= t && y < b; };
    const auto backdrop = [](int x, int y) { return (x * 23 + y * 17 + (x ^ y) * 3) % 183 + 32; };
    Image src{w, h, Bytes(4*w*h)}, mask = src, desk = src, map{w/2, h/2, Bytes(w*h)};
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const int at = (y * w + x) * 4, value = backdrop(x, y);
        const bool glass = y < h/2;
        for (int i = 0; i < 3; ++i) {
            src.rgba[at + i] = !inside(x, y) ? value : glass ? 30 + std::lround(22.0 * value / 255) : 30;
            desk.rgba[at + i] = value;
        }
        src.rgba[at+3] = desk.rgba[at+3] = 255;
        mask.rgba[at] = !inside(x,y) ? 1 : glass ? 22 : 2;
        if (inside(x,y)) {
            const int k = (y/2 * (w/2) + x/2) * 4;
            map.rgba[k] = 199;
            map.rgba[k+1] = 255;
        }
    }
    Fixture f(device, paths, src, map, true);
    const auto bind = [&](int i, const Image &img) {
        pl_tex_destroy(f.gpu, &f.placeholders[i]);
        f.placeholders[i] = f.texture(f.rgba, img.width, img.height, img.rgba.data());
    };
    bind(11, desk);
    bind(12, mask);
    auto u = parameters(w, h);
    u.tun[3] = {1, 12.0f / (w * (199.0f/255)), 199.0f / 255, 0};
    u.tun[4] = {0,0,0,0};
    u.tun[8] = {0,-1,0,0};
    u.tun[9] = {0,1,1,5};
    u.tun[15][3] = 0;
    u.desktop[9] = {float(l)/w, float(t)/h, float(r-l)/w, float(b-t)/h};
    u.desktop[11] = {1,0,0,0};
    auto pre = u;
    pre.tun[3][3] = 3; pre.tun[9][2] = 0;
    for (int v = 0; v < 2; ++v) {
        f.draw(v, pre, f.fine[v]);
        auto z = f.read(f.fine[v]);
        int extra = 0, missing = 0, tilt = 0;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            int k = (y*w+x)*4;
            extra += !inside(x,y) && z[k] != 0;
            missing += inside(x,y) && z[k] != 199;
            tilt += !inside(x,y) && z[k+3] != 0;
        }
        std::cout << paths[v] << " extra depth " << extra << ", missing " << missing << ", extra tilt " << tilt << std::endl;
        if (v) require(!extra && !missing && !tilt, "wrong depth or tilt at the frame");
        int errors = 0, gapErrors = 0, gaps = 0, views = 0, maxError = 0;
        for (float hx : {-1.0f, -0.3125f, 0.0f, 0.3125f, 1.0f}) for (float hy : {-0.5f, -0.1875f, 0.0f, 0.1875f, 0.5f}) for (int eye : {-1,1}) {
            u.tun[8][0] = hx; u.tun[17][3] = hy;
            u.tun[5][3] = eye == -1 ? 16 : 17;
            f.draw(v, u, f.woven[v]);
            const auto out = f.read(f.woven[v]);
            ++views;
            for (int y = 49; y < h - 49; ++y) for (int x = 30; x < w - 30; ++x) {
                const float sx = x - 12*(hx+eye), sy = y - 12*hy;
                const bool gap = !inside(x,y) && inside(std::lround(sx), std::lround(sy));
                const int i = int(sx), j = int(sy);
                const float a = sx-i, d = sy-j;
                const float value = (1-d)*((1-a)*backdrop(i,j)+a*backdrop(i+1,j))
                                  + d*((1-a)*backdrop(i,j+1)+a*backdrop(i+1,j+1));
                const int expected = !inside(x,y) ? std::lround(value) : y < h/2 ? 30 + std::lround(22.0 * value / 255) : 30;
                const int error = std::abs(expected - out[4*(y*w+x)]);
                gaps += gap;
                gapErrors += gap && error > 1;
                errors += error > 1;
                maxError = std::max(maxError, error);
                if (v && error > 1 && errors <= 5)
                    std::cerr << "at " << x << "," << y << " shift " << sx-x << "," << sy-y << " got " << int(out[4*(y*w+x)]) << " expected " << expected << std::endl;
            }
        }
        std::cout << views << " eye views, >1 level off " << errors << ", exposed strip " << gapErrors << "/" << gaps
                  << ", max delta " << maxError << std::endl;
        if (v) require(!errors, "incorrect desktop registration");
    }
    if (!clipPath) {
        auto measured=u;
        measured.tun[5][3]=0;
        measured.tun[8][0]=0.32; measured.tun[17][3]=0.21;
        for (int i=0;i<2;++i) f.draw(i,measured,f.woven[i]);
        f.compare("specialized desktop vs original",f.woven);
        f.profile(pre,measured);
    }
    // A deliberately smooth background and a separate sharp two-row title
    // gap in the same frame. Verify glass on both eyes with split effects
    // enabled/disabled. A low-res sample in the title gap fails this test.
    {
        Image glass = mask, screen = src, tiny{20,14,Bytes(20*14*4,255)};
        for (int y=0; y<14; ++y) for (int x=0; x<20; ++x)
            for (int c=0; c<3; ++c) tiny.rgba[4*(y*20+x)+c] = 20+6*x+7*y;
        const auto soft = [](int x,int y) { return 20.0+6*((x+0.5)/16-0.5)+7*((y+0.5)/16-0.5); };
        const auto title = [](int y){ return y==76 || y==77; };
        // Feed the real mask to Vulkan, including a failed 32x32 tile
        // between two coloured icons on matching translucent material.
        desk3d::SeePicture tint{r-l,b-t,Bytes(4*(r-l)*(b-t),45)};
        for(int y=0; y<b-t; ++y) for(int x=0; x<r-l; ++x)
            tint.px[4*((r-l)*y+x)+3] = title(y+t) ? 0 : 159;
        const desk3d::Display plane{"DP",true,0,0,w,h};
        const auto owner = desk3d::seeOwners({{"guest",l,t,r-l,b-t,true}}, {}, plane,w,h);
        Bytes cells(15,2);
        cells[7]=0;
        desk3d::SeeThroughFrame coverage;
        desk3d::paintSeeThrough(owner,{{1,{l,t},&tint,cells,5,true,{76-t,78-t},false,true}},
                                w,h,nullptr,0,0,coverage);
        require(coverage.glassBridges==1,"the middle of the glass did not reconnect");
        for (int y=t; y<b; ++y) for (int x=l; x<r; ++x) {
            const int i = 4*(y*w+x);
            glass.rgba[i] = coverage.rg[2*(y*w+x)];
            for (int c=0; c<3; ++c)
                screen.rgba[i+c] = title(y) ? backdrop(x,y) : 45+std::lround(96*soft(x,y)/255);
        }
        bind(8,tiny);
        bind(12,glass);
        pl_tex_destroy(f.gpu, &f.source);
        f.source = f.texture(f.rgba,w,h,screen.rgba.data());
        int errors=0, total=0, gapErrors=0, changed=0;
        auto pane=u;
        for (int split : {0,1}) for (int eye : {-1,1}) for (int dx : {-1,0,1}) for (int dy : {-1,1}) {
            pane.tun[8][0] = float(dx); pane.tun[17][3] = dy*0.5f;
            pane.tun[5][3] = eye == -1 ? 16 : 17;
            pane.desktop[11] = {1,float(split),0,0};
            f.draw(1,pane,f.woven[1]);
            const auto out=f.read(f.woven[1]);
            for (int y=t+3; y<b-3; ++y) for (int x=l+3; x<r-3; ++x) {
                int sx=x-12*(dx+eye), sy=y-6*dy, i=4*(y*w+x);
                int expected=title(y) ? backdrop(sx,sy) : 45+std::lround(96*soft(sx,sy)/255);
                bool bad=std::abs(int(out[i])-expected)>1;
                ++total;
                errors+=bad;
                gapErrors+=title(y)&&bad;
                changed+=!title(y) && out[i]!=screen.rgba[i];
            }
        }
        std::cout << "glass errors " << errors << "/" << total << ", title errors " << gapErrors
                  << ", changed glass pixels " << changed << std::endl;
        require(!errors && changed>0, "wrong glass or title projection");
        // The premultiplied screen stays untouched where the prefiltered
        // colour range is small, even if the two background taps differ.
        for (size_t a=3; a<tiny.rgba.size(); a+=4) tiny.rgba[a]=0;
        bind(8,tiny);
        f.draw(1,pane,f.woven[1]);
        const auto still = f.read(f.woven[1]);
        int drift=0;
        for (int y=t+4; y<b-4; ++y) for (int x=l+4; x<r-4; ++x)
            if (!title(y)) drift += still[4*(y*w+x)] != screen.rgba[4*(y*w+x)];
        require(!drift, "unexpected movement in a uniform tint");
        std::cout << "uniform glass changed pixels " << drift << std::endl;
        bind(12,mask);
    }
    {
        // Both halves of the real glass texture, and a deliberately different
        // wallpaper outside the rear application. Never move a solid control.
        Image joined{160,180,Bytes(4*160*180,255)},combined=src,coverage=mask;
        for(int j=0;j<180;++j)for(int i=0;i<160;++i){
            int k=4*(j*160+i);
            for(int c=0;c<3;++c)joined.rgba[k+c]=j<90?170:20+i;
            if(j>=90)joined.rgba[k+3]=100;
        }
        for(int y=t;y<b;++y)for(int x=l;x<r;++x){
            int k=4*(y*w+x);
            bool solid=x>=146 && x<158, rear=y>112;
            int tone=rear ? 65 : 30+int(std::lround(backdrop(x,y)*98.0/255));
            for(int c=0;c<3;++c)combined.rgba[k+c]=solid?204:tone;
            coverage.rgba[k]=rear?0:solid?2:98;
            coverage.rgba[k+1]=rear&&!solid?107:0;
        }
        bind(8,joined);bind(12,coverage);
        pl_tex_destroy(f.gpu,&f.source); f.source=f.texture(f.rgba,w,h,combined.rgba.data());
        int bad=0,checked=0,untouched=0,changed=0;
        for(int eye:{-1,1})for(float gain:{0.0f,1.0f})for(int layer:{1,2}){
            auto pane=u;
            pane.tun[3][1]*=gain;
            pane.tun[8][0]=0;pane.tun[17][3]=0;
            pane.tun[5][3]=eye<0?16:17;
            pane.desktop[10]={0,0,1,float(layer)};
            f.draw(1,pane,f.woven[1]);
            auto out=f.read(f.woven[1]);
            for(int y=t+6;y<b-6;++y)for(int x=l+16;x<r-16;++x){
                int k=4*(y*w+x);
                bool rear=y>112,solid=x>=146 && x<158;
                double expected=combined.rgba[k];
                if(!gain || solid || (rear&&layer==1)) ++untouched;
                else if(!rear) expected+=98.0/255*(0.48*backdrop(x-12*eye,y)+.52*170-backdrop(x,y));
                else if(x-6*eye<146 || x-6*eye>=158) expected-=98.0/255*eye*6*99/199;
                if(std::abs(out[k]-expected)>1.05)++bad;
                changed+=combined.rgba[k]!=out[k];++checked;
            }
        }
        std::cout<<"tint and rear glass "<<checked<<" samples, "<<untouched<<" protected, "<<changed<<" changed, "<<bad<<" errors"<<std::endl;
        require(!bad && changed>0,"mixed glass, parallax disabled or foreground control");
        require(f.fullSourceDraws>0,"missing dedicated desktop path");
        bind(12,mask);
    }
    // A second application behind three real rows. The desktop texture
    // has an unrelated pattern. A menu and a control must stay in front.
    {
        using namespace desk3d;
        const Display output{"DP",true,0,0,w,h};
        const Window front{"foreground",l,t,r-l,b-t,true}, rear{"background",0,0,w,h};
        const Window menu{"menu",145,65,15,24};
        auto owners=seeOwners({rear,front},{menu},output,w,h);
        SeePicture a{r-l,b-t,Bytes(4*(r-l)*(b-t),255)};
        for (int y=11; y<14; ++y) for (int x=0; x<r-l; ++x)
            if (x!=90) a.px[4*(y*(r-l)+x)+3]=0;
        const std::vector<SeeWindow> windows={{2,{l,t},&a,{},5,true,titleGap(a)}};
        SeeThroughFrame raster;
        paintSeeThrough(owners,windows,w,h,nullptr,0,0,raster);
        constexpr float depth=99.0f/255;
        prepareSlit({rear,front},{menu},output,{{rear.uuid,depth},{front.uuid,199.0/255}},windows,raster);
        require(raster.rearPixels==3*(r-l-1-15), "wrong z-order or title alpha in the slit");
        Image meta{w,raster.uploadRows(),Bytes(2*raster.rg.size())};
        for (size_t k=0; k<raster.rg.size(); ++k) meta.rgba[4*(k/2)+k%2]=raster.rg[k];
        bind(12,meta);
        const auto rowColour=[](int x,int y){return 20+(x+2*y)%190;};
        Image back{w,h,Bytes(4*w*h,255)};
        for (int y=0; y<h; ++y) for (int x=0; x<w; ++x)
            for(int c=0;c<3;c++) back.rgba[4*(y*w+x)+c]=rowColour(x,y);
        bind(9,back);
        int errors=0, checked=0, shifted=0, guarded=0;
        for (int drag : {0,1}) {
            const int mx=drag*4, my=-drag*2;
            const int y0=t+11+my;
            Image screen{w,h,Bytes(4*w*h,233)};
            for (int y=y0; y<y0+3; ++y) for (int x=l+mx; x<r+mx; ++x)
                if ((x<145 || x>=160) && x!=l+mx+90)
                    for(int c=0;c<3;c++) screen.rgba[4*(y*w+x)+c]=rowColour(x,y);
            pl_tex_destroy(f.gpu, &f.source);
            f.source=f.texture(f.rgba,w,h,screen.rgba.data());
            for (int eye : {-1,1}) for (int dy : {-1,0,1}) for (int stale : {0,1}) {
                auto pane=u;
                pane.tun[8][0]=0; pane.tun[17][3]=float(dy);
                pane.tun[5][3]=eye==-1 ? 16 : 17;
                // Exactly six pixels on the rear plane (100 depth codes behind the front).
                pane.tun[3][1]=6.0f*255/(100*w);
                pane.desktop[11]={1,0,0,h};
                pane.desktop[14]=raster.slit;
                if (drag) {
                    pane.desktop[12]={l,t,r,b};
                    pane.desktop[13]={float(l+mx),float(t+my),float(r+mx),float(b+my)};
                } else {
                    pane.desktop[2]={0,0,1,1};
                    pane.desktop[4]={float(l)/w,float(t)/h,float(r)/w,float(b)/h};
                    pane.desktop[7]={1,1,0,stale ? 0.6f : depth};
                }
                f.draw(1,pane,f.woven[1]);
                auto out=f.read(f.woven[1]);
                for (int y=y0-1; y<=y0+3; ++y) for (int x=102; x<213; ++x) {
                    int sx=x-eye*6;
                    const auto guard=[&](int q){return (q>=145 && q<160) || q==l+mx+90;};
                    const bool safe=y>=y0 && y<y0+3 && !guard(x) && !guard(sx);
                    int sy=(!drag && !stale) ? y-dy*6 : std::clamp(y-dy*6,y0,y0+2);
                    int k=4*(y*w+x), want=safe ? rowColour(sx,sy) : screen.rgba[k];
                    if (std::abs(int(out[k])-want)>1 && ++errors<=3)
                        std::cerr<<"slit mismatch at "<<x<<","<<y<<" expected "<<want<<" got "<<int(out[k])<<std::endl;
                    ++checked;
                    guarded+=!safe;
                    shifted+=safe && out[k]!=screen.rgba[k];
                }
            }
        }
        std::cout<<"rear slit pixels "<<checked<<", changed "<<shifted<<", protected "<<guarded<<", errors "<<errors<<std::endl;
        require(shifted && guarded && !errors,"wrong covered window, rear plane or guard");
        bind(12,mask);
    }
    // An 80x56, 4:1 video feed. The full-sized desktop texture deliberately remains
    // stale. Use either a moving pattern or a sequence of raw RGBA crops from a movie.
    Image clip{w/4, h/4, Bytes(w*h/4)};
    for (size_t i = 1; i < mask.rgba.size(); i += 4) mask.rgba[i] = 128;
    bind(12, mask);
    std::ifstream raw;
    if (clipPath) {
        raw.open(clipPath, std::ios::binary);
        require(bool(raw), "cannot open video samples");
    }
    int tested = 0, errors = 0, frames = 0, maxError = 0;
    // Append independent focused coverage in the same layout as the viewer.
    Image extended = mask;
    extended.height = h + (b-t+1)/2 + 1;
    extended.rgba.resize(4*w*extended.height);
    for (int y=t; y<b; ++y) for (int x=l; x<r; ++x) {
        const int pos = (y-t)*w + (x-l);
        extended.rgba[4*(w*h + pos/2) + pos%2] = mask.rgba[4*(y*w+x)];
    }
    int dragErrors = 0, depthErrors = 0, movedFrames = 0;
    for (int step = 0; step < 24; ++step) {
        if (clipPath) {
            if (!raw.read((char *)clip.rgba.data(), clip.rgba.size())) break;
        } else {
            for (int i = 0; i < clip.width * clip.height; ++i)
                for (int c = 0; c < 4; ++c) clip.rgba[4*i+c] = uint8_t(20 + ((i*17+c*51+step*13)%210));
        }
        bind(7, clip);
        const auto sample = [&](int x, int y, int c) {
            float px = (x+0.5f)/4 - 0.5f, py = (y+0.5f)/4 - 0.5f;
            const int i = int(std::floor(px)), j = int(std::floor(py));
            float a = px-i, d = py-j;
            const auto p = [&](int u, int v) {
                return clip.rgba[4*(std::clamp(v,0,h/4-1)*clip.width+std::clamp(u,0,w/4-1))+c];
            };
            return (1-d)*((1-a)*p(i,j)+a*p(i+1,j))+d*((1-a)*p(i,j+1)+a*p(i+1,j+1));
        };
        const auto compose = [&](int x, int y, float value) {
            return !inside(x,y) ? std::lround(value) : y<h/2 ? 30+std::lround(22*value/255) : 30L;
        };
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
            for (int c = 0; c < 3; ++c) src.rgba[4*(y*w+x)+c] = compose(x,y,sample(x,y,c));
        pl_tex_destroy(f.gpu, &f.source);
        f.source = f.texture(f.rgba, w, h, src.rgba.data());
        const int eye = step%2 ? 1 : -1, dx = (step/2)%3 - 1, dy = (step/6)%3 - 1;
        u.tun[8][0] = float(dx); u.tun[17][3] = dy*0.5f;
        u.tun[5][3] = eye == -1 ? 16 : 17;
        u.desktop[11] = {1,0,1,0};
        f.draw(1, u, f.woven[1]);
        auto out = f.read(f.woven[1]);
        for (int y = 49; y < h - 49; ++y) for (int x = 30; x < w - 30; ++x) {
            const int sx = x - 12*(dx+eye), sy = y - 6*dy;
            int diff = 0;
            for (int c = 0; c < 3; ++c) {
                const int expected = compose(x,y,sample(sx,sy,c));
                diff = std::max(diff, std::abs(int(out[4*(y*w+x)+c])-expected));
            }
            ++tested;
            maxError = std::max(maxError,diff);
            errors += diff > 1;
        }
        ++frames;

        // Keep the original alpha texture bound. Move only the source window
        // and the coarse depth, with head displacement independent of the drag.
        const int px = (step % 7 - 3) * 11, py = ((step / 3) % 5 - 2) * 7;
        auto drag = u;
        bind(12, extended);
        drag.desktop[11][3] = float(h);
        drag.desktop[9] = {float(l+px)/w, float(t+py)/h, float(r-l)/w, float(b-t)/h};
        drag.desktop[12] = {l,t,r,b};
        drag.desktop[13] = {float(l+px),float(t+py),float(r+px),float(b+py)};
        Image shifted = map;
        std::fill(shifted.rgba.begin(), shifted.rgba.end(), 0);
        const auto movingCompose = [&](int x, int y, float value) {
            return compose(x-px, y-py, value);
        };
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            for (int c = 0; c < 3; ++c) src.rgba[4*(y*w+x)+c] = movingCompose(x,y,sample(x,y,c));
            if (inside(x-px,y-py)) {
                const int k = (y/2 * (w/2) + x/2) * 4;
                shifted.rgba[k] = 199;
                shifted.rgba[k+1] = 255;
            }
        }
        pl_tex_destroy(f.gpu, &f.source);
        f.source = f.texture(f.rgba, w, h, src.rgba.data());
        pl_tex_destroy(f.gpu, &f.depth);
        f.depth = f.texture(f.rgba, w/2, h/2, shifted.rgba.data());
        auto dragPre = drag;
        dragPre.tun[3][3] = 3; dragPre.tun[9][2] = 0;
        f.draw(1, dragPre, f.fine[1]);
        auto z = f.read(f.fine[1]);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            const int k = (y*w+x)*4;
            depthErrors += inside(x-px,y-py) ? z[k] != 199 : z[k] != 0 || z[k+3] != 0;
        }
        f.draw(1, drag, f.woven[1]);
        auto moved = f.read(f.woven[1]);
        for (int y = 49; y < h - 49; ++y) for (int x = 30; x < w - 30; ++x) {
            const int sx = x - 12*(dx+eye), sy = y - 6*dy;
            int diff = 0;
            for (int c = 0; c < 3; ++c) {
                const int expected = movingCompose(x,y,sample(sx,sy,c));
                diff = std::max(diff, std::abs(int(moved[4*(y*w+x)+c])-expected));
            }
            dragErrors += diff > 1;
        }
        ++movedFrames;
        bind(12, mask);
        pl_tex_destroy(f.gpu, &f.depth);
        f.depth = f.texture(f.rgba, w/2, h/2, map.rgba.data());
        f.draw(1, pre, f.fine[1]);
    }
    std::cout << "drag and video frames " << movedFrames << ", wrong pixels " << dragErrors << "/" << tested
              << ", incorrect depth or tilt pixels " << depthErrors << "/" << movedFrames*w*h << std::endl;
    require(movedFrames >= 18 && !dragErrors && !depthErrors, "dragged window projection failed");
    std::cout << "video frames " << frames << ", wrong pixels " << errors << "/" << tested << ", max delta " << maxError << std::endl;
    require(frames >= 18 && !errors, "video projection failed");
}

int main(int argc, char **argv) try {
    if (argc == 5 && std::string(argv[4]) == "--edges") {
        edgeTest(argv[1], argv + 2);
        return 0;
    }
    if ((argc == 5 || argc == 6) && std::string(argv[4]) == "--desktop") {
        desktopTest(argv[1], argv + 2, argc == 6 ? argv[5] : nullptr);
        return 0;
    }
    require(argc == 4 || argc == 6, "usage: test_stereo_pace DEVICE REFERENCE.frag CANDIDATE.frag [SOURCE.png DEPTH.pgm | --desktop [80x56.rgba] | --edges]");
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
