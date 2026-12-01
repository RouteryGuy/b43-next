// SPDX-License-Identifier: GPL-2.0
/*
 * Driver side of the LCN40-PHY harness, ../phy_lcn/flows.c for the HP
 * 2230's BCM43142 (chip rev 1, core rev 33, LCN40-PHY rev 3, radio 2065
 * rev 0). It compiles phy_lcn40.c into this file and runs one flow on the
 * bus of ../phy_lcn/trace.cpp. Nothing of b43 is modified.
 */
#include "lcn_trace.h"
#include "phy_lcn40.c"

static struct ieee80211_channel chan = {
	.band = NL80211_BAND_2GHZ,
};
static struct ieee80211_hw hw;
static struct b43_phy_lcn40 phy_lcn40;
static struct b43_wl wl;
static struct bcmn_host_ops agent_ops;
static struct bcmn_bus agent_bus;
static struct bcmn_device core, cc_core;
static struct b43_bus_dev busdev;
static struct ssbn_sprom sprom;
static struct b43_wldev wldev;

static u16 bus_read16(struct b43_bus_dev *d, u16 offset)
{
	return lcn_mmio_read16(offset);
}

static void bus_write16(struct b43_bus_dev *d, u16 offset, u16 value)
{
	lcn_mmio_write16(offset, value);
}

static u32 bus_read32(struct b43_bus_dev *d, u16 offset)
{
	return lcn_mmio_read32(offset);
}

static void bus_write32(struct b43_bus_dev *d, u16 offset, u32 value)
{
	lcn_mmio_write32(offset, value);
}

static u32 agent_read32(struct bcmn_device *c, u16 offset)
{
	return lcn_wrap_read32(offset);
}

static void agent_write32(struct bcmn_device *c, u16 offset, u32 value)
{
	lcn_wrap_write32(offset, value);
}

static u32 core_read32(struct bcmn_device *c, u16 offset)
{
	if (c == &cc_core)
		return lcn_cc_read32(offset);
	lcn_log("unreached: bcma read32 of the 802.11 core");
	return 0;
}

static void core_write32(struct bcmn_device *c, u16 offset, u32 value)
{
	if (c == &cc_core)
		lcn_cc_write32(offset, value);
	else
		lcn_log("unreached: bcma write32 of the 802.11 core");
}

/* The SROM rev 10 values phy_lcn40.c reads, from ../sprom/decode_r8 */
static void fill_sprom(void)
{
	long bf = lcn_nvram("boardflags", 0), bf2 = lcn_nvram("boardflags2", 0);
	int i;

	sprom.revision = lcn_nvram("sromrev", 0);
	sprom.board_rev = lcn_nvram("boardrev", 0);
	sprom.boardflags_lo = bf & 0xffff;
	sprom.boardflags_hi = bf >> 16;
	sprom.boardflags2_lo = bf2 & 0xffff;
	sprom.boardflags2_hi = bf2 >> 16;
	sprom.rssismf2g = lcn_nvram("rssismf2g", 0);
	sprom.rssismc2g = lcn_nvram("rssismc2g", 0);
	sprom.rssisav2g = lcn_nvram("rssisav2g", 0);
	sprom.pa0b0 = lcn_nvram("pa0b0", 0);
	sprom.pa0b1 = lcn_nvram("pa0b1", 0);
	sprom.pa0b2 = lcn_nvram("pa0b2", 0);
	sprom.core_pwr_info[0].maxpwr_2g = lcn_nvram("maxp2ga0", 0);
	sprom.cckbw202gpo = lcn_nvram("cckbw202gpo", 0);
	sprom.legofdmbw202gpo = lcn_nvram("legofdmbw202gpo", 0);
	sprom.mcsbw202gpo = lcn_nvram("mcsbw202gpo", 0);
	sprom.mcsbw402gpo = lcn_nvram("mcsbw402gpo", 0);
	sprom.cckpwroffset = lcn_nvram("cckPwrOffset", 0);
	for (i = 0; i < ARRAY_SIZE(sprom.swctrlmap_2g); i++)
		sprom.swctrlmap_2g[i] = lcn_nvram_at("swctrlmap_2g", i, 0);
}

/* LCN_BW=40 puts the secondary channel above, or below with LCN_SEC=-1 */
static void set_channel(int ch)
{
	bool bw40 = lcn_env("LCN_BW", 20) == 40;

	chan.hw_value = ch;
	chan.center_freq = ch == 14 ? 2484 : 2407 + 5 * ch;
	hw.conf.chandef.width = bw40 ? NL80211_CHAN_WIDTH_40 :
				       NL80211_CHAN_WIDTH_20;
	hw.conf.chandef.center_freq1 = chan.center_freq +
				       (bw40 ? 10 * lcn_env("LCN_SEC", 1) : 0);
	wldev.phy.channel = ch;
	wldev.phy.chandef = &hw.conf.chandef;
}

