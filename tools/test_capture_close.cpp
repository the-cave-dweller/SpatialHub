/* Standalone Linux capture test. Closing a capture gives back every descriptor of its PipeWire connection.
   Compile with -Isrc -I<generated-protocol-dir> -fno-access-control, the generated zkde-screencast protocol
   object, libpipewire-0.3, wayland-client and pthread. It needs no compositor and no PipeWire server. */
#include "linux/capture.cpp"

#include <cassert>
#include <dirent.h>
#include <iostream>

namespace {
int descriptors() {
  int count = 0;
  if (DIR *dir = opendir("/proc/self/fd")) {
    while (readdir(dir)) ++count;
    closedir(dir);
  }
  return count;
}

void openAndClose() {
  WindowCapture capture;
  capture.d->startPipeWire();
  assert(capture.d->loop && capture.d->context);
  capture.stop();
  assert(!capture.d->loop && !capture.d->context && !capture.d->core);
}
}  // namespace

int main() {
  // The first round loads PipeWire's modules and what they keep open for the whole process.
  openAndClose();
  const int before = descriptors();
  for (int i = 0; i < 12; ++i) openAndClose();
  const int after = descriptors();
  if (after != before) {
    std::cerr << "12 closed captures left " << after - before << " descriptors open\n";
    return 1;
  }
  std::cout << "Closed captures return their PipeWire descriptors\n";
}
