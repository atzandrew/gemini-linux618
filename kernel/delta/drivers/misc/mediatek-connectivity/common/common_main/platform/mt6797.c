/*
 * Copyright (C) 2016 MediaTek Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See http://www.gnu.org/licenses/gpl-2.0.html for more details.
 */
/*! \file
*    \brief  MT6797 (Helio X20/X25/X27) CONSYS platform ops
*
*    [port 6.18] Written for the cosmo-linux618 WMT core from the stock 3.18
*    BSP platform file. Receipts (paths in the stock 3.18 tree):
*      S1 common_main/mt6797/include/mtk_wcn_consys_hw.h
*      S2 common_main/mt6797/mtk_wcn_consys_hw.c
*      S3 drivers/clk/mediatek/clk-mt6797-pg.c (SCP_SYS_CONN)
*      S4 drivers/watchdog/mediatek/wdt/mt6797/mtk_wdt.c
*      S5 drivers/misc/mediatek/include/mt-plat/mt6797/include/mach/upmu_hw.h
*      S6 drivers/misc/mediatek/power/mt6797/pmic.c
*      S7 common_main/mt6797/wmt_plat_alps.c
*    (common_main = drivers/misc/mediatek/connectivity/common/common_main)
*
*    Single-die CONSYS (MT6631 RF inside the SoC): no A-die pinmux, no clock
*    buffer (co_clock_type 0), no AHB clock. Mainline has no CONN power domain
*    and no TOPRGU reset controller for mt6797, so the MTCMOS sequence (S3) and
*    the CONN MCU reset (S4) are done here, with bounded polls.
*/
/*******************************************************************************
*                         C O M P I L E R   F L A G S
********************************************************************************
*/

/*******************************************************************************
*                                 M A C R O S
********************************************************************************
*/

#ifdef DFT_TAG
#undef DFT_TAG
#endif
#define DFT_TAG "[WMT-CONSYS-HW]"

/*******************************************************************************
*                    E X T E R N A L   R E F E R E N C E S
********************************************************************************
*/
#include <connectivity_build_in_adapter.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/memblock.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include "osal_typedef.h"
#include "mt6797.h"
#include "mtk_wcn_consys_hw.h"

#ifdef CONFIG_MTK_EMI
#include <mt_emi_api.h>
#endif

#if CONSYS_PMIC_CTRL_ENABLE
#include <linux/regulator/consumer.h>
#endif

#include <linux/of_reserved_mem.h>
#include <linux/io.h>
#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/of_platform.h>
#include <linux/mfd/syscon.h>
#include <linux/regmap.h>
#include <linux/sizes.h>
#include <linux/spinlock.h>

/*******************************************************************************
*                  F U N C T I O N   D E C L A R A T I O N S
********************************************************************************
*/
static INT32 consys_clock_buffer_ctrl(MTK_WCN_BOOL enable);
static VOID consys_hw_reset_bit_set(MTK_WCN_BOOL enable);
static VOID consys_hw_spm_clk_gating_enable(VOID);
static INT32 consys_hw_power_ctrl(MTK_WCN_BOOL enable);
static INT32 consys_ahb_clock_ctrl(MTK_WCN_BOOL enable);
static INT32 polling_consys_chipid(VOID);
static VOID update_consys_rom_desel(VOID);
static VOID consys_acr_reg_setting(VOID);
static VOID consys_afe_reg_setting(VOID);
static INT32 consys_hw_vcn18_ctrl(MTK_WCN_BOOL enable);
static VOID consys_vcn28_hw_mode_ctrl(UINT32 enable);
static INT32 consys_hw_vcn28_ctrl(UINT32 enable);
static INT32 consys_hw_wifi_vcn33_ctrl(UINT32 enable);
static INT32 consys_hw_bt_vcn33_ctrl(UINT32 enable);
static UINT32 consys_soc_chipid_get(VOID);
static INT32 consys_emi_mpu_set_region_protection(VOID);
static UINT32 consys_emi_set_remapping_reg(VOID);
static INT32 bt_wifi_share_v33_spin_lock_init(VOID);
static INT32 consys_clk_get_from_dts(struct platform_device *pdev);
static INT32 consys_pmic_get_from_dts(struct platform_device *pdev);
static INT32 consys_read_irq_info_from_dts(struct platform_device *pdev, PINT32 irq_num, PUINT32 irq_flag);
static INT32 consys_read_reg_from_dts(struct platform_device *pdev);
static UINT32 consys_read_cpupcr(VOID);
static VOID force_trigger_assert_debug_pin(VOID);
static INT32 consys_co_clock_type(VOID);
static P_CONSYS_EMI_ADDR_INFO consys_soc_get_emi_phy_add(VOID);
static INT32 consys_emi_coredump_remapping(UINT8 __iomem **addr, UINT32 enable);
static INT32 consys_reset_emi_coredump(UINT8 __iomem *addr);

/*******************************************************************************
*                            P U B L I C   D A T A
********************************************************************************
*/
#if CONSYS_BT_WIFI_SHARE_V33
struct bt_wifi_v33_status gBtWifiV33;
#endif

/* CCF part: kept for symbol compatibility; no CONN clock on mainline mt6797 */
struct clk *clk_scp_conn_main;

/* [port 6.18] mainline access paths (see consys_read_reg_from_dts) */
static struct regmap *consys_infracfg;	/* INFRACFG_AO syscon, bus protect */
static struct regmap *consys_pmic;	/* MT6351 via pwrap, ON_CTRL + VOSEL */
static DEFINE_SPINLOCK(consys_rgu_lock);	/* S4: rgu_reg_operation_spinlock */
static bool consys_conn_powered;	/* CONN MTCMOS on and bus protect released */
static bool consys_vcn33_bt_on, consys_vcn33_wifi_on;
#define CONSYS_MTCMOS_POLL		1000	/* x 10 us; stock S3 polls forever */

/*
 * [port 6.18] Stock sets VOSEL on every power-on through
 * regulator_set_voltage() (S2:301, 318, 909, 948). The mainline MT6351 LDOs
 * are fixed-voltage (enable/disable/is_enabled only), so the selector is
 * checked here through the pwrap regmap. Default: report a mismatch, do not
 * write. consys_vosel_fix=1 writes the stock selector before enabling.
 */
