/* (3.2.32) A card that asks for a reset.

   MEASURED on Rodolfo's computer on 12 Dec 2026 (kernel log and journal of that boot): at 10:46 the RTX 4090 logged
   `Xid 51 BAD_TSG` and `Xid 154, GPU recovery action changed from 0x0 (None) to 0x1`. From then on every new channel on
   that card was refused (202 `NV_ERR_RESET_REQUIRED` lines in the minutes that followed): each viewer the service launched died with
   `vkCreateDevice: fallo de inicialización` or went on without depth with `CUDA failure 46: CUDA-capable device(s) is/are
   busy or unavailable`, while what was already open (KWin, Plasma) kept working. Nothing told him why: «abrí un video en
   mpv y ya no puedo abrir otros». The driver does say it:

     $ nvidia-smi --query-gpu=index,name,gpu_recovery_action --format=csv,noheader
     0, NVIDIA GeForce RTX 4090, Reset
     1, NVIDIA GeForce RTX 5080, None

   Here: that question, asked apart (a stuck card can hang nvidia-smi) and only when the service has a reason to (a 3D
   session has just ended: the card was awake anyway, so a laptop's sleeping card is not woken up to be asked). A driver
   without the field answers with an error line and no card: nothing is said. */
#pragma once

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace gpuhealth {

struct Card {
  int index = -1;
  std::string name;     /* as nvidia-smi gives it: "NVIDIA GeForce RTX 4090" */
  std::string action;   /* "None", "Reset", "Reboot", "Drain P2P", "Drain and Reset"; anything else is kept as it came */
};

inline std::string trim(const std::string &s) {
  const size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return {};
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

/* The lines of `--format=csv,noheader`: «index, name, action». A line that is not that (the error of a driver without the
   field, a header, an empty one) gives no card */
inline std::vector<Card> parse(const std::string &text) {
  std::vector<Card> cards;
  size_t from = 0;
  while (from <= text.size()) {
    size_t to = text.find('\n', from);
    if (to == std::string::npos) to = text.size();
    const std::string line = text.substr(from, to - from);
    from = to + 1;
    const size_t c1 = line.find(','), c2 = line.rfind(',');
    if (c1 == std::string::npos || c2 == c1) continue;
    const std::string idx = trim(line.substr(0, c1));
    if (idx.empty() || idx.find_first_not_of("0123456789") != std::string::npos) continue;
    Card c;
    c.index = std::atoi(idx.c_str());
    c.name = trim(line.substr(c1 + 1, c2 - c1 - 1));
    c.action = trim(line.substr(c2 + 1));
    if (c.name.empty()) continue;
    cards.push_back(c);
  }
  return cards;
}

/* The driver's recovery actions that leave the card unusable for new work until it is reset (NVML: GPU reset, node reboot,
   drain and reset). Only these: "None", "N/A", "[N/A]" or a text not known here say nothing */
inline bool needsReset(const Card &c) {
  std::string a;
  for (char ch : c.action) a += (char)std::tolower((unsigned char)ch);
  return a.find("reset") != std::string::npos || a.find("reboot") != std::string::npos || a.find("drain") != std::string::npos;
}

/* The names of the cards that ask for it, joined ("" when none does): what the notice says and its once-per-state key */
inline std::string askingForReset(const std::vector<Card> &cards) {
  std::string names;
  for (const Card &c : cards)
    if (needsReset(c)) names += (names.empty() ? "" : ", ") + c.name;
  return names;
}

inline const char *kCommand =
    "timeout -k 1 5 nvidia-smi --query-gpu=index,name,gpu_recovery_action --format=csv,noheader 2>/dev/null";

/* Asks the driver (blocks up to five seconds: call it from a thread of its own). Without nvidia-smi, empty */
inline std::vector<Card> ask(const std::string &command = kCommand) {
  std::string out;
  if (FILE *p = ::popen(command.c_str(), "r")) {
    char buf[512];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof buf, p)) > 0 && out.size() < 64 * 1024) out.append(buf, n);
    ::pclose(p);
  }
  return parse(out);
}

/* The question asked apart: request() from the loop, take() gives each answer once. One question at a time: a request while
   another is on its way is dropped (the one on its way answers the same) */
class Watch {
public:
  explicit Watch(std::string command = kCommand) : command_(std::move(command)) {}
  void request() {
    {
      std::lock_guard<std::mutex> g(m_);
      if (busy_) return;
      busy_ = true;
    }
    std::thread([this] {
      std::vector<Card> cards = ask(command_);
      std::lock_guard<std::mutex> g(m_);
      cards_ = std::move(cards), ready_ = true, busy_ = false;
    }).detach();
  }
  bool take(std::vector<Card> &cards) {
    std::lock_guard<std::mutex> g(m_);
    if (!ready_) return false;
    cards = std::move(cards_), cards_.clear(), ready_ = false;
    return true;
  }

private:
  std::string command_;
  std::mutex m_;
  bool busy_ = false, ready_ = false;
  std::vector<Card> cards_;
};

/* What the loop does with an answer: `said` is the state already told ("" = none). Returns the names to tell now, or "" when
   there is nothing new; cards that answer and are well again clear the state, so a later failure is told again */
inline std::string newlyAsking(const std::vector<Card> &cards, std::string &said) {
  if (cards.empty()) return {};   /* no answer (no nvidia-smi, it hung, a driver without the field): nothing is known */
  const std::string names = askingForReset(cards);
  if (names == said) return {};
  said = names;
  return names;
}

}  // namespace gpuhealth
