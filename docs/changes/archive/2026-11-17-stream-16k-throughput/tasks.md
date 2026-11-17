# Tasks

> 设计基线：见 `change.md` 的协作卡与流程契约。

## 1. 硬门：包长协商与客户端接收

- [x] 1.1 修改 `src/infra/win32/wintun_peer.cpp`：Wintun 适配器 MTU 设为常量；`SetIpInterfaceEntry` 失败时返回错误并拒绝启动。实测最终回到 1500（巨型帧对客户端包长无影响，见 1.5）。
- [x] 1.2 修改 `src/infra/win32/wintun_peer.hpp/.cpp`：新增 `send_with(size, fill, is_stopping)`，每包一次加锁，锁内分配、写入、提交；环满时 `SwitchToThread` 让出后重试，停滞 2 秒失败。无测试：并发等待语义由实机验收覆盖。
- [x] 1.3 修改 `tools/inomv_sdk_probe.cpp`：新增 `CAMERA_EMULATOR_PROBE_SECONDS` 持续取帧与 `probe-summary` 汇总行；后续追加帧率、包长、缓冲数、取帧超时、预热等诊断开关。
- [x] 1.4 重新构建探针，退出码 0。
- [x] 1.5 [人工] 提权运行探针验证协商包长：实测 INOMV 写入 1444 并只接受该值；相机侧强制 8000 后客户端取帧超时，巨型帧对本场景无收益。

## 2. 上限收敛与零分配组包

- [x] 2.1 修改 `src/core/camera_model.hpp`：新增 `kMaxFrameBytes = 1024 MiB`；`stream_controller.cpp` 与 `pattern_generator.cpp` 改用该常量。
- [x] 2.2 修改 `src/protocol/gvsp_codec.hpp/.cpp`：新增 `leader_into`/`payload_into`/`trailer_into`，向量版本委托原地版本。
- [~] 2.3 旧编码与原地编码的逐字节对照测试：未写。既有 GVSP/IPv4 golden 与单元测试通过（46/46），原地版本已由实机覆盖。遗留为后续项。
- [x] 2.4 修改 `src/protocol/ipv4_udp_packet.hpp/.cpp`：新增原地写 IP/UDP 头的 `write_header`，`encode` 委托之；校验和字段先清零再计算。

## 3. 发送路径改造

- [x] 3.0 帧节拍改用高精度可等待定时器（`CREATE_WAITABLE_TIMER_HIGH_RESOLUTION`，分片等待 + 尾部忙等），固定网格，落后重新锚定并限流 WARN。
- [x] 3.0b 探针新增 `CAMERA_EMULATOR_PROBE_FPS` 覆盖帧率（最终启动之后写入，避免被参数集覆盖）。
- [~] 3.1 每帧寄存器快照与 `FramePool` 清理未做；已完成整行宽 RoI 直接从源图偏移发送，省掉每帧整幅拷贝。遗留为后续项。
- [x] 3.2 发送改为 `send_with` 原地组包：GVSP 头 + IP/UDP 头原地写、负载单次拷贝；每帧只构建一次组包回调，去掉每包 `std::function` 分配。
- [x] 3.3 包级字节速率限速（目标帧率 × 帧大小）与固定网格节拍。
- [x] 3.4 发送环满等待、停滞 2 秒失败、失败计丢帧并记录中文 ERROR；停止在一个等待片内退出。
- [x] 3.5 构建并跑既有测试：`ctest --preset windows-debug` 46/46 通过（Wintun 集成测试按前置条件 skip）。

## 4. 验收与收尾

- [x] 4.1 [人工] 分辨率与吞吐实测：发送端 260–390 MiB/s；客户端 4096² 26.2 fps、8192² 4.23 fps、9216² 3.29 fps，均 0 残缺帧；10240² 起整帧丢弃。据此把产品上限定为 8192。
- [x] 4.2 实现后审查：两轮（首轮三轴提出 5 个 Important，全部修复后复审通过）；未引入新 Blocker。
- [x] 4.3 自审：需求卡验收标准、协作卡节点、流程契约与 `docs/specs` 已同步；未完成项记录为遗留。
- [ ] 4.4 [人工] 提交（人工验收通过且用户明确许可后）：`git add -- <本变更相关文件> && git commit -m "perf(stream): 大图 GVSP 吞吐改造与 8192 上限"`（只 commit，不 push）。

## 遗留（不在本次范围）

- 探针彩色扫描需在用户参数集恢复之后再写 PixelFormat，并校验 `payload == 宽×高×每像素字节`；彩色分辨率表因此未重测。
- 每帧寄存器快照与 `FramePool` 清理（3.1 剩余部分）。
- 原地/向量编码的逐字节对照测试（2.3）。
- 探针适配器名带进程号，异常退出会遗留适配器；`tools/clean_wintun_adapters.ps1` 可一键清理。
