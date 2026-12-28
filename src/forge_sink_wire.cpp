/* forge_sink_wire.cpp — see forge_sink_wire.h.

   Written from Neural Forge's published finished-frame protocol v1 (docs/FINISHED_FRAME_CONSUMER_DESIGN.md); no Neural Forge
   code is used. */
#include "forge_sink_wire.h"

#include "json_mini.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace forgesink {

namespace {

const char *const kTypeNames[] = {"HELLO", "CONFIG", "IMAGE", "SYNC", "READY", "FRAME", "RETIRE", "RETIRED", "END", "ERROR"};

bool fail(std::string &why, const std::string &what) {
  why = what;
  return false;
}

// An exact unsigned JSON integer: digits only, no leading zero except "0" itself, at most 20 digits, no overflow.
bool exactU64(const json::Value &v, uint64_t &out) {
  if (v.kind != json::Value::Number) return false;
  const std::string &s = v.s;
  if (s.empty() || s.size() > 20) return false;
  if (s.size() > 1 && s[0] == '0') return false;
  uint64_t n = 0;
  for (const char c : s) {
    if (c < '0' || c > '9') return false;
    const uint64_t d = (uint64_t)(c - '0');
    if (n > (UINT64_MAX - d) / 10) return false;
    n = n * 10 + d;
  }
  out = n;
  return true;
}

// An exact signed 32-bit JSON integer: one optional leading '-', then what exactU64 takes, within the i32 range.
bool exactI32(const json::Value &v, int32_t &out) {
  if (v.kind != json::Value::Number) return false;
  json::Value digits = v;
  const bool negative = !v.s.empty() && v.s[0] == '-';
  if (negative) digits.s = v.s.substr(1);
  uint64_t n = 0;
  if (!exactU64(digits, n)) return false;
  if (negative ? n > 2147483648ull : n > 2147483647ull) return false;
  out = negative ? (int32_t)(-(int64_t)n) : (int32_t)n;
  return true;
}

bool exactU32(const json::Value &v, uint32_t &out) {
  uint64_t n = 0;
  if (!exactU64(v, n) || n > UINT32_MAX) return false;
  out = (uint32_t)n;
  return true;
}

bool lowerHex32(const std::string &s) {
  if (s.size() != 32) return false;
  for (const char c : s)
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  return true;
}

// The fields of one object, looked up by name; the caller has already checked the key set.
struct Fields {
  const json::Value &o;
  std::string &why;
  const json::Value &at(const char *key) const { return *o.get(key); }
  bool u64(const char *key, uint64_t &out) const {
    return exactU64(at(key), out) || fail(why, std::string(key) + " is not an exact unsigned integer");
  }
  bool u32(const char *key, uint32_t &out) const {
    return exactU32(at(key), out) || fail(why, std::string(key) + " is not an exact 32-bit unsigned integer");
  }
  bool i32(const char *key, int32_t &out) const {
    return exactI32(at(key), out) || fail(why, std::string(key) + " is not an exact 32-bit integer");
  }
  bool text(const char *key, std::string &out) const {
    const json::Value &v = at(key);
    if (v.kind != json::Value::String) return fail(why, std::string(key) + " is not a string");
    out = v.s;
    return true;
  }
  bool uuid(const char *key, std::string &out) const {
    if (!text(key, out)) return false;
    return lowerHex32(out) || fail(why, std::string(key) + " is not 32 lowercase hex digits");
  }
  bool reason(std::string &out) const {
    if (!text("reason", out)) return false;
    return out.size() <= kMaxReason || fail(why, "reason exceeds 256 bytes");
  }
  bool list(const char *key, std::vector<int32_t> &out) const {
    const json::Value &v = at(key);
    if (v.kind != json::Value::Array) return fail(why, std::string(key) + " is not an array");
    if (v.items.size() > kMaxList) return fail(why, std::string(key) + " exceeds 64 entries");
    out.clear();
    for (const json::Value &item : v.items) {
      int32_t n = 0;
      if (!exactI32(item, n)) return fail(why, std::string(key) + " holds a value that is not an exact 32-bit integer");
      out.push_back(n);
    }
    return true;
  }
};

// The keys every packet has, then the type's own.
std::vector<const char *> keysOf(Type t) {
  std::vector<const char *> keys = {"version", "type", "session", "generation"};
  auto add = [&](std::initializer_list<const char *> more) { keys.insert(keys.end(), more); };
  switch (t) {
    case Type::Hello: add({"device_uuid", "driver_uuid", "formats", "color_spaces"}); break;
    case Type::Config:
      add({"device_uuid", "driver_uuid", "width", "height", "format", "color_space", "image_count", "image_type", "depth",
           "mip_levels", "array_layers", "samples", "tiling", "usage", "flags", "sharing", "memory_handle", "dedicated",
           "bind_offset", "external_layout", "external_family", "semaphore_handle", "semaphore_type", "ready_initial",
           "released_initial"});
      break;
    case Type::Image: add({"index", "allocation_size", "memory_type_index"}); break;
    case Type::Frame: add({"index", "source_present", "sequence", "ready_value", "release_value"}); break;
    case Type::Retire:
    case Type::Retired: add({"last_sequence"}); break;
    case Type::End: add({"reason"}); break;
    case Type::Error: add({"code", "reason"}); break;
    case Type::Sync:
    case Type::Ready: break;
  }
  return keys;
}

bool exactKeys(const json::Value &o, Type t, std::string &why) {
  const std::vector<const char *> want = keysOf(t);
  for (size_t i = 0; i < o.fields.size(); i++) {
    const std::string &k = o.fields[i].first;
    for (size_t j = 0; j < i; j++)
      if (o.fields[j].first == k) return fail(why, "duplicate key " + asciiReason(k));
    bool known = false;
    for (const char *w : want) known = known || k == w;
    if (!known) return fail(why, "unexpected key " + asciiReason(k));
  }
  // no duplicates and nothing unknown: the counts match only when nothing is missing
  if (o.fields.size() != want.size()) {
    for (const char *w : want)
      if (!o.get(w)) return fail(why, std::string("missing key ") + w);
  }
  return true;
}

// The literal constants of the v1 image tuple, checked by kind and value.
struct Constant {
  const char *key;
  enum { Number, Text, Bool } kind;
  uint64_t number;
  const char *text;
};
const Constant kConstants[] = {
    {"image_count", Constant::Number, 3, nullptr},       {"image_type", Constant::Text, 0, "2D"},
    {"depth", Constant::Number, 1, nullptr},             {"mip_levels", Constant::Number, 1, nullptr},
    {"array_layers", Constant::Number, 1, nullptr},      {"samples", Constant::Number, 1, nullptr},
    {"tiling", Constant::Text, 0, "OPTIMAL"},            {"flags", Constant::Number, 0, nullptr},
    {"sharing", Constant::Text, 0, "EXCLUSIVE"},         {"memory_handle", Constant::Text, 0, "OPAQUE_FD"},
    {"dedicated", Constant::Bool, 1, nullptr},           {"bind_offset", Constant::Number, 0, nullptr},
    {"external_layout", Constant::Text, 0, "GENERAL"},   {"external_family", Constant::Text, 0, "EXTERNAL"},
    {"semaphore_handle", Constant::Text, 0, "OPAQUE_FD"}, {"semaphore_type", Constant::Text, 0, "TIMELINE"},
    {"ready_initial", Constant::Number, 0, nullptr},     {"released_initial", Constant::Number, 0, nullptr},
};

bool constantsHold(const json::Value &o, std::string &why) {
  for (const Constant &c : kConstants) {
    const json::Value &v = *o.get(c.key);
    bool ok = false;
    uint64_t n = 0;
    switch (c.kind) {
      case Constant::Number: ok = exactU64(v, n) && n == c.number; break;
      case Constant::Text: ok = v.kind == json::Value::String && v.s == c.text; break;
      case Constant::Bool: ok = v.kind == json::Value::Bool && v.b == (c.number != 0); break;
    }
    if (!ok) return fail(why, std::string(c.key) + " is not the v1 constant");
  }
  return true;
}

void quote(const std::string &s, std::string &out) {
  out += '"';
  for (const char c : s) {
    if (c == '"' || c == '\\') {
      out += '\\', out += c;
    } else if ((unsigned char)c < 0x20) {
      char b[8];
      std::snprintf(b, sizeof b, "\\u%04x", (unsigned)(unsigned char)c);
      out += b;
    } else {
      out += c;
    }
  }
  out += '"';
}

struct Writer {
  std::string out;
  Writer(Type t, Ids ids) {
    out = "{\"version\":1,\"type\":";
    quote(typeName(t), out);
    num("session", ids.session);
    num("generation", ids.generation);
  }
  void key(const char *k) {
    out += ',';
    quote(k, out);
    out += ':';
  }
  void num(const char *k, uint64_t v) {
    key(k);
    out += std::to_string(v);
  }
  void sint(const char *k, int64_t v) {
    key(k);
    out += std::to_string(v);
  }
  void str(const char *k, const std::string &v) {
    key(k);
    quote(v, out);
  }
  void boolean(const char *k, bool v) {
    key(k);
    out += v ? "true" : "false";
  }
  void list(const char *k, const std::vector<int32_t> &v) {
    key(k);
    out += '[';
    for (size_t i = 0; i < v.size(); i++) out += (i ? "," : "") + std::to_string(v[i]);
    out += ']';
  }
  std::string done() { return out + '}'; }
};

}  // namespace

