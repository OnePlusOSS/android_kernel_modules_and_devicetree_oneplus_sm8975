/************************************************************************************
** File:     oplus_speaker_manager.h
** Copyright (C), 2026, OPLUS Mobile Comm Corp., Ltd
**
** Description:
**      PA manager mixer kcontrol callback declarations.
**      Internal to the PA manager module; referenced by kcontrol definition table.
**
** Version:  2.0
************************************************************************************/

#ifndef __OPLUS_AUDIO_PA_MANAGER_H__
#define __OPLUS_AUDIO_PA_MANAGER_H__

#include <sound/soc.h>

/* ---- Global Info Controls ---- */
int pa_channel_switch_info(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_info *uinfo);
int pa_channel_switch_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_channel_switch_set(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_chipset_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_chipset_set(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_vdd_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_vdd_set(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_boost_voltage_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_boost_voltage_set(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_mode_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_mode_set(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_force_mute_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_force_mute_set(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_feedback_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_feedback_set(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_feedback_bypass_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_feedback_bypass_set(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_switch_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
int pa_switch_set(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol);
#endif /* __OPLUS_AUDIO_PA_MANAGER_H__ */
