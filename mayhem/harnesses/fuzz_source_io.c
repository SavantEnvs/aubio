/* WAV file -> aubio_source multi-channel read, duration and seek, round-tripped
 * through aubio_sink (src/io/source_wavread.c, sink_wavwrite.c, ioutils.c, fmat.c).
 * Input: byte 0 = hop size, byte 1 = seek position, rest = file. */
#include "fuzz_common.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  if (size < 2) return -1;
  uint_t hop = 16u << (data[0] & 7);                  /* 16..2048 */
  char path[4096], out_path[4096];
  if (fuzz_write_temp(data + 2, size - 2, ".wav", path, sizeof path)) return 0;
  if (fuzz_write_temp(NULL, 0, ".wav", out_path, sizeof out_path)) {
    unlink(path);
    return 0;
  }

  aubio_source_t *src = new_aubio_source(path, 0, hop);
  if (src) {
    uint_t sr = aubio_source_get_samplerate(src);
    uint_t ch = aubio_source_get_channels(src);
    uint_t dur = aubio_source_get_duration(src);
    /* aubio's I/O contract (src/io/ioutils.c aubio_io_validate_channels):
     * at most AUBIO_MAX_CHANNELS (1024) channels. */
    if (ch > 1024) ch = 0;
    aubio_sink_t *snk = new_aubio_sink(out_path, 0);
    if (snk && (aubio_sink_preset_samplerate(snk, sr) || aubio_sink_preset_channels(snk, ch))) {
      del_aubio_sink(snk);
      snk = NULL;
    }
    fmat_t *buf = ch ? new_fmat(ch, hop) : NULL;
    if (buf) {
      uint_t read = 0;
      do {
        aubio_source_do_multi(src, buf, &read);
        if (snk) aubio_sink_do_multi(snk, buf, read);
      } while (read == hop);
      uint_t pos = dur ? (data[1] * (uint64_t)dur) / 255 : data[1];
      if (aubio_source_seek(src, pos) == 0) {
        fvec_t *mono = new_fvec(hop);
        aubio_source_do(src, mono, &read);
        del_fvec(mono);
      }
      del_fmat(buf);
    }
    if (snk) {
      aubio_sink_close(snk);
      del_aubio_sink(snk);
    }
    aubio_source_close(src);
    del_aubio_source(src);
  }
  unlink(out_path);
  unlink(path);
  return 0;
}
