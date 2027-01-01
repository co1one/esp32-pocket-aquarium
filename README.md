# 口袋蜡笔鱼缸 · Pocket Crayon Aquarium (`V43.9.3 Gallery Identity & Recovery Integrity · 相册身份校验与恢复闭环增强`)

[海底游乐园操作说明、离屏预览与真机验收清单](docs/PARK.md)

<p align="center">
  <img src="docs/live_hardware_demo.gif" width="440" alt="ESP32-S3 真机无损实拍动态鱼缸" />
  <br />
  <sub>▲ 通过 USB 伴侣 <code>--gif</code> 从 ESP32-S3-Touch-LCD-2.8 V2 真机帧缓冲录制的无损历史实景动图（V29.3 极光冬夜展示素材）</sub>
</p>

<p align="center">
  <img src="docs/showcase_gallery.png" width="640" alt="五款精绘小帽与睡莲蜻蜓、极光平顶浮冰大时钟、满月立体沙床与拍立得相册四联展" />
  <br />
  <sub>▲ 5 款 3★ 绘本小帽 + 睡莲停歇蜻蜓 · 3D 后仰水面 + 极光平顶浮冰大时钟（12/21 MON）· 满月银辉与动态 Y 序立体沙床 · 12 张永久拍立得相册</sub>
</p>

> **开发版本与已发布版本区分说明**：
> - **当前源码与网页烧录中心版本**：`V43.9.4`（在 `V43.9.3` 存储/相册闭环基础上集成 **海底游乐园 8 款小游戏/48 关** + **真 3D 泡泡大橘彩蛋** + **第 7–10 轮稳定性与体验优化**），已完成全部 **38 套**主机 ASan/UBSan + Node.js 自动化测试（含 `PK02 v7` 三轨 + 2 槽稀疏离散日历、游乐园全交互音效、轻休眠 RC 漂移容忍 RTC 跳变校验、`UltraEco`/低电全关 IMU、5 帧稳态倾斜校准、全弹窗防穿透、泡泡大橘鱼群联动、`prop_sprites`/`v4_sprites` 平面压缩位级校验、网页烧录 4 分区 SHA-256 与版本对比/`H`/`Z` 诊断、`host-build/` 隔离与并发 `test.sh`）、SDL2 离屏冒烟与本地 ESP32-S3 零警告编译（App Flash **`2,728,441 B / 3,145,728 B (86.73%)`**、静态 DRAM **`82,784 B / 327,680 B (25.26%)`**）。
> - **网页烧录中心固件（`docs/firmware/`）**：已按用户确认同步更新为 **`V43.9.4`**（`aquarium.ino.bin` `2,728,912 B`，MD5 `4e13cb9a4a41de9a27d09e9e8cca37ac`）；实机体验与真实微信客户端仍待实测验证（详见 [docs/V43.9.3_HARDWARE_ACCEPTANCE.md](docs/V43.9.3_HARDWARE_ACCEPTANCE.md)、[docs/STORAGE_RECOVERY.md](docs/STORAGE_RECOVERY.md) 与 [docs/PARK.md](docs/PARK.md)）。

基于 **Waveshare ESP32-S3-Touch-LCD-2.8 V2** 打造的独立手绘蜡笔绘本风桌面微生态鱼缸、治愈系桌搭时钟与床头微光伴睡伴侣。具备全 360° 统一 3D 立体游鱼引擎（含海洋馆风 V1 3D 微笑小白鲸、三层刚体关节 3D 小海龟、星光发光水母与三层立体沙床）、22 种统一手绘萌宠、9 大深海奇遇、四季水底风物、自平衡水草开花与水晶露珠鱼卵孵化微生态、3 色床头呼吸珍珠夜灯、板载 9.9 MB FFat 3 槽自定义留声机、12 张永久拍立得相册、「手机无线小屋」、Web Serial 网页烧录与 USB 电脑桌面伴侣；并在 **V43.9** 中完成了面向 7×24 长期运行与用户数据安全的数据守护与可靠性全面升级。

---

## V43.9.3 相册身份校验与恢复闭环专项增强（基于 V43.9.2）

在 V43.9–V43.9.2 基础上，V43.9.3 彻底解决了第四轮独立代码审查复现的 6 项数据完整性与恢复闭环缺陷（B25–B30）及联调压测暴露的额外边界问题（完整机制、生产/模拟边界与客观限制见 [docs/STORAGE_RECOVERY.md](docs/STORAGE_RECOVERY.md)）：