static bool consys_vosel_fix;
module_param(consys_vosel_fix, bool, 0444);
MODULE_PARM_DESC(consys_vosel_fix, "write stock VCN18/VCN28/VCN33 VOSEL if different");

/* PMIC part */
#if CONSYS_PMIC_CTRL_ENABLE
struct regulator *reg_VCN18;
struct regulator *reg_VCN28;
struct regulator *reg_VCN33_BT;
struct regulator *reg_VCN33_WIFI;
#endif

EMI_CTRL_STATE_OFFSET mtk_wcn_emi_state_off = {
	.emi_apmem_ctrl_state = EXP_APMEM_CTRL_STATE,
	.emi_apmem_ctrl_host_sync_state = EXP_APMEM_CTRL_HOST_SYNC_STATE,
	.emi_apmem_ctrl_host_sync_num = EXP_APMEM_CTRL_HOST_SYNC_NUM,
	.emi_apmem_ctrl_chip_sync_state = EXP_APMEM_CTRL_CHIP_SYNC_STATE,
	.emi_apmem_ctrl_chip_sync_num = EXP_APMEM_CTRL_CHIP_SYNC_NUM,
	.emi_apmem_ctrl_chip_sync_addr = EXP_APMEM_CTRL_CHIP_SYNC_ADDR,
	.emi_apmem_ctrl_chip_sync_len = EXP_APMEM_CTRL_CHIP_SYNC_LEN,
	.emi_apmem_ctrl_chip_print_buff_start = EXP_APMEM_CTRL_CHIP_PRINT_BUFF_START,
	.emi_apmem_ctrl_chip_print_buff_len = EXP_APMEM_CTRL_CHIP_PRINT_BUFF_LEN,
	.emi_apmem_ctrl_chip_print_buff_idx = EXP_APMEM_CTRL_CHIP_PRINT_BUFF_IDX,
	.emi_apmem_ctrl_chip_int_status = EXP_APMEM_CTRL_CHIP_INT_STATUS,
	.emi_apmem_ctrl_chip_paded_dump_end = EXP_APMEM_CTRL_CHIP_PAGED_DUMP_END,
	.emi_apmem_ctrl_host_outband_assert_w1 = EXP_APMEM_CTRL_HOST_OUTBAND_ASSERT_W1,
	.emi_apmem_ctrl_chip_page_dump_num = EXP_APMEM_CTRL_CHIP_PAGE_DUMP_NUM,
	.emi_apmem_ctrl_assert_flag = EXP_APMEM_CTRL_ASSERT_FLAG,
};

CONSYS_EMI_ADDR_INFO mtk_wcn_emi_addr_info = {
	.emi_phy_addr = CONSYS_EMI_FW_PHY_BASE,
	.paged_trace_off = CONSYS_EMI_PAGED_TRACE_OFFSET,
	.paged_dump_off = CONSYS_EMI_PAGED_DUMP_OFFSET,
	.full_dump_off = CONSYS_EMI_FULL_DUMP_OFFSET,
	/* read by stp_dbg_soc against topckgen_base: reg[2] must be 0x10000000 */
	.emi_remap_offset = CONSYS_EMI_MAPPING_OFFSET,
	.p_ecso = &mtk_wcn_emi_state_off,
	.emi_core_dump_offset = CONSYS_EMI_COREDUMP_OFFSET,
};

WMT_CONSYS_IC_OPS consys_ic_ops = {
	.consys_ic_clock_buffer_ctrl = consys_clock_buffer_ctrl,
	.consys_ic_hw_reset_bit_set = consys_hw_reset_bit_set,
	.consys_ic_hw_spm_clk_gating_enable = consys_hw_spm_clk_gating_enable,
	.consys_ic_hw_power_ctrl = consys_hw_power_ctrl,
	.consys_ic_ahb_clock_ctrl = consys_ahb_clock_ctrl,
	.polling_consys_ic_chipid = polling_consys_chipid,
	.update_consys_rom_desel_value = update_consys_rom_desel,
	/* .consys_hang_debug: none in stock MT6797 (S2 has no hang debug) */
	.consys_ic_acr_reg_setting = consys_acr_reg_setting,
	.consys_ic_afe_reg_setting = consys_afe_reg_setting,
	.consys_ic_hw_vcn18_ctrl = consys_hw_vcn18_ctrl,
	.consys_ic_vcn28_hw_mode_ctrl = consys_vcn28_hw_mode_ctrl,
	.consys_ic_hw_vcn28_ctrl = consys_hw_vcn28_ctrl,
	.consys_ic_hw_wifi_vcn33_ctrl = consys_hw_wifi_vcn33_ctrl,
	.consys_ic_hw_bt_vcn33_ctrl = consys_hw_bt_vcn33_ctrl,
	.consys_ic_soc_chipid_get = consys_soc_chipid_get,
	.consys_ic_emi_mpu_set_region_protection = consys_emi_mpu_set_region_protection,
	.consys_ic_emi_set_remapping_reg = consys_emi_set_remapping_reg,
	.ic_bt_wifi_share_v33_spin_lock_init = bt_wifi_share_v33_spin_lock_init,
	.consys_ic_clk_get_from_dts = consys_clk_get_from_dts,
	.consys_ic_pmic_get_from_dts = consys_pmic_get_from_dts,
	.consys_ic_read_irq_info_from_dts = consys_read_irq_info_from_dts,
	.consys_ic_read_reg_from_dts = consys_read_reg_from_dts,
	.consys_ic_read_cpupcr = consys_read_cpupcr,
	.ic_force_trigger_assert_debug_pin = force_trigger_assert_debug_pin,
	.consys_ic_co_clock_type = consys_co_clock_type,
	.consys_ic_soc_get_emi_phy_add = consys_soc_get_emi_phy_add,
	/* .consys_ic_set_if_pinmux: none, MT6797 has no A-die interface pins */
	.consys_ic_emi_coredump_remapping = consys_emi_coredump_remapping,
	.consys_ic_reset_emi_coredump = consys_reset_emi_coredump,
};

/*******************************************************************************
*                              F U N C T I O N S
********************************************************************************
*/
UINT32 gJtagCtrl;

