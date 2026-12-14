/* anticheat_catalog.h — the Are We Anti-Cheat Yet catalog's Steam ids, from its games.json. Shared by Linux
   (src/anticheat.cpp) and Windows (src/windows/anticheat.cpp): only the reading of the document is here; downloading it and
   saving the ids file are each platform's. Reading the ids file is capa/anticheat.h: catalogListed. */
#pragma once

#include "json_mini.h"

#include <set>
#include <string>

namespace anticheat {

/* the Steam appids of the games that list at least one anticheat; false if `json` is not the catalog's array */
inline bool catalogIds(const std::string &json, std::set<std::string> &ids) {
  json::Value entries;
  if (!json::parse(json, entries) || !entries.isArray()) return false;
  for (const auto &entry : entries.items) {
    const auto *stores = entry.get("storeIds");
    const auto *protections = entry.get("anticheats");
    if (!stores || !protections || !protections->isArray() || protections->items.empty()) continue;
    const std::string id = stores->text("steam");
    if (isAppid(id)) ids.insert(id);
  }
  return true;
}

}  // namespace anticheat