| 专项 | 修复要点 |
| --- | --- |
| **最新索引完全缺失保护与统一退役身份校验（B25）** | 引入 `missingPeerMeta`（`generation > 1` 后单份索引消失即进入回退保护）与统一 `inspectRetiredSlotIdentity()`：只要非活动物理槽在磁盘上存在文件，无论双份 A/B 索引是否健康，一律核验实际文件身份与退役 CRC 指纹（绝不再因单索引缺失或双索引健康跳过校验），含相同像素连续拍摄保护，同时保持第 1 张照片单索引正常启动与正常 0 像素读盘冷启动。 |
| **持久化拍照事务与完整候选照片断电保护（B26）** | 新增 [src/gallery_transaction.h](src/gallery_transaction.h) 44 字节小端 CRC32 拍照事务记录 `/polaroids/tx_save.bin`（`PTX1`）：写帧前落盘并回读校验目标槽位、序号、日期与期望像素 CRC32；写满 100% 但在索引提交前断电时（即使新照与旧退役照像素完全相同）精准识别为 `RecoverableOrphan` 锁定保护；部分写入（1%..99%）绝不入相册并在 `RepairAllowed` 安全回收残片防止第 13 槽永久泄漏。 |
| **身份绑定照片删除记录防复活（B27）** | 新增 36 字节小端 CRC32 每槽删除墓碑 `/polaroids/del_s{p}.bin`（`PDL1`），绑定 `(physSlot, shotNum, targetGalleryGen, pixelCrc)`：删除前先持久化墓碑再提交索引，物理删 `.raw` 失败时保留墓碑；重启回退旧索引先过滤已删身份（绝不复活且不误计损坏），槽位复用前先清旧墓碑，即便复用写入相同像素新照也绝不误删。 |
| **损坏照片按物理槽去重统计（B28）** | `GalleryIndexManager` 改用 16 位位图 `corruptSlotMask`（`static_assert(GalleryPhysicalSlots <= 16)`）与独立 `uncertainSlotMask`，并拆分 32 位饱和累计计数器 `totalPhotoReadFailures` / `transientPhotoReadFailures`：同一损坏照读 10,000 次损坏数恒为 `1`，瞬时 I/O 不误计永久损坏，恢复/删图/复用后自动清位。 |
| **手机无线小屋 7.2 待恢复照片完整闭环（B29）** | 新增主机可测恢复控制器 [src/gallery_recovery.h](src/gallery_recovery.h)、可重复前端源码 [tools/phone_studio.html](tools/phone_studio.html) + [tools/build_phone_studio.py](tools/build_phone_studio.py) 及 5 个受限后端接口（`/gallery_recovery`、`/gallery_recovery_preview`、`/gallery_recovery_export`、`/gallery_recovery_restore`、`/gallery_recovery_free_slot`）：支持查看、流式零额外大缓冲预览/导出、防重入恢复与 **12/12 满相册安全腾位恢复**，严拒任意路径与已删除照片，未知日期/序号诚实标「未知」。 |
| **每槽实时音频诊断刷新（B30）** | 新增 [src/audio_diagnostics.h](src/audio_diagnostics.h)（8 态 `AudioSlotState`、只读单槽 `inspectAudioSlot()` 与 `AudioDiagnosticsTracker`）：在上传开始/提交/中止、删除成功/失败、开机恢复与重检后 O(1) 实时刷新受影响槽位并输出至 `/health`（`audio.slots[5]`、历史失败与当前异常分离），无需重启且零每帧/零 `/health` 扫盘。 |

---

## V43.9.2 存储恢复边界与真实接口一致性专项增强（完整保留）

在 V43.9 / V43.9.1 基础上，V43.9.2 针对第三轮独立代码审查复现的 4 项边界缺陷（B21–B24）及 5 项联调审计发现的问题完成了根因级加固（完整机制、生产/模拟接口差异与客观限制见 [docs/STORAGE_RECOVERY.md](docs/STORAGE_RECOVERY.md)）：

