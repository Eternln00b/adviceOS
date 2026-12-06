/*
 * frontend.c - frontend façon XMB (RetroArch) pour PicoDrive sur Circle
 *
 * Une rangée d'icônes horizontale (les colonnes), et sous l'icône choisie
 * la liste verticale de ses entrées :
 *   Réglages | Infos | Mega Drive | Master System | Game Gear | Mega CD | SG-1000
 * Les colonnes de consoles n'apparaissent que si leur dossier contient des
 * jeux (/roms/megadrive, /roms/mastersystem, ...).
 *
 * Pas d'animation de fond : une image (FE_DIR background.png). Seuls les
 * déplacements sont animés (glissement, agrandissement, fondu), par simple
 * interpolation vers la position voulue à chaque image.
 *
 * Fichiers sur la carte SD :
 *   FE_DIR : font.ttf, background.png, icons/<nom>.png
 *   FE_DIR frontend.cfg (réglages, écrit ici)
 *   /roms/<console>/ (+ gamelist.xml et images, ex. produits par Skraper)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>

#include "platform/libpicofe/input.h"
#include "platform/libpicofe/plat.h"
#include "platform/common/version.h"

#include "frontend.h"
#include "ui.h"
#include "vc4_video.h"
#include "pd_circle.h"
#include "bgload.h"

int  in_circle_menu_keys(void);		/* in_circle.c */
void in_circle_sync(void);

#include "os_paths.h"	/* FE_DIR : /frontend/, ou /os/AdviceOS/frontend/ avec emuBoot */
#define ROMS_DIR	"/roms/"
#define CFG_FILE	FE_DIR "frontend.cfg"
#define ICON_MAX	256		/* taille max des icônes chargées */
#define BOXART_MAX	768		/* taille max des jaquettes chargées */

/* couleurs */
#define COL_TEXT	0xffffff
#define COL_SUB		0xc8d4ff
#define COL_BG		0x061650	/* si pas d'image de fond */

/* ---------------------------------------------------------------------- */
/* Données                                                                */
/* ---------------------------------------------------------------------- */

enum item_kind {
	IT_GAME,
	IT_OPTIONS, IT_GAMELIST, IT_RESCAN, IT_REBOOT, IT_HALT,
	IT_INFO,	/* texte seul (matériel, version) */
};

struct item {
	enum item_kind kind;
	char *label;		/* nom affiché */
	char *sublabel;		/* texte sous l'entrée choisie (ou NULL) */
	char *value;		/* valeur à droite (infos) ou NULL */
	char *file;		/* jeu : nom du fichier dans le dossier */
	char *image;		/* jeu : jaquette indiquée par gamelist.xml */
	int image_tried;	/* jeu : on a déjà cherché sa jaquette */
	int image_none;		/* jeu : aucune jaquette trouvée */
};

struct system_def {
	const char *title;
	const char *dirs[3];	/* noms de dossier acceptés sous /roms/ */
	const char *exts;	/* extensions, séparées par des ';' */
	const char *icon;	/* icônes : <icon>.png et <icon>-content.png */
};

static const struct system_def systems[] = {
	{ "Mega Drive",    { "megadrive", "genesis", NULL }, ";md;bin;gen;smd;zip;", "megadrive" },
	{ "Master System", { "mastersystem", NULL },          ";sms;zip;",            "mastersystem" },
	{ "Game Gear",     { "gamegear", NULL },              ";gg;zip;",             "gamegear" },
	{ "Mega CD",       { "segacd", "megacd", NULL },      ";cue;chd;iso;",        "segacd" },
	{ "SG-1000",       { "sg-1000", "sg1000", NULL },     ";sg;sc;zip;",          "sg1000" },
};
#define NUM_SYSTEMS (int)(sizeof(systems) / sizeof(systems[0]))

struct category {
	const char *title;
	const struct system_def *sys;	/* NULL : Réglages ou Infos */
	char dir[64];			/* dossier des jeux */
	ui_tex icon, item_icon;
	struct item *items;
	int count, cap;
	int sel;
	float scroll;			/* position affichée (animée vers sel) */
};

enum { CAT_SETTINGS, CAT_INFO, CAT_FIRST_SYSTEM };
#define MAX_CATS (CAT_FIRST_SYSTEM + NUM_SYSTEMS)

static struct category s_cats[MAX_CATS];
static int   s_visible[MAX_CATS], s_nvisible;	/* colonnes affichées */
static int   s_cur;				/* index dans s_visible */
static float s_cat_scroll;

static ui_tex s_bg, s_icon_options, s_icon_gamelist, s_icon_rescan, s_icon_reboot,
	       s_icon_halt, s_icon_hw, s_icon_on, s_icon_off;
static float s_boxart_alpha;

static int  s_ready;
static char s_err[64];		/* raison d'un échec de frontend_init */
static int  s_use_gamelist = 1;
static char s_msg[128];
static unsigned s_msg_until;

/* mise en page, en pixels pour un écran de 1080 lignes (x S) */
static float S;
static int   W, H;

