/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef B43_TABLES_PHY_LCN40_H_
#define B43_TABLES_PHY_LCN40_H_

struct b43_wldev;

void b43_phy_lcn40_tables_init(struct b43_wldev *dev);
void b43_lcn40tab_load_sw_ctl(struct b43_wldev *dev);
u16 b43_lcn40tab_txpwr_lock(struct b43_wldev *dev);
void b43_lcn40tab_txpwr_unlock(struct b43_wldev *dev, u16 save);

#endif /* B43_TABLES_PHY_LCN40_H_ */
