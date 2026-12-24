/************************************************************************************
** File:     oplus_speaker_manager_codec.h
** Copyright (C), 2026, OPLUS Mobile Comm Corp., Ltd
**
** Description:
**      Unified PA (Power Amplifier) manager type definitions.
**      Provided to third-party Smart PA codec drivers (AWINIC/NXP/SI/etc.)
**
** Version:  2.0
**
** --------------------------- Revision History: --------------------------------
************************************************************************************/

#ifndef __OPLUS_AUDIO_PA_MANAGER_CODEC_H__
#define __OPLUS_AUDIO_PA_MANAGER_CODEC_H__

#include <sound/soc.h>

/** On/Off status */
enum oplus_pa_state {
	PA_OFF = 0,
	PA_ON  = 1,
};

/*
 * Work mode
 */
enum oplus_pa_work_mode {
	PA_WM_OFF         = 0,
	PA_WM_MUSIC       = 1,
	PA_WM_VOICE       = 2,
	PA_WM_FM          = 3,
	PA_WM_RECEIVER    = 4,
	PA_WM_FACTORY     = 5,
	PA_WM_COUNT,
};

enum oplus_boost_voltage_level {
	PA_BOOST_LEVEL_1       = 0,
	PA_BOOST_LEVEL_2       = 1,
	PA_BOOST_LEVEL_3       = 2,
	PA_BOOST_LEVEL_4       = 3,
	PA_BOOST_LEVEL_MAX,
};

/** PA chip manufacturer */
enum oplus_pa_mfr {
	PA_MFR_GOODIX    = 0,
	PA_MFR_AWINIC = 1,
	PA_MFR_SI     = 2,
	PA_MFR_FSM    = 3,
	PA_MFR_COUNT,
};

struct oplus_pa_ops;
struct oplus_pa_device;

/* ================================================================== */
/* PA Device Descriptor - one per physical Smart PA chip               */
/* ================================================================== */
struct oplus_pa_device {
	uint32_t chipset;		/* Chip ID (pa_mfr or custom bitmask) */
	int channel;
	int state;
	int mode;
	int vdd_need;			/* Does this chip need external VDD? */
	const struct oplus_pa_ops *ops;	/* Driver-supplied operation vector */
	void *drv_data;			/* Private data for driver use */
};

/* ================================================================== */
/* PA Device Ops - registered by each Smart PA driver                  */
/* ================================================================== */
struct oplus_pa_ops {
	void (*enable)(struct oplus_pa_device *dev, int on);
	int (*boost_voltage_set)(struct oplus_pa_device *dev, int value);
	int (*mode_set)(struct oplus_pa_device *dev, int mode);
	void (*force_mute_set)(struct oplus_pa_device *dev, int mute);
	int (*feedback_set)(int value);
	int (*feedback_bypass_set)(int value);
};

/* ================================================================== */
/* Public API - for Codec / PA driver registration                     */
/* ================================================================== */

/**
 * oplus_pa_is_registered() - Look up a registered PA device by channel.
 * @channel: Channel to find
 *
 * Return: true, or false if not found.
 */
bool oplus_pa_is_registered(int channel);

/**
 * oplus_pa_register() - Register a Smart PA device into the manager.
 * @dev: Device descriptor.
 *
 * Allocates internal node and adds to global device list.
 */
void oplus_pa_register(const struct oplus_pa_device *dev);

/**
 * oplus_pa_remove() - Unregister a previously registered PA device.
 * @channel: Channel to remove.
 *
 * Removes from list, frees node memory. If last device removed,
 * releases global status structure too.
 *
 * Return: 0 on success, negative errno on error.
 */
int oplus_pa_remove(int channel);

/**
 * pa_probe_lock() / pa_probe_unlock()
 * Serialize probe() across multiple PA driver modules.
 */
void oplus_pa_probe_lock(void);
void oplus_pa_probe_unlock(void);

#endif /* __OPLUS_AUDIO_PA_MANAGER_CODEC_H__ */