| 专项 | 修复要点 |
| --- | --- |
| **真实 FFat 文件状态探测与 `errno` 分类（B22）** | 经核查固定版本 Arduino Core `3.0.7-cn` 源码，`FFat.exists()` 经 `VFSFileImpl` 分配堆内存并 `fopen()` 消耗有限句柄（`maxOpenFiles=6`），遇 `EMFILE/ENOMEM/EIO`/未挂载均统一返回 `false`。新增零堆零句柄占用探测模块 [src/ffat_file_probe.h](src/ffat_file_probe.h)，使用挂载门控 + 直接 POSIX `::stat("/ffat" + path)` + `errno` 严格区分 `Valid / NotFound / Busy / OutOfMemory / IoError / Unknown`，并在 `FfatGalleryFS`、`FfatAudioFS`、`FfatStorageBackend` 与 `AudioFlashStore` 全链路替换；未知状态绝不当作空闲槽或空相册。 |
| **相册 8 态物理槽分类与待恢复照片保护（B21）** | `GalleryIndexManager` 引入 8 态 `PhysicalSlotState`（`Empty / Active / BackupReferenced / PendingTransaction / RecoverableOrphan / ConfirmedRetired / Corrupt / Unknown`）与 CRC 指纹退役标志 `GallerySlotFlagRetired`（`1u<<1`）：索引损坏回退后检测到未收录完整照片即进入 `Degraded` 锁写，选槽 `pickSafePhysicalSlot()` 仅取 `Empty` 或 `ConfirmedRetired`（无安全槽显式报 `NoSafeSlot`，不误报空间不足、不误计 FFat 写失败）；异常回退下通过流式 CRC 比对退役指纹，兼顾 1,000+ 次满 12 张安全轮换与 14+ 张复用槽回退防覆盖；提供非破坏收编接口 `recoverOrphanPhotosTx()`（未知日期/序号标 `0`/「未知」）。 |
| **持久化音频删除墓碑 `.del` 防复活（B23）** | 为全部 5 路自定义音频槽位新增 24 字节小端 CRC32 持久化删除记录 `/audio/custom_*.del`（`ADEL`）：删除时先写并回读校验 `.del`，再依次删除 `.adp`/`.bak`/`.tmp`；即便 `.bak` 删除失败，`.del` 仍留盘并在重启 `recoverAllAudioSlots()` 第 0 阶段彻底阻止复活且尽力清理残余，清理干净后自动移除 `.del`；删除 A → 立刻上传 B → 重启流程自动收尾旧 `.del`，100% 保留新上传歌曲 B；`AudioFlashStore` 同步排除存在 `.del` 的槽位。 |
| **低空间冷启动 `DeleteOnly` 与免重启恢复（B24）** | 新增 `RecoveryMode::DeleteOnly`、`GalleryState::DeleteOnly` 与正交权限结构 `GalleryAccessPolicy`：低空间冷启动时（如剩余 100 KB ≥ `4 KB+240 B`）自动允许用户删除照片与自定义音频释放空间，同时保持禁止新增、禁止自动清理与自动烘焙；新增 `syncStoragePolicy(storageMgr)` 在删除照片或音频释放空间后无需重启即自动切回 `Ready`；升级手机无线小屋 7.1 与 `/health`（新增 `gallery.fail_reason`、`audio.pending_cleanup`）清晰展示 `DELETE_ONLY` / `NO_SAFE_SLOT` / 待恢复照片与待清理状态。 |

---

## V43.9.1 数据恢复与事务一致性专项增强（完整保留）

在 V43.9 基础上，V43.9.1 针对第二轮独立故障注入审查暴露的 4 项 P0 恢复缺陷及 6 项存储权限/维护协同问题进行了深度加固（完整机制与 FAT 客观限制见 [docs/STORAGE_RECOVERY.md](docs/STORAGE_RECOVERY.md)）：

| 专项 | 修复要点 |
| --- | --- |
| **唯一音频备份保护与幂等恢复（B11）** | `recoverAllAudioSlots()` 先只读扫描 `.adp/.bak/.tmp` 并按 `FileCheckResult` 区分缺失、瞬时 I/O 与明确损坏；仅当正式 `.adp` 100% 校验有效后才清理 `.bak`/`.tmp`；重命名或清理失败绝不删除唯一有效备份；新上传遇未完成备份现场拒绝覆盖（`RecoveryPending`）；`AudioStore::refreshFlags()` 同步改为 16B 头 + 64 位长度实校验。 |
| **非破坏性相册启动恢复与损坏锁写（B12 / B13）** | 启动 `loadAndRecover()` 严格执行**零自动删除**（不因单次索引读错回退而误删新照片，且永不复活旧版 `meta.bin`）；引入 `GalleryState` 7 态状态机在 `GalleryIndexManager` 底层实施硬写保护——双索引损坏、无索引但存在历史 `s*.raw` 或存在未知未来版本均锁定写入/删除并原样保留磁盘文件；异常回退时执行流式 CRC 复核防止物理槽复用错配，PSRAM 缓存绑定 `{physSlot, shotNum, pixelCrc}`。 |
| **显式三态提交结果与全图流式 CRC 校验（B14 / B15）** | 新增 `CommitResult`（`Success / Failed / Indeterminate`）与有界 2 次回读核对：写入后回读持续失败时返回 `Indeterminate` 并锁定写入（不谎报成功/失败、不提前删除新图或旧图），待重检或重启核对；拍照新增 **8 KB 流式读回 CRC32 校验**（无整帧 RAM 副本、每块喂狗），拦截“长度正确但中间位翻转”的静默写入损坏。 |
| **细粒度存储权限、只读零写入与维护协调（B16 / B17 / B18）** | `StorageManager` 拆分 `canRead / canCreate / canReplace / canDelete / canCommitMetadata / canRecover / canAutoGenerateAssets`：`LowSpace` 下支持安全删除自定义音乐及（余量 ≥ 4 KB + 240 B 时）删除照片释放空间；`ReadOnly / RecoveryRequired / MountFailed` 走 `RecoveryMode::InspectOnly` + 适配器写守卫确保严格 **0 写入/删除/重命名/建目录**；新增 `StorageMaintenanceCoordinator` 与 RAII `StorageAccessLease`，后台任务等待超时严格禁止 `FFat.end()` 卸载。 |
| **存储语义分离与手机无线小屋维护卡片（B19 / B20）** | 区分非破坏重挂载（`retryMount`）与受保护空白初始化（`initializeBlankStorage`，先试 `mount(false)` 并在已有有效分区时保留原数据不清空）；手机无线小屋 7.0 新增「设备存储」维护卡片（正常/低空间/需恢复自适应界面、未知项明确显示「未知」、操作中禁重入、展示服务端拒收原因、断网超时自动重查 `/health`、HTTP 202 待确认提示，且仅在 `MOUNT_FAIL` 时显示高危空白初始化区）。 |

