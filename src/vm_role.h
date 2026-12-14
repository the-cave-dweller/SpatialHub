/* vm_role.h — what SpatialHub on Windows does on this machine: the whole program, or only the game's side for a Linux
   SpatialHub that shows Windows inside a virtual machine (the coexistence design, docs/PORT-WINDOWS.md «Roles»).

     role = auto | viewer | provider | off      (serve.conf; SPATIALHUB_ROLE overrides it)

   viewer    everything, as on Linux: the hub and panel, the viewer, Weft, effects, depth, head tracking. Bare metal.
   provider  inside a VM whose screen a Linux SpatialHub shows and weaves: no interface, no presenter, no capture; lens, scaler
             and camera stay closed; the DirectX hook and its anticheat check stay on (the frames and depth go to Linux).
   off       nothing at all.
   auto      provider when a virtual machine is detected, viewer otherwise.

   Detecting a VM must never send bare metal to provider: Windows 11 with memory integrity runs on Hyper-V too, so the
   hypervisor bit and a «Microsoft Hv» vendor do not count. What counts: another hypervisor's vendor (KVM, QEMU's TCG, VMware,
   VirtualBox, Xen, Parallels, bhyve, ACRN, QNX), also behind Hyper-V's enlightenments (KVM answers at 0x40000100 then); a
   virtual machine's firmware strings (QEMU, VMware, VirtualBox, Xen, Parallels, Hyper-V's «Virtual Machine»); or Guesthouse's
   own agent. A machine with only indirect or remote displays is a hint written in the reason, never enough alone.

   Pure: the probes come in (src/windows/vm_probe.cpp reads them on Windows), so tools/test_vm_role.cpp tests every case on
   Linux and in the Windows CI. The VM-specific interface (the Linux hub talking to the guest) is not here yet. */
#pragma once

#include <string>

