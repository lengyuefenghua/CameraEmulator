# Tasks

> 设计基线：见 `change.md` 的协作卡与流程契约。

## 1. Tests

- [x] 1.1 在 `tests/unit/test_ipv4_udp_packet.cpp` 为 IPv4/UDP 解封装与封装添加 RED 测试，后果：错误报文被当作 GVCP/GVSP、校验和或端点错误导致 MVS 无图；seam：`Ipv4UdpPacketCodec` 的纯字节输入/输出。
- [x] 1.2 运行 `cmake --build --preset windows-debug --target camera_tests && .build\windows-debug\camera_tests.exe "[Ipv4UdpPacket]" --success`，确认 RED 因编解码器不存在而失败。
- [x] 1.3 在 `tests/integration/test_wintun_peer_loopback.cpp` 增加可跳过的 Windows 管理员集成测试，后果：Wintun peer 生命周期泄漏或 MVS 主机端与相机端报文无法互通；seam：`WintunPeer::start/receive/send/stop`。测试仅在管理员及 `wintun.dll` 可加载时执行，否则明确 skip。
- [x] 1.4 运行 `cmake --build --preset windows-debug --target camera_tests && .build\windows-debug\camera_tests.exe "[WintunPeer]" --success`，确认 RED 因 peer 尚未实现而失败或跳过前置环境检查。

## 2. Implementation

