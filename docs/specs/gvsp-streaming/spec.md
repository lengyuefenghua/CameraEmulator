# gvsp-streaming Specification

## Purpose
按 GigE Vision 规范把帧拆分为 GVSP 包并发送给客户端。

## Requirements

### Requirement: Continuous fixed-image GVSP acquisition
The simulator SHALL emit complete standard GVSP image frames through the Wintun peer to the configured destination using the negotiated packet size and packet delay. Frame identifiers SHALL advance, and stream queue drops or send failures SHALL be observable in diagnostics and counters.
#### Scenario: Client starts and stops a stream
Given a client owns control privilege and has configured a valid stream destination, when it starts acquisition, then it receives complete frames until acquisition is stopped.

### Requirement: Preload and buffer safety
The simulator SHALL finish image preload before acquisition can start and SHALL not reuse a frame buffer until all queued/sending references and the conservative reuse delay have cleared.
#### Scenario: Acquisition requested during preload
Given image preload is still running, when acquisition start is requested, then the request returns Busy and no partially initialized frame is transmitted.

### Requirement: GVSP trailer 携带帧高
应用 MUST 在 GVSP trailer 的第二个 32 位字段写入帧高，以兼容从 trailer 取几何的 GenTL 生产者（Dahua/INOVANCE）；该字段在标准镜像 trailer 中为保留位。
#### Scenario: 客户端按 trailer 计算几何
- 当客户端只从 trailer 读取帧高时，它得到与实际图像一致的几何。

### Requirement: 不丢帧发送与速率控制
应用 MUST 在发送环满时等待而不是丢弃整帧，MUST 按目标帧率的固定网格调度帧，并 MUST 按目标字节速率限制包发送节奏。发送失败或停滞 MUST 记录中文日志并计入丢帧。
#### Scenario: 发送环短暂满
- 当发送环暂时没有空间时，发送线程等待并在一个等待片内重试，帧继续完整发出，每秒至多记录一次 WARN。
#### Scenario: 落后于目标帧率
- 当发送耗时超过一个帧间隔时，节拍重新锚定并记录 WARN，不补帧、不加速追赶。

#### Scenario: 用户停止采集
- 当用户在发送过程中停止采集时，发送线程在一个等待片内退出，不计丢帧、不记录发送失败。

### Requirement: 可观测的帧率统计
应用 MUST 在连续采集期间每 5 秒输出一条中文 INFO 统计（帧率、总帧、丢帧），使验收可仅凭日志取证。
#### Scenario: 验收取证
- 当采集持续 60 秒时，日志中每 5 秒出现一条包含帧率与丢帧计数的 INFO 记录。
