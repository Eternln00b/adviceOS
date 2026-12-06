/*
 * in_circle.c - pilote d'entrées libpicofe pour les manettes USB de Circle
 *
 * Deux pilotes : "pad1:" (joueur 1) et "pad2:" (joueur 2), chacun avec un
 * périphérique. Sur le modèle de platform/psp/in_psp.c.
 *
 * Touches (32 au maximum, pour la gestion des combinaisons de libpicofe) :
 *  - 0..3   : croix (boutons, hat ou stick, selon la manette)
 *  - 4..16  : boutons des manettes "connues" de Circle (PS3/PS4/Xbox/Switch Pro)
 *  - 17..31 : boutons bruts des manettes génériques (HID)
 *
 * Select+Start ouvre le menu de PicoDrive (combinaison libpicofe : deux
 * touches liées à la même action "menu").
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "platform/libpicofe/input.h"
#include "platform/common/input_pico.h"

#include "pd_circle.h"

/* masques des boutons des manettes connues (circle/usb/usbgamepad.h) */
#define CB_GUIDE	(1u << 0)
#define CB_LT		(1u << 3)
#define CB_RT		(1u << 4)
#define CB_LB		(1u << 5)
#define CB_RB		(1u << 6)
#define CB_Y		(1u << 7)
#define CB_B		(1u << 8)
#define CB_A		(1u << 9)
#define CB_X		(1u << 10)
#define CB_SELECT	(1u << 11)
#define CB_L3		(1u << 12)
#define CB_R3		(1u << 13)
#define CB_START	(1u << 14)

enum {
	K_UP, K_DOWN, K_LEFT, K_RIGHT,
	K_A, K_B, K_X, K_Y, K_LB, K_RB, K_LT, K_RT,
	K_SELECT, K_START, K_GUIDE, K_L3, K_R3,
	K_BTN1,			/* bouton brut 0 d'une manette générique */
	NKEYS = 32
};
#define NRAW (NKEYS - K_BTN1)	/* 15 boutons bruts */

static const char * const key_names[NKEYS] = {
	"Up", "Down", "Left", "Right",
	"A", "B", "X", "Y", "LB", "RB", "LT", "RT",
	"Select", "Start", "Guide", "L3", "R3",
	"Btn 1", "Btn 2", "Btn 3", "Btn 4", "Btn 5", "Btn 6", "Btn 7", "Btn 8",
	"Btn 9", "Btn 10", "Btn 11", "Btn 12", "Btn 13", "Btn 14", "Btn 15",
};

static const struct { unsigned mask; int key; } known_map[] = {
	{ CB_A, K_A }, { CB_B, K_B }, { CB_X, K_X }, { CB_Y, K_Y },
	{ CB_LB, K_LB }, { CB_RB, K_RB }, { CB_LT, K_LT }, { CB_RT, K_RT },
	{ CB_SELECT, K_SELECT }, { CB_START, K_START }, { CB_GUIDE, K_GUIDE },
	{ CB_L3, K_L3 }, { CB_R3, K_R3 },
};

static unsigned get_keys(int idx)
{
	struct circle_pad pad;
	unsigned keys = 0;
	int i;

	circle_pad_get(idx, &pad);
	if (!pad.connected)
		return 0;

	if (pad.up)    keys |= 1u << K_UP;
	if (pad.down)  keys |= 1u << K_DOWN;
	if (pad.left)  keys |= 1u << K_LEFT;
	if (pad.right) keys |= 1u << K_RIGHT;

	if (pad.known) {
		for (i = 0; i < (int)(sizeof(known_map) / sizeof(known_map[0])); i++)
			if (pad.buttons & known_map[i].mask)
				keys |= 1u << known_map[i].key;
	} else {
		for (i = 0; i < NRAW; i++)
			if (pad.buttons & (1u << i))
				keys |= 1u << (K_BTN1 + i);
	}

	return keys;
}

/* ---------------------------------------------------------------------- */
/* Affectations par défaut                                                 */
/* ---------------------------------------------------------------------- */

/* Manettes connues (positions façon Xbox) :
 *   X (gauche) -> A, A (bas) -> B, B (droite) -> C
 *   LB -> X, Y (haut) -> Y, RB -> Z, Start -> Start, Select -> Mode
 * Manettes génériques (disposition courante des manettes USB façon SNES :
 *   Btn1 = X, Btn2 = A, Btn3 = B, Btn4 = Y, Btn5 = L, Btn6 = R,
 *   Btn9 = Select, Btn10 = Start) : mêmes positions. */
