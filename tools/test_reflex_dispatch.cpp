// Exercise the real layer dispatch and frame-counter readers without any physical device.
#include "../capa/spatialhub_layer.cpp"

#include <array>
#include <cstddef>
#include <stdexcept>

namespace {
const char *const setterName = "vkSetLatencySleepModeNV";
bool hasSetter = false, instanceExposes = false;
int calls = 0;
VkResult answer = VK_SUCCESS;
const VkLatencySleepModeInfoNV *latest = nullptr;
VkSwapchainKHR latestChain = VK_NULL_HANDLE;
VKAPI_ATTR VkResult VKAPI_CALL mockSet(VkDevice, VkSwapchainKHR chain, const VkLatencySleepModeInfoNV *info) {
  latest = info;
  latestChain = chain;
  ++calls;
  return answer;
}
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL mockDevice(VkDevice, const char *name) {
  return hasSetter && !std::strcmp(name, setterName) ? reinterpret_cast<PFN_vkVoidFunction>(mockSet) : nullptr;
}
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL mockInstance(VkInstance, const char *name) {
  return instanceExposes && !std::strcmp(name, setterName) ? reinterpret_cast<PFN_vkVoidFunction>(mockSet) : nullptr;
}
VKAPI_ATTR VkResult VKAPI_CALL mockPresent(VkQueue, const VkPresentInfoKHR *) { return VK_SUCCESS; }
void require(bool value, const char *message) { if (!value) throw std::runtime_error(message); }
struct PreviousCounter {
  uint32_t magic, version;
  int32_t pid;
  uint32_t presentMode;
  uint64_t real, output;
};
static_assert(sizeof(PreviousCounter) == offsetof(OdvkFgCuenta, reflexDeviceMode));
static_assert(offsetof(PreviousCounter, output) == offsetof(OdvkFgCuenta, salida));
}
int main() {
  void *deviceKey = &deviceKey, *instanceKey = &instanceKey;
  auto device = reinterpret_cast<VkDevice>(&deviceKey);
  auto instance = reinterpret_cast<VkInstance>(&instanceKey);
  auto queue = reinterpret_cast<VkQueue>(&deviceKey);
  Dispositivo table;
  table.gdpa = mockDevice;
  table.present = mockPresent;
  table.gamePci = 0x300;
  g_dev[deviceKey] = &table;
  g_inst[instanceKey].gipa = mockInstance;
  require(!GetDeviceProcAddr(device, setterName) && !GetInstanceProcAddr(instance, setterName), "absent extension must remain unavailable");
  instanceExposes = true;
  auto set = reinterpret_cast<PFN_vkSetLatencySleepModeNV>(GetInstanceProcAddr(instance, setterName));
  require(set && !GetDeviceProcAddr(device, setterName), "instance-wide availability cannot enable a device extension");
  std::array<VkSwapchainKHR, 2> swaps{reinterpret_cast<VkSwapchainKHR>(0x31), reinterpret_cast<VkSwapchainKHR>(0x32)};
  VkLatencySleepModeInfoNV info{VK_STRUCTURE_TYPE_LATENCY_SLEEP_MODE_INFO_NV};
  info.lowLatencyMode = VK_TRUE;
  require(set(device, swaps[0], &info) == VK_ERROR_EXTENSION_NOT_PRESENT && !calls && !table.hasReflexMode, "mixed-device extension support");
  hasSetter = true;
  table.setLatencyMode = mockSet;
  require(GetDeviceProcAddr(device, setterName) == reinterpret_cast<PFN_vkVoidFunction>(set), "device and instance use the same hook");
  std::array<uint8_t, ODVK_FG_TAM> oldPage{};
  PreviousCounter old{ODVK_FG_MAGIA, ODVK_FG_VERSION, getpid(), 1, 17, 21};
  std::memcpy(oldPage.data(), &old, sizeof old);
  OdvkFgCuenta counter{};
  std::memcpy(&counter, oldPage.data(), sizeof counter);
  require(counter.reflexDeviceMode == 0 && counter.reales == 17 && counter.salida == 21, "legacy frame counter remains readable with an unknown mode");
  g_fgCuenta.store(&counter);
  const auto publish = [&](VkSwapchainKHR chain, bool both = false) {
    VkPresentInfoKHR p{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    uint32_t indices[2]{};
    p.swapchainCount = both ? 2 : 1, p.pSwapchains = both ? swaps.data() : &chain, p.pImageIndices = indices;
    const auto before = counter.reales;
    require(QueuePresentKHR(queue, &p) == VK_SUCCESS && counter.reales == before + 1 && counter.salida == 21, "the legacy frame counts continue normally");
    return __atomic_load_n(&counter.reflexDeviceMode, __ATOMIC_ACQUIRE);
  };
  require(publish(swaps[0]) == 0, "an earlier layer or swapchain without Reflex stays unknown");
  answer = VK_ERROR_INITIALIZATION_FAILED;
  require(set(device, swaps[0], &info) == answer && calls == 1 && !table.hasReflexMode && publish(swaps[0]) == 0, "rejecting a mode leaves no signal");
  answer = VK_SUCCESS;
  require(set(device, swaps[0], &info) == answer && latest == &info && latestChain == swaps[0], "arguments and driver result are forwarded");
  const auto on = publish(swaps[0]);
  require(reflexstate::mode(on) == reflexstate::On && reflexstate::split(on, 0x400) && !reflexstate::split(on, 0x300), "accepted Reflex is bound to its presenting GPU");
  require(!publish(swaps[1]) && !publish(swaps[0], true), "other or ambiguous swapchains cannot inherit the mode");
  info.lowLatencyBoost = VK_TRUE;
  require(set(device, swaps[0], &info) == VK_SUCCESS && reflexstate::mode(publish(swaps[0])) == reflexstate::Boost, "boost is distinct");
  answer = VK_ERROR_DEVICE_LOST;
  require(set(device, swaps[0], nullptr) == answer && reflexstate::mode(publish(swaps[0])) == reflexstate::Boost, "a failed reset retains the previously accepted mode");
  answer = VK_SUCCESS;
  require(set(device, swaps[0], nullptr) == answer && !latest && reflexstate::mode(publish(swaps[0])) == reflexstate::Off, "a successful null reset turns Reflex off");
  g_fgCuenta.store(nullptr);
  g_dev.clear();
  g_inst.clear();
  std::puts("PASS Reflex Vulkan dispatch, mixed devices, per-swapchain presentation and legacy counter");
}