INT32 mtk_wcn_consys_jtag_set_for_mcu(VOID)
{
	/* [port 6.18] JTAG pinmux (CONSYS_ENALBE_SET_JTAG) not ported for MT6797 */
	if (gJtagCtrl)
		WMT_PLAT_PR_WARN("CONSYS JTAG not supported on MT6797 port\n");
	return 0;
}

UINT32 mtk_wcn_consys_jtag_flag_ctrl(UINT32 en)
{
	WMT_PLAT_PR_INFO("%s jtag set for MCU\n", en ? "enable" : "disable");
	gJtagCtrl = en;
	return 0;
}

/* ---- PMIC (pwrap regmap) helpers ---------------------------------------- */

static INT32 consys_pmic_update(UINT32 reg, UINT32 mask, UINT32 val, const char *what)
{
	UINT32 rb = 0;
	INT32 ret;

	if (!consys_pmic) {
		WMT_PLAT_PR_ERR("no pwrap regmap, %s not written\n", what);
		return -1;
	}
	ret = regmap_update_bits(consys_pmic, reg, mask, val);
	regmap_read(consys_pmic, reg, &rb);
	WMT_PLAT_PR_INFO("PMIC %s: 0x%04x = 0x%04x (ret %d)\n", what, reg, rb, ret);
	return ret;
}

/*
 * Compare one VOSEL field with the stock selector; write it only when
 * consys_vosel_fix is set. Called before the matching regulator_enable(),
 * where stock calls regulator_set_voltage().
 */
static VOID consys_vosel_check(UINT32 reg, UINT32 mask, UINT32 want, const char *name)
{
	UINT32 v = 0;

	if (!consys_pmic || regmap_read(consys_pmic, reg, &v)) {
		WMT_PLAT_PR_ERR("%s VOSEL unreadable\n", name);
		return;
	}
	if ((v & mask) == want)
		return;
	WMT_PLAT_PR_WARN("%s VOSEL 0x%04x[0x%04x] = 0x%x, stock 0x%x%s\n", name, reg, mask,
			 v & mask, want, consys_vosel_fix ? ", writing stock value" : "");
	if (consys_vosel_fix)
		consys_pmic_update(reg, mask, want, name);
}

/* ---- INFRACFG_AO bus protect helpers ------------------------------------ */

/*
 * [port 6.18] S3:405-437 spm_topaxi_protect(): read-modify-write of
 * INFRA_TOPAXI_PROTECTEN under the SPM non-CPU lock. Here through the
 * infracfg syscon regmap (its lock serialises against other users of 0x220);
 * fallback: the TOPCKGEN window (stock S1:86-87 offsets).
 */
static VOID consys_infra_prot_rmw(UINT32 clr, UINT32 set)
{
	if (consys_infracfg) {
		regmap_update_bits(consys_infracfg, CONSYS_INFRA_TOPAXI_PROTECTEN, clr | set, set);
	} else {
		SIZE_T a = conn_reg.topckgen_base + CONSYS_TOPAXI_PROT_EN_OFFSET;

		CONSYS_REG_WRITE(a, (CONSYS_REG_READ(a) & ~clr) | set);
	}
}

static UINT32 consys_infra_prot_sta(VOID)
{
	UINT32 v = 0;

	if (consys_infracfg)
		regmap_read(consys_infracfg, CONSYS_INFRA_TOPAXI_PROTECTSTA1, &v);
	else
		v = CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_TOPAXI_PROT_STA1_OFFSET);
	return v;
}

/* ---- ops ------------------------------------------------------------------ */

static INT32 consys_clk_get_from_dts(struct platform_device *pdev)
{
	/*
	 * [port 6.18] Stock: devm_clk_get("conn") = SCP_SYS_CONN, whose
	 * enable/disable is S3:574-662 spm_mtcmos_ctrl_conn(). Mainline mt6797
	 * scpsys has no CONN domain (and CONFIG_MTK_SCPSYS=n on this board), so
	 * consys_hw_power_ctrl() runs that sequence itself. No clock to get.
	 */
	return 0;
}

static INT32 consys_pmic_get_from_dts(struct platform_device *pdev)
{
#if CONSYS_PMIC_CTRL_ENABLE
	struct device_node *pmic_np, *pwrap_np;
	struct platform_device *pwrap_pdev;

	/* stock names S2:248-259; MT6351 keeps BT and WIFI VCN33 enables separate */
	reg_VCN18 = devm_regulator_get(&pdev->dev, "vcn18");
	if (IS_ERR(reg_VCN18)) {
		WMT_PLAT_PR_ERR("Regulator_get VCN_1V8 fail\n");
		reg_VCN18 = NULL;
	}
	reg_VCN28 = devm_regulator_get(&pdev->dev, "vcn28");
	if (IS_ERR(reg_VCN28)) {
		WMT_PLAT_PR_ERR("Regulator_get VCN_2V8 fail\n");
		reg_VCN28 = NULL;
	}
	reg_VCN33_BT = devm_regulator_get(&pdev->dev, "vcn33_bt");
	if (IS_ERR(reg_VCN33_BT)) {
		WMT_PLAT_PR_ERR("Regulator_get VCN33_BT fail\n");
		reg_VCN33_BT = NULL;
	}
	reg_VCN33_WIFI = devm_regulator_get(&pdev->dev, "vcn33_wifi");
	if (IS_ERR(reg_VCN33_WIFI)) {
		WMT_PLAT_PR_ERR("Regulator_get VCN33_WIFI fail\n");
		reg_VCN33_WIFI = NULL;
	}

	/*
	 * [port 6.18] pwrap regmap for the two non-regulator PMIC fields stock
	 * writes (VCN28 ON_CTRL, VOSEL). The MT6351 node is a child of the pwrap
	 * node; the pwrap driver registers the regmap on its own device (the
	 * same one mt6351-regulator uses via dev_get_regmap(parent)).
	 */
	pmic_np = of_find_compatible_node(NULL, NULL, "mediatek,mt6351");
	pwrap_np = pmic_np ? of_get_parent(pmic_np) : NULL;
	of_node_put(pmic_np);
	pwrap_pdev = pwrap_np ? of_find_device_by_node(pwrap_np) : NULL;
	of_node_put(pwrap_np);
	if (pwrap_pdev) {
		consys_pmic = dev_get_regmap(&pwrap_pdev->dev, NULL);
		put_device(&pwrap_pdev->dev);
	}
	if (!consys_pmic)
		WMT_PLAT_PR_ERR("MT6351 pwrap regmap not found: VCN28 ON_CTRL/VOSEL not handled\n");
#endif
	return 0;
}

