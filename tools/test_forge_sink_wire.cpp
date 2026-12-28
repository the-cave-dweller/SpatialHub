// CPU-only check of the finished-frame wire (src/forge_sink_wire.h): every type parsed, every refusal the protocol asks for,
// exact 64-bit integers, and the viewer's encoders read back. Nothing of Neural Forge runs and no socket is opened.
//   c++ -std=c++17 -O1 -Wall -Wextra -Isrc tools/test_forge_sink_wire.cpp src/forge_sink_wire.cpp src/json_mini.cpp -o /tmp/test_forge_sink_wire && /tmp/test_forge_sink_wire
// Written from Neural Forge's published finished-frame protocol v1 (docs/FINISHED_FRAME_CONSUMER_DESIGN.md); no Neural Forge
// code is used.
#include "../src/forge_sink_wire.h"

#include <algorithm>
#include <cstdio>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace forgesink;

namespace {
int checks = 0;
void require(bool ok, const std::string &message) {
  checks++;
  if (!ok) throw std::runtime_error(message);
}

const std::string kDev = "00112233445566778899aabbccddeeff";
const std::string kDrv = "ffeeddccbbaa99887766554433221100";

// A packet as an ordered list of raw key/value texts, so a test can mutate, drop, add or repeat one.
struct Raw {
  std::vector<std::pair<std::string, std::string>> kv;
  Raw &set(const std::string &k, const std::string &v) {
    for (auto &p : kv)
      if (p.first == k) {
        p.second = v;
        return *this;
      }
    kv.emplace_back(k, v);
    return *this;
  }
  Raw &drop(const std::string &k) {
    kv.erase(std::remove_if(kv.begin(), kv.end(), [&](const auto &p) { return p.first == k; }), kv.end());
    return *this;
  }
  Raw &repeat(const std::string &k, const std::string &v) {
    kv.emplace_back(k, v);
    return *this;
  }
  std::string text() const {
    std::string s = "{";
    for (size_t i = 0; i < kv.size(); i++) s += (i ? "," : "") + ("\"" + kv[i].first + "\":") + kv[i].second;
    return s + "}";
  }
};

std::string q(const std::string &s) { return "\"" + s + "\""; }

Raw head(const char *type, uint64_t session, uint64_t generation) {
  Raw r;
  r.set("version", "1").set("type", q(type)).set("session", std::to_string(session)).set("generation", std::to_string(generation));
  return r;
}

Raw config() {
  Raw r = head("CONFIG", 1, 2);
  r.set("device_uuid", q(kDev)).set("driver_uuid", q(kDrv)).set("width", "1920").set("height", "1080").set("format", "44");
  r.set("color_space", "0").set("image_count", "3").set("image_type", q("2D")).set("depth", "1").set("mip_levels", "1");
  r.set("array_layers", "1").set("samples", "1").set("tiling", q("OPTIMAL")).set("usage", "23").set("flags", "0");
  r.set("sharing", q("EXCLUSIVE")).set("memory_handle", q("OPAQUE_FD")).set("dedicated", "true").set("bind_offset", "0");
  r.set("external_layout", q("GENERAL")).set("external_family", q("EXTERNAL")).set("semaphore_handle", q("OPAQUE_FD"));
  r.set("semaphore_type", q("TIMELINE")).set("ready_initial", "0").set("released_initial", "0");
  return r;
}

Raw hello() {
  Raw r = head("HELLO", 0, 0);
  r.set("device_uuid", q(kDev)).set("driver_uuid", q(kDrv)).set("formats", "[44,37]").set("color_spaces", "[0]");
  return r;
}
Raw image(uint32_t index = 0) {
  Raw r = head("IMAGE", 1, 2);
  r.set("index", std::to_string(index)).set("allocation_size", "8388608").set("memory_type_index", "1");
  return r;
}
Raw frame(uint64_t seq = 1) {
  Raw r = head("FRAME", 1, 2);
  const std::string s = std::to_string(seq);
  r.set("index", "0").set("source_present", "77").set("sequence", s).set("ready_value", s).set("release_value", s);
  return r;
}
Raw retire(const char *type = "RETIRE") {
  Raw r = head(type, 1, 2);
  r.set("last_sequence", "5");
  return r;
}
Raw end() {
  Raw r = head("END", 3, 4);
  r.set("reason", q("the game ended"));
  return r;
}
Raw error(const std::string &code = "1") {
  Raw r = head("ERROR", 0, 0);
  r.set("code", code).set("reason", q("refused"));
  return r;
}

bool ok(const std::string &text, size_t fds, Packet *out = nullptr) {
  Packet p;
  std::string why;
  const bool r = parse(text.data(), text.size(), fds, p, why);
  if (r && out) *out = p;
  if (!r) {
    // every refusal says why, in printable ASCII
    require(!why.empty() && asciiReason(why) == why, "a refusal without a printable reason: " + text);
  }
  return r;
}
bool ok(const Raw &r, size_t fds, Packet *out = nullptr) { return ok(r.text(), fds, out); }

// The keys a JSON object text has, in order (the encoders' output is checked against the expected set).
std::vector<std::string> keysIn(const std::string &text) {
  std::vector<std::string> keys;
  int depth = 0;
  bool in = false;
  std::string cur;
  for (size_t i = 0; i < text.size(); i++) {
    const char c = text[i];
    if (in) {
      if (c == '\\') cur += text[++i];
      else if (c == '"') {
        in = false;
        size_t j = i + 1;
        while (j < text.size() && text[j] == ' ') j++;
        if (depth == 1 && j < text.size() && text[j] == ':') keys.push_back(cur);
      } else cur += c;
    } else if (c == '"') {
      in = true, cur.clear();
    } else if (c == '{' || c == '[') {
      depth++;
    } else if (c == '}' || c == ']') {
      depth--;
    }
  }
  std::sort(keys.begin(), keys.end());
  return keys;
}
std::vector<std::string> sorted(std::vector<std::string> v) {
  std::sort(v.begin(), v.end());
  return v;
}
}  // namespace

