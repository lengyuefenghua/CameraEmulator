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
- 当客户端只从 trailer 读取帧高时，它得到与实际图像一致的 640×480。
