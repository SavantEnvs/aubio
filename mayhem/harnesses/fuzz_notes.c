/* WAV file -> aubio_source -> aubio_notes (the aubionotes path: onset + yinfft
 * pitch + median filtering in src/notes/notes.c).
 * Input: byte 0 = hop/window sizes, byte 1 = silence threshold / min IOI, rest = file. */
#include "fuzz_common.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  if (size < 2) return -1;
  uint_t hop = 64u << (data[0] & 3);                  /* 64..512 */
  uint_t win = hop << (1 + ((data[0] >> 2) & 1));
  smpl_t silence = -90.f + (smpl_t)(data[1] & 0x3f);  /* -90..-27 dB */
  smpl_t minioi_ms = (smpl_t)((data[1] >> 6) * 30);   /* 0..90 ms */
  char path[4096];
  if (fuzz_write_temp(data + 2, size - 2, ".wav", path, sizeof path)) return 0;

  aubio_source_t *src = new_aubio_source(path, 0, hop);
  if (src) {
    uint_t sr = aubio_source_get_samplerate(src);
    aubio_notes_t *n = sr <= FUZZ_MAX_SAMPLERATE
        ? new_aubio_notes("default", win, hop, sr) : NULL;
    if (n) {
      aubio_notes_set_silence(n, silence);
      aubio_notes_set_minioi_ms(n, minioi_ms);
      fvec_t *in = new_fvec(hop), *out = new_fvec(3);
      uint_t read = 0;
      do {
        aubio_source_do(src, in, &read);
        aubio_notes_do(n, in, out);
      } while (read == hop);
      del_fvec(out); del_fvec(in);
      del_aubio_notes(n);
    }
    del_aubio_source(src);
  }
  unlink(path);
  return 0;
}
