/*
 * trace_io.c - diagnostic : affiche les accès fichiers de PicoDrive
 *
 * Grâce à l'option --wrap de l'éditeur de liens (voir le Makefile, TRACE_IO=1),
 * les appels de PicoDrive à fopen/fread/fseek/ftell/fclose passent d'abord
 * ici, puis vont vers les vraies fonctions de la bibliothèque C (__real_*).
 * Les messages sortent sur la console : à l'écran avec "logdev=tty1".
 */
#include <stdio.h>

#define MAX_TRACES 60	/* pour ne pas inonder l'écran pendant le jeu */

static int traces;

#define TRACE(...) do { if (traces < MAX_TRACES) { traces++; printf(__VA_ARGS__); } } while (0)

FILE *__real_fopen(const char *path, const char *mode);
size_t __real_fread(void *ptr, size_t size, size_t nmemb, FILE *f);
int __real_fseek(FILE *f, long offset, int whence);
long __real_ftell(FILE *f);
int __real_fclose(FILE *f);

FILE *__wrap_fopen(const char *path, const char *mode)
{
	FILE *f;

	TRACE("io: fopen %s (%s)\n", path, mode);
	f = __real_fopen(path, mode);
	TRACE("io:  -> %p\n", (void *)f);
	return f;
}

size_t __wrap_fread(void *ptr, size_t size, size_t nmemb, FILE *f)
{
	size_t r;

	TRACE("io: fread %u x %u\n", (unsigned)size, (unsigned)nmemb);
	r = __real_fread(ptr, size, nmemb, f);
	TRACE("io:  -> %u\n", (unsigned)r);
	return r;
}

int __wrap_fseek(FILE *f, long offset, int whence)
{
	int r;

	TRACE("io: fseek %ld %d\n", offset, whence);
	r = __real_fseek(f, offset, whence);
	TRACE("io:  -> %d\n", r);
	return r;
}

long __wrap_ftell(FILE *f)
{
	long r = __real_ftell(f);

	TRACE("io: ftell -> %ld\n", r);
	return r;
}

int __wrap_fclose(FILE *f)
{
	TRACE("io: fclose\n");
	return __real_fclose(f);
}
