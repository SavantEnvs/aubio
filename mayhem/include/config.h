/* config.h for the mayhem build of aubio (mayhem/build.sh compiles src/ directly).
 * Mirrors what upstream's waf configure defines on Linux with no optional
 * dependencies: aubio's own WAV reader/writer and the bundled ooura FFT. */
#define HAVE_STDLIB_H 1
#define HAVE_STDIO_H 1
#define HAVE_MATH_H 1
#define HAVE_STRING_H 1
#define HAVE_ERRNO_H 1
#define HAVE_LIMITS_H 1
#define HAVE_STDARG_H 1
#define HAVE_UNISTD_H 1
#define HAVE_GETOPT_H 1
#define HAVE_C99_VARARGS_MACROS 1
#define HAVE_WAVREAD 1
#define HAVE_WAVWRITE 1
#define HAVE_MEMCPY_HACKS 1
