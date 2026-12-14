# rk3568/bd-one —— BenDian One（RK3568）

这块板原来是纯 Linux 板（vendor dts + Debian），这里把它接进 rkweb：保留 16 MiB
的 loader 布局，开机能进内置网页刷机，也能正常交棒给盘上的系统。

```sh
./build.sh rk3568/bd-one       # -> out/bd-one-rkweb-16m.img / out/bd-one-uboot.img
./build.sh -l                  # 列表里应该有 rk3568/bd-one（板名唯一，也可以只写 bd-one）
```

## 板子事实（跟 rk3588 那套不一样的地方）

| 项 | bd-one（RK3568） | dc-a588（RK3588，对照） |
|---|---|---|
| defconfig | `rkdev-bdone` | `rkdev` |
| target | `TARGET_RKDEV_RK3568` | `TARGET_RKDEV` |
| TRUST ini | `RK3568TRUST-nontee.ini`（只带 BL31 v1.46，不带 BL32） | `RK3588TRUST-nontee.ini` |
| loader ini | `RK3568MINIALL.ini` | `RK3588MINIALL_V5.ini` |
| DDR bin | `rk3568_ddr_1560MHz_v1.26.bin` | `rk3588_ddr_lp4_2112MHz_lp5_2400MHz_v1.24.bin` |
| TEXT_BASE | `0x00a00000`（SoC 默认） | `0x00200000` |
| 调试串口 | `0xfe660000`（uart2, 1.5 Mbaud） | `0xfeb50000`（uart2） |
| DRAM 容量探测 | PMUGRF `0xfdc20000` + `os_reg2`(1 组寄存器带 ch_num) | PMU1GRF `0xfd58a000` + `os_reg2`/`os_reg4` 相加 |
| PMIC | **没有**（核压 = i2c0 buck + pwm4/pwm5） | RK806（SPI） |
| 网口 | gmac1 → RTL8211F（有 PHY）；gmac0 → RTL8367S 交换机 | gmac0 → RTL8211F |
| 显示 | vop(rockchip,rk3568-vop) + dw-hdmi（inno phy 在控制器里） | vop2 + dw-hdmi-qp |

## 文件

```
board/rk3568/bd-one/
  board.conf                              build.sh 读的元信息
  kernel-dts/
    rk3568-bendian-one.dts               给 Armbian / fnOS / iStoreOS / OpenWrt 用的主线内核 dts
  files/
    RK3568TRUST-nontee.ini                非 TEE 的 TRUST ini（tree 根目录）
    configs/rkdev-bdone_defconfig         U-Boot 配置
    dts/upstream/src/arm64/rockchip/
      rk3568-bd-one.dts                   板子身份 + 固定电压 + 两路受控电的引脚组
    arch/arm/dts/
      rk3568-bd-one-u-boot.dtsi           自动追加：拉 rk356x-u-boot.dtsi + SPL 启动顺序
      rk3568-bd-one-over.dtsi             CONFIG_DEVICE_TREE_INCLUDES，最后追加：外设全在这
```

`-over.dtsi` 里开了这些：eMMC(sdhci)、gmac1+mdio1、PCIe3x2/PCIe2x1、
sata0/sata1（combphy0/1）、usb2phy0 + usb_host0_xhci（host）、HDMI 显示链路、
SARADC（RES 键）、以及 rkweb 自己的 `rkdev,web` 节点。

`files/` 会被 `build.sh` 原样盖进 `work/uboot-bsp-v5/`，所以 `kernel-dts/`
故意放在 `files/` 外面，不会混进 U-Boot 树。

## rkweb 这边

- `self = "mmc0"`：保护自己做在 eMMC 上（`sdhci` 就是 mmc0）。
- 保护区：`0x8000..0x1000000`（idblock + SPL + env + FIT），加 16 MiB 后的两个
  128 KiB 的 env 槽。整包刷机默认跳过这段；要覆盖 U-Boot 就在网页上打开
  allow-full-write。
- 刷机目标：`mmc0`（eMMC）、`usb0`（A 口 U 盘）、`scsi0`（SATA 盘）、`nvme0`（M.2）。

