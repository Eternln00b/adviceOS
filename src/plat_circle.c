/*
 * plat_circle.c - fonctions de plateforme de PicoDrive pour Circle
 *
 * Équivalent de platform/common/plat_sdl.c + platform/libpicofe/linux/plat.c,
 * sans SDL ni Linux.
 *
 * L'image de PicoDrive (menu ou jeu) est dessinée dans un tampon de
 * 320x240 (shadow_fb), puis affichée :
 *  - par le GPU (vc4_video.c) : agrandie sur tout l'écran HDMI, au format
 *    d'image du jeu, avec ou sans lissage ;
 *  - sinon (gpu=0, mode diagnostic, ou GPU indisponible) : copiée dans le
 *    framebuffer simple avec un agrandissement entier, centrée (étape 1).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
#include <malloc.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/stat.h>

#include "platform/libpicofe/plat.h"
#include "platform/libpicofe/input.h"
#include "platform/libpicofe/readpng.h"
#include "platform/libpicofe/menu.h"
#include "platform/common/emu.h"
#include "pico/pico_int.h"

#include "pd_circle.h"
#include "vc4_video.h"

void in_circle_init(void);	/* in_circle.c */
void circle_menu_init(void);	/* circle_menu.c (via menu_pico.c) */

#include "os_paths.h"
#define ROOT_DIR	PD_DIR "/"	/* configuration, sauvegardes, skin */
#define ROOT_DIR_MK	PD_DIR
#define DATA_DIR	"/"		/* départ du navigateur de ROMs */

#ifdef NO_32X
/* déclaré par le patch pico_int-no32x.patch quand la 32X est désactivée */
unsigned int p32x_event_times[1];
#endif

static int sound_rates[] = { CIRCLE_SOUND_RATE, -1 };
struct plat_target plat_target = { .sound_rates = sound_rates };

static uint16_t *shadow_fb;
static int shadow_size;
static int clear_stat_cnt;
static int use_gpu;		/* 1 = affichage par le GPU */

/* ===================================================================== */
/* Initialisation                                                        */
/* ===================================================================== */

int plat_parse_arg(int argc, char *argv[], int *x)
{
	return 1;
}

void plat_early_init(void)
{
}

int plat_target_init(void)
{
	return 0;
}

void plat_target_finish(void)
{
}

void plat_init(void)
{
	g_menuscreen_w = 320;
	g_menuscreen_h = 240;
	g_menuscreen_pp = g_menuscreen_w;
	g_menuscreen_ptr = NULL;

	shadow_size = 320 * 480 * 2;
	shadow_fb = calloc(1, shadow_size);
	g_menubg_ptr = calloc(1, shadow_size);
	if (shadow_fb == NULL || g_menubg_ptr == NULL) {
		printf("plat_init: out of memory\n");
		exit(1);
	}

	g_screen_width = 320;
	g_screen_height = 240;
	g_screen_ppitch = 320;
	g_screen_ptr = shadow_fb;

	use_gpu = circle_gpu_active();
	printf("circle: display via %s\n", use_gpu ? "GPU (vc4)" : "framebuffer");

	in_circle_init();
	in_probe();

	circle_menu_init();
}

void plat_finish(void)
{
	free(shadow_fb);
	shadow_fb = NULL;
	free(g_menubg_ptr);
	g_menubg_ptr = NULL;
}

/* ===================================================================== */
/* Affichage                                                             */
/* ===================================================================== */

/* copie une image 16 bits sw x sh (pitch spp) au centre du framebuffer,
 * agrandie du plus grand facteur entier possible */
static void blit_to_fb(const uint16_t *src, int sw, int sh, int spp)
{
	static int last_sw, last_sh;
	uint16_t *fb = circle_fb_buffer();
	int fw = circle_fb_width(), fh = circle_fb_height();
	int fpp = circle_fb_pitch();
	int f, x0, y0, x, y, k;

	if (src == NULL || sw <= 0 || sh <= 0)
		return;

	/* la taille change : effacer les bords restés de l'image précédente */
	if (sw != last_sw || sh != last_sh) {
		memset(fb, 0, fpp * fh * 2);
		last_sw = sw;
		last_sh = sh;
	}

	f = fw / sw < fh / sh ? fw / sw : fh / sh;
	if (f < 1) {
		f = 1;
		if (sw > fw) sw = fw;
		if (sh > fh) sh = fh;
	}
	x0 = (fw - sw * f) / 2;
	y0 = (fh - sh * f) / 2;
	fb += y0 * fpp + x0;

	for (y = 0; y < sh; y++, src += spp) {
		uint16_t *d = fb + y * f * fpp;

		if (f == 2 && !((uintptr_t)d & 3)) {
			/* cas courant (640x480) : 2 pixels identiques par mot de 32 bits */
			uint32_t *d32 = (uint32_t *)d;
			for (x = 0; x < sw; x++)
				d32[x] = src[x] | ((uint32_t)src[x] << 16);
		} else {
			for (x = 0; x < sw; x++)
				for (k = 0; k < f; k++)
					*d++ = src[x];
			d = fb + y * f * fpp;
		}

		/* lignes répétées pour l'agrandissement vertical */
		for (k = 1; k < f; k++)
			memcpy(d + k * fpp, d, sw * f * 2);
	}
}