int main() {
  try {
    Packet p;
    // one valid packet of each type
    require(ok(hello(), 0, &p) && p.type == Type::Hello && p.helloDevice == kDev && p.helloDriver == kDrv && p.formats.size() == 2 &&
                p.formats[1] == 37 && p.colorSpaces.size() == 1,
            "HELLO");
    require(ok(config(), 0, &p) && p.type == Type::Config && p.ids.session == 1 && p.ids.generation == 2 && p.config.width == 1920 &&
                p.config.height == 1080 && p.config.format == 44 && p.config.usage == 23 && p.config.deviceUuid == kDev,
            "CONFIG");
    require(ok(image(2), 1, &p) && p.type == Type::Image && p.image.index == 2 && p.image.allocationSize == 8388608 && p.image.memoryTypeIndex == 1,
            "IMAGE");
    require(ok(head("SYNC", 1, 2), 2, &p) && p.type == Type::Sync, "SYNC");
    require(ok(head("READY", 1, 2), 0, &p) && p.type == Type::Ready, "READY");
    require(ok(frame(4), 0, &p) && p.type == Type::Frame && p.frame.sequence == 4 && p.frame.readyValue == 4 && p.frame.sourcePresent == 77,
            "FRAME");
    require(ok(retire(), 0, &p) && p.type == Type::Retire && p.lastSequence == 5, "RETIRE");
    require(ok(retire("RETIRED"), 0, &p) && p.type == Type::Retired && p.lastSequence == 5, "RETIRED");
    require(ok(end(), 0, &p) && p.type == Type::End && p.reason == "the game ended" && p.ids.session == 3, "END with nonzero ids");
    require(ok(error("5"), 0, &p) && p.type == Type::Error && p.code == 5, "ERROR");

    // CONFIG with its fields in any order
    {
      std::mt19937 rng(7);
      for (int k = 0; k < 20; k++) {
        Raw c = config();
        std::shuffle(c.kv.begin(), c.kv.end(), rng);
        require(ok(c, 0, &p) && p.config.width == 1920, "CONFIG shuffled");
      }
    }

    // exact 64-bit integers
    require(ok(frame(1).set("source_present", "18446744073709551615"), 0, &p) && p.frame.sourcePresent == 18446744073709551615ull,
            "u64 max comes back exact");
    require(ok(frame(9007199254740993ull), 0, &p) && p.frame.sequence == 9007199254740993ull, "2^53+1 comes back exact");
    for (const char *bad : {"18446744073709551616", "1.0", "1e3", "1E3", "-1", "+1", "01", "\"5\"", "00", "1.", "true", "null"})
      require(!ok(frame(1).set("source_present", bad), 0), std::string("refused integer ") + bad);
    require(!ok(frame(1).set("sequence", "-0").set("ready_value", "-0").set("release_value", "-0"), 0), "refused -0 as u64");

    // key set
    require(!ok(frame(1).drop("source_present"), 0), "missing key");
    require(!ok(frame(1).set("extra", "1"), 0), "extra key");
    require(!ok(frame(1).repeat("index", "0"), 0), "duplicate key");
    require(!ok(head("READY", 1, 2).repeat("session", "1"), 0), "duplicate common key");
    require(!ok(frame(1).drop("version"), 0), "no version");
    require(!ok(frame(1).set("version", "2"), 0), "version 2");
    require(!ok(head("HURRY", 1, 2), 0), "unknown type");
    require(!ok(head("ready", 1, 2), 0), "type is case sensitive");
    require(!ok(frame(1).set("type", "5"), 0), "type not a string");

    // session 0
    for (const char *t : {"IMAGE", "SYNC", "FRAME", "RETIRE", "CONFIG"}) {
      Raw r = std::string(t) == "IMAGE" ? image() : std::string(t) == "FRAME" ? frame() : std::string(t) == "RETIRE" ? retire() : std::string(t) == "CONFIG" ? config() : head(t, 1, 2);
      r.set("session", "0");
      require(!ok(r, std::string(t) == "IMAGE" ? 1 : std::string(t) == "SYNC" ? 2 : 0), std::string("session 0 refused on ") + t);
    }
    require(!ok(head("READY", 0, 0), 0), "READY with session 0");
    require(ok(hello(), 0), "HELLO with session 0");
    require(!ok(hello().set("session", "1"), 0) && !ok(hello().set("generation", "1"), 0), "HELLO with nonzero ids");
    require(ok(end().set("session", "0").set("generation", "0"), 0) && ok(error(), 0), "END and ERROR with 0/0");

    // UUIDs
    require(!ok(hello().set("device_uuid", q("00112233445566778899AABBCCDDEEFF")), 0), "uppercase UUID");
    require(!ok(hello().set("device_uuid", q(kDev.substr(1))), 0), "31-character UUID");
    require(!ok(hello().set("driver_uuid", q("0011223344556677889900aabbccddeg")), 0), "non-hex UUID");
    require(!ok(config().set("device_uuid", q(kDev + "0")), 0), "33-character UUID");

    // reasons and lists
    require(ok(end().set("reason", q(std::string(256, 'x'))), 0), "256-byte reason");
    require(!ok(end().set("reason", q(std::string(257, 'x'))), 0), "257-byte reason");
    require(!ok(error().set("reason", q(std::string(257, 'x'))), 0), "257-byte ERROR reason");
    require(!ok(end().set("reason", "5"), 0), "reason not a string");
    {
      std::string l65 = "[", l64 = "[";
      for (int k = 0; k < 65; k++) l65 += (k ? ",0" : "0");
      for (int k = 0; k < 64; k++) l64 += (k ? ",0" : "0");
      require(!ok(hello().set("formats", l65 + "]"), 0), "65-entry list");
      require(ok(hello().set("color_spaces", l64 + "]"), 0), "64-entry list");
    }
    require(!ok(hello().set("formats", "[2147483648]"), 0), "2147483648 in a list");
    require(ok(hello().set("formats", "[-1,2147483647,-2147483648]"), 0, &p) && p.formats[0] == -1 && p.formats[2] == -2147483647 - 1,
            "i32 limits in a list");
    require(!ok(hello().set("formats", "[-2147483649]"), 0), "-2147483649 in a list");
    require(!ok(hello().set("formats", "[1.5]"), 0) && !ok(hello().set("formats", "[\"44\"]"), 0), "non-integers in a list");
    require(!ok(hello().set("formats", "44"), 0), "a list that is not an array");
    require(!ok(error("0"), 0) && !ok(error("6"), 0), "error codes 0 and 6");

    // CONFIG constants and ranges
    require(!ok(config().set("tiling", q("LINEAR")), 0), "LINEAR");
    require(!ok(config().set("image_count", "2"), 0), "image_count 2");
    require(!ok(config().set("dedicated", "false"), 0), "dedicated false");
    require(!ok(config().set("dedicated", q("true")), 0), "dedicated \"true\"");
    require(!ok(config().set("depth", "1.0"), 0), "depth 1.0");
    require(!ok(config().set("image_type", "2"), 0), "image_type as a number");
    require(!ok(config().set("semaphore_type", q("BINARY")), 0), "BINARY semaphore");
    require(!ok(config().set("external_family", q("FOREIGN")), 0), "FOREIGN family");
    require(!ok(config().set("released_initial", "1"), 0), "released_initial 1");
    require(!ok(config().set("format", "50"), 0), "format 50");
    require(ok(config().set("format", "37"), 0, &p) && p.config.format == 37, "format 37");
    require(!ok(config().set("color_space", "1"), 0), "color_space 1");
    require(!ok(config().set("width", "0"), 0), "width 0");
    require(!ok(config().set("width", "7681"), 0), "width 7681");
    require(!ok(config().set("height", "4321"), 0), "height 4321");
    require(ok(config().set("width", "7680").set("height", "4320"), 0), "7680x4320");
    require(!ok(config().set("usage", "4294967296"), 0), "usage above u32");

    // descriptors, indexes, frame values
    require(!ok(image(), 0) && !ok(image(), 2), "IMAGE with 0 or 2 descriptors");
    require(!ok(head("SYNC", 1, 2), 1) && !ok(head("SYNC", 1, 2), 3), "SYNC with 1 or 3 descriptors");
    require(!ok(frame(), 1), "FRAME with a descriptor");
    require(!ok(frame(3).set("ready_value", "2"), 0), "FRAME with ready != sequence");
    require(!ok(frame(3).set("release_value", "4"), 0), "FRAME with release != sequence");
    require(!ok(frame(0), 0), "FRAME sequence 0");
    require(!ok(frame().set("index", "3"), 0) && !ok(image(3), 1), "index 3");

    // shape of the bytes
    {
      std::string big = end().text();
      big.insert(big.size() - 1, std::string(kMaxPacket, ' '));
      require(big.size() > kMaxPacket && !ok(big, 0), "a packet over 16 KiB");
      require(!ok(end().text() + "x", 0), "trailing garbage");
      require(!ok("[1,2]", 0) && !ok("5", 0) && !ok("", 0) && !ok("{", 0), "not an object");
      require(ok(end().text() + " \n", 0), "trailing whitespace");
    }

    // the encoders read back with exactly their keys
    const Ids ids{7, 9};
    {
      const std::string h = encodeHello(kDev, kDrv, {kFormatBgra8, kFormatRgba8}, {kColorSpaceSrgbNonlinear});
      require(ok(h, 0, &p) && p.type == Type::Hello && p.formats == std::vector<int32_t>({44, 37}), "encodeHello parses");
      require(keysIn(h) == sorted({"version", "type", "session", "generation", "device_uuid", "driver_uuid", "formats", "color_spaces"}),
              "HELLO keys");
      const std::string r = encodeReady(ids);
      require(ok(r, 0, &p) && p.type == Type::Ready && p.ids == ids, "encodeReady parses");
      require(keysIn(r) == sorted({"version", "type", "session", "generation"}), "READY keys");
      const std::string rd = encodeRetired(ids, 18446744073709551615ull);
      require(ok(rd, 0, &p) && p.type == Type::Retired && p.lastSequence == 18446744073709551615ull, "encodeRetired parses");
      require(keysIn(rd) == sorted({"version", "type", "session", "generation", "last_sequence"}), "RETIRED keys");
      const std::string e = encodeEnd(ids, "the viewer is closing");
      require(ok(e, 0, &p) && p.type == Type::End && p.reason == "the viewer is closing", "encodeEnd parses");
      require(keysIn(e) == sorted({"version", "type", "session", "generation", "reason"}), "END keys");
      const std::string er = encodeError({}, ErrorCode::Import, "import \"failed\"\\\n\xc3\xa9" + std::string(400, 'y'));
      require(ok(er, 0, &p) && p.type == Type::Error && p.code == 4 && p.reason.size() == 256 && p.reason.find('\n') == std::string::npos,
              "encodeError parses, cut to 256 printable bytes");
      require(p.reason.compare(0, 16, "import \"failed\"\\") == 0, "quotes and backslashes survive");
      require(keysIn(er) == sorted({"version", "type", "session", "generation", "code", "reason"}), "ERROR keys");
    }
    // the producer's types encode and read back too (the bench producer and the source tests use them)
    {
      Packet c;
      c.type = Type::Config, c.ids = ids, c.config = {kDev, kDrv, 3840, 2160, kUsageProduction, kFormatRgba8, 0};
      const std::string t = encode(c);
      require(ok(t, 0, &p) && p.config.width == 3840 && p.config.format == 37 && p.config.usage == 0x17, "encode CONFIG");
      require(keysIn(t).size() == 4 + 25, "CONFIG has 29 keys");
      Packet f;
      f.type = Type::Frame, f.ids = ids, f.frame = {2, 18446744073709551615ull, 3, 3, 3};
      require(ok(encode(f), 0, &p) && p.frame.index == 2 && p.frame.sourcePresent == 18446744073709551615ull, "encode FRAME");
      Packet i;
      i.type = Type::Image, i.ids = ids, i.image = {1, 33554432, 7};
      require(ok(encode(i), 1, &p) && p.image.allocationSize == 33554432, "encode IMAGE");
    }

    // asciiReason and uuidHex
    require(asciiReason("caf\xc3\xa9 \x01ok\x7f") == "caf ok", "asciiReason strips non-ASCII and control bytes");
    require(asciiReason(std::string(300, 'z')).size() == 256, "asciiReason cuts to 256");
    {
      uint8_t b[16];
      for (int k = 0; k < 16; k++) b[k] = (uint8_t)(k * 17);
      require(uuidHex(b) == kDev, "uuidHex");
    }
    require(fdsFor(Type::Image) == 1 && fdsFor(Type::Sync) == 2 && fdsFor(Type::Frame) == 0 && fdsFor(Type::Hello) == 0, "fdsFor");

    std::printf("PASS forge sink wire (%d checks)\n", checks);
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAIL: %s\n", e.what());
    return 1;
  }
}
