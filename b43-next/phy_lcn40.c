// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Broadcom B43 wireless driver
 *
 * The LCN40-PHY (BCM43142, radio 2065), from the stock driver's bus
 * traffic.
 */

#include "b43.h"
#include "main.h"
#include "phy_lcn_common.h"
#include "phy_lcn40.h"
#include "radio_2065.h"
#include "tables_phy_lcn_common.h"
#include "tables_phy_lcn40.h"

static int b43_phy_lcn40_op_allocate(struct b43_wldev *dev)
{
	dev->phy.lcn40 = kzalloc_obj(*dev->phy.lcn40);
	return dev->phy.lcn40 ? 0 : -ENOMEM;
}

static void b43_phy_lcn40_op_free(struct b43_wldev *dev)
{
	kfree(dev->phy.lcn40);
	dev->phy.lcn40 = NULL;
}

static void b43_phy_lcn40_op_prepare_structs(struct b43_wldev *dev)
{
	struct b43_phy_lcn40 *lcn40 = dev->phy.lcn40;

	memset(lcn40, 0, sizeof(*lcn40));
	lcn40->tssi_idx = B43_LCN_TX_PWR_CTRL_START_IDX;
}

/*
 * wl's read and write back of a register no bit of which changes on the
 * HP 2230: which bits it means is not known
 */
void b43_phy_lcn40_rewrite(struct b43_wldev *dev, u16 reg)
{
	b43_phy_set(dev, reg, 0);
}

/* The same for a register of the radio */
static void b43_radio_2065_rewrite(struct b43_wldev *dev, u16 reg)
{
	b43_radio_set(dev, reg, 0);
}

/* The field @mask of a radio register set to @val */
static void b43_radio_2065_mod(struct b43_wldev *dev, u16 reg, u16 mask,
			       u16 val)
{
	b43_radio_maskset(dev, reg, (u16)~mask, val & mask);
}

static void b43_phy_lcn40_set_tx_gain_override(struct b43_wldev *dev,
					       bool enable)
{
	b43_phy_maskset(dev, 0x4b0, ~0x80, enable << 7);
	b43_phy_maskset(dev, 0x43b, ~0x40, enable << 6);
	b43_phy_maskset(dev, 0x575, ~0x1000, enable << 12);
}

struct lcn40_tx_gains {
	u8 gm, pga, pad, dac;
};

static void b43_phy_lcn40_get_tx_gain(struct b43_wldev *dev,
				      struct lcn40_tx_gains *gains)
{
	u16 rfgain0, rfgain1;

	gains->dac = (b43_phy_read(dev, 0x439) & 0x380) >> 7;
	rfgain0 = b43_phy_read(dev, 0x4b5);
	rfgain1 = b43_phy_read(dev, 0x4fb);
	gains->gm = rfgain0 & 0xff;
	gains->pga = rfgain0 >> 8;
	gains->pad = rfgain1 & 0xff;
}

/* As the LCN-PHY's, less 0x4fc and 0x4fd */
static void b43_phy_lcn40_set_tx_gain(struct b43_wldev *dev,
				      const struct lcn40_tx_gains *gains)
{
	u16 pa_gain = (b43_phy_read(dev, 0x4fb) & 0x7f00) >> 8;
	u16 dac_ctrl;

	b43_phy_maskset(dev, 0x4b5, 0, gains->gm | gains->pga << 8);
	b43_phy_maskset(dev, 0x4fb, ~0x7fff, gains->pad | pa_gain << 8);
	dac_ctrl = (b43_phy_read(dev, 0x439) & 0xc7f) | gains->dac << 7;
	b43_phy_maskset(dev, 0x439, ~0xfff, dac_ctrl);
	b43_phy_lcn40_set_tx_gain_override(dev, true);
}

static void b43_phy_lcn40_set_pa_gain(struct b43_wldev *dev, u8 gain)
{
	b43_phy_maskset(dev, 0x4fb, ~0x7f00, gain << 8);
}

static u8 b43_phy_lcn40_get_bbmult(struct b43_wldev *dev)
{
	return b43_lcntab_read(dev, B43_LCNTAB16(0x0, 0x57)) >> 8;
}

static void b43_phy_lcn40_set_bbmult(struct b43_wldev *dev, u8 m0)
{
	b43_lcntab_write(dev, B43_LCNTAB16(0x0, 0x57), m0 << 8);
}

