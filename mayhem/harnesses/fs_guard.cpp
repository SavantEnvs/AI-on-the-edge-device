// See fs_guard.h.
#include "fs_guard.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

static bool g_armed = false;
static std::string g_root;   // normalised, no trailing '/'
static std::string g_extra;  // normalised

std::string fs_guard_normalize(const std::string &path) {
  std::string p = path;
  if (p.empty() || p[0] != '/') {
    char cwd[4096];
    if (!getcwd(cwd, sizeof cwd)) abort();
    p = std::string(cwd) + "/" + p;
  }
  std::vector<std::string> parts;
  size_t i = 0;
  while (i <= p.size()) {
    size_t j = p.find('/', i);
    if (j == std::string::npos) j = p.size();
    std::string c = p.substr(i, j - i);
    if (c == "..") {
      if (!parts.empty()) parts.pop_back();
    } else if (!c.empty() && c != ".") {
      parts.push_back(c);
    }
    i = j + 1;
  }
  std::string out;
  for (const std::string &c : parts) out += "/" + c;
  return out.empty() ? "/" : out;
}

void fs_guard_arm(const std::string &root_dir, const std::string &extra_file) {
  g_root = fs_guard_normalize(root_dir);
  g_extra = fs_guard_normalize(extra_file);
  g_armed = true;
}

void fs_guard_disarm() { g_armed = false; }

static void check(const char *path) {
  if (!g_armed || !path) return;
  std::string n = fs_guard_normalize(path);
  if (n == g_extra || n == g_root) return;
  if (g_root == "/" || (n.size() > g_root.size() && n.compare(0, g_root.size(), g_root) == 0 &&
                        n[g_root.size()] == '/'))
    return;
  g_armed = false;
  fprintf(stderr, "fs_guard: path traversal: \"%s\" resolves to %s, outside %s\n", path, n.c_str(),
          g_root.c_str());
  abort();
}

extern "C" {
FILE *fs_guard_fopen(const char *p, const char *m) { check(p); return fopen(p, m); }
FILE *fs_guard_fopen64(const char *p, const char *m) { check(p); return fopen64(p, m); }
FILE *fs_guard_freopen(const char *p, const char *m, FILE *s) { check(p); return freopen(p, m, s); }
FILE *fs_guard_freopen64(const char *p, const char *m, FILE *s) { check(p); return freopen64(p, m, s); }
int fs_guard_remove(const char *p) { check(p); return remove(p); }
int fs_guard_unlink(const char *p) { check(p); return unlink(p); }
int fs_guard_rename(const char *a, const char *b) { check(a); check(b); return rename(a, b); }
int fs_guard_mkdir(const char *p, mode_t m) { check(p); return mkdir(p, m); }
}
