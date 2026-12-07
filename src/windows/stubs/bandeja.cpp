/* Windows stub for M0 of docs/PORT-WINDOWS.md: the seam links and says "not available" until the real implementation lands. */
#include "bandeja.h"

Bandeja::~Bandeja() { quitar(); }
bool Bandeja::poner(std::string *err) {
  if (err) *err = "the tray icon is not implemented on Windows yet";
  return false;
}
void Bandeja::quitar() {}
void Bandeja::atender() {}
void Bandeja::menuChanged() { ++menuRevision_; }
void Bandeja::menuStates() {}
