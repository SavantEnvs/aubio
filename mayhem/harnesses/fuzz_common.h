/* Shared helpers for the aubio fuzz harnesses.
 *
 * Every harness takes a few leading parameter bytes (analysis method / sizes, the
 * choices an operator makes on the aubio* command line) followed by an audio file.
 * aubio's source API only accepts a path, so the file bytes are written to a fresh
 * mkstemps() file under $TMPDIR, opened with new_aubio_source() exactly like the
 * aubiotrack/aubioonset/aubiopitch/aubionotes/aubiomfcc tools do, and removed after
 * the input.  No state is kept between inputs: the log handler installed in
 * LLVMFuzzerInitialize is a constant that every input sets identically. */
#ifndef AUBIO_FUZZ_COMMON_H
#define AUBIO_FUZZ_COMMON_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <aubio.h>

/* aubio's own I/O contract (src/aubio_priv.h AUBIO_MAX_SAMPLERATE, enforced for
 * sinks by aubio_io_validate_samplerate() in src/io/ioutils.c): sample rates above
 * 192000*8 Hz are invalid for aubio.  The WAV reader does not apply this bound, so
 * the harnesses do before sizing analysis buffers from the header rate. */
#define FUZZ_MAX_SAMPLERATE (192000 * 8)

static void fuzz_quiet_log(sint_t level, const char_t *msg, void *data) {
  (void)level; (void)msg; (void)data;
}

int LLVMFuzzerInitialize(int *argc, char ***argv) {
  (void)argc; (void)argv;
  aubio_log_set_function(fuzz_quiet_log, NULL);
  return 0;
}

/* Writes data to a new temp file ending in `suffix`; fills `path` (PATH_MAX-ish). */
static int fuzz_write_temp(const uint8_t *data, size_t size, const char *suffix,
                           char *path, size_t path_len) {
  const char *dir = getenv("TMPDIR");
  if (!dir || !*dir) dir = "/tmp";
  snprintf(path, path_len, "%s/aubio_fuzz_XXXXXX%s", dir, suffix);
  int fd = mkstemps(path, (int)strlen(suffix));
  if (fd < 0) return -1;
  size_t off = 0;
  while (off < size) {
    ssize_t w = write(fd, data + off, size - off);
    if (w <= 0) { close(fd); unlink(path); return -1; }
    off += (size_t)w;
  }
  close(fd);
  return 0;
}

#endif