/* ---------------------------------------------------------------------- */
/* Petits outils                                                          */
/* ---------------------------------------------------------------------- */

static char *xstrdup(const char *s)
{
	return s ? strdup(s) : NULL;
}

static void item_free(struct item *it)
{
	free(it->label);
	free(it->sublabel);
	free(it->value);
	free(it->file);
	free(it->image);
	memset(it, 0, sizeof(*it));
}

static struct item *add_item(struct category *c, enum item_kind kind, const char *label,
			     const char *sublabel)
{
	struct item *it;

	if (c->count == c->cap) {
		int cap = c->cap ? c->cap * 2 : 16;
		struct item *n = realloc(c->items, cap * sizeof(*n));
		if (n == NULL)
			return NULL;
		c->items = n;
		c->cap = cap;
	}
	it = &c->items[c->count++];
	memset(it, 0, sizeof(*it));
	it->kind = kind;
	it->label = xstrdup(label);
	it->sublabel = xstrdup(sublabel);
	return it;
}

static void clear_items(struct category *c)
{
	int i;

	for (i = 0; i < c->count; i++)
		item_free(&c->items[i]);
	c->count = 0;
}

static void load_icon(ui_tex *t, const char *name)
{
	char path[128];

	snprintf(path, sizeof(path), FE_DIR "icons/%s.png", name);
	if (ui_load_png(path, t, ICON_MAX) != 0)
		printf("frontend: icon %s missing\n", path);
}

static int ext_ok(const struct system_def *sys, const char *name)
{
	const char *dot = strrchr(name, '.');
	char ext[12];
	int i;

	if (dot == NULL || strlen(dot + 1) >= sizeof(ext) - 2)
		return 0;
	ext[0] = ';';
	for (i = 0; dot[1 + i]; i++)
		ext[1 + i] = tolower((unsigned char)dot[1 + i]);
	ext[1 + i] = ';';
	ext[2 + i] = 0;
	return strstr(sys->exts, ext) != NULL;
}

/* "Sonic (USA).md" -> "Sonic (USA)" */
static char *strip_ext(const char *name)
{
	char *s = strdup(name), *dot;

	if (s && (dot = strrchr(s, '.')) != NULL && dot != s)
		*dot = 0;
	return s;
}

static void show_message(const char *msg)
{
	snprintf(s_msg, sizeof(s_msg), "%s", msg);
	s_msg_until = plat_get_ticks_ms() + 3000;
}

const char *frontend_error(void)
{
	return s_err;
}

void frontend_message(const char *msg)
{
	show_message(msg);
}

/* ---------------------------------------------------------------------- */
/* Réglages du frontend (FE_DIR frontend.cfg)                             */
/* ---------------------------------------------------------------------- */

static void cfg_load(void)
{
	char line[300];
	FILE *f = fopen(CFG_FILE, "r");

	if (f == NULL)
		return;
	while (fgets(line, sizeof(line), f)) {
		char *eq = strchr(line, '='), *end;
		if (eq == NULL)
			continue;
		*eq++ = 0;
		end = eq + strlen(eq);
		while (end > eq && (end[-1] == '\n' || end[-1] == '\r'))
			*--end = 0;
		if (strcmp(line, "gamelist") == 0)
			s_use_gamelist = atoi(eq) != 0;
	}
	fclose(f);
}

static void cfg_save(void)
{
	FILE *f = fopen(CFG_FILE, "w");

	if (f == NULL)
		return;
	fprintf(f, "gamelist=%d\n", s_use_gamelist);
	fclose(f);
}

/* ---------------------------------------------------------------------- */
/* gamelist.xml (format EmulationStation, produit par Skraper etc.)        */
/* ---------------------------------------------------------------------- */

