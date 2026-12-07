/* WAV file -> aubio_source -> aubio_onset (every detection function, the aubioonset
 * path) plus the statistical spectral descriptors of src/spectral/statistics.c over
 * the same phase vocoder output.
 * Input: byte 0 = onset method, byte 1 = sizes / descriptor / whitening, rest = file. */
#include "fuzz_common.h"

static const char *methods[] = { "default", "energy", "hfc", "complex", "phase",
  "wphase", "specdiff", "kl", "mkl", "specflux" };
static const char *descs[] = { "centroid", "spread", "skewness", "kurtosis",
  "slope", "decrease", "rolloff", "energy" };

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  if (size < 2) return -1;
  const char *method = methods[data[0] % (sizeof methods / sizeof *methods)];
  uint_t hop = 64u << (data[1] & 3);
  uint_t win = hop << (1 + ((data[1] >> 2) & 1));
  const char *desc = descs[(data[1] >> 3) & 7];
  uint_t whiten = (data[1] >> 6) & 1;
  char path[4096];
  if (fuzz_write_temp(data + 2, size - 2, ".wav", path, sizeof path)) return 0;

  aubio_source_t *src = new_aubio_source(path, 0, hop);
  if (src) {
    uint_t sr = aubio_source_get_samplerate(src);
    aubio_onset_t *o = sr <= FUZZ_MAX_SAMPLERATE
        ? new_aubio_onset(method, win, hop, sr) : NULL;
    aubio_pvoc_t *pv = new_aubio_pvoc(win, hop);
    aubio_specdesc_t *sd = new_aubio_specdesc(desc, win);
    if (o && pv && sd) {
      aubio_onset_set_awhitening(o, whiten);
      fvec_t *in = new_fvec(hop), *out = new_fvec(1), *dout = new_fvec(1);
      cvec_t *grain = new_cvec(win);
      uint_t read = 0;
      do {
        aubio_source_do(src, in, &read);
        aubio_onset_do(o, in, out);
        aubio_pvoc_do(pv, in, grain);
        aubio_specdesc_do(sd, grain, dout);
      } while (read == hop);
      (void)aubio_onset_get_last(o);
      del_cvec(grain);
      del_fvec(dout); del_fvec(out); del_fvec(in);
    }
    if (sd) del_aubio_specdesc(sd);
    if (pv) del_aubio_pvoc(pv);
    if (o) del_aubio_onset(o);
    del_aubio_source(src);
  }
  unlink(path);
  return 0;
}
