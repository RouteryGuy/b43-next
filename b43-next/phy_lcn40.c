// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Broadcom B43 wireless driver
 *
 * The LCN40-PHY (BCM43142, radio 2065), from the stock driver's bus
 * traffic.
 */

#include "b43.h"
#include "phy_lcn_common.h"
#include "phy_lcn40.h"
#include "radio_2065.h"
#include "tables_phy_lcn_common.h"
#include "tables_phy_lcn40.h"

static int b43_phy_lcn40_op_allocate(struct b43_wldev *dev)
{
	return 0;
}

static void b43_phy_lcn40_op_free(struct b43_wldev *dev)
{
}

static void b43_phy_lcn40_op_prepare_structs(struct b43_wldev *dev)
{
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

/* The TX power control off, from off: the capture has no other case */
static void b43_phy_lcn40_tx_pwr_ctrl_off(struct b43_wldev *dev)
{
	B43_WARN_ON(b43_phy_read(dev, 0x4a4) & B43_LCN_TX_PWR_CTRL_MASK);
	b43_phy_mask(dev, 0x6da, ~0x40);
	b43_phy_set(dev, 0x6a3, 0x10);
	b43_phy_lcn40_rewrite(dev, 0x4d0);
	b43_phy_lcn40_rewrite(dev, 0x478);
}

/* The gains of an index of the TX power table, as the LCN-PHY's less 0x4fc */
static void b43_phy_lcn40_load_tx_pwr_index(struct b43_wldev *dev, u8 index)
{
	u32 iq = b43_lcntab_read(dev, B43_LCNTAB32(0x7, 0x140 + index));
	u32 gain = b43_lcntab_read(dev, B43_LCNTAB32(0x7, 0xc0 + index));
	u16 pa_gain = (b43_phy_read(dev, 0x4fb) & 0x7f00) >> 8;
	u16 dac_ctrl;

	b43_phy_maskset(dev, 0x4b5, 0, gain & 0xffff);
	b43_phy_maskset(dev, 0x4fb, ~0x7fff,
			((gain >> 16) & 0xff) | pa_gain << 8);
	dac_ctrl = (b43_phy_read(dev, 0x439) & 0xc7f) | ((iq >> 28) & 0x7) << 7;
	b43_phy_maskset(dev, 0x439, ~0xfff, dac_ctrl);
	b43_phy_lcn40_set_tx_gain_override(dev, true);

	b43_phy_maskset(dev, 0x4fb, ~0x7f00, ((gain >> 24) & 0x7f) << 8);
	b43_lcntab_write(dev, B43_LCNTAB16(0x0, 0x57), ((iq >> 20) & 0xff) << 8);
	b43_phy_lcn40_set_tx_gain_override(dev, true);

	b43_phy_maskset(dev, 0x6a6, ~0x1fff,
		8 * b43_lcntab_read(dev, B43_LCNTAB32(0x7, 0x240 + index)));
}

static void b43_phy_lcn40_set_tx_pwr_by_index(struct b43_wldev *dev, u8 index)
{
	b43_phy_lcn40_tx_pwr_ctrl_off(dev);
	b43_phy_lcn40_load_tx_pwr_index(dev, index);
	b43_phy_lcn40_rewrite(dev, 0x574);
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
	b43_phy_lcn40_clear_tx_power_offsets(dev);

	b43err(dev->wl, "LCN40-PHY: init incomplete\n");
	return -EOPNOTSUPP;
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