const char *typeName(Type t) { return kTypeNames[(int)t]; }

size_t fdsFor(Type t) {
  switch (t) {
    case Type::Image: return 1;
    case Type::Sync: return 2;
    default: return 0;
  }
}

bool parse(const char *bytes, size_t n, size_t fdCount, Packet &out, std::string &why) {
  if (n > kMaxPacket) return fail(why, "packet exceeds 16 KiB");
  json::Value o;
  std::string err;
  if (!json::parse(std::string(bytes, n), o, &err)) return fail(why, "not JSON: " + asciiReason(err));
  if (!o.isObject()) return fail(why, "the packet is not a JSON object");
  const json::Value *type = o.get("type");
  if (!type || type->kind != json::Value::String) return fail(why, "type is missing or not a string");
  int found = -1;
  for (int i = 0; i < 10; i++)
    if (type->s == kTypeNames[i]) found = i;
  if (found < 0) return fail(why, "unknown type " + asciiReason(type->s));
  Packet p;
  p.type = (Type)found;
  if (!exactKeys(o, p.type, why)) return false;
  Fields f{o, why};
  uint64_t version = 0;
  if (!f.u64("version", version)) return false;
  if (version != 1) return fail(why, "version is not 1");
  if (!f.u64("session", p.ids.session) || !f.u64("generation", p.ids.generation)) return false;
  if (p.ids.session == 0 && p.type != Type::Hello && p.type != Type::End && p.type != Type::Error)
    return fail(why, std::string(typeName(p.type)) + " with session 0");
  switch (p.type) {
    case Type::Hello:
      if (p.ids.session != 0 || p.ids.generation != 0) return fail(why, "HELLO uses session and generation 0");
      if (!f.uuid("device_uuid", p.helloDevice) || !f.uuid("driver_uuid", p.helloDriver)) return false;
      if (!f.list("formats", p.formats) || !f.list("color_spaces", p.colorSpaces)) return false;
      break;
    case Type::Config: {
      if (!constantsHold(o, why)) return false;
      Config &c = p.config;
      if (!f.uuid("device_uuid", c.deviceUuid) || !f.uuid("driver_uuid", c.driverUuid)) return false;
      if (!f.u32("width", c.width) || !f.u32("height", c.height) || !f.u32("usage", c.usage)) return false;
      if (!f.i32("format", c.format) || !f.i32("color_space", c.colorSpace)) return false;
      if (c.width < 1 || c.width > kMaxWidth || c.height < 1 || c.height > kMaxHeight) return fail(why, "extent out of range");
      if (c.format != kFormatBgra8 && c.format != kFormatRgba8) return fail(why, "format is not B8G8R8A8_UNORM or R8G8B8A8_UNORM");
      if (c.colorSpace != kColorSpaceSrgbNonlinear) return fail(why, "color_space is not SRGB_NONLINEAR");
      break;
    }
    case Type::Image:
      if (!f.u32("index", p.image.index) || !f.u64("allocation_size", p.image.allocationSize) ||
          !f.u32("memory_type_index", p.image.memoryTypeIndex))
        return false;
      if (p.image.index >= kImages) return fail(why, "image index out of range");
      break;
    case Type::Frame: {
      FrameInfo &fr = p.frame;
      if (!f.u32("index", fr.index) || !f.u64("source_present", fr.sourcePresent) || !f.u64("sequence", fr.sequence) ||
          !f.u64("ready_value", fr.readyValue) || !f.u64("release_value", fr.releaseValue))
        return false;
      if (fr.index >= kImages) return fail(why, "frame index out of range");
      if (fr.sequence == 0) return fail(why, "frame sequence 0");
      if (fr.readyValue != fr.sequence || fr.releaseValue != fr.sequence) return fail(why, "ready_value and release_value are not the sequence");
      break;
    }
    case Type::Retire:
    case Type::Retired:
      if (!f.u64("last_sequence", p.lastSequence)) return false;
      break;
    case Type::End:
      if (!f.reason(p.reason)) return false;
      break;
    case Type::Error:
      if (!f.u32("code", p.code) || !f.reason(p.reason)) return false;
      if (p.code < 1 || p.code > 5) return fail(why, "error code out of range");
      break;
    case Type::Sync:
    case Type::Ready: break;
  }
  if (fdCount != fdsFor(p.type)) return fail(why, std::string(typeName(p.type)) + " with the wrong number of descriptors");
  out = std::move(p);
  return true;
}