static INT32 consys_co_clock_type(VOID)
{
	/*
	 * [port 6.18] Stock 4.4 platform files read the PMIC DCXO here. Stock
	 * 3.18 MT6797 takes it from WMT_SOC.cfg (co_clock_flag=0 on the Gemini)
	 * via wmt_plat_soc_co_clock_flag_get() (S7:311-328). Not co-clock.
	 */
	return 0;
}

static INT32 consys_clock_buffer_ctrl(MTK_WCN_BOOL enable)
{
	/* [port 6.18] only called in co-clock mode; no clock buffer API on mainline */
	WMT_PLAT_PR_WARN("clock buffer ctrl(%d) not supported\n", enable);
	return 0;
}

static VOID consys_toprgu_conn_mcu_rst(MTK_WCN_BOOL assert)
{
	/*
	 * [port 6.18] S4:396-454 mtk_wdt_swsysret_config(MTK_WDT_SWSYS_RST_CONMCU_RST, en):
	 * under rgu_reg_operation_spinlock: val = readl(SWSYSRST 0x10007018);
	 * val |= 0x88000000 (key); set/clear bit 12; write. Mainline mtk_wdt has
	 * no reset controller for mt6797 and does not touch 0x18.
	 */
	unsigned long flags;
	UINT32 val;
	SIZE_T a = conn_reg.ap_rgu_base + CONSYS_CPU_SW_RST_OFFSET;

	spin_lock_irqsave(&consys_rgu_lock, flags);
	val = CONSYS_REG_READ(a);
	val |= CONSYS_CPU_SW_RST_CTRL_KEY;
	if (assert)
		val |= CONSYS_CPU_SW_RST_BIT;
	else
		val &= ~CONSYS_CPU_SW_RST_BIT;
	CONSYS_REG_WRITE(a, val);
	spin_unlock_irqrestore(&consys_rgu_lock, flags);
	WMT_PLAT_PR_INFO("reg dump:CONSYS_CPU_SW_RST_REG(0x%x)\n", CONSYS_REG_READ(a));
}

static VOID consys_hw_reset_bit_set(MTK_WCN_BOOL enable)
{
	if (enable) {
		/*
		 * S2:328-330, done by stock right before the reset assert:
		 * CONN2AP_SLEEP_MASK 0x10001350 |= BIT(8).
		 */
		CONSYS_REG_WRITE(conn_reg.topckgen_base + CONSYS_CONN2AP_SLEEP_MASK_OFFSET,
				 CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_CONN2AP_SLEEP_MASK_OFFSET) |
				 CONSYS_CONN2AP_SLEEP_MASK_BIT);
		/* S2:338 mtk_wdt_swsysret_config((1 << 12), 1) */
		consys_toprgu_conn_mcu_rst(MTK_WCN_BOOL_TRUE);
	} else {
		/* S2:496 mtk_wdt_swsysret_config((1 << 12), 0) */
		consys_toprgu_conn_mcu_rst(MTK_WCN_BOOL_FALSE);
	}
}

static VOID consys_hw_spm_clk_gating_enable(VOID)
{
	/* S2:341-342: SPM PWRON_CONFG_EN 0x10006000 = 0x0b160001 */
	CONSYS_REG_WRITE(conn_reg.spm_base + CONSYS_PWRON_CONFG_EN_OFFSET, CONSYS_PWRON_CONFG_EN_VALUE);
}

static VOID consys_conn_pwr_rmw(UINT32 clr, UINT32 set)
{
	UINT32 v = CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET);

	CONSYS_REG_WRITE(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET, (v & ~clr) | set);
}

static UINT32 consys_conn_pwr_sta(VOID)
{
	/* bit 0: PWR_STATUS, bit 1: PWR_STATUS_2ND (S3:133-134, 199) */
	return (!!(CONSYS_REG_READ(conn_reg.spm_base + CONSYS_PWR_CONN_ACK_OFFSET) & CONSYS_PWR_STA_MASK)) |
	       (!!(CONSYS_REG_READ(conn_reg.spm_base + CONSYS_PWR_CONN_ACK_S_OFFSET) & CONSYS_PWR_STA_MASK) << 1);
}

/*
 * [port 6.18] S3:574-662 spm_mtcmos_ctrl_conn(), the code behind stock's
 * clk_prepare_enable/clk_disable_unprepare(SCP_SYS_CONN) (S2:351, S2:632).
 * Same writes, same order; polls bounded (stock: forever, or BUG() after
 * 20000 bus-protect reads, S3:399/442).
 */