/* As the LCN-PHY's, with the rates' 20 offsets and wl's 0x44b around each */
static void b43_phy_lcn40_clear_tx_power_offsets(struct b43_wldev *dev)
{
	u16 save;

	save = b43_lcn40tab_txpwr_lock(dev);
	b43_lcntab_fill(dev, B43_LCNTAB32(0x7, B43_LCN_TX_PWR_CTRL_RATE_OFFSET),
			B43_LCN_TX_PWR_RATES, 0);
	b43_lcn40tab_txpwr_unlock(dev, save);

	save = b43_lcn40tab_txpwr_lock(dev);
	b43_lcntab_fill(dev, B43_LCNTAB32(0x7, 0x80), 64, 0);
	b43_lcn40tab_txpwr_unlock(dev, save);
}

/*
 * As the LCN-PHY's, 0x4d0's bit 2 and 0x478's bit 0 with the hardware control
 * as 0x6da's bit 6. To the hardware control, wl writes 0x46e and leaves npt
 * as it is; it sets its mode in one write, with no target, 0x4a9 or 0x525.
 * Leaving the hardware control is not in the capture.
 */
static void b43_phy_lcn40_set_tx_pwr_ctrl(struct b43_wldev *dev, u16 mode)
{
	struct b43_phy_lcn40 *lcn40 = dev->phy.lcn40;
	u16 old = b43_phy_read(dev, 0x4a4) & B43_LCN_TX_PWR_CTRL_MASK;
	bool hw = mode == B43_LCN_TX_PWR_CTRL_HW;

	b43_phy_maskset(dev, 0x6da, ~0x40, hw ? 0x40 : 0);
	b43_phy_maskset(dev, 0x6a3, ~0x10, hw ? 0 : 0x10);
	b43_phy_maskset(dev, 0x4d0, ~0x4, hw ? 0x4 : 0);
	b43_phy_maskset(dev, 0x478, ~0x1, hw ? 0x1 : 0);
	if (old == mode)
		return;

	if (old == B43_LCN_TX_PWR_CTRL_HW)
		b43_phy_lcn40_clear_tx_power_offsets(dev);
	if (hw) {
		b43_phy_maskset(dev, 0x4a4, ~0x1ff, lcn40->tssi_idx);
		b43_phy_lcn40_rewrite(dev, 0x4a5);
		b43_phy_write(dev, 0x46e, 0x1);
		lcn40->tssi_tx_cnt = b43_shm_read16(dev, B43_SHM_SHARED,
						    B43_SHM_SH_TXALLFRM);
		b43_phy_lcn40_set_tx_gain_override(dev, false);
	} else {
		b43_phy_lcn40_set_tx_gain_override(dev, true);
	}
	b43_phy_maskset(dev, 0x4a4, (u16)~B43_LCN_TX_PWR_CTRL_MASK, mode);
}

/* The index the gains are at: with the hardware control off, the last set */
static u8 b43_phy_lcn40_get_current_tx_pwr_idx(struct b43_wldev *dev)
{
	B43_WARN_ON((b43_phy_read(dev, 0x4a4) & B43_LCN_TX_PWR_CTRL_MASK) ==
		    B43_LCN_TX_PWR_CTRL_HW);
	return dev->phy.lcn40->tx_pwr_curr_idx;
}

/* The gains of an index of the TX power table */
static void b43_phy_lcn40_load_tx_pwr_index(struct b43_wldev *dev, u8 index)
{
	u32 iq = b43_lcntab_read(dev, B43_LCNTAB32(0x7, 0x140 + index));
	u32 gain = b43_lcntab_read(dev, B43_LCNTAB32(0x7, 0xc0 + index));
	struct lcn40_tx_gains gains = {
		.gm = gain & 0xff,
		.pga = (gain >> 8) & 0xff,
		.pad = (gain >> 16) & 0xff,
		.dac = (iq >> 28) & 0x7,
	};

	b43_phy_lcn40_set_tx_gain(dev, &gains);
	b43_phy_lcn40_set_pa_gain(dev, (gain >> 24) & 0x7f);
	b43_phy_lcn40_set_bbmult(dev, (iq >> 20) & 0xff);
	b43_phy_lcn40_set_tx_gain_override(dev, true);

	b43_phy_maskset(dev, 0x6a6, ~0x1fff,
		8 * b43_lcntab_read(dev, B43_LCNTAB32(0x7, 0x240 + index)));
}

static void b43_phy_lcn40_set_tx_pwr_by_index(struct b43_wldev *dev, u8 index)
{
	dev->phy.lcn40->tx_pwr_curr_idx = index;
	b43_phy_lcn40_set_tx_pwr_ctrl(dev, B43_LCN_TX_PWR_CTRL_OFF);
	b43_phy_lcn40_load_tx_pwr_index(dev, index);
	b43_phy_lcn40_rewrite(dev, 0x574);
}

