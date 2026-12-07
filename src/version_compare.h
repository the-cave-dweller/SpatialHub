/* version_compare.h — (3.0.2) the version logic of SpatialHub's own updater, header-only so the plugin updater
   (plugin_updates.h) and its tests use exactly the same rules as `spatialhub update` (prefs::versionMasNueva and
   prefs::versionFromReleaseTag call these). */
#pragma once

#include <string>

namespace versioncmp {

/* a > b, comparing number by number («2.10» > «2.9», «3.0.2» > «3.0», «3.0» == «3.0.0») */
inline bool newer(const std::string &a, const std::string &b) {
  size_t i = 0, j = 0;
  while (i < a.size() || j < b.size()) {
    long na = 0, nb = 0;
    while (i < a.size() && a[i] >= '0' && a[i] <= '9') na = na * 10 + (a[i++] - '0');
    while (j < b.size() && b[j] >= '0' && b[j] <= '9') nb = nb * 10 + (b[j++] - '0');
    if (na != nb) return na > nb;
    if (i < a.size()) i++;
    if (j < b.size()) j++;
  }
  return false;
}

/* the version of a release tag «<prefix>1.2.3» (SpatialHub's and the neural plugin's prefix is «v»), or "" when the tag is not
   one: only digits and dots after the prefix, at least one dot, at most 15 characters */
inline std::string fromTag(const std::string &tag, const std::string &prefix = "v") {
  if (tag.size() <= prefix.size() || tag.compare(0, prefix.size(), prefix) != 0) return {};
  const std::string version = tag.substr(prefix.size());
  if (version.size() < 3 || version.size() > 15 || version.front() == '.' || version.back() == '.' ||
      version.find("..") != std::string::npos || version.find('.') == std::string::npos ||
      version.find_first_not_of("0123456789.") != std::string::npos)
    return {};
  return version;
}

/* a distribution package's version as the package manager says it («1:3.17.0-1», «5.0.0-1.fc44») down to the upstream one («3.17.0») */
inline std::string upstreamOf(std::string v) {
  if (const size_t colon = v.find(':'); colon != std::string::npos) v = v.substr(colon + 1);
  if (const size_t dash = v.find('-'); dash != std::string::npos) v = v.substr(0, dash);
  if (const size_t plus = v.find('+'); plus != std::string::npos) v = v.substr(0, plus);
  if (!v.empty() && (v.front() == 'v' || v.front() == 'V')) v.erase(0, 1);
  while (!v.empty() && (v.back() == '.' || v.find_first_not_of("0123456789.") != std::string::npos)) v.pop_back();
  return v;
}

}  // namespace versioncmp