static INT32 consys_hw_power_ctrl(MTK_WCN_BOOL enable)
{
	INT32 i;

	/* S3:579 spm_write(POWERON_CONFIG_EN, (0xB16 << 16) | 1), both directions */
	CONSYS_REG_WRITE(conn_reg.spm_base + CONSYS_PWRON_CONFG_EN_OFFSET, CONSYS_PWRON_CONFG_EN_VALUE);

	if (enable) {
		consys_conn_pwr_rmw(0, CONSYS_SPM_PWR_ON_BIT);		/* S3:622 PWR_ON = 1 */
		consys_conn_pwr_rmw(0, CONSYS_SPM_PWR_ON_S_BIT);	/* S3:624 PWR_ON_2ND = 1 */
		for (i = 0; i < CONSYS_MTCMOS_POLL && consys_conn_pwr_sta() != 0x3; i++)
			udelay(10);					/* S3:628-635 */
		if (i == CONSYS_MTCMOS_POLL) {
			WMT_PLAT_PR_ERR("CONN power ack timeout (sta 0x%x), CONN not usable\n",
					consys_conn_pwr_sta());
			consys_conn_powered = false;
			return -1;
		}
		consys_conn_pwr_rmw(CONSYS_CLK_CTRL_BIT, 0);		/* S3:639 PWR_CLK_DIS = 0 */
		consys_conn_pwr_rmw(CONSYS_SPM_PWR_ISO_S_BIT, 0);	/* S3:641 PWR_ISO = 0 */
		consys_conn_pwr_rmw(0, CONSYS_SPM_PWR_RST_BIT);		/* S3:643 PWR_RST_B = 1 */
		consys_infra_prot_rmw(CONSYS_CONN_PROT_MASK, 0);	/* S3:646, 405-437 release protect */
		for (i = 0; i < CONSYS_MTCMOS_POLL; i++) {
			if (!(consys_infra_prot_sta() & CONSYS_CONN_PROT_MASK))
				break;
			udelay(10);
		}
		if (i == CONSYS_MTCMOS_POLL) {
			WMT_PLAT_PR_ERR("CONN bus protect release timeout (sta1 0x%x)\n",
					consys_infra_prot_sta());
			consys_conn_powered = false;
			return -1;
		}
		consys_conn_powered = true;
		WMT_PLAT_PR_DBG("reg dump:CONSYS_TOP1_PWR_CTRL_REG(0x%x)\n",
				CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET));
		udelay(30);	/* S2:402, after the power-on and before the chip ID poll */
	} else {
		consys_conn_powered = false;
		consys_infra_prot_rmw(0, CONSYS_CONN_PROT_MASK);	/* S3:585, 405-437 set protect */
		for (i = 0; i < CONSYS_MTCMOS_POLL; i++) {
			if ((consys_infra_prot_sta() & CONSYS_CONN_PROT_MASK) == CONSYS_CONN_PROT_MASK)
				break;
			udelay(10);
		}
		if (i == CONSYS_MTCMOS_POLL) {
			/* cutting power with the bus unprotected can hang it (stock: BUG(), S3:442-451 (TOPAXI_PROTECT_LOCK set, S3:28)) */
			WMT_PLAT_PR_ERR("CONN bus protect ack timeout (sta1 0x%x), CONN stays on\n",
					consys_infra_prot_sta());
			return -1;
		}
		consys_conn_pwr_rmw(0, CONSYS_SPM_PWR_ISO_S_BIT);	/* S3:596 PWR_ISO = 1 */
		consys_conn_pwr_rmw(0, CONSYS_CLK_CTRL_BIT);		/* S3:598 PWR_CLK_DIS = 1 */
		consys_conn_pwr_rmw(CONSYS_SPM_PWR_RST_BIT, 0);		/* S3:600 PWR_RST_B = 0 */
		consys_conn_pwr_rmw(CONSYS_SPM_PWR_ON_BIT, 0);		/* S3:602 PWR_ON = 0 */
		consys_conn_pwr_rmw(CONSYS_SPM_PWR_ON_S_BIT, 0);	/* S3:604 PWR_ON_2ND = 0 */
		for (i = 0; i < CONSYS_MTCMOS_POLL && consys_conn_pwr_sta() != 0; i++)
			udelay(10);					/* S3:608-617 */
		if (i == CONSYS_MTCMOS_POLL) {
			WMT_PLAT_PR_ERR("CONN power-off status timeout (sta 0x%x)\n",
					consys_conn_pwr_sta());
			return -1;
		}
	}
	return 0;
}

static INT32 consys_ahb_clock_ctrl(MTK_WCN_BOOL enable)
{
	/* S1:41 CONSYS_AHB_CLK_MAGEMENT 0 on MT6797 */
	return 0;
}

static INT32 polling_consys_chipid(VOID)
{
	UINT32 retry = 10;
	UINT32 consysHwChipId = 0;

	/* [port 6.18] never read CONN registers with the MTCMOS off (bus hang) */
	if (!consys_conn_powered) {
		WMT_PLAT_PR_ERR("CONN not powered, chip ID not read\n");
		return -1;
	}

	/* S2:416-424: poll 0x18070008 for 0x0279, 10 x 20 ms */
	while (retry-- > 0) {
		consysHwChipId = CONSYS_REG_READ(conn_reg.mcu_base + CONSYS_CHIP_ID_OFFSET);
		if (consysHwChipId == CONSYS_HW_CHIP_ID) {
			WMT_PLAT_PR_INFO("retry(%d)consys chipId(0x%08x)\n", retry, consysHwChipId);
			return 0;
		}
		WMT_PLAT_PR_INFO("Read CONSYS chipId(0x%08x)\n", consysHwChipId);
		msleep(20);
	}

	WMT_PLAT_PR_ERR("Maybe has a consys power on issue,(0x%08x)\n", consysHwChipId);
	WMT_PLAT_PR_INFO("reg dump:CONSYS_CPU_SW_RST_REG(0x%x)\n",
			 CONSYS_REG_READ(conn_reg.ap_rgu_base + CONSYS_CPU_SW_RST_OFFSET));
	WMT_PLAT_PR_INFO("reg dump:CONSYS_PWR_CONN_ACK_REG(0x%x)\n",
			 CONSYS_REG_READ(conn_reg.spm_base + CONSYS_PWR_CONN_ACK_OFFSET));
	WMT_PLAT_PR_INFO("reg dump:CONSYS_PWR_CONN_ACK_S_REG(0x%x)\n",
			 CONSYS_REG_READ(conn_reg.spm_base + CONSYS_PWR_CONN_ACK_S_OFFSET));
	WMT_PLAT_PR_INFO("reg dump:CONSYS_TOP1_PWR_CTRL_REG(0x%x)\n",
			 CONSYS_REG_READ(conn_reg.spm_base + CONSYS_TOP1_PWR_CTRL_OFFSET));
	return -1;
}

static VOID update_consys_rom_desel(VOID)
{
	/* S2:438 "default no need" on MT6797: no write */
}

static VOID consys_acr_reg_setting(VOID)
{
	if (!consys_conn_powered)
		return;
	/*
	 * S2:447-449: conn_mcu_confg ACR 0x18070110[18] = 1 (at-speed MBIST)
	 */
	CONSYS_REG_WRITE(conn_reg.mcu_base + CONSYS_MCU_CFG_ACR_OFFSET,
			 CONSYS_REG_READ(conn_reg.mcu_base + CONSYS_MCU_CFG_ACR_OFFSET) |
			 CONSYS_MCU_CFG_ACR_MBIST_BIT);
}