- [x] 2.1 新增 `src/protocol/ipv4_udp_packet.hpp/.cpp`，实现协作卡的 IPv4/UDP 字节边界：解析、校验、封装和最小 TCP 识别；拒绝 IPv6/分片/损坏报文。日志点：无；纯编解码器通过错误返回表达失败。关键注释说明网络字节序与校验和不变量。（blocked by 1.2）
- [x] 2.2 将编解码器接入 `CMakeLists.txt` 与 `tests/unit/test_ipv4_udp_packet.cpp`，运行 `cmake --build --preset windows-debug --target camera_tests && .build\windows-debug\camera_tests.exe "[Ipv4UdpPacket]" --success` 确认 GREEN。（blocked by 2.1）
- [x] 2.3 新增 `src/infra/win32/wintun_peer.hpp/.cpp`，动态加载 EXE 同级 `wintun.dll`、创建唯一命名适配器、用 IP Helper 配置主机端 IPv4 与仅指向相机端的 /32 路由、启动 Wintun 会话并提供收发 IPv4 入口；停止时按反序删除路由、地址、会话和本次创建的适配器。日志点：创建/地址/路由/会话/销毁 INFO，失败 ERROR，非目标或损坏隧道报文限流 WARN，含相机标识、适配器名和系统错误。关键注释说明 Wintun L3 方向和资源所有权。（blocked by 2.2）
- [x] 2.4 将 `wintun.dll` 部署规则、`WintunPeer` 和管理员条件集成测试接入 `CMakeLists.txt`，运行 `cmake --build --preset windows-debug --target camera_tests && .build\windows-debug\camera_tests.exe "[WintunPeer]" --success` 确认 GREEN 或受控 skip。（blocked by 1.4、2.3）
- [x] 2.5 修改 `src/engine/camera_instance.hpp/.cpp` 与 `src/engine/stream_controller.hpp/.cpp`，把协作卡上的 GVCP/GVSP 出入站从直连 Winsock 改为 `WintunPeer` IPv4/UDP；保留 `[有]` GVCP/GVSP 编解码与 RegisterMap。日志点：协议处理 ERROR 含相机端/主机端/协议错误，非目标报文 WARN 限流。（blocked by 2.4）
- [x] 2.6 在 `tests/unit/test_tunnel_tcp.cpp` 为纯 TCP 会话状态机添加 RED/GREEN 测试，后果：错误握手/确认/关闭使 MVS 无法读取 XML；seam：`TunnelHttpServer::receive/send_due` 的 TCP 段输入/IPv4 段输出。新增 `src/infra/tunnel_http_server.hpp/.cpp`，实现 SYN/SYN-ACK/ACK、HTTP GET、响应确认、FIN/ACK 与超时重传，并修改 `src/engine/camera_instance.hpp/.cpp` 接线。日志点：XML TCP 会话失败 ERROR，非支持请求 WARN。（blocked by 2.5）
- [x] 2.7 修改 `src/engine/engine_facade.hpp/.cpp`、`src/app/qt/main_window.hpp/.cpp` 和打包脚本：启动入口传递 peer 生命周期状态，GUI 显示适配器名、主机端/相机端地址和创建/销毁错误，EXE 请求管理员权限且部署 `wintun.dll`。日志点：切换/权限/启动/停止 INFO 或 ERROR，含配置与适配器标识；无 GUI 自动化，用户目视验收。（blocked by 2.5、2.6）
- [x] 2.8 迁移 `tests/integration/test_stream_loopback.cpp` 与 `tests/integration/test_gvcp_acquisition.cpp` 的既有端到端 seam：使用互不冲突的 `198.18.x.2/24` 相机端，启动后以 `EngineFacade::peer_status()` 提供的主机端地址绑定客户端并向相机端收发；非管理员或 EXE 同级 `wintun.dll` 不可加载时明确 skip。同步 `tests/integration/test_wintun_peer_loopback.cpp` 的 DLL 前置 skip 与 `CMakeLists.txt` 的 `camera_tests.exe` 同级 DLL 部署。后果：错误回退到既有 loopback 接口或 Wintun 不可用时把环境前置误报为协议失败；seam：`EngineFacade::start/peer_status` 和 Windows 主机端 IPv4。日志点：无；测试不验证日志。（blocked by 2.7）
- [x] 2.9 运行 `cmake --build --preset windows-debug --target camera_emulator camera_tests && ctest --preset windows-debug --output-on-failure`，确认非管理员环境自动测试通过且 Wintun 集成测试受控 skip。（blocked by 2.8）
- [x] 2.10 在 `tests/unit/test_camera_profile_catalog.cpp` 为 `CameraProfileCatalog::scan` 添加 RED：builtin-gradient-grid 档案在空 imagePath 下可启动、未知 imageSource 不可启动；后果：默认档案不可用或未知来源被静默接受；seam：配置目录扫描结果。（blocked by 2.9）
- [x] 2.11 运行 `cmake --build --preset windows-debug --target camera_tests && .build\windows-debug\camera_tests.exe "[CameraProfileCatalog]" --success`，确认 RED 因 imageSource 尚未被解析和校验而失败。（blocked by 2.10）
- [x] 2.12 在 `src/core/camera_model.hpp`、`src/core/validation.cpp`、`src/core/camera_profile_catalog.cpp` 与 `src/app/qt/main_window.cpp` 增加可选 `imageSource=builtin-gradient-grid` JSON 契约：内置来源允许空 imagePath，未知来源不可启动，缺省来源继续严格校验绝对 BMP 文件/目录；GUI 详情显示“内置测试图（灰度+网格）”，保存/载入保留 imageSource。（blocked by 2.11）
- [x] 2.13 运行 `cmake --build --preset windows-debug --target camera_tests && .build\windows-debug\camera_tests.exe "[CameraProfileCatalog]" --success`，确认配置档案 RED 测试 GREEN。（blocked by 2.12）
- [x] 2.14 在 `src/engine/stream_controller.cpp` 的既有预载入口为 builtin-gradient-grid 生成与配置宽高/像素格式一致的确定性灰度梯度网格帧，再复用既有 `image_`、GVSP 分包与 Wintun peer 发送；Mono8 写单通道、RGB8 复制灰度到三通道，尺寸或生成失败记录 ERROR 且不回退 BMP。无测试：实际输出唯一正确 seam 是管理员 Wintun 集成路径，现有非管理员环境只能受控 skip；由 2.16 人工 MVS 验收覆盖。日志点：内置帧尺寸或生成失败 ERROR，含相机标识、几何、像素格式。（blocked by 2.13）
- [x] 2.15 新增 `virtual-cameras/default-area-camera.json`（198.18.30.2/24、HTTP 80、GVSP 18101、640×480）与 `virtual-cameras/default-line-camera.json`（198.18.31.2/24、HTTP 80、GVSP 18201、2048×256），均使用 builtin-gradient-grid；修改 `CMakeLists.txt` 和 `tools/build.ps1`，将它们部署至 Debug、Release 与 package 的 EXE 同级 virtual-cameras，且不在运行时覆盖用户档案。无测试：构建部署规则；通过构建输出与 `CameraProfileCatalog::scan` 验证。（blocked by 2.13、2.14）
- [x] 2.16 运行 `cmake --build --preset windows-debug --target camera_emulator camera_tests && ctest --preset windows-debug --output-on-failure`，确认自动测试通过且 Wintun 集成测试在非管理员环境受控 skip。（blocked by 2.15）
- [x] 2.17 在 `src/infra/win32/wintun_peer.cpp` 初始化静态主机端地址时声明 `IpDadStatePreferred`，保留现有 DAD 查询、失败 ERROR（查询状态与 DAD 状态）及反序清理。无测试：唯一正确 seam 是管理员 Wintun 地址生命周期，非管理员自动环境受控 skip；由 2.18 原始 GUI 启动步骤复验。日志点：地址状态失败 ERROR，含系统查询状态与 DAD 状态。（blocked by 2.16）
- [x] 2.18 在 `tests/unit/test_gvcp_dispatcher.cpp` 为 `GvcpDispatcher::dispatch` 添加 ReadMemory 跨 XML 末尾的 RED 测试；后果：MVS 按固定块读取时获得截断 XML 并在连接阶段失败；seam：有效 ReadMemory 命令的 ACK payload。（blocked by 2.17）
- [x] 2.19 运行 `cmake --build --preset windows-debug --target camera_tests && .build\windows-debug\camera_tests.exe "[GvcpDispatcher]" --success`，确认 RED 因跨边界请求回退为寄存器数据而失败。（blocked by 2.18）
- [x] 2.20 修改 `src/engine/gvcp_dispatcher.cpp`，使与 XML 内存范围相交的 ReadMemory 请求复制有效 XML 字节并零填充末尾，保持 ACK 中原始地址和请求长度；日志点：无，合法协议请求不记录日志。（blocked by 2.19）
- [x] 2.21 运行 `cmake --build --preset windows-debug --target camera_tests && .build\windows-debug\camera_tests.exe "[GvcpDispatcher]" --success`，确认跨 XML 末尾的 ReadMemory RED 测试 GREEN。（blocked by 2.20）
- [x] 2.22 在 `src/infra/logging.hpp/.cpp` 与 `src/app/qt/main.cpp` 将日志目录固定为 EXE 同级 logs，并新增 EXE 同级 camera-emulator.json 的原子日志级别读取/写入：无配置时 Debug=Trace、Release=Error；按本地日期写入并永久保留 camera-emulator-YYYY-MM-DD.log，目录或配置不可写时输出明确 ERROR。无测试：文件位置与启动配置由 2.24 构建输出检查和 2.25 人工重启验证。（blocked by 2.21）
- [x] 2.23 在 `src/app/qt/main_window.hpp/.cpp` 工具栏末尾增加 Trace/Debug/Info/Warn/Error 下拉；选择时通过 Logging 接口即时生效并保存 EXE 同级 camera-emulator.json。文字 UI 草图见 change.md；无 GUI 自动化，由 2.25 人工目视验证。（blocked by 2.22）
- [x] 2.24 在 `src/engine/camera_instance.cpp`、`src/engine/gvcp_dispatcher.cpp`、`src/engine/stream_controller.cpp` 增加持久协议摘要：Trace 逐包摘要，Debug 限流 GVCP/XML/GVSP 摘要，采集启停与流目的配置 INFO；不记录图像像素、完整 XML 或协议负载，非目标报文保持限流 WARN。无测试：日志文案不做断言；由 2.25 MVS 动作和文件日志人工验证。（blocked by 2.23）
- [x] 2.25 [人工] 以管理员运行 Debug 或打包版：确认 EXE 同级 logs/camera-emulator-YYYY-MM-DD.log 与 camera-emulator.json，工具栏日志级别默认值（Debug=Trace、Release=Error）和重启持久化；启动内置面阵与内置线阵档案，在 MVS 发现、读取 XML、连接、连续取图，辨认灰度梯度与网格；确认文件日志可识别流目的、采集启停和 GVSP 发送摘要；停止后确认适配器消失。不做 GUI 自动化或截图。（blocked by 2.17、2.21、2.24）

