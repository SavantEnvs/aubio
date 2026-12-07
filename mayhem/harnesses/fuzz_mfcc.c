/* WAV file -> aubio_source -> phase vocoder -> aubio_mfcc (the aubiomfcc path:
 * src/spectral/{mfcc,filterbank,filterbank_mel,dct*}.c).
 * Input: byte 0 = n_filters / mel layout, byte 1 = n_coeffs / sizes, rest = file. */
#include "fuzz_common.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  if (size < 2) return -1;
  uint_t mel = (data[0] >> 6) & 3;                    /* slaney, htk, custom, default */
  /* Slaney's layout needs exactly 40 filters (mfcc.h, filterbank_mel.h: "The
   * number of filters should be 40"; new_aubio_mfcc only uses it then). */
  uint_t n_filters = mel == 0 ? 40 : 8 + (data[0] & 0x3f); /* 8..71 */
  uint_t n_coeffs = 1 + (data[1] & 0x1f) % n_filters; /* 1..n_filters */
  uint_t hop = 128u << ((data[1] >> 5) & 3);
  uint_t win = hop << (1 + ((data[1] >> 7) & 1));
  char path[4096];
  if (fuzz_write_temp(data + 2, size - 2, ".wav", path, sizeof path)) return 0;

  aubio_source_t *src = new_aubio_source(path, 0, hop);
  if (src) {
    uint_t sr = aubio_source_get_samplerate(src);
    aubio_pvoc_t *pv = new_aubio_pvoc(win, hop);
    aubio_mfcc_t *m = sr <= FUZZ_MAX_SAMPLERATE
        ? new_aubio_mfcc(win, n_filters, n_coeffs, sr) : NULL;
    if (pv && m) {
      if (mel == 0) aubio_mfcc_set_mel_coeffs_slaney(m);
      else if (mel == 1) aubio_mfcc_set_mel_coeffs_htk(m, 0., sr / 2.f);
      else if (mel == 2) aubio_mfcc_set_mel_coeffs(m, 20., sr / 3.f);
      fvec_t *in = new_fvec(hop), *out = new_fvec(n_coeffs);
      cvec_t *grain = new_cvec(win);
      uint_t read = 0;
      do {
        aubio_source_do(src, in, &read);
        aubio_pvoc_do(pv, in, grain);
        aubio_mfcc_do(m, grain, out);
      } while (read == hop);
      del_cvec(grain);
      del_fvec(out); del_fvec(in);
    }
    if (m) del_aubio_mfcc(m);
    if (pv) del_aubio_pvoc(pv);
    del_aubio_source(src);
  }
  unlink(path);
  return 0;
}
