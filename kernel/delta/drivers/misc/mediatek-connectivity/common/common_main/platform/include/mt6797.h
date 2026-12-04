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
 * \brief  MT6797 CONSYS platform definitions
 *
 * [port 6.18] Values from the stock 3.18 BSP (gemian/gemini-linux-kernel-3.18):
 *   S1 = drivers/misc/mediatek/connectivity/common/common_main/mt6797/include/mtk_wcn_consys_hw.h
 *   S2 = drivers/misc/mediatek/connectivity/common/common_main/mt6797/mtk_wcn_consys_hw.c
 *   S3 = drivers/clk/mediatek/clk-mt6797-pg.c
 *   S4 = drivers/watchdog/mediatek/wdt/mt6797/mtk_wdt.c (+ mt_wdt.h)
 *   S5 = drivers/misc/mediatek/include/mt-plat/mt6797/include/mach/upmu_hw.h
 *   S6 = drivers/misc/mediatek/power/mt6797/pmic.c
 * Layout follows cosmo-linux618 platform/include/mt6771.h.
 */

#ifndef _MTK_MT6797_H_
#define _MTK_MT6797_H_

/*******************************************************************************
*                         C O M P I L E R   F L A G S
********************************************************************************
*/

/* S1:39-46 */
#define CONSYS_BT_WIFI_SHARE_V33	0
#define CONSYS_PMIC_CTRL_ENABLE		1
#define CONSYS_AHB_CLK_MAGEMENT		0	/* S1: 0 on MT6797 (1 on MT6771) */
#define CONSYS_USE_PLATFORM_WRITE	1
#define CONSYS_PWR_ON_OFF_API_AVAILABLE	1	/* S1: stock uses SCP_SYS_CONN = S3 */
#define CONSYS_AFE_REG_SETTING		1

/*******************************************************************************
*                                 M A C R O S
********************************************************************************
*/

/*tag start:new platform need to make sure these define */
#define PLATFORM_SOC_CHIP 0x6797
/*tag end*/

/* CONSYS chip ID read at CONN_MCU_CONFIG + 0x8 (S2:416-424) */
#define CONSYS_HW_CHIP_ID		0x0279

/*
 * DT reg[2] is TOPCKGEN 0x10000000 size 0x2000 as stock (mt6797.dtsi
 * consys@18070000). INFRACFG_AO (0x10001000) is reached at +0x1000 in that
 * window, which is why the INFRA offsets below are 0x1xxx (S1:67-88).
 */
/*TOPCKGEN_BASE*/
#define CONSYS_AP2CONN_OSC_EN_OFFSET	0x00001f00	/* S1:71 (0x10001f00) */
#define CONSYS_EMI_MAPPING_OFFSET	0x00001340	/* S1:72 (0x10001340) */
/*AP_RGU_BASE*/
#define CONSYS_CPU_SW_RST_OFFSET	0x00000018	/* S1:74, = MTK_WDT_SWSYSRST */
/*SPM_BASE*/
#define CONSYS_PWRON_CONFG_EN_OFFSET	0x00000000	/* S1:76 */
#define CONSYS_TOP1_PWR_CTRL_OFFSET	0x0000032C	/* S1:77, S3:137 CONN_PWR_CON */
#define CONSYS_PWR_CONN_ACK_OFFSET	0x00000180	/* S1:78, S3:133 PWR_STATUS */
#define CONSYS_PWR_CONN_ACK_S_OFFSET	0x00000184	/* S1:79, S3:134 PWR_STATUS_2ND */
/*CONN_MCU_CONFIG_BASE*/
#define CONSYS_CHIP_ID_OFFSET		0x00000008	/* S1:81 */
#define CONSYS_ROM_RAM_DELSEL_OFFSET	0x00000114	/* S1:82, not written (S2:438) */
#define CONSYS_MCU_CFG_ACR_OFFSET	0x00000110	/* S1:83 */
#define CONSYS_CPUPCR_OFFSET		0x00000160	/* S1:84 */

/*
 * AXI bus protect. Offsets inside INFRACFG_AO (0x10001000): S3:169/171.
 * The same registers are at TOPCKGEN window +0x1220/+0x1228 (S1:86-87).
 */