---

## V43.9 可靠性与数据完整性核心升级（完整保留）

| 专项 | 升级机制与设计要点 |
| --- | --- |
| **FFat 禁止自动格式化与存储状态机（B01）** | 彻底移除启动路径的 `FFat.begin(true, ...)` 自动格式化行为，统一收口至 `StorageManager`（`src/storage_manager.h`），支持非破坏性挂载重试与 7 态状态机（`Uninitialized / Mounting / Ready / ReadOnly / MountFailed / LowSpace / RecoveryRequired`）。挂载失败或空间不足时绝不清空用户目录或陷入无限重启，自动降级屏蔽写入并保持鱼缸基础功能可用；全新未初始化分区或确需重建时，须由用户在「手机无线小屋」显式确认（携带确认令牌 `CONFIRM_FORMAT_FFAT`）后方可执行初始化。 |
| **音频事务式安全上传与崩溃恢复（B02）** | 全部 5 路自定义音频槽位（`bgm` / `bgm2` / `bgm3` / `alarm` / `greet`）由 `AudioUploadSession`（`src/audio_upload_session.h`）统一接管：校验存储状态/槽位合法性/剩余空间 → 流式写入独立 `.tmp` → 跨分块完整校验 `AdpHeader`（Magic、版本、采样率、声道、采样数、文件大小与防整数溢出）→ 保留原文件为 `.bak` 恢复副本 → 提交正式 `.adp` 并重新全流式校验 → 清理临时文件。任意阶段失败/断网/取消均保留原音频完整可用，并返回明确中文错误原因；开机自动执行 `.adp → .bak → .tmp` 崩溃恢复。 |
| **固定物理槽位 + A/B 双份 CRC32 拍立得相册（B03）** | 由 `GalleryIndexManager`（`src/gallery_index.h`）重构为 13 个固定物理槽位（`s0.raw`..`s12.raw`，保证 12 张满槽覆盖旧图时新图未提交前旧图仍完好）与 `meta_a.bin` / `meta_b.bin` 双份小端序列化 CRC32 索引（Magic `"POL9"`，防结构体对齐漂移与代数回绕）。**删除任意照片仅提交新索引并回收该槽，O(1) 不重写其余照片**；保留延迟加载避免冷启动同步读全图；开机自动非破坏性迁移旧版 6 槽（`POL7`）与 12 槽环形（`POL:`）相册（新索引校验提交前绝不删除旧文件）；保存失败弹出 `SAVE FAIL - RETRY` 且不误增计数或编号。 |
| **翻面息屏唤醒与三档省电唤醒策略（B04 / B05）** | 由 `SleepWakeController`（`src/sleep_policy.h`）重构息屏原因（`ManualKey / ManualTouch / AutoIdle / FaceDown / LowBattery / Shutdown`）与唤醒状态机：手动按键/触摸息屏绝不因翻面误唤醒；低电量保护优先级高于一切普通唤醒；纯电池 Light Sleep 8 秒定时巡检唤醒后若检测到疑似翻回正面，自动暂缓下次休眠并开启 **850 ms 连续 IMU 姿态观察窗口**（单步 dt 上限 100 ms、须连续 ≥ 280 ms 且 ≥ 4 帧有效正向采样方确认亮屏，防单次颠簸误触）。经核实 Waveshare 2.8 V2 硬件原理图与官方驱动，**QMI8658C 的 INT1/INT2 未连接至 MCU GPIO**，故诚实采用方案 B，提供持久化至 NVS 的三档唤醒策略：**灵敏（`WK:SEN`，保持低频连续 IMU 采样支持软件双敲，耗电较高）/ 均衡（`WK:BAL`，默认，息屏 45s 内支持双敲，之后进 Light Sleep）/ 省电（`WK:ECO`，尽快进 Light Sleep，优先按键与触摸唤醒）**。 |
| **手机预览与正式相册彻底隔离（B06）** | 移除打开「手机无线小屋」时在空相册下伪造第 0 张临时照片的逻辑；空相册时手机端明确展示「当前还没有照片，拍下第一张鱼缸照片吧」，实时画面预览走独立 `/photo.bmp?live=1` 路径，绝不改写相册数量、头指针、`totalShots` 或触发 Flash 写入。 |
| **FreeRTOS 互斥锁与双核并发加固（B07）** | 引入轻量级 RAII 锁守卫（`src/concurrency_guard.h`）确保所有互斥锁/信号量必须检查获取结果且仅持有者释放；跨核共享状态全部由 `volatile` 迁移为 `std::atomic`；全部 `xTaskCreatePinnedToCore` 校验返回值并在失败时释放资源；移除无上界 `while(...)` 后台任务等待循环，改为带超时的协作取消。 |
| **32 位时间回绕与长期运行精度（B08）** | 引入无符号回绕安全时间原语（`src/time_utils.h`：`diffMs/Us`、`elapsedMs/Us`、`ArmedTimestampMs`、`ArmedDeadlineMs`、`MonotonicClock64`、`FallbackEpochClock`），消除 `nowMs < deadline` 比较及以 `0` 作为未初始化哨兵（覆盖 `TouchDoubleTapWake`、`Touch_CST3530`、`AquariumDragGesture`、`FishGuide`、`PowerManager`、`WifiWeather` 等）；后备系统时钟按小时重锚，避免 49.7 天溢出。 |
| **NVS 存档可靠性与轻量级健康诊断（B09 / B10 / 诊断）** | 引入 `NvsPersistenceTracker`（`src/persistence_guard.h`）统一检查全部关键 NVS 写入返回值、失败保留对应脏位并按 `10s → 20s → 40s → 60s` 指数退避重试，区分正常关机（1.5s）与极低电硬断电（450ms）时间预算；新增零堆分配 9 大类设备健康诊断（`src/diagnostics.h`，支持 `/health`、串口 `H`、板端诊断卡与手机无线小屋健康面板，绝不输出 Wi-Fi 密码或私人内容，不每帧扫描文件系统）。 |