/* As the LCN-PHY's, with 0x4a5's 9-bit delay */
static u16 b43_phy_lcn40_rfseq_tbl_adc_pwrup(struct b43_wldev *dev)
{
	u16 n1, n2, n3, n4, n5, n6, n;

	n1 = b43_phy_read(dev, 0x4a5) & 0x1ff;
	n2 = 1 << ((b43_phy_read(dev, 0x4a5) >> 12) & 0x7);
	n3 = b43_phy_read(dev, 0x40d) & 0xff;
	n4 = 1 << ((b43_phy_read(dev, 0x40d) >> 8) & 0x7);
	n5 = b43_phy_read(dev, 0x4a2) & 0xff;
	n6 = 1 << ((b43_phy_read(dev, 0x4a2) >> 8) & 0x7);
	n = 2 * (n1 + n2 + n3 + n4 + 2 * (n5 + n6)) + 80;

	return max_t(u16, n, 1600);
}

/*
 * As the LCN-PHY's, the SROM's RSSI parameters without vmid's 2 << 8, 0x40b
 * and 0x40c the HP 2230's
 */
static void b43_phy_lcn40_pwrctrl_rssiparams(struct b43_wldev *dev)
{
	struct ssbn_sprom *sprom = dev->dev->bus_sprom;
	u16 rssi = sprom->rssisav2g << 12 | sprom->rssismc2g << 4 |
		   sprom->rssismf2g;

	b43_phy_mask(dev, 0x4d8, ~0x1);
	b43_phy_mask(dev, 0x4d8, ~0x2);
	b43_phy_mask(dev, 0x4d7, ~0x8);
	b43_phy_maskset(dev, 0x4db, ~0x73ff, rssi);
	b43_phy_maskset(dev, 0x4dc, ~0x73ff, rssi);
	b43_phy_maskset(dev, 0x40a, ~0x73ff, rssi);
	b43_phy_maskset(dev, 0x40b, ~0x73ff, 2 << 12 | 9 << 4 | 5);
	b43_phy_maskset(dev, 0x40c, ~0x73ff, 1 << 12 | 10 << 4 | 13);
	b43_radio_set(dev, 0x0c8, 0x100);
	b43_radio_2065_rewrite(dev, 0x047);
}

/*
 * As the LCN-PHY's where wl's order is the same, with its own values (0x4a5's
 * delay 300 and log2 3, 0x40d's and 0x4a2's 0 << 8, 0x4d7's 1 << 8) and the
 * 2065's registers in place of the 2064's
 */
static void b43_phy_lcn40_tssi_setup(struct b43_wldev *dev)
{
	u32 ramp[128];
	int i;

	for (i = 0; i < ARRAY_SIZE(ramp); i++)
		ramp[i] = i;
	b43_lcntab_write_bulk(dev, B43_LCNTAB32(0x7, 0), ARRAY_SIZE(ramp), ramp);
	b43_lcntab_write_bulk(dev, B43_LCNTAB32(0x7, 0x2c0), ARRAY_SIZE(ramp),
			      ramp);

	b43_phy_lcn40_rewrite(dev, 0x4d9);
	b43_phy_lcn40_rewrite(dev, 0x4d9);
	b43_radio_mask(dev, 0x01c, ~0x4);
	b43_radio_mask(dev, 0x01c, ~0x10);
	b43_phy_lcn40_rewrite(dev, 0x637);
	b43_phy_mask(dev, 0x4a4, ~0x4000);
	b43_phy_set(dev, 0x4a4, 0x8000);
	b43_phy_mask(dev, 0x4d0, ~0x20);
	b43_phy_mask(dev, 0x4a4, ~0x1ff);
	b43_phy_maskset(dev, 0x4a5, ~0x1ff, 300);
	b43_phy_maskset(dev, 0x4a5, ~0x7000, 3 << 12);
	b43_phy_mask(dev, 0x4a5, ~0x1000);
	b43_phy_maskset(dev, 0x40d, ~0xff, 64);
	b43_phy_maskset(dev, 0x40d, ~0x700, 0);
	b43_phy_maskset(dev, 0x4a2, ~0xff, 64);
	b43_phy_maskset(dev, 0x4a2, ~0x700, 0);
	b43_phy_maskset(dev, 0x4a8, ~0xff, 0x1);
	b43_phy_lcn40_rewrite(dev, 0x4d0);
	b43_phy_lcn40_rewrite(dev, 0x50c);
	b43_phy_set(dev, 0x4a6, 0x8000);
	b43_phy_maskset(dev, 0x4a6, ~0x1ff, 0xff);
	b43_phy_maskset(dev, 0x49a, ~0x1ff, 0xff);
	b43_phy_set(dev, 0x4d7, 0x8);
	b43_phy_maskset(dev, 0x4d7, ~0x7000, 2 << 12);
	b43_phy_lcn40_clear_tx_power_offsets(dev);

	b43_lcntab_write(dev, B43_LCNTAB16(0x8, 6),
			 b43_phy_lcn40_rfseq_tbl_adc_pwrup(dev));
	b43_phy_set(dev, 0x4a4, 0x1000);
	b43_radio_set(dev, 0x01f, 0x1);
	b43_radio_set(dev, 0x0cd, 0x2);
	b43_radio_2065_rewrite(dev, 0x020);
	b43_radio_2065_rewrite(dev, 0x0ce);
	b43_radio_set(dev, 0x01c, 0x1);
	b43_radio_set(dev, 0x0c3, 0x2);
	b43_phy_set(dev, 0x4d7, 0x4);
	b43_phy_maskset(dev, 0x4d7, ~0xf00, 1 << 8);
	b43_radio_set(dev, 0x018, 0x1);
	b43_radio_set(dev, 0x024, 0x1);
	b43_radio_set(dev, 0x0c2, 0x8000);
	b43_radio_set(dev, 0x042, 0xc0);
	b43_radio_set(dev, 0x0c8, 0xc0);
	b43_radio_set(dev, 0x010, 0x1);
	b43_radio_set(dev, 0x00f, 0x1);
	b43_phy_lcn40_pwrctrl_rssiparams(dev);
}