/* contenu de <tag>...</tag> entre start et end, entités XML décodées */
static char *xml_tag(const char *start, const char *end, const char *tag)
{
	char open[32], close[32];
	const char *a, *b;
	char *out, *o;

	snprintf(open, sizeof(open), "<%s>", tag);
	snprintf(close, sizeof(close), "</%s>", tag);
	a = strstr(start, open);
	if (a == NULL || a > end)
		return NULL;
	a += strlen(open);
	b = strstr(a, close);
	if (b == NULL || b > end)
		return NULL;

	out = o = malloc(b - a + 1);
	if (out == NULL)
		return NULL;
	while (a < b) {
		static const struct { const char *e; char c; } ent[] = {
			{ "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' },
			{ "&quot;", '"' }, { "&apos;", '\'' },
		};
		int i, done = 0;
		if (*a == '&') {
			for (i = 0; i < 5; i++) {
				size_t l = strlen(ent[i].e);
				if (a + l <= b && strncmp(a, ent[i].e, l) == 0) {
					*o++ = ent[i].c;
					a += l;
					done = 1;
					break;
				}
			}
		}
		if (!done)
			*o++ = *a++;
	}
	*o = 0;
	return out;
}

static int cmp_file(const void *a, const void *b)
{
	return strcmp(((const struct item *)a)->file, ((const struct item *)b)->file);
}

/* chemin du gamelist ("./x", "x", "/roms/..") -> chemin complet */
static char *full_path(const char *dir, const char *p)
{
	char buf[512];

	if (p[0] == '/')
		return strdup(p);
	if (p[0] == '.' && p[1] == '/')
		p += 2;
	snprintf(buf, sizeof(buf), "%s/%s", dir, p);
	return strdup(buf);
}

static void read_gamelist(struct category *c)
{
	char path[128], *xml, *p;
	long len;
	FILE *f;
	int named = 0;

	snprintf(path, sizeof(path), "%s/gamelist.xml", c->dir);
	f = fopen(path, "rb");
	if (f == NULL)
		return;
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	fseek(f, 0, SEEK_SET);
	xml = malloc(len + 1);
	if (xml == NULL || fread(xml, 1, len, f) != (size_t)len) {
		free(xml);
		fclose(f);
		return;
	}
	fclose(f);
	xml[len] = 0;

	/* recherche par nom de fichier : liste triée sur "file" */
	qsort(c->items, c->count, sizeof(struct item), cmp_file);

	for (p = xml; (p = strstr(p, "<game")) != NULL; ) {
		char *end = strstr(p, "</game>");
		char *gpath, *name, *image, *base;
		struct item key, *it;

		if (end == NULL)
			break;
		gpath = xml_tag(p, end, "path");
		name = xml_tag(p, end, "name");
		image = xml_tag(p, end, "image");
		if (image == NULL)
			image = xml_tag(p, end, "thumbnail");

		if (gpath) {
			base = strrchr(gpath, '/');
			key.file = base ? base + 1 : gpath;
			it = bsearch(&key, c->items, c->count, sizeof(struct item), cmp_file);
			if (it) {
				if (name && name[0]) {
					free(it->label);
					it->label = name;
					name = NULL;
					free(it->sublabel);
					it->sublabel = strdup(it->file);
					named++;
				}
				if (image && image[0]) {
					free(it->image);
					it->image = full_path(c->dir, image);
				}
			}
		}
		free(gpath);
		free(name);
		free(image);
		p = end + 7;
	}
	free(xml);
	printf("frontend: %s: %d names from gamelist.xml\n", c->dir, named);
}

/* ---------------------------------------------------------------------- */
/* Contenu des colonnes                                                   */
/* ---------------------------------------------------------------------- */

static int cmp_label(const void *a, const void *b)
{
	return strcasecmp(((const struct item *)a)->label, ((const struct item *)b)->label);
}

static void scan_system(struct category *c)
{
	const struct system_def *sys = c->sys;
	struct dirent *de;
	DIR *d = NULL;
	int i;

	clear_items(c);
	c->dir[0] = 0;
	for (i = 0; sys->dirs[i] && d == NULL; i++) {
		snprintf(c->dir, sizeof(c->dir), ROMS_DIR "%s", sys->dirs[i]);
		d = opendir(c->dir);
	}
	if (d == NULL)
		return;

	while ((de = readdir(d)) != NULL) {
		struct item *it;
		char *label;

		if (de->d_name[0] == '.' || !ext_ok(sys, de->d_name))
			continue;
		label = strip_ext(de->d_name);
		it = add_item(c, IT_GAME, label, NULL);
		free(label);
		if (it)
			it->file = strdup(de->d_name);
	}
	closedir(d);

	if (s_use_gamelist && c->count)
		read_gamelist(c);
	if (c->count)
		qsort(c->items, c->count, sizeof(struct item), cmp_label);
	if (c->sel >= c->count)
		c->sel = c->count ? c->count - 1 : 0;
	printf("frontend: %s: %d games\n", c->dir, c->count);
}

static void build_settings(void)
{
	struct category *c = &s_cats[CAT_SETTINGS];

	clear_items(c);
	add_item(c, IT_OPTIONS, "PicoDrive options",
		 "Display, sound, gamepads and advanced options");
	add_item(c, IT_GAMELIST, "Use gamelist.xml",
		 "Names and box art of scraped games (Skraper...)");
	add_item(c, IT_RESCAN, "Refresh the game list",
		 "Read the folders in " ROMS_DIR " again");
	add_item(c, IT_REBOOT, "Restart", "Restart the Raspberry Pi");
	add_item(c, IT_HALT, "Power off",
		 "Shut the Raspberry Pi down before unplugging it");
}

static void set_value(struct item *it, const char *fmt, unsigned a, unsigned b)
{
	char buf[64];

	snprintf(buf, sizeof(buf), fmt, a, b);
	free(it->value);
	it->value = strdup(buf);
}

/* valeurs du matériel (rafraîchies chaque seconde quand la colonne est visible) */
static void update_hw(void)
{
	struct category *c = &s_cats[CAT_INFO];
	struct circle_hw hw;
	int i;

	circle_hw_info(&hw);
	for (i = 0; i < c->count; i++) {
		struct item *it = &c->items[i];
		if (strcmp(it->label, "Model") == 0) {
			free(it->value);
			it->value = strdup(hw.model);
		} else if (strcmp(it->label, "CPU") == 0) {
			char buf[64];
			snprintf(buf, sizeof(buf), hw.soc[0] ? "%s (%s)" : "%s", hw.cpu, hw.soc);
			free(it->value);
			it->value = strdup(buf);
		} else if (strcmp(it->label, "CPU clock") == 0)
			set_value(it, "%u MHz (max %u)", hw.cpu_mhz, hw.cpu_max_mhz);
		else if (strcmp(it->label, "GPU") == 0) {
			if (hw.gpu_core_mhz == hw.gpu_v3d_mhz)
				set_value(it, "%u MHz", hw.gpu_core_mhz, 0);
			else
				set_value(it, "%u MHz (3D: %u MHz)", hw.gpu_core_mhz, hw.gpu_v3d_mhz);
		} else if (strcmp(it->label, "SDRAM") == 0)
			set_value(it, "%u MHz", hw.sdram_mhz, 0);
		else if (strcmp(it->label, "Temperature") == 0)
			set_value(it, "%u °C", hw.temp_c, 0);
		else if (strcmp(it->label, "Memory") == 0)
			set_value(it, "ARM: %u MB, GPU: %u MB", hw.arm_mem_mb,
				  hw.gpu_mem_mb ? hw.gpu_mem_mb : hw.ram_mb - hw.arm_mem_mb);
		else if (strcmp(it->label, "Resolution") == 0)
			set_value(it, "%u x %u", W, H);
	}
}

static void build_info(void)
{
	struct category *c = &s_cats[CAT_INFO];
	struct item *it;

	clear_items(c);

	it = add_item(c, IT_INFO, "System", "Built on " __DATE__);
	if (it)
		it->value = strdup(OS_NAME " " OS_VERSION);

	/* matériel */
	add_item(c, IT_INFO, "Model", "Detected Raspberry Pi board");
	add_item(c, IT_INFO, "CPU", "Architecture name");
	add_item(c, IT_INFO, "CPU clock", "Current and maximum clock");
	add_item(c, IT_INFO, "GPU", "VideoCore IV: core and 3D engine clocks");
	add_item(c, IT_INFO, "SDRAM", "Memory clock");
	add_item(c, IT_INFO, "Temperature", "CPU temperature");
	add_item(c, IT_INFO, "Memory", "Split between the CPU and the GPU");
	add_item(c, IT_INFO, "Resolution", "Screen resolution");
	it = add_item(c, IT_INFO, "Emulator", "PicoDrive, irixxxx's fork");
	if (it)
		it->value = strdup("PicoDrive " VERSION);

	update_hw();
}

/* colonnes affichées : Réglages, Infos, puis les consoles qui ont des jeux */
static void update_visible(void)
{
	int i, cur_cat = s_nvisible ? s_visible[s_cur] : -1;

	s_nvisible = 0;
	for (i = 0; i < MAX_CATS; i++)
		if (i < CAT_FIRST_SYSTEM || s_cats[i].count > 0)
			s_visible[s_nvisible++] = i;

	s_cur = 0;
	for (i = 0; i < s_nvisible; i++)
		if (s_visible[i] == cur_cat)
			s_cur = i;
}

static void rescan(int notify)
{
	int i, total = 0;
	char msg[64];

	for (i = CAT_FIRST_SYSTEM; i < MAX_CATS; i++) {
		scan_system(&s_cats[i]);
		total += s_cats[i].count;
	}
	update_visible();
	if (total == 0)
		show_message("No games: put the ROMs in /roms/megadrive, /roms/gamegear...");
	else if (notify) {
		snprintf(msg, sizeof(msg), "%d games found", total);
		show_message(msg);
	}
}

int frontend_init(void)
{
	float xs;
	int i;

	if (!vc4_video_ready()) {
		snprintf(s_err, sizeof(s_err), "frontend: no GPU (gpu=0?)");
		return -1;
	}
	if (ui_init() != 0) {
		snprintf(s_err, sizeof(s_err), "frontend: OpenGL init failed");
		return -1;
	}

	W = ui_width();
	H = ui_height();
	S = H / 1080.0f;

	/* composite (720x480 ou 720x576 affichés en 4:3) : pixels non carrés */
	xs = 1.0f;
	if (W == 720 && (H == 480 || H == 576))
		xs = ((float)W / H) / (4.0f / 3.0f);
	ui_set_xscale(xs);

	printf("frontend: %dx%d, loading font\n", W, H);
	if (ui_font_load(FE_DIR "font.ttf", 46 * S, 28 * S) != 0) {
		snprintf(s_err, sizeof(s_err), "frontend: " FE_DIR "font.ttf not found");
		printf("%s\n", s_err);
		return -1;
	}
	printf("frontend: loading background and icons\n");
	if (ui_load_png(FE_DIR "background.png", &s_bg, 0) != 0)
		printf("frontend: " FE_DIR "background.png missing\n");

	s_cats[CAT_SETTINGS].title = "Settings";
	load_icon(&s_cats[CAT_SETTINGS].icon, "settings");
	s_cats[CAT_INFO].title = "Information";
	load_icon(&s_cats[CAT_INFO].icon, "info");
	for (i = 0; i < NUM_SYSTEMS; i++) {
		struct category *c = &s_cats[CAT_FIRST_SYSTEM + i];
		char name[48];
		c->title = systems[i].title;
		c->sys = &systems[i];
		load_icon(&c->icon, systems[i].icon);
		snprintf(name, sizeof(name), "%s-content", systems[i].icon);
		load_icon(&c->item_icon, name);
	}
	load_icon(&s_icon_options, "options");
	load_icon(&s_icon_gamelist, "gamelist");
	load_icon(&s_icon_rescan, "rescan");
	load_icon(&s_icon_reboot, "reboot");
	load_icon(&s_icon_halt, "shutdown");
	load_icon(&s_icon_hw, "hardware");
	load_icon(&s_icon_on, "on");
	load_icon(&s_icon_off, "off");

	printf("frontend: scanning " ROMS_DIR "\n");
	bgload_init();
	cfg_load();
	build_settings();
	build_info();
	rescan(0);
	/* au démarrage : toujours la première colonne (Réglages), première entrée */
	s_cur = 0;
	s_cat_scroll = 0;

	s_ready = 1;
	printf("frontend: ready\n");
	return 0;
}

/* ---------------------------------------------------------------------- */
/* Dessin                                                                 */
/* ---------------------------------------------------------------------- */

/* rapproche v de target (animation) ; k = part du chemin faite par image */
static void approach(float *v, float target, float k)
{
	*v += (target - *v) * k;
	if (*v - target < 0.001f && target - *v < 0.001f)
		*v = target;
}

static float clampf(float v, float lo, float hi)
{
	return v < lo ? lo : v > hi ? hi : v;
}

static float fabsf_(float v)
{
	return v < 0 ? -v : v;
}

/* positions (unités 1080p) */
#define CAT_Y		250.0f	/* milieu de la rangée d'icônes */
#define CAT_SPACING	230.0f
#define CAT_SIZE_SEL	150.0f
#define CAT_SIZE	96.0f
#define SEL_Y		470.0f	/* milieu de l'entrée choisie */
#define SEL_GAP		125.0f	/* entrée choisie -> suivante (place du sous-titre) */
#define ITEM_STEP	78.0f
#define ABOVE_Y		(CAT_Y - 150.0f)	/* première entrée au-dessus des icônes */
#define ITEM_ICON_SEL	84.0f
#define ITEM_ICON	56.0f
#define LABEL_DX	95.0f	/* icône -> texte */

static float cat_x(void)
{
	return W * 0.30f;
}

/* hauteur d'une entrée selon sa distance d à l'entrée choisie (continue) */
static float item_y(float d)
{
	if (d >= 0) {
		if (d <= 1)
			return SEL_Y + SEL_GAP * d;
		return SEL_Y + SEL_GAP + (d - 1) * ITEM_STEP;
	}
	if (d >= -1)
		return SEL_Y + (SEL_Y - ABOVE_Y) * d;
	return ABOVE_Y + (d + 1) * ITEM_STEP;
}

static const ui_tex *item_icon(const struct category *c, const struct item *it)
{
	switch (it->kind) {
	case IT_GAME:     return &c->item_icon;
	case IT_OPTIONS:  return &s_icon_options;
	case IT_GAMELIST: return &s_icon_gamelist;
	case IT_RESCAN:   return &s_icon_rescan;
	case IT_REBOOT:   return &s_icon_reboot;
	case IT_HALT:     return &s_icon_halt;
	default:          return &s_icon_hw;
	}
}

static void draw_icon(const ui_tex *t, float cx, float cy, float size, float alpha)
{
	float w = size * ui_xscale();
	ui_image(t, cx - w / 2, cy - size / 2, w, size, alpha);
}

static void draw_items(struct category *c, float dx, float list_alpha)
{
	float x = cat_x() + dx, label_x = x + LABEL_DX * S;
	float max_w, value_x = W * 0.66f;
	int i, first, last;

	if (list_alpha <= 0.01f)
		return;

	/* seulement les entrées visibles à l'écran */
	first = (int)c->scroll - (int)(ABOVE_Y / ITEM_STEP) - 2;
	last = (int)c->scroll + (int)((1080 - SEL_Y) / ITEM_STEP) + 2;
	if (first < 0)
		first = 0;
	if (last > c->count - 1)
		last = c->count - 1;

	for (i = first; i <= last; i++) {
		struct item *it = &c->items[i];
		float d = i - c->scroll, f = clampf(1 - fabsf_(d), 0, 1);
		float y = item_y(d) * S, size = (ITEM_ICON + (ITEM_ICON_SEL - ITEM_ICON) * f) * S;
		float a = (0.5f + 0.5f * f) * list_alpha;

		if (y < -60 * S || y > H + 60 * S)
			continue;

		draw_icon(item_icon(c, it), x, y, size, a);

		if (c->sys)
			max_w = W * 0.62f - label_x;	/* place pour la jaquette */
		else if (it->value || it->kind == IT_GAMELIST)
			max_w = value_x - label_x - 30 * S;
		else
			max_w = W - label_x - 60 * S;
		ui_text_fit(UI_FONT_TITLE, label_x, y, it->label, max_w, COL_TEXT, a);

		/* sous-titre de l'entrée choisie */
		if (it->sublabel && f > 0.3f)
			ui_text_fit(UI_FONT_SMALL, label_x, y + 52 * S, it->sublabel,
				     W - label_x - 60 * S, COL_SUB, (f - 0.3f) / 0.7f * list_alpha);

		/* à droite : valeur, ou interrupteur */
		if (it->value)
			ui_text_fit(UI_FONT_SMALL, value_x, y, it->value, W - value_x - 40 * S,
				     COL_TEXT, a);
		if (it->kind == IT_GAMELIST)
			draw_icon(s_use_gamelist ? &s_icon_on : &s_icon_off,
				  value_x + 40 * S, y, 72 * S, a);
	}
}

/* Jaquettes : chemin du gamelist, sinon dossiers habituels. Lues et
 * décodées en arrière-plan (bgload.c) : le cœur 2 s'occupe du jeu choisi, le
 * cœur 3 précharge le suivant et le précédent. Le cœur 0 continue d'animer et
 * envoie les images prêtes au GPU, dans une petite réserve de textures : une
 * jaquette déjà préchargée s'affiche tout de suite. */
#define CACHE_SIZE	6

static struct {
	const struct item *item;
	ui_tex tex;
	unsigned used;			/* pour remplacer la moins récente */
} s_cache[CACHE_SIZE];
static unsigned s_cache_clock;
static const struct item *s_shown;	/* jaquette affichée (pour le fondu) */
static struct item *s_pending[BG_WORKERS];
static unsigned s_pending_id[BG_WORKERS], s_id_counter;
static int s_move_dir = 1;		/* sens du défilement : précharge devant d'abord */

static int cache_find(const struct item *it)
{
	int i;

	for (i = 0; i < CACHE_SIZE; i++)
		if (s_cache[i].item == it && s_cache[i].tex.id) {
			s_cache[i].used = ++s_cache_clock;
			return i;
		}
	return -1;
}

/* présente dans la réserve ? (sans la marquer comme utilisée) */
static int cache_has(const struct item *it)
{
	int i;

	for (i = 0; i < CACHE_SIZE; i++)
		if (s_cache[i].item == it && s_cache[i].tex.id)
			return 1;
	return 0;
}

static void cache_put(const struct item *it, const struct item *keep,
		      const unsigned char *pix, int w, int h)
{
	int i, slot = -1;

	for (i = 0; i < CACHE_SIZE && slot < 0; i++)
		if (!s_cache[i].tex.id)
			slot = i;
	if (slot < 0) {
		/* la moins récemment utilisée, sauf la jaquette du jeu choisi */
		unsigned best = ~0u;
		for (i = 0; i < CACHE_SIZE; i++)
			if (s_cache[i].item != keep && s_cache[i].used < best) {
				best = s_cache[i].used;
				slot = i;
			}
	}
	ui_free(&s_cache[slot].tex);
	ui_upload_rgba(&s_cache[slot].tex, pix, w, h);
	s_cache[slot].item = it;
	s_cache[slot].used = ++s_cache_clock;
}

/* après un rescan, les entrées ont changé de place en mémoire */
static void cache_clear(void)
{
	int i;

	for (i = 0; i < CACHE_SIZE; i++) {
		ui_free(&s_cache[i].tex);
		s_cache[i].item = NULL;
	}
	s_shown = NULL;
}

static void request_boxart(int worker, struct category *c, struct item *it)
{
	static const char *subdirs[] = {
		"media/box2dfront/%s.png", "media/images/%s.png", "images/%s.png",
		"images/%s-image.png", "boxart/%s.png", "Named_Boxarts/%s.png", NULL
	};
	char list[2048], *base;
	size_t n = 0;
	int i;

	list[0] = 0;
	if (it->image)
		n += snprintf(list + n, sizeof(list) - n, "%s\n", it->image);
	base = strip_ext(it->file);
	for (i = 0; base && subdirs[i] && n < sizeof(list) - 1; i++) {
		char rel[300];
		snprintf(rel, sizeof(rel), subdirs[i], base);
		n += snprintf(list + n, sizeof(list) - n, "%s/%s\n", c->dir, rel);
	}
	free(base);

	it->image_tried = 1;
	s_pending[worker] = it;
	s_pending_id[worker] = ++s_id_counter;
	bgload_request(worker, list, s_pending_id[worker], BOXART_MAX);
}

static void poll_worker(int worker, const struct item *keep)
{
	const unsigned char *pix;
	unsigned id;
	int w, h;

	if (!bgload_poll(worker, &id, &pix, &w, &h))
		return;
	if (id == s_pending_id[worker] && s_pending[worker]) {
		if (pix)
			cache_put(s_pending[worker], keep, pix, w, h);
		else
			s_pending[worker]->image_none = 1;	/* pas de jaquette */
		s_pending[worker] = NULL;
	}
	bgload_release(worker);
}

static int needs_boxart(const struct item *it)
{
	return !it->image_none && !cache_has(it)
	       && s_pending[BG_CURRENT] != it && s_pending[BG_PREFETCH] != it;
}

/* à chaque image : réponses des cœurs 2 et 3, nouvelles demandes */
static void update_boxart(struct category *c, int stable)
{
	struct item *it;
	int k;

	poll_worker(BG_CURRENT, c->count ? &c->items[c->sel] : NULL);
	poll_worker(BG_PREFETCH, c->count ? &c->items[c->sel] : NULL);
	if (!c->sys || c->count == 0 || stable < 3)
		return;

	/* le jeu choisi d'abord (cœur 2) */
	it = &c->items[c->sel];
	if (needs_boxart(it))
		request_boxart(BG_CURRENT, c, it);

	/* puis, si le cœur 3 est libre, les voisins : devant, derrière, deux devant */
	if (!bgload_available(BG_PREFETCH) || bgload_busy(BG_PREFETCH))
		return;
	for (k = 0; k < 3; k++) {
		int d = k == 0 ? s_move_dir : k == 1 ? -s_move_dir : 2 * s_move_dir;
		int n = c->sel + d;
		if (n < 0 || n >= c->count || !needs_boxart(&c->items[n]))
			continue;
		request_boxart(BG_PREFETCH, c, &c->items[n]);
		break;
	}
}

/* avant tout accès aux fichiers par le cœur 0 (et avant un rescan, qui
 * déplace les entrées en mémoire) */
static void boxart_stop(void)
{
	int i;

	bgload_idle();
	for (i = 0; i < BG_WORKERS; i++)
		s_pending[i] = NULL;
}

static void draw_boxart(struct category *c, float list_alpha)
{
	float max_w = W * 0.30f, max_h = H * 0.60f, w, h, cx = W * 0.79f, cy = H * 0.56f;
	const struct item *it;
	ui_tex *t;
	int idx;

	if (c->count == 0)
		return;
	it = &c->items[c->sel];
	idx = cache_find(it);
	if (idx < 0)
		return;
	t = &s_cache[idx].tex;
	if (s_shown != it) {
		s_shown = it;
		s_boxart_alpha = 0;
	}
	approach(&s_boxart_alpha, 1.0f, 0.2f);

	h = max_h;
	w = h * t->w / t->h * ui_xscale();
	if (w > max_w) {
		w = max_w;
		h = w / ui_xscale() * t->h / t->w;
	}
	ui_image(t, cx - w / 2, cy - h / 2, w, h, s_boxart_alpha * list_alpha);
}

static void draw_frame(float fade)
{
	static int frames;
	int i;

	if (frames < 3)		/* repères pour le mode diagnostic */
		printf("frontend: frame %d\n", frames++);

	if (s_bg.id) {
		ui_begin(0, 0, 0);
		ui_image_cover(&s_bg, 1.0f);
	} else
		ui_begin(((COL_BG >> 16) & 0xff) / 255.0f, ((COL_BG >> 8) & 0xff) / 255.0f,
			  (COL_BG & 0xff) / 255.0f);

	/* listes : celle de la colonne choisie, et ses voisines pendant le glissement */
	for (i = 0; i < s_nvisible; i++) {
		struct category *c = &s_cats[s_visible[i]];
		/* la liste qui s'en va disparaît vite : moins de superposition */
		float d = i - s_cat_scroll, a = clampf(1 - fabsf_(d) * 1.6f, 0, 1);
		if (a <= 0.01f)
			continue;
		draw_items(c, d * CAT_SPACING * S, a);
		if (c->sys)
			draw_boxart(c, a);
	}

	/* rangée d'icônes des colonnes */
	for (i = 0; i < s_nvisible; i++) {
		struct category *c = &s_cats[s_visible[i]];
		float d = i - s_cat_scroll, f = clampf(1 - fabsf_(d), 0, 1);
		float size = (CAT_SIZE + (CAT_SIZE_SEL - CAT_SIZE) * f) * S;
		float x = cat_x() + d * CAT_SPACING * S;
		if (x < -CAT_SIZE_SEL * S || x > W + CAT_SIZE_SEL * S)
			continue;
		draw_icon(&c->icon, x, CAT_Y * S, size, 0.75f + 0.25f * f);
	}

	/* message temporaire, en bas */
	if (s_msg[0] && (int)(s_msg_until - plat_get_ticks_ms()) > 0) {
		float tw = ui_text_width(UI_FONT_SMALL, s_msg), pad = 24 * S;
		float y = H - 90 * S;
		ui_rect((W - tw) / 2 - pad, y - 30 * S, tw + 2 * pad, 60 * S, 0x000000, 0.6f);
		ui_text(UI_FONT_SMALL, (W - tw) / 2, y, s_msg, COL_TEXT, 1.0f);
	} else
		s_msg[0] = 0;

	if (fade > 0.0f)
		ui_rect(0, 0, W, H, 0x000000, fade);

	ui_end();
}

/* ---------------------------------------------------------------------- */
/* Boucle                                                                 */
/* ---------------------------------------------------------------------- */

#define REPEAT_DELAY	350	/* ms avant la répétition d'une touche tenue */
#define REPEAT_RATE	70
#define REPEAT_FAST	30	/* après 1,5 s */

static void fade_out(void)
{
	float fade = 0;

	while (fade < 1.0f) {
		fade += 0.12f;
		draw_frame(fade > 1 ? 1 : fade);
	}
}

/* attend que toutes les touches soient relâchées (le menu de PicoDrive ou
 * le jeu ne doit pas voir l'appui qui a servi à valider ici) */
static void wait_release(void)
{
	while (in_circle_menu_keys() != 0)
		draw_frame(0);
	in_circle_sync();
}

static void move_item(struct category *c, int delta)
{
	int n = c->sel + delta;

	if (c->count == 0)
		return;
	if (n < 0)
		n = 0;
	if (n > c->count - 1)
		n = c->count - 1;
	c->sel = n;
}

enum fe_action frontend_run(char *path, int path_size)
{
	unsigned now, repeat_at = 0, held_since = 0, hw_at = 0;
	int prev, keys, stable = 0;
	float fade = 1.0f;
	const struct item *last_sel = NULL;

	vc4_video_set_vsync(1);
	prev = in_circle_menu_keys();	/* touches déjà tenues : ignorées */

	for (;;) {
		struct category *c = &s_cats[s_visible[s_cur]];
		struct item *it = c->count ? &c->items[c->sel] : NULL;
		int pressed, act = 0;

		now = plat_get_ticks_ms();
		keys = in_circle_menu_keys();
		pressed = keys & ~prev;

		/* directions : appui, puis répétition si la touche reste tenue */
		if (pressed & (PBTN_UP | PBTN_DOWN | PBTN_LEFT | PBTN_RIGHT | PBTN_L | PBTN_R)) {
			act = pressed;
			repeat_at = now + REPEAT_DELAY;
			held_since = now;
		} else if ((keys & (PBTN_UP | PBTN_DOWN | PBTN_L | PBTN_R))
			   && (int)(now - repeat_at) >= 0) {
			act = keys & (PBTN_UP | PBTN_DOWN | PBTN_L | PBTN_R);
			repeat_at = now + ((now - held_since) > 1500 ? REPEAT_FAST : REPEAT_RATE);
		}
		prev = keys;

		if (act & PBTN_LEFT && s_cur > 0)
			s_cur--;
		if (act & PBTN_RIGHT && s_cur < s_nvisible - 1)
			s_cur++;
		if (act & (PBTN_UP | PBTN_L))
			s_move_dir = -1;
		if (act & (PBTN_DOWN | PBTN_R))
			s_move_dir = 1;
		if (act & PBTN_UP)
			move_item(c, -1);
		if (act & PBTN_DOWN)
			move_item(c, 1);
		if (act & PBTN_L)
			move_item(c, -10);
		if (act & PBTN_R)
			move_item(c, 10);

		/* validation */
		if ((pressed & PBTN_MOK) && it) {
			switch (it->kind) {
			case IT_GAME:
				snprintf(path, path_size, "%s/%s", c->dir, it->file);
				boxart_stop();
				fade_out();
				wait_release();
				return FE_LAUNCH;
			case IT_OPTIONS:
				boxart_stop();
				wait_release();
				return FE_OPTIONS;
			case IT_GAMELIST:
				s_use_gamelist = !s_use_gamelist;
				boxart_stop();
				cfg_save();
				cache_clear();
				rescan(1);
				break;
			case IT_RESCAN:
				boxart_stop();
				cache_clear();
				rescan(1);
				break;
			case IT_REBOOT:
				boxart_stop();
				fade_out();
				return FE_REBOOT;
			case IT_HALT:
				boxart_stop();
				fade_out();
				/* écran "Shutdown" un instant, puis arrêt complet (kernel.cpp) */
				for (int i = 0; i < 90; i++) {
					float tw = ui_text_width(UI_FONT_TITLE, "Shutdown");
					float a = i < 15 ? i / 15.0f : 1.0f;
					ui_begin(0, 0, 0);
					ui_text(UI_FONT_TITLE, (W - tw) / 2, H / 2, "Shutdown",
						COL_TEXT, a);
					ui_end();
				}
				return FE_HALT;
			default:
				break;
			}
		}

		/* animations : chaque valeur se rapproche de sa cible */
		approach(&s_cat_scroll, s_cur, 0.22f);
		c = &s_cats[s_visible[s_cur]];
		approach(&c->scroll, c->sel, 0.25f);
		if (fade > 0)
			fade = fade > 0.1f ? fade - 0.1f : 0;

		/* jaquette : chargée quand la sélection ne bouge plus (~1/6 s) */
		it = c->count ? &c->items[c->sel] : NULL;
		stable = (it == last_sel) ? stable + 1 : 0;
		last_sel = it;
		update_boxart(c, stable);

		/* matériel : une fois par seconde, si la colonne Infos est visible */
		if (s_visible[s_cur] == CAT_INFO && (int)(now - hw_at) >= 0) {
			update_hw();
			hw_at = now + 1000;
		}

		draw_frame(fade);
	}
}
