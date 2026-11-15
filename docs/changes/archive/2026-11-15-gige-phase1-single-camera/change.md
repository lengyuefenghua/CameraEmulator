## 需求卡
目标：每次启动所选虚拟相机时，软件以 Wintun 创建一张专属 L3 虚拟适配器，使 MVS 主机端与相机端使用同网段的不同 IPv4 地址，并可发现、连接和连续取图；停止相机即销毁该适配器。

验收标准：
1. 点击“启动所选”后，程序请求所需管理员权限，创建仅属于当前相机的 Wintun 适配器，配置主机侧 IPv4，并在该适配器上运行相机端 IPv4。
2. MVS 使用该适配器发现相机、读取程序生成的兼容 GenICam XML、连接并连续取得完整图像；适配器有可观察的收发流量。
3. 同一时刻仅运行一台相机；切换所选档案时，旧流和旧适配器先停止并销毁，再创建并启动新相机的适配器。
4. 停止相机、退出程序或启动失败时，释放 Wintun 会话并删除本次创建的适配器；不会删除用户已有的适配器。
5. 适配器创建、主机地址配置、Wintun 收发、GVCP/GVSP 解析或销毁失败时，界面和日志给出相机标识、适配器名与系统错误；不静默回退到用户现有 WLAN/VPN/WireGuard 适配器。
6. 保持现有 EXE 同级 `virtual-cameras/*.json` 选择、绝对 BMP 源和目录循环播放；JSON 的相机 IP 表示隧道内远端相机地址，不要求该地址被 Windows 本机接口绑定。

非目标：复用或管理用户已有适配器、多相机同时运行、IPv6、二层以太网帧仿真、第三方厂商 XML、跨进程服务、Linux。

## 协作卡（类图形）
边界：单一提升权限的 Windows 进程；Windows IP 栈/MVS 是 Wintun 主机端，相机端仅在用户态 L3 peer 中存在。
图例：[增]=新增　[改]=修改　[有]=既有复用（不动）　──▶=调用方向

[改] Qt 主窗口（MainWindow）──启动所选──▶[改] 引擎门面（EngineFacade）──切换（CameraConfig）→成功/错误──▶[改] 相机实例（CameraInstance）
[改] 相机实例──创建/停止 peer──▶[增] Wintun peer（WintunPeer）──IPv4/UDP──▶[有] GVCP 分发器（GvcpDispatcher）
[改] 相机实例──兼容 XML──▶[增] 隧道 HTTP（TunnelHttpServer）──IPv4/TCP──▶ MVS
[改] 流发送器（StreamController）──GVSP UDP──▶[增] Wintun peer──IPv4──▶ MVS
[增] Wintun peer──适配器 LUID/主机地址/相机端 /32 路由──▶ Windows IP Helper / Wintun.dll

共享接口：引擎门面 `切换相机（CameraConfig）→成功/错误` 是 GUI 唯一启动入口；Wintun peer `启动（相机配置）→主机端地址/错误` 是相机网络唯一入口；peer `发送 IPv4（报文）→成功/错误` 是 GVCP、GVSP、隧道 HTTP 唯一出站路径。
改动边界：新增＝Wintun peer、IPv4/UDP 编解码和隧道 HTTP；修改＝相机实例、流发送器、引擎门面、GUI/打包；复用不动＝RegisterMap、GenICam 生成、GVCP/GVSP 编解码、配置档案库与图像序列（RegisterMap 后续因 TestPattern/帧率语义在“内置图像补充”协作卡改为修改）。
不变量：JSON 相机 IP 仅为远端相机端；主机端地址自动从同一子网导出并与相机端不同；适配器带仅指向相机端的 /32 路由；相机端不经 Windows Winsock bind；任何时刻仅有本程序创建的一张适配器；第三方 XML 不被读取或分发。
禁止形状：回退到用户已有适配器、用相同 IP 冒充两个端点、用现有 UDP socket 绕过 peer、将 Wintun 作为二层以太网帧设备。
偏离定义：只处理 IPv4 的 UDP（GVCP/GVSP）及为 XML 提供完整握手、确认、响应、关闭、超时的最小 HTTP/TCP 会话；非目标协议包丢弃并记录限流 WARN。