#define CONSYS_INFRA_TOPAXI_PROTECTEN	0x220		/* S3:169 */
#define CONSYS_INFRA_TOPAXI_PROTECTSTA1	0x228		/* S3:171 */
#define CONSYS_TOPAXI_PROT_EN_OFFSET	0x1220		/* S1:86 */
#define CONSYS_TOPAXI_PROT_STA1_OFFSET	0x1228		/* S1:87 */
/*
 * S3:193 CONN_PROT_MASK = bit 17|18: the mask stock actually uses (SCP_SYS_CONN
 * path). S1:165 CONSYS_PROT_MASK = bit 18|19 belongs to the compiled-out
 * non-API path (CONSYS_PWR_ON_OFF_API_AVAILABLE=1) and is NOT used here.
 */
#define CONSYS_CONN_PROT_MASK		((0x1 << 17) | (0x1 << 18))

/* CONN2AP sleep mask, TOPCKGEN window +0x1350 = 0x10001350 (S1:88, S1:164) */
#define CONSYS_CONN2AP_SLEEP_MASK_OFFSET	0x1350
#define CONSYS_CONN2AP_SLEEP_MASK_BIT		(0x1 << 8)

/*SPM clock gating control register (S1:124-125); = (0xB16 << 16) | 1 (S3:182, 579) */
#define CONSYS_PWRON_CONFG_EN_VALUE	(0x0b160001)
#define CONSYS_PWRON_CONFG_DIS_VALUE	(0x0b160000)

#if CONSYS_AFE_REG_SETTING
/* S1:139-159 */
#define CONSYS_AFE_REG_BASE			(0x180B6000)
#define CONSYS_AFE_REG_GPS_SINGLE_OFFSET	(0x00000014)
#define CONSYS_AFE_REG_WBG_RCK_01_OFFSET	(0x00000020)
#define CONSYS_AFE_REG_WBG_GPS_01_OFFSET	(0x00000050)
#define CONSYS_AFE_REG_WBG_GPS_02_OFFSET	(0x00000054)
#define CONSYS_AFE_REG_WBG_BT_RX_01_OFFSET	(0x00000060)
#define CONSYS_AFE_REG_WBG_BT_RX_02_OFFSET	(0x00000064)
#define CONSYS_AFE_REG_WBG_BT_TX_01_OFFSET	(0x00000068)
#define CONSYS_AFE_REG_WBG_BT_TX_02_OFFSET	(0x0000006C)
#define CONSYS_AFE_REG_WBG_BT_TX_03_OFFSET	(0x00000070)
#define CONSYS_AFE_REG_WBG_WF_RX_02_OFFSET	(0x00000084)
#define CONSYS_AFE_REG_WBG_WF_TX_01_OFFSET	(0x00000088)
#define CONSYS_AFE_REG_WBG_WF_TX_02_OFFSET	(0x0000008C)	/* stock write commented out */
#define CONSYS_AFE_REG_WBG_WF_TX_03_OFFSET	(0x00000090)
#define CONSYS_AFE_REG_DIG_RCK_01_VALUE		(0x180B0160)
#define CONSYS_AFE_REG_WBG_RX_01_VALUE		(0xB8925421)
#define CONSYS_AFE_REG_WBG_RX_02_VALUE		(0x00006401)
#define CONSYS_AFE_REG_WBG_TX_01_VALUE		(0x08400000)
#define CONSYS_AFE_REG_WBG_TX_02_VALUE		(0x0C110200)
#define CONSYS_AFE_REG_WBG_TX_03_VALUE		(0x012A020A)
#define CONSYS_AFE_REG_GPS_SINGLE_12_VALUE	(0x00001000)	/* only CONFIG_MTK_GPS_REGISTER_SETTING */
#endif

/*CONSYS_CPU_SW_RST_REG: S4:396-454 mtk_wdt_swsysret_config((1 << 12), en) */
#define CONSYS_CPU_SW_RST_BIT		(0x1 << 12)	/* mt_wdt.h:100 MTK_WDT_SWSYS_RST_CONMCU_RST */
#define CONSYS_CPU_SW_RST_CTRL_KEY	(0x88 << 24)	/* MTK_WDT_SWSYS_RST_KEY */

