#pragma once
/* forge_sink_handshake.h — (3.5.6) the order rules of Neural Forge's finished-frame hand-off, on the viewer's side. No I/O.

   One connection: the viewer says HELLO; Neural Forge answers CONFIG (it opens a session and its first generation), three
   IMAGEs with indexes 0, 1, 2, and SYNC; the viewer imports them and says READY; then one FRAME per finished frame, with
   sequences 1, 2, 3, ... A resize is RETIRE(last sequence) and a CONFIG of a higher generation in the same session, which may
   come before the viewer's RETIRED: at most two generations wait for RETIRED, so at most three pools exist at once on the
   wire's side and the viewer keeps at most two retiring. END and ERROR end the session from either side.

   `receive` says what a packet from Neural Forge means (or why it breaks the order, with the error code to send);
   `sentHello`, `sentReady` and `sentRetired` record what the viewer put on the wire. A RETIRE that comes before the viewer's
   READY sets `skipReady`, and the READY for that generation is then never sent.

   END and ERROR are taken whatever their ids: Neural Forge's END right after it connects carries ids it has already raised,
   and a refusal before CONFIG carries 0/0. `wireIds` gives the ids the viewer's own END or ERROR must carry: the latest
   CONFIG's, or 0/0 before any.

   Written from Neural Forge's published finished-frame protocol v1 (docs/FINISHED_FRAME_CONSUMER_DESIGN.md); no Neural Forge
   code is used.

   Test (CPU):
     c++ -std=c++17 -O1 -Wall -Wextra -Isrc tools/test_forge_sink_handshake.cpp src/forge_sink_wire.cpp src/json_mini.cpp \
       -o /tmp/test_forge_sink_handshake && /tmp/test_forge_sink_handshake */
#include <cstdint>
#include <string>
#include <vector>

#include "forge_sink_wire.h"

namespace forgesink {

class Handshake {
 public:
  struct Step {
    enum class Kind { Configure, ImportImage, ImportSync, Offer, Retire, Ended, Fail } kind = Kind::Fail;
    ErrorCode code = ErrorCode::Protocol;
    std::string why;
    bool skipReady = false;  // RETIRE: the generation's READY was not sent and never will be
  };

  void sentHello() { hello_ = true; }

  // True when READY for `ids` may go out now (and it is recorded as sent); false for a generation already retired.
  bool sentReady(Ids ids) {
    if (!live_ || gen_.ids != ids || !gen_.sync || gen_.readySent) return false;
    gen_.readySent = true;
    return true;
  }

  void sentRetired(Ids ids) {
    for (size_t i = 0; i < retiring_.size(); i++)
      if (retiring_[i].ids == ids) {
        retiring_.erase(retiring_.begin() + (long)i);
        return;
      }
  }

  Step receive(const Packet &p) {
    if (ended_) return fail("a packet after the session ended");
    if (!hello_) return fail("a packet before the viewer's HELLO");
    switch (p.type) {
      case Type::Hello:
      case Type::Ready:
      case Type::Retired: return fail(std::string("the viewer sends ") + typeName(p.type) + ", it does not receive it");
      case Type::End:
      case Type::Error: ended_ = true; return step(Step::Kind::Ended);
      case Type::Config: {
        if (live_) return fail("CONFIG while a generation is live");
        if (retiring_.size() >= 2) return fail("CONFIG while two generations await RETIRED");
        if (configs_ && p.ids.session != session_) return fail("CONFIG of another session");
        if (configs_ && p.ids.generation <= lastConfig_.generation) return fail("CONFIG does not raise the generation");
        configs_ = true, session_ = p.ids.session, lastConfig_ = p.ids;
        live_ = true, gen_ = Gen{};
        gen_.ids = p.ids;
        return step(Step::Kind::Configure);
      }
      case Type::Image:
        if (!isLive(p.ids)) return fail("IMAGE for no live generation");
        if (gen_.sync) return fail("IMAGE after SYNC");
        if (p.image.index != (uint32_t)gen_.images) return fail("IMAGE out of order");
        gen_.images++;
        return step(Step::Kind::ImportImage);
      case Type::Sync:
        if (!isLive(p.ids)) return fail("SYNC for no live generation");
        if (gen_.images != (int)kImages) return fail("SYNC before the three IMAGEs");
        if (gen_.sync) return fail("a second SYNC");
        gen_.sync = true;
        return step(Step::Kind::ImportSync);
      case Type::Frame:
        if (!isLive(p.ids)) return fail("FRAME for no live generation");
        if (!gen_.sync || !gen_.readySent) return fail("FRAME before READY");
        if (p.frame.sequence != gen_.lastSeq + 1) return fail("FRAME sequence does not rise by one");
        gen_.lastSeq = p.frame.sequence;
        return step(Step::Kind::Offer);
      case Type::Retire: {
        if (!isLive(p.ids)) return fail("RETIRE for no live generation");
        if (!gen_.sync) return fail("RETIRE before SYNC");
        if (p.lastSequence != gen_.lastSeq) return fail("RETIRE does not carry the last FRAME's sequence");
        Step s = step(Step::Kind::Retire);
        s.skipReady = !gen_.readySent;
        retiring_.push_back(Retiring{gen_.ids, gen_.lastSeq});
        live_ = false, gen_ = Gen{};
        return s;
      }
    }
    return fail("unknown packet");
  }

  bool ended() const { return ended_; }
  bool live() const { return live_; }
  Ids liveIds() const { return live_ ? gen_.ids : Ids{}; }
  bool liveReady() const { return live_ && gen_.readySent; }
  uint64_t liveLastSequence() const { return live_ ? gen_.lastSeq : 0; }
  size_t retiring() const { return retiring_.size(); }
  // The ids the viewer's own END or ERROR carries: the latest CONFIG's, or 0/0 before any.
  Ids wireIds() const { return configs_ ? lastConfig_ : Ids{}; }

 private:
  struct Gen {
    Ids ids;
    int images = 0;
    bool sync = false, readySent = false;
    uint64_t lastSeq = 0;
  };
  struct Retiring {
    Ids ids;
    uint64_t lastSeq = 0;
  };

  bool isLive(Ids ids) const { return live_ && gen_.ids == ids; }
  static Step step(Step::Kind k) {
    Step s;
    s.kind = k;
    return s;
  }
  static Step fail(const std::string &why, ErrorCode code = ErrorCode::Protocol) {
    Step s;
    s.kind = Step::Kind::Fail, s.code = code, s.why = why;
    return s;
  }

  bool hello_ = false, ended_ = false, configs_ = false, live_ = false;
  uint64_t session_ = 0;
  Ids lastConfig_;
  Gen gen_;
  std::vector<Retiring> retiring_;
};

}  // namespace forgesink
