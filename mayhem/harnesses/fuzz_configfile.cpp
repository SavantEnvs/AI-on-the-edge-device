// config.ini reader: ConfigFile walks the [Section] paragraphs and key = value lines that every
// flow class's ReadParameter() consumes, and ZerlegeZeile() splits each line into tokens the same
// way ReadParameter() does.
#include "fuzz_common.h"
#include "configFile.h"
#include "Helper.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
  fuzz_quiet_logs();
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  const std::string &path = fuzz_scratch_file(".ini");
  fuzz_write_file(path, data, size);
  ConfigFile cf(path);
  std::string line;
  bool disabled = false, eof = false;
  if (!cf.GetNextParagraph(line, disabled, eof)) return 0;
  do {
    while (cf.getNextLine(&line, disabled, eof) && !cf.isNewParagraph(line)) {
      std::vector<std::string> parts = ZerlegeZeile(line);
      if (!parts.empty()) {
        std::string key = toUpper(parts[0]);
        (void)key;
      }
    }
  } while (!eof && cf.isNewParagraph(line));
  return 0;
}