static VOID consys_afe_reg_setting(VOID)
{
#if CONSYS_AFE_REG_SETTING
	UINT8 i = 0;
	UINT8 __iomem *afe;

	if (!consys_conn_powered)
		return;

	/* S2:451-487: ANA_WBG (AFE) 0x180B6000 */
	afe = ioremap(CONSYS_AFE_REG_BASE, 0x100);
	if (!afe) {
		WMT_PLAT_PR_ERR("AFE base(0x%x) ioremap fail!\n", CONSYS_AFE_REG_BASE);
		return;
	}
#if defined(CONFIG_MTK_GPS_REGISTER_SETTING)
	/* S2:455-457, not set in aeon6797_6m_n_defconfig */
	CONSYS_REG_WRITE(afe + CONSYS_AFE_REG_GPS_SINGLE_OFFSET,
			 CONSYS_REG_READ(afe + CONSYS_AFE_REG_GPS_SINGLE_OFFSET) |
			 CONSYS_AFE_REG_GPS_SINGLE_12_VALUE);
#endif
	CONSYS_REG_WRITE(afe + CONSYS_AFE_REG_WBG_RCK_01_OFFSET, CONSYS_AFE_REG_DIG_RCK_01_VALUE);	/* S2:459 */
	CONSYS_REG_WRITE(afe + CONSYS_AFE_REG_WBG_GPS_01_OFFSET, CONSYS_AFE_REG_WBG_RX_01_VALUE);	/* S2:461 */
	CONSYS_REG_WRITE(afe + CONSYS_AFE_REG_WBG_GPS_02_OFFSET, CONSYS_AFE_REG_WBG_RX_02_VALUE);	/* S2:463 */
	CONSYS_REG_WRITE(afe + CONSYS_AFE_REG_WBG_BT_RX_01_OFFSET, CONSYS_AFE_REG_WBG_RX_01_VALUE);	/* S2:465 */
	CONSYS_REG_WRITE(afe + CONSYS_AFE_REG_WBG_BT_RX_02_OFFSET, CONSYS_AFE_REG_WBG_RX_02_VALUE);	/* S2:467 */
	CONSYS_REG_WRITE(afe + CONSYS_AFE_REG_WBG_BT_TX_01_OFFSET, CONSYS_AFE_REG_WBG_TX_01_VALUE);	/* S2:469 */
	CONSYS_REG_WRITE(afe + CONSYS_AFE_REG_WBG_BT_TX_02_OFFSET, CONSYS_AFE_REG_WBG_TX_02_VALUE);	/* S2:471 */
	CONSYS_REG_WRITE(afe + CONSYS_AFE_REG_WBG_BT_TX_03_OFFSET, CONSYS_AFE_REG_WBG_TX_03_VALUE);	/* S2:473 */
	CONSYS_REG_WRITE(afe + CONSYS_AFE_REG_WBG_WF_RX_02_OFFSET, CONSYS_AFE_REG_WBG_RX_02_VALUE);	/* S2:475 */
	CONSYS_REG_WRITE(afe + CONSYS_AFE_REG_WBG_WF_TX_01_OFFSET, CONSYS_AFE_REG_WBG_TX_01_VALUE);	/* S2:477 */
	/* S2:479-480: WF_TX_02 write commented out in stock */
	CONSYS_REG_WRITE(afe + CONSYS_AFE_REG_WBG_WF_TX_03_OFFSET, CONSYS_AFE_REG_WBG_TX_03_VALUE);	/* S2:481 */

	WMT_PLAT_PR_DBG("Dump AFE register\n");
	for (i = 0; i < 64; i++)
		WMT_PLAT_PR_DBG("reg:0x%08x|val:0x%08x\n", CONSYS_AFE_REG_BASE + 4 * i,
				CONSYS_REG_READ(afe + 4 * i));
	iounmap(afe);
#endif
}

static INT32 consys_hw_vcn18_ctrl(MTK_WCN_BOOL enable)
{
#if CONSYS_PMIC_CTRL_ENABLE
	if (enable) {
		/* S2:301-307: regulator_set_voltage(VCN18, 1.8 V) + enable */
		consys_vosel_check(MT6351_VCN18_ANA_CON0, MT6351_VCN18_VOSEL_MASK,
				   MT6351_VCN18_VOSEL_1V8, "VCN18");
		if (reg_VCN18) {
			if (regulator_enable(reg_VCN18))
				WMT_PLAT_PR_ERR("enable VCN18 fail\n");
			else
				WMT_PLAT_PR_DBG("enable VCN18 ok\n");
		}
		/* S2:309: udelay(240) after VCN18 (the common code adds 150 us) */
		udelay(240);
	} else {
		/* S2:742-747 */
		if (reg_VCN18) {
			if (regulator_disable(reg_VCN18))
				WMT_PLAT_PR_ERR("disable VCN_1V8 fail!\n");
			else
				WMT_PLAT_PR_DBG("disable VCN_1V8 ok\n");
		}
	}
#endif
	return 0;
}

static VOID consys_vcn28_hw_mode_ctrl(UINT32 enable)
{
	/*
	 * S2:313 pmic_set_register_value(MT6351_PMIC_RG_VCN28_ON_CTRL, 1) before
	 * VCN28 on; S2:724 ... = 0 at power-off. RG_VCN28_ON_CTRL is
	 * LDO_VCN28_CON0 0x0A0C bit 3 (S5:6309-6311). Called by the common code
	 * only when co_clock_type == 0, in the same places as stock.
	 */
	consys_pmic_update(MT6351_LDO_VCN28_CON0, MT6351_VCN28_ON_CTRL_BIT,
			   enable ? MT6351_VCN28_ON_CTRL_BIT : 0,
			   enable ? "VCN28 ON_CTRL=1" : "VCN28 ON_CTRL=0");
}

static INT32 consys_hw_vcn28_ctrl(UINT32 enable)
{
#if CONSYS_PMIC_CTRL_ENABLE
	if (enable) {
		/* S2:318-324: regulator_set_voltage(VCN28, 2.8 V) + enable */
		consys_vosel_check(MT6351_VCN28_ANA_CON0, MT6351_VCN28_VOSEL_MASK,
				   MT6351_VCN28_VOSEL_2V8, "VCN28");
		if (reg_VCN28) {
			if (regulator_enable(reg_VCN28))
				WMT_PLAT_PR_ERR("WMT do VCN28 PMIC on fail!\n");
		}
	} else {
		/* S2:729-734 */
		if (reg_VCN28)
			regulator_disable(reg_VCN28);
	}
#endif
	return 0;
}