#define PAD_BINDS(T, o) \
	{ K_UP,    T, GBTN_UP + (o) },    { K_DOWN,  T, GBTN_DOWN + (o) }, \
	{ K_LEFT,  T, GBTN_LEFT + (o) },  { K_RIGHT, T, GBTN_RIGHT + (o) }, \
	{ K_X,     T, GBTN_A + (o) },     { K_A,     T, GBTN_B + (o) }, \
	{ K_B,     T, GBTN_C + (o) },     { K_LB,    T, GBTN_X + (o) }, \
	{ K_Y,     T, GBTN_Y + (o) },     { K_RB,    T, GBTN_Z + (o) }, \
	{ K_START, T, GBTN_START + (o) }, { K_SELECT, T, GBTN_MODE + (o) }, \
	{ K_BTN1 + 3, T, GBTN_A + (o) },  { K_BTN1 + 2, T, GBTN_B + (o) }, \
	{ K_BTN1 + 1, T, GBTN_C + (o) },  { K_BTN1 + 4, T, GBTN_X + (o) }, \
	{ K_BTN1 + 0, T, GBTN_Y + (o) },  { K_BTN1 + 5, T, GBTN_Z + (o) }, \
	{ K_BTN1 + 9, T, GBTN_START + (o) }, { K_BTN1 + 8, T, GBTN_MODE + (o) }

/* Select + Start -> menu (combinaison : les deux touches portent l'action) */
#define MENU_BINDS \
	{ K_SELECT, IN_BINDTYPE_EMU, PEVB_MENU }, { K_START, IN_BINDTYPE_EMU, PEVB_MENU }, \
	{ K_BTN1 + 8, IN_BINDTYPE_EMU, PEVB_MENU }, { K_BTN1 + 9, IN_BINDTYPE_EMU, PEVB_MENU }

static const struct in_default_bind defbinds_p1[] = {
	PAD_BINDS(IN_BINDTYPE_PLAYER12, 0),
	MENU_BINDS,
	{ 0, 0, 0 }
};

static const struct in_default_bind defbinds_p2[] = {
	PAD_BINDS(IN_BINDTYPE_PLAYER12, 16),	/* joueur 2 = bits 16..31 */
	MENU_BINDS,
	{ 0, 0, 0 }
};

/* ---------------------------------------------------------------------- */
/* Navigation dans le menu                                                 */
/* ---------------------------------------------------------------------- */

static const struct { int key; int pbtn; } menu_map[] = {
	{ K_UP, PBTN_UP }, { K_DOWN, PBTN_DOWN },
	{ K_LEFT, PBTN_LEFT }, { K_RIGHT, PBTN_RIGHT },
	{ K_A, PBTN_MOK }, { K_B, PBTN_MBACK },
	{ K_X, PBTN_MA2 }, { K_Y, PBTN_MA3 },
	{ K_LB, PBTN_L }, { K_RB, PBTN_R },
	{ K_GUIDE, PBTN_MENU },
	/* manettes génériques façon SNES : A (Btn2) valide, B (Btn3) retour */
	{ K_BTN1 + 1, PBTN_MOK }, { K_BTN1 + 2, PBTN_MBACK },
	{ K_BTN1 + 0, PBTN_MA2 }, { K_BTN1 + 3, PBTN_MA3 },
	{ K_BTN1 + 4, PBTN_L }, { K_BTN1 + 5, PBTN_R },
	{ K_START, PBTN_MOK }, { K_BTN1 + 9, PBTN_MOK },
};
#define MENU_MAP_SIZE (int)(sizeof(menu_map) / sizeof(menu_map[0]))

/* ---------------------------------------------------------------------- */
/* Pilote                                                                  */
/* ---------------------------------------------------------------------- */

#define PREFIX_P1 "pad1:"
#define PREFIX_P2 "pad2:"

static int combo_keys[CIRCLE_MAX_PADS], combo_acts[CIRCLE_MAX_PADS];
static unsigned old_keys[CIRCLE_MAX_PADS];

#define DEV_INDEX(drv_data) ((int)(intptr_t)(drv_data) - 1)

static void in_circle_probe(const in_drv_t *drv)
{
	int idx = strcmp(drv->prefix, PREFIX_P2) == 0;

	in_register(idx ? PREFIX_P2 "Gamepad 2" : PREFIX_P1 "Gamepad 1", -1,
		    (void *)(intptr_t)(idx + 1), NKEYS, key_names, 1);
}

static const char * const *in_circle_get_key_names(const in_drv_t *drv, int *count)
{
	*count = NKEYS;
	return key_names;
}

