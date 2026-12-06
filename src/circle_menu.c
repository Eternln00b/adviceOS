// Options vidéo propres à la plateforme Circle.
// Inclus par platform/common/menu_pico.c (branche "#elif defined(__circle__)"),
// sur le modèle de platform/linux/menu.c, sans les options de fenêtre SDL.
//
// Valeurs de currentConfig.scaling / vscaling : EOPT_SCALE_NONE (0),
// EOPT_SCALE_SW (1, agrandi par PicoDrive), EOPT_SCALE_HW (2, image native
// agrandie par plat_circle.c : par le GPU, ou au facteur entier le plus grand
// sans GPU). Avec le GPU, "hardware" est imposé et ces deux réglages sont
// cachés : sinon l'image (ex. Game Gear 160x144) resterait au milieu d'un
// cadre de 320x240.
//
// currentConfig.filter ("Scaler type") sert au GPU (VC4_FILTER_*) :
//   nearest  = pixels nets (hauteur multiple entier de l'image)
//   sharp    = sharp-bilinear (net, pixels réguliers, à toute taille)
//   bilinear = lissage
// et, sans GPU, au "software scaling" de PicoDrive (0..2 restent valides).
//
// "Aspect ratio" (VC4_ASPECT_*) : format de l'image à l'écran. Ce réglage
// est rangé dans currentConfig.rotation, qui ne sert qu'à la plateforme UIQ :
// pas besoin de modifier la structure de PicoDrive, et il est enregistré
// dans la config comme les autres ("Aspect ratio = 16:9").

#define MA_CIRCLE_ASPECT	MA_OPT3_LAYER_X	/* identifiant libre sur cette plateforme */

static const char *men_scaling_opts[] = { "OFF", "software", "hardware", NULL };
static const char *men_filter_opts[]  = { "nearest", "sharp", "bilinear", NULL };
static const char *men_aspect_opts[]  = { "game", "4:3", "16:9", "full", NULL };

static const char h_stype[] = "GPU: nearest = sharp pixels (integer)\n"
			      "sharp = sharp bilinear (any size)\n"
			      "bilinear = smooth";
static const char h_aspect[] = "game = 4:3 (10:9 on Game Gear)\n"
			       "full = fill the whole screen";

static const char h_vsync[] = "GPU: wait for vertical sync\nwhen showing a frame";

#define MENU_OPTIONS_GFX \
	mee_enum      ("Horizontal scaling", MA_OPT_SCALING,    currentConfig.scaling,  men_scaling_opts), \
	mee_enum      ("Vertical scaling",   MA_OPT_VSCALING,   currentConfig.vscaling, men_scaling_opts), \
	mee_enum_h    ("Scaler type",        MA_OPT3_FILTERING, currentConfig.filter,   men_filter_opts, h_stype), \
	mee_enum_h    ("Aspect ratio",       MA_CIRCLE_ASPECT,  currentConfig.rotation, men_aspect_opts, h_aspect), \
	mee_onoff_h   ("Vsync",              MA_OPT2_VSYNC,     currentConfig.EmuOpt,   EOPT_VSYNC, h_vsync), \

#define MENU_OPTIONS_ADV

#include "pd_circle.h"	// circle_gpu_active()

static menu_entry e_menu_keyconfig[];
static menu_entry e_menu_gfx_options[];
static menu_entry e_menu_options[];
static void menu_enter(int is_rom_loaded);
static void menu_draw_prep(void);

// ouvre directement les options de PicoDrive ("Change options"), depuis le
// frontend ; revient quand on quitte ce menu avec Retour
void circle_menu_options(void)
{
	static int sel = 0;

	menu_enter(0);
	in_set_config_int(0, IN_CFG_BLOCKING, 1);
	me_loop_d(e_menu_options, &sel, menu_draw_prep, NULL);
	in_set_config_int(0, IN_CFG_BLOCKING, 0);
	plat_video_menu_leave();
}

// appelé depuis plat_init() (équivalent de linux_menu_init / psp_menu_init)
void circle_menu_init(void)
{
	int gpu = circle_gpu_active();

	me_enable(e_menu_keyconfig, MA_CTRL_DEADZONE, 0);

	// avec le GPU, le scaling est toujours "hardware" (imposé par
	// plat_video_loop_prepare) : on cache ces deux réglages
	me_enable(e_menu_gfx_options, MA_OPT_SCALING, !gpu);
	me_enable(e_menu_gfx_options, MA_OPT_VSCALING, !gpu);
}