std::string encode(const Packet &p) {
  Writer w(p.type, p.ids);
  switch (p.type) {
    case Type::Hello:
      w.str("device_uuid", p.helloDevice), w.str("driver_uuid", p.helloDriver);
      w.list("formats", p.formats), w.list("color_spaces", p.colorSpaces);
      break;
    case Type::Config: {
      const Config &c = p.config;
      w.str("device_uuid", c.deviceUuid), w.str("driver_uuid", c.driverUuid);
      w.num("width", c.width), w.num("height", c.height), w.sint("format", c.format), w.sint("color_space", c.colorSpace);
      w.num("usage", c.usage);
      for (const Constant &k : kConstants) {
        if (k.kind == Constant::Number) w.num(k.key, k.number);
        else if (k.kind == Constant::Text) w.str(k.key, k.text);
        else w.boolean(k.key, k.number != 0);
      }
      break;
    }
    case Type::Image:
      w.num("index", p.image.index), w.num("allocation_size", p.image.allocationSize);
      w.num("memory_type_index", p.image.memoryTypeIndex);
      break;
    case Type::Frame:
      w.num("index", p.frame.index), w.num("source_present", p.frame.sourcePresent), w.num("sequence", p.frame.sequence);
      w.num("ready_value", p.frame.readyValue), w.num("release_value", p.frame.releaseValue);
      break;
    case Type::Retire:
    case Type::Retired: w.num("last_sequence", p.lastSequence); break;
    case Type::End: w.str("reason", asciiReason(p.reason)); break;
    case Type::Error:
      w.num("code", p.code);
      w.str("reason", asciiReason(p.reason));
      break;
    case Type::Sync:
    case Type::Ready: break;
  }
  return w.done();
}

