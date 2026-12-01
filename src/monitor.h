#pragma once
/* (v1.17) What can be monitored next to the FPS box (Rodolfo: «un dropdown de otras cosas que se puedan
   monitorear, como uso de cada gpu (listada por separado), y algunas como las de mangohud»): each card (its usage and, if
   asked for, its temperature, memory and power), the processor (usage and temperature), the system memory and the game's
   frame time.
   NVIDIA cards through NVML (libnvidia-ml, loaded on the fly: no CUDA context or memory on the card; without it, nothing),
   AMD ones through what amdgpu reports in sysfs, the processor and memory through /proc and hwmon. None of this launches
   processes. The choice goes in serve.conf as `monitor = key,key,...` and the panel sends it to the viewer with the
   `monitor` command. */
#include <atomic>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace monitor {

struct Tarjeta {
  std::string clave;      /* "gpu:GPU-…" (NVML's UUID) or "gpu:amd:0000:03:00.0" */
  std::string nombre;     /* short: «RTX 5080» */
  int uso = -1;           /* % */
  double tempC = -1.0;
  long usadaMiB = -1, totalMiB = -1;
  double vatios = -1.0;
};

struct Lectura {
  std::vector<Tarjeta> tarjetas;
  double cpu = -1.0;      /* % of the whole processor, since the previous reading */
  double cpuTempC = -1.0;
  long ramUsadaMiB = -1, ramTotalMiB = -1;
};

/* the keys of what is not a card */
inline const char *const kTemp = "temp", *const kVram = "vram", *const kVatios = "vatios", *const kCpu = "cpu",
                         *const kCpuTemp = "cputemp", *const kRam = "ram", *const kMs = "ms";

/* a whole reading right now (the processor's first one gives -1: another one is needed for the usage) */
Lectura leer();
/* `monitor = a,b,c` <-> the set (empty or «no» = nothing) */
std::set<std::string> deTexto(const std::string &t);
std::string aTexto(const std::set<std::string> &s);

/* the viewer's sampling: a thread that reads once per second while something is chosen */
class Muestreo {
public:
  ~Muestreo();
  void pedir(bool hayAlgo);   /* starts the thread the first time something is chosen */
  Lectura ultima();
  long vuelta() const { return vuelta_.load(); }   /* how many readings so far: changes when there is a new one */
private:
  std::thread hilo_;
  std::mutex m_;
  Lectura ultima_;
  std::atomic<bool> fin_{false}, quiere_{false};
  std::atomic<long> vuelta_{0};
};

}  // namespace monitor
