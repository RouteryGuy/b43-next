/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef B43_PHY_LCN40_H_
#define B43_PHY_LCN40_H_

#include "phy_common.h"

struct b43_phy_lcn40 {
	/* The TX power table's index the gains are at */
	u8 tx_pwr_curr_idx;
};

struct b43_phy_operations;
extern const struct b43_phy_operations b43_phyops_lcn40;

void b43_phy_lcn40_rewrite(struct b43_wldev *dev, u16 reg);

#endif /* B43_PHY_LCN40_H_ */
