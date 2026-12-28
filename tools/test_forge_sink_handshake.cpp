// CPU-only check of the finished-frame order rules on the viewer's side (src/forge_sink_handshake.h): the happy path with a
// resize, every order violation, RETIRE before READY, and END/ERROR whatever their ids. No socket, no Vulkan.
//   c++ -std=c++17 -O1 -Wall -Wextra -Isrc tools/test_forge_sink_handshake.cpp src/forge_sink_wire.cpp src/json_mini.cpp -o /tmp/test_forge_sink_handshake && /tmp/test_forge_sink_handshake
// Written from Neural Forge's published finished-frame protocol v1 (docs/FINISHED_FRAME_CONSUMER_DESIGN.md); no Neural Forge
// code is used.
#include "../src/forge_sink_handshake.h"

#include <cstdio>
#include <stdexcept>
#include <string>

using namespace forgesink;
using Kind = Handshake::Step::Kind;

namespace {
int checks = 0;
void require(bool ok, const std::string &message) {
  checks++;
  if (!ok) throw std::runtime_error(message);
}

Packet make(Type t, uint64_t s, uint64_t g) {
  Packet p;
  p.type = t, p.ids = {s, g};
  return p;
}
Packet config(uint64_t s, uint64_t g) { return make(Type::Config, s, g); }
Packet image(uint64_t s, uint64_t g, uint32_t i) {
  Packet p = make(Type::Image, s, g);
  p.image.index = i;
  return p;
}
Packet sync(uint64_t s, uint64_t g) { return make(Type::Sync, s, g); }
Packet frame(uint64_t s, uint64_t g, uint64_t seq) {
  Packet p = make(Type::Frame, s, g);
  p.frame.sequence = p.frame.readyValue = p.frame.releaseValue = seq;
  return p;
}
Packet retire(uint64_t s, uint64_t g, uint64_t last) {
  Packet p = make(Type::Retire, s, g);
  p.lastSequence = last;
  return p;
}

void expect(Handshake &h, const Packet &p, Kind k, const std::string &what) {
  const Handshake::Step s = h.receive(p);
  require(s.kind == k, what + ": got kind " + std::to_string((int)s.kind) + " (" + s.why + ")");
}
void expectFail(Handshake &h, const Packet &p, const std::string &what, ErrorCode code = ErrorCode::Protocol) {
  const Handshake::Step s = h.receive(p);
  require(s.kind == Kind::Fail && s.code == code && !s.why.empty(), what + ": not refused with the right code");
}

// HELLO, CONFIG(s, g), three IMAGEs and SYNC; READY sent.
Handshake readyAt(uint64_t s, uint64_t g) {
  Handshake h;
  h.sentHello();
  expect(h, config(s, g), Kind::Configure, "CONFIG");
  for (uint32_t i = 0; i < 3; i++) expect(h, image(s, g, i), Kind::ImportImage, "IMAGE");
  expect(h, sync(s, g), Kind::ImportSync, "SYNC");
  require(h.sentReady({s, g}), "READY may go");
  return h;
}
}  // namespace

