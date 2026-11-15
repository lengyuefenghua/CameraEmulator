# gvcp-control Specification

## Purpose
实现 GVCP 发现、寄存器读写、会话心跳与采集控制。

## Requirements

### Requirement: IPv4 device discovery
The simulator SHALL answer valid GigE Vision discovery commands with the matching camera identity, network parameters, device mode, and an accessible XML URL. A reply SHALL use the simulated camera IPv4 address as its source address through the Wintun peer.
#### Scenario: Client discovers a configured camera
Given a started Wintun peer with distinct host-side and camera-side IPv4 addresses, when a valid discovery command arrives through the peer, then the client receives one complete discovery acknowledgement and can fetch that camera's XML URL.

### Requirement: Control privilege and heartbeat
The simulator SHALL enforce the supported control-channel privilege and release ownership after the configured heartbeat interval expires. Unsupported event and action commands SHALL return an explicit unsupported result rather than being silently ignored.
#### Scenario: Heartbeat expiry releases ownership
Given a client owns control privilege, when its heartbeat expires, then ownership is cleared and another client can acquire it.

### Requirement: GenTL 多寄存器读与包大小协商
The simulator SHALL accept a ReadReg command whose payload contains N addresses and return N values in the same order. The simulator SHALL interpret GevSCPSPacketSize writes by their low 30 bits and SHALL reject values outside 576..9000 with InvalidParameter so clients can negotiate the packet size.
#### Scenario: 客户端协商包大小
Given a client writes an oversized packet size during stream setup, when the value exceeds the supported range, then the simulator returns InvalidParameter and accepts the retried in-range value with the same value readable back.
