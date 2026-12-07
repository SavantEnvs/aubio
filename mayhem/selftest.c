/* Known-answer functional checks for aubio, run by mayhem/test.sh.
 * Synthesises signals with known properties, writes them with aubio_sink (wavwrite),
 * reads them back with aubio_source (wavread) and checks what the analysis objects
 * report: exact round-trip samples, the pitch of a 440 Hz sine, the tempo and onset
 * count of a 120 BPM click train, and the energy of a known MFCC input.
 * Prints one "PASS <name>" / "FAIL <name>: ..." line per check. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <aubio.h>

static int failures = 0;
static void check(int ok, const char *name, const char *fmt, double v) {
  if (ok) printf("PASS %s\n", name);
  else { printf("FAIL %s: ", name); printf(fmt, v); printf("\n"); failures++; }
}

static int write_wav(const char *path, uint_t sr, uint_t n, smpl_t (*gen)(uint_t, uint_t)) {
  aubio_sink_t *s = new_aubio_sink(path, sr);
  if (!s) return -1;
  fvec_t *v = new_fvec(256);
  for (uint_t i = 0; i < n; i += 256) {
    uint_t k = n - i < 256 ? n - i : 256;
    for (uint_t j = 0; j < k; j++) v->data[j] = gen(i + j, sr);
    aubio_sink_do(s, v, k);
  }
  aubio_sink_close(s);
  del_aubio_sink(s);
  del_fvec(v);
  return 0;
}

static smpl_t sine440(uint_t i, uint_t sr) { return 0.5f * sinf(2.f * (float)M_PI * 440.f * i / sr); }
static smpl_t clicks120(uint_t i, uint_t sr) {
  uint_t period = sr / 2;                 /* 120 BPM */
  float ph = (float)(i % period);         /* decaying 1 kHz tone burst per beat */
  return 0.8f * sinf(2.f * (float)M_PI * 1000.f * ph / sr) * expf(-ph / (0.05f * sr));
}