## 3. Review

- [x] 3.1 加载 `review-change` 审查本变更 diff（Spec、契约、Standards 三轴），修复 Critical/Important。
- [x] 3.2 运行最终验证：`pwsh -NoProfile -File tools\build.ps1 package`、`ctest --preset windows-debug --output-on-failure` 和 `pwsh -NoProfile -File tools\build.ps1 xml-test`。

## 4. Self-review

- [x] 4.1 自审：逐条对照需求卡验收标准、协作卡节点、流程契约、`specs/**/spec.md` 与本任务清单，确认完整实现、无遗漏；有缺口先修复再重审。

## 5. Commit

- [x] 5.1 [人工] 人工验收通过且用户明确许可后，仅提交本变更相关文件：`git add -- <相关文件> && git commit -m "feat(wintun-peer): 接入专属虚拟相机网络端点"`；不 push。

## 6. 实机联调补充（2026-11-15）

- [x] 6.1 Discovery ACK 保持 aravis 布局（IP 0x24 / 厂商 0x48 / 名称 0xE8），XML URL 采用 `Local:///…;2000;size` 并支持 512 字节分块读取。
- [x] 6.2 支持 GenTL 多寄存器读（0x80 + N×4 地址，按序返回值）。
- [x] 6.3 包大小协商：越界写返回 `InvalidParameter`，写入按低 30 位解释并按 576..9000 限幅发送。
- [x] 6.4 XML 新增只读 `PayloadSize`，随 Width/Height 更新。
- [x] 6.5 Wintun 适配器 MTU 固定 1500。
- [x] 6.6 Wintun 收发拆分独立互斥锁，消除 100ms 等待导致的低帧率。
- [x] 6.7 相机启动添加、停止移除本程序入站 UDP 放行规则（GVSP 需要）。
- [x] 6.8 新增 `tools/inomv_sdk_probe.cpp` 与计划任务 `CameraEmulatorProbe`，用 INOVISION SDK 自动化验证 发现→打开→开流→取帧。
- [x] 6.9 [人工] 用 `dist/camera_emulator` 在 INOMV 界面完成 发现/连接/连续取图 目视验收。

