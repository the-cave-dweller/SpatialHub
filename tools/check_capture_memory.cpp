/* Standalone Linux capture test. Include the real callback and replace PipeWire's buffer transport at link time.
   Compile with -Isrc -I<generated-protocol-dir> -fno-access-control -fno-builtin-memcpy, the generated
   zkde-screencast protocol object, libpipewire-0.3, wayland-client and pthread. Link with
   -Wl,--wrap=pw_stream_dequeue_buffer,--wrap=pw_stream_queue_buffer,--wrap=pw_stream_destroy,--wrap=memcpy.
   Use --bench for the 4K timing test. CAPTURE_BASELINE builds just the benchmark against the old source. */
#include "linux/capture.cpp"

#include <cassert>
#include <future>
#include <string_view>
#include <thread>
#include <utility>

namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

struct CaptureFixture {
  std::vector<uint8_t> source;
  spa_chunk chunk{};
  spa_data plane{};
  spa_buffer data{};
  pw_buffer buffer{};
  pw_buffer *pending = nullptr;
  unsigned queued = 0;
  WindowCapture capture;

  CaptureFixture(int w, int h, int stride, uint32_t offset = 0)
      : source(static_cast<size_t>(stride) * h + offset, 0) {
    chunk.offset = offset;
    chunk.size = stride * h;
    chunk.stride = stride;
    plane.type = SPA_DATA_MemPtr;
    plane.fd = -1;
    plane.data = source.data();
    plane.chunk = &chunk;
    plane.maxsize = source.size();
    data.n_datas = 1;
    data.datas = &plane;
    buffer.buffer = &data;
    start(w, h);
  }

  void start(int w, int h, bool output = false) {
    capture.d->pwStream = reinterpret_cast<pw_stream *>(this);
    capture.d->fmtW = w;
    capture.d->fmtH = h;
    capture.d->fmtFourcc = 0x34325258;
    capture.d->wantOuts = output;
  }

  void process() {
    const unsigned before = queued;
    pending = &buffer;
    capture.d->pwProcess(capture.d.get());
    assert(!pending && queued == before + 1);
  }
};

struct Gate {
  const void *source = nullptr;
  std::promise<void> entered;
  std::promise<void> release;

  void wait() {
    entered.set_value();
    release.get_future().wait();
  }
};

std::atomic<Gate *> copyGate{nullptr};
}  // namespace

extern "C" pw_buffer *__wrap_pw_stream_dequeue_buffer(pw_stream *stream) {
  auto &fixture = *reinterpret_cast<CaptureFixture *>(stream);
  return std::exchange(fixture.pending, nullptr);
}

extern "C" int __wrap_pw_stream_queue_buffer(pw_stream *stream, pw_buffer *buffer) {
  auto &fixture = *reinterpret_cast<CaptureFixture *>(stream);
  assert(buffer == &fixture.buffer);
  ++fixture.queued;
  return 0;
}

extern "C" void __wrap_pw_stream_destroy(pw_stream *) {}

extern "C" void *__real_memcpy(void *, const void *, size_t);
extern "C" void *__wrap_memcpy(void *dst, const void *src, size_t n) {
  if (auto *gate = copyGate.load(std::memory_order_acquire); gate && src == gate->source) gate->wait();
  return __real_memcpy(dst, src, n);
}

