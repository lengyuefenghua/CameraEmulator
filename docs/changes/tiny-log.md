# Tiny 变更记录

> 三行式：标题（日期 + 摘要）、改动、验证。最新在下。

## 2026-11-14 厂商标识改为 INOVANCE

改动：`src/core/camera_model.hpp` 默认 `vendor`/`manufacturerInfo` 与 `virtual-cameras/{default-area-camera,default-line-camera,example-camera}.json` 改为 `INOVANCE`；model、serial、IP、几何不变，GenICam XML 的 `VendorName` 与寄存器 0x48/0xa8 随配置输出。
验证：Debug 全量构建通过；`camera_xml_dump` 生成的 XML 含 `VendorName="INOVANCE"`；`.build/windows-debug/virtual-cameras/*.json` 已部署新值；`ctest --preset windows-debug` 25 项通过（4 项 Wintun 集成测试按前置条件 skip）。INOMV 实机发现/连接由用户目视验收。

## 2026-11-15 修复 INOMV/MVS 打开与取图（协议 + 平台）

改动：`GvcpDispatcher` 支持 GenTL 多寄存器读、包大小协商（越界写返回 InvalidParameter、高位标志按低 30 位解释）、XML URL 改 `Local:///…;2000;size`、Trace 全量报文；`RegisterMap` 新增 `PayloadSize` 节点、包大小写入口径统一；`StreamController` 包大小限幅并按实际值发送；`WintunPeer` 适配器 MTU 固定 1500、收发拆分为独立互斥锁；新增 `infra/win32/firewall_rule.*` 在启动时放行入站 UDP（GVSP）并在停止时移除；`tools/inomv_sdk_probe.cpp` 与计划任务 `CameraEmulatorProbe` 用于无界面端到端验证。
验证：提权探针通过 INOVISION SDK 完成 发现 → 打开 → 开流 → 取帧（`frame id=1`, 307200 字节/640×480）；非提权 `ctest` 26 项全过；`tools/build.ps1 package` 生成 Release 包（`dist/camera_emulator`，含 `wintun.dll` 与三个 INOVANCE 档案）。INOMV 界面目视验收待用户执行。


## 2026-11-17 打包精简
改动：`tools/build.ps1` 的 package 步骤在 windeployqt 之后删除本程序用不到的 Qt 组件（opengl32sw、vc_redist、dxcompiler/dxil/d3dcompiler_47、Qt6Network 与 tls/networkinformation、Qt6Svg 与 svg 图片/图标插件、qjpeg/qgif/qico、qtuiotouch），并输出包体积。
验证：`powershell -File tools\build.ps1 package` 成功，包体积 106 MB → 26 MB；提权启动 dist 版 5 秒存活无缺 DLL 崩溃。

## 2026-11-17 可执行文件改名与 zip 打包
改动：`CMakeLists.txt` 增加 `OUTPUT_NAME CameraEmulator` 并把 `app.rc`（`logo.ico`）编入资源；`tools/build.ps1` 的 package 步骤改用 `CameraEmulator.exe`、删除暂存目录并输出 `dist/CameraEmulator-<version>-win-x64.zip`；`tools/smoke_dist.ps1` 改为解压 zip 后冒烟；README 同步新路径。
验证：`tools\build.ps1 package` 成功（包 26 MB、zip 11.2 MB、dist 下只剩 zip）；Debug/Release 均产出 `CameraEmulator.exe`，`ExtractAssociatedIcon` 取到 32×32 图标；提权解压启动 5 秒存活（`alive=True`）。

## 2026-11-17 GitHub 发布准备
改动：`.gitignore` 重写（构建/IDE/运行时/中间文件）；新增 `.github/workflows/release.yml`（tag 与手动触发，Debug 全量构建 + ctest 通过后才打包，tag 时发布 Release 资产、手动时上传 artifact）；`tools/build.ps1` 支持用 `CAMERA_QT_ROOT` / `CAMERA_VCVARS` / `CAMERA_CMAKE` / `CAMERA_NINJA` / `CAMERA_MSVC_REDIST` 覆盖本机路径，并给 preset 补 `CMAKE_PREFIX_PATH`；修复 `tools/camera_service_smoke.cpp` 的旧日志签名与 `camera_udp_transport` 链接；删除未使用且已丢失的 `light.qss` 空目录；清理 `.build`（2.9 GB）、dist 解压副本与空目录。
验证：`build.ps1 test` 46/46 通过（5 项 Wintun 集成测试按非提权跳过）；`build.ps1 package` 产出 26 MB 目录、11.2 MB zip；解压后启动 5 秒存活。

## 2026-11-17 移除本地 assets 与参考源码依赖
改动：删除 `assets/test-image.bmp`、`tools/fetch-reference.ps1` 与本地 `.reference`；新增 `tests/support/test_bitmap.hpp`，单元/集成测试运行时生成并自动清理 BMP；只保留 XML 校验所需的 `tests/fixtures/genicam/GenApiSchema_Version_1_1.xsd`（含原始 EMVA notice），`xml-test` 离线使用它。
验证：Debug 全量 `ctest` 46/46 通过（5 项 Wintun 集成测试按非提权条件 skip）；`tools/build.ps1 xml-test` XSD 与 contract 校验通过。

## 2026-11-17 去除 assets 与 Aravis 下载依赖
改动：删除 `assets/test-image.bmp`、`tools/fetch-reference.ps1` 和本地 `.reference`；测试通过 `tests/support/test_bitmap.hpp` 运行时生成临时 BMP 并自动清理；仅保留 XML 校验需要的 `tests/fixtures/genicam/GenApiSchema_Version_1_1.xsd`，`xml-test` 离线使用，不再下载参考源码。
验证：Debug `ctest` 46/46 通过（5 项 Wintun 集成测试按非提权条件 skip）；`tools/build.ps1 xml-test` 的 XSD 与 contract 校验通过。

## 2026-11-20 源码包排除开发过程记录

- 改动：源码包只保留源码、构建输入与 README。新建 `.gitattributes`，排除 `AGENTS.md`、`CONTEXT.md`、`.github/`、`docs/`；README 保留。
- 验证：`git archive --worktree-attributes HEAD` 确认包内无 .github/、docs/、AGENTS.md 等开发记录；Path2Ico 源码包解压后 `dotnet build` 0 错误。
