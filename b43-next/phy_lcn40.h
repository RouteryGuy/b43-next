/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef B43_PHY_LCN40_H_
#define B43_PHY_LCN40_H_

#include "phy_common.h"

#define B43_LCN40_PAPD_ENTRIES	64

struct b43_phy_lcn40 {
	/* The TX power table's index the gains are at */
	u8 tx_pwr_curr_idx;
	/* The hardware control's start index, in half steps */
	u16 tssi_idx;
	/*
	 * Frames transmitted at the hardware control's turn-on, at the last
	 * sense or at the watchdog's last move of the start index
	 */
	u16 tssi_tx_cnt;
	/* The watchdog's RX gain adjustment, 0 down to B43_LCN40_RXGAIN_MIN */
	s8 rxgain_adj;
	/* Its turns since it last wrote the RX gain */
	u8 rxgain_quiet;
	/* The microcode's count it read at its last turn, once it has one */
	u16 rxgain_cnt;
	bool rxgain_cnt_valid;
	/* The temperature sense's values, 0x476, 0x477, 0x479 and 0x47a */
	u16 sense[4];
	/* The TX I/Q-LO calibration's results, and whether it ran */
	s16 txiqcc[2];
	u16 txdidq;
	u16 loft[4];
	bool tx_iqlo_done;
	/* The PAPD calibration's table and registers, written back on a switch */
	u32 papd_table[B43_LCN40_PAPD_ENTRIES];
	u16 papd_regs[7];
	bool papd_done;
	/* The hardware control's target and the rates' offsets from it, qdBm */
	u8 tx_pwr_target;
	s8 tx_pwr_offset[20];
	/* Past the init, whose switch has the HT clock held by the core reset */
	bool init_done;
};

#define B43_LCN40_SENSE(i)	(0x476 + (i) + ((i) >= 2))

struct b43_phy_operations;
extern const struct b43_phy_operations b43_phyops_lcn40;

void b43_phy_lcn40_rewrite(struct b43_wldev *dev, u16 reg);

#endif /* B43_PHY_LCN40_H_ */