## 流程契约
触发：GUI 启动所选、停止、切换所选或进程退出（等价停止）。
入口参数：启动/切换均传入完整 CameraConfig；相机端使用 JSON IP，主机端从相同子网的首个可用主机地址导出，若与相机端、本机地址或既有路由冲突则启动拒绝；同时安装仅指向相机端的 /32 路由。
启动所选 ─┐
切换所选 ─┼→ 停止旧流/结束会话/删除旧路由与适配器 → 请求提升权限 → 创建专属 Wintun 适配器 → 配置主机端 IPv4 与相机端 /32 路由 → 启动 L3 peer（相机端 IPv4）→ 从 peer 收取 IPv4 → UDP 3956 分发 GVCP / 最小 TCP 状态机 HTTP 返回兼容 XML → AcquisitionStart 后经 peer 发送 GVSP → 更新状态与诊断
进程退出 ─┴→ 停止流/结束会话/删除本次适配器
返回：成功 = UI 显示适配器名、主机端/相机端地址并可由 MVS 发现、读取 XML、取流；失败 = 停止状态且显示创建、地址配置、协议或销毁原因。
异常线：
- 提升/创建/地址或相机端 /32 路由配置 → ERROR，撤销已创建资源，不产文件、不使用既有适配器。
- 静态主机端 IPv4 保持 Tentative、Duplicate 或查询失败 → ERROR（返回查询状态与 DAD 状态），撤销会话、路由、地址与本次适配器；静态地址创建时声明 Preferred，不回退既有接口。
- GVCP ReadMemory 请求跨越 XML 末尾 → 返回有效 XML 片段并将其后字节零填充，保持请求长度；不回退为寄存器数据，当前控制会话继续。
- 有效 UDP 3956 GVCP 命令：发现与寄存器写入落 INFO（相机标识、源端点、opcode、地址值、ACK/错误），高频心跳读保持 Debug/Trace 限流；非目标 IPv4 报文继续限流 WARN 丢弃。
- peer 收到损坏、IPv6 或非目标报文 → 限流 WARN 丢弃，不中断会话。
- GVCP/GVSP/隧道 TCP HTTP 的握手、确认、超时或关闭失败 → ERROR，记录相机标识、端点与系统/协议错误；当前会话可继续时不中断。
- 停止/退出删除失败 → ERROR，保留错误诊断；只尝试删除本次创建的适配器。

## UI 草图
```text
+----------------------------------------------------------------+
| [刷新列表] [启动所选] [停止] … [日志级别：Trace ▾]             |
+-------------------------+--------------------------------------+
| virtual-cameras/*.json  | 状态/诊断                            |
| ● default-area-camera   | 图像：内置测试图（灰度+网格）         |
| ● default-line-camera   | 分辨率：640×480 / 2048×256            |
|                         | 适配器、主机端/相机端、帧率与错误     |
+-------------------------+--------------------------------------+
```
交互：工具栏末尾的“日志级别”下拉提供 Trace/Debug/Info/Warn/Error，选择后立即作用于 EXE 同级按天 logs 并原子保存至 camera-emulator.json；默认档案刷新后即为可启动项，选中并启动时不出现选择图片步骤；用户 BMP 档案继续显示其文件或目录。启动所选先请求管理员权限并创建专属 Wintun 适配器；停止/切换销毁它。用户自行目视验收，不做 GUI 自动化或截图。

相机编辑对话框（2026-11-15 补齐全部可编辑字段）：
```text
+----------------------------------------------------------+
| 编辑相机                                                  |
| 设备                                                      |
|   设备 ID / 厂商 / 型号 / 序列号 / 固件版本 / 厂商信息     |
| 网络                                                      |
|   IPv4 接口 / 子网掩码 / 网关 / HTTP 端口 / GVSP 端口      |
| 图像                                                      |
|   宽 / 高 / 像素格式 / 帧率(fps)                           |
|   图像源 [内置图案|本地文件|本地目录]                      |
|   内置图案 / 图案彩色                                     |
|   图像路径 [未选择][选择文件…][选择目录…]                  |
|   内存缓存 [x] 启动时缓存到内存（≤512MB）                  |
| 传输                                                      |
|   包大小 / 包延迟(µs) / 心跳超时(ms)                       |
|                                    [ 确定 ]  [ 取消 ]      |
+----------------------------------------------------------+
```
交互：图像源为内置图案时，图案与彩色可编辑、路径按钮与内存缓存置灰；选本地文件/目录时相反，宽高置灰并显示占位「跟随图像」（启动时按图像尺寸覆盖）。任一字段解析失败弹「配置无效」且不写盘；取消不产生任何修改。

## 影响
- 能力：新增 `wintun-l3-peer`、`tunnel-http-xml`、`diagnostic-logging`；修改 `gvcp-control`、`gvsp-streaming`、`camera-gui`、`image-sequence-playback`、`camera-profile-catalog`。
- Data：相机 JSON 新增可选 imageSource；EXE 同级 camera-emulator.json 保存日志级别；缺省时保持 imagePath 的既有语义；相机 IP 仍是隧道远端地址。
- Risks：内置帧生成不得改变 BMP 路径或绕过现有分包；协议摘要须限流且不记录负载；EXE 目录不可写时需明确记录配置/日志初始化失败。