/*
 * The dummy frame of the idle TSSI estimate, after wl's setup of the
 * registers the estimate saves. Around b43_dummy_transmission() wl also
 * holds the Bluetooth coexistence (0x6b4-0x6b8 and 0x6f0), which is not
 * done here.
 */
static void b43_phy_lcn40_dummy_tx(struct b43_wldev *dev)
{
	b43_phy_set(dev, 0x4de, 0x200);
	b43_phy_mask(dev, 0x4de, ~0x200);
	b43_phy_lcn40_rewrite(dev, 0x410);
	b43_phy_set(dev, 0x4de, 0x4000);
	b43_phy_set(dev, 0x4e6, 0x1);
	b43_phy_lcn40_rewrite(dev, 0x4e5);
	b43_phy_mask(dev, 0x4e5, ~0x1);
	b43_phy_mask(dev, 0x4de, ~0x4000);

	b43_dummy_transmission(dev, true, false);
}

/*
 * As the LCN-PHY's: the TSSI of a frame sent at index 127 with no baseband
 * gain. The field of
 * 0x4d0 the LCN-PHY's TSSI setup sets to 0x1f8, wl sets to 0x1d3 here.
 */
static void b43_phy_lcn40_idle_tssi_est(struct b43_wldev *dev)
{
	static const u16 save_regs[] = { 0x410, 0x4de, 0x4e6, 0x4e5 };
	u16 save_ctrl = b43_phy_read(dev, 0x4a4) & B43_LCN_TX_PWR_CTRL_MASK;
	u8 save_idx = b43_phy_lcn40_get_current_tx_pwr_idx(dev);
	u16 save_rf[2], save[ARRAY_SIZE(save_regs)];
	struct lcn40_tx_gains old_gains;
	bool old_override;
	u8 save_bbmult;
	u16 tssi;
	int i;

	save_rf[0] = b43_radio_read(dev, 0x0c6);
	save_rf[1] = b43_radio_read(dev, 0x0c7);
	for (i = 0; i < ARRAY_SIZE(save_regs); i++)
		save[i] = b43_phy_read(dev, save_regs[i]);
	b43_phy_read(dev, 0x4ab);

	b43_phy_lcn40_set_tx_pwr_ctrl(dev, B43_LCN_TX_PWR_CTRL_OFF);
	old_override = b43_phy_read(dev, 0x43b) & 0x40;
	b43_phy_lcn40_get_tx_gain(dev, &old_gains);
	b43_phy_lcn40_set_tx_gain_override(dev, true);
	b43_phy_lcn40_set_tx_pwr_by_index(dev, 127);
	b43_phy_set(dev, 0x4d7, 0x1);
	b43_phy_set(dev, 0x4d7, 0x40);
	b43_phy_lcn40_tssi_setup(dev);

	save_bbmult = b43_phy_lcn40_get_bbmult(dev);
	b43_phy_lcn40_set_bbmult(dev, 0);
	b43_phy_lcn40_dummy_tx(dev);
	b43_phy_read(dev, 0x4ab);

	tssi = b43_phy_read(dev, 0x63e) & 0x1ff;
	b43_phy_maskset(dev, 0x4a6, ~0x1ff, tssi);
	b43_phy_mask(dev, 0x44c, ~0x1000);

	b43_phy_lcn40_set_bbmult(dev, save_bbmult);
	b43_phy_lcn40_set_tx_gain_override(dev, old_override);
	b43_phy_lcn40_set_tx_gain(dev, &old_gains);
	b43_phy_lcn40_set_tx_pwr_by_index(dev, save_idx);
	b43_phy_lcn40_set_tx_pwr_ctrl(dev, save_ctrl);

	b43_radio_maskset(dev, 0x0c6, 0, save_rf[0]);
	b43_radio_maskset(dev, 0x0c7, 0, save_rf[1]);
	b43_phy_maskset(dev, 0x4d0, (u16)~(0x1ff << 6), 0x1d3 << 6);
	for (i = 0; i < ARRAY_SIZE(save_regs); i++)
		b43_phy_write(dev, save_regs[i], save[i]);
}