static INT32 consys_hw_bt_vcn33_ctrl(UINT32 enable)
{
#if CONSYS_PMIC_CTRL_ENABLE
	/*
	 * S2:909-913 / 926-927 (non-legacy PMIC path; CONFIG_MTK_PMIC_LEGACY is
	 * not set): regulator_set_voltage(VCN33_BT, 3.3 V) + enable / disable.
	 * [port 6.18] state kept so an OFF without ON does not unbalance the
	 * regulator use count.
	 */
	if (enable) {
		if (consys_vcn33_bt_on)
			return 0;
		consys_vosel_check(MT6351_VCN33_ANA_CON0, MT6351_VCN33_VOSEL_MASK,
				   MT6351_VCN33_VOSEL_3V3, "VCN33");
		if (reg_VCN33_BT && !regulator_enable(reg_VCN33_BT))
			consys_vcn33_bt_on = true;
		else
			WMT_PLAT_PR_ERR("WMT do BT PMIC on fail!\n");
	} else {
		if (!consys_vcn33_bt_on)
			return 0;
		regulator_disable(reg_VCN33_BT);
		consys_vcn33_bt_on = false;
	}
#endif
	return 0;
}

static INT32 consys_hw_wifi_vcn33_ctrl(UINT32 enable)
{
#if CONSYS_PMIC_CTRL_ENABLE
	/* S2:948-952 / 964-965: VCN33_WIFI 3.3 V enable / disable */
	if (enable) {
		if (consys_vcn33_wifi_on)
			return 0;
		consys_vosel_check(MT6351_VCN33_ANA_CON0, MT6351_VCN33_VOSEL_MASK,
				   MT6351_VCN33_VOSEL_3V3, "VCN33");
		if (reg_VCN33_WIFI && !regulator_enable(reg_VCN33_WIFI))
			consys_vcn33_wifi_on = true;
		else
			WMT_PLAT_PR_ERR("WMT do WIFI PMIC on fail!\n");
	} else {
		if (!consys_vcn33_wifi_on)
			return 0;
		regulator_disable(reg_VCN33_WIFI);
		consys_vcn33_wifi_on = false;
	}
#endif
	return 0;
}

static INT32 consys_emi_mpu_set_region_protection(VOID)
{
#ifdef CONFIG_MTK_EMI
	/*
	 * S2 hw_init (CONSYS_EMI_MPU_SETTING): region 19,
	 * [base + 512K, base + 1M - 1], AP domain forbidden. No mainline EMI MPU
	 * API; only built with the vendor CONFIG_MTK_EMI.
	 */
	struct emi_region_info_t region_info;

	region_info.start = gConEmiPhyBase + SZ_1M / 2;
	region_info.end = gConEmiPhyBase + SZ_1M - 1;
	region_info.region = 19;
	SET_ACCESS_PERMISSION(region_info.apc, LOCK,
			FORBIDDEN, FORBIDDEN, FORBIDDEN, FORBIDDEN, FORBIDDEN, FORBIDDEN, FORBIDDEN,
			FORBIDDEN, FORBIDDEN, FORBIDDEN, FORBIDDEN, FORBIDDEN, FORBIDDEN,
			NO_PROTECTION, FORBIDDEN, NO_PROTECTION);
	emi_mpu_set_protection(&region_info);
#endif
	return 0;
}

static UINT32 consys_emi_set_remapping_reg(VOID)
{
	UINT32 addrPhy = 0;

	/*
	 * S2 hw_init (lines 1117-1124): CONSYS -> AP EMI remap,
	 * 0x10001340 |= ((base & 0xFFF00000) >> 20) | BIT(12).
	 */
	addrPhy = (gConEmiPhyBase & 0xFFF00000) >> 20;
	addrPhy = addrPhy | CONSYS_EMI_REMAP_ENABLE_BIT;

	CONSYS_REG_WRITE(conn_reg.topckgen_base + CONSYS_EMI_MAPPING_OFFSET,
			 CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_EMI_MAPPING_OFFSET) | addrPhy);

	WMT_PLAT_PR_INFO("CONSYS_EMI_MAPPING dump(0x%08x)\n",
			 CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_EMI_MAPPING_OFFSET));

	return 0;
}

static INT32 bt_wifi_share_v33_spin_lock_init(VOID)
{
#if CONSYS_BT_WIFI_SHARE_V33
	gBtWifiV33.counter = 0;
	spin_lock_init(&gBtWifiV33.lock);
#endif
	return 0;
}

static INT32 consys_read_irq_info_from_dts(struct platform_device *pdev, PINT32 irq_num, PUINT32 irq_flag)
{
	struct device_node *node;
	UINT32 irq_info[3] = { 0, 0, 0 };

	INT32 iret = -1;

	/* S7:476-561: BGF EINT = consys interrupt 0 (SPI 284), "BTIF_WAKEUP_IRQ" */
	node = pdev->dev.of_node;
	if (node) {
		*irq_num = irq_of_parse_and_map(node, 0);
		/* get the interrupt line behaviour */
		if (of_property_read_u32_array(node, "interrupts", irq_info, ARRAY_SIZE(irq_info))) {
			WMT_PLAT_PR_ERR("get irq flags from DTS fail!!\n");
			return iret;
		}
		*irq_flag = irq_info[2];
		WMT_PLAT_PR_INFO("get irq id(%d) and irq trigger flag(%d) from DT\n", *irq_num,
				 *irq_flag);
	} else {
		WMT_PLAT_PR_ERR("[%s] can't find CONSYS compatible node\n", __func__);
		return iret;
	}

	return 0;
}