## 实现补充记录（2026-11-15，INOMV 实机联调）
实机联调（INOVISION SDK 自动化探针）补齐了以下原计划未覆盖的互操作问题，均已实现并有端到端证据：
1. GenTL 多寄存器读（0x80 + N×4 地址）与包大小协商语义：越界写返回 `InvalidParameter`，包大小按低 30 位解释并限幅。
2. 发现应答保持 aravis 布局（IP 在 0x24、厂商 0x48、名称 0xE8）；XML URL 采用 `Local:///…;2000;size`，客户端按 512 字节分块读取内存副本。
3. XML 新增只读 `PayloadSize`（宽×高×每像素字节），缺失会导致客户端 `StartAcquisition` 直接失败。
4. Wintun 适配器 MTU 固定 1500（默认 65535 会让客户端协商出 58980 的非法包大小）。
5. 收发改为独立互斥锁（原先接收空等 100ms 把一帧拖到 3.4 秒）。
6. 相机启动时自动添加、停止时移除本程序入站 UDP 放行规则——否则 Windows 防火墙只放行 GVCP 回包、丢弃 GVSP。
验证：`tools/inomv_sdk_probe` 经 INOVISION SDK 完成 发现→打开→开流→取帧（307200 字节/640×480）；非提权 `ctest` 全过；Release 打包成功。

## 图像源配置补充（2026-11-15）

JSON 新增可选字段（缺省保持既有行为）：

| 字段 | 取值 | 说明 |
|---|---|---|
| `imageSource` | `builtin` / `file` / 兼容旧值 `builtin-gradient-grid` | 图像源类型 |
| `builtinPattern` | `gradient` / `checkerboard` / `colorbars` | 内置图案 |
| `builtinColor` | 布尔，缺省 false | 内置图案是否彩色；最终通道由 pixelFormat 决定 |
| `imageCache` | 布尔，缺省 true | 本地图是否启动时一次性解码进内存；目录预载上限 512MB |

行为：内置图案先在内存按 RGB 生成再映射到 Mono8/RGB8/Bayer；本地图支持 BMP/PNG/JPG（系统 WIC 解码），缓存关闭时逐帧读取；目录缓存开启时启动预载全部图像，超过 512MB 拒绝启动；RoI 裁剪在解码之后应用；本地图像源启动时传感器尺寸与输出 RoI 都跟随图像本身（整幅送出），参数集里遗留的旧 Width/Height 不会把画面裁回左上角；目录源取第一张可解码图像的尺寸，尺寸不符的图跳过并记 WARN。默认档案只在目标缺失时部署，构建不覆盖用户改过的档案。

运行时切换：GenICam 特性 `TestPattern`（Off/Gradient/Checkerboard/ColorBars）与 `TestPatternColorMode`（灰度/彩色）可在 INOMV 中切换，优先级高于档案 `imageSource`；档案只提供启动默认值。

## 内置默认相机需求补充

目标：软件随包提供无需手工选择图片或填写配置即可启动的默认面阵与线阵虚拟相机。

验收标准：
1. Debug、Release 和发布包均提供默认面阵档案（640×480）与默认线阵档案（2048×256），两者使用不同的 Wintun 私有子网与 GVSP 端口；HTTP 端口统一为 80（GenTL 客户端按该端口取 XML）。
2. 默认档案启动时使用内置图像生成器，不需要 imagePath 或外部 BMP 文件。
3. 内置图为稳定的 Mono8 灰度梯度与网格组合；在 MVS 中可辨认宽高比例、灰度变化、网格和持续取图。
4. 现有用户 BMP 文件与 BMP 目录配置继续保持原有行为和校验规则。
5. 无法识别的内置图像源类型或普通 BMP 档案缺少有效 imagePath 时，配置显示为不可启动并说明原因。
6. 默认档案不会在程序启动时写入或覆盖用户已有配置文件。

非目标：真实线扫相机的触发、编码器、拼线；支持更多内置图案或动态配置图案参数。

## 可诊断日志需求补充

目标：日志与日志级别配置跟随软件目录，以按天保留的协议摘要支持无需重编译的问题定位。

