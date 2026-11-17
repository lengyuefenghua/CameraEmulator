## GigE Vision
基于以太网的工业相机发现、控制和图像流协议族。Avoid: 把 GVCP 与 GVSP 混称为一个通道。

## GVCP
GigE Vision Control Protocol，负责发现、寄存器访问、控制权与控制命令。Avoid: 把 GVCP ACK 等同于 UDP 可靠传输。

## GVSP
GigE Vision Stream Protocol，通过 UDP 数据报传输图像帧 leader、payload、trailer。Avoid: 将 sendto 成功视为客户端已收到。

## CCP
Control Channel Privilege，表示 GVCP 控制权状态。Avoid: 与采集状态混为一谈。

## RegisterMap
唯一寄存器/特征映射来源，驱动 GVCP 寄存器语义与 GenICam XML 投影。Avoid: 分别维护一份独立 XML 默认值表。

## GenICam XML
描述相机特征、寄存器地址与节点关系的 GenApi 文档。Avoid: 把任意格式良构的 XML 当成 GenApi 合规。

## XML URL
Discovery ACK 公布的相机 XML 获取地址，host 必须与相机 IP 相符。Avoid: 用 GUI 本机名替代相机 IP。

## 虚拟相机
软件创建的一台本地 GigE Vision 相机实例；每台实例拥有独立生命周期的虚拟网络适配器。Avoid: 将其理解为绑定用户现有 WLAN/WSL/VPN 适配器。

## 虚拟网络适配器
由软件在新建虚拟相机时自动创建、为该相机专用的本地网络接口；相机停止时立即销毁。实现组件为 Wintun.dll。Avoid: 手工预建或跨相机复用适配器。

## Wintun.dll
随产品部署、由程序经用户态 API 创建和删除 Wintun 适配器的组件；它提供三层 IP 数据包收发，不是由本程序自行编写或注入的网卡驱动。Avoid: 将它称为 WLAN、以太网帧驱动或要求用户预建网卡。

## 虚拟相机配置
一台虚拟相机的完整参数与图像源描述，以 schemaVersion=1 JSON 持久化；界面只呈现相机库条目，不呈现文件名。Avoid: 为每台相机要求专属子目录、从导出厂商 XML 原样模拟私有功能。

## 相机库
EXE 同级 `cameras` 目录内 `<稳定键>.json` 的集合，是界面上虚拟相机列表的唯一来源；稳定键在创建时生成，不随显示名或设备 ID 变化，旧 `virtual-cameras` 目录仅作为首次启动的一次性导入源。Avoid: 把示例档案、显示名或配置文件名当作相机条目身份。

## 相机模板
新建虚拟相机时按“面阵/线阵 + 黑白/彩色”生成的默认参数集合（几何、像素格式、节拍、型号 `vc-<每行像素>`、厂商 VirtualCamera）。Avoid: 把模板当成随包部署的相机档案、在创建后继续用模板覆盖用户修改。

## 显示名
相机列表中呈现给用户的名称，随时可改且不影响文件名、设备 ID 与取流。Avoid: 用显示名做文件路径或 GenICam 设备标识。

## 设备 ID
投影为 GenICam DeviceID、用于客户端识别相机的硬件标识，仅在相机停止时可改。Avoid: 将其与显示名或文件名混用。

## 传感器类型
虚拟相机的成像结构：面阵以宽×高成帧，线阵以 1 条感光线逐行输出；新建时必须明确选择，创建后不可切换。Avoid: 用像素格式或分辨率推断传感器类型、运行中或事后切换类型。

## 颜色模式
虚拟相机的黑白/彩色属性，决定默认像素格式（Mono8 或 RGB8）；新建时必须明确选择，创建后不可切换。Avoid: 把它实现为可随时改动的参数。

## 每行像素
线阵感光线上的像素数，默认 2048，是线阵帧的宽度上限来源。Avoid: 与“传感器宽度”混为一谈。

## 行频
线阵每秒输出的行数，作用等同面阵帧率，决定输出节拍与带宽。Avoid: 把行频当作帧率显示或存储成两个独立语义。

## 参数编辑器
主窗口中按分组与参数类型（数值、枚举、布尔、命令、文本、只读）呈现并修改相机参数的唯一界面。Avoid: 让用户手工填写寄存器地址或原始值。

## 系统日志面板
右栏下方只读日志视图，内容与 EXE 同级日志文件同源，可过滤级别、暂停滚动与清空，不改变写盘内容。Avoid: 将面板过滤当作日志级别配置。

## 兼容 GenICam XML
由 RegisterMap 根据实际支持的寄存器和特征生成、供 MVS 读取的 XML 描述。Avoid: 导入或分发第三方厂商 XML、让未实现的私有节点出现在客户端。

## 图像序列目录
虚拟相机配置的 imagePath 指向目录时，按文件名排序循环其中的 BMP，并以配置的 frameRate 切换图像。Avoid: 固定只读取首张图、递归扫描子目录、将相对路径作为配置格式的一部分。

## 内置图像生成器
虚拟相机配置以 imageSource=builtin-gradient-grid 声明的运行时确定性测试帧来源，不依赖 imagePath 或外部 BMP。Avoid: 将其实现为随包图片文件、运行时写入用户图像目录或可配置的图案系统。

## 日志级别
控制 EXE 同级按天日志文件最小输出等级的应用配置；Debug 构建初始为 Trace，Release 构建初始为 Error，用户显式选择后写入 EXE 同级 camera-emulator.json 并跨重启保留。日志文件名为 camera-emulator-YYYY-MM-DD.log，永久保留。Avoid: 将 Debug 构建等同于自动充分诊断、记录图像像素或完整协议负载、将日志或设置隐式写入 Qt 用户目录、使用编号滚动日志。

## Wintun L3 peer
由 Wintun 适配器承载的本机用户态 IP 对端：Windows 主机端持有适配器 IPv4，相机端 IPv4 仅在隧道报文中存在，程序负责两端 IPv4/UDP 转发与协议处理。Avoid: 要求相机端 IP 先绑定到 Windows 主机接口、将 Wintun 当成二层以太网驱动。

## 主机端地址
分配给本次创建 Wintun 适配器、供 MVS 使用的本机 IPv4。Avoid: 把它写成相机 JSON 的相机 IP。

## 相机端地址
配置 JSON 中声明、只在 Wintun L3 peer 报文内使用的远端 IPv4；GVCP Discovery、XML URL 和 GVSP 源均使用该地址。Avoid: 让 Windows 对该地址直接 Winsock bind。

## 客户端参数默认值
相机配置文件中保存、在客户端尚未覆盖时用于可写 GenICam 特征的初始值。Avoid: 把客户端运行时写入等同于默认值变更。

## UserSet1
客户端显式保存的参数配方，启动时覆盖相机配置文件中的客户端参数默认值。Avoid: 将 UserSetSave 当作相机定义参数的保存入口。
