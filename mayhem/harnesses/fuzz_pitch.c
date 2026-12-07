/* WAV file -> aubio_source -> aubio_pitch, every method (the aubiopitch path:
 * src/pitch/pitch{yin,yinfft,yinfast,mcomb,fcomb,schmitt,specacf}.c).
 * Input: byte 0 = method (low 3 bits) + unit (bits 3-4), byte 1 = sizes/tolerance,
 * rest = file. */
#include "fuzz_common.h"

static const char *methods[] = { "default", "yin", "yinfft", "yinfast", "mcomb",
  "fcomb", "schmitt", "specacf" };
static const char *units[] = { "Hz", "midi", "cent", "bin" };

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  if (size < 2) return -1;
  const char *method = methods[data[0] & 7];
  const char *unit = units[(data[0] >> 3) & 3];
  uint_t hop = 64u << (data[1] & 3);
  uint_t win = hop << (1 + ((data[1] >> 2) & 1));
  smpl_t tol = (smpl_t)((data[1] >> 3) & 0x1f) / 32.f;
  char path[4096];
  if (fuzz_write_temp(data + 2, size - 2, ".wav", path, sizeof path)) return 0;

  aubio_source_t *src = new_aubio_source(path, 0, hop);
  if (src) {
    uint_t sr = aubio_source_get_samplerate(src);
    aubio_pitch_t *p = sr <= FUZZ_MAX_SAMPLERATE
        ? new_aubio_pitch(method, win, hop, sr) : NULL;
    if (p) {
      aubio_pitch_set_unit(p, unit);
      if (tol > 0) aubio_pitch_set_tolerance(p, tol);
      fvec_t *in = new_fvec(hop), *out = new_fvec(1);
      uint_t read = 0;
      do {
        aubio_source_do(src, in, &read);
        aubio_pitch_do(p, in, out);
        (void)aubio_pitch_get_confidence(p);
      } while (read == hop);
      del_fvec(out); del_fvec(in);
      del_aubio_pitch(p);
    }
    del_aubio_source(src);
  }
  unlink(path);
  return 0;
}