验收标准：
1. EXE 同级 camera-emulator.json 保存日志级别，工具栏可选择 Trace、Debug、Info、Warn、Error 并立即生效；重启后保持。
2. 无配置时 Debug 默认 Trace、Release 默认 Error；EXE 同级配置优先于构建默认值。
3. EXE 同级 logs 使用 camera-emulator-YYYY-MM-DD.log 按天写入、跨日切换、永久保留；不使用 Qt 用户目录或编号滚动日志。
4. Trace/Debug 记录限流的 GVCP、XML 内存读取和 GVSP 摘要；Info 记录网络 I/O、失败、状态转移和用户结果；不记录图像像素、完整 XML 或协议负载。
5. 在 Debug/Trace 下，日志可识别流目的配置、采集启动/停止与 GVSP 发送结果；非目标报文保持限流 WARN。

非目标：远程日志上传、日志查看器、持久化完整抓包、自动日志清理、修改协议行为。

## 协作卡（内置图像补充）
边界：单一提升权限的 Windows 进程；内置图像在进程内生成后复用既有 Wintun/GVSP 发送链路。
图例：[增]=新增　[改]=修改　[有]=既有复用（不动）　──▶=调用方向

[改] 配置档案库（CameraProfileCatalog）──解析图像来源──▶[改] 相机配置（CameraConfig）──图像来源──▶[改] 流发送器（StreamController）──帧字节──▶[有] GVSP 编码与 Wintun peer
[改] Qt 主窗口（MainWindow）──显示图像来源──▶[有] 配置档案列表
[改] 构建/打包──部署──▶默认面阵/线阵 JSON──▶EXE 同级 virtual-cameras
[改] Qt 主窗口（MainWindow）──选择日志级别──▶[改] 日志设施（Logging）──EXE 同级 logs 与 camera-emulator.json

共享接口：相机配置 `图像来源（imageSource、imagePath）→有效/错误` 是档案解析与保存的唯一图像来源契约；日志设施 `设置最小级别（日志级别）→成功/错误` 是 GUI 与应用配置的唯一日志级别入口；流发送器 `启动（相机配置）→成功/错误` 继续是采集预载唯一入口。
改动边界：修改＝配置模型/校验/档案解析、流发送器、RegisterMap（新增 TestPattern/TestPatternColorMode、AcquisitionFrameRate 改为 fps 语义）、Qt 配置详情与构建部署、日志设施与 GUI 工具栏；复用不动＝Wintun peer、GVCP/GVSP 编解码、BMP 解码与目录轮播。
不变量：builtin-gradient-grid 不读取 imagePath；未声明 imageSource 的既有 BMP 档案仍要求绝对有效路径；默认档案仅由构建部署，不在运行时写入；日志和日志设置始终位于 EXE 同级目录；每日日志永久保留。
禁止形状：以占位 BMP 伪装内置来源、为单一图案引入可扩展图案框架、绕过流发送器直接生成 GVSP、将窄高默认档案宣称为真实线扫协议、记录完整图像/XML/UDP 负载、将日志或日志设置写入 Qt 用户目录、使用编号滚动日志。
偏离定义：线阵默认档案仅为 2048×256 窄高连续帧；不实现触发、编码器或拼线。

## 流程契约（内置图像补充）
触发：刷新 EXE 同级档案列表、启动默认档案或用户 BMP 档案、保存/载入配置（等价校验图像来源）。
入口参数：档案扫描与 GUI 保存/载入均传入同型 CameraConfig（imageSource、imagePath、几何、像素格式）。
默认档案 ─┐
用户 BMP 档案 ─┼→ 解析 imageSource（builtin-gradient-grid / 缺省 BMP）→ 校验来源（内置来源忽略 imagePath；BMP 校验绝对文件/目录）→ 启动 Wintun peer → 采集预载（生成灰度梯度网格 / 解码 BMP）→ 经既有 GVSP/Wintun 连续发送 → 更新配置详情与状态
保存/载入配置 ─┴→ 同一解析与校验链路
返回：成功 = 档案可启动，默认档案持续产生与配置尺寸、像素格式一致的测试帧；失败 = 未知 imageSource 或 BMP 来源无效，列表显示不可启动、GUI 显示原因。
异常线：
- 图像来源解析或校验 → WARN（档案路径、相机标识、原因），不启动、不写文件。
- 内置帧尺寸或生成失败 → ERROR（相机标识、几何、像素格式），停止采集；不回退至 BMP。
- 构建部署默认档案失败 → 构建失败，不产生部分发布包。
- 启动/用户选择日志级别 → 读取或原子写入 EXE 同级 camera-emulator.json → 更新 EXE 同级按天 logs 文件最小等级；Trace/Debug 协议摘要限流，不写协议负载。
