#pragma once
/* guesthouse_frames.h — the messages of Guesthouse's frame socket, as bytes.

   Guesthouse runs Rodolfo's Windows VM with GPU-PV on the RTX 4090; its daemon hands the guest's screen to a viewer over a
   SOCK_SEQPACKET unix socket in the machine's run folder: one message a packet, little-endian, each starting with "GHFR", the
   protocol's version and the kind. A Ring brings one file descriptor for each slot (SCM_RIGHTS), and a slot is the viewer's
   from its Frame until its Release. `mirror.sock` is the same protocol for a second viewer that only watches: it shares the
   frames of the machine's own window, or has them alone, holds one slot at most and is never waited for. That is the socket
   src/guesthouse_mirror.h reads, for the monitor's card to show the VM in 3D. The protocol is Guesthouse's
   (linux/frame-socket, shared/frames/src/message.rs and docs/frame-socket.md there); this is version 2.

   Pure: no sockets, no Vulkan. tools/test_guesthouse_frames.cpp walks it, with bytes Guesthouse's own encoder wrote. */
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace ghframes {

constexpr uint16_t Version = 2;
constexpr size_t HeaderBytes = 8;
constexpr size_t MaxPacket = 2048;   /* larger than any message */
constexpr uint32_t MaxSlots = 16;
constexpr size_t MaxFormats = 64;
constexpr uint64_t Linear = 0;

constexpr uint32_t fourcc(char a, char b, char c, char d) {
  return uint32_t(uint8_t(a)) | uint32_t(uint8_t(b)) << 8 | uint32_t(uint8_t(c)) << 16 | uint32_t(uint8_t(d)) << 24;
}
constexpr uint32_t XR24 = fourcc('X', 'R', '2', '4');   /* BGRX in memory: what an SDR Windows desktop is, and every viewer takes */
constexpr uint32_t AR24 = fourcc('A', 'R', '2', '4');
constexpr uint32_t XB30 = fourcc('X', 'B', '3', '0');   /* 10 bits a colour: a Windows HDR desktop */

enum Kind : uint16_t {
  KindHello = 1,
  KindRing = 2,
  KindFrame = 3,
  KindRelease = 4,
  KindLight = 5,
  KindCursorWanted = 6,
  KindCursorShape = 7,
  KindCursorMove = 8,
  KindSyncWanted = 9,
  KindRingSync = 10,
  KindFrameSync = 11,
};

struct Format {
  uint32_t fourcc = 0;
  uint64_t modifier = 0;
};

/* How the picture's numbers turn into colour, in H.273 code points */
struct Colour {
  uint8_t primaries = 0, transfer = 0, matrix = 0;
  bool fullRange = false;
};

/* Where a picture is in its slot and what it is. The numbers can come from the guest */
struct Descriptor {
  uint32_t width = 0, height = 0, stride = 0;
  uint64_t offset = 0;
  Format format;
  Colour colour;

  /* inside a slot of `size` bytes, with rows at least four bytes a pixel wide; as Guesthouse's Descriptor::fits */
  bool fits(uint64_t size) const {
    const uint64_t rows = uint64_t(stride) * height;   /* 32 x 32 bits: cannot wrap 64 */
    if (width == 0 || height == 0 || width > 0x7fffffffu || height > 0x7fffffffu) return false;
    if (uint64_t(width) * 4 > stride) return false;
    if (offset > UINT64_MAX - rows) return false;
    return rows + offset <= size;
  }
};

struct Hello {
  std::vector<Format> formats;
  uint32_t refreshMillihertz = 0;   /* 0 = not known */
  uint32_t peakNits = 0;            /* 0 = not known */
  bool wantsMemory = false;         /* slots as sealed files in memory, for a screen on another card than the VM's */
};
struct Ring {
  uint32_t generation = 0, slots = 0;
  uint64_t size = 0;   /* bytes in each slot */
};
struct Frame {
  uint32_t generation = 0, slot = 0;
  uint64_t sequence = 0;
  Descriptor descriptor;
};
struct Release {
  uint32_t generation = 0, slot = 0;
};
struct Mastering {
  uint16_t chromaticity[8] = {};
  uint16_t maxNits = 0, min = 0, maxContentNits = 0, maxFrameAverageNits = 0;
};
/* only just before an HDR frame */
struct Light {
  uint32_t generation = 0, slot = 0, sdrWhiteNits = 0;
  bool hasMastering = false;
  Mastering mastering;
};
/* comes with one descriptor: a sealed file of BGRA pixels with straight alpha, `size` bytes long */
struct CursorShape {
  uint32_t shape = 0, width = 0, height = 0, pitch = 0, hotX = 0, hotY = 0, size = 0;
  bool fits() const {
    const uint64_t row = uint64_t(width) * 4, rows = uint64_t(pitch) * height;
    return width > 0 && height > 0 && row <= pitch && rows <= size;
  }
};
struct CursorMove {
  int32_t x = 0, y = 0;   /* the picture's top left corner, in the frame's pixels: it can be partly off the screen */
  bool visible = false;
  uint32_t sdrWhiteNits = 0;
};

enum class Error { None, NotOurs, OtherVersion, UnknownKind, Malformed };

inline const char *errorText(Error e) {
  switch (e) {
    case Error::None: return "";
    case Error::NotOurs: return "not a frame message";
    case Error::OtherVersion: return "another protocol version";
    case Error::UnknownKind: return "a message of an unknown kind";
    case Error::Malformed: return "a malformed message";
  }
  return "";
}

/* What a packet held. `kind` says which of the rest is filled in */
struct Message {
  Kind kind = KindHello;
  uint16_t version = 0;   /* also set when the error is OtherVersion, to say which */
  Hello hello;
  Ring ring;
  Frame frame;
  Release release;
  Light light;
  CursorShape cursorShape;
  CursorMove cursorMove;
};

namespace detail {

struct Writer {
  std::vector<uint8_t> bytes;
  void u8(uint8_t v) { bytes.push_back(v); }
  void u16(uint16_t v) { for (int i = 0; i < 2; ++i) bytes.push_back(uint8_t(v >> (8 * i))); }
  void u32(uint32_t v) { for (int i = 0; i < 4; ++i) bytes.push_back(uint8_t(v >> (8 * i))); }
  void u64(uint64_t v) { for (int i = 0; i < 8; ++i) bytes.push_back(uint8_t(v >> (8 * i))); }
  void head(Kind kind) {
    bytes.insert(bytes.end(), {'G', 'H', 'F', 'R'});
    u16(Version);
    u16(kind);
  }
  void format(const Format &f) { u32(f.fourcc), u64(f.modifier); }
};

struct Reader {
  const uint8_t *at;
  size_t left;
  bool ok = true;
  uint64_t take(int n) {
    if (!ok || left < size_t(n)) return ok = false, 0;
    uint64_t v = 0;
    for (int i = 0; i < n; ++i) v |= uint64_t(at[i]) << (8 * i);
    at += n, left -= size_t(n);
    return v;
  }
  uint8_t u8() { return uint8_t(take(1)); }
  uint16_t u16() { return uint16_t(take(2)); }
  uint32_t u32() { return uint32_t(take(4)); }
  uint64_t u64() { return take(8); }
  Format format() {
    Format f;
    f.fourcc = u32(), f.modifier = u64();
    return f;
  }
};

}  // namespace detail

/* What a viewer sends */
inline std::vector<uint8_t> encodeHello(const Hello &h) {
  detail::Writer w;
  w.head(KindHello);
  w.u32(h.refreshMillihertz);
  w.u32(h.peakNits);
  const size_t n = h.formats.size() < MaxFormats ? h.formats.size() : MaxFormats;
  w.u16(uint16_t(n));
  for (size_t i = 0; i < n; ++i) w.format(h.formats[i]);
  w.u8(h.wantsMemory ? 1 : 0);
  return w.bytes;
}
inline std::vector<uint8_t> encodeRelease(const Release &r) {
  detail::Writer w;
  w.head(KindRelease);
  w.u32(r.generation), w.u32(r.slot);
  return w.bytes;
}
inline std::vector<uint8_t> encodeCursorWanted() {
  detail::Writer w;
  w.head(KindCursorWanted);
  return w.bytes;
}

/* What the daemon sends, for a writer of the tests' own */
inline std::vector<uint8_t> encodeRing(const Ring &r) {
  detail::Writer w;
  w.head(KindRing);
  w.u32(r.generation), w.u32(r.slots), w.u64(r.size);
  return w.bytes;
}
inline std::vector<uint8_t> encodeFrame(const Frame &f) {
  detail::Writer w;
  w.head(KindFrame);
  const Descriptor &d = f.descriptor;
  w.u32(f.generation), w.u32(f.slot), w.u64(f.sequence);
  w.u32(d.width), w.u32(d.height), w.u32(d.stride), w.u64(d.offset);
  w.format(d.format);
  w.u8(d.colour.primaries), w.u8(d.colour.transfer), w.u8(d.colour.matrix), w.u8(d.colour.fullRange ? 1 : 0);
  return w.bytes;
}
inline std::vector<uint8_t> encodeCursorShape(const CursorShape &s) {
  detail::Writer w;
  w.head(KindCursorShape);
  for (uint32_t v : {s.shape, s.width, s.height, s.pitch, s.hotX, s.hotY, s.size}) w.u32(v);
  return w.bytes;
}
inline std::vector<uint8_t> encodeCursorMove(const CursorMove &m) {
  detail::Writer w;
  w.head(KindCursorMove);
  w.u32(uint32_t(m.x)), w.u32(uint32_t(m.y)), w.u8(m.visible ? 1 : 0), w.u32(m.sdrWhiteNits);
  return w.bytes;
}

/* One packet. Every kind is read, the viewer's own too, so a test can read what this side wrote */
inline Error decode(const uint8_t *bytes, size_t n, Message *out) {
  *out = Message{};
  if (n < 4 || std::memcmp(bytes, "GHFR", 4) != 0) return Error::NotOurs;
  detail::Reader r{bytes + 4, n - 4};
  out->version = r.u16();
  if (!r.ok) return Error::Malformed;
  if (out->version != Version) return Error::OtherVersion;
  const uint16_t kind = r.u16();
  if (!r.ok) return Error::Malformed;
  out->kind = Kind(kind);
  switch (kind) {
    case KindHello: {
      Hello &h = out->hello;
      h.refreshMillihertz = r.u32(), h.peakNits = r.u32();
      const size_t count = r.u16();
      if (count > MaxFormats) return Error::Malformed;
      for (size_t i = 0; i < count && r.ok; ++i) h.formats.push_back(r.format());
      const uint8_t memory = r.u8();
      if (memory > 1) return Error::Malformed;
      h.wantsMemory = memory == 1;
      break;
    }
    case KindRing: {
      Ring &g = out->ring;
      g.generation = r.u32(), g.slots = r.u32(), g.size = r.u64();
      if (r.ok && (g.slots == 0 || g.slots > MaxSlots)) return Error::Malformed;
      break;
    }
    case KindFrame: {
      Frame &f = out->frame;
      Descriptor &d = f.descriptor;
      f.generation = r.u32(), f.slot = r.u32(), f.sequence = r.u64();
      d.width = r.u32(), d.height = r.u32(), d.stride = r.u32(), d.offset = r.u64();
      d.format = r.format();
      d.colour.primaries = r.u8(), d.colour.transfer = r.u8(), d.colour.matrix = r.u8(), d.colour.fullRange = r.u8() != 0;
      break;
    }
    case KindRelease: out->release.generation = r.u32(), out->release.slot = r.u32(); break;
    case KindLight: {
      Light &l = out->light;
      l.generation = r.u32(), l.slot = r.u32(), l.sdrWhiteNits = r.u32();
      l.hasMastering = r.u8() != 0;
      for (uint16_t &c : l.mastering.chromaticity) c = r.u16();
      l.mastering.maxNits = r.u16(), l.mastering.min = r.u16();
      l.mastering.maxContentNits = r.u16(), l.mastering.maxFrameAverageNits = r.u16();
      break;
    }
    case KindCursorWanted:
    case KindSyncWanted: break;
    case KindCursorShape: {
      CursorShape &s = out->cursorShape;
      s.shape = r.u32(), s.width = r.u32(), s.height = r.u32(), s.pitch = r.u32();
      s.hotX = r.u32(), s.hotY = r.u32(), s.size = r.u32();
      break;
    }
    case KindCursorMove: {
      CursorMove &m = out->cursorMove;
      m.x = int32_t(r.u32()), m.y = int32_t(r.u32()), m.visible = r.u8() != 0, m.sdrWhiteNits = r.u32();
      break;
    }
    case KindRingSync: r.u32(); break;
    case KindFrameSync: r.u32(), r.u32(), r.u64(), r.u64(); break;
    default: return Error::UnknownKind;
  }
  if (!r.ok || r.left != 0) return Error::Malformed;
  return Error::None;
}

}  // namespace ghframes
