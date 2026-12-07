/* WAV file -> aubio_source -> aubio_tempo (the aubiotrack path: onset detection
 * function, peak picker, beat tracking in src/tempo/beattracking.c).
 * Input: byte 0 = hop/window sizes, byte 1 = onset detection method, rest = file. */
#include "fuzz_common.h"

static const char *methods[] = { "default", "specflux", "hfc", "complex", "phase",
  "wphase", "energy", "specdiff", "kl", "mkl" };

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  if (size < 2) return -1;
  uint_t hop = 64u << (data[0] & 3);                  /* 64..512 */
  uint_t win = hop << (1 + ((data[0] >> 2) & 1));     /* 2x or 4x hop */
  const char *method = methods[data[1] % (sizeof methods / sizeof *methods)];
  char path[4096];
  if (fuzz_write_temp(data + 2, size - 2, ".wav", path, sizeof path)) return 0;

  aubio_source_t *src = new_aubio_source(path, 0, hop);
  if (src) {
    uint_t sr = aubio_source_get_samplerate(src);
    aubio_tempo_t *t = sr <= FUZZ_MAX_SAMPLERATE
        ? new_aubio_tempo(method, win, hop, sr) : NULL;
    if (t) {
      fvec_t *in = new_fvec(hop), *out = new_fvec(2);
      uint_t read = 0;
      do {
        aubio_source_do(src, in, &read);
        aubio_tempo_do(t, in, out);
      } while (read == hop);
      (void)aubio_tempo_get_bpm(t);
      (void)aubio_tempo_get_confidence(t);
      (void)aubio_tempo_get_last_s(t);
      del_fvec(out); del_fvec(in);
      del_aubio_tempo(t);
    }
    del_aubio_source(src);
  }
  unlink(path);
  return 0;
}
