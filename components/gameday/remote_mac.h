#pragma once

// The WiZmote's address as Home Assistant's WizMote MAC Address sends it
// (firmware/pages/wizmote.yaml). Pure, no ESPHome includes, so the host tests
// cover it.

#include <string>

namespace espn {

constexpr size_t kRemoteMacLen = 17;  // aa:bb:cc:dd:ee:ff

// "AA-BB-CC-DD-EE-FF" -> "aa:bb:cc:dd:ee:ff": capitals and dashes are fine,
// since that is how routers and labels write one. "" for anything else, so a
// typo never takes the place of the paired remote.
inline std::string remote_mac(const std::string &v) {
  if (v.size() != kRemoteMacLen)
    return "";
  std::string out = v;
  for (size_t i = 0; i < kRemoteMacLen; i++) {
    char &c = out[i];
    if (i % 3 == 2) {
      if (c != ':' && c != '-')
        return "";
      c = ':';
      continue;
    }
    if (c >= 'A' && c <= 'F')
      c = (char) (c - 'A' + 'a');
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
      return "";
  }
  return out;
}

// What the text entity goes to after it was set to v while `paired` was in
// use ("" since a restart, before any): v itself when it can stay as it is, the
// same address as the panel writes it, or the one it had.
inline std::string remote_mac_after(const std::string &v, const std::string &paired) {
  const std::string mac = remote_mac(v);
  if (!mac.empty())
    return mac;
  return paired.empty() ? "00:00:00:00:00:00" : paired;
}

}  // namespace espn
