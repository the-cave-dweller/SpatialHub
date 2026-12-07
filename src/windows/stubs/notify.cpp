/* Windows stub for M0 of docs/PORT-WINDOWS.md: the seam links and says "not available" until the real implementation lands. */
#include "notify.h"

Notifier::~Notifier() = default;
bool Notifier::open(std::string *err) {
  if (err) *err = "notifications are not implemented on Windows yet";
  return false;
}
void Notifier::setOnAction(ActionFn fn) { onAction_ = std::move(fn); }
bool Notifier::send(const std::string &, const std::string &, const std::string &,
                    const std::vector<std::pair<std::string, std::string>> &, std::string *err) {
  if (err) *err = "notifications are not implemented on Windows yet";
  return false;
}
bool Notifier::remove(const std::string &) { return false; }
void Notifier::dispatchAction(const std::string &id, const std::string &action) {
  if (onAction_) onAction_(id, action);
}
int Notifier::fd() const { return -1; }
int Notifier::process() { return 0; }
void Notifier::flush() const {}
