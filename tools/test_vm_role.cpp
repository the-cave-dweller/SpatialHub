/* test_vm_role.cpp — the Windows port's role (src/vm_role.h): what each machine gets with role = auto, and what the setting
   and SPATIALHUB_ROLE change. Bare metal with Windows' own hypervisor must stay viewer; Guesthouse's QEMU/KVM guest (with or
   without Hyper-V's enlightenments), VMware, VirtualBox and Hyper-V guests go to provider.
   tools/test_vm_role.sh on Linux; the Windows CI runs it too and prints what it detects on the runner (not checked: it is
   whatever GitHub runs it on). */
#include "../src/vm_role.h"

#include <cstdio>

static int g_failed = 0, g_checks = 0;
#define CHECK(x)                                                                    \
  do {                                                                              \
    g_checks++;                                                                     \
    if (!(x)) g_failed++, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

using namespace vmrole;

namespace {

Probes bareMetal() {
  Probes p;
  p.biosManufacturer = "ASUS", p.biosProduct = "System Product Name";
  p.displays = 2;
  return p;
}

Probes bareMetalWithVbs() {   /* Windows 11 with memory integrity: Hyper-V under it */
  Probes p = bareMetal();
  p.hypervisorPresent = true, p.hypervisorVendor = "Microsoft Hv";
  return p;
}

Probes guesthouse() {   /* QEMU/KVM with Hyper-V's enlightenments, GPU-PV, an indirect display */
  Probes p;
  p.hypervisorPresent = true, p.hypervisorVendor = "Microsoft Hv", p.hypervisorVendor2 = "KVMKVMKVM";
  p.biosManufacturer = "QEMU", p.biosProduct = "Standard PC (Q35 + ICH9, 2009)";
  p.guesthouseAgent = true;
  p.displays = 1, p.indirectDisplays = 1;
  return p;
}

}  // namespace

int main() {
  CHECK(parseSetting("") == Setting::Auto);
  CHECK(parseSetting(" Auto ") == Setting::Auto);
  CHECK(parseSetting("viewer") == Setting::Viewer);
  CHECK(parseSetting("PROVIDER") == Setting::Provider);
  CHECK(parseSetting("off\n") == Setting::Off);
  CHECK(parseSetting("visor") == Setting::Unknown);

  CHECK(foreignHypervisor("KVMKVMKVM"));
  CHECK(foreignHypervisor("VMwareVMware"));
  CHECK(foreignHypervisor("VBoxVBoxVBox"));
  CHECK(foreignHypervisor("TCGTCGTCGTCG"));
  CHECK(!foreignHypervisor("Microsoft Hv"));
  CHECK(!foreignHypervisor(""));
  CHECK(virtualFirmware("QEMU", "Standard PC (Q35 + ICH9, 2009)"));
  CHECK(virtualFirmware("Microsoft Corporation", "Virtual Machine"));
  CHECK(virtualFirmware("innotek GmbH", "VirtualBox"));
  CHECK(virtualFirmware("VMware, Inc.", "VMware20,1"));
  CHECK(virtualFirmware("Red Hat", "KVM"));
  CHECK(!virtualFirmware("Microsoft Corporation", "Surface Pro 9"));
  CHECK(!virtualFirmware("ASUS", "System Product Name"));
  CHECK(!virtualFirmware("", ""));

  /* auto */
  Decision d = decide("", "", bareMetal());
  CHECK(d.role == Role::Viewer && !d.vm && d.source == "auto");
  d = decide("", "", bareMetalWithVbs());
  CHECK(d.role == Role::Viewer && !d.vm);   /* never provider for Windows' own hypervisor */
  d = decide("", "auto", guesthouse());
  CHECK(d.role == Role::Provider && d.vm);
  Probes kvmOnly;
  kvmOnly.hypervisorPresent = true, kvmOnly.hypervisorVendor = "KVMKVMKVM";
  CHECK(decide("", "", kvmOnly).role == Role::Provider);
  Probes enlightened;
  enlightened.hypervisorPresent = true, enlightened.hypervisorVendor = "Microsoft Hv", enlightened.hypervisorVendor2 = "KVMKVMKVM";
  d = decide("", "", enlightened);
  CHECK(d.role == Role::Provider && d.reason.find("behind Hyper-V") != std::string::npos);
  Probes hyperVGuest;
  hyperVGuest.hypervisorPresent = true, hyperVGuest.hypervisorVendor = "Microsoft Hv";
  hyperVGuest.biosManufacturer = "Microsoft Corporation", hyperVGuest.biosProduct = "Virtual Machine";
  CHECK(decide("", "", hyperVGuest).role == Role::Provider);
  Probes agentOnly = bareMetalWithVbs();
  agentOnly.guesthouseAgent = true;
  CHECK(decide("", "", agentOnly).role == Role::Provider);
  /* only remote displays on bare metal (someone on RDP): a hint, still viewer */
  Probes rdp = bareMetalWithVbs();
  rdp.displays = 1, rdp.indirectDisplays = 1;
  d = decide("", "", rdp);
  CHECK(d.role == Role::Viewer && d.reason.find("hint") != std::string::npos);

  /* the setting, then the environment over it */
  d = decide("", "viewer", guesthouse());
  CHECK(d.role == Role::Viewer && d.vm && d.source == "serve.conf");
  d = decide("", "provider", bareMetal());
  CHECK(d.role == Role::Provider && d.source == "serve.conf");
  d = decide("", "off", bareMetal());
  CHECK(d.role == Role::Off);
  d = decide("viewer", "provider", guesthouse());
  CHECK(d.role == Role::Viewer && d.source == "SPATIALHUB_ROLE");
  d = decide("auto", "viewer", guesthouse());
  CHECK(d.role == Role::Provider && d.source == "SPATIALHUB_ROLE");
  d = decide("nonsense", "viewer", guesthouse());
  CHECK(d.role == Role::Viewer && d.source == "serve.conf" && d.reason.find("not a role") != std::string::npos);
  d = decide("", "nonsense", guesthouse());
  CHECK(d.role == Role::Provider && d.source == "auto");
  CHECK(describe(decide("", "", guesthouse())).rfind("role provider (auto): ", 0) == 0);

#ifdef _WIN32
  const Probes here = probeThisMachine();
  std::printf("this machine: hypervisor %d \"%s\" \"%s\", firmware \"%s\" / \"%s\", agent %d, displays %d (%d indirect)\n  %s\n",
              here.hypervisorPresent, here.hypervisorVendor.c_str(), here.hypervisorVendor2.c_str(), here.biosManufacturer.c_str(),
              here.biosProduct.c_str(), here.guesthouseAgent, here.displays, here.indirectDisplays, describe(decide("", "", here)).c_str());
#endif
  std::printf("%s: %d checks, %d failed\n", g_failed ? "FAILED" : "all ok", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