/* affiche une image : GPU si disponible, sinon framebuffer simple */
static void present(const uint16_t *src, int w, int h, int pp, int filter, int aspect)
{
	if (use_gpu)
		vc4_video_flip(src, w, h, pp, filter, aspect);
	else
		blit_to_fb(src, w, h, pp);
}

void plat_video_set_size(int w, int h)
{
	if (w > 320) w = 320;
	if (h > 480) h = 480;

	g_screen_width = w;
	g_screen_height = h;
	g_screen_ppitch = w;
	g_screen_ptr = shadow_fb;
}

void plat_video_set_shadow(int w, int h)
{
	g_screen_width = w;
	g_screen_height = h;
	g_screen_ppitch = w;
	g_screen_ptr = shadow_fb;
}

void plat_video_flip(void)
{
	static int frames;

	if (frames < 3)		/* repère de diagnostic : les premières images */
		printf("circle: frame %d\n", frames++);

	if (clear_stat_cnt) {
		/* efface la ligne de statut (8 dernières lignes) */
		uint16_t *d = (uint16_t *)g_screen_ptr +
			g_screen_ppitch * (g_screen_height - 8);
		memset(d, 0, g_screen_ppitch * 8 * 2);
		clear_stat_cnt--;
	}

	/* menu "Scaler type" (VC4_FILTER_*) et "Aspect ratio" (VC4_ASPECT_*,
	 * rangé dans currentConfig.rotation : voir circle_menu.c) */
	present(g_screen_ptr, g_screen_width, g_screen_height, g_screen_ppitch,
		currentConfig.filter, currentConfig.rotation);
}

void plat_video_wait_vsync(void)
{
	/* avec le GPU, la synchro est faite par eglSwapBuffers (swap interval) */
	if (!use_gpu)
		circle_fb_wait_vsync();
}

void plat_video_clear_status(void)
{
	clear_stat_cnt = 1;
}

void plat_video_clear_buffers(void)
{
	memset(shadow_fb, 0, shadow_size);
	if (use_gpu)
		vc4_video_clear();
	else
		memset(circle_fb_buffer(), 0, circle_fb_pitch() * circle_fb_height() * 2);
}

void plat_video_menu_update(void)
{
}

void plat_video_menu_enter(int is_rom_loaded)
{
	if (use_gpu)
		vc4_video_set_vsync(1);	/* le menu n'a pas besoin de plus de 60 images/s */
}

void plat_video_menu_begin(void)
{
	g_menuscreen_ptr = shadow_fb;
}

void plat_video_menu_end(void)
{
	/* le menu : toujours en pixels nets, au format 4:3 */
	present(g_menuscreen_ptr, g_menuscreen_w, g_menuscreen_h, g_menuscreen_pp,
		VC4_FILTER_NEAREST, VC4_ASPECT_GAME);
	g_menuscreen_ptr = NULL;
}

void plat_video_menu_leave(void)
{
}

void plat_video_loop_prepare(void)
{
	printf("circle: loop_prepare\n");

	/* le son de Circle tourne à fréquence fixe : on l'impose à PicoDrive */
	currentConfig.s_PsndRate = CIRCLE_SOUND_RATE;
	PicoIn.sndRate = CIRCLE_SOUND_RATE;

	/* option "VSync" du menu : eglSwapBuffers attend la synchro verticale.
	 * Sans elle, le GPU affiche quand même à la synchro (pas de déchirure),
	 * c'est PicoDrive qui règle la vitesse avec son horloge. */
	if (use_gpu)
		vc4_video_set_vsync(currentConfig.EmuOpt & EOPT_VSYNC);

	/* avec le GPU, l'image doit arriver à sa taille native (ex. 160x144
	 * pour la Game Gear) : c'est le GPU qui l'agrandit. Avec OFF ou
	 * software, PicoDrive la poserait au milieu d'un cadre de 320x240.
	 * Appelé par emu_video_mode_change() juste avant qu'il lise ces deux
	 * réglages, donc imposer "hardware" ici suffit. */
	if (use_gpu) {
		currentConfig.scaling = EOPT_SCALE_HW;
		currentConfig.vscaling = EOPT_SCALE_HW;
	}

	g_screen_width = 320;
	g_screen_height = 240;
	plat_video_set_size(320, 240);
	plat_video_set_buffer(g_screen_ptr);
}

