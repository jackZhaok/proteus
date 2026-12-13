# 宠物饮水缺水提醒

基于 AT89C51 与 ADC0804 的宠物饮水水位提醒仿真，提供 Proteus 工程、Keil 5 源码和预编译 HEX。

## 主要器件与接线

- AT89C51，时钟 11.0592 MHz。
- ADC0804 的 8 位数据总线接 P0；`/WR` 接 P3.5，`/RD` 接 P3.6，`/INTR` 接 P3.7。
- LCD1602：RS 接 P2.0，E 接 P2.1，数据高四位接 P2.4～P2.7。
- 缺水 LED 为 P2.2 低电平有效，蜂鸣器为 P2.3 低电平有效。

## 功能说明

程序读取 ADC0804 的水位采样值，并用上下两个阈值形成迟滞：采样值低于 51 时进入缺水状态，达到 64 时恢复正常，中间区间保持当前状态。LCD1602 显示 `LOW WATER`、`WATER OK` 或 `ADC ERROR`；缺水时点亮 LED 并驱动蜂鸣器。ADC 转换超时则显示错误，报警输出关闭。

## 打开与使用

1. 使用 Proteus 8.17 打开 `仿真/宠物饮水缺水提醒.pdsprj`。
2. 若 Proteus 未加载程序，将 U1 的 Program File 指向同目录的 `water-alarm.hex`。
3. 调整 ADC0804 输入，观察水位状态切换、迟滞恢复、LCD 和报警输出。

Keil 工程入口：`Keil5代码/WaterAlarm.uvproj`，包含 `main.c` 与 `STARTUP.A51`。

## 仿真与验证

封面为 Proteus 8.17 的实际仿真截图，LCD 显示 `PET WATER LEVEL` 和 `WATER OK`。已确认工程可以启动并显示正常水位；低水位阈值和报警输出尚未逐项验证。工程文件要求 Proteus 8.17 或更高版本。

## 项目来源

用户提供的宠物饮水缺水提醒工程。