---

## 编译资源占用与验证状态（最新 V43.9.4 + 第十轮实测 vs 第六轮基线）

| 指标 | 第六轮基线 | 当前实测（含 3D 泡泡大橘 + 第 7–10 轮修复与贴图压缩） | 说明 |
| --- | --- | --- | --- |
| ESP32-S3 App 固件大小 | `2,736,893 B / 3,145,728 B (87.00%)` | **`2,728,441 B / 3,145,728 B (86.73%)`** | 距 3 MB 上限余 **`417,287 B`**（较第 9 轮 `2,792,105 B` 净降 **`-63,664 B`**，含新功能后低于第六轮基线） |
| ESP32-S3 静态 DRAM | `81,624 B / 327,680 B (24.91%)` | **`82,784 B / 327,680 B (25.26%)`** | 空余 `244,896 B`（第 10 轮仅 `+8 B`）；OPI PSRAM 一次性解码贴图约 `124 KB`（占 8 MB 约 1.5%） |
| 编译警告（主机 + ESP32） | `0` 警告 | **`0` 警告** | Arduino Core `3.0.7-cn` + `g++ -Wall -Wextra` |
| 主机 ASan/UBSan + Node.js 测试 | `28` 套件全通过 | **`38` 个独立套件全通过** | 新增 `bubble_cat_test` 与 Round 7–10 共 8 套 C++/JS 回归；并发 `test.sh` 全量耗时约 **`2m15s`**（原串行 `6m23s`） |
| SDL2 离屏冒烟测试 | 通过 | **通过** | `SDL_VIDEODRIVER=dummy ./simulate.sh --smoke-test` |
| 真机与真实微信客户端实测 | —（历史版本数据不复用） | **待真机验证** | 本次未授权烧录、未在真实微信客户端与真机串口上实测，详见 [docs/V43.9.3_HARDWARE_ACCEPTANCE.md](docs/V43.9.3_HARDWARE_ACCEPTANCE.md) 与 [docs/PARK.md](docs/PARK.md) |

### 已知限制与未验证项

1. **Light Sleep 双敲唤醒受硬件限制**：Waveshare ESP32-S3-Touch-LCD-2.8 V2 未将 QMI8658C 的 `INT1`/`INT2` 接至 MCU GPIO，因此进入真正 CPU/I2C 暂停的 Light Sleep 后，无法纯靠 IMU 硬件中断瞬时捕获双敲；需要全程双敲唤醒时请在设置或手机小屋切换至「灵敏（`WK:SEN`）」模式（代价为息屏维持低频 IMU 轮询，待机耗电高于均衡/省电模式）。
2. **Light Sleep 期间翻面唤醒最坏延迟**：在「均衡/省电」模式下进入 Light Sleep 后，MCU 每 8 秒定时巡检一次姿态，因此翻回正面的最坏唤醒延迟为 **约 8.45 秒**（≤ 8 秒休眠周期 + 280–450 ms 连续多帧姿态确认），并非瞬时唤醒；未进入 Light Sleep 时（45 秒内或灵敏模式）确认耗时约 350 ms。
3. **主机故障注入不能替代真实 Flash 掉电测试**：当前已通过可控文件系统测试替身完成全阶段故障注入与模拟断电恢复验证，但真实 SPI Flash 扇区擦写中途掉电与 FFat FAT 表底层表现仍需在具备完整备份的专用测试板上另行授权实测。
4. **全部硬件实测项待真机验收**：包括纯电池冷启动、V43.8 防回归（纯电池误充电与相机抓拍）、真实休眠电流、24h/72h/7d 老化以及旧设备无损升级迁移，均已完整登记于 [docs/V43.9_HARDWARE_ACCEPTANCE.md](docs/V43.9_HARDWARE_ACCEPTANCE.md)。

