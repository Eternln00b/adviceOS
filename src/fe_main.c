/*
 * fe_main.c - boucle principale de PicoDrive sur Circle, avec le frontend
 *
 * Remplace platform/common/main.c : même initialisation, mais
 *  - au démarrage, et quand on quitte un jeu, c'est le frontend (XMB) qui
 *    s'affiche au lieu du menu de PicoDrive ;
 *  - pendant un jeu, Select+Start ouvre toujours le menu de PicoDrive
 *    (sauvegardes d'état, options...), et son "Exit" ramène au frontend ;
 *  - "Redémarrer" / "Éteindre" du frontend terminent la boucle.
 * Sans GPU (gpu=0) ou sans les fichiers du frontend, le menu de PicoDrive
 * reste l'écran principal, comme avant.
 */
#include <stdio.h>
#include <string.h>

#include "platform/libpicofe/input.h"
#include "platform/libpicofe/plat.h"
#include "platform/libpicofe/menu.h"
#include "platform/common/menu_pico.h"
#include "platform/common/emu.h"
#include <pico/pico_types.h>
#include <pico/pico.h>

#include "frontend.h"
#include "pd_circle.h"

void circle_menu_options(void);		/* circle_menu.c */

char **g_argv;

/* quitte le jeu en cours et revient au frontend */
static void close_game(void)
{
	/* la SRAM est déjà enregistrée à la sortie de emu_loop() */
	PicoCartUnload();
	/* la config propre au jeu ne doit pas rester pour le frontend */
	emu_read_config(NULL, 0);
}

int pico_main(int argc, char *argv[])
{
	static char rom_path[512];
	int use_frontend, exit_mode = CIRCLE_EXIT_REBOOT;

	g_argv = argv;

	plat_early_init();
	in_init();
	plat_target_init();
	plat_init();
	menu_init();

	emu_prep_defconfig();
	emu_read_config(NULL, 0);
	emu_init();

	use_frontend = frontend_init() == 0;
	printf("circle: %s\n", use_frontend ? "frontend" : "PicoDrive menu");
	if (!use_frontend)
		menu_update_msg(frontend_error());	/* en bas du menu de PicoDrive */

	engineState = PGS_Menu;

	for (;;) {
		switch (engineState) {
		case PGS_Menu:
			if (PicoGameLoaded || !use_frontend) {
				menu_loop();		/* menu de PicoDrive */
				break;
			}
			switch (frontend_run(rom_path, sizeof(rom_path))) {
			case FE_LAUNCH:
				rom_fname_reload = rom_path;
				engineState = PGS_ReloadRom;
				break;
			case FE_OPTIONS:
				circle_menu_options();
				emu_write_config(0);	/* réglages globaux */
				break;
			case FE_HALT:
				exit_mode = CIRCLE_EXIT_HALT;
				goto endloop;
			case FE_REBOOT:
				goto endloop;
			}
			break;

		case PGS_TrayMenu:
			menu_loop_tray();
			break;

		case PGS_ReloadRom:
			if (emu_reload_rom(rom_fname_reload))
				engineState = PGS_Running;
			else {
				printf("PGS_ReloadRom == 0\n");
				if (use_frontend)
					frontend_message("Could not load this game");
				engineState = PGS_Menu;
			}
			break;

		case PGS_RestartRun:
			engineState = PGS_Running;
			/* fallthrough */

		case PGS_Running:
			emu_loop();
			break;

		case PGS_Quit:
			if (use_frontend) {
				/* "Exit" du menu de PicoDrive : retour au frontend */
				if (PicoGameLoaded)
					close_game();
				engineState = PGS_Menu;
				break;
			}
			goto endloop;

		default:
			printf("engine got into unknown state (%i), exitting\n", engineState);
			goto endloop;
		}
	}

endloop:
	emu_finish();
	plat_finish();
	plat_target_finish();

	return exit_mode;
}
