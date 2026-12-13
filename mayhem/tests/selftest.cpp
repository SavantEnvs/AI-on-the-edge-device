// Host self-test for the upstream code the harnesses compile: known-answer checks of the wlan.ini
// parser/rewriter, the config.ini reader + line splitter, and ZIP/OTA extraction. Prints one
// "SELFTEST passed=<n> failed=<m>" line that mayhem/test.sh turns into a CTRF report.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <signal.h>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "ClassLogFile.h"
#include "Helper.h"
#include "configFile.h"
#include "read_wlanini.h"
#include "server_help.h"
#include "miniz.h"
#include "CImageBasis.h"
#include "psram.h"
#include "fs_guard.h"

static int passed = 0, failed = 0;
#define CHECK(name, cond)                                   \
  do {                                                      \
    if (cond) { passed++; printf("ok   %s\n", name); }      \
    else { failed++; printf("FAIL %s\n", name); }           \
  } while (0)

static std::string dir;
static void put(const std::string &p, const std::string &s) { std::ofstream(p, std::ios::binary) << s; }
static std::string get(const std::string &p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss; ss << f.rdbuf(); return ss.str();
}

static void test_helper() {
  std::vector<std::string> z = ZerlegeZeile("Key = value1, value2");
  CHECK("ZerlegeZeile splits key and values", z.size() == 3 && z[0] == "Key" && z[1] == "value1" && z[2] == "value2");
  CHECK("trim strips spaces", trim("  abc \t") == "abc");
  CHECK("toUpper", toUpper("ssid") == "SSID");
  std::string s = "config-initial/x", o = "config-initial", n = "config"; FindReplace(s, o, n);
  CHECK("FindReplace", s == "config/x");
  CHECK("getDirectory without separator", getDirectory("index.html") == "");
}

static void test_wlan() {
  std::string p = dir + "/wlan.ini";
  put(p, ";comment\nssid = \"MyNet\"\npassword = \"p=ss word\"\nhostname = \"meter1\"\nip = 192.168.1.5\nRSSIThreshold = -75\n");
  wlan_config = {};
  CHECK("LoadWlanFromFile returns 0", LoadWlanFromFile(p) == 0);
  CHECK("wlan ssid", wlan_config.ssid == "MyNet");
  CHECK("wlan password keeps '=' and space", wlan_config.password == "p=ss word");
  CHECK("wlan hostname", wlan_config.hostname == "meter1");
  CHECK("wlan ip", wlan_config.ipaddress == "192.168.1.5");
  CHECK("wlan rssi threshold", wlan_config.rssi_threshold == -75);
  CHECK("ChangeHostName rewrites", ChangeHostName(p, "newhost"));
  wlan_config = {};
  LoadWlanFromFile(p);
  CHECK("hostname after rewrite", wlan_config.hostname == "newhost" && wlan_config.ssid == "MyNet");
  CHECK("missing wlan.ini fails", LoadWlanFromFile(dir + "/nope.ini") == -1);
}

static void test_config() {
  std::string p = dir + "/config.ini";
  put(p, "[TakeImage]\nRawImagesLocation = /log/source\n;Demo = false\n\n;[Alignment]\nX = 1\n[Digits]\nModel = /config/dig.tflite\n");
  ConfigFile cf(p);
  std::string line; bool disabled = false, eof = false;
  std::vector<std::string> sections, keys;
  bool ok = cf.GetNextParagraph(line, disabled, eof);
  while (ok) {
    sections.push_back(line);
    while (cf.getNextLine(&line, disabled, eof) && !cf.isNewParagraph(line)) keys.push_back(ZerlegeZeile(line)[0]);
    ok = !eof && cf.isNewParagraph(line);
  }
  CHECK("config sections", sections.size() == 3 && sections[0] == "[TakeImage]" && sections[1] == ";[Alignment]" && sections[2] == "[Digits]");
  CHECK("config keys", keys.size() == 3 && keys[0] == "RawImagesLocation" && keys[1] == "X" && keys[2] == "Model");
}

static bool add(const std::string &zip, const char *name, const std::string &data) {
  return mz_zip_add_mem_to_archive_file_in_place(zip.c_str(), name, data.data(), data.size(), NULL, 0, MZ_DEFAULT_COMPRESSION);
}

static void test_zip() {
  std::string zip = dir + "/a.zip";
  std::string payload(5000, 'A'); payload += "tail";
  CHECK("build test zip", add(zip, "hello.txt", "hello world\n") && add(zip, "big.bin", payload));
  mkdir((dir + "/out").c_str(), 0755);
  unzip_file(zip, dir + "/out/");
  CHECK("unzip_file small entry", get(dir + "/out/hello.txt") == "hello world\n");
  CHECK("unzip_file deflated entry", get(dir + "/out/big.bin") == payload);

  std::string fw = dir + "/update.zip";
  add(fw, "firmware.bin", "FWIMAGE");
  add(fw, "index.html", "<html>");
  add(fw, "config-initial/config.ini", "[TakeImage]\n");
  std::string r = unzip_firmware(fw, dir + "/html_tmp/", dir + "/html/", dir + "/fw/", dir + "/sd/", true);
  CHECK("unzip_firmware returns firmware path", r == dir + "/fw/firmware.bin");
  CHECK("firmware extracted", get(dir + "/fw/firmware.bin") == "FWIMAGE");
  CHECK("html goes to html_tmp", get(dir + "/html_tmp/index.html") == "<html>");
  CHECK("config-initial renamed to config", get(dir + "/sd/config/config.ini") == "[TakeImage]\n");
  CHECK("corrupt zip yields empty result", (put(dir + "/bad.zip", "PK\x03\x04garbage"), unzip_firmware(dir + "/bad.zip", dir + "/h/", dir + "/hf/", dir + "/f/", dir + "/m/", true)) == "");
}