## 7. 寄存器设计与互操作修正（2026-11-15，第二轮）

- [x] 7.1 新增 `src/core/register_addresses.hpp` 单一地址表；厂商特性寄存器统一迁到 `0x00010000` 起，避开 Bootstrap 与 XML URL 窗口（此前 `TriggerMode 0x300` 落在 XML URL0 窗口，导致写入后读回 0）。
- [x] 7.2 `TriggerSelector` 与 `TriggerMode` 拆分到独立地址（0x1001C / 0x10018），不再共用寄存器。
- [x] 7.3 生成器按地址去重：同一地址只输出一个寄存器节点，多个特性复用同一 `pValue`（修复 `0x944` 双节点）。
- [x] 7.4 新增契约测试 `tests/unit/test_register_map_contract.cpp`：地址唯一、`pValue` 必须存在、不得落入 XML URL 窗口；另加 WriteMem 写后读回回归测试。
- [x] 7.5 支持 GVCP WriteMem 写特性寄存器（INOMV 用该通道写采集模式/触发模式）。
- [x] 7.6 `AcquisitionMode` 枚举值改为标准 0/1/2；单帧采集发完一帧即停；`TriggerMode=On` 时按软触发逐帧出图。
- [x] 7.7 GVSP trailer 的 data0 写入帧高（Dahua/INOVANCE GenTL 由此取帧高，此前显示 `640*0` 黑图）。
- [x] 7.8 文档：新增 `docs/reference/register-map.md`（Bootstrap 标准表 + 厂商特性表 + 写入通道说明）。
- [x] 7.9 验证：非提权 `ctest` 28 项全过；XML 通过 XSD 与契约校验；提权 SDK 探针取帧 640×480。
- [x] 7.10 触发模式下保持流处于待触发状态（SingleFrame+On 不再首帧后停流），每次 `TriggerSoftware` 出一帧，直至 `AcquisitionStop`。
- [x] 7.11 [人工] INOMV 界面验收：触发模式可保持、软触发逐帧、单帧只出一帧、连续正常。

