// Host implementations of the ESP-IDF functions the fuzzed upstream sources call.
// Each one models the device's behaviour closely enough for the parsers above it:
// logging is off, there is no SD card statistics and heap queries report plenty.
#include "esp_shim.h"
#include <stdlib.h>
#include <time.h>

extern "C" {
const char *esp_err_to_name(esp_err_t code) { return code == ESP_OK ? "ESP_OK" : "ESP_FAIL"; }
esp_log_level_t esp_log_level_get(const char *) { return ESP_LOG_NONE; }
void esp_log_level_set(const char *, esp_log_level_t) {}
size_t heap_caps_get_free_size(uint32_t) { return 4u << 20; }
size_t heap_caps_get_largest_free_block(uint32_t) { return 4u << 20; }
size_t heap_caps_get_minimum_free_size(uint32_t) { return 4u << 20; }
size_t heap_caps_get_total_size(uint32_t) { return 8u << 20; }
void *heap_caps_malloc(size_t size, uint32_t) { return malloc(size); }
void *heap_caps_calloc(size_t n, size_t size, uint32_t) { return calloc(n, size); }
void *heap_caps_realloc(void *ptr, size_t size, uint32_t) { return realloc(ptr, size); }
void heap_caps_free(void *ptr) { free(ptr); }
int64_t esp_timer_get_time(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}
esp_err_t esp_read_mac(uint8_t *mac, esp_mac_type_t) {
  static const uint8_t m[6] = {0x24, 0x0a, 0xc4, 0x00, 0x00, 0x01};
  memcpy(mac, m, 6);
  return ESP_OK;
}
void esp_restart(void) { abort(); }
esp_reset_reason_t esp_reset_reason(void) { return ESP_RST_POWERON; }
void vTaskDelay(TickType_t) {}
TickType_t xTaskGetTickCount(void) { return (TickType_t)(esp_timer_get_time() / 1000); }
int f_getfree(const char *, DWORD *nclst, FATFS **fatfs) {
  static FATFS fs = {1024, 64, 512};
  *nclst = 512;
  *fatfs = &fs;
  return 0;
}
esp_err_t httpd_resp_send_chunk(httpd_req_t *, const char *, ssize_t) { return ESP_OK; }
esp_err_t httpd_resp_sendstr_chunk(httpd_req_t *, const char *) { return ESP_OK; }
esp_err_t httpd_resp_send_err(httpd_req_t *, httpd_err_code_t, const char *) { return ESP_OK; }
esp_err_t httpd_resp_set_hdr(httpd_req_t *, const char *, const char *) { return ESP_OK; }
esp_err_t httpd_resp_set_type(httpd_req_t *, const char *) { return ESP_OK; }
}

// ROM temperature sensor (Helper.cpp temperatureRead) and the SNTP state ClassLogFile asks for.
extern "C" uint8_t temprature_sens_read() { return 128; }
bool getTimeWasNotSetAtBoot(void) { return false; }
// server_ota.cpp: the firmware reboots when an image buffer cannot be allocated. A reboot ends
// the process on the device, so it ends it here too.
void doReboot() { abort(); }
