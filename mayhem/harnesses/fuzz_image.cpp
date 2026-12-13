// Reference/uploaded image handling: CImageBasis(name, file) decodes a JPEG/BMP/PNG from the SD
// card with the bundled stb_image (reference images and alignment marks are uploaded through
// the web UI), then the project's own pixel code runs on it: rotation, contrast, JPEG re-encode,
// crop and resize - the steps the alignment flow applies to every image.
#include "fuzz_common.h"
#include "CImageBasis.h"
#include "CRotateImage.h"
#include "psram.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
  fuzz_quiet_logs();
  // The firmware reserves the shared PSRAM region (that large stb_image buffers are carved from)
  // once at boot.
  if (!reserve_psram_shared_region()) abort();
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  const std::string &path = fuzz_scratch_file(".jpg");
  fuzz_write_file(path, data, size);
  // Like the take-image step: the shared stb buffer bookkeeping is reset around each image.
  psram_init_shared_memory_for_take_image_step();
  struct Deinit { ~Deinit() { psram_deinit_shared_memory_for_take_image_step(); } } deinit;
  CImageBasis img("fuzz", path);
  if (!img.ImageOkay()) return 0;
  // The pixel steps run on camera-sized frames on the device; the largest the ESP32-CAM sensor
  // delivers is UXGA (1600x1200). Larger decoded images still exercised the decoder above.
  if ((long)img.width * img.height > 1600L * 1200L || img.width < 4 || img.height < 4) return 0;
  {
    CRotateImage rot("rot", img.rgb_image, img.channels, img.width, img.height, img.bpp);
    rot.Rotate(7.5f);
    rot.Translate(3, -2);
  }
  img.Contrast(30.0f);
  ImageData *jpg = img.writeToMemoryAsJPG(80);
  delete jpg;
  img.crop_image(1, 1, 1, 1);
  img.Resize(img.width / 2 + 1, img.height / 2 + 1);
  return 0;
}