// Runs fn() in a child with fs_guard armed on root; returns the child's wait status.
template <class F> static int guarded_child(const std::string &root, const std::string &zip, F fn) {
  fflush(stdout);
  pid_t pid = fork();
  if (pid == 0) {
    fs_guard_arm(root, zip);
    fn();
    fs_guard_disarm();
    _exit(0);
  }
  int st = -1;
  waitpid(pid, &st, 0);
  return st;
}
static bool aborted(int st) { return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT; }
static bool exists(const std::string &p) { struct stat sb; return stat(p.c_str(), &sb) == 0; }

// The zip-slip oracle fuzz_unzip relies on: the upstream extractors build each output path as
// target + entry name without stripping "..", and fs_guard must abort before such a write.
static void test_fs_guard() {
  CHECK("fs_guard normalises ..", fs_guard_normalize("/a/b/../../c/./d//e") == "/c/d/e");
  std::string g1 = dir + "/g1";
  mkdir(g1.c_str(), 0755);
  int st = guarded_child(g1, dir + "/a.zip", [&] { unzip_file(dir + "/a.zip", g1 + "/"); });
  CHECK("fs_guard lets an in-tree zip extract", WIFEXITED(st) && WEXITSTATUS(st) == 0 && get(g1 + "/hello.txt") == "hello world\n");

  std::string slip = dir + "/slip.zip";
  CHECK("build zip-slip zip", add(slip, "../slip-escape.txt", "pwned"));
  std::string g2 = dir + "/g2";
  mkdir(g2.c_str(), 0755);
  st = guarded_child(g2, slip, [&] { unzip_file(slip, g2 + "/"); });
  CHECK("zip-slip in unzip_file aborts", aborted(st));
  CHECK("zip-slip in unzip_file wrote nothing outside", !exists(dir + "/slip-escape.txt"));

  std::string slip2 = dir + "/slip2.zip";
  CHECK("build firmware zip-slip zip", add(slip2, "html/../../../fw-escape.txt", "pwned"));
  std::string g3 = dir + "/g3";
  mkdir(g3.c_str(), 0755);
  st = guarded_child(g3, slip2, [&] {
    unzip_firmware(slip2, g3 + "/html_tmp/", g3 + "/html/", g3 + "/fw/", g3 + "/sd/", true);
  });
  CHECK("zip-slip in unzip_firmware aborts", aborted(st));
  CHECK("zip-slip in unzip_firmware wrote nothing outside", !exists(dir + "/fw-escape.txt") && !exists(dir + "/fw-escape.txt.zw"));
}

static void test_image() {
  const char *src = getenv("SRC");
  std::string ref = std::string(src && *src ? src : "/mayhem") + "/sd-card/demo/reference.jpg";
  psram_init_shared_memory_for_take_image_step();
  {
    CImageBasis img("ref", ref);
    CHECK("reference.jpg decodes", img.ImageOkay());
    CHECK("reference.jpg is 640x480 RGB", img.width == 640 && img.height == 480 && img.channels == 3);
    img.crop_image(10, 20, 30, 40);
    CHECK("crop_image shrinks", img.width == 610 && img.height == 410);
    ImageData *jpg = img.writeToMemoryAsJPG(80);
    CHECK("re-encoded JPEG has SOI marker", jpg->size > 1000 && jpg->data[0] == 0xFF && jpg->data[1] == 0xD8);
    delete jpg;
  }
  psram_deinit_shared_memory_for_take_image_step();
  CImageBasis bad("bad", dir + "/a.zip");
  CHECK("non-image fails to decode", !bad.ImageOkay());
}

int main() {
  LogFile.setLogLevel(ESP_LOG_NONE);
  const char *t = getenv("TMPDIR");
  std::string tmpl = std::string(t && *t ? t : "/tmp") + "/aiedge-selftest-XXXXXX";
  if (!mkdtemp(&tmpl[0])) return 2;
  dir = tmpl;
  test_helper();
  test_wlan();
  test_config();
  test_zip();
  test_fs_guard();
  if (!reserve_psram_shared_region()) failed++;
  test_image();
  std::string cmd = "rm -rf '" + dir + "'";
  if (system(cmd.c_str()) != 0) failed++;
  printf("SELFTEST passed=%d failed=%d\n", passed, failed);
  return failed ? 1 : 0;
}