---

## 硬件配置与正确开关机

开发板：**Waveshare ESP32-S3-Touch-LCD-2.8 V2**（16 MB QIO Flash `app3M_fat9M_16MB`、8 MB OPI PSRAM、320×240 ST7789、CST3530 电容触摸、QMI8658C IMU、PCF85063A 硬件 RTC、PCM5101A I2S 音频 DAC）。完整电路与备份校验见 [HARDWARE.md](HARDWARE.md)。

### 电源按键与唤醒操作（侧边 `Key_BAT` / `GPIO6`）
- **开机**：纯电池状态下短按/按住侧边电源键约 0.5–1 秒；接入 USB 会自动开机（`setup()` 最前端锁存 `GPIO7 BAT_Control = HIGH`）。
- **息屏 / 亮屏**：运行中**短按**电源键，或在 **设置 → 电量卡（Tab 0）** 轻点 **`[息屏]`**，自动落盘最新进度并柔和淡出息屏；再次短按、**手指双击黑屏中央**，或在允许 IMU 轮询的唤醒策略/窗口内**双敲机身**即可亮屏。
- **翻面息屏与唤醒**：将屏幕**扣面朝下**平放约 1.2 秒自动息屏，翻回正面后自动唤醒（纯电池进入 Light Sleep 后将在下一次 8 秒巡检的 850 ms 姿态确认窗口内恢复；手动按键/触摸息屏不受翻面影响）。
- **唤醒策略切换（设置 Tab 0 `WK:SEN/BAL/ECO`、手机无线小屋或串口 `K0/1/2`）**：
  - `灵敏 (WK:SEN)`：纯电池息屏不进 Light Sleep，保持低频 IMU 轮询，支持随时双敲与快速翻面唤醒（待机耗电较高）；
  - `均衡 (WK:BAL)`（默认）：息屏前 45 秒支持双敲，满 45 秒进入 Light Sleep（按键/触摸瞬醒，翻面与闹钟按 8 秒巡检恢复）；
  - `省电 (WK:ECO)`：息屏 10 秒后尽快进入 Light Sleep，优先按键、触摸双击与定时器唤醒，功耗最低。
- **安全关机**：**长按侧边电源键约 3 秒**，或在 **设置 → 电量卡（Tab 0）** 按住红色 **`[长按关机]`** 按钮 **1.8 秒**，弹出晚安动画与「今日陪伴小结」，在安全时间预算内保存全部存档后释放 `BAT_Control`（纯电池硬件断电；USB 供电转低功耗软关机待机）。

---

## 功能全景（完整保留原有体验）

- **22 种统一蜡笔绘本萌宠 & 统一 360° 3D 渲染**：18 种常驻萌宠 + 4 种隐藏神秘访客（星光小水母、樱花美西螈、微笑小白鲸、冰海叶海龙）；完整保留 V43.7 海洋馆风 V1 3D 小白鲸、三层刚体关节 3D 小海龟、三层立体沙床、方案 A 自由纵深贴地掉落、3★ 亲密度与 6 款帽饰（含小螃蟹统一帽饰、寄居蟹不戴帽）、双鱼繁殖/鱼苗毕业与 9 大深海奇遇。
- **桌搭大时钟、3 色床头夜灯、专注计时与 6 档声景**：4 款横滑可换大时钟、3 色呼吸珍珠夜灯、番茄钟与近 7 日专注柱图、日出唤醒闹钟、四时段海窗色温、5 大实况天气与 6 档温润声景（含 3 槽自定义留声机自动连播与 I2S 静音自动门控）。
- **手机无线小屋与 12 张永久拍立得相册**：ISO-18004 二维码直连，提供 3★ 头饰换装、12 项布景开关、独立实时画面刷新（不污染相册）、远程亮度/音量/天气/唤醒模式控制、5 槽事务式音频上传与单槽删除、12 张无损 BMP 相册浏览下载、手账纪念卡、JSON 备份恢复、A/B 安全无线 OTA 以及 V43.9 新增的**9 大类设备健康诊断与存储状态/手动初始化面板**。
- **泡泡大橘**：每次来访随机选择一种表现，约 5% 从屏幕边探头再缩回，约 3% 头顶小芽，约 2% 挥爪送爱心，其余正常游入。出现间隔不变，彩蛋可用相机抓拍。
- **小螃蟹**：轻点后先跳起再钻入沙中，约 3.2 秒后重新探出。躲藏时连点不会重置动画。
- **手机小屋**：打开小屋后保持设备在此页面。若鱼缸已联网，手机连接同一个 Wi-Fi。若屏幕显示热点，连接 `Aquarium-28`（密码 `12345678`），提示无互联网时选择保持连接。之后用手机相机扫码，或在浏览器地址栏输入屏幕上的完整 `http://` 网址。轻点鱼缸屏幕会关闭小屋。
- **拍立得**：轻触顶部电量与时钟之间的相机即可抓拍。水面连续点击只投喂，手机遥控和快捷菜单同样直接抓拍。保留纯电池防误充电判定。

