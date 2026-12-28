#pragma once
/* forge_sink_wire.h — (3.5.6) the wire of Neural Forge's finished-frame hand-off to the viewer (protocol v1).

   Neural Forge, with NEURAL_FORGE_SECOND_GPU_SINK set, connects to a listener of ours on an AF_UNIX SOCK_SEQPACKET socket and
   hands each finished frame to the viewer on the monitor's card instead of presenting it there. Every packet is one JSON
   object of at most 16 KiB with at most three SCM_RIGHTS descriptors. This file is only the bytes: `parse` checks one packet
   strictly, in either direction (the viewer's own tests and the bench producer read what it writes), and the encoders build
   the packets. The order rules are in forge_sink_handshake.h, the socket in forge_sink_socket.h, Vulkan in forge_sink_vk.h.

   Strict means: the key set is exact (no missing, extra or repeated key), every integer is an exact JSON integer (no
   fraction, exponent, sign where none belongs, leading zero or quotes), UUIDs are 32 lowercase hex digits, the CONFIG
   constants are checked by kind and value, and the descriptor count matches the type. A refusal fills `why` with a short
   ASCII reason, which the caller sends back in ERROR 1.

   Written from Neural Forge's published finished-frame protocol v1 (docs/FINISHED_FRAME_CONSUMER_DESIGN.md); no Neural Forge
   code is used.

   Test (CPU):
     c++ -std=c++17 -O1 -Wall -Wextra -Isrc tools/test_forge_sink_wire.cpp src/forge_sink_wire.cpp src/json_mini.cpp \
       -o /tmp/test_forge_sink_wire && /tmp/test_forge_sink_wire */
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace forgesink {

constexpr size_t kMaxPacket = 16384;
constexpr size_t kMaxFds = 3;
constexpr size_t kMaxReason = 256;
constexpr size_t kMaxList = 64;
constexpr uint32_t kMaxWidth = 7680;
constexpr uint32_t kMaxHeight = 4320;
constexpr uint32_t kImages = 3;
// VkFormat B8G8R8A8_UNORM and R8G8B8A8_UNORM, VkColorSpaceKHR SRGB_NONLINEAR: the only pair v1 carries.
constexpr int32_t kFormatBgra8 = 44;
constexpr int32_t kFormatRgba8 = 37;
constexpr int32_t kColorSpaceSrgbNonlinear = 0;
// TRANSFER_SRC | TRANSFER_DST | SAMPLED | COLOR_ATTACHMENT, what Neural Forge's pool is made with. The viewer never requires
// this exact value: it checks whatever CONFIG says against its own card, after usageAccepted (forge_sink_vk.h) has made sure
// it is a usage the viewer's copy can read from.
constexpr uint32_t kUsageProduction = 0x17;

enum class Type { Hello, Config, Image, Sync, Ready, Frame, Retire, Retired, End, Error };
enum class ErrorCode : uint32_t { Protocol = 1, Mismatch = 2, Unsupported = 3, Import = 4, Limit = 5 };

struct Ids {
  uint64_t session = 0, generation = 0;
  bool operator==(const Ids &o) const { return session == o.session && generation == o.generation; }
  bool operator!=(const Ids &o) const { return !(*this == o); }
};

struct Config {
  std::string deviceUuid, driverUuid;
  uint32_t width = 0, height = 0, usage = 0;
  int32_t format = 0, colorSpace = 0;
};

struct ImageInfo {
  uint32_t index = 0;
  uint64_t allocationSize = 0;
  uint32_t memoryTypeIndex = 0;
};

struct FrameInfo {
  uint32_t index = 0;
  uint64_t sourcePresent = 0, sequence = 0, readyValue = 0, releaseValue = 0;
};

// One packet of either direction; only the fields of its type are meaningful.
struct Packet {
  Type type = Type::Hello;
  Ids ids;
  Config config;                         // CONFIG
  ImageInfo image;                       // IMAGE
  FrameInfo frame;                       // FRAME
  uint64_t lastSequence = 0;             // RETIRE, RETIRED
  uint32_t code = 0;                     // ERROR
  std::string reason;                    // END, ERROR
  std::string helloDevice, helloDriver;  // HELLO
  std::vector<int32_t> formats, colorSpaces;
};

// "HELLO", "CONFIG", ... as on the wire.
const char *typeName(Type t);
// The exact number of SCM_RIGHTS descriptors a type carries: IMAGE 1, SYNC 2, the rest 0.
size_t fdsFor(Type t);
// One packet's payload plus the number of descriptors that came with it. False, with `why`, when anything is off.
bool parse(const char *bytes, size_t n, size_t fdCount, Packet &out, std::string &why);

// Any packet, as `parse` reads it back (the bench producer and the tests use the producer's types).
std::string encode(const Packet &p);
std::string encodeHello(const std::string &deviceUuid, const std::string &driverUuid, const std::vector<int32_t> &formats,
                        const std::vector<int32_t> &colorSpaces);
std::string encodeReady(Ids ids);
std::string encodeRetired(Ids ids, uint64_t lastSequence);
std::string encodeEnd(Ids ids, const std::string &reason);
std::string encodeError(Ids ids, ErrorCode code, const std::string &reason);

// Printable ASCII only (0x20..0x7e), cut to 256 bytes: what a reason on the wire or in the log may hold.
std::string asciiReason(const std::string &text);
// 16 bytes as 32 lowercase hex digits (deviceUUID and driverUUID on the wire).
std::string uuidHex(const uint8_t bytes[16]);

}  // namespace forgesink
