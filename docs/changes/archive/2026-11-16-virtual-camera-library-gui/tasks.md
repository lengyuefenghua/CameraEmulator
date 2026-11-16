# Tasks

> 设计基线：见 `change.md` 的协作卡与流程契约；界面以 `## UI 草图` 为准，人工目视验收。

## 1. Tests（命中漏测后果闸：数据损坏 / 协议契约）

- [x] 1.1 在 `tests/unit/test_camera_library.cpp` 添加失败测试：相机库保存后再扫描能原样读回显示名、传感器类型、传感器几何；损坏 JSON 产生带原因的错误条目；同一旧档案重复导入不产生重复条目。后果：配置损坏或丢失（触发：保存/导入/重启扫描）。seam：`CameraLibrary::scan/save/import_legacy`。
- [x] 1.2 在 `tests/unit/test_register_map_contract.cpp` 添加失败测试：线阵相机 `SensorWidth` 为 1、`Width` 上限为每行像素、`AcquisitionLineRate` 地址唯一、采集帧周期等于行数×1e6÷行频。后果：MVS 取帧宽度被压成 1 或行频写入无效。seam：`RegisterMap` 的 features/register 表与 `write_u32`。
- [x] 1.3 运行 `cmake --build --preset windows-debug --target camera_tests && .build\windows-debug\camera_tests.exe "[CameraLibrary],[RegisterMapContract]" --success`，确认 RED 因库与线阵投影不存在而失败。

## 2. Implementation

