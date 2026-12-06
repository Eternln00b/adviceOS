/*
 * sndout_circle.c - sortie son libpicofe pour Circle
 *
 * Remplace platform/libpicofe/sndout.c (qui ne connaît que SDL, ALSA et OSS).
 * Le son part vers la sortie HDMI de Circle (ou la prise jack avec
 * "snddevice=sndpwm" dans cmdline.txt), à fréquence fixe (CIRCLE_SOUND_RATE).
 */
#include <stdio.h>

#include "platform/libpicofe/sndout.h"
#include "pd_circle.h"

static int snd_circle_init(void)
{
	return 0;
}

static void snd_circle_exit(void)
{
	circle_sound_stop();
}

static int snd_circle_start(int rate, int stereo)
{
	if (rate != CIRCLE_SOUND_RATE)
		printf("sndout_circle: %d Hz demandes, sortie fixe a %d Hz\n",
		       rate, CIRCLE_SOUND_RATE);

	printf("circle: sound start (%s)\n", stereo ? "stereo" : "mono");
	return circle_sound_start(stereo ? 2 : 1);
}

static void snd_circle_stop(void)
{
	circle_sound_stop();
}

static void snd_circle_wait(void)
{
}

static int snd_circle_write_nb(const void *data, int bytes)
{
	return circle_sound_write(data, bytes);
}

struct sndout_driver sndout_current = {
	"circle",
	snd_circle_init,
	snd_circle_exit,
	snd_circle_start,
	snd_circle_stop,
	snd_circle_wait,
	snd_circle_write_nb,
};

void sndout_init(void)
{
	printf("using %s audio output driver\n", sndout_current.name);
}
