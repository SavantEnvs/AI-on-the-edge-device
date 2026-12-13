// wlan.ini parser: LoadWlanFromFile() reads SSID/password/hostname/IP/RSSI settings from the SD
// card at boot, and the web UI rewrites the same file through ChangeHostName()/ChangeRSSIThreshold().
#include "fuzz_common.h"
#include "read_wlanini.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
  fuzz_quiet_logs();
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  const std::string &path = fuzz_scratch_file(".ini");
  fuzz_write_file(path, data, size);
  wlan_config = {};  // global filled by the parser: reset so each input starts from defaults
  if (LoadWlanFromFile(path) == 0) {
    ChangeHostName(path, "fuzzhost");
    ChangeRSSIThreshold(path, -70);
  }
  return 0;
}
