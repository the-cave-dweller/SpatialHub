// wheel_lag_pad.cpp — (3.0.50) a virtual gamepad (uinput) that carries the controller wheel around, for tools/wheel_lag_check.py: the panel
// is started with --pad-wheel reading only this pad (ODYSSEYVK_MANDO_NOMBRE) and SPATIALHUB_PAINT_TRACE; once it has grabbed it (so Steam
// and the desktop controller mouse get nothing) the right stick goes right, left, down and up. Then the panel is stopped by its PID.
//   g++ -std=c++17 -O1 tools/wheel_lag_pad.cpp -o /tmp/wheel_lag_pad && /tmp/wheel_lag_pad PANEL TRACE [OUTPUT]
#include <cstdio>
#include <initializer_list>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <linux/uinput.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
static int fd = -1;
static void emit(int type, int code, int value) {
  input_event e{};
  e.type = type, e.code = code, e.value = value;
  if (write(fd, &e, sizeof e) < 0) perror("write");
}
static void axis(int code, int v) { emit(EV_ABS, code, v), emit(EV_SYN, SYN_REPORT, 0); }
static void sleepMs(int ms) { timespec t{ms / 1000, (ms % 1000) * 1000000L}; nanosleep(&t, nullptr); }
int main(int argc, char **argv) {
  if (argc < 3) return 2;
  fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
  if (fd < 0) return perror("uinput"), 1;
  ioctl(fd, UI_SET_EVBIT, EV_KEY), ioctl(fd, UI_SET_EVBIT, EV_ABS);
  for (int b : {BTN_SOUTH, BTN_EAST, BTN_NORTH, BTN_WEST, BTN_TL, BTN_TR, BTN_SELECT, BTN_START, BTN_MODE, BTN_THUMBL, BTN_THUMBR}) ioctl(fd, UI_SET_KEYBIT, b);
  uinput_user_dev u{};
  std::snprintf(u.name, sizeof u.name, "SpatialHub lag pad");
  u.id.bustype = BUS_USB, u.id.vendor = 0x1234, u.id.product = 0x5678, u.id.version = 1;
  for (int a : {ABS_X, ABS_Y, ABS_RX, ABS_RY}) ioctl(fd, UI_SET_ABSBIT, a), u.absmin[a] = -32768, u.absmax[a] = 32767;
  for (int a : {ABS_Z, ABS_RZ}) ioctl(fd, UI_SET_ABSBIT, a), u.absmin[a] = 0, u.absmax[a] = 255;
  if (write(fd, &u, sizeof u) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) return perror("create"), 1;
  sleepMs(800);
  const pid_t p = fork();
  if (p == 0) {
    setenv("ODYSSEYVK_MANDO_NOMBRE", "SpatialHub lag pad", 1);
    setenv("SPATIALHUB_PAINT_TRACE", argv[2], 1);
    if (argc > 3) setenv("ODYSSEYVK_PANTALLA", argv[3], 1);
    execl(argv[1], argv[1], "--pad-wheel", (char *)nullptr);
    _exit(127);
  }
  sleepMs(2500);   // the wheel up and the pad grabbed
  const struct { int code, v, ms; } moves[] = {{ABS_RX, 32000, 900}, {ABS_RX, 0, 500}, {ABS_RX, -32000, 900}, {ABS_RX, 0, 500},
                                               {ABS_RY, 32000, 700}, {ABS_RY, 0, 500}, {ABS_RY, -32000, 700}, {ABS_RY, 0, 800}};
  for (const auto &m : moves) axis(m.code, m.v), sleepMs(m.ms);
  kill(p, SIGTERM);
  int st = 0;
  waitpid(p, &st, 0);
  ioctl(fd, UI_DEV_DESTROY);
  close(fd);
  std::printf("panel %d exited %d\n", (int)p, WIFEXITED(st) ? WEXITSTATUS(st) : -1);
  return 0;
}
