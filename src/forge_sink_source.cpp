/* forge_sink_source.cpp — see forge_sink_source.h.

   Written from Neural Forge's published finished-frame protocol v1 (docs/FINISHED_FRAME_CONSUMER_DESIGN.md); no Neural Forge
   code is used. */
#include "forge_sink_source.h"

#include "forge_sink_path.h"

#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

namespace forgesink {

namespace {

const char *formatName(int32_t f) {
  return f == kFormatBgra8 ? "B8G8R8A8_UNORM" : f == kFormatRgba8 ? "R8G8B8A8_UNORM" : "an unknown format";
}

std::string printf1(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
std::string printf1(const char *fmt, ...) {
  char buf[640];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  return buf;
}

}  // namespace

void Source::say(const std::string &key, const std::string &text, double now, bool always) {
  if (!always) {
    const auto it = said_.find(key);
    if (it != said_.end() && now - it->second < 30.0 && now >= it->second) return;
  }
  said_[key] = now;
  std::printf("[forge-sink] %s\n", text.c_str());
  std::fflush(stdout);
}

void Source::want(bool wanted, long gamePid, double now) {
  settle(now);  // the viewer calls this every turn, also when it no longer pumps
  if (!wanted || gamePid <= 0) {
    if (wanted_) {
      if (conn_.valid()) {
        queue(encodeEnd(hs_.wireIds(), "the viewer no longer shows the game"), now);
        teardown("the viewer no longer shows the game", now);
      }
      listener_.close();
      say("stop", "not listening: the viewer no longer shows that game", now, true);
    }
    wanted_ = false, gamePid_ = 0;
    return;
  }
  if (gamePid != gamePid_ && conn_.valid()) {
    queue(encodeEnd(hs_.wireIds(), "the viewer shows another game"), now);
    teardown("the viewer shows another game", now);
  }
  wanted_ = true, gamePid_ = gamePid;
  if (listener_.listening() || now - listenTriedAt_ < 2.0) return;
  listenTriedAt_ = now;
  const std::string path = socketPath();
  std::string why;
  if (listener_.open(path, why)) {
    listenWhy_.clear();
    say("listen", printf1("listening at %s for the game with pid %ld", path.c_str(), gamePid_), now, true);
  } else {
    listenWhy_ = why;
    say("nolisten:" + why, "not listening: " + why, now);
  }
}

void Source::pump(double now) {
  settle(now);
  if (!wanted_) return;
  if (!listener_.listening()) want(true, gamePid_, now);
  if (!listener_.listening()) return;
  if (!conn_.valid()) accept(now);
  for (int n = 0; n < 32 && conn_.valid(); n++) {
    Received r;
    std::string why;
    const Recv got = receive(conn_.get(), r, why);
    if (got == Recv::Again) break;
    if (got == Recv::Closed) {
      say("closed", "Neural Forge closed the connection", now, true);
      teardown("Neural Forge closed the connection", now);
      break;
    }
    if (got == Recv::Error) {
      fail(ErrorCode::Protocol, why, now);
      break;
    }
    Packet p;
    if (!parse(r.bytes.data(), r.bytes.size(), r.fds.size(), p, why)) {
      fail(ErrorCode::Protocol, why, now);
      break;
    }
    handle(p, r, now);
  }
  if (!conn_.valid()) accept(now);
  if (conn_.valid() && outbox_.size()) {
    std::string why;
    const Send s = outbox_.flush(conn_.get(), why);
    if (s == Send::Closed || s == Send::Error) teardown(s == Send::Closed ? "Neural Forge closed the connection" : why, now);
  }
  timers(now);
  stats(now);
}

void Source::accept(double now) {
  for (;;) {
    UniqueFd c;
    Peer peer;
    std::string why;
    const AcceptResult r = acceptPeer(listener_, c, peer, why);
    if (r == AcceptResult::None) return;
    if (r == AcceptResult::Error) {
      say("accept", "accept failed: " + why, now);
      return;
    }
    if (r == AcceptResult::Refused) {
      say("refused:" + why, why, now);
      continue;
    }
    if (conn_.valid()) {
      say("second", printf1("closed a second connection from pid %d: one at a time", (int)peer.pid), now);
      continue;
    }
    if ((long)peer.pid != gamePid_) {
      say(printf1("pid:%d", (int)peer.pid), printf1("closed a connection from pid %d: the viewer shows pid %ld", (int)peer.pid, gamePid_), now);
      continue;
    }
    conn_ = std::move(c);
    peerPid_ = peer.pid;
    hs_ = Handshake();
    outbox_.clear();
    gen_ = Gen();
    helloAt_ = now, configMissingSaid_ = false;
    waiting_ = "Neural Forge connected, its CONFIG has not come";
    say("connected", printf1("Neural Forge connected (pid %d)", (int)peer.pid), now, true);
    queue(encodeHello(imp_.deviceUuid(), imp_.driverUuid(), {kFormatBgra8, kFormatRgba8}, {kColorSpaceSrgbNonlinear}), now);
    hs_.sentHello();
    return;
  }
}

void Source::queue(const std::string &bytes, double now) {
  if (!conn_.valid()) return;
  if (!outbox_.push(bytes)) {
    fail(ErrorCode::Protocol, "consumer outbox overflow", now);
    return;
  }
  std::string why;
  const Send s = outbox_.flush(conn_.get(), why);
  if (s == Send::Closed || s == Send::Error) teardown(s == Send::Closed ? "Neural Forge closed the connection" : why, now);
}

void Source::handle(const Packet &p, Received &r, double now) {
  const Handshake::Step s = hs_.receive(p);
  switch (s.kind) {
    case Handshake::Step::Kind::Fail: fail(s.code, s.why, now); return;
    case Handshake::Step::Kind::Ended:
      if (p.type == Type::End) say("end", "Neural Forge ended the session: " + asciiReason(p.reason), now, true);
      else say("error", printf1("Neural Forge sent error %u: %s", p.code, asciiReason(p.reason).c_str()), now, true);
      teardown(p.type == Type::End ? "Neural Forge ended the session" : "Neural Forge refused the session", now);
      return;
    case Handshake::Step::Kind::Configure: {
      const uint64_t owner = ++ownerSerial_;
      ErrorCode code = ErrorCode::Unsupported;
      std::string why;
      if (!imp_.begin(owner, p.ids, p.config, code, why)) {
        fail(code, why, now);
        return;
      }
      gen_ = Gen();
      gen_.on = true, gen_.owner = owner, gen_.ids = p.ids, gen_.config = p.config, gen_.configAt = now;
      waiting_ = printf1("importing generation %llu", (unsigned long long)p.ids.generation);
      say("config", printf1("session %llu generation %llu: %ux%u %s, usage 0x%x", (unsigned long long)p.ids.session,
                            (unsigned long long)p.ids.generation, p.config.width, p.config.height, formatName(p.config.format),
                            p.config.usage),
          now, true);
      return;
    }
    case Handshake::Step::Kind::ImportImage: {
      settle(now);  // a pool aside whose copies just finished does not count
      if (!conn_.valid()) return;  // its deferred RETIRED could not be sent: the connection, and this generation, are gone
      const uint64_t held = imp_.bytes(gen_.owner);
      uint64_t aside = addSaturating(leakedBytes_, asideBytes());
      if (!budgetAllows(held, aside, p.image.allocationSize, budgetBytes) &&
          budgetAllows(held, leakedBytes_, p.image.allocationSize, budgetBytes)) {
        /* only pools aside are in the way, frames so large that two pools do not fit: their last copies end within a few ms
           of RETIRE, while this IMAGE comes microseconds after it. A short wait here, never on a resize that fits */
        waitAside(now);
        if (!conn_.valid()) return;
        aside = addSaturating(leakedBytes_, asideBytes());
      }
      if (!budgetAllows(held, aside, p.image.allocationSize, budgetBytes)) {
        const double total = (double)held + (double)aside + (double)p.image.allocationSize;
        fail(ErrorCode::Limit,
             printf1("the pools would take %.0f MiB, above the viewer's %.0f MiB", total / 1048576.0, budgetBytes / 1048576.0), now);
        return;
      }
      std::string why;
      if (r.fds.size() != 1 || !imp_.importImage(gen_.owner, p.image, std::move(r.fds[0]), why)) {
        fail(ErrorCode::Import, why.empty() ? std::string("no image descriptor") : why, now);
        return;
      }
      return;
    }
    case Handshake::Step::Kind::ImportSync: {
      std::string why;
      if (r.fds.size() != 2 || !imp_.importSync(gen_.owner, std::move(r.fds[0]), std::move(r.fds[1]), why)) {
        fail(ErrorCode::Import, why.empty() ? std::string("no timeline descriptors") : why, now);
        return;
      }
      gen_.imported = true;
      say("imported", printf1("generation %llu imported on %s: 3 images, %.1f MB, ready and released timelines",
                              (unsigned long long)gen_.ids.generation, imp_.cardName().c_str(), imp_.bytes(gen_.owner) / 1048576.0),
          now, true);
      if (hs_.sentReady(p.ids)) queue(encodeReady(p.ids), now);
      waiting_ = "waiting for the first frame";
      return;
    }
    case Handshake::Step::Kind::Offer: onFrame(p, now); return;
    case Handshake::Step::Kind::Retire: onRetire(p, s.skipReady, now); return;
  }
}

void Source::onFrame(const Packet &p, double now) {
  if (!gen_.on || !gen_.imported) {
    fail(ErrorCode::Protocol, "FRAME before the import", now);
    return;
  }
  if (gen_.pending.size() >= kImages) {
    fail(ErrorCode::Protocol, "more than three frames held", now);
    return;
  }
  for (const Pending &q : gen_.pending)
    if (q.frame.index == p.frame.index) {
      fail(ErrorCode::Protocol, "FRAME names an image another unreleased frame holds", now);
      return;
    }
  gen_.pending.push_back({p.frame, now});
  gen_.ledger.offered(p.frame.sequence);
  offered_++;
}

/* (G13) RETIRE never waits here: the generation stops being used at once and its pool goes aside until the viewer's copies of
   it are done (settle). Answered in this same turn when no copy is in flight, which is the usual case */
void Source::onRetire(const Packet &p, bool skipReady, double now) {
  (void)skipReady;  // the handshake suppresses the READY; nothing else differs
  Aside a;
  a.owner = gen_.owner, a.ids = p.ids, a.last = p.lastSequence, a.ledger = gen_.ledger, a.since = now;
  retiring_.push_back(a);
  gen_ = Gen();
  waiting_ = "waiting for the next generation";
  settle(now);
}

void Source::dropGeneration(double now) {
  if (!gen_.on) return;
  Aside a;
  a.owner = gen_.owner, a.ids = gen_.ids, a.ledger = gen_.ledger, a.since = now, a.owesRetired = false;
  retiring_.push_back(a);
  gen_ = Gen();
}

uint64_t Source::asideBytes() const {
  uint64_t n = 0;
  for (const Aside &a : retiring_) n = addSaturating(n, imp_.bytes(a.owner));
  return n;
}

void Source::waitAside(double now) {
  using Clock = std::chrono::steady_clock;
  const Clock::time_point until = Clock::now() + std::chrono::nanoseconds((int64_t)(asideWait * 1e9));
  for (const Aside &a : retiring_) {
    const int64_t left = std::chrono::duration_cast<std::chrono::nanoseconds>(until - Clock::now()).count();
    if (left <= 0) break;
    imp_.finish(a.owner, (uint64_t)left);
  }
  settle(now);
}

void Source::settle(double now) {
  std::vector<Aside> answered;
  for (size_t i = 0; i < retiring_.size();) {
    if (now < retiring_[i].since) retiring_[i].since = now;  // a clock that went back counts from here
    const Aside a = retiring_[i];
    const bool done = imp_.finish(a.owner, 0);
    if (!done && now - a.since <= finishTimeout) {
      i++;
      continue;
    }
    retiring_.erase(retiring_.begin() + (long)i);
    if (done) {
      /* only now: a copy still in flight signals a lower release value, and the timeline must keep rising */
      const uint64_t v = a.owesRetired ? a.ledger.retireValue(a.last) : 0;
      std::string why;
      if (v && !imp_.hostRelease(a.owner, v, why)) say("hostrelease", "could not release the generation's last frames: " + why, now);
      imp_.destroy(a.owner);
    } else {
      leakedBytes_ = addSaturating(leakedBytes_, imp_.bytes(a.owner));
      imp_.leak(a.owner);
      say("leak", printf1("a copy of generation %llu still ran %.0f s after %s: its pool is left as it is", (unsigned long long)a.ids.generation,
                          finishTimeout, a.owesRetired ? "RETIRE" : "the connection closed"),
          now, true);
    }
    if (a.owesRetired) answered.push_back(a);
  }
  // after the loop: a failed send tears the connection down, which changes retiring_; nothing more goes out after that
  for (const Aside &a : answered) {
    if (!conn_.valid()) break;
    queue(encodeRetired(a.ids, a.last), now);
    if (!conn_.valid()) break;  // not sent: no "retired" line for it
    hs_.sentRetired(a.ids);
    say("retired", printf1("generation %llu retired after sequence %llu, %.1f ms after RETIRE", (unsigned long long)a.ids.generation,
                           (unsigned long long)a.last, (now - a.since) * 1e3),
        now, true);
  }
}

void Source::fail(ErrorCode code, const std::string &why, double now) {
  const std::string reason = asciiReason(why);
  say("senterror", printf1("sent error %u: %s", (unsigned)code, reason.c_str()), now, true);
  if (conn_.valid()) {
    std::string ignored;
    outbox_.flush(conn_.get(), ignored);
    sendPacket(conn_.get(), encodeError(hs_.wireIds(), code, reason), ignored);  // best effort
  }
  teardown(reason, now);
}

void Source::teardown(const std::string &why, double now) {
  dropGeneration(now);
  for (Aside &a : retiring_) a.owesRetired = false;  // no RETIRED without the connection
  conn_.reset();
  hs_ = Handshake();
  outbox_.clear();
  peerPid_ = 0;
  waiting_ = why;
}

void Source::timers(double now) {
  if (!conn_.valid()) return;
  if (gen_.on && !gen_.imported && now - gen_.configAt > setupTimeout) {
    fail(ErrorCode::Protocol, "setup incomplete", now);
    return;
  }
  if (!gen_.on && hs_.wireIds() == Ids{} && !configMissingSaid_ && now - helloAt_ > configWait) {
    configMissingSaid_ = true;
    say("noconfig", printf1("no CONFIG from Neural Forge %.0f s after HELLO: still waiting", configWait), now, true);
  }
  if (gen_.on && gen_.imported && !gen_.pending.empty() && now - gen_.pending.front().receivedAt > readyTimeout) {
    uint64_t ready = 0;
    std::string why;
    if (!imp_.readyCounter(gen_.owner, ready, why)) {
      fail(ErrorCode::Import, why, now);
      return;
    }
    if (ready < gen_.pending.front().frame.readyValue) fail(ErrorCode::Import, printf1("ready timeline did not advance in %.0f s", readyTimeout), now);
  }
}

Source::Take Source::take(bool allowed, Taken &out, std::string &err, double now) {
  if (!conn_.valid() || !gen_.on || !gen_.imported || paused_ || !allowed || gen_.pending.empty()) return Take::None;
  uint64_t ready = 0;
  std::string why;
  if (!imp_.readyCounter(gen_.owner, ready, why)) {
    err = why;
    fail(ErrorCode::Import, why, now);
    return Take::Failed;
  }
  std::deque<FrameInfo> frames;
  for (const Pending &q : gen_.pending) frames.push_back(q.frame);
  const size_t i = pickOffer(frames, ready);
  if (i == std::string::npos) {
    waitingReady_++;
    return Take::None;
  }
  const Pending pick = gen_.pending[i];
  if (!gen_.ledger.canSignal(pick.frame.releaseValue)) {
    err = "a release value that does not rise";
    fail(ErrorCode::Protocol, err, now);
    return Take::Failed;
  }
  const Importer::Copy c = imp_.copy(gen_.owner, pick.frame, why);
  if (c == Importer::Copy::Busy) {
    busyTurns_++;
    return Take::Busy;
  }
  if (c == Importer::Copy::Failed) {
    err = why;
    fail(ErrorCode::Import, why, now);
    return Take::Failed;
  }
  gen_.ledger.queuedSignal(pick.frame.releaseValue);
  skipped_ += i;
  gen_.pending.erase(gen_.pending.begin(), gen_.pending.begin() + (long)i + 1);
  out = Taken{};
  out.sourcePresent = pick.frame.sourcePresent, out.sequence = pick.frame.sequence, out.generation = gen_.ids.generation;
  out.format = gen_.config.format, out.w = (int)gen_.config.width, out.h = (int)gen_.config.height, out.receivedAt = pick.receivedAt;
  if (lastTakenGeneration_ == gen_.ids.generation && pick.frame.sourcePresent > lastTakenPresent_ + 1)
    notDelivered_ += pick.frame.sourcePresent - lastTakenPresent_ - 1;
  lastTakenGeneration_ = gen_.ids.generation, lastTakenPresent_ = pick.frame.sourcePresent;
  if (now - lastTakenAt_ > 1.0) statsAt_ = now, offered_ = 0, taken_ = 0, depthPaired0_ = depthPaired_, depthTotal0_ = depthTotal_;
  lastTakenAt_ = now;
  taken_++;
  waiting_.clear();
  return Take::Queued;
}

/* frames are coming: one was taken in the last second, or Neural Forge has offered some that wait for the viewer (a paused
   source holds them, and Neural Forge offers nothing more until they are released: without this a paused source would never
   be taken up again) */
bool Source::flowing(double now) const {
  if (!conn_.valid() || !gen_.imported) return false;
  return (now - lastTakenAt_ < 1.0 && now >= lastTakenAt_) || !gen_.pending.empty();
}

std::string Source::stateLine() const {
  if (!wanted_) return "-";
  if (!listener_.listening()) return "waiting: " + (listenWhy_.empty() ? std::string("not listening") : listenWhy_);
  if (!conn_.valid()) return waiting_.empty() ? std::string("listening") : "listening (" + waiting_ + ")";
  if (gen_.imported)
    return printf1("on %ux%u %s session %llu generation %llu%s", gen_.config.width, gen_.config.height, formatName(gen_.config.format),
                   (unsigned long long)gen_.ids.session, (unsigned long long)gen_.ids.generation, paused_ ? " paused" : "");
  return "waiting: " + waiting_;
}

void Source::noteDelivery(double msAfterPresent) {
  if (msAfterPresent < 0.0 || msAfterPresent > 10000.0) return;
  deliveryMsSum_ += msAfterPresent;
  deliveries_++;
}

void Source::stats(double now) {
  if (!conn_.valid() || !gen_.imported || now - lastTakenAt_ > 1.0) return;
  if (statsAt_ <= 0.0 || now < statsAt_) {
    statsAt_ = now;
    return;
  }
  const double dt = now - statsAt_;
  if (dt < 10.0) return;
  std::printf("[forge-sink] %.1f frames a second taken of %.1f offered · %.1f ms after the game's present · %llu game presents not delivered · "
              "%llu offered frames skipped for a newer one · %llu turns waiting for ready · %llu busy turns · depth paired %llu of %llu\n",
              taken_ / dt, offered_ / dt, deliveries_ ? deliveryMsSum_ / (double)deliveries_ : 0.0, (unsigned long long)notDelivered_,
              (unsigned long long)skipped_, (unsigned long long)waitingReady_, (unsigned long long)busyTurns_,
              (unsigned long long)(depthPaired_ - std::min(depthPaired_, depthPaired0_)),
              (unsigned long long)(depthTotal_ - std::min(depthTotal_, depthTotal0_)));
  std::fflush(stdout);
  statsAt_ = now, taken_ = offered_ = notDelivered_ = skipped_ = waitingReady_ = busyTurns_ = deliveries_ = 0, deliveryMsSum_ = 0.0;
  depthPaired0_ = depthPaired_, depthTotal0_ = depthTotal_;
}

void Source::shutdown() {
  if (conn_.valid()) {
    std::string ignored;
    outbox_.flush(conn_.get(), ignored);
    sendPacket(conn_.get(), encodeEnd(hs_.wireIds(), "the viewer is closing"), ignored);  // best effort
    teardown("the viewer is closing", 0.0);
  }
  listener_.close();
  wanted_ = false, gamePid_ = 0;
  /* the viewer is closing (its device goes next): here, and only here, the pools aside are waited for */
  for (const Aside &a : retiring_) {
    if (imp_.finish(a.owner, (uint64_t)(finishTimeout * 1e9))) {
      imp_.destroy(a.owner);
    } else {
      leakedBytes_ = addSaturating(leakedBytes_, imp_.bytes(a.owner));
      imp_.leak(a.owner);
    }
  }
  retiring_.clear();
}

}  // namespace forgesink