/* As the LCN-PHY's, without its floor at the power of TSSI 125 */
static void b43_phy_lcn40_load_tssi_pwr(struct b43_wldev *dev)
{
	struct ssbn_sprom *sprom = dev->dev->bus_sprom;
	s32 b0 = (s16)sprom->pa0b0, b1 = (s16)sprom->pa0b1;
	s32 a1 = (s16)sprom->pa0b2;
	u32 pwr[128];
	u16 save;
	int tssi;

	for (tssi = 0; tssi < ARRAY_SIZE(pwr); tssi++)
		pwr[tssi] = b43_lcn_tssi2dbm(tssi, a1, b0, b1);

	save = b43_lcn40tab_txpwr_lock(dev);
	b43_lcntab_write_bulk(dev, B43_LCNTAB32(0x7, 0), ARRAY_SIZE(pwr), pwr);
	b43_lcn40tab_txpwr_unlock(dev, save);
}

/* As the LCN-PHY's, the TX power offsets cleared before the idle TSSI */
static void b43_phy_lcn40_tx_pwr_ctl_init(struct b43_wldev *dev)
{
	b43_phy_lcn40_clear_tx_power_offsets(dev);
	b43_phy_lcn40_idle_tssi_est(dev);
	b43_phy_lcn40_load_tssi_pwr(dev);
	b43_phy_mask(dev, 0x4d0, ~0x1);
	b43_phy_mask(dev, 0x4d3, ~0xff);
	b43_phy_mask(dev, 0x4d3, (u16)~0xff00);
	b43_phy_mask(dev, 0x4d0, ~0x10);
	b43_phy_mask(dev, 0x4d0, ~0x4);
	b43_phy_mask(dev, 0x410, ~0x80);
	b43_phy_write(dev, 0x4a8, 10);
	b43_phy_lcn40_rewrite(dev, 0x4d0);
	b43_phy_lcn40_rewrite(dev, 0x50c);
	b43_phy_mask(dev, 0x4a7, ~0xff);
	b43_phy_lcn40_set_tx_pwr_ctrl(dev, B43_LCN_TX_PWR_CTRL_HW);
}

/*
 * The RF overrides cleared, then the TX gains of index 40. What wl reads
 * 0x550, 0xa53 and 0xa52 for is not known.
 */
static void b43_phy_lcn40_baseband_init(struct b43_wldev *dev)
{
	static const u16 rf_overrides[] = {
		0x43b, 0x577, 0x44c, 0x4b0, 0x4f9, 0x938, 0x573, 0x575, 0x44e,
	};
	int i;

	b43_phy_write(dev, 0x44a, 0x47);
	b43_phy_mask(dev, 0x440, ~0x1);
	b43_phy_set(dev, 0x44b, 0x8);
	for (i = 0; i < ARRAY_SIZE(rf_overrides); i++)
		b43_phy_write(dev, rf_overrides[i], 0);
	b43_phy_maskset(dev, 0x534, ~0x1e, 0x12);
	b43_phy_set(dev, 0x4e4, 0x600);
	b43_radio_set(dev, 0x0ca, 0x8);
	b43_radio_write(dev, 0x083, 0x0750);
	b43_radio_write(dev, 0x084, 0x1b61);
	b43_radio_write(dev, 0x085, 0x0604);
	b43_phy_set(dev, 0x44d, 0x400);
	b43_phy_set(dev, 0x44c, 0x100);
	b43_phy_write(dev, 0x44a, 0);
	b43_phy_set(dev, 0x440, 0x1);
	b43_phy_mask(dev, 0x44b, ~0x8);

	b43_phy_set(dev, 0x6d1, 0x80);
	b43_phy_lcn40_rewrite(dev, 0x448);
	b43_phy_lcn40_rewrite(dev, 0x448);
	b43_phy_lcn40_set_tx_pwr_by_index(dev, 40);

	b43_phy_lcn40_rewrite(dev, 0x472);
	b43_phy_read(dev, 0x550);
	b43_phy_read(dev, 0xa53);
	b43_phy_read(dev, 0xa52);
	b43_phy_lcn40_rewrite(dev, 0x472);
	b43_phy_lcn40_rewrite(dev, 0x432);
	b43_phy_lcn40_rewrite(dev, 0xa57);
	b43_phy_set(dev, 0xa57, 0x200);
}