## 8. 标准节点补全（阶段 P1：UserSet）

- [x] 8.1 新增 `UserSetSelector` / `UserSetDefault` / `UserSetSave` / `UserSetLoad` 节点（地址 0x10048–0x10054）。
- [x] 8.2 参数集持久化：EXE 同级 `virtual-cameras/<id>.userset.json`，原子写入；启动恢复、Save/Load 命令生效。
- [x] 8.3 持久化字段：Width/Height/PixelFormat/AcquisitionMode/TriggerMode/TriggerSource/TriggerActivation/SCPS/SCPD。
- [x] 8.4 回归测试：快照→恢复往返、损坏参数集被拒绝；XML 节点出现并通过 XSD/契约校验。
- [x] 8.5 参数集只覆盖所有可写特性（自动排除命令与会话级参数），并撤销“停止时自动保存”——仅在 Execute UserSetSave 时落盘。
- [x] 8.6 [人工] INOMV 验收：改参数 → Execute UserSetSave → 停止相机 → 启动 → 连接，参数与 UserSetSelector 均保持。
## 9. 图像源模式与参数保护（2026-11-15）

- [x] 9.1 内置图案：`gradient` / `checkerboard` / `colorbars`，`builtinColor` 控制彩色；输出映射到 Mono8/RGB8/Bayer。
- [x] 9.2 本地图：BMP/PNG/JPG（WIC 解码），`imageCache=true` 启动预载、`false` 逐帧读取；目录预载上限 512MB。
- [x] 9.3 RoI 裁剪：按 OffsetX/Y 与 Width/Height 从传感器图裁剪后再发送。
- [x] 9.4 传感器尺寸：本地图取图像头尺寸（WIC），内置图取配置几何。
- [x] 9.5 参数保护：Width/Height/Offset 与传感器联动，XML Max 随传感器输出，越界写入拒绝。
- [x] 9.6 Bayer：支持 BayerGR8/RG8/GB8/BG8，按马赛克位置生成或从彩色图转换。
- [x] 9.7 测试：32 项全过（含内置图案/缓存配置解析、RoI 越界回归）。
- [x] 9.8 [人工] INOMV 验收：切换内置渐变/棋盘/彩条、彩色、本地 PNG/JPG、缓存开关与 RoI 设置。
## 10. TestPattern 运行时特性与图像源 GUI（2026-11-15）

- [x] 10.1 `TestPattern` 扩展为 Off/Gradient/Checkerboard/ColorBars，新增 `TestPatternColorMode`；均 RW 并纳入 UserSet。
- [x] 10.2 流发送每帧按 `TestPattern` 生成图案（Off 时回落到档案图像源），图案生成抽到 `engine/pattern_generator`。
- [x] 10.3 GUI 编辑对话框：图像源类型（内置/文件/目录）、图案、彩色、目录选择、缓存开关、BMP/PNG/JPG 与 Bayer 格式。
- [x] 10.4 随包新增 `default-checkerboard-camera.json`、`default-colorbars-camera.json`，CMake 与打包脚本部署。
- [x] 10.5 测试：图案生成 4 项 + 契约/目录共 36 项全过；XML 含 TestPattern 枚举并通过 XSD/契约校验。
- [x] 10.6 [人工] INOMV 切换 TestPattern 三态与彩色开关；GUI 选择目录/PNG/JPG/缓存并启动。