/*CONSYS_TOP1_PWR_CTRL_REG (S1:170-176, S3:184-188) */
#define CONSYS_SPM_PWR_RST_BIT		(0x1 << 0)
#define CONSYS_SPM_PWR_ISO_S_BIT	(0x1 << 1)
#define CONSYS_SPM_PWR_ON_BIT		(0x1 << 2)
#define CONSYS_SPM_PWR_ON_S_BIT		(0x1 << 3)
#define CONSYS_CLK_CTRL_BIT		(0x1 << 4)
#define CONSYS_SRAM_CONN_PD_BIT		(0x1 << 8)

/*PWR_STATUS / PWR_STATUS_2ND CONN bit (S3:199 CONN_PWR_STA_MASK) */
#define CONSYS_PWR_STA_MASK		(0x1 << 1)

/*CONSYS_MCU_CFG_ACR_REG (S1:189) */
#define CONSYS_MCU_CFG_ACR_MBIST_BIT	(0x1 << 18)

/*control app2cnn_osc_en (S1:208-209) */
#define CONSYS_AP2CONN_OSC_EN_BIT	(0x1 << 10)
#define CONSYS_AP2CONN_WAKEUP_BIT	(0x1 << 9)

/* EMI part mapping & ctrl (S1:192-200) */
#define CONSYS_EMI_COREDUMP_OFFSET	(0x80000)	/* S1:193 AP_PHY_OFFSET = SZ_1M / 2 */
#define CONSYS_EMI_FW_PHY_BASE		(0xf0080000)	/* S1:195 */
#define CONSYS_EMI_COREDUMP_SIZE	(343 * 1024)	/* S1:196 (common header has 96K) */
#define CONSYS_EMI_PAGED_TRACE_OFFSET	(0x400)		/* S1:197 */
#define CONSYS_EMI_PAGED_DUMP_OFFSET	(0x8400)	/* S1:198 */
#define CONSYS_EMI_FULL_DUMP_OFFSET	(0x10400)	/* S1:199 */
/* S2 hw_init: remap value = ((base & 0xFFF00000) >> 20) | BIT(12) */
#define CONSYS_EMI_REMAP_ENABLE_BIT	(0x1 << 12)

/*
 * MT6351 PMIC registers (pwrap address space), S5. Only the bits stock's
 * platform file touches outside regulator_enable/disable.
 */
#define MT6351_LDO_VCN28_CON0		0x0A0C		/* S5:455 */
#define MT6351_VCN28_ON_CTRL_BIT	(0x1 << 3)	/* S5:6309-6311 RG_VCN28_ON_CTRL */
#define MT6351_VCN28_ANA_CON0		0x0ACC		/* S5:551 */
#define MT6351_VCN28_VOSEL_MASK		(0x3 << 8)	/* S5:7734-7736 */
#define MT6351_VCN28_VOSEL_2V8		(0x0 << 8)	/* S6:1209-1221 list reversed for "vcn28": sel 0 = 2.8 V */
#define MT6351_VCN33_ANA_CON0		0x0ADA		/* S5:558, shared BT + WIFI */
#define MT6351_VCN33_VOSEL_MASK		(0x3 << 9)	/* S5:7785-7787 */
#define MT6351_VCN33_VOSEL_3V3		(0x0 << 9)	/* S6:1404 mt6351_VCN33_voltages[0] = 3.3 V */
#define MT6351_VCN18_ANA_CON0		0x0B18		/* S5:589 */
#define MT6351_VCN18_VOSEL_MASK		(0x7 << 8)	/* S5:8016-8018 */
#define MT6351_VCN18_VOSEL_1V8		(0x6 << 8)	/* S6:1540 mt6351_VCAM_IO_voltages[6] = 1.8 V */

/*******************************************************************************
*                             D A T A   T Y P E S
********************************************************************************
*/

#ifdef CONSYS_BT_WIFI_SHARE_V33
struct bt_wifi_v33_status {
	UINT32 counter;
	UINT32 flags;
	spinlock_t lock;
};

extern struct bt_wifi_v33_status gBtWifiV33;
#endif

#endif /* _MTK_MT6797_H_ */