namespace vmrole {

enum class Role { Viewer, Provider, Off };
enum class Setting { Auto, Viewer, Provider, Off, Unknown };

inline const char *name(Role r) { return r == Role::Viewer ? "viewer" : r == Role::Provider ? "provider" : "off"; }

namespace detail {
inline std::string lowerTrim(const std::string &s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
  std::string out = s.substr(a, b - a);
  for (char &c : out)
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
  return out;
}
inline bool contains(const std::string &haystack, const char *needle) { return lowerTrim(haystack).find(needle) != std::string::npos; }
}  // namespace detail

/* the setting's text; empty is auto */
inline Setting parseSetting(const std::string &text) {
  const std::string t = detail::lowerTrim(text);
  if (t.empty() || t == "auto") return Setting::Auto;
  if (t == "viewer") return Setting::Viewer;
  if (t == "provider") return Setting::Provider;
  if (t == "off") return Setting::Off;
  return Setting::Unknown;
}

/* What is known about this machine */
struct Probes {
  bool hypervisorPresent = false;   /* CPUID 1, ECX bit 31 */
  std::string hypervisorVendor;     /* CPUID 0x40000000's twelve letters ("Microsoft Hv", "KVMKVMKVM"...) */
  std::string hypervisorVendor2;    /* CPUID 0x40000100's: KVM's own when it also offers Hyper-V's enlightenments */
  std::string biosManufacturer;     /* HKLM\HARDWARE\DESCRIPTION\System\BIOS: SystemManufacturer */
  std::string biosProduct;          /* and SystemProductName */
  bool guesthouseAgent = false;     /* Guesthouse's guest agent (its service or its key) */
  int displays = 0;                 /* display adapters attached to the desktop */
  int indirectDisplays = 0;         /* of them, indirect or remote ones (IddCx, RDP) */
};

/* another hypervisor than Windows' own */
inline bool foreignHypervisor(const std::string &vendor) {
  static const char *kVendors[] = {"kvmkvmkvm", "tcgtcgtcgtcg", "vmwarevmware", "vboxvboxvbox", "xenvmmxenvmm", "prl hyperv",
                                   "bhyve bhyve", "acrnacrnacrn", "qnxqvmbsqg", "lrpepyh  vr"};
  const std::string v = detail::lowerTrim(vendor);
  if (v.empty()) return false;
  for (const char *k : kVendors)
    if (v.find(k) != std::string::npos) return true;
  return false;
}

/* a virtual machine's firmware: QEMU (also «Standard PC (Q35 + ICH9...)»), VMware, VirtualBox, Xen, Parallels, Hyper-V's guests
   («Microsoft Corporation», «Virtual Machine»: a Surface says «Surface Pro 9»), KVM and oVirt */
inline bool virtualFirmware(const std::string &manufacturer, const std::string &product) {
  for (const char *k : {"qemu", "vmware", "innotek", "virtualbox", "xen", "parallels", "red hat", "ovirt", "bochs"})
    if (detail::contains(manufacturer, k)) return true;
  for (const char *k : {"virtual machine", "virtualbox", "vmware", "kvm", "standard pc (q35", "standard pc (i440fx", "hvm domu", "bochs"})
    if (detail::contains(product, k)) return true;
  return false;
}

struct Decision {
  Role role = Role::Viewer;
  bool vm = false;          /* a virtual machine was detected */
  std::string source;       /* "SPATIALHUB_ROLE", "serve.conf" or "auto" */
  std::string reason;       /* for the log and the panel: why */
};

/* `env` is SPATIALHUB_ROLE's value, `conf` serve.conf's `role` (both may be empty) */
inline Decision decide(const std::string &env, const std::string &conf, const Probes &p) {
  Decision d;
  std::string why;
  if (foreignHypervisor(p.hypervisorVendor)) d.vm = true, why = "hypervisor " + detail::lowerTrim(p.hypervisorVendor);
  else if (foreignHypervisor(p.hypervisorVendor2)) d.vm = true, why = "hypervisor " + detail::lowerTrim(p.hypervisorVendor2) + " behind Hyper-V's interface";
  else if (virtualFirmware(p.biosManufacturer, p.biosProduct)) d.vm = true, why = "firmware " + p.biosManufacturer + " / " + p.biosProduct;
  else if (p.guesthouseAgent) d.vm = true, why = "Guesthouse's guest agent";
  else if (p.hypervisorPresent) why = "no virtual machine (Windows' own hypervisor only)";
  else why = "no virtual machine";
  if (!d.vm && p.displays > 0 && p.indirectDisplays == p.displays) why += "; only indirect or remote displays (a hint, not enough)";

  /* the environment rules (a test, a shortcut with its own role), then serve.conf; a word that is no role counts as unset */
  const Setting fromEnv = parseSetting(env), fromConf = parseSetting(conf);
  Setting chosen = Setting::Auto;
  d.source = "auto";
  if (!detail::lowerTrim(env).empty() && fromEnv != Setting::Unknown) chosen = fromEnv, d.source = "SPATIALHUB_ROLE";
  else if (!detail::lowerTrim(conf).empty() && fromConf != Setting::Unknown) chosen = fromConf, d.source = "serve.conf";
  if (fromEnv == Setting::Unknown) why += "; SPATIALHUB_ROLE \"" + env + "\" is not a role";
  if (fromConf == Setting::Unknown) why += "; role \"" + conf + "\" is not a role";

  switch (chosen) {
    case Setting::Viewer: d.role = Role::Viewer; break;
    case Setting::Provider: d.role = Role::Provider; break;
    case Setting::Off: d.role = Role::Off; break;
    default: d.role = d.vm ? Role::Provider : Role::Viewer; break;
  }
  d.reason = why;
  return d;
}

/* the log's line: «role provider (auto): hypervisor kvmkvmkvm» */
inline std::string describe(const Decision &d) { return std::string("role ") + name(d.role) + " (" + d.source + "): " + d.reason; }

#ifdef _WIN32
/* (Windows) this machine's probes (src/windows/vm_probe.cpp) */
Probes probeThisMachine();
/* and the decision, with SPATIALHUB_ROLE from the environment and `conf` (serve.conf's `role`) */
Decision here(const std::string &conf);
#endif

}  // namespace vmrole
