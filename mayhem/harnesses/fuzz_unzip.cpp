// OTA / upload ZIP extraction: unzip_file() (file-server "unzip" of an uploaded archive) and
// unzip_firmware() (OTA update.zip: firmware.bin + html/ + config-initial/ split), both on top of
// the bundled miniz reader. Each input gets a fresh output directory that is removed afterwards.
// Neither function strips ".." from entry names, so fs_guard (fs_guard.h) is armed around them:
// any upstream file call that leaves the per-input output directory (or reads anything but the
// input zip) aborts as a path-traversal defect before it touches the file system.
#include "fuzz_common.h"
#include "fs_guard.h"
#include "server_help.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
  fuzz_quiet_logs();
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  const std::string &zip = fuzz_scratch_file(".zip");
  fuzz_write_file(zip, data, size);
  std::string tmpl = fuzz_tmpdir() + "/aiedge-out-XXXXXX";
  if (!mkdtemp(&tmpl[0])) abort();
  const std::string out = tmpl + "/";
  fs_guard_arm(tmpl, zip);
  unzip_file(zip, out);
  unzip_firmware(zip, out + "html_tmp/", out + "html/", out + "firmware/", out + "sd/", true);
  fs_guard_disarm();
  fuzz_rm_rf(tmpl);
  return 0;
}