---

## 模块化代码架构

```text
aquarium/
├── aquarium.ino            # ESP32-S3 硬件主循环、双核异步推屏、持久化协调、后台同步与手机无线小屋
├── Display_ST7789.*        # ST7789 横屏旋转与 80MHz SPI2 GDMA Ping-Pong 双缓冲驱动
├── Touch_CST3530.*         # CST3530 电容触控驱动（并行非阻塞复位，V43.9 消除 0 哨兵）
├── src/
│   ├── ffat_file_probe.h   # [V43.9.2 B22] 零堆零句柄占用 POSIX ::stat("/ffat"+path) + errno 统一探测层
│   ├── storage_manager.h   # [V43.9–V43.9.2 B01/B16/B24] 统一 FFat 状态机、细粒度/正交权限与 DeleteOnly 策略
│   ├── audio_upload_session.h # [V43.9–V43.9.2 B02/B11/B23] 5 槽事务上传（.tmp/.bak/.adp）+ 持久化 .del 删除墓碑与幂等恢复
│   ├── audio_diagnostics.h # [V43.9.3 B30] 8 态每槽只读音频诊断与 O(1) 实时跟踪器
│   ├── gallery_transaction.h # [V43.9.3 B26/B27] 44B tx_save.bin 与 36B del_s{p}.bin 持久化相册事务记录
│   ├── gallery_index.h     # [V43.9–V43.9.3 B03/B12-B15/B21/B24-B28] 13 槽身份校验、A/B 索引、防复活与去重损坏位图
│   ├── gallery_recovery.h  # [V43.9.3 B29] 待恢复照片扫描、身份令牌校验、满相册保护与零堆 JSON 输出
│   ├── sleep_policy.h      # [V43.9 B04/B05] 息屏原因、850ms 翻面姿态确认窗口与三档唤醒策略状态机
│   ├── concurrency_guard.h # [V43.9 B07] RAII 互斥锁守卫与超时安全原子等待
│   ├── time_utils.h        # [V43.9 B08] 无符号回绕安全时间差/截止期、64 位单调时钟与后备历法时钟
│   ├── persistence_guard.h # [V43.9 B09] NVS 脏位保留、指数退避重试与关机时间预算跟踪器
│   ├── diagnostics.h       # [V43.9] 零堆分配 9 大类设备健康快照与 JSON 序列化（零凭据泄露）
│   ├── scene.h / scene.cpp / scene_*.hpp / fish_3d.hpp  # 3D 渲染、物理生态、奇遇与 UI 场景核心
│   ├── audio_store.h / audio_synth.h / audio_pcm5101.h  # IMA-ADPCM 烘焙、合成器与 Core 0 I2S 任务
│   ├── polaroid_store.h / phone_studio.h / mini_qr.h    # 相册诊断视图、压缩前端小屋与二维码
│   ├── fish_guide.h / grass_drag.h / daylight.h         # 图鉴设置状态机、拖放手势与昼夜历法
│   ├── motion.h / qmi_motion.h / power_*.h              # 6 轴 IMU、电源键与电量/省电逻辑
│   └── progress_state.h / wifi_weather.h / *_data.h     # 版本兼容 NVS 存档、联网同步与精灵资源
├── tests/
│   ├── scene_test.cpp      # 111 组核心场景与全功能 ASan/UBSan 回归单测
│   ├── storage_test.cpp    # [V43.9] 存储状态机、挂载重试、零自动格式化与显式令牌初始化测试
│   ├── gallery_test.cpp    # [V43.9] 相册生命周期、0 重写删除、旧版迁移、断电故障注入与 10k 压测
│   ├── audio_upload_test.cpp # [V43.9] 5 槽跨分块头校验、全阶段故障回滚、崩溃恢复与 1k 压测
│   ├── sleep_policy_test.cpp # [V43.9] B04 翻面唤醒、B05 三档策略、边界保护与 10k 休眠唤醒压测
│   ├── time_wrap_test.cpp  # [V43.9] 0xFFFFFF00..0x00000100 回绕、0 哨兵、150 天时钟与 30 天重锚测试
│   ├── tests/support/      # [V43.9.1] 共享故障注入文件系统（FaultyGalleryFS / FaultyAudioFS / 写操作计数器）
│   ├── recovery_regression_test.cpp  # [V43.9.1] B11–B15 正式回归测试（唯一备份/瞬时读错/双损锁写/三态提交/流式CRC）
│   ├── transaction_recovery_test.cpp # [V43.9.1] 全阶段模拟断电、恢复期二次断电及万级不变量压测
│   ├── storage_permissions_test.cpp  # [V43.9.1] B16 低空间释放、B17 只读零写、B18 维护超时禁卸、B19/B20 校验
│   ├── production_fs_semantics_test.cpp # [V43.9.2] B22 POSIX stat+errno 分类、真实探测、14 场景与 2k 探测故障
│   ├── storage_integration_test.cpp  # [V43.9.2] B24 14 档低空间边界、B23 5 槽删除/重传与 1k+1k 跨模块集成压测
│   ├── recovery_lifecycle_test.cpp   # [V43.9.2] B21 场景 A–G、1k 满相册轮换、1k 回退保护与 1k 完整生命周期压测
│   ├── gallery_identity_test.cpp     # [V43.9.3] B25/B26 照片身份参考模型、21 阶段拍照断电、同像素与 5k 压测
│   ├── gallery_delete_recovery_test.cpp # [V43.9.3] B27 20 项防复活、同像素槽复用、1k 防复活与 10k 随机增删读
│   ├── gallery_orphan_recovery_test.cpp # [V43.9.3] B28 10k 去重读取 + B29 手机恢复闭环/满相册腾位/1k 重复点击
│   ├── audio_diagnostics_test.cpp    # [V43.9.3] B30 12 项实时音频诊断场景、0 写入体检与 1k 刷新压测
│   └── v4392_regression_test.cpp     # [V43.9.3] 三轮独立复现增强回归（B11-B14、B21-B24、B25-B28）
├── docs/
│   ├── STORAGE_RECOVERY.md           # [V43.9.3] 照片身份、持久化事务、防复活、恢复闭环、诊断与 FAT 限制说明
│   ├── V43.9.3_HARDWARE_ACCEPTANCE.md # [V43.9.3] V43.9.3 专项真机验收清单
│   ├── V43.9.2_HARDWARE_ACCEPTANCE.md # [V43.9.2] V43.9.2 专项真机验收清单
│   ├── V43.9.1_HARDWARE_ACCEPTANCE.md # [V43.9.1] V43.9.1 专项真机验收清单
│   ├── V43.9_HARDWARE_ACCEPTANCE.md  # [V43.9] 基础可靠性真机验收清单（48 项）
│   ├── firmware/           # 网页烧录中心已发布固件（当前保持 V43.8 未覆盖）
│   └── index.html / app.js / styles.css / live_hardware_demo.gif / showcase_gallery.png
├── simulator/              # SDL2 桌面实时模拟器
└── tools/                  # 精灵/字库生成脚本、phone_studio.html + build_phone_studio.py 与 USB 伴侣
```

