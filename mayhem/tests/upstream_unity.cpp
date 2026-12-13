// Runs upstream's host-portable Unity tests unmodified against mayhem/tests/unity/unity.h.
//
// Upstream's suite (code/test/test_suite_flowcontroll.cpp) is an on-device app_main that mounts
// the SD card and NVS and runs every test file. Of those files only
// components/openmetrics/test_openmetrics.cpp is host-portable: openmetrics.cpp and its headers
// need only Helper.h and CImageBasis.h, which mayhem/build.sh already compiles. The others are
// excluded here:
//   - jomjol-flowcontroll/* (test_doFlowPP*, testNegative*, test_analogToDigit_*,
//     test_getReadoutRawString, test_cnnflowcontroll): build a ClassFlowPostProcessing with
//     ClassFlowCNNGeneral and ClassFlowTakeImage, which pull in esp-tflite-micro (CTfLiteClass.h)
//     and esp32-camera (esp_camera.h).
//   - jomjol_mqtt/test_server_mqtt.cpp: server_mqtt.cpp needs the ESP-MQTT client
//     (interface_mqtt.h), connect_wlan.h (esp_wifi), time_sntp.h and basic_auth.h.
#include "components/openmetrics/test_openmetrics.cpp"

namespace unity_shim {
int tests = 0, failures = 0;
bool current_failed = false;
}

int main() {
  // Upstream runs these three as RUN_TEST(test_openmetrics); they are run one by one here so each
  // counts as its own test case.
  RUN_TEST(test_createMetric);
  RUN_TEST(test_replaceString);
  RUN_TEST(test_createSequenceMetrics);
  std::printf("UNITY passed=%d failed=%d\n", unity_shim::tests - unity_shim::failures, unity_shim::failures);
  return unity_shim::failures == 0 ? 0 : 1;
}
