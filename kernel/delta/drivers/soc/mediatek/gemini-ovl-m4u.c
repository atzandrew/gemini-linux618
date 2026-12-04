// SPDX-License-Identifier: GPL-2.0
/*
 * Gemini PDA (MT6797): put the display OVL0 read port behind the M4U while
 * LK's boot picture keeps scanning out (I2a).
 *
 * LK leaves OVL0 scanning its two buffers (layer 0 at 0x7dfb0000, layer 3
 * at 0x7e8b8000) with every larb0 port physical. This driver only binds the
 * OVL0 node, which carries "iommus" (larb0 port 0) and a memory-region with
 * an iommu-addresses 1:1 map of LK's reservation. Binding makes the IOMMU
 * core attach the device (M4U hw_init, identity map); the runtime-PM get
 * below resumes larb0 through the device link, and mtk-smi then writes the
 * port's MMU_EN bit last. Nothing here touches an OVL register: OVL0 keeps
 * the addresses LK programmed, now translated 1:1.
 *
 * Stock does the same switch (mtkfb maps LK's buffer at mva = pa, then
 * config_display_m4u_port(), primary_display.c:6448-6463, 2051-2100).
 */

#include <linux/device.h>
#include <linux/iommu.h>
#include <linux/module.h>
#include <linux/mod_devicetable.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>

static int gemini_ovl_m4u_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	int ret;

	if (!device_iommu_mapped(dev))
		return dev_err_probe(dev, -ENODEV, "not behind the M4U\n");

	ret = devm_pm_runtime_enable(dev);
	if (ret)
		return ret;

	/* Held for good: larb0 (and MMU_EN) must stay up while OVL0 scans. */
	ret = pm_runtime_resume_and_get(dev);
	if (ret)
		return dev_err_probe(dev, ret, "runtime resume failed\n");

	dev_info(dev, "OVL0 port on the M4U, LK scanout through the 1:1 map\n");
	return 0;
}

static const struct of_device_id gemini_ovl_m4u_of_match[] = {
	{ .compatible = "planet,gemini-ovl-m4u" },
	{ }
};
MODULE_DEVICE_TABLE(of, gemini_ovl_m4u_of_match);

static struct platform_driver gemini_ovl_m4u_driver = {
	.probe = gemini_ovl_m4u_probe,
	.driver = {
		.name = "gemini-ovl-m4u",
		.of_match_table = gemini_ovl_m4u_of_match,
		.suppress_bind_attrs = true,
	},
};
module_platform_driver(gemini_ovl_m4u_driver);

MODULE_DESCRIPTION("Gemini PDA: OVL0 scanout behind the M4U (I2a)");
MODULE_LICENSE("GPL");