int main() {
  try {
    // happy path with a resize whose CONFIG comes before the viewer's RETIRED
    {
      Handshake h;
      require(h.wireIds() == Ids{}, "0/0 before any CONFIG");
      h.sentHello();
      expect(h, config(1, 2), Kind::Configure, "CONFIG(1,2)");
      require(h.wireIds() == Ids{1, 2} && h.live() && h.liveIds() == Ids{1, 2}, "the live generation");
      require(!h.sentReady({1, 2}), "no READY before the imports");
      for (uint32_t i = 0; i < 3; i++) expect(h, image(1, 2, i), Kind::ImportImage, "IMAGE " + std::to_string(i));
      expect(h, sync(1, 2), Kind::ImportSync, "SYNC");
      require(h.sentReady({1, 2}) && h.liveReady(), "READY");
      require(!h.sentReady({1, 2}), "READY only once");
      for (uint64_t q = 1; q <= 5; q++) expect(h, frame(1, 2, q), Kind::Offer, "FRAME " + std::to_string(q));
      require(h.liveLastSequence() == 5, "last sequence 5");
      const Handshake::Step r = h.receive(retire(1, 2, 5));
      require(r.kind == Kind::Retire && !r.skipReady, "RETIRE 5");
      require(!h.live() && h.retiring() == 1, "generation 2 retiring");
      expect(h, config(1, 3), Kind::Configure, "CONFIG(1,3) before RETIRED(2)");
      for (uint32_t i = 0; i < 3; i++) expect(h, image(1, 3, i), Kind::ImportImage, "IMAGE of generation 3");
      expect(h, sync(1, 3), Kind::ImportSync, "SYNC of generation 3");
      require(h.sentReady({1, 3}), "READY of generation 3");
      expect(h, frame(1, 3, 1), Kind::Offer, "generation 3 starts at sequence 1");
      h.sentRetired({1, 2});
      require(h.retiring() == 0, "RETIRED(2) sent");
      require(h.wireIds() == Ids{1, 3}, "wire ids follow the latest CONFIG");
      expect(h, make(Type::End, 1, 3), Kind::Ended, "END");
      require(h.ended(), "ended");
      expectFail(h, frame(1, 3, 2), "nothing after END");
    }

    // order violations
    {
      Handshake h;
      expectFail(h, config(1, 2), "CONFIG before HELLO");
    }
    {
      Handshake h;
      h.sentHello();
      expectFail(h, make(Type::Hello, 0, 0), "HELLO received");
    }
    {
      Handshake h = readyAt(1, 2);
      expectFail(h, make(Type::Ready, 1, 2), "READY received");
    }
    {
      Handshake h = readyAt(1, 2);
      expectFail(h, make(Type::Retired, 1, 2), "RETIRED received");
    }
    {
      Handshake h;
      h.sentHello();
      expectFail(h, image(1, 2, 0), "IMAGE before CONFIG");
    }
    {
      Handshake h;
      h.sentHello();
      expect(h, config(1, 2), Kind::Configure, "CONFIG");
      expectFail(h, config(1, 3), "CONFIG while a generation is live");
    }
    {
      Handshake h;
      h.sentHello();
      expect(h, config(1, 2), Kind::Configure, "CONFIG");
      expectFail(h, image(1, 2, 1), "IMAGE 1 first");
    }
    {
      Handshake h;
      h.sentHello();
      expect(h, config(1, 2), Kind::Configure, "CONFIG");
      expect(h, image(1, 2, 0), Kind::ImportImage, "IMAGE 0");
      expectFail(h, image(1, 2, 0), "IMAGE 0 twice");
    }
    {
      Handshake h;
      h.sentHello();
      expect(h, config(1, 2), Kind::Configure, "CONFIG");
      expectFail(h, image(1, 3, 0), "IMAGE of another generation");
    }
    {
      Handshake h;
      h.sentHello();
      expect(h, config(1, 2), Kind::Configure, "CONFIG");
      expectFail(h, image(2, 2, 0), "IMAGE of another session");
    }
    {
      Handshake h;
      h.sentHello();
      expect(h, config(1, 2), Kind::Configure, "CONFIG");
      expect(h, image(1, 2, 0), Kind::ImportImage, "IMAGE 0");
      expect(h, image(1, 2, 1), Kind::ImportImage, "IMAGE 1");
      expectFail(h, sync(1, 2), "SYNC after two IMAGEs");
    }
    {
      Handshake h = readyAt(1, 2);
      expectFail(h, sync(1, 2), "a second SYNC");
    }
    {
      Handshake h = readyAt(1, 2);
      expectFail(h, image(1, 2, 0), "IMAGE after SYNC");
    }
    {
      Handshake h;
      h.sentHello();
      expect(h, config(1, 2), Kind::Configure, "CONFIG");
      for (uint32_t i = 0; i < 3; i++) expect(h, image(1, 2, i), Kind::ImportImage, "IMAGE");
      expect(h, sync(1, 2), Kind::ImportSync, "SYNC");
      expectFail(h, frame(1, 2, 1), "FRAME before READY");
    }
    {
      Handshake h = readyAt(1, 2);
      expectFail(h, frame(1, 2, 2), "the first FRAME is sequence 1");
    }
    {
      Handshake h = readyAt(1, 2);
      expect(h, frame(1, 2, 1), Kind::Offer, "FRAME 1");
      expectFail(h, frame(1, 2, 1), "a repeated sequence");
    }
    {
      Handshake h = readyAt(1, 2);
      expect(h, frame(1, 2, 1), Kind::Offer, "FRAME 1");
      expectFail(h, frame(1, 2, 3), "a skipped sequence");
    }
    {
      Handshake h = readyAt(1, 2);
      expect(h, frame(1, 2, 1), Kind::Offer, "FRAME 1");
      expectFail(h, retire(1, 2, 2), "RETIRE with the wrong last sequence");
    }
    {
      Handshake h = readyAt(1, 2);
      expect(h, retire(1, 2, 0), Kind::Retire, "RETIRE 0");
      expectFail(h, frame(1, 2, 1), "FRAME after RETIRE");
    }
    {
      Handshake h;
      h.sentHello();
      expect(h, config(1, 2), Kind::Configure, "CONFIG");
      expectFail(h, retire(1, 2, 0), "RETIRE before SYNC");
    }
    {
      Handshake h = readyAt(1, 2);
      expect(h, retire(1, 2, 0), Kind::Retire, "RETIRE");
      expectFail(h, config(1, 2), "CONFIG that does not raise the generation");
    }
    {
      Handshake h = readyAt(1, 5);
      expect(h, retire(1, 5, 0), Kind::Retire, "RETIRE");
      expectFail(h, config(2, 6), "CONFIG of another session");
    }
    {
      Handshake h = readyAt(1, 5);
      expect(h, retire(1, 5, 0), Kind::Retire, "RETIRE");
      expect(h, config(1, 9), Kind::Configure, "the generation may jump");
    }

    // RETIRE before READY: READY is skipped and a late one is suppressed
    {
      Handshake h;
      h.sentHello();
      expect(h, config(1, 2), Kind::Configure, "CONFIG");
      for (uint32_t i = 0; i < 3; i++) expect(h, image(1, 2, i), Kind::ImportImage, "IMAGE");
      expect(h, sync(1, 2), Kind::ImportSync, "SYNC");
      const Handshake::Step r = h.receive(retire(1, 2, 0));
      require(r.kind == Kind::Retire && r.skipReady, "RETIRE before READY sets skipReady");
      require(!h.sentReady({1, 2}), "the late READY is suppressed");
      h.sentRetired({1, 2});
      require(h.retiring() == 0, "RETIRED(0)");
    }

    // END and ERROR whatever their ids
    {
      Handshake h;
      h.sentHello();
      expect(h, make(Type::End, 1, 5), Kind::Ended, "END(1,5) before any CONFIG");
    }
    {
      Handshake h = readyAt(1, 2);
      expect(h, make(Type::Error, 0, 0), Kind::Ended, "ERROR(0,0) after a CONFIG");
    }
    {
      Handshake h;
      h.sentHello();
      expect(h, make(Type::Error, 9, 9), Kind::Ended, "ERROR with stray ids");
    }

    // a third CONFIG while two generations await RETIRED
    {
      Handshake h = readyAt(1, 2);
      expect(h, retire(1, 2, 0), Kind::Retire, "RETIRE 2");
      expect(h, config(1, 3), Kind::Configure, "CONFIG 3");
      for (uint32_t i = 0; i < 3; i++) expect(h, image(1, 3, i), Kind::ImportImage, "IMAGE 3");
      expect(h, sync(1, 3), Kind::ImportSync, "SYNC 3");
      expect(h, retire(1, 3, 0), Kind::Retire, "RETIRE 3 (READY skipped)");
      require(h.retiring() == 2, "two retiring");
      expectFail(h, config(1, 4), "a third CONFIG with two awaiting RETIRED");
    }
    {
      Handshake h = readyAt(1, 2);
      expect(h, retire(1, 2, 0), Kind::Retire, "RETIRE 2");
      expect(h, config(1, 3), Kind::Configure, "CONFIG 3");
      for (uint32_t i = 0; i < 3; i++) expect(h, image(1, 3, i), Kind::ImportImage, "IMAGE 3");
      expect(h, sync(1, 3), Kind::ImportSync, "SYNC 3");
      expect(h, retire(1, 3, 0), Kind::Retire, "RETIRE 3");
      h.sentRetired({1, 2});
      expect(h, config(1, 4), Kind::Configure, "CONFIG 4 once RETIRED(2) is out");
    }

    std::printf("PASS forge sink handshake (%d checks)\n", checks);
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAIL: %s\n", e.what());
    return 1;
  }
}