/* What the RC calibration reads at the end of its passes */
struct b43_radio_2065_rccal {
	u16 code[3];
	u16 stat[3];
};

/*
 * The RC calibration: three passes of the engine, as the 2057's and the
 * 2069's. After each, wl reads the status once more, then the code, the
 * status or both. What it reads 0x40 and the code for before the first pass
 * is not known, nor where its write of 0x40 after the first comes from (0xc
 * to 0x3 on the HP 2230): the write is left out, the read of the code that
 * follows it is not.
 */
static bool b43_radio_2065_rccal(struct b43_wldev *dev,
				 struct b43_radio_2065_rccal *res)
{
	static const struct {
		u8 mode, nloop;
		bool code, stat;
	} passes[] = {
		{ 0, 0x63, true, false },
		{ 1, 0x63, true, true },
		{ 2, 0x30, false, true },
	};
	bool ok = true;
	int i;

	memset(res, 0, sizeof(*res));

	b43_radio_read(dev, 0x040);
	b43_radio_set(dev, R2065_RCCAL_CFG, R2065_RCCAL_CFG_INIT);
	b43_radio_read(dev, R2065_RCCAL_CODE);
	b43_radio_mask(dev, R2065_RCCAL_KICK, ~R2065_RCCAL_KICK_GO);
	b43_radio_mask(dev, R2065_RCCAL_CFG, ~R2065_RCCAL_CFG_START);
	b43_radio_set(dev, R2065_RCCAL_CFG, R2065_RCCAL_CFG_START);
	b43_radio_2065_rewrite(dev, 0x00a);
	b43_radio_set(dev, 0x0c8, 0x1);
	b43_radio_set(dev, 0x07b, 0x4000);
	b43_radio_maskset(dev, R2065_RCCAL_SEED, 0, 0xc6);

	for (i = 0; i < ARRAY_SIZE(passes); i++) {
		b43_radio_2065_mod(dev, R2065_RCCAL_CFG,
				   R2065_RCCAL_CFG_MODE | R2065_RCCAL_CFG_START,
				   passes[i].mode << R2065_RCCAL_CFG_MODE_SHIFT |
				   R2065_RCCAL_CFG_START);
		/* The first pass's seed is the one written above */
		if (i)
			b43_radio_maskset(dev, R2065_RCCAL_SEED, 0, 0xc6);
		b43_radio_2065_mod(dev, R2065_RCCAL_KICK,
				   R2065_RCCAL_KICK_NLOOP | R2065_RCCAL_KICK_GO,
				   passes[i].nloop << R2065_RCCAL_KICK_NLOOP_SHIFT |
				   R2065_RCCAL_KICK_GO);

		if (!b43_radio_wait_value(dev, R2065_RCCAL_STAT,
					  R2065_RCCAL_STAT_DONE,
					  R2065_RCCAL_STAT_DONE, 10, 5000)) {
			b43err(dev->wl, "radio 2065: RC calibration pass %d timed out\n",
			       i);
			ok = false;
		}
		b43_radio_read(dev, R2065_RCCAL_STAT);
		if (passes[i].code)
			res->code[i] = b43_radio_read(dev, R2065_RCCAL_CODE);
		if (!i)
			b43_radio_read(dev, R2065_RCCAL_CODE);
		if (passes[i].stat)
			res->stat[i] = b43_radio_read(dev, R2065_RCCAL_STAT);

		b43_radio_mask(dev, R2065_RCCAL_KICK, ~R2065_RCCAL_KICK_GO);
		b43_radio_mask(dev, R2065_RCCAL_CFG, ~R2065_RCCAL_CFG_START);
	}