## 11. 本地图整幅输出的收尾修复（2026-11-15）

- [x] 11.1 `adopt_image_geometry`：本地单文件/目录源启动时同时设定 SensorWidth/Height 与 Width/Height，整幅送出，不再只裁左上角。
- [x] 11.2 参数集恢复后重新套用图像几何，遗留的 Width=640/Height=480 不会把画面裁回去。
- [x] 11.3 默认档案改为“目标缺失才复制”（`tools/deploy_default_profiles.cmake`），构建与打包不再覆盖用户档案。
- [x] 11.4 验证器放开 BayerGR8/RG8/GB8/BG8（XML 枚举已支持）。
- [x] 11.5 [人工] INOMV 用 `G:\图库\硬链接源图片\原图.png` 档案确认整幅 3276×1200 输出，且重启模拟器后仍是整幅。
- [x] 11.6 自动化验证：探针以 `CAMERA_EMULATOR_PROBE_IMAGE` 指向中文 PNG，收到 `size=3931200 geometry=3276x1200`，`probe exit=0`；旧参数集 Width=640 被正确覆盖。
- [x] 11.7 [人工] GUI 选中文路径档案启动，INOMV 目视确认整幅原图。
- [x] 11.8 帧率特性语义修正：`AcquisitionFrameRate` 改为 fps 整数（1–240），写入同步 `config_.frameRate`；单测覆盖「写 30 生效、写 0 拒绝」。
- [x] 11.9 GUI 编辑对话框补齐全部可编辑 JSON 字段（version / manufacturerInfo / subnetMask / gateway / frameRate / packetSize / packetDelay / heartbeatTimeoutMs），按「设备 / 网络 / 图像 / 传输」分组。
- [x] 11.10 图像源联动：文件/目录源时宽高置灰显示「跟随图像」，图案与路径控件互相置灰。
- [x] 11.11 [人工] GUI 目视验收：分组表单、宽高置灰切换、帧率改动后 INOMV 帧率随之变化。
## 12. 实现后审查修复（2026-11-15）

- [x] 12.1 内置图案 + 关闭内存缓存不再在循环里误走「逐帧读文件」分支（分支按 `imagePath` 是否存在判定）。
- [x] 12.2 TestPattern 从非 Off 切回 Off 时重建档案图像源，不再继续发上一个图案。
- [x] 12.3 图案按 key 缓存（图案/彩色/像素格式/几何），整幅大图不再每帧重算。
- [x] 12.4 参数集恢复改为两趟（先几何与其它特性、最后写 Offset），并先归零 Offset；新增回归测试。
- [x] 12.5 Offset 的 XML 上限改为「传感器减当前 RoI」，写入检查按当前 RoI 动态判定，不再与 XML 声明冲突。
- [x] 12.6 `example-camera.json` 不再被 CMake/打包无条件覆盖，统一走「目标缺失才复制」。
- [x] 12.7 图案生成失败日志补像素格式；图像几何回写失败记 WARN。
- [x] 12.8 文档回写：`docs/reference/register-map.md` 帧率语义与 Offset 上限；change.md 补编辑对话框 UI 草图与协作卡 RegisterMap 改动。
- [x] 12.9 复审阻塞修复：Offset/RoI 判定改为减法式，消除 `value + width` 的 uint32 回绕（写检查与发送循环各一处），新增溢出回归测试。
- [x] 12.10 复审阻塞修复：`load_source_frame()` 失效图案缓存，Gradient → Off → Gradient 会重画。
- [x] 12.11 `restore_userset` 改为「先全部解析再写入」，解析失败不改动任何寄存器。
- [x] 12.12 复核证据：`ctest` 42 项全过；XML XSD/契约校验通过；提权探针取帧 `size=3931200 geometry=3276x1200`、`probe exit=0`。
