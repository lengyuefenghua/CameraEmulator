# diagnostic-logging Specification

## Purpose
提供分级结构化日志，支持运行期切换级别并落盘到 EXE 同级目录。

## Requirements

### Requirement: 随软件保存的日志级别
应用 MUST 在工具栏提供 Trace、Debug、Info、Warn、Error 日志级别选择，并立即更新 EXE 同级 logs 文件日志最小等级。应用 MUST 将选择原子写入 EXE 同级 camera-emulator.json，且不得使用 Qt 用户设置目录。

#### Scenario: 用户降低日志噪声
- 当用户选择 Warn 后重启同一目录中的应用时，EXE 同级 logs 文件继续只记录 Warn、Error 及更高等级消息。

### Requirement: 按天保存软件日志
应用 MUST 在 EXE 同级 logs 目录创建名为 camera-emulator-YYYY-MM-DD.log 的当日日志文件，并在日期切换后写入新的日期文件。应用 MUST 永久保留已有日期日志文件，且不得使用编号滚动文件。

#### Scenario: 跨日期运行
- 当应用跨越本地日期边界继续运行时，之后的日志写入新日期文件，之前的日期文件保持不变。

### Requirement: 构建类型初始日志级别
在没有 EXE 同级 camera-emulator.json 日志级别时，Debug 构建 MUST 使用 Trace，Release 构建 MUST 使用 Error；文件中保存的日志级别 MUST 优先于构建默认值。

#### Scenario: 首次运行 Debug 构建
- 当用户首次运行 Debug 构建时，文件日志包含 Trace 协议摘要。

### Requirement: 网络协议诊断边界
应用 MUST 在 Trace 记录控制面完整报文（GVCP 命令与应答、XML TCP 段、GVSP 包头字段及每帧汇总）并在 Debug 记录限流摘要；Trace 单条十六进制载荷 MUST 不超过 512 字节并标注截断。应用 MUST NOT 记录图像像素或完整 XML 正文。

#### Scenario: 诊断采集启动
- 当用户在 Debug 或 Trace 级别启动采集时，文件日志可识别流目的配置、采集结果与 GVSP 发送结果。
- 当日志级别为 Trace 时，GVCP 请求/应答、XML TCP 握手与 GVSP 包头均以十六进制完整出现，可直接定位协议交互失败。
