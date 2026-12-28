// A failed command can be a lost reply. Repeat only an idempotent
// switch-off on the original handle, never reopen or reset a USB device.
#pragma once
#include <chrono>
#include <thread>

namespace optics {

template <class Device, class Command>
bool turnOff(Device &device, Command send, std::chrono::milliseconds retryWindow = std::chrono::milliseconds(1200)) {
  const int fd = device.deviceFd();
  if (fd < 0) return false;
  const auto until = std::chrono::steady_clock::now() + retryWindow;
  if (send()) return true;
  // A slow SCSI timeout has already held up shutdown. Do not compound it.
  if (device.deviceFd() != fd || std::chrono::steady_clock::now() >= until) return false;
  std::this_thread::sleep_for(std::chrono::milliseconds(40));
  return device.deviceFd() == fd && std::chrono::steady_clock::now() < until && send();
}

}  // namespace optics
