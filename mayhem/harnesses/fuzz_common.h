// Shared helpers for the AI-on-the-edge-device harnesses: the upstream APIs read files by path,
// so each input is written to a private scratch file under $TMPDIR (default /tmp) first.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <unistd.h>
#include <ftw.h>
#include "ClassLogFile.h"

static inline std::string fuzz_tmpdir() {
  const char *t = getenv("TMPDIR");
  return (t && *t) ? std::string(t) : std::string("/tmp");
}

// A scratch file created once per process; its content is replaced by every input.
static inline const std::string &fuzz_scratch_file(const char *suffix) {
  static std::string path;
  if (path.empty()) {
    std::string tmpl = fuzz_tmpdir() + "/aiedge-XXXXXX" + suffix;
    std::string buf = tmpl;
    int fd = mkstemps(&buf[0], (int)strlen(suffix));
    if (fd < 0) abort();
    close(fd);
    path = buf;
  }
  return path;
}

static inline void fuzz_write_file(const std::string &path, const uint8_t *data, size_t size) {
  FILE *f = fopen(path.c_str(), "wb");
  if (!f) abort();
  if (size && fwrite(data, 1, size, f) != size) abort();
  fclose(f);
}

static int fuzz_rm_cb(const char *p, const struct stat *, int, struct FTW *) { return remove(p); }
static inline void fuzz_rm_rf(const std::string &dir) { nftw(dir.c_str(), fuzz_rm_cb, 16, FTW_DEPTH | FTW_PHYS); }

// The device logs to /sdcard/log; keep logging off so no input depends on (or writes) log files.
static inline void fuzz_quiet_logs() { LogFile.setLogLevel(ESP_LOG_NONE); }