static INT32 consys_read_reg_from_dts(struct platform_device *pdev)
{
	struct device_node *node = pdev->dev.of_node;
	struct device_node *mem_np;
	struct reserved_mem *rmem;

	if (!node) {
		WMT_PLAT_PR_ERR("[%s] can't find CONSYS compatible node\n", __func__);
		return -1;
	}

	/*
	 * registers base address, stock order (S2 hw_init of_iomap 0..3,
	 * stock mt6797.dtsi consys@18070000): CONN_MCU_CONFIG, TOPRGU,
	 * TOPCKGEN 0x10000000/0x2000 (covers INFRACFG_AO at +0x1000), SPM.
	 * of_iomap() maps without claiming, so the clock, watchdog and syscon
	 * drivers that own these blocks are not disturbed.
	 */
	conn_reg.mcu_base = (SIZE_T) of_iomap(node, 0);
	conn_reg.ap_rgu_base = (SIZE_T) of_iomap(node, 1);
	conn_reg.topckgen_base = (SIZE_T) of_iomap(node, 2);
	conn_reg.spm_base = (SIZE_T) of_iomap(node, 3);
	if (!conn_reg.mcu_base || !conn_reg.ap_rgu_base || !conn_reg.topckgen_base ||
	    !conn_reg.spm_base) {
		WMT_PLAT_PR_ERR("CONSYS register map failed\n");
		return -1;
	}

	/* [port 6.18] bus protect through the infracfg syscon (see consys_infra_prot_rmw) */
	consys_infracfg = syscon_regmap_lookup_by_phandle(node, "mediatek,infracfg");
	if (IS_ERR(consys_infracfg)) {
		WMT_PLAT_PR_WARN("no mediatek,infracfg syscon, bus protect via TOPCKGEN window\n");
		consys_infracfg = NULL;
	}

	/*
	 * [port 6.18] stock sets gConEmiPhyBase from RESERVEDMEM_OF_DECLARE
	 * (S2:1065-1072); a module looks the region up through memory-region.
	 */
	mem_np = of_parse_phandle(node, "memory-region", 0);
	rmem = mem_np ? of_reserved_mem_lookup(mem_np) : NULL;
	of_node_put(mem_np);
	if (!rmem) {
		WMT_PLAT_PR_ERR("CONSYS reserved memory not found\n");
		return -1;
	}
	gConEmiPhyBase = rmem->base;
	gConEmiSize = rmem->size;
	WMT_PLAT_PR_INFO("CONSYS EMI %pa size 0x%llx\n", &gConEmiPhyBase,
			 (unsigned long long)gConEmiSize);
	if (gConEmiSize < SZ_1M) {
		/* coredump window is base + 512K .. + 343K (S2:1130) */
		WMT_PLAT_PR_ERR("CONSYS reserved memory too small\n");
		return -1;
	}

	return 0;
}

static VOID force_trigger_assert_debug_pin(VOID)
{
	/* S7:995-1009: pulse AP2CONN wakeup, 0x10001f00 bit 9 low for 64-96 us */
	CONSYS_REG_WRITE(conn_reg.topckgen_base + CONSYS_AP2CONN_OSC_EN_OFFSET,
			 CONSYS_REG_READ(conn_reg.topckgen_base +
					 CONSYS_AP2CONN_OSC_EN_OFFSET) & ~CONSYS_AP2CONN_WAKEUP_BIT);
	WMT_PLAT_PR_INFO("enable:dump CONSYS_AP2CONN_OSC_EN_REG(0x%x)\n",
			 CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_AP2CONN_OSC_EN_OFFSET));
	usleep_range(64, 96);
	CONSYS_REG_WRITE(conn_reg.topckgen_base + CONSYS_AP2CONN_OSC_EN_OFFSET,
			 CONSYS_REG_READ(conn_reg.topckgen_base +
					 CONSYS_AP2CONN_OSC_EN_OFFSET) | CONSYS_AP2CONN_WAKEUP_BIT);
	WMT_PLAT_PR_INFO("disable:dump CONSYS_AP2CONN_OSC_EN_REG(0x%x)\n",
			 CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_AP2CONN_OSC_EN_OFFSET));
}

static UINT32 consys_read_cpupcr(VOID)
{
	/* S7:935-938; [port 6.18] not with the MTCMOS off */
	if (!consys_conn_powered)
		return 0;
	return CONSYS_REG_READ(conn_reg.mcu_base + CONSYS_CPUPCR_OFFSET);
}

static UINT32 consys_soc_chipid_get(VOID)
{
	return PLATFORM_SOC_CHIP;
}

static P_CONSYS_EMI_ADDR_INFO consys_soc_get_emi_phy_add(VOID)
{
	return &mtk_wcn_emi_addr_info;
}

P_WMT_CONSYS_IC_OPS mtk_wcn_get_consys_ic_ops(VOID)
{
	return &consys_ic_ops;
}

static INT32 consys_emi_coredump_remapping(UINT8 __iomem **addr, UINT32 enable)
{
	if (enable) {
		/* S2:1130: ioremap(base + SZ_1M / 2, 343K) + memset */
		*addr = ioremap(gConEmiPhyBase + CONSYS_EMI_COREDUMP_OFFSET, CONSYS_EMI_COREDUMP_SIZE);
		if (*addr) {
			WMT_PLAT_PR_INFO("COREDUMP EMI mapping OK virtual(0x%p) physical(0x%x)\n",
					 *addr, (UINT32) gConEmiPhyBase + CONSYS_EMI_COREDUMP_OFFSET);
			memset_io(*addr, 0, CONSYS_EMI_COREDUMP_SIZE);
		} else {
			WMT_PLAT_PR_ERR("EMI mapping fail\n");
			return -1;
		}
	} else {
		if (*addr) {
			iounmap(*addr);
			*addr = NULL;
		}
	}
	return 0;
}

static INT32 consys_reset_emi_coredump(UINT8 __iomem *addr)
{
	if (!addr) {
		WMT_PLAT_PR_ERR("get virtual address fail\n");
		return -1;
	}
	WMT_PLAT_PR_INFO("Reset EMI(0xF0080000 ~ 0xF0080400) and (0xF0088400 ~ 0xF0090400)\n");
	/* reset 0xF0080000 ~ 0xF0080400 (1K) */
	memset_io(addr, 0, 0x400);
	/* reset 0xF0088400 ~ 0xF0090400 (32K)  */
	memset_io(addr + CONSYS_EMI_PAGED_DUMP_OFFSET, 0, 0x8000);
	return 0;
}