namespace {
#ifndef CAPTURE_BASELINE
CapturedFrame latest(WindowCapture &capture) {
  CapturedFrame frame;
  assert(capture.lastFrame(frame));
  return frame;
}

void checkPixels(const CapturedFrame &frame, uint8_t expected) {
  assert(frame.withPixels([&](const uint8_t *px, int w, int h, int stride, uint32_t fourcc) {
    assert(w == 4 && h == 4 && stride == 24 && fourcc == 0x34325258);
    assert(std::all_of(px, px + stride * h, [&](uint8_t value) { return value == expected; }));
  }));
}

/* (3.5.14) the viewer's loop sleeps on wakeFd: readable after a published frame only, empty once drained, the same
   descriptor across sources */
bool readable(int fd) {
  pollfd p{fd, POLLIN, 0};
  return ::poll(&p, 1, 0) == 1 && (p.revents & POLLIN);
}

void checkWake() {
  CaptureFixture fixture(4, 4, 24, 7);
  auto &capture = fixture.capture;
  const int fd = capture.wakeFd();
  assert(fd >= 0 && !readable(fd));
  fixture.process();
  assert(capture.currentFrameCount() == 1 && readable(fd));
  fixture.process();
  capture.drainWake();   /* two frames, one read */
  assert(!readable(fd));
  capture.drainWake();   /* nothing to drain: does not block */
  fixture.chunk.flags = SPA_CHUNK_FLAG_EMPTY;   /* not published: no wakeup */
  fixture.process();
  fixture.chunk.flags = 0;
  assert(capture.currentFrameCount() == 2 && !readable(fd));
  capture.stop();
  assert(capture.wakeFd() == fd && !readable(fd));
  fixture.start(4, 4);
  fixture.process();
  assert(readable(fd));
}

void checkBoundsAndLifetime() {
  CapturedFrame retained;
  {
    CaptureFixture fixture(4, 4, 24, 7);
    auto &capture = fixture.capture;
    auto fill = [&](uint8_t value) { std::fill(fixture.source.begin() + 7, fixture.source.end(), value); };
    assert(!capture.framesFlowing() && capture.currentFrameCount() == 0);

    fill(11);
    fixture.process();
    auto first = latest(capture);
    fill(22);
    checkPixels(first, 11);
    std::vector<uint8_t> copy;
    int w, h, stride;
    assert(capture.copyFrame(copy, w, h, stride));
    assert(w == 4 && h == 4 && stride == 24 && copy == std::vector<uint8_t>(96, 11));
    fixture.process();
    auto second = latest(capture);
    fill(33);
    fixture.process();
    fill(44);
    fixture.process();
    auto counts = capture.bufferCounts();
    assert(counts.received == 4 && counts.usable == 3 && counts.memoryDrops == 1);
    assert(counts.memoryBytesCopied == 3 * 96 && capture.currentFrameCount() == 3);
    checkPixels(first, 11);
    checkPixels(second, 22);
    checkPixels(latest(capture), 33);
    first = {};
    fixture.process();
    retained = latest(capture);
    assert(retained.sequence == 4);

    fixture.chunk.offset = fixture.plane.maxsize;
    fixture.process();
    fixture.chunk.offset = 7;
    ++fixture.chunk.size;
    fixture.process();
    fixture.chunk.flags = SPA_CHUNK_FLAG_EMPTY;
    fixture.process();
    fixture.chunk.flags = 0;
    const auto originalMax = fixture.plane.maxsize;
    fixture.chunk.offset = 0;
    fixture.chunk.size = fixture.plane.maxsize = WindowCapture::Impl::kMaxMemoryFrameBytes + 1;
    fixture.process();
    fixture.plane.maxsize = originalMax;
    fixture.chunk.offset = 7;
    fixture.chunk.size = 96;
    counts = capture.bufferCounts();
    assert(counts.usable == 4 && counts.invalid == 3 && counts.memoryDrops == 2);
    assert(counts.received == counts.usable + counts.invalid + counts.unchanged + counts.memoryDrops);
    assert(latest(capture).sequence == retained.sequence);

    std::vector<double> arrivals;
    capture.takeArrivals(arrivals);
    assert(arrivals.size() == 4);
    capture.stop();
    CapturedFrame empty;
    assert(!capture.lastFrame(empty) && !capture.framesFlowing() && capture.currentFrameCount() == 0);
    assert(capture.frameCount() == 4);
    fixture.start(4, 4, true);
    spa_meta_region emptyDamage{};
    spa_meta damage{SPA_META_VideoDamage, sizeof emptyDamage, &emptyDamage};
    fixture.data.n_metas = 1;
    fixture.data.metas = &damage;
    fill(55);
    fixture.process();
    assert(capture.currentFrameCount() == 5);
    fixture.process();
    assert(capture.frameCount() == 5 && capture.bufferCounts().unchanged == 1);
    checkPixels(latest(capture), 55);
    capture.stop();
  }
  checkPixels(retained, 44);
}

void checkConcurrentAccess() {
  CaptureFixture fixture(4, 4, 24);
  fixture.process();
  Gate copying;
  copying.source = fixture.source.data();
  copyGate.store(&copying, std::memory_order_release);
  auto producer = std::async(std::launch::async, [&] { fixture.process(); });
  copying.entered.get_future().wait();
  auto metadata = std::async(std::launch::async, [&] { return fixture.capture.currentFrameCount(); });
  const bool readableDuringCopy = metadata.wait_for(1s) == std::future_status::ready;
  copying.release.set_value();
  producer.get();
  copyGate.store(nullptr, std::memory_order_release);
  assert(readableDuringCopy && metadata.get() == 1);

  Gate reading;
  auto reader = std::async(std::launch::async, [&] {
    assert(fixture.capture.conCuadro([&](const uint8_t *px, int, int, int, uint32_t) {
      reading.wait();
      assert(px[0] == 0 && px[95] == 0);
    }));
  });
  reading.entered.get_future().wait();
  auto writer = std::async(std::launch::async, [&] {
    std::fill(fixture.source.begin(), fixture.source.end(), 7);
    for (int i = 0; i < 8; ++i) fixture.process();
    assert(fixture.capture.currentFrameCount() == 10 && fixture.capture.bufferCounts().memoryDrops == 0);
    fixture.capture.stop();
    fixture.start(4, 4);
    fixture.process();
  });
  const bool publishedDuringRead = writer.wait_for(1s) == std::future_status::ready;
  reading.release.set_value();
  reader.get();
  writer.get();
  assert(publishedDuringRead && fixture.capture.currentFrameCount() == 11);
  checkPixels(latest(fixture.capture), 7);
}

void checkDmaTransition() {
  CaptureFixture fixture(4, 4, 24, 7);
  auto &capture = fixture.capture;
  const spa_data memoryPlane = fixture.plane;
  fixture.process();
  auto memoryFrame = latest(capture);
  const int fd = memfd_create("capture-test", MFD_CLOEXEC);
  assert(fd >= 0);
  fixture.plane.type = SPA_DATA_DmaBuf;
  fixture.plane.fd = fd;
  fixture.plane.data = nullptr;
  fixture.plane.mapoffset = 4096;
  capture.d->pwAddBuffer(capture.d.get(), &fixture.buffer);
  fixture.process();
  fixture.process();
  auto dmaFrame = latest(capture);
  assert(dmaFrame.dmabuf && dmaFrame.offset == 4096 && dmaFrame.sequence == 3);
  assert(dmaFrame.fd != fd && fcntl(dmaFrame.fd, F_GETFD) == FD_CLOEXEC);
  assert(capture.bufferCounts().dmaBufReuses == 1);
  capture.d->pwRemoveBuffer(capture.d.get(), &fixture.buffer);
  close(fd);
  fixture.plane = memoryPlane;
  fixture.chunk.size = 0;
  std::fill(fixture.source.begin(), fixture.source.end(), 5);
  fixture.process();
  assert(capture.currentFrameCount() == 4);
  checkPixels(latest(capture), 5);
  checkPixels(memoryFrame, 0);
  assert(fcntl(dmaFrame.fd, F_GETFD) == FD_CLOEXEC);
}

void checkDeferredDmaReturn() {
  pw_init(nullptr, nullptr);
  pw_loop *loop = pw_loop_new(nullptr);
  assert(loop);
  pw_loop_enter(loop);
  CaptureFixture fixture(4, 4, 24);
  auto &capture = fixture.capture;
  auto returns = std::make_shared<DmaReturns>();
  returns->loop = loop;
  returns->stream = capture.d->pwStream;
  returns->event = pw_loop_add_event(loop, DmaReturns::collect, returns.get());
  assert(returns->event);
  capture.d->dmaReturns = returns;
  auto &plane = fixture.plane;
  const int fd = memfd_create("deferred-DMA", MFD_CLOEXEC);
  assert(fd >= 0);
  plane.type = SPA_DATA_DmaBuf;
  plane.fd = fd;
  plane.data = nullptr;
  capture.d->pwAddBuffer(capture.d.get(), &fixture.buffer);

  auto issue = [&] {
    fixture.pending = &fixture.buffer;
    capture.d->pwProcess(capture.d.get());
    assert(!fixture.pending);
    return latest(capture);
  };
  auto first = issue();
  assert(first.dmaLease() && fixture.queued == 0);
  auto gpuCopy = first.dmaLease();
  capture.releaseDma(first.sequence + 1);
  assert(latest(capture).dmaLease());
  capture.releaseDma(first.sequence);
  assert(!latest(capture).dmaLease());
  first = {};
  assert(pw_loop_iterate(loop, 0) >= 0 && fixture.queued == 0);
  std::thread completion([&] { gpuCopy.reset(); });
  completion.join();
  assert(pw_loop_iterate(loop, 0) >= 0 && fixture.queued == 1);
  assert(pw_loop_iterate(loop, 0) >= 0 && fixture.queued == 1);

  auto second = issue();
  capture.releaseDma(second.sequence);
  capture.d->pwRemoveBuffer(capture.d.get(), &fixture.buffer);
  second = {};
  assert(pw_loop_iterate(loop, 0) >= 0 && fixture.queued == 1);

  capture.d->pwAddBuffer(capture.d.get(), &fixture.buffer);
  auto third = issue();
  returns->close();
  capture.d->pwRemoveBuffer(capture.d.get(), &fixture.buffer);
  capture.releaseDma(third.sequence);
  third = {};
  assert(pw_loop_iterate(loop, 0) >= 0 && fixture.queued == 1);
  capture.d->dmaReturns.reset();
  pw_loop_leave(loop);
  pw_loop_destroy(loop);
  close(fd);
  std::puts("Deferred DMA return, stream removal and shutdown checks passed.");
}

void checkFrameTrace() {
  using namespace frame_trace;
  CaptureFixture fixture(4, 4, 24);
  WindowCapture &capture = fixture.capture;
  const auto stamp = [](const CapturedFrame &frame) { return Capture{frame.sequence, frame.processingStartedAt}; };
  History history;
  fixture.process();
  const Capture old = stamp(latest(capture));
  assert(!history.repeated({old, {}, false, Clock::now()}));

  Gate copying;
  copying.source = fixture.source.data();
  copyGate.store(&copying, std::memory_order_release);
  auto producer = std::async(std::launch::async, [&] { fixture.process(); });
  copying.entered.get_future().wait();
  const Time change = Clock::now();
  Transition trace;
  trace.boundary = capture.armFrameTrace(Source, change);
  capture.armFrameTrace(Focus, change);
  copying.release.set_value();
  producer.get();
  copyGate.store(nullptr, std::memory_order_release);
  const Capture late = stamp(latest(capture));
  assert(late.sequence > old.sequence && late.received < change && !trace.boundary.includes(late));

  fixture.chunk.flags = SPA_CHUNK_FLAG_EMPTY;
  fixture.process();
  fixture.chunk.flags = 0;
  assert(!capture.finishFrameTrace(Focus).frame.sequence && capture.frameCount() == late.sequence);
  capture.stop();
  fixture.start(3, 4, true);
  fixture.process();  // Published but the viewer would reject these dimensions.
  const CapturedFrame wrongSize = latest(capture);
  assert(wrongSize.w == 3);
  fixture.start(4, 4, true);
  fixture.process();
  const Capture ready = stamp(latest(capture));
  const auto published = capture.finishFrameTrace(Source);
  assert(published.frame.sequence == wrongSize.sequence && published.published >= published.frame.received);
  assert(trace.accepted == Time{} && trace.presented == Time{});

  const auto submit = [&](Presented frame) { trace.present(frame, history.repeated(frame)); };
  const Time tried = Clock::now();
  const Presented unknown{{}, {}, false, tried};
  assert(!history.repeated(unknown));
  submit(unknown);
  assert(trace.unknown == 1 && trace.repeated == 0);
  submit({old, {}, false, tried});  // Upload busy, still presenting the previous texture.
  submit({{}, {1, 0, old, ready}, true, tried});
  assert(trace.old == 1 && trace.repeated == 0 && trace.otherGenerated == 1 && trace.presented == Time{});
  trace.accept(ready, tried);
  submit({ready, {}, false, {}});  // A failed present cannot consume the identity.
  assert(trace.acceptedSequence == ready.sequence && trace.presented == Time{});
  const Time shown = tried + 1ms;
  submit({ready, {}, false, shown});  // Render retries without a new upload.
  assert(trace.fresh == 1 && trace.presented == shown && trace.presentedSequence == ready.sequence);
  fixture.process();
  const auto next = stamp(latest(capture));
  const Generated generated{2, 0, ready, next};
  submit({{}, generated, true, shown + 1ms});
  submit({{}, generated, true, shown + 2ms});
  submit({ready, {}, false, shown + 3ms});
  assert(trace.generated == 1 && trace.firstGenerated == shown + 1ms);
  assert(trace.repeated == 2 && trace.fresh == 1 && trace.presentedSequence == ready.sequence);
  std::puts("Frame trace: late copy, invalid and busy buffers, failed present, unknown, old, repeated and generated frames passed.");
}
#endif

void bench() {
  CaptureFixture fixture(3840, 2160, 3840 * 4);
  for (int i = 0; i < 8; ++i) fixture.process();
  auto measure = [&](const char *label, bool holdReader, bool readMetadata) {
    std::vector<double> samples;
    for (int i = 0; i < 32; ++i) {
      std::promise<void> entered;
      std::thread reader;
      if (holdReader) {
        reader = std::thread([&] {
          assert(fixture.capture.conCuadro([&](const uint8_t *, int, int, int, uint32_t) {
            entered.set_value();
            std::this_thread::sleep_for(5ms);
          }));
        });
        entered.get_future().wait();
      }
      const auto start = Clock::now();
      if (readMetadata) assert(fixture.capture.frameCount() > 0);
      else fixture.process();
      samples.push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());
      if (reader.joinable()) reader.join();
    }
    std::sort(samples.begin(), samples.end());
    std::printf("%s: median %.4f ms, p95 %.4f ms\n", label, (samples[15] + samples[16]) / 2, samples[30]);
  };
  measure("Copy and return, no reader", false, false);
  measure("Copy and return, during 5 ms callback", true, false);
  measure("Read metadata during 5 ms callback", true, true);
}
}  // namespace

int main(int argc, char **argv) {
  if (argc == 2 && std::string_view(argv[1]) == "--bench") {
    bench();
    return 0;
  }
#ifndef CAPTURE_BASELINE
  checkBoundsAndLifetime();
  checkWake();
  checkConcurrentAccess();
  checkDmaTransition();
  checkDeferredDmaReturn();
  checkFrameTrace();
  std::puts("Capture storage, drops and concurrency checks passed.");
#endif
}