void plat_show_cursor(int on)
{
}

int plat_grab_cursor(int on)
{
	return 0;
}

int plat_has_wm(void)
{
	return 0;
}

void plat_set_window(int w, int h)
{
}

/* ===================================================================== */
/* Temps                                                                 */
/* ===================================================================== */

unsigned int plat_get_ticks_ms(void)
{
	return (unsigned int)(circle_ticks_us64() / 1000);
}

unsigned int plat_get_ticks_us(void)
{
	return circle_ticks_us();
}

void plat_wait_till_us(unsigned int us_to)
{
	while ((signed int)(us_to - circle_ticks_us()) > 0)
		circle_yield();		/* laisse tourner les tâches de VCHIQ */
}

void plat_sleep_ms(int ms)
{
	circle_poll();		/* manettes branchées/débranchées pendant le menu */
	if (ms > 0)
		circle_sleep_us(ms * 1000);
}

int plat_wait_event(int *fds_hnds, int count, int timeout_ms)
{
	if (timeout_ms > 0)
		plat_sleep_ms(timeout_ms);
	return -1;	/* pas d'événements par descripteur de fichier */
}

/* ===================================================================== */
/* Fichiers                                                              */
/* ===================================================================== */

int plat_get_root_dir(char *dst, int len)
{
	snprintf(dst, len, "%s", ROOT_DIR);
#ifdef EMUBOOT
	mkdir("/os", 0755);		/* carte emuBoot : tout dans /os/AdviceOS */
	mkdir(OS_DIR, 0755);
#endif
	mkdir(ROOT_DIR_MK, 0755);
	return strlen(dst);
}

int plat_get_skin_dir(char *dst, int len)
{
	snprintf(dst, len, "%sskin/", ROOT_DIR);
	return strlen(dst);
}

int plat_get_data_dir(char *dst, int len)
{
	snprintf(dst, len, "%s", DATA_DIR);
	return strlen(dst);
}

int plat_is_dir(const char *path)
{
	DIR *dir = opendir(path);
	if (dir) {
		closedir(dir);
		return 1;
	}
	return 0;
}

/* ===================================================================== */
/* Mémoire et cache                                                      */
/* ===================================================================== */

/* Pas de mémoire virtuelle : l'adresse demandée n'est qu'une indication.
 * Le tas de Circle n'aligne pas au-delà d'une ligne de cache (64 octets,
 * memalign(4096) déclenche l'assertion "nAlign <= HEAP_BLOCK_ALIGN") :
 * on aligne donc nous-mêmes sur 4 Ko, comme mmap, et on garde l'adresse du
 * bloc d'origine juste avant le bloc aligné pour pouvoir le libérer. */
#define MMAP_ALIGN 4096

void *plat_mmap(unsigned long addr, size_t size, int need_exec, int is_fixed)
{
	uintptr_t aligned;
	void *raw;

	raw = malloc(size + MMAP_ALIGN + sizeof(void *));
	if (raw == NULL) {
		printf("circle: plat_mmap(%u) failed\n", (unsigned)size);
		return NULL;
	}

	aligned = ((uintptr_t)raw + sizeof(void *) + MMAP_ALIGN - 1)
		  & ~(uintptr_t)(MMAP_ALIGN - 1);
	((void **)aligned)[-1] = raw;

	memset((void *)aligned, 0, size);
	return (void *)aligned;
}

void plat_munmap(void *ptr, size_t size)
{
	if (ptr != NULL)
		free(((void **)ptr)[-1]);
}

void *plat_mremap(void *ptr, size_t oldsize, size_t newsize)
{
	void *p = plat_mmap(0, newsize, 0, 0);

	if (p != NULL && ptr != NULL)
		memcpy(p, ptr, oldsize < newsize ? oldsize : newsize);
	plat_munmap(ptr, oldsize);
	return p;
}

int plat_mem_set_exec(void *ptr, size_t size)
{
	return 0;	/* la mémoire est déjà exécutable sous Circle */
}

void *plat_mem_get_for_drc(size_t size)
{
	return NULL;	/* PicoDrive utilise alors son tampon statique */
}

int plat_drc_jit_set_exec(void *ptr, size_t size)
{
	return 0;
}

void plat_drc_jit_protect(int writable)
{
}

void cache_flush_d_inval_i(void *start_addr, void *end_addr)
{
	circle_cache_flush(start_addr, end_addr);
}

/* ===================================================================== */
/* Divers                                                                */
/* ===================================================================== */