	b43_radio_mask(dev, 0x07b, ~0x4000);
	return ok;
}

/*
 * The filters' RC codes, three 5-bit fields in 0x933-0x936 and two in 0x937
 * as the LCN-PHY's default (brcmsmac's wlc_lcnphy_rc_cal()), but measured:
 * the first pass's code in bits 8-12 of the code register, the second's in
 * bits 0-4, unscaled as the N-PHY's from the 2057. Which field takes which
 * is fitted on the HP 2230's one calibration (7 and 8): a unit whose two
 * codes differ otherwise would confirm it.
 */
static void b43_phy_lcn40_set_rc_filters(struct b43_wldev *dev,
					 const struct b43_radio_2065_rccal *rccal)
{
	u16 c0 = (rccal->code[0] >> 8) & 0x1f;
	u16 c1 = rccal->code[1] & 0x1f;

	b43_phy_write(dev, 0x933, c0 << 10 | c0 << 5 | c0);
	b43_phy_write(dev, 0x934, c0 << 10 | c0 << 5 | c0);
	b43_phy_write(dev, 0x935, c1 << 10 | c0 << 5 | c0);
	b43_phy_write(dev, 0x936, c1 << 10 | c1 << 5 | c1);
	b43_phy_write(dev, 0x937, c0 << 5 | c0);
}

static void b43_radio_2065_init(struct b43_wldev *dev)
{
	static const struct { u16 reg; u16 val; } regs[] = {
		{ 0x007, 0x0310 }, { 0x026, 0x5000 }, { 0x028, 0x0f77 }, { 0x039, 0x000c },
		{ 0x04f, 0x3000 }, { 0x050, 0x0303 }, { 0x051, 0x36e2 }, { 0x053, 0x6000 },
		{ 0x054, 0x0003 }, { 0x05a, 0x03af }, { 0x060, 0x003c }, { 0x061, 0x0001 },
		{ 0x062, 0x1d1d }, { 0x063, 0x1c77 }, { 0x069, 0x0f1c }, { 0x06b, 0x0077 },
		{ 0x06c, 0x7474 }, { 0x072, 0xff27 }, { 0x073, 0x2e00 }, { 0x074, 0xf300 },
		{ 0x075, 0x1f17 }, { 0x076, 0x2020 }, { 0x077, 0x7474 }, { 0x078, 0x4900 },
		{ 0x079, 0x0010 }, { 0x084, 0x6666 }, { 0x085, 0x00b7 }, { 0x087, 0x3105 },
		{ 0x088, 0x002a }, { 0x089, 0x1515 }, { 0x08a, 0x1515 }, { 0x08b, 0x000e },
		{ 0x08c, 0x0e1f }, { 0x08d, 0x0580 }, { 0x093, 0x7271 }, { 0x096, 0x0709 },
		{ 0x099, 0x0000 }, { 0x09a, 0x016e }, { 0x09b, 0x4ccd }, { 0x09d, 0x00c0 },
		{ 0x09e, 0x5540 }, { 0x0c9, 0x8000 }, { 0x0d3, 0x00cc },
	};
	struct b43_radio_2065_rccal rccal;
	int i;

	for (i = 0; i < ARRAY_SIZE(regs); i++)
		b43_radio_write(dev, regs[i].reg, regs[i].val);

	b43_radio_maskset(dev, 0x03f, ~0x6, 0x4);
	b43_radio_set(dev, 0x00c, 0x1102);
	b43_lcntab_write(dev, B43_LCNTAB16(0x00, 0x55), 0);
	b43_radio_2065_rewrite(dev, 0x00a);
	b43_radio_mask(dev, 0x0c9, (u16)~0x8000);
	b43_radio_set(dev, 0x0c3, 0x40);
	b43_radio_set(dev, 0x002, 0x10);

	b43_radio_2065_rccal(dev, &rccal);
	b43_phy_lcn40_set_rc_filters(dev, &rccal);
}

static int b43_phy_lcn40_op_init(struct b43_wldev *dev)
{
	b43_phy_set(dev, 0x44a, 0x100);
	b43_phy_mask(dev, 0x44a, ~0x100);

	b43_phy_lcn40_tables_init(dev);
	b43_phy_lcn40_baseband_init(dev);
	b43_radio_2065_init(dev);
	b43_phy_lcn40_tx_pwr_ctl_init(dev);

	return 0;
}

static u16 b43_phy_lcn40_op_read(struct b43_wldev *dev, u16 reg)
{
	b43_write16f(dev, B43_MMIO_PHY_CONTROL, reg);
	return b43_read16(dev, B43_MMIO_PHY_DATA);
}

