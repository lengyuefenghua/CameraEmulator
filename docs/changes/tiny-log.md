# Tiny 变更记录

> 三行式：标题（日期 + 摘要）、改动、验证。最新在下。

## 2026-11-14 厂商标识改为 INOVANCE

改动：`src/core/camera_model.hpp` 默认 `vendor`/`manufacturerInfo` 与 `virtual-cameras/{default-area-camera,default-line-camera,example-camera}.json` 改为 `INOVANCE`；model、serial、IP、几何不变，GenICam XML 的 `VendorName` 与寄存器 0x48/0xa8 随配置输出。
验证：Debug 全量构建通过；`camera_xml_dump` 生成的 XML 含 `VendorName="INOVANCE"`；`.build/windows-debug/virtual-cameras/*.json` 已部署新值；`ctest --preset windows-debug` 25 项通过（4 项 Wintun 集成测试按前置条件 skip）。INOMV 实机发现/连接由用户目视验收。

## 2026-11-15 修复 INOMV/MVS 打开与取图（协议 + 平台）

改动：`GvcpDispatcher` 支持 GenTL 多寄存器读、包大小协商（越界写返回 InvalidParameter、高位标志按低 30 位解释）、XML URL 改 `Local:///…;2000;size`、Trace 全量报文；`RegisterMap` 新增 `PayloadSize` 节点、包大小写入口径统一；`StreamController` 包大小限幅并按实际值发送；`WintunPeer` 适配器 MTU 固定 1500、收发拆分为独立互斥锁；新增 `infra/win32/firewall_rule.*` 在启动时放行入站 UDP（GVSP）并在停止时移除；`tools/inomv_sdk_probe.cpp` 与计划任务 `CameraEmulatorProbe` 用于无界面端到端验证。
验证：提权探针通过 INOVISION SDK 完成 发现 → 打开 → 开流 → 取帧（`frame id=1`, 307200 字节/640×480）；非提权 `ctest` 26 项全过；`tools/build.ps1 package` 生成 Release 包（`dist/camera_emulator`，含 `wintun.dll` 与三个 INOVANCE 档案）。INOMV 界面目视验收待用户执行。

