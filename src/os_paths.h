/*
 * os_paths.h - dossiers d'AdviceOS sur la carte SD
 *
 * Seul sur la carte (setup.sh, choix 1) : organisation classique, à la
 * racine. Carte emuBoot partagée avec d'autres OS (setup.sh -e, compilé avec
 * EMUBOOT) : tout dans /os/AdviceOS/, à côté du noyau.
 */
#ifndef OS_PATHS_H
#define OS_PATHS_H

#ifdef EMUBOOT
#define OS_DIR		"/os/AdviceOS"
#define FE_DIR		OS_DIR "/frontend/"	/* habillage, frontend.cfg */
#define PD_DIR		OS_DIR "/picodrive"	/* config et sauvegardes de PicoDrive */
#else
#define FE_DIR		"/frontend/"
#define PD_DIR		"/picodrive"
#endif

#endif
