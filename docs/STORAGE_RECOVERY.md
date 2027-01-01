# 口袋蜡笔鱼缸 · 存储架构与异常恢复设计说明（V43.9.3）

本文档说明 **口袋蜡笔鱼缸（Pocket Crayon Aquarium）V43.9.3（`V43.9.3 Gallery Identity & Recovery Integrity`）** 在内部 `FFat`（`app3M_fat9M_16MB` 分区方案）上的文件状态探测、照片身份与持久化事务设计、待恢复照片用户操作闭环、损坏去重统计、实时音频槽位诊断、历史兼容与客观限制。

> **诚实边界声明**：
> - 本文档所描述的全部断电恢复、身份校验、错误分类与故障注入验证，目前均基于**主机可控故障注入模拟文件系统**、主机 POSIX `stat()` 及 Node.js 模拟前端响应完成，尚未在真实 ESP32-S3 SPI Flash 上执行人为掉电或实机验收。**主机测试通过、离屏模拟器运行与 ESP32 固件编译成功均不等同于真实设备运行或真实硬件异常断电验证**。
> - 受限于嵌入式 FAT 文件系统（FatFs + SPI Flash Wear Levelling）底层非日志化特性，本设计目标是**让每一张用户照片在拍摄、保存、删除、槽位复用、异常断电、恢复及继续使用的完整生命周期内都具备可验证身份与安全自救闭环**；本文档不宣称极端底层 FAT 簇表物理撕裂下的零风险，也不将普通文件系统删除描述为 Flash 物理安全擦除。

---

## 1. 物理照片槽位与实际照片身份的关系

