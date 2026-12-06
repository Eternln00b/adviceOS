/*
 * vc4_video.h - affichage par le GPU du Raspberry Pi (VideoCore IV)
 *
 * Dispmanx (couche plein écran) + EGL + OpenGL ES 2.0. L'image de PicoDrive
 * (RGB565) est envoyée dans une texture, puis dessinée agrandie sur tout
 * l'écran HDMI par le GPU, au format d'image du jeu.
 */
#ifndef VC4_VIDEO_H
#define VC4_VIDEO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* mode diagnostic (avant vc4_video_init) : l'image du GPU est réduite dans
 * le quart haut droit de l'écran, les messages restent visibles à gauche */
void vc4_video_debug_window(int on);

/* initialise le GPU (VCHIQ doit déjà tourner) ; 0 = ok */
int  vc4_video_init(void);

/* filtrage (currentConfig.filter) */
#define VC4_FILTER_NEAREST	0	/* pixels nets, hauteur multiple entier de l'image */
#define VC4_FILTER_SHARP	1	/* sharp-bilinear : net et régulier à toute taille */
#define VC4_FILTER_BILINEAR	2	/* lissage */

/* format de l'image à l'écran (currentConfig.rotation, menu "Aspect ratio") */
#define VC4_ASPECT_GAME		0	/* 4:3, 10:9 pour la Game Gear */
#define VC4_ASPECT_4_3		1
#define VC4_ASPECT_16_9		2
#define VC4_ASPECT_FULL		3	/* tout l'écran */

/* dessine une image RGB565 w x h (pitch_px pixels par ligne) sur l'écran */
void vc4_video_flip(const uint16_t *src, int w, int h, int pitch_px,
		    int filter, int aspect);

/* affiche ce qui a été dessiné (frontend : ui.c) */
void vc4_video_swap(void);

/* 1 = GPU initialisé */
int  vc4_video_ready(void);

/* écran noir */
void vc4_video_clear(void);

/* 1 = eglSwapBuffers attend la synchro verticale, 0 = non */
void vc4_video_set_vsync(int on);

/* taille de l'écran (après vc4_video_init) */
int  vc4_video_width(void);
int  vc4_video_height(void);

#ifdef __cplusplus
}
#endif

#endif