---

## 构建、测试与串口调试

### 日常命令
```sh
./test.sh       # 运行全部 18 个套件（182 组）主机 ASan/UBSan 单测/故障注入/压测 + SDL2 离屏冒烟
./build.sh      # 使用 Arduino CLI (ESP32 Core 3.0.7-cn) 编译固件至 ./build/
./simulate.sh   # 启动 SDL2 桌面实时模拟器（鼠标互动、方向键倾斜、M 晃动、N 昼夜、1-7 奇遇、空格暂停）
./preview.sh    # 导出离线原尺寸 PNG 预览图集
```

### USB 串口调试指令（`115200 bps`）
- `H`：**[V43.9 新增]** 输出 9 大类单行 JSON 设备健康诊断（版本、运行时间、重启原因、FPS、SRAM/PSRAM、FFat/相册/NVS/电源/休眠/音频状态，绝不含 Wi-Fi 密码）
- `K0` / `K1` / `K2`：**[V43.9 新增]** 切换唤醒策略（`0=灵敏` / `1=均衡` / `2=省电`）并持久化至 NVS
- `TYYYY-MM-DD HH:MM` 或 `THH:MM`：直接写入校准板载 PCF85063A 硬件时钟
- `W<SSID>|<PASS>`：保存 Wi-Fi 凭据并立即触发一次联网对时与实况天气同步
- `E<tempC>,<weatherKind>` / `F<minC>,<maxC>,<rainPct>`：推送室外实时温度天气 / 今日最高最低温差与降雨概率
- `Q`：即时输出单行 JSON 实时硬件与生态状态（供 `pc_companion.py --status` 解析）
- `P`：流式导出当前真机 320×240 无损 RGB565 帧缓冲（供 `pc_companion.py --shot` 存图）
- `N[ASCII_TAG]`：唤出信使小鱼贴玻璃冒爱心并展示短提醒标签
- `S` / `V<0..100>`：立即触发后台异步联网同步 / 设置音量并持久化
- `R` / `D` / `Z`：IMU 屏幕右边框朝下校准 / 下边框朝下校准 / 重设平放中立点
- `X`：清空鱼缸养殖与图鉴缓存（软重置，保留 Wi-Fi、时钟与 IMU 校准）

更多详细历史迭代与硬件记录见 [CHANGELOG.md](CHANGELOG.md)、[PROGRESS.md](PROGRESS.md)、[HARDWARE.md](HARDWARE.md)、[docs/STORAGE_RECOVERY.md](docs/STORAGE_RECOVERY.md) 与 [docs/V43.9.3_HARDWARE_ACCEPTANCE.md](docs/V43.9.3_HARDWARE_ACCEPTANCE.md)。