- [x] 2.1 修改 `src/core/camera_model.hpp`、`src/core/validation.cpp`：新增显示名与传感器类型（面阵/线阵），校验按类型分支（面阵帧率 1–240、线阵行频 1–100000，线阵几何非零），显示名与设备 ID 的 UTF-8 不超过 16 字节。无日志点：纯校验返回值。（blocked by 1.3）
- [x] 2.2 新增 `src/core/config_json.hpp/.cpp`：相机配置与 JSON 的双向转换（含显示名、传感器类型、传感器宽高、图像源），供相机库与旧档案解析共用，写出端转义路径。无日志点：纯编解码，通过错误返回表达失败。（blocked by 2.1）
- [x] 2.3 新增 `src/core/camera_library.hpp/.cpp`：扫描 `cameras` 目录、以稳定键原子写入、删除、按旧文件名作稳定键一次性导入 `virtual-cameras`；损坏条目保留错误原因。日志点：导入/保存/删除 INFO（相机标识、路径），失败 ERROR（系统原因），导入跳过 WARN。（blocked by 2.2）
- [x] 2.4 修改 `src/core/register_addresses.hpp`、`src/core/register_map.cpp`：新增 `AcquisitionLineRate` 独立地址；线阵下 `SensorWidth` 投影 1、`Width` 上限取每行像素、`Height` 上限按行数上限、采集帧周期按行数÷行频计算，写入行频同步配置。日志点：无，纯寄存器语义，失败由写入返回值表达。（blocked by 2.1）
- [x] 2.5 修改 `src/core/camera_profile_catalog.cpp`，改用 `config_json` 解析并支持新字段；保持现有不可启动原因文本与 `.userset.json` 跳过规则。无日志点：解析层只返回错误。（blocked by 2.2）
- [x] 2.6 修改 `src/engine/engine_facade.hpp/.cpp`：新增按特征名称写入入口（内部查地址、取控制权、写寄存器并回读配置），失败返回原因；不改绕过的按地址入口。日志点：写入成功 INFO（相机标识、特征名、旧值→新值），失败 WARN（原因）。（blocked by 2.4）
- [x] 2.7 修改 `src/infra/logging.hpp/.cpp`：新增订阅/退订回调，回调在写盘之后按级别投递，界面侧自行切线程；写盘行为不变。无日志点：日志设施自身不再写日志。（blocked by 2.1）
- [x] 2.8 新增 `src/app/qt/style/light.qss` 并修改 `CMakeLists.txt` 把样式作为 Qt 资源编入，覆盖输入框、下拉、数值框、按钮、树/表、分组头、滚动条、状态胶囊与选中态；纯样式，无日志点。（blocked by 2.1）
- [x] 2.9 重写 `src/app/qt/main_window.hpp/.cpp` 骨架：菜单栏（文件/编辑/相机/视图/工具/帮助）、左列表 + 中属性编辑器 + 右状态卡片与日志的三栏、状态栏与空态。日志点：菜单触发的启停/导入导出 INFO 与失败 ERROR（相机标识、原因）。（blocked by 2.3、2.7、2.8）
- [x] 2.10 在 `src/app/qt/camera_list_delegate.hpp/.cpp`（新增）与主窗口接入：自绘显示名、面阵/线阵徽标、黑白/彩色徽标、状态点，右键菜单支持启动/停止、新建、复制（子网与 GVSP 端口顺延）、重命名、删除、导出。日志点：重命名/删除/复制 INFO（相机标识），失败 ERROR。（blocked by 2.9）
- [x] 2.11 新增 `src/app/qt/new_camera_dialog.hpp/.cpp`：传感器类型与颜色模式必选（未选禁用创建）、显示名称必填、生成 `vc-每行像素` 型号与模板几何/节拍/内置图案，创建后选中并进入编辑器。日志点：创建 INFO（显示名、类型、颜色）。（blocked by 2.3、2.9）
- [x] 2.12 新增 `src/app/qt/property_editor.hpp/.cpp` 并接入主窗口：按中文七分组展示特征，按类型生成数值框/下拉/勾选/按钮/文本框/只读；运行中受限字段置灰；写入失败回滚并显示原因；成功后同步落盘。日志点：参数修改 INFO（特征名、旧值→新值），拒绝与失败 WARN/ERROR（原因）。（blocked by 2.6、2.9）
- [x] 2.13 在 `src/app/qt/main_window.cpp` 接入状态卡片与日志面板：名称/徽标/状态胶囊/适配器/主机端与相机端/节拍（线阵只显示行频）/总帧/丢帧/启停，日志级别过滤、暂停滚动与清空，缓冲区溢出显示截断。日志点：状态转移与链接/断开 INFO，启动失败 ERROR。（blocked by 2.9、2.7）
- [x] 2.14 修改 `CMakeLists.txt` 与 `tools/build.ps1`：新增源文件与测试目标，停止部署 `virtual-cameras` 示例/默认档案到列表，改为部署空的 `cameras` 目录；保留 `wintun.dll` 部署。无日志点：构建配置。（blocked by 2.3）
- [x] 2.15 运行 `cmake --build --preset windows-debug --target camera_emulator camera_tests && ctest --preset windows-debug --output-on-failure`，确认 1.1/1.2 转 GREEN 且既有测试通过。（blocked by 2.5、2.10、2.11、2.12、2.13、2.14）
- [ ] 2.16 重构 `src/app/qt/property_editor.cpp` 为「模拟器定义」与「客户端参数」双分区，每行加 客户端只读/可改/模拟器私有 标签，隐藏与显示名称重复的 `UserDefinedName`，修复字符串特征重复行。日志点：无，纯界面结构。
- [ ] 2.17 修改 `src/engine/engine_facade.hpp/.cpp` 增加按名称读取特征，属性编辑器在运行中每 500ms 回读客户端参数并用 QSignalBlocker 回显（聚焦中的控件不覆盖）。日志点：回读失败 WARN（相机 id、特征名、原因），限流。
- [ ] 2.18 在图像源分区增加“缓存模式”勾选（绑定 `imageCache`，仅本地文件/目录、仅停止态可用）；切换来源时同步启用状态。日志点：无，落盘走既有保存 INFO。
- [ ] 2.19 统一文案与外观：`工具 → 模拟器设置…`、编辑器标题「相机参数（模拟器定义）」、枚举下拉最多 8 行并与控件同宽（light.qss 弹层/悬停/选中/滚动条）、左侧 `+` 改用 ASCII、未选相机隐藏空徽标。日志点：无，纯文案与样式。

## 3. Final verification

- [x] 3.1 运行 `pwsh -NoProfile -File tools\build.ps1 package`，确认 Release 打包成功且输出目录含空的 `cameras`、无示例档案。
- [x] 3.2 运行 `pwsh -NoProfile -File tools\build.ps1 xml-test`，确认 XML 契约通过（含线阵行频节点）。
- [x] 3.3 [人工] 启动 Debug 或打包版目视验收 UI 草图：双分区与可见范围标签、客户端参数回显、列表徽标、新建必选、运行中置灰、状态卡片、日志面板与浅色外观；线阵相机在 MVS 取到 2048×行数 完整帧。由用户执行，不做截图或界面自动化。

## 4. 实现后审查与自审

- [x] 4.1 实现后审查：full 按三轴（Spec、契约、Standards）派只读子代理，修复 Critical/Important，`reviewed = true` 才继续。
- [x] 4.2 自审：逐条对照需求卡验收 1–7、协作卡节点、流程契约异常线与三个 spec，确认完整实现；有缺口先修复再重审。

## 5. Commit（人工验收通过且用户明确许可后）

- [x] 5.1 [人工] 提交：`git add -- <本变更相关文件> && git commit -m "feat(gui): 虚拟相机库与属性编辑器重构"`（只 commit，不 push）。
