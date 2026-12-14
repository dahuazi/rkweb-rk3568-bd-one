/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * rkdev - U-Boot web flasher (rkweb) board support.
 *
 * 一套板级代码同时服务多个 SoC（rk3588 / rk3568）：差异只在这里挑对应的
 * *_common.h，board/rockchip/rkdev/ 下的 C 代码用 CONFIG_ROCKCHIP_RKxxxx
 * 做条件编译。
 */

#ifndef __RKDEV_H
#define __RKDEV_H

#if defined(CONFIG_ROCKCHIP_RK3568)
#include <configs/rk3568_common.h>
#else
#include <configs/rk3588_common.h>
#endif

/* rockchip-common.h overrides CONFIG_BOOTCOMMAND, take it back */
#undef CONFIG_BOOTCOMMAND
#define CONFIG_BOOTCOMMAND	"rkdevboot"

#define ROCKCHIP_DEVICE_SETTINGS \
		"stdout=serial\0" \
		"stderr=serial\0"

#endif /* __RKDEV_H */
