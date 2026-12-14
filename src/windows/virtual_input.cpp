/* virtual_input.cpp (Windows) — see virtual_input.h: the controller's mouse and keys through SendInput, which reaches the
   window with the focus as the user's own mouse and keyboard do (no device to open, as uinput is on Linux). The codes are
   evdev's (linux/input-event-codes.h), the interface's; the ones Windows has are turned into its virtual keys. */
#include "virtual_input.h"

#include <windows.h>

namespace {

/* evdev codes the interface takes */
constexpr int kBtnLeft = 0x110, kBtnRight = 0x111, kBtnMiddle = 0x112;

/* evdev key -> Windows virtual key; 0 when Windows has none */
WORD virtualKey(int code) {
  static const char kTop[] = "qwertyuiop", kMiddle[] = "asdfghjkl", kBottom[] = "zxcvbnm";
  if (code >= 16 && code <= 25) return (WORD)(kTop[code - 16] - 'a' + 'A');
  if (code >= 30 && code <= 38) return (WORD)(kMiddle[code - 30] - 'a' + 'A');
  if (code >= 44 && code <= 50) return (WORD)(kBottom[code - 44] - 'a' + 'A');
  if (code >= 2 && code <= 10) return (WORD)('1' + code - 2);
  if (code >= 59 && code <= 68) return (WORD)(VK_F1 + code - 59);
  switch (code) {
    case 11: return '0';
    case 1: return VK_ESCAPE;
    case 14: return VK_BACK;
    case 15: return VK_TAB;
    case 28: return VK_RETURN;
    case 29: return VK_LCONTROL;
    case 42: return VK_LSHIFT;
    case 54: return VK_RSHIFT;
    case 56: return VK_LMENU;
    case 57: return VK_SPACE;
    case 87: return VK_F11;
    case 88: return VK_F12;
    case 97: return VK_RCONTROL;
    case 100: return VK_RMENU;
    case 102: return VK_HOME;
    case 103: return VK_UP;
    case 104: return VK_PRIOR;
    case 105: return VK_LEFT;
    case 106: return VK_RIGHT;
    case 107: return VK_END;
    case 108: return VK_DOWN;
    case 109: return VK_NEXT;
    case 110: return VK_INSERT;
    case 111: return VK_DELETE;
    case 113: return VK_VOLUME_MUTE;
    case 114: return VK_VOLUME_DOWN;
    case 115: return VK_VOLUME_UP;
    case 125: return VK_LWIN;
    case 126: return VK_RWIN;
    case 163: return VK_MEDIA_NEXT_TRACK;
    case 164: return VK_MEDIA_PLAY_PAUSE;
    case 165: return VK_MEDIA_PREV_TRACK;
    case 166: return VK_MEDIA_STOP;
    default: return 0;
  }
}

bool extendedKey(WORD vk) {
  switch (vk) {
    case VK_RCONTROL: case VK_RMENU: case VK_HOME: case VK_UP: case VK_PRIOR: case VK_LEFT: case VK_RIGHT: case VK_END:
    case VK_DOWN: case VK_NEXT: case VK_INSERT: case VK_DELETE: case VK_LWIN: case VK_RWIN:
      return true;
    default:
      return false;
  }
}

void sendMouse(DWORD flags, LONG dx = 0, LONG dy = 0, DWORD data = 0) {
  INPUT in{};
  in.type = INPUT_MOUSE;
  in.mi.dx = dx, in.mi.dy = dy, in.mi.mouseData = data, in.mi.dwFlags = flags;
  SendInput(1, &in, sizeof in);
}

}  // namespace

VirtualInput::~VirtualInput() { close(); }

bool VirtualInput::open(std::string *err) {
  (void)err;
  mouse_ = keys_ = 0;   /* nothing to open: SendInput is always there */
  return true;
}

void VirtualInput::close() {
  if (isOpen()) releaseAll();
  mouse_ = keys_ = -1;
}

void VirtualInput::move(int dx, int dy) {
  if (isOpen() && (dx || dy)) sendMouse(MOUSEEVENTF_MOVE, dx, dy);
}

void VirtualInput::button(int code, bool down) {
  if (!isOpen() || code < 0 || code >= (int)(sizeof down_ / sizeof down_[0])) return;
  DWORD flag = 0;
  if (code == kBtnLeft) flag = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
  else if (code == kBtnRight) flag = down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP;
  else if (code == kBtnMiddle) flag = down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP;
  if (!flag) return;
  down_[code] = down;
  sendMouse(flag);
}

/* the 120ths of a notch are Windows' own unit (WHEEL_DELTA) */
void VirtualInput::wheel(int units) {
  if (isOpen() && units) sendMouse(MOUSEEVENTF_WHEEL, 0, 0, (DWORD)units);
}

void VirtualInput::hwheel(int units) {
  if (isOpen() && units) sendMouse(MOUSEEVENTF_HWHEEL, 0, 0, (DWORD)units);
}

void VirtualInput::key(int code, bool down) {
  if (!isOpen() || code < 0 || code >= (int)(sizeof down_ / sizeof down_[0])) return;
  const WORD vk = virtualKey(code);
  if (!vk) return;
  down_[code] = down;
  INPUT in{};
  in.type = INPUT_KEYBOARD;
  in.ki.wVk = vk;
  in.ki.wScan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
  in.ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | (extendedKey(vk) ? KEYEVENTF_EXTENDEDKEY : 0);
  SendInput(1, &in, sizeof in);
}

void VirtualInput::releaseAll() {
  for (int code = 0; code < (int)(sizeof down_ / sizeof down_[0]); code++) {
    if (!down_[code]) continue;
    if (code == kBtnLeft || code == kBtnRight || code == kBtnMiddle) button(code, false);
    else key(code, false);
  }
}