/* Address and data in one access, as the stock driver writes them */
static void b43_phy_lcn40_op_write(struct b43_wldev *dev, u16 reg, u16 value)
{
	b43_write32(dev, B43_MMIO_PHY_CONTROL, (u32)value << 16 | reg);
}

static void b43_phy_lcn40_op_maskset(struct b43_wldev *dev, u16 reg, u16 mask,
				     u16 set)
{
	b43_write16f(dev, B43_MMIO_PHY_CONTROL, reg);
	b43_write16(dev, B43_MMIO_PHY_DATA,
		    (b43_read16(dev, B43_MMIO_PHY_DATA) & mask) | set);
}

static u16 b43_phy_lcn40_op_radio_read(struct b43_wldev *dev, u16 reg)
{
	b43_write16f(dev, B43_MMIO_RADIO24_CONTROL, reg | 0x200);
	return b43_read16(dev, B43_MMIO_RADIO24_DATA);
}

static void b43_phy_lcn40_op_radio_write(struct b43_wldev *dev, u16 reg,
					 u16 value)
{
	b43_write16f(dev, B43_MMIO_RADIO24_CONTROL, reg);
	b43_write16(dev, B43_MMIO_RADIO24_DATA, value);
}

/*
 * ChipCommon 0x144 of the BCM43142, as the stock driver changes it with the
 * radio: with bit 30 of 0x140 clear, each register read back
 */
static void b43_phy_lcn40_cc_0x144_set(struct b43_wldev *dev, u32 set)
{
	struct bcmn_drv_cc *cc = &dev->dev->bdev->bus->drv_cc;

	bcmn_cc_mask32(cc, 0x140, ~0x40000000);
	bcmn_cc_read32(cc, 0x140);
	bcmn_cc_set32(cc, 0x144, set);
	bcmn_cc_read32(cc, 0x144);
	bcmn_cc_set32(cc, 0x140, 0x40000000);
	bcmn_cc_read32(cc, 0x140);
}

/* Only the radio's switch on: in the capture the switch off changes no bit */
static void b43_phy_lcn40_op_software_rfkill(struct b43_wldev *dev,
					     bool blocked)
{
	if (blocked)
		return;

	b43_phy_set(dev, 0x44a, 0x47);
	b43_phy_mask(dev, 0x577, ~0x401);

	if (b43_read32(dev, B43_MMIO_MACCTL) & B43_MACCTL_ENABLED)
		b43err(dev->wl, "MAC not suspended\n");

	b43_phy_lcn40_cc_0x144_set(dev, 0x1000);
	b43_phy_lcn40_cc_0x144_set(dev, 0x200);

	b43_phy_set(dev, 0x44a, 0x47);
	b43_phy_mask(dev, 0x44c, ~0x1978);
	b43_phy_mask(dev, 0x575, ~0x38);
	b43_phy_mask(dev, 0x4b0, ~0x800);
	b43_phy_mask(dev, 0x4f9, ~0x8);
}

/* The stock driver touches no PHY register around its core resets */
static void b43_phy_lcn40_op_switch_analog(struct b43_wldev *dev, bool on)
{
}

static int b43_phy_lcn40_op_switch_channel(struct b43_wldev *dev,
					   unsigned int new_channel)
{
	return -EOPNOTSUPP;
}

static enum b43_txpwr_result
b43_phy_lcn40_op_recalc_txpower(struct b43_wldev *dev, bool ignore_tssi)
{
	return B43_TXPWR_RES_DONE;
}

const struct b43_phy_operations b43_phyops_lcn40 = {
	.allocate		= b43_phy_lcn40_op_allocate,
	.free			= b43_phy_lcn40_op_free,
	.prepare_structs	= b43_phy_lcn40_op_prepare_structs,
	.init			= b43_phy_lcn40_op_init,
	.phy_read		= b43_phy_lcn40_op_read,
	.phy_write		= b43_phy_lcn40_op_write,
	.phy_maskset		= b43_phy_lcn40_op_maskset,
	.radio_read		= b43_phy_lcn40_op_radio_read,
	.radio_write		= b43_phy_lcn40_op_radio_write,
	.software_rfkill	= b43_phy_lcn40_op_software_rfkill,
	.switch_analog		= b43_phy_lcn40_op_switch_analog,
	.switch_channel		= b43_phy_lcn40_op_switch_channel,
	.recalc_txpower		= b43_phy_lcn40_op_recalc_txpower,
};
