/************************************************************************************
** File:     oplus_speaker_manager_platform.h
** Copyright (C), 2026, OPLUS Mobile Comm Corp., Ltd
**
** Description:
**      PA manager platform-layer API.
**      Used by machine drivers to enable/disable PA channels and add controls/DAPM.
**
** Version:  2.0
************************************************************************************/

#ifndef __OPLUS_AUDIO_PA_MANAGER_PLATFORM_H__
#define __OPLUS_AUDIO_PA_MANAGER_PLATFORM_H__

#include <sound/soc.h>

/**
 * oplus_pa_add_controls() - Register all mixer kcontrols to a component.
 * @cmpnt: Target ASoC component.
 *
 * Return: 0 on success, negative errno on failure.
 */
int oplus_pa_add_controls(struct snd_soc_component *cmpnt);

/**
 * oplus_pa_add_dapm() - Register DAPM widget + routes to a card's DAPM context.
 * @dapm: Card DAPM context.
 *
 * Reads routing from DT property.
 *
 * Return: 0 on success, negative errno on failure.
 */
int oplus_pa_add_dapm(struct snd_soc_dapm_context *dapm);

#endif /* __OPLUS_AUDIO_PA_MANAGER_PLATFORM_H__ */
