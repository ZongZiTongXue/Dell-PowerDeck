<div align="center">

# ⚡ Dell PowerDeck

**戴尔服务器电源控制系统** · ESP32-C3 · 六层控制板 · 0.96 英寸 OLED

[🌐 项目官网](https://Dell.PowerDeck.DIY.Zztxa.Top)　[📦 正式版固件](https://github.com/ZongZiTongXue/Dell-PowerDeck/releases/latest)　[📖 使用指南](docs/guide.md)　[📝 更新日志](CHANGELOG.md)

</div>

[![Dell PowerDeck 六层控制板带载实拍，OLED 显示输出 100.1 W、12.25 V、8.17 A](docs/assets/cover.jpg)](docs/assets/powerdeck-board-overview.jpg)

<div align="center"><sub>📷 D495E-S1 带载实拍　·　12.25 V × 8.17 A　·　屏显 100.1 W　·　点击照片查看原图</sub></div>

PowerDeck 把服务器电源的输入、输出和散热状态放到一块小屏上。桌边用一颗按键翻页、换风格、开关输出，拿起手机就能查看功率曲线、调风扇、设定时任务。控制台由 ESP32-C3 直接提供，连上设备热点就能用。

| 🔌 输入与输出 | 🪟 POWER.EXE | ⚠️ 交流输入异常 |
| :---: | :---: | :---: |
| [![左右分栏实拍](docs/assets/split.jpg)](docs/assets/powerdeck-ui-input-output.jpg) | [![复古窗口实拍](docs/assets/window.jpg)](docs/assets/powerdeck-ui-power-exe.jpg) | [![E003 报警实拍](docs/assets/alert.jpg)](docs/assets/powerdeck-ui-ac-warning.jpg) |
| 一眼对照两侧电压、电流和功率 | 复古窗口里的实时仪表 | 优先显示故障代码与处理提示 |

## 🎛️ 从桌面到手机

<table>
<tr><td width="50%"><h3>⚡ 电源与能效</h3>查看输入输出、负载率、效率和峰值。累计输出可轮换显示 Wh、Ah 和度数，关闭网页后设备仍会记录最近的功率趋势。悬停或轻触<a href="docs/previews/trend-hover.png">折线图</a>可查看该时刻的两路功率。</td><td width="50%"><h3>🌡️ 风扇与温控</h3>交给电源自动调速、指定固定比例，或上下拖动十个温控点。在同一页对照温度、目标比例和实际 RPM。</td></tr>
<tr><td><h3>⏱️ 自动任务</h3>用倒计时、每周计划或持续满足的条件关机。还可按电压、电流、功率、电量、负载率、效率、转速或温度联动风扇。</td><td><h3>🛡️ 保护与诊断</h3>查看 AC_OK、PWR_OK、PMBus 原始读数和故障原因。告警与动作各保留最近 50 条，可分别清空或导出 CSV。</td></tr>
<tr><td><h3>📶 本地联网</h3>最多记住五组 2.4 GHz Wi-Fi，优先尝试强信号网络。支持热点配网、后台密码、北京时间校准和网页 OTA。</td><td><h3>📟 屏幕与按键</h3>六种风格、十二个页面。可以调整显示顺序、按键映射和亮度，分别设置待机与输出时的屏保。</td></tr>
</table>

![网页后台电源总览，演示数据](docs/previews/overview-1440.png)

<div align="center">

[📱 手机界面](docs/previews/overview-390.png) · [温控曲线](docs/previews/cooling-1440.png) · [芯片温度联动](docs/previews/chip-rule.png) · [屏保设置](docs/previews/idle-preview.png) · [故障详情](docs/previews/fault-sample.png) · [动作日志](docs/previews/journal.png)

</div>

## 🕹️ 128 × 64 像素的小桌面

单击下一页，双击上一页，三击换风格，长按 2 秒开关输出。屏保时按一下只唤醒。下方为固件绘图预览，网页截图使用演示数据。

| 六种风格与十二页仪表 | 预警、故障与恢复 |
| :---: | :---: |
| [![OLED 六种显示风格](docs/previews/oled-pages.png)](docs/previews/oled-pages.png) | [![分级告警和恢复倒计时](docs/previews/alarms.png)](docs/previews/alarms.png) |

<table>
<tr><td width="40%"><img src="docs/previews/alarm-dot.gif" alt="OLED 多项故障轮播" width="100%"></td><td><h3>🔎 关断前，功率到了多少？</h3>在<a href="docs/previews/curve-alerts.png">功率曲线</a>看最近 60 秒的输出变化。发生故障后，在网页里点开<a href="docs/previews/fault-sample.png">历史记录</a>，对照触发时读数和前两秒内的采样峰值。多条告警在小屏上每 3 秒轮换，<a href="docs/previews/multi-alert.png">网页会同时列出</a>。</td></tr>
<tr><td width="40%"><img src="docs/previews/roam.gif" alt="月薪喵半屏漫游" width="100%"></td><td><h3>🐾 待机时，让月薪喵来值班</h3>小猫可以原尺寸播放，也能缩小后在黄蓝两区漫游。默认待机 30 秒或输出 1 分钟无操作后，小猫和颜文字在屏幕边缘接力，碰边就换班，九张表情轮流上场。<br><br><a href="docs/previews/sleep.gif">看睡脸动画</a> · <a href="docs/previews/pixel-pages.png">看英文像素主题</a></td></tr>
</table>

## 🧰 连接和启动

> [!IMPORTANT]
> **首次上电请断开敏感负载。** 默认上电保持待机。若面板持续供电且运行时 AC 短暂中断，出厂设置会在交流恢复稳定 10 秒并通过检查后尝试恢复输出。连接负载前请核对上电策略、自动恢复和定时任务。
>
> 参考机型为 **D495E-S1**。换用 750 W、1100 W 等电源时，请先核对接口、电平、启动时序和 PMBus 行为。额定功率只用于显示和计算负载率。识别到瓦数不代表整机兼容。

1. **核对硬件**　参考板 SDA 接 GPIO3，SCL 接 GPIO4，BOOT 接 GPIO9。先查看[引脚定义](main/board.h)与[电源适配](docs/guide.md#适配其他电源)。
2. **安装固件**　首次烧录按[烧录与升级](docs/guide.md#烧录与升级)操作。分区相同的设备先关闭输出、断开敏感负载，再到「系统升级」上传下载的版本固件，例如 `Dell-PowerDeck-v3.6.8.bin`。
3. **打开控制台**　连接默认热点 `型号_MAC后四位`（例如 `D495E-S1_20EA`），未自动弹出时访问 `http://192.168.4.1/`。在可信网络中设置热点与后台密码。选择 Wi-Fi 后可仅保存或立即连接，切换时无需重启，新地址见 OLED 网络页。需要临时热点时，在 Loading 期间单击 BOOT。

[📋 上板验收](docs/上板验收.md) · [🔍 故障与测量](docs/故障与测量.md) · [🛠️ 编译与测试](docs/guide.md#开发与验证) · [🐞 反馈问题](https://github.com/ZongZiTongXue/Dell-PowerDeck/issues)

## 许可证与项目资料

Copyright © 2026 粽子同学（ZongZiTongXue） · [Dell PowerDeck](https://Dell.PowerDeck.DIY.Zztxa.Top)

自 **v2.2.4** 起，PowerDeck 自有固件、内嵌网页及配套工具按 [GNU GPL 第 3 版（GPL-3.0-only）](LICENSE) 发布。此前版本的授权请查看相应版本的许可证。

> 💡 作者建议将本项目用于个人制作、学习和交流，**不推荐商用**。这项建议不构成额外的许可限制。GPLv3 允许商业使用和收费分发。分发固件时，请依照协议提供对应源码、保留版权及许可声明，分发修改版时请注明变更，并按 GPLv3 的要求授权。

PMBus 数据格式和 Dell 电压换算参考了 [Tomosawa/MYNOVA-SmartPower](https://github.com/Tomosawa/MYNOVA-SmartPower)。第三方组件和字体保留各自许可，详见 [u8g2](components/u8g2/clib/u8g2.h) 和 [cJSON](main/cjson/LICENSE)。

🐾 月薪喵的 30 帧点阵来自 [南柯kbr 的 stm32-oled-yuexinmao](https://github.com/hdj37534-web/stm32-oled-yuexinmao/blob/main/hardware/OLED_Data.c)，保留[原 MIT 许可](main/salary_cat.LICENSE)。网页动画由固件绘制结果生成。

当前控制板为六层 PCB。嘉立创开源广场页面尚未发布，正式上架后补充链接。仓库目前以固件、网页和 OLED 预览及实拍图为主。

请勿提交 Wi-Fi 密码、设备后台密码、私钥或访问令牌。个人 sdkconfig 和编译产物不纳入版本管理。

## ⭐ 星标历史

如果这个项目对你有帮助，欢迎点亮右上角的 Star。下面的图表会展示仓库获得星标的历史趋势。

<div align="center">
<a href="https://star-history.com/#ZongZiTongXue/Dell-PowerDeck&Date">
<img src="https://api.star-history.com/svg?repos=ZongZiTongXue/Dell-PowerDeck&type=Date" alt="Dell PowerDeck GitHub 星标历史" width="720">
</a>
</div>