## RES 键：上电按住进 Loader

板上只有这一颗键（SARADC 通道 0，按下拉到地，阈值 17500 µV），所以它的
语义就是 Rockchip 的 Loader 键：

| 谁 | 认的键码 | 结果 |
|---|---|---|
| 主线 U-Boot `arch/arm/mach-rockchip/download.c` | `button_is_on(KEY_VOLUMEUP)` | `board_late_init()` 里最先命中，直接 `download` → rockusb |
| rkweb `rkdev.c` 的等键窗口 | `RKDEV_LOADER_KEY`（rk3568 也是 `KEY_VOLUMEUP`） | 上面那步若因 VBUS 检测不过放弃，这里再兜一次 |
| Linux `adc-keys` | `KEY_VENDOR` | 不做任何动作，不会误触重启 / 关机 |

- U-Boot 侧 dts 写 `linux,code = <KEY_VOLUMEUP>`（`-over.dtsi` 的 `adc-keys`）。
- Linux 侧 `kernel-dts/` 写 `KEY_VENDOR`，两边各管各的，互不干扰。
- `rkweb_key_mode` 在 bd-one 上的默认值是 `loader`（`rk_board_late_init()` 里写的，
  env 里已有值就不覆盖）。想改回短按进网页：`setenv rkweb_key_mode web; saveenv`。
- 没按 RES 上电 → 正常走 rkweb（网页刷机）+ 交棒给盘上的系统。

需要 `CONFIG_USB_FUNCTION_ROCKUSB=y`（会 select `CMD_ROCKUSB`），否则 `rockusb`
和 `download` 两条命令都不存在，按键只会落到 `reboot_mode=recovery-key`。

## 给 Armbian / fnOS / iStoreOS / OpenWrt

`kernel-dts/rk3568-bendian-one.dts` 是主线内核风格的板级 dts，只引用主线
`rk3568.dtsi` 里有的 label，没有 `rk3568-ip.dtsi` / rknpu / rkvenc 这些 vendor
内核栈的东西，可以直接丢进：
`arch/arm64/boot/dts/rockchip/`，Makefile 里把 `rk3568-bendian-one.dtb` 加上。

里面写了这些这块板必须有的东西：

- 无 PMIC 的电源树：i2c0@0x1c 的 tcs4525 buck 给 `vdd_cpu`，`pwm4`/`pwm5` 做
  `vdd_gpu`/`vdd_logic` 的 pwm-regulator，受控电 `vcc5v0_usb`(gpio0 PC1)、
  `vcc3v3_pi6c_03`(gpio0 PC0)。
- gmac0 → RTL8367S：`fixed-link 1000M` + `rtl8365mb` 交换机节点（mdio0@0x1d，
  gpio0 PA3 复位 / PA4 中断），4 个 LAN 口在 `switch@1d` 下面自动生成。
  注意主线 `CONFIG_NET_DSA_RTL8365MB` 要开。
- gmac1 → RTL8211F（mdio1@1，gpio1 PB1 复位，`tx_delay 0x4f / rx_delay 0x10`）。
- 2× SATA（combphy0/1）、PCIe3x2 / PCIe2x1、USB2 host、HDMI（vp0→hdmi）、
  eMMC HS200、LED、gpio-fan（GPIO 开关型，接 cpu/gpu 热区 75°C 起转）。
- `sdmmc2` 保持 disabled —— 这块板没有 TF 卡槽。

## 和原厂 uboot dts 的关系

仓库里 `bd-one/` 放着两块板子的产物，别混用：

- `rk3568-bendian-one.dts`：**Linux** 侧 vendor dts，引了 `rk3568-ip.dtsi`（vendor 驱动栈），
  U-Boot 和主线内核都用不了；`kernel-dts/` 那份就是把它去掉 vendor 件之后的重写。
- `rk3568-bendian-one-uboot.dts`：从 Easepi 板抄来的 U-Boot dts，带 RK809 PMIC。
  **bd-one 没有 PMIC**，所以这里只借它的思路（固定电压 + 12V 输入），
  核压那几路（i2c0 buck、pwm4/pwm5）不搬过来 —— U-Boot 不碰，交给 Linux。