拍立得相册由 `GalleryIndexManager`（[src/gallery_index.h](file:///home/chaoyi/projects/embedded_chip/aquarium/src/gallery_index.h)）与 [src/gallery_transaction.h](file:///home/chaoyi/projects/embedded_chip/aquarium/src/gallery_transaction.h) 协同管理，位于 `/polaroids/`：

- **固定物理槽位（13 槽）**：`/polaroids/s0.raw` ～ `/polaroids/s12.raw`，每张为 `320 × 240 × 2 = 153,600` 字节 RGB565 原始帧；正式相册逻辑容量保持 **12 张**，第 13 槽用于写时拷贝隔离。
- **物理槽位 ≠ 照片身份**：同一个物理槽位在满相册轮换或删除后会反复保存多代不同照片。V43.9.3 严格区分：
  - **物理槽位编号**（`physSlot ∈ [0..12]`）
  - **照片唯一逻辑身份**（32 位单调 `shotNum` + 索引代数 `generation` + 32 位全帧 `pixelCrc`）
  - **在途事务身份**（`/polaroids/tx_save.bin` 记录 `targetGeneration`、`shotNumber`、`expectedPixelCrc`、`year/month/day`）
  - **用户删除身份**（`/polaroids/del_s{p}.bin` 绑定 `physicalSlot`、`shotNumber`、`targetGalleryGen`、`pixelCrc`）
- **相同像素连续拍摄识别**：仅凭 CRC32 无法区分“两张像素完全相同的独立照片”。V43.9.3 通过 `tx_save.bin`（记录更高 `targetGeneration > meta.generation`）与 `del_s{p}.bin`（限定仅匹配 `meta.generation <= targetGalleryGen` 且 `shotNum` 吻合的旧照），确保即使连续拍摄 100% 相同像素的照片，新候选不会被误当旧退役文件覆盖，新照片也不会被旧删除记录误删。

---

## 2. 真实 FFat 文件探测与生产/模拟接口边界（B22）

固定版本 Arduino Core `3.0.7-cn` 的 `FFat.exists()` 通过 `VFSFileImpl` 分配堆内存并 `fopen()` 消耗有限句柄（`maxOpenFiles=6`），遇 `EMFILE/ENOMEM/EIO`/未挂载与 `ENOENT` 均统一返回 `false`。

- **统一探测层（[src/ffat_file_probe.h](file:///home/chaoyi/projects/embedded_chip/aquarium/src/ffat_file_probe.h)）**：`probeFfatFile()` 先校验 `StorageManager` 挂载状态，再用定长栈缓冲安全拼接 `/ffat` 路径，直接调用 POSIX `::stat()` 并立即捕获 `errno`（**0 堆分配、0 文件句柄占用**），仅在已挂载且 `ENOENT/ENOTDIR` 时判 `NotFound`，其余严格归类为 `Busy / OutOfMemory / IoError / Unknown` 并保护现场拒绝覆盖。
- **生产与模拟边界差异**：主机模拟适配器（`FaultyGalleryFS` / `FaultyAudioFS` / `UnifiedStorageEnv` / `BoolOnlyGalleryFS`）验证逻辑状态机、错误分类与协议不变量；真实 ESP32-S3 的 SPI Flash 4 KB 簇对齐、Wear Levelling、非日志化 FAT 掉电特性及 `maxOpenFiles=6` 并发行为仍需按 [docs/V43.9.3_HARDWARE_ACCEPTANCE.md](V43.9.3_HARDWARE_ACCEPTANCE.md) 上板核验。

---

## 3. 退役槽位重新使用规则与 8 态分类（B21 / B25 / B26）

`GalleryIndexManager::classifyPhysicalSlot()` 将 13 个物理槽显式分为 8 态（`Empty / Active / BackupReferenced / PendingTransaction / RecoverableOrphan / ConfirmedRetired / Corrupt / Unknown`），**任何“当前索引未引用”的非空槽位均不再直接视为空闲**。

当某个非活动物理槽位在磁盘上实际存在文件时，**无论双份 A/B 索引是否均健康**，V43.9.3 都无条件调用 `inspectRetiredSlotIdentity()` 核验磁盘实际内容（正常健康态下被淘汰/删除的旧文件已被立即移除，为 `NotFound → Empty`，因此正常冷启动仍保持 **0 像素读盘**）：

1. **优先检查未提交 `tx_save.bin`**：若 `tx.physicalSlot == p && tx.targetGeneration > meta.generation` 且磁盘文件 153,600 B 的流式 CRC 匹配 `tx.expectedPixelCrc`，直接判定为 **`RecoverableOrphan`**（哪怕与旧退役照片像素完全相同！）。
2. **文件长度非 153,600 B**：判定为 **`Corrupt`**，绝不当作 `Empty` 自动覆盖。
3. **检查持久化删除记录 `del_s{p}.bin`**：若磁盘 CRC 匹配已提交删除记录，判定为 **`ConfirmedRetired`**（绝不复活，绝不当作待恢复照片）。
4. **对端 A/B 索引完全缺失（`missingPeerMeta`）**：当 `meta.generation > 1` 且仅剩单份索引时，无法证明非删除完整 `.raw` 不是丢失的最新索引写下的新照（含相同像素），保守判定为 **`RecoverableOrphan`**。
5. **退役指纹实测比对**：仅当存在可信的退役 CRC 指纹（`GallerySlotFlagRetired | GallerySlotFlagHasCrc`，或 V43.9/V43.9.1 升级双有效索引的 `backupMeta` CRC）且流式计算磁盘实际 CRC 与该指纹严格一致时，才判定为 **`ConfirmedRetired`** 允许安全复用；若读取遇瞬时错误判 `Unknown`，若缺少指纹或 CRC 不匹配则判定为 **`RecoverableOrphan`** 并锁定保护。

---

## 4. 照片持久化事务方案与额外 Flash 写入开销（B26 / B27）

V43.9.3 采用**双轻量定长小端 CRC32 事务记录**（[src/gallery_transaction.h](file:///home/chaoyi/projects/embedded_chip/aquarium/src/gallery_transaction.h)），兼顾低写放大、低 RAM 占用与 100% 兼容性：

| 记录文件 | 大小 | Magic | 触发时机与清理 | 作用 |
| --- | ---: | --- | --- | --- |
| `/polaroids/tx_save.bin` | **44 B** | `"PTX1"` | 每次拍照写 `sX.raw` **前**写 1 次并回读校验；`commitMetaAB` 确认后删除 | 保护写完完整帧但未写索引前断电的候选照（含相同像素），并在重启时安全清理半写残片（1%..99%）防止永久泄漏第 13 槽 |
| `/polaroids/del_s{p}.bin` | **36 B** | `"PDL1"` | 每次删图提交索引**前**写 1 次并回读校验；`s{p}.raw` 确认删除后立即清理 | 绑定 `(physSlot, shotNum, targetGen, pixelCrc)`，防止物理删文件失败 + 最新索引损坏/缺失后已删照片从旧索引复活 |

- **正常拍照额外写入**：`+44 B`（1 次小文件写 + 1 次清理，相对 `153,600 B` 帧文件增量 `< 0.03%`）。
- **正常删图额外写入**：`+36 B`（1 次小文件写 + 1 次清理，与 `240 B` 索引合并仍远小于低空间 `4 KB` 元数据余量）。

---

## 5. 候选照片恢复策略与 A/B 索引缺失/损坏处理（B25 / B26）

### 5.1 候选照片各中断阶段处理

| 中断阶段 | 重启后判定与动作 |
| --- | --- |
| 写 `tx_save.bin` 中断或尚未建帧文件 | 截断 `tx_save.bin` 触发保护；若帧文件 `NotFound`，在 `RepairAllowed` 清理未开始的 `tx_save.bin` |
| 帧文件部分写入（1%..99%） | 绝不进入正式相册；`RepairAllowed` 下因 `tx_save.bin` 证实其为未提交半写残片，安全清理残片与 `tx_save.bin`，防止第 13 槽永久锁死 |
| 帧文件 100% 写入完成、索引未提交 | 识别为 **`RecoverableOrphan`**，进入 `GalleryState::Degraded` 锁写，保留 `tx_save.bin`（含可信原 CRC 与日期/编号），供手机无线小屋 7.2 预览、导出或恢复 |
| 裸 `.raw` 完整候选（无 `tx_save.bin`） | 识别为 **`RecoverableOrphan`** 锁定保护；无原始 CRC 证明时，日期/编号严格显示「未知」，状态如实提示「文件可读取，原始完整性未确认」 |
| 索引写入后回读持续失败 | 返回 `CommitResult::Indeterminate`，保留 `tx_save.bin` 与新旧照片，锁定写入，重启后以实际落盘的最新有效索引自动对齐 |

### 5.2 A/B 索引缺失与损坏处理

- **第 1 张照片正常单索引启动（`generation == 1`）**：`missingPeerMeta == false`，正常保持 `Ready` 可拍可删。
- **第 2 张及之后某份索引完全缺失（`okA != okB && generation > 1`）**：识别为 `missingPeerMeta = true` 与 `inFallbackMode = true`，执行 `verifyFallbackSlotCrcs()` 防止旧索引误指向复用槽，并把所有未删除的非活动完整 `.raw` 保护为 `RecoverableOrphan` 进入 `Degraded` 禁止覆盖。
- **单份索引 CRC 损坏 / 截断**：回退有效份、执行流式 CRC 核对，任何未收录完整照均保护为 `RecoverableOrphan` 并锁写。
- **双份索引损坏 / 无索引但存在 `s*.raw` / 遇临时读取异常 / 遇更高未知版本**：底线锁写（`Corrupt` / `RecoveryRequired` / `Degraded`），绝不复活旧版 `meta.bin`，绝不初始化为空相册。

---

## 6. 已删除照片防复活机制（B27）

1. `deletePhotoTx()` 先写入并回读验证 36 B `/polaroids/del_s{p}.bin`（若为旧版无 CRC 照片先流式计算其 CRC），再调用 `commitMetaAB()`。
2. 若 `commitMetaAB()` 确认失败，立即回滚删除 `del_s{p}.bin`；若连回滚删除也失败则返回 `Indeterminate`（绝不向用户谎报失败却在重启后删图）。
3. 若 `commitMetaAB()` 成功但删除 `s{p}.raw` 失败，**保留 `del_s{p}.bin`** 并置位 `pendingDeleteCleanupMask`；重启 `loadAndRecover()` 先读取全部 `del_s*.bin`，在加载回退索引前先按 `(physSlot, shotNum, pixelCrc, generation <= targetGalleryGen)` 过滤掉已删条目（不计为损坏！），在 `RepairAllowed` 且 CRC 匹配时补删 `s{p}.raw` 与 `del_s{p}.bin`。
4. **复用槽位安全隔离**：`savePhotoTx()` 在复用曾删除槽位前先清除旧 `del_s{p}.bin`；且即便异常残留，由于新照片拥有更高的 `generation > targetGalleryGen` 与新的 `shotNum`，旧删除记录**绝不可能误删新照片（即使两者像素 100% 相同）**。
5. **语义边界**：本机制保障**相册逻辑删除与文件系统恢复一致性**（相册、回退、恢复列表、预览导出及缓存均无法再访问已删照片）；普通 FAT 删除不等同于 SPI Flash 底层物理安全擦除。

---

## 7. 待恢复照片用户操作闭环与满相册处理（B29）

V43.9.3 通过 [src/gallery_recovery.h](file:///home/chaoyi/projects/embedded_chip/aquarium/src/gallery_recovery.h)、[aquarium.ino](file:///home/chaoyi/projects/embedded_chip/aquarium/aquarium.ino) 与可重复构建的手机无线小屋 7.2（源文件 [tools/phone_studio.html](file:///home/chaoyi/projects/embedded_chip/aquarium/tools/phone_studio.html) + 构建脚本 [tools/build_phone_studio.py](file:///home/chaoyi/projects/embedded_chip/aquarium/tools/build_phone_studio.py) → [src/phone_studio.h](file:///home/chaoyi/projects/embedded_chip/aquarium/src/phone_studio.h)）打通完整恢复闭环：

- **后端受限接口（绝不接受任意路径，严格校验 `slot ∈ [0..12]` 与身份令牌 `s<slot>_<8位CRC>`）**：
  - `GET /gallery_recovery`：只读扫描并返回待恢复/残缺照片清单、状态文案、相册满载与腾位许可。
  - `GET /gallery_recovery_preview` / `GET /gallery_recovery_export`：核验目标为有效且未删除的 `RecoverableOrphan` 后**释放 `polaroidMutex`**，逐行读取 640 B RGB565 转 24-bit BMP 流式下发（0 字节常驻额外缓冲、每 16 行喂狗、导出中断绝不删原文件、0 索引写入）。
  - `POST /gallery_recovery_restore`：调用 `recoverSingleOrphanPhotoTx()`，防重入、防重复点击（幂等返回 `AlreadyRestored`）、拦截不确定态 `Degraded`（`hasUncertainty`）、拦截已删除照片（`DeletedPhoto`）、刷新缓存与 `polaroidGalleryCount`；全部待恢复项处理完后自动解除 `Degraded` 回到 `Ready`。
  - `POST /gallery_recovery_free_slot`（**12/12 满相册闭环**）：仅在 `canFreeSlotForRecovery()`（双索引健康、无 I/O 不确定、12 张满载且存在待恢复候选）时开放；用户先可预览/导出候选，再明确选择删除 1 张已有正式照片（12 → 11，候选照片丝毫不受影响），随后即可点击「恢复至相册」完成恢复并解除拍照保护，**彻底消除“需删图腾位却被恢复保护禁删”的死锁**。

---

## 8. 损坏照片去重统计与实时音频诊断（B28 / B30）

### 8.1 损坏照片按槽位去重（B28）

`GalleryIndexManager` 采用 16 位物理槽位图（`static_assert(GalleryPhysicalSlots <= 16)`）拆分四类指标：

- `corruptSlotMask` → `corruptPhotoCount()`：按物理槽去重，同一损坏照重复读 10,000 次计数仍为 `1`；复验通过、槽位复用或删除时立即清除对应位；重启重载归零重算。
- `uncertainSlotMask` → `uncertainPhotoCount()`：仅记录瞬时读取失败槽位，绝不误计入永久损坏。
- `totalPhotoReadFailures` / `transientPhotoReadFailures`：32 位饱和累计读取失败次数（不写 Flash）。

### 8.2 音频每槽实时诊断（B30）

[src/audio_diagnostics.h](file:///home/chaoyi/projects/embedded_chip/aquarium/src/audio_diagnostics.h) 定义 8 态 `AudioSlotState`（`Empty / Ready / Uploading / RecoveryPending / DeletePending / CleanupPending / Corrupt / Unknown`）、只读单槽探测 `inspectAudioSlot()`（仅检查 `.del` 与 16 B `.adp` 头，不整文件流读、0 写盘）及 `AudioDiagnosticsTracker`：

- 在开机恢复、`/storage_check`、重挂载以及每次 `/audio_upload`（开始/提交/中止/失败）与 `/audio_clear`（成功/失败/待确认）结束后，**O(1) 仅刷新受影响的单个槽位**，立即更新 `/health` 的 `audio.slots[5]`、`pending`、`pending_cleanup`、`corrupt_mask` 与 `io_err`，**无需重启即可看到准确状态**。
- 历史累计失败（`up_fails` / `del_fails` / `rec_runs`）与当前活跃异常严格分离；不在渲染帧循环或 `/health` 中扫描整个文件系统。

---

## 9. 历史版本兼容、迁移、回退限制与低空间策略

- **无损自动升级（无需用户手工迁移）**：
  - **V43.8（`meta.bin` 6/12 槽）**：首次正常启动非破坏迁移至 `meta_a.bin`（零像素重写，保留 `meta.bin`，存在 `meta_a/b` 后永不再复活旧索引）。
  - **V43.9 / V43.9.1 / V43.9.2（`meta_a/b.bin`，240 B `"POL9"` v1）**：100% 二进制向后兼容；旧索引不含 `tx_save.bin` / `del_s*.bin` 可直接无缝运行；旧自定义音频 `.adp` 与 `.del` 完整保留。
- **低空间冷启动（B24）**：余量 `< 192 KB` 且 `≥ 4 KB + 240 B` 时以 `RecoveryMode::DeleteOnly` 加载为 `GalleryState::DeleteOnly`，允许安全删除照片（先写 36 B `del_sX.bin` + 240 B 索引，确认后释放 153.6 KB）及自定义音乐，释放后经 `syncStoragePolicy()` 免重启切回 `Ready`。
- **回退旧固件限制**：
  - 回退至 **V43.9.2 / V43.9.1 / V43.9**：旧固件不识别 `/polaroids/tx_save.bin` 与 `/polaroids/del_s*.bin`（回退前若有未清完的删除残留或未提交候选，旧固件可能无法利用其保护语义；V43.9.1 及更早版本也不识别音频 `.del`）。
  - 回退至 **V43.8 或更早版本**：V43.8 不识别 A/B 索引且含自动格式化风险，回退前务必导出全部照片与 JSON 存档。

---

## 10. 测试覆盖范围、当前已知限制与真实硬件待验证事项

- **主机离线验证（18 套 ASan/UBSan 测试套件 + 3 轮共 13 项独立审查复现 + Node.js 解压端到端校验 + SDL2 冒烟 + ESP32-S3 编译）**：覆盖独立照片身份参考模型、21 阶段拍照断电（含相同像素与恢复期二次断电）、20 项删图防复活与同像素复用、10,000 次损坏照重复读、10,000 次随机增删读、1,000 次满相册轮换/索引缺失/CRC 损坏/复用槽断电/重复恢复/音频诊断刷新/多模块三重启生命周期。
- **当前已知限制**：
  1. FatFs + Wear Levelling 非日志化特性决定物理掉电仍存在极低概率底层 FAT 卷结构损坏风险（软件严格禁止自动格式化）。
  2. 裸 `.raw` 候选若缺少 `tx_save.bin` 无法数学证明原始拍摄内容无损，UI 已如实标注「原始完整性未确认」。
  3. 逻辑删除并非 Flash 物理安全擦除。
  4. 全部真机硬件表现（真实 ESP32-S3 `::stat("/ffat/...")`、`maxOpenFiles=6` 并发、真实拍照/删图耗时、真实手机无线恢复体验、真实物理掉电与 72h 老化）均尚未上板验证，详见 [docs/V43.9.3_HARDWARE_ACCEPTANCE.md](V43.9.3_HARDWARE_ACCEPTANCE.md)。
