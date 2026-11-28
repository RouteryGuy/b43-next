/* SPDX-License-Identifier: GPL-2.0 */
#ifndef B43_RADIO_2065_H_
#define B43_RADIO_2065_H_

/*
 * The RC calibration engine, as the 2069's (radio_2069.h) at 0x11: its
 * fields are those wl's three passes write on the HP 2230
 */
#define R2065_RCCAL_CFG			0x011
#define  R2065_RCCAL_CFG_START		0x0001
#define  R2065_RCCAL_CFG_INIT		0x0002	/* reads back clear */
#define  R2065_RCCAL_CFG_MODE		0x0018
#define  R2065_RCCAL_CFG_MODE_SHIFT	3
#define R2065_RCCAL_KICK		0x012
#define  R2065_RCCAL_KICK_GO		0x0001
#define  R2065_RCCAL_KICK_NLOOP		0xff00
#define  R2065_RCCAL_KICK_NLOOP_SHIFT	8
#define R2065_RCCAL_SEED		0x013
#define R2065_RCCAL_STAT		0x014
#define  R2065_RCCAL_STAT_DONE		0x0010
#define R2065_RCCAL_CODE		0x017

#endif /* B43_RADIO_2065_H_ */