那份 `rk3568-bendian-one-uboot.dts` 里 `adc-keys` 用 `KEY_VOLUMEUP` + 9µV，
思路是对的（就是上面 Loader 键那条路），但阈值取了 9µV、PHY 用的是
`gmac1m1_*` 引脚组 —— 这块板是 m0 组，照抄会起不来网。

## 已知的取舍

1. **只用了 gmac1**。gmac0 接的是 RTL8367S 交换机，U-Boot 没有 DSA/交换机驱动，
   交换机现在多半还在复位态，所以 DHCP 走 gmac1（网口丝印上从 CPU 直连的那一路）。
   为了让 U-Boot 别浪费时间探测一个注定起不来的网口，gmac0 保持 disabled，
   也**不给它挂 `ethernet1` 别名**（给了 `eth_initialize()` 就会去 probe 它）。
   要让 4 个 LAN 口在 U-Boot 里也能用，得开 gmac0 的 fixed-link 并在
   `rk_board_late_init` 里把 `gpio0 RK_PA3`（交换机 reset）拉高，靠交换机的默认
   VLAN 桥接转发 —— 这条没在真机上验证过，留作后续。
2. **USB 只跑 USB2 高速**。`usb_host0_xhci` 的 USB3 pipe 和 `sata0` 共用 combphy0，
   两者不能同时用；板子 kernel dts 也把口限在 high-speed，所以 U-Boot 里把
   usb3-phy 去掉了，combphy0 留给 SATA。刷 U 盘不受影响，只是慢一点。
3. **没有 TF 卡槽**。原厂 kernel dts 里 `&sdmmc2 { status = "disabled"; }`，板子上
   也没有卡座，所以 U-Boot 和 `kernel-dts/` 都不开 sdmmc，刷机目标里也没有卡。
4. **HDMI 用 force-output + force-timing(1920x1080)**：不依赖 HPD/EDID，插不插屏
   都按 1080p 出图，大屏上能看到 IP 和进度。`rkweb_hdmi=0` 可以整个跳过点屏。
5. **RES 键在 U-Boot 里是 `KEY_VOLUMEUP`、Linux 里是 `KEY_VENDOR`**（见上面
   "RES 键"一节）。上电按住直接进 Loader；不按就正常进 rkweb / 交棒系统。

## 编译前必看

`work/rkbin/RKBOOT/RK3568MINIALL.ini` 的 `CODE471_OPTION/Path1` 是
`rk3568_ddr_1560MHz_v1.26.bin`，`board.conf` 的 `DDR_BIN` 必须跟它一致；
make.sh 用 ini 里的 `FlashBoot` 生成 loader，build.sh 只取 DDR bin + 本树 SPL 拼
idblock。核过一遍再编：

```sh
grep -n "Path1\|FlashBoot" work/rkbin/RKBOOT/RK3568MINIALL.ini
grep -n DDR_BIN board/rk3568/bd-one/board.conf
```

## 验证顺序（第一次上板建议这么走）

1. `./build.sh rk3568/bd-one`，确认 `out/bd-one-rkweb-16m.img` 是 16777216 字节。
2. maskrom 写 0x0（整包），串口 1500000 8N1 看 U-Boot 起来。
3. 看日志里这几行：
   - `rkweb: dram xxx MiB` —— 容量对得上板子（4 GB / 8 GB）
   - `rkweb: target mmc0 ...` —— eMMC 认到了
   - `rkweb: DT node rkdev-web` —— 板级节点读到了
   - `rkweb: display 1920x1080` —— HDMI 点起来了
   - `rkweb: link up, ip ...` —— DHCP 拿到了地址
4. 浏览器开那个地址，扫盘页面里应该能看到 eMMC / U 盘 / SATA / NVMe。
5. **RES 键**：断电，按住 RES 再上电，串口应出现
   `download key pressed... entering download mode...`（或 rkdev 的
   `rkweb: loader key pressed (mode=loader)` → `rockusb 0 mmc 0`），
   PC 上 `lsusb` 能看到 Rockchip 的 Loader 设备。松开再上电则回到第 3 步。