int main(void) {
  char sine_path[] = "/tmp/aubio_selftest_sine_XXXXXX.wav";
  char click_path[] = "/tmp/aubio_selftest_click_XXXXXX.wav";
  int fd1 = mkstemps(sine_path, 4), fd2 = mkstemps(click_path, 4);
  if (fd1 < 0 || fd2 < 0) { printf("FAIL setup: mkstemps\n"); return 1; }
  close(fd1); close(fd2);
  const uint_t sr = 44100, n_sine = sr, n_click = sr * 12;
  if (write_wav(sine_path, sr, n_sine, sine440) || write_wav(click_path, sr, n_click, clicks120)) {
    printf("FAIL setup: sink\n"); return 1;
  }

  /* 1. wavread/wavwrite round trip: header fields and 16-bit samples. */
  {
    aubio_source_t *s = new_aubio_source(sine_path, 0, 512);
    check(s != NULL, "source_open", "%g", 0);
    if (s) {
      check(aubio_source_get_samplerate(s) == sr, "source_samplerate", "got %g",
            aubio_source_get_samplerate(s));
      check(aubio_source_get_channels(s) == 1, "source_channels", "got %g",
            aubio_source_get_channels(s));
      check(aubio_source_get_duration(s) == n_sine, "source_duration", "got %g",
            aubio_source_get_duration(s));
      fvec_t *v = new_fvec(512);
      uint_t read = 0, total = 0;
      double maxerr = 0;
      do {
        aubio_source_do(s, v, &read);
        for (uint_t j = 0; j < read; j++) {
          double e = fabs(v->data[j] - sine440(total + j, sr));
          if (e > maxerr) maxerr = e;
        }
        total += read;
      } while (read == 512);
      check(total == n_sine, "source_frames", "got %g", total);
      check(maxerr < 1.0 / 16384, "source_samples_roundtrip", "max error %g", maxerr);
      aubio_source_seek(s, 1000);
      aubio_source_do(s, v, &read);
      check(read == 512 && fabs(v->data[0] - sine440(1000, sr)) < 1.0 / 16384,
            "source_seek", "sample %g", v->data[0]);
      del_fvec(v);
      del_aubio_source(s);
    }
  }

  /* 2. pitch of a 440 Hz sine, every method that should get it right. */
  {
    const char *methods[] = { "yin", "yinfft", "yinfast", "mcomb", "specacf" };
    for (unsigned m = 0; m < sizeof methods / sizeof *methods; m++) {
      aubio_source_t *s = new_aubio_source(sine_path, 0, 512);
      aubio_pitch_t *p = new_aubio_pitch(methods[m], 2048, 512, sr);
      fvec_t *in = new_fvec(512), *out = new_fvec(1);
      uint_t read = 0, frames = 0, good = 0;
      do {
        aubio_source_do(s, in, &read);
        aubio_pitch_do(p, in, out);
        if (++frames > 8 && read == 512) good += fabs(out->data[0] - 440.) < 5.;
      } while (read == 512);
      char name[64];
      snprintf(name, sizeof name, "pitch_%s_440Hz", methods[m]);
      check(good >= (frames - 9) * 8 / 10, name, "last estimate %g Hz", out->data[0]);
      aubio_pitch_set_unit(p, "midi");
      aubio_pitch_do(p, in, out);
      del_fvec(out); del_fvec(in);
      del_aubio_pitch(p);
      del_aubio_source(s);
    }
  }

  /* 3. tempo and onsets of a 120 BPM click train (24 clicks in 12 s). */
  {
    aubio_source_t *s = new_aubio_source(click_path, 0, 512);
    aubio_tempo_t *t = new_aubio_tempo("default", 1024, 512, sr);
    aubio_onset_t *o = new_aubio_onset("hfc", 1024, 512, sr);
    fvec_t *in = new_fvec(512), *tout = new_fvec(2), *oout = new_fvec(1);
    uint_t read = 0, beats = 0, onsets = 0;
    do {
      aubio_source_do(s, in, &read);
      aubio_tempo_do(t, in, tout);
      aubio_onset_do(o, in, oout);
      beats += tout->data[0] != 0;
      onsets += oout->data[0] != 0;
    } while (read == 512);
    double bpm = aubio_tempo_get_bpm(t);
    check(fabs(bpm - 120.) < 3., "tempo_bpm_120", "got %g bpm", bpm);
    check(beats >= 6 && beats <= 25, "tempo_beat_count", "got %g beats", beats);
    check(onsets >= 22 && onsets <= 25, "onset_hfc_count", "got %g onsets", onsets);
    del_fvec(oout); del_fvec(tout); del_fvec(in);
    del_aubio_onset(o); del_aubio_tempo(t);
    del_aubio_source(s);
  }

  /* 4. notes of the sine: one note at MIDI 69 (A4). */
  {
    aubio_source_t *s = new_aubio_source(sine_path, 0, 256);
    aubio_notes_t *nt = new_aubio_notes("default", 1024, 256, sr);
    fvec_t *in = new_fvec(256), *out = new_fvec(3);
    uint_t read = 0, notes = 0;
    double first = -1;
    do {
      aubio_source_do(s, in, &read);
      aubio_notes_do(nt, in, out);
      if (out->data[0] != 0) { if (first < 0) first = out->data[0]; notes++; }
    } while (read == 256);
    check(first >= 68.5 && first <= 69.5, "notes_A4_midi69", "first note %g", first);
    del_fvec(out); del_fvec(in);
    del_aubio_notes(nt);
    del_aubio_source(s);
  }

  /* 5. MFCC: a flat unit spectrum gives the analytic first coefficient. */
  {
    aubio_mfcc_t *m = new_aubio_mfcc(512, 40, 13, sr);
    cvec_t *spec = new_cvec(512);
    fvec_t *out = new_fvec(13);
    cvec_norm_set_all(spec, 0.);
    aubio_mfcc_do(m, spec, out);
    double c0_zero = out->data[0];
    cvec_norm_set_all(spec, 1.);
    aubio_mfcc_do(m, spec, out);
    double c0_one = out->data[0];
    check(isfinite(c0_zero) && isfinite(c0_one) && c0_one > c0_zero + 1.,
          "mfcc_c0_grows_with_energy", "delta %g", c0_one - c0_zero);
    double rest = 0;
    for (uint_t i = 1; i < 13; i++) rest += fabs(out->data[i]);
    check(rest < fabs(c0_one), "mfcc_flat_spectrum_energy_in_c0", "sum|c1..| %g", rest);
    del_fvec(out); del_cvec(spec);
    del_aubio_mfcc(m);
  }

  unlink(sine_path);
  unlink(click_path);
  printf("selftest: %d failure(s)\n", failures);
  return failures != 0;
}