std::string encodeHello(const std::string &deviceUuid, const std::string &driverUuid, const std::vector<int32_t> &formats,
                        const std::vector<int32_t> &colorSpaces) {
  Packet p;
  p.type = Type::Hello;
  p.helloDevice = deviceUuid, p.helloDriver = driverUuid, p.formats = formats, p.colorSpaces = colorSpaces;
  return encode(p);
}

std::string encodeReady(Ids ids) {
  Packet p;
  p.type = Type::Ready, p.ids = ids;
  return encode(p);
}

std::string encodeRetired(Ids ids, uint64_t lastSequence) {
  Packet p;
  p.type = Type::Retired, p.ids = ids, p.lastSequence = lastSequence;
  return encode(p);
}

std::string encodeEnd(Ids ids, const std::string &reason) {
  Packet p;
  p.type = Type::End, p.ids = ids, p.reason = reason;
  return encode(p);
}

std::string encodeError(Ids ids, ErrorCode code, const std::string &reason) {
  Packet p;
  p.type = Type::Error, p.ids = ids, p.code = (uint32_t)code, p.reason = reason;
  return encode(p);
}

std::string asciiReason(const std::string &text) {
  std::string out;
  for (const char c : text) {
    if (out.size() >= kMaxReason) break;
    if (c >= 0x20 && c <= 0x7e) out += c;
  }
  return out;
}

std::string uuidHex(const uint8_t bytes[16]) {
  static const char kHex[] = "0123456789abcdef";
  std::string out;
  for (int i = 0; i < 16; i++) out += kHex[bytes[i] >> 4], out += kHex[bytes[i] & 15];
  return out;
}

}  // namespace forgesink
