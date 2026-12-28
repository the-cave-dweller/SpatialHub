// c++ -std=c++17 -Isrc tools/test_pad_symbols.cpp -o /tmp/test_pad_symbols
#include "pad_symbols.h"
#include <cassert>
#include <cstdio>

int main() {
  using namespace pad;
  using F = Family;
  assert(detectFamily(0x054c, "Wireless Controller", "") == F::PlayStation);
  assert(detectFamily(0, "Wireless Controller", "playstation") == F::PlayStation);
  assert(detectFamily(0, "Sony DualSense Edge", "") == F::DualSense);
  assert(detectFamily(0x054c, "Wireless Controller", "playstation", 0x0ce6) == F::DualSense);
  assert(detectFamily(0x054c, "Wireless Controller", "", 0x0df2) == F::DualSense);
  assert(detectFamily(0x054c, "Wireless Controller", "sony", 0x09cc) == F::PlayStation);
  assert(detectFamily(0, "Generic PlayStation Gamepad", "") == F::PlayStation);
  assert(detectFamily(0, "Generic X-Box wireless", "") == F::Xbox);
  assert(detectFamily(0, "Generic XBOX controller", "") == F::Xbox);
  assert(detectFamily(0, "Generic PS4 Gamepad", "") == F::PlayStation);
  assert(detectFamily(0, "DualShock 4", "") == F::PlayStation);
  assert(detectFamily(0x057e, "Pro Controller", "") == F::Nintendo);
  assert(detectFamily(0, "Joy-Con Pair", "") == F::Nintendo);
  assert(detectFamily(0x045e, "Virtual Xbox Controller", "") == F::Xbox);
  assert(detectFamily(0, "Generic Wireless Controller", "") == F::Xbox);
  assert(detectFamily(0x054c, "Xbox 360 (Steam Input)", "xpad") == F::Xbox);
  bool xboxOrder = false;
  assert(detectFamily(0, "Generic XBOX", "", 0, &xboxOrder) == F::Xbox && xboxOrder);
  assert(detectFamily(0, "Generic USB", "", 0, &xboxOrder) == F::Xbox && !xboxOrder);
  assert(parseFamily("other") == F::Xbox);
  const char *expected[][11] = {{"A","B","X","Y","LB","RB","LT","RT","View","Menu","Guide"},
                                {"×","○","□","△","L1","R1","L2","R2","Share","Options","PS"},
                                {"B","A","Y","X","L","R","ZL","ZR","-","+","Home"},
                                {"×","○","□","△","L1","R1","L2","R2","Create","Options","PS"}};
  for (auto family : {F::Xbox, F::PlayStation, F::Nintendo, F::DualSense}) {
    assert(parseFamily(familyName(family)) == family);
    for (int i = 0; i < kButtons; ++i) {
      auto button = static_cast<Button>(i);
      assert(fromName(name(button)) == i);
      auto text = std::string_view(symbol(family, button));
      assert(text == (button <= Guide ? expected[int(family)][i] : name(button)));
      assert(shape(text) == ((family == F::PlayStation || family == F::DualSense) && button <= Y ? i : -1));
    }
  }
  Bindings profile;
  assert(std::string_view(symbol(F::PlayStation, profile.input[B])) == "○");
  assert(std::string_view(symbol(F::PlayStation, profile.input[A])) == "×");
  profile.bind(B, X);
  assert(std::string_view(symbol(F::PlayStation, profile.input[B])) == "□");
  assert(std::string_view(symbol(F::Nintendo, profile.input[B])) == "Y");
  assert(prompt("A Apply · B Back", F::Nintendo) == "B Apply · A Back");
  assert(prompt("A Apply · B Back", F::PlayStation, profile, true) == "□ Apply · × Back");
  assert(prompt("Hold B to exit", F::PlayStation) == "Hold ○ to exit");
  assert(prompt("LB RB LT RT", F::Nintendo) == "L R ZL ZR");
  assert(prompt("A（下）・B（右）", F::PlayStation) == "×（下）・○（右）");
  std::puts("PASS controller families, positional symbols, remapping and saved codes");
}
