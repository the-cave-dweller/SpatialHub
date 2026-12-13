// Exercise the real layer dispatch and frame-counter readers without any physical device.
#include "../capa/spatialhub_layer.cpp"

#include <array>
#include <cstddef>
#include <cmath>
#include <stdexcept>

namespace {
const char *const setterName = "vkSetLatencySleepModeNV";
const char *const markerName = "vkSetLatencyMarkerNV";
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
int marked = 0;
const VkSetLatencyMarkerInfoNV *lastMarker = nullptr;
VkSwapchainKHR lastMarkerChain = VK_NULL_HANDLE;
VKAPI_ATTR void VKAPI_CALL mockMarker(VkDevice, VkSwapchainKHR chain, const VkSetLatencyMarkerInfoNV *info) {
  ++marked;
  lastMarker = info;
  lastMarkerChain = chain;
}
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL mockDevice(VkDevice, const char *name) {
  if (hasSetter && !std::strcmp(name, markerName)) return reinterpret_cast<PFN_vkVoidFunction>(mockMarker);
  return hasSetter && !std::strcmp(name, setterName) ? reinterpret_cast<PFN_vkVoidFunction>(mockSet) : nullptr;
}
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL mockInstance(VkInstance, const char *name) {
  if (instanceExposes && !std::strcmp(name, markerName)) return reinterpret_cast<PFN_vkVoidFunction>(mockMarker);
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
static_assert(offsetof(OdvkFgCuenta, reflexFrames) == sizeof(PreviousCounter) + sizeof(uint64_t));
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
  require(!GetDeviceProcAddr(device, markerName) && !GetInstanceProcAddr(instance, markerName), "a driver without NV low latency has no marker hook");
  instanceExposes = true;
  auto set = reinterpret_cast<PFN_vkSetLatencySleepModeNV>(GetInstanceProcAddr(instance, setterName));
  require(set && !GetDeviceProcAddr(device, setterName), "instance-wide availability cannot enable a device extension");
  std::array<VkSwapchainKHR, 2> swaps{reinterpret_cast<VkSwapchainKHR>(0x31), reinterpret_cast<VkSwapchainKHR>(0x32)};
  VkLatencySleepModeInfoNV info{VK_STRUCTURE_TYPE_LATENCY_SLEEP_MODE_INFO_NV};
  info.lowLatencyMode = VK_TRUE;
  require(set(device, swaps[0], &info) == VK_ERROR_EXTENSION_NOT_PRESENT && !calls && !table.hasReflexMode, "mixed-device extension support");
  const auto instanceMarker = reinterpret_cast<PFN_vkSetLatencyMarkerNV>(GetInstanceProcAddr(instance, markerName));
  require(instanceMarker && !GetDeviceProcAddr(device, markerName), "a second GPU may expose the marker only at instance level");
  VkSetLatencyMarkerInfoNV unavailable{VK_STRUCTURE_TYPE_SET_LATENCY_MARKER_INFO_NV};
  unavailable.presentID = 9, unavailable.marker = VK_LATENCY_MARKER_SIMULATION_START_NV;
  instanceMarker(device, swaps[0], &unavailable);
  require(marked == 0, "an unavailable marker does not call a null dispatch");
  hasSetter = true;
  table.setLatencyMode = mockSet;
  table.setMarker = mockMarker;
  require(GetDeviceProcAddr(device, setterName) == reinterpret_cast<PFN_vkVoidFunction>(set), "device and instance use the same hook");
  std::array<uint8_t, ODVK_FG_TAM> oldPage{};
  PreviousCounter old{ODVK_FG_MAGIA, ODVK_FG_VERSION, getpid(), 1, 17, 21};
  std::memcpy(oldPage.data(), &old, sizeof old);
  OdvkFgCuenta counter{};
  std::memcpy(&counter, oldPage.data(), sizeof counter);
  require(counter.reflexDeviceMode == 0 && counter.reales == 17 && counter.salida == 21, "legacy frame counter remains readable with an unknown mode");
  const uint64_t oldReflex = reflexstate::signal(reflexstate::Boost, table.gamePci);
  std::memcpy(oldPage.data() + sizeof(PreviousCounter), &oldReflex, sizeof oldReflex);
  OdvkFgCuenta previousRelease{};
  std::memcpy(&previousRelease, oldPage.data(), sizeof previousRelease);
  require(previousRelease.reflexDeviceMode == oldReflex && !previousRelease.reflexFrames && !previousRelease.reflexRenderWork && previousRelease.reales == old.real,
          "a 3.2.90 counter can still report Reflex without claiming native simulation samples");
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
  const auto marker = reinterpret_cast<PFN_vkSetLatencyMarkerNV>(GetDeviceProcAddr(device, markerName));
  require(marker && marker != mockMarker, "the real layer intercepts supported latency markers");
  const auto mark = [&](VkSwapchainKHR chain, uint64_t id, VkLatencyMarkerNV kind) {
    VkSetLatencyMarkerInfoNV event{VK_STRUCTURE_TYPE_SET_LATENCY_MARKER_INFO_NV};
    event.presentID = id;
    event.marker = kind;
    const int count = marked;
    marker(device, chain, &event);
    require(marked == count + 1 && lastMarker == &event && lastMarkerChain == chain && event.presentID == id && event.marker == kind,
            "the driver receives every original marker unchanged");
  };
  const auto word = [&] { return __atomic_load_n(&counter.reflexFrames, __ATOMIC_ACQUIRE); };
  float simulations = 0, output = 0;
  require(!word() && !reflexstate::rates(0, 0, 3.003, simulations, output), "the older shared page has no simulation counter");
  uint64_t nextId = 1001;
  const auto renderWork = [&] { return __atomic_load_n(&counter.reflexRenderWork, __ATOMIC_RELAXED); };
  const auto checkWindow = [&](VkSwapchainKHR chain, unsigned presentsPerSimulation, bool extraWork) {
    mark(chain, ++nextId, VK_LATENCY_MARKER_SIMULATION_START_NV);
    publish(chain);
    const uint64_t before = word(), workBefore = renderWork();
    for (int i = 0; i < 180; ++i) {
      const uint64_t id = ++nextId;
      mark(chain, id, VK_LATENCY_MARKER_SIMULATION_START_NV);
      mark(chain, id, VK_LATENCY_MARKER_SIMULATION_START_NV);
      mark(chain, id, VK_LATENCY_MARKER_SIMULATION_END_NV);
      if (extraWork) mark(chain, id, VK_LATENCY_MARKER_OUT_OF_BAND_RENDERSUBMIT_START_NV);
      for (unsigned j = 0; j < presentsPerSimulation; ++j) {
        mark(chain, id, VK_LATENCY_MARKER_PRESENT_START_NV);
        publish(chain);
      }
    }
    const uint64_t after = word();
    require(reflexstate::rates(before, after, 3.003, simulations, output), "a complete sample contains measured rates");
    require(std::fabs(simulations * 3.003 - 180.0) < 0.001 && std::fabs(output * 3.003 - 180.0 * presentsPerSimulation) < 0.001,
            "duplicate or non-simulation markers cannot double the original FPS");
    const float generated = reflexstate::generatedRate(before, after, workBefore, renderWork(), 3.003);
    if (presentsPerSimulation == 1)
      require(generated == 0, "equal count without out-of-band jobs means zero generated");
    else if (extraWork)
      require(std::fabs(generated * 3.003 - 180.0) < 0.001, "180 extra jobs substantiate 180 generated pictures");
    else
      require(generated < 0, "extra presentations alone are insufficient to identify generated pictures");
    require(reflexstate::generatedRate(before, after, workBefore, renderWork() ^ (uint64_t{1} << 32), 3.003) < 0,
            "torn publications do not imply a generated rate");
    return after;
  };
  const uint64_t firstChain = checkWindow(swaps[0], 2, true);
  checkWindow(swaps[0], 2, false);
  checkWindow(swaps[0], 1, false);
  const uint64_t secondChain = checkWindow(swaps[1], 1, false);
  require(!reflexstate::rates(firstChain, secondChain, 3.003, simulations, output), "rates do not cross swapchains");
  mark(swaps[0], ++nextId, VK_LATENCY_MARKER_SIMULATION_START_NV);
  publish(swaps[0]);
  const uint64_t resumed = word();
  require((resumed >> 48) != (firstChain >> 48) && (resumed >> 48) != (secondChain >> 48),
          "returning to an earlier swapchain begins a new reader interval");
  mark(swaps[0], 1, VK_LATENCY_MARKER_SIMULATION_START_NV);
  publish(swaps[0]);
  require(word() && !reflexstate::rates(resumed, word(), 1.0, simulations, output),
          "restarting the source frame IDs cannot produce a rate spike");
  publish(swaps[0], true);
  require(!word() && !reflexstate::rates(secondChain, word(), 1.0, simulations, output), "ambiguous multi-swapchain presentation has no native rate");
  reflexstate::Frames rollover{};
  rollover.generation = 7;
  rollover.lastId = 1;
  rollover.simulations = (1u << 24) - 2;
  rollover.presents = (1u << 24) - 2;
  const auto beforeRollover = rollover.present();
  for (uint64_t id = 2; id <= 4; ++id) {
    rollover.simulation(id, 8);
    rollover.present();
  }
  const auto afterRollover = rollover.present();
  require(reflexstate::rates(beforeRollover, afterRollover, 1.0, simulations, output) && simulations == 3 && output == 4,
          "both 24-bit counters wrap without losing a frame");
  g_fgCuenta.store(nullptr);
  g_dev.clear();
  g_inst.clear();
  std::puts("PASS Reflex Vulkan dispatch, legacy counter, 180/360 and 180/180 native frames, rollover and swapchain changes");
}