static int in_circle_update(void *drv_data, const int *binds, int *result)
{
	int idx = DEV_INDEX(drv_data);
	int type_start = 0;
	unsigned keys;
	int i, t;

	if (!binds)
		return 0;

	if (idx == 0)
		circle_poll();

	keys = get_keys(idx);

	if (keys & combo_keys[idx]) {
		result[IN_BINDTYPE_EMU] = in_combos_do(keys, binds, NKEYS - 1,
						combo_keys[idx], combo_acts[idx]);
		type_start = IN_BINDTYPE_PLAYER12;
	}

	for (i = 0; keys; i++, keys >>= 1) {
		if (!(keys & 1))
			continue;
		for (t = type_start; t < IN_BINDTYPE_COUNT; t++)
			result[t] |= binds[IN_BIND_OFFS(i, t)];
	}

	return 0;
}

static int in_circle_update_keycode(void *drv_data, int *is_down)
{
	int idx = DEV_INDEX(drv_data);
	unsigned keys, diff;
	int i;

	if (idx == 0)
		circle_poll();

	keys = get_keys(idx);
	diff = keys ^ old_keys[idx];
	if (diff == 0)
		return -1;

	for (i = 0; i < NKEYS; i++)
		if (diff & (1u << i))
			break;

	old_keys[idx] ^= 1u << i;
	if (is_down)
		*is_down = !!(keys & (1u << i));
	return i;
}

static int in_circle_menu_translate(void *drv_data, int keycode, char *charcode)
{
	int i;

	if (keycode < 0) {
		/* action du menu -> touche */
		keycode = -keycode;
		for (i = 0; i < MENU_MAP_SIZE; i++)
			if (menu_map[i].pbtn == keycode)
				return menu_map[i].key;
	} else {
		for (i = 0; i < MENU_MAP_SIZE; i++)
			if (menu_map[i].key == keycode)
				return menu_map[i].pbtn;
	}
	return 0;
}

static int in_circle_clean_binds(void *drv_data, int *binds, int *def_binds)
{
	int idx = DEV_INDEX(drv_data);
	int i, t, count = 0;

	for (i = 0; i < NKEYS; i++)
		for (t = 0; t < IN_BINDTYPE_COUNT; t++)
			if (binds[IN_BIND_OFFS(i, t)])
				count++;

	in_combos_find(binds, NKEYS - 1, &combo_keys[idx], &combo_acts[idx]);
	return count;
}

static const in_drv_t in_circle_drv_p1 = {
	.prefix         = PREFIX_P1,
	.probe          = in_circle_probe,
	.get_key_names  = in_circle_get_key_names,
	.clean_binds    = in_circle_clean_binds,
	.update         = in_circle_update,
	.update_keycode = in_circle_update_keycode,
	.menu_translate = in_circle_menu_translate,
};

static const in_drv_t in_circle_drv_p2 = {
	.prefix         = PREFIX_P2,
	.probe          = in_circle_probe,
	.get_key_names  = in_circle_get_key_names,
	.clean_binds    = in_circle_clean_binds,
	.update         = in_circle_update,
	.update_keycode = in_circle_update_keycode,
	.menu_translate = in_circle_menu_translate,
};

/* ---------------------------------------------------------------------- */
/* Pour le frontend (frontend.c)                                           */
/* ---------------------------------------------------------------------- */

/* état actuel des touches de navigation (PBTN_*), des deux manettes, sans
 * attente : le frontend lit l'état à chaque image pour ses animations */
int in_circle_menu_keys(void)
{
	int idx, i, pbtn = 0;

	circle_poll();
	for (idx = 0; idx < CIRCLE_MAX_PADS; idx++) {
		unsigned keys = get_keys(idx);
		for (i = 0; i < MENU_MAP_SIZE; i++)
			if (keys & (1u << menu_map[i].key))
				pbtn |= menu_map[i].pbtn;
	}
	return pbtn;
}

/* à appeler en quittant le frontend : les touches tenues ne seront pas
 * vues comme de nouveaux appuis par le menu de PicoDrive ou par le jeu */
void in_circle_sync(void)
{
	int idx;

	circle_poll();
	for (idx = 0; idx < CIRCLE_MAX_PADS; idx++)
		old_keys[idx] = get_keys(idx);
}

void in_circle_init(void)
{
	memset(combo_keys, 0, sizeof(combo_keys));
	memset(combo_acts, 0, sizeof(combo_acts));
	memset(old_keys, 0, sizeof(old_keys));

	in_register_driver(&in_circle_drv_p1, defbinds_p1, NULL, NULL);
	in_register_driver(&in_circle_drv_p2, defbinds_p2, NULL, NULL);
}