void plat_update_volume(int has_changed, int is_up)
{
}

void plat_debug_cat(char *str)
{
}

void lprintf(const char *fmt, ...)
{
	va_list vl;

	va_start(vl, fmt);
	vprintf(fmt, vl);
	va_end(vl);
}

/* image de fond du menu : demande libpng, pas encore disponible */
int readpng(void *dest, const char *fname, readpng_what what, int w, int h)
{
	return -1;
}

/* ===================================================================== */
/* Fonctions C absentes de la bibliothèque C de Circle (circle-newlib)   */
/* ===================================================================== */

int access(const char *path, int mode)
{
	struct stat st;

	if (stat(path, &st) != 0) {
		errno = ENOENT;
		return -1;
	}
	return 0;
}

/* Le tas de Circle aligne au maximum sur une ligne de cache (64 octets).
 * Seul LZMA (images .chd) l'utilise, avec 128 octets, pour l'efficacité du
 * cache uniquement : on limite donc l'alignement au maximum possible. */
#define CIRCLE_HEAP_ALIGN 64

int posix_memalign(void **memptr, size_t alignment, size_t size)
{
	if (alignment > CIRCLE_HEAP_ALIGN)
		alignment = CIRCLE_HEAP_ALIGN;
	*memptr = memalign(alignment, size);
	return *memptr ? 0 : ENOMEM;
}

int alphasort(const struct dirent **a, const struct dirent **b)
{
	return strcoll((*a)->d_name, (*b)->d_name);
}

int scandir(const char *dirp, struct dirent ***namelist,
	    int (*filter)(const struct dirent *),
	    int (*compar)(const struct dirent **, const struct dirent **))
{
	struct dirent *ent, **list = NULL, **tmp;
	int n = 0, cap = 0;
	DIR *dir;

	dir = opendir(dirp);
	if (dir == NULL)
		return -1;

	while ((ent = readdir(dir)) != NULL) {
		if (filter && !filter(ent))
			continue;
		if (n == cap) {
			cap = cap ? cap * 2 : 64;
			tmp = realloc(list, cap * sizeof(*list));
			if (tmp == NULL)
				goto fail;
			list = tmp;
		}
		list[n] = malloc(sizeof(*ent));
		if (list[n] == NULL)
			goto fail;
		memcpy(list[n], ent, sizeof(*ent));
		n++;
	}
	closedir(dir);

	if (compar && n > 1)
		qsort(list, n, sizeof(*list),
		      (int (*)(const void *, const void *))compar);

	*namelist = list;
	return n;

fail:
	while (n > 0)
		free(list[--n]);
	free(list);
	closedir(dir);
	return -1;
}

/* ===================================================================== */
/* Chargement des cartouches (appelé par emu.c, patch picodrive-emu)     */
/* ===================================================================== */

#include <strings.h>
#include <fatfs/ff.h>

/* Lit une ROM de cartouche directement avec FatFs dans un tampon alloué
 * (même méthode que mega-pi), sans passer par fopen/fread.
 * Renvoie 0 si c'est fait, -1 pour laisser PicoDrive utiliser son chemin
 * normal (archives .zip, images CD, fichiers .vgm...). */
int plat_circle_read_rom(const char *path, unsigned char **buf, unsigned int *size)
{
	static const char *exts[] = {
		"bin", "gen", "smd", "md", "32x", "pco", "sms", "gg", "sg", "sc", NULL
	};
	const char *ext = strrchr(path, '.');
	unsigned char *data;
	UINT got = 0;
	FSIZE_t len;
	FRESULT res;
	FIL file;
	int i;

	if (ext == NULL)
		return -1;
	for (i = 0; exts[i] != NULL; i++)
		if (strcasecmp(ext + 1, exts[i]) == 0)
			break;
	if (exts[i] == NULL)
		return -1;

	printf("circle: read_rom %s\n", path);
	res = f_open(&file, path, FA_READ);
	if (res != FR_OK) {
		printf("circle: f_open failed (%d)\n", (int)res);
		return -1;
	}

	len = f_size(&file);
	if (len == 0 || len > 64 * 1024 * 1024) {
		f_close(&file);
		return -1;
	}

	/* +4 : PicoCartLoad arrondit la taille au multiple de 4 supérieur */
	data = calloc(1, (size_t)len + 4);
	if (data == NULL) {
		f_close(&file);
		return -1;
	}

	res = f_read(&file, data, (UINT)len, &got);
	f_close(&file);
	printf("circle: read_rom %u/%u bytes (%d)\n", (unsigned)got, (unsigned)len, (int)res);

	if (res != FR_OK || got != len) {
		free(data);
		return -1;
	}

	*buf = data;
	*size = (unsigned int)len;
	return 0;
}
