/* prueba_teclas.cpp — the ramp and single-eye pattern keys, without opening any window (v0.59).
   Calls tuningKey() as the viewers do and looks at the numbers it leaves in WeaveTuning: the coarse step of `[` `]` `;`
   `'` (0.0004), the fine one with Shift (0.00002), that the GL viewer (which passes no modifiers) stays coarse, the cycle
   of `b` through 0 -> 1 -> 2 -> 0 and that `8` turns everything off.

   session.cpp also brings the start-up of the panel, the lens and the scaler; the test does not call them, so it is built
   with separate sections and the linker drops what is not used:
     F=build/CMakeFiles/odysseyvk.dir/flags.make
     D=$(grep CXX_DEFINES $F | cut -d= -f2-); I=$(grep CXX_INCLUDES $F | cut -d= -f2-)
     for f in session util; do eval g++ -std=c++17 -ffunction-sections -fdata-sections $D $I \
       -c src/$f.cpp -o /tmp/$f.o; done
     g++ -std=c++17 -Isrc tools/prueba_teclas.cpp /tmp/session.o /tmp/util.o -lglfw -Wl,--gc-sections \
       -o /tmp/teclas && /tmp/teclas
   Exits with 0 if everything adds up and with the number of failures otherwise. */
#include "session.h"
#include "weave.h"
#include <GLFW/glfw3.h>
#include <cmath>
#include <cstdio>
static int fallos = 0;
static void ver(bool ok, const char *que) { std::printf("%s %s\n", ok ? "OK  " : "FALLA", que); if (!ok) fallos++; }
int main() {
  WeaveTuning t; const char *tag = nullptr;
  tuningKey(t, GLFW_KEY_RIGHT_BRACKET, &tag, 0);
  ver(std::fabs(t.rampaDX - 0.0004f) < 1e-9f, "] sin Mayus suma 0,0004"); std::printf("     tag: %s\n", tag);
  tuningKey(t, GLFW_KEY_LEFT_BRACKET, &tag, GLFW_MOD_SHIFT);
  ver(std::fabs(t.rampaDX - 0.00038f) < 1e-8f, "Mayus+[ resta 0,00002"); std::printf("     tag: %s\n", tag);
  for (int i = 0; i < 19; i++) tuningKey(t, GLFW_KEY_LEFT_BRACKET, &tag, GLFW_MOD_SHIFT);
  ver(t.rampaDX == 0.0f, "20 pasos finos deshacen uno grueso y quedan en cero exacto"); std::printf("     tag: %s\n", tag);
  tuningKey(t, GLFW_KEY_APOSTROPHE, &tag, GLFW_MOD_SHIFT);
  ver(std::fabs(t.rampaDY - 0.00002f) < 1e-9f && t.rampaDX == 0.0f, "Mayus+' mueve solo y"); std::printf("     tag: %s\n", tag);
  tuningKey(t, GLFW_KEY_SEMICOLON, &tag);   /* without mods: the GL viewer calls it like this */
  ver(std::fabs(t.rampaDY + 0.00038f) < 1e-8f, "; sin mods (visor GL) sigue en grueso");
  tuningKey(t, GLFW_KEY_B, &tag); ver(t.unOjo == 1, "b -> 1"); std::printf("     tag: %s\n", tag);
  tuningKey(t, GLFW_KEY_B, &tag); ver(t.unOjo == 2, "b -> 2"); std::printf("     tag: %s\n", tag);
  tuningKey(t, GLFW_KEY_B, &tag); ver(t.unOjo == 0, "b -> 0"); std::printf("     tag: %s\n", tag);
  tuningKey(t, GLFW_KEY_B, &tag); tuningKey(t, GLFW_KEY_8, &tag);
  ver(t.unOjo == 0 && t.rampaDX == 0.0f && t.rampaDY == 0.0f, "8 apaga el patron y las rampas");
  std::printf("%s\n", fallos ? "HAY FALLOS" : "todo bien");
  return fallos;
}
