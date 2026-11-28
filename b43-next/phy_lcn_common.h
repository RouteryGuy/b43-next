/* SPDX-License-Identifier: GPL-2.0 */
#ifndef B43_PHY_LCN_COMMON_H_
#define B43_PHY_LCN_COMMON_H_

#include "phy_common.h"

/* What the LCN-PHY and the LCN40-PHY share of their registers */
#define B43_PHY_LCN_TABLE_ADDR			B43_PHY_OFDM(0x055) /* Table address */
#define B43_PHY_LCN_TABLE_DATALO		B43_PHY_OFDM(0x056) /* Table data low */
#define B43_PHY_LCN_TABLE_DATAHI		B43_PHY_OFDM(0x057) /* Table data high */

/* The TX power control's mode, in 0x4a4 */
#define B43_LCN_TX_PWR_CTRL_MASK		0xe000
#define B43_LCN_TX_PWR_CTRL_OFF			0x0000
#define B43_LCN_TX_PWR_CTRL_HW			0xe000

/* The offsets from the target of the 4 CCK, 8 OFDM and 8 MCS rates */
#define B43_LCN_TX_PWR_CTRL_RATE_OFFSET		0x340
#define B43_LCN_TX_PWR_RATES			20

#endif /* B43_PHY_LCN_COMMON_H_ */