/* Once: a flow after LCN_PRIME's starts from the state the first one left */
static struct b43_wldev *setup(void)
{
	if (lcn_dev)
		return lcn_dev;

	hw.conf.chandef.chan = &chan;
	wl.hw = &hw;

	agent_ops.aread32 = agent_read32;
	agent_ops.awrite32 = agent_write32;
	agent_ops.read32 = core_read32;
	agent_ops.write32 = core_write32;
	agent_bus.ops = &agent_ops;
	agent_bus.drv_cc.core = &cc_core;
	core.bus = &agent_bus;
	cc_core.bus = &agent_bus;

	busdev.bus_type = B43_BUS_BCMA;
	busdev.bdev = &core;
	busdev.read16 = bus_read16;
	busdev.write16 = bus_write16;
	busdev.read32 = bus_read32;
	busdev.write32 = bus_write32;
	busdev.flush_writes = false;
	busdev.chip_id = 43142;
	busdev.chip_rev = 1;
	busdev.core_rev = 33;
	busdev.bus_sprom = &sprom;
	fill_sprom();

	wldev.dev = &busdev;
	wldev.wl = &wl;
	wldev.phy.ops = &b43_phyops_lcn40;
	wldev.phy.lcn40 = &phy_lcn40;
	wldev.phy.type = B43_PHYTYPE_LCN40;
	wldev.phy.rev = 3;
	wldev.phy.radio_ver = 0x2065;
	wldev.phy.radio_rev = 0;
	lcn_dev = &wldev;

	b43_phy_lcn40_op_prepare_structs(&wldev);
	return &wldev;
}

int lcn_run_flow(const char *name)
{
	struct b43_wldev *dev = setup();

	if (!strcmp(name, "full")) {
		/*
		 * What b43 runs of the PHY from its init to the BSS up: the
		 * analog switch of b43_wireless_core_reset() and of
		 * b43_phy_bringup(), then b43_phy_init(), and the TX power
		 * check of mac80211's first config, on LCN_CHANNEL: wl's init
		 * tunes channel 1 at the attach, the AP's at its up.
		 */
		set_channel(lcn_env("LCN_CHANNEL", 1));
		dev->phy.chandef = NULL;
		dev->phy.do_full_init = true;
		dev->phy.ops->switch_analog(dev, true);
		dev->phy.ops->switch_analog(dev, true);
		b43_phy_init(dev);
		b43_phy_txpower_check(dev, B43_TXPWR_IGNORE_TIME |
				      B43_TXPWR_IGNORE_TSSI);
	} else if (!strcmp(name, "switch")) {
		/*
		 * b43_op_config()'s switch to LCN_CHANNEL, the MAC suspended,
		 * from what the watchdog left: the control's start index and
		 * the RX gain's step
		 */
		struct b43_phy_lcn40 *lcn40 = dev->phy.lcn40;

		lcn40->tssi_idx = lcn_env("LCN_TSSI_IDX", lcn40->tssi_idx);
		lcn40->rxgain_adj = lcn_env("LCN_RXGAIN_ADJ", lcn40->rxgain_adj);
		set_channel(lcn_env("LCN_CHANNEL", 1));
		b43_switch_channel(dev, chan.hw_value);
		if (dev->phy.ops->channel_calibrate)
			dev->phy.ops->channel_calibrate(dev, false);
	} else if (!strcmp(name, "watchdog")) {
		/* A turn of the periodic work, with the state wl holds before it */
		struct b43_phy_lcn40 *lcn40 = dev->phy.lcn40;
		long cnt = lcn_env("LCN_RXGAIN_CNT", -1);

		lcn40->tssi_tx_cnt = lcn_env("LCN_TSSI_TX_CNT", 0);
		lcn40->rxgain_adj = lcn_env("LCN_RXGAIN_ADJ", 0);
		lcn40->rxgain_quiet = lcn_env("LCN_RXGAIN_QUIET", 0);
		lcn40->rxgain_cnt_valid = cnt >= 0;
		lcn40->rxgain_cnt = cnt;
		dev->phy.ops->pwork_1sec(dev);
	} else if (!strcmp(name, "down")) {
		/* The PHY's part of b43_wireless_core_exit() */
		b43_phy_exit(dev);
		dev->phy.ops->switch_analog(dev, false);
	} else
		return -1;
	return 0;
}
