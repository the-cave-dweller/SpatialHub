// A card that asks for a reset (src/gpu_health.h): what nvidia-smi answered on Rodolfo's computer on 12 Dec 2026, what a driver
// without the field answers, and that the service tells each state once. No card is asked here: the command is a made-up one.
// g++ -std=c++20 -O1 -Wall -pthread -o /tmp/test_gpu_health tools/test_gpu_health.cpp && /tmp/test_gpu_health
#include "../src/gpu_health.h"

#include <chrono>
#include <cstdio>

static int fails = 0;
#define CHECK(c, ...)                         \
  do {                                        \
    if (!(c)) {                               \
      std::printf("FAIL %s:%d: ", __FILE__, __LINE__); \
      std::printf(__VA_ARGS__);               \
      std::printf("\n");                      \
      fails++;                                \
    }                                         \
  } while (0)

int main() {
  using namespace gpuhealth;

  /* his two cards that morning, as `--format=csv,noheader` printed them */
  {
    const std::vector<Card> c = parse("0, NVIDIA GeForce RTX 4090, Reset\n1, NVIDIA GeForce RTX 5080, None\n");
    CHECK(c.size() == 2, "two cards, got %zu", c.size());
    if (c.size() == 2) {
      CHECK(c[0].index == 0 && c[0].name == "NVIDIA GeForce RTX 4090" && c[0].action == "Reset", "first card: %d «%s» «%s»", c[0].index,
            c[0].name.c_str(), c[0].action.c_str());
      CHECK(needsReset(c[0]), "the 4090 asked for a reset");
      CHECK(!needsReset(c[1]), "the 5080 did not");
    }
    CHECK(askingForReset(c) == "NVIDIA GeForce RTX 4090", "names: «%s»", askingForReset(c).c_str());
  }
  /* healthy cards, and the answers that say nothing */
  CHECK(askingForReset(parse("0, NVIDIA GeForce RTX 4090, None\n1, NVIDIA GeForce RTX 5080, None\n")).empty(), "both well");
  CHECK(askingForReset(parse("0, NVIDIA GeForce GTX 1060, N/A\n")).empty(), "N/A says nothing");
  CHECK(askingForReset(parse("0, NVIDIA GeForce GTX 1060, [N/A]\n")).empty(), "[N/A] says nothing");
  CHECK(askingForReset(parse("0, Some Card, [Unknown Error]\n")).empty(), "an error text is not a reset");
  /* the other actions of the driver that leave the card out of work */
  CHECK(askingForReset(parse("0, Card A, Reboot\n1, Card B, Drain and Reset\n2, Card C, Drain P2P\n")) == "Card A, Card B, Card C",
        "reboot and drain: «%s»", askingForReset(parse("0, Card A, Reboot\n1, Card B, Drain and Reset\n2, Card C, Drain P2P\n")).c_str());
  /* a driver without the field, no driver at all, a header: no card */
  CHECK(parse("Field \"gpu_recovery_action\" is not a valid field to query.\n\n").empty(), "the error of a driver without the field");
  CHECK(parse("NVIDIA-SMI has failed because it couldn't communicate with the NVIDIA driver. Make sure that the latest NVIDIA driver is installed and running.\n")
            .empty(),
        "no driver");
  CHECK(parse("index, name, gpu_recovery_action\n").empty(), "a header is not a card");
  CHECK(parse("").empty(), "nothing");
  /* Windows line ends and no final line end */
  CHECK(askingForReset(parse("0, NVIDIA GeForce RTX 4090, Reset\r\n1, NVIDIA GeForce RTX 5080, None")) == "NVIDIA GeForce RTX 4090", "line ends");

  /* told once per state */
  {
    std::string said;
    const std::vector<Card> bad = parse("0, NVIDIA GeForce RTX 4090, Reset\n1, NVIDIA GeForce RTX 5080, None\n");
    const std::vector<Card> well = parse("0, NVIDIA GeForce RTX 4090, None\n1, NVIDIA GeForce RTX 5080, None\n");
    CHECK(newlyAsking(well, said).empty() && said.empty(), "well from the start: nothing");
    CHECK(newlyAsking(bad, said) == "NVIDIA GeForce RTX 4090", "the first time it is told");
    CHECK(newlyAsking(bad, said).empty(), "the second session that ends does not tell it again");
    CHECK(newlyAsking({}, said).empty() && said == "NVIDIA GeForce RTX 4090", "no answer keeps the state: «%s»", said.c_str());
    CHECK(newlyAsking(bad, said).empty(), "and it is still not told again");
    CHECK(newlyAsking(well, said).empty() && said.empty(), "well again: the state is cleared, nothing is told");
    CHECK(newlyAsking(bad, said) == "NVIDIA GeForce RTX 4090", "a later failure is told again");
    const std::vector<Card> both = parse("0, NVIDIA GeForce RTX 4090, Reset\n1, NVIDIA GeForce RTX 5080, Reset\n");
    CHECK(newlyAsking(both, said) == "NVIDIA GeForce RTX 4090, NVIDIA GeForce RTX 5080", "another card joins: told with both");
  }

  /* the question itself, with a made-up command */
  CHECK(askingForReset(ask("printf '0, NVIDIA GeForce RTX 4090, Reset\\n1, NVIDIA GeForce RTX 5080, None\\n'")) == "NVIDIA GeForce RTX 4090",
        "ask reads the command's output");
  CHECK(ask("/nonexistent/nvidia-smi --query-gpu=index 2>/dev/null").empty(), "without nvidia-smi: no card");
  {
    static Watch w("sleep 0.2; printf '0, NVIDIA GeForce RTX 4090, Reset\\n'");
    std::vector<Card> cards;
    CHECK(!w.take(cards), "nothing before asking");
    w.request();
    w.request();   /* dropped: one is on its way */
    CHECK(!w.take(cards), "the loop is not held while the driver answers");
    bool got = false;
    for (int i = 0; i < 100 && !got; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      got = w.take(cards);
    }
    CHECK(got && cards.size() == 1 && needsReset(cards[0]), "the answer arrives once it is ready");
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    CHECK(!w.take(cards), "each answer is given once, and the dropped request asked nothing");
  }

  if (fails) {
    std::printf("%d failures\n", fails);
    return 1;
  }
  std::printf("test_gpu_health: all passed\n");
  return 0;
}
