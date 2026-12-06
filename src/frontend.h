/*
 * frontend.h - frontend façon XMB (RetroArch) pour PicoDrive sur Circle
 */
#ifndef FRONTEND_H
#define FRONTEND_H

#ifdef __cplusplus
extern "C" {
#endif

enum fe_action {
	FE_LAUNCH,	/* lancer le jeu dont le chemin est rendu */
	FE_OPTIONS,	/* ouvrir les options de PicoDrive */
	FE_REBOOT,
	FE_HALT,
};

/* 0 = ok ; échec (pas de GPU, police introuvable...) : on garde le menu
 * de PicoDrive comme avant */
int  frontend_init(void);

/* raison de l'échec de frontend_init (affichée dans le menu de PicoDrive) */
const char *frontend_error(void);

/* boucle du frontend ; rend l'action choisie (et le chemin pour FE_LAUNCH) */
enum fe_action frontend_run(char *path, int path_size);

/* message affiché quelques secondes au prochain frontend_run */
void frontend_message(const char *msg);

#ifdef __cplusplus
}
#endif

#endif
