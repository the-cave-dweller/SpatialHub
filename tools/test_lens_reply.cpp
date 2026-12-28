// Exercise the production serial command with a private socket instead of USB.
// g++ -std=c++17 -O1 -ffunction-sections -fdata-sections -Isrc tools/test_lens_reply.cpp src/posix/lens.cpp -Wl,--gc-sections -o /tmp/test-lens-reply
#include "lens.h"
#include <cassert>
#include <cstdio>
#include <sys/socket.h>
#include <unistd.h>

static bool turnOff(const std::string &reply) {
  int pair[2];
  assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
  Lens lens;
  lens.adoptDeviceFd(pair[0]);
  assert(write(pair[1], reply.data(), reply.size()) == ssize_t(reply.size()));
  const bool result = lens.off();
  char command[32];
  const ssize_t n = read(pair[1], command, sizeof command);
  assert(n > 0 && std::string(command, size_t(n)) == "SR+LENS=0\r");
  close(pair[1]);
  return result;
}

int main() {
  assert(turnOff("OK\r\n"));
  assert(turnOff("\r\n0\r\nOK\r\n"));
  assert(turnOff("\r\nOK\r\n\r\n"));
  assert(!turnOff("NOK\r\n"));
  assert(!turnOff("NOT OK\r\n"));
  assert(!turnOff("ERROR\r\nOK\r\n"));
  assert(!turnOff("OK\r\nERROR\r\n"));
  assert(!turnOff("OK"));
  std::puts("Lens reply checks passed");
}
