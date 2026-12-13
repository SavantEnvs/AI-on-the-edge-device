// Path-traversal oracle for the upstream file-writing code (zip-slip, CWE-22).
//
// build.sh redirects the libc file calls of the UPSTREAM objects only (fopen, fopen64, freopen,
// freopen64, remove, unlink, rename, mkdir) to the fs_guard_* functions in fs_guard.cpp with
// `objcopy --redefine-sym`; libFuzzer, the sanitizer runtimes and the harness keep the real libc.
// While armed, every such call whose path, normalised (made absolute, ".", ".." and "//" collapsed;
// the guarded code cannot create symlinks), is not inside the armed root directory or equal to
// the one extra allowed file calls abort() BEFORE touching the file system. Disarmed (the
// default), the calls go straight through.
#pragma once
#include <string>

void fs_guard_arm(const std::string &root_dir, const std::string &extra_file);
void fs_guard_disarm();
// The normalised absolute form of a path, as the guard compares it.
std::string fs_guard_normalize(const std::string &path);
