# 交接文档 — 2026-12-22（本机收工）

给换到另一台电脑继续的人（或 agent）。这份文档**要推到仓库里**，否则另一台机器读不到。

---

## 一、环境与入口

| 项 | 值 |
| --- | --- |
| 仓库 | `Ruomengsiming/skyward-xuanyuan`（main，去敏化后历史） |
| 本机 checkout | WSL `~/build/skyward-xuanyuan`（Ubuntu-24.04） |
| Windows 工作面 | `E:\MiMoProject\Xiaomi15Ultra`（**非 git**，657 MB 研究工作面，只作素材来源） |
| NDK | `~/android-ndk-r29`（本机曾缺 `linux-x86_64/bin`，已从 `ndk-r29-linux.zip` 补回，含 21 个软链） |
| GitHub token | `E:\MiMoProject\Xiaomi15Ultra\port\github-token` — **绝不入库**；`_andrel_token.sh` 会把它注入构建产物 |
| 设备 | 小米 15 Ultra `22ddc3a6`（xuanyuan）。**`7395f737` 是 MIX 4，绝对不要碰**，两台可能同时在线，命令必须显式 `-s` |

**换机器接续的规矩**（仓库 `docs/STATUS.md` 已有，这里重复）：开工 `git pull --ff-only`，收工 `git push`；未完成走 WIP 分支 commit，不用 `git stash`（不跨机）。

---

## 二、本轮已合入 main 的东西

`main` = `d1b581f`。按时间顺序：

| PR | 内容 |
| --- | --- |
| #1 | `docs`：KSU LKM 支线结论、WLAN/安全元件根因、双槽刷写 |
| #2 | `fix(charging)`：开机第一帧被 `charging::start` 同步 raise 挡了 92.8 秒 → 两次 raise 都放线程 |
| #3 | `fix(ipa)`：`PUT_RT_TBL` 载荷改与 `GET` 同构 + `rules in HW` 判别器 + `install` 幂等；`docs` 把 P1 从"已确认故障"降为"未证实假设" |
| #4 | `fix(ipa)`：判别器按 `rule_idx` 计数（本内核印 `rt_tbl_idx` 不印 `rt_tbl_hdl`，旧计数恒为 0） |
| #5 | `fix(ipa)`：下行规则改装到"下行到达的那条管"，client 改为**探测**而非硬编码 |
| #6 | `feat(ipa)`：`--flt-probe` 一次性探测 16 个 client 哪些接受规则 |
| #7 | `fix(cellular)`：`sim()` 绑定卡未就绪时回退到已就绪的卡，`bind()` 跟随实际用卡 |
| #8 | `feat(cellular)`：打印 `OpenDataPort` 回复、`SetDataFormat` 后回读、握手检索从 4 个关键词扩到 12 个 |
| #9 | `feat(cellular)`：`--port-probe` 一次 dial 试 7 种 `OpenDataPort` 请求形状，**判据换成"`GetDataFormat` 能否回读"** |
| #10 | `fix(cellular)`：修正两处读错 TLV——`data_port` 不再读规范里不存在的 port id；`data_format` 改从 `0x11` 读链路层协议（`0x02` = raw-ip） |

另有两次 `docs` 提交：交接文档建立、`/data` 落盘与通知流程。

---

## 三、蜂窝：已确认的事实（别重复验证）

### 判据（这条最重要）

**唯一可用的下行判据是 `rmnet_*` 的 `rx_packets`（分地址族）。** 下面四个在**健康**的 Android 链路上同样是假的，全部已证伪：

- `wan_rx` —— 实测 Android 上 `hw_tx=466763`、`tx_compl=468620`、搬了 1.74 GB，而 `wan_rx=0`
- `APPS_WAN_CONS drop_packet_cnt` —— `enable_drop_stats` 是 `--w--w----` 写专用，读回 `Invalid argument`，统计根本没开
- `tbl_ref` —— 健康链路上四张表全为 0
- `ipa3_rt_read_tbl_from_hw ... invalid rt tbl addr` —— 健康链路上照样出现

`docs/STATUS.md` 的"判据要点"里本来就写了要用 `rx_packets`，但 P1 的结论却是用 `wan_rx` 写的——**这是自相矛盾，已在 PR #3 修正**。

### 下行到底卡在哪（当前最有力的证据）

- **规则能进硬件**：`rules in HW = 1 (before 0, after 1; rt_tbl_idx: {12:1})`
- **拓扑是对的**：`endpoint: rmnet_ipa0 reports endpoint 1 on pipes 2/24`；`ipa_dflt_wan_rt`（tbl 12）是 `dst:35 → ep:24`、`hdr_ofst:0`、`attrib_mask 00000002/00000000`，**与 Android 逐字段相同**
- **链路是通的**：mux 绑定、聚合格式、地址、默认路由、modem 报 `connected` 都有；回退到 `PIPES=(2,20)` 没有发生
- **但下行仍 0**：绑接口 ping `5 sent / 0 received`，`rxPackets 0→0`，`txPackets` 正常增长
- **16 个持有 pipe 的 client 里只有 4 个接受规则**：`12→6`、`18→1`、`34→2`、`52→12`；其余 12 个一律 `EPERM`，**含 `35→24`（APPS_WAN_CONS，路由表指向的消费端）与 `53→22`**

**结论**：过滤规则的位置基本可以排除（装在 `12` 上拓扑正确、规则确实进了硬件、下行仍 0）。`EPERM` 落在 CONS 端大概率是正常的——过滤规则本来就只加在生产端。**方向应转向 modem 那一侧没把下行送进 IPA。**

`hdr_ofst:18` 那个假设**已证伪**：它属于 `COMRTBLLANv4`（tbl 13），不在 WAN 路径上；`ipa_dflt_wan_rt` 两侧都是 `hdr_ofst:0`。

**请求形状也已排除**：`--port-probe` 试了 7 种 `OpenDataPort` 请求形状**加基线**，`GetDataFormat` **一律回 `QMI_ERR_48`**——**包括形状 E，也就是 dial 自己在用、上行一直靠它跑的那个**。所以形状不是原因；同时也说明 `GetDataFormat` 不适合当"端口是否存在"的探针，它不区分形状。

**剩下的硬信号**：IPA `msg` 表 **62 项全部 `W:0 R:0`**（Android 正常态是 `msg[39: IPA_SET_MTU] W:41 R:41`）。驱动与 modem 固件整次开机零交互。

### 新阻塞：recovery 里 modem 注册不上（2026-12-23 实测）

三次尝试**全部**卡在注册闸门：`registration=not registered packet=detached **radio=none**` 持续 75 秒后放弃，**从未发起数据呼叫**。所以 `data-port:` / `format:` 两行根本没执行到，**PR #10 的两个回读修正至今未被真机验证**（对照基线：修正前是 `... names no port id at all` 与 `... its link layer protocol is no link layer protocol named at all`，新版输出必须与这两句不同）。

关键对照：**同一台手机在 Android 里双卡 `LOADED,LOADED`、`LTE,NR_SA` 都注册上了**。所以 modem 与 SIM 本身没坏，问题在 recovery 这条路径上。

而且**之前几轮 recovery 是能注册的**（`radio=lte`，4 秒成功），所以这不是结构性缺陷，是状态相关。

两个互斥候选，**尚未定**：

- **A（优先）**：recovery 里 slot 1 卡在 `initializing (0 tries)`，而 Android 里它是 `LOADED`；之前成功那几轮恰恰是 slot 1 就绪时。这条能解释"为什么以前能、现在不能"。
- **B**：运营商软件配置（carrier MBN / QMI PDC `0x50`）没被激活。dmesg 显示 `tftp_server` 确实读了硬件射频配置 `/vendor/modem_firmware/image/modem_pr/mcfg/configs/mcfg_ddr/rf/rf_config_1205_0_0.mbn`（**文件存在**，该目录共 41 个），所以不是文件缺失；但 `mcfg_sw`（运营商软件层）只有 `generic` 加几个 txt，而那一层在 Android 上靠 PDC 主动激活。这与 MIX 4 那条线早前的结论一致。缺点是解释不了"以前为什么能通"。

另：modem 首次启动会失败（`request_firmware failed: -2` → `Boot failed: -2`），靠 `remoteproc-retry` 才 `is now up`；**冷启动时 dial 必被注册闸门拒，脚本要带重试（3 次、间隔 15 s）**。

### 三个可直接用的抓手

1. **`WDA 0x0020 SetDataFormat` 与 `DPM 0x0020 OpenDataPort` 的参数**（`cellular.rs:2847` / `2879`）是否让 modem 认为下行该走这条管
2. **modem↔IPA 握手为什么只留下一行 `register to IPA`**——`ipa-stats-after` 找握手只找到它
3. **`ipa-stats` 读不到 CONS pipe**（日志原话：`names no CONS pipe, holding no reading this knows`），所以下行侧计数一直是盲的，这个诊断盲区本身该补

---

## 四、其它已定的结论

- **充电**：投票在写、回读成功，**但电池仍不进电**（用户真机判定为最终答案）。recovery 里 `usb/current_now` 读到 **0 µA**，而 Android 里同节点约 890 mA —— **这条判据在 recovery 里可能根本不成立**。原装充电器对照实验仍挂着；上游 PR（`kirklin/skyward` #142）仍 open，其正文自己写着 xuanyuan 的 900 mA "still being confirmed"。
- **开屏卡顿已修**：`bring_up` 末尾的 `charging::start` 把第一次 raise 跑在启动线程上，实测挡住第一帧 92.8 秒（`recovery up` 3.06s → `the pages speak` 101.75s），而 adb 10.9s 就绪。两次 raise 已放同一线程。
- **手工 KernelSU LKM 路线不可行**：stock 内核不导出约 35 个 SELinux/LSM/audit 符号，`insmod` 在符号解析阶段被拒。结论在 `docs/sukisu.md` §9。**不要恢复 `docs/kernelsu.md`**（它在 Magisk 移植时被有意删除）。
- **WiFi 开关能否活过刷机：不稳定**。同一天两轮，一轮刷完变回 `true`，一轮保持 `false`。每次进 recovery 都要实测，不能假设。
- **解密没有坏**。首页显示"已解密"，dmesg 里零行 `refuse`，`secure_element` 与 `weaver_hal` 都注册成功。用户拍板：能用就不追。

---

## 五、SIM / 双卡（进行中的改动）

真机实测，卡状态在两次尝试里完全相同，唯一变的是绑哪张：

```
dial: subscription 2  →  slot 1 ready (3 tries); slot 2 initializing (0 tries)  →  失败（等满 90s）
dial: subscription 1  →  slot 1 ready (3 tries); slot 2 initializing (0 tries)  →  成功（waited 0 s）
```

**不是"卡槽轮换"**（我先前判断错了）：是 **slot 2 一直卡在 `initializing (0 tries)`**。用户解释是信号——他那个位置电信一般只到 4G、移动能到 5G，注册快慢有别；**注册配置默认偏 5G，实际 4G 注册更快**（实测成功的那次 `radio=lte`）。

代码缺口：`sim()`（`cellular.rs:1966`）只等绑定那张，**等不到就失败、不回退**；`bind()`（`cellular.rs:2274`）把数据通路绑死到该 subscription。所以"某张卡慢"被放大成"dial 必然失败"。

**改动要点**（`fix/sim-ready-fallback`）：绑定卡未就绪且另一张 `ready` 就换卡并明确报告；**`bind()` 必须跟着换**（`dialing()` 里 `sim()` 只返回 `String`，选定卡要传回来）；`pin_required`/`puk_required`/`blocked` 仍必须 bail；两张都 ready 优先用绑定的。

**双卡适配（P4）本身仍未做**：subscription 切换 UI、两槽分别拨号、APN 按卡区分都还没实现。

---

## 六、操作要点（踩过的坑）

### 调试产物一律落 `/data`，不要落 `/tmp`

**modem 会把 recovery 带崩重启**，而 `/tmp` 是 tmpfs——崩一次，脚本和日志一起没，这一轮等于白跑。所以固定成这个流程：

1. **先进 recovery**（`device_reboot`，target=recovery）。解密只能在 recovery 自己的解密页里做——进之前用户什么也做不了，所以不能提前问。
2. **进去之后、执行任何操作之前，立即推选项**（用 `question` 工具，会推到手机，可直接在手机上选）。理由很实际：**用户不会自己知道手机什么时候进了 recovery**。agent 默默进去、默默等、或者默默改道用 `/tmp`，用户都无从判断，结果就是两边错位——agent 以为用户不想配合，用户以为 agent 还在准备。

   - 「我现在解密并挂载 `/data`，确认后你再开始」
   - 「直接用 `/tmp`，接受崩溃丢日志」
   - 「暂停」

3. **用户确认之后才开始跑**：确认前不跑 dial、不写 `/tmp`、不改道。执行前再查一次 `/data` 是否已挂载且可写：读 `/proc/mounts`，再试写一个 `/data/local/tmp/.probe`。仍未挂就停下来重新推选项，**不要自己尝试解密**——这台机器开了手机分身，解密有两个凭据，只有用户知道该输哪个。
   纯告知（任务跑完、结果出来）才用 `notify_phone`；需要用户**做选择**时一律用 `question`，否则用户只能自己回来看。
4. 把脚本与日志目录 `files_push` 到 `/data/local/tmp/skyward-debug/`（该路径在 MCP 的 `path_whitelist` 内）。
5. 日志写 `/data/local/tmp/skyward-debug/logs/<时间戳>/`。
6. **崩溃重启之后**：重新进 recovery → 重新解密挂载 → 直接读那个目录。崩溃前的日志（包括最后几行）都还在，不用重刷镜像、不用重跑整轮。

收益很直接：崩溃的代价从"重刷 + 重跑一整轮"降到"重新解密一次"。

- **`--dial` 是单次的**：同一次 recovery 里第二次会以 `request 6` EINVAL 失败。测量必须抓"重启后第一次 dial"。
- **`--dial` 退出即拆链路**：ping 只能在 dial 运行窗口内做，用 `shell_bg_start` 而不是 `shell_run`（后者 220 秒硬上限）。
- **刷机现在走 MCP**（已修复）：先进系统态/recovery 态做 `fastboot_backup_partition`（两个槽都要）→ `device_reboot`(bootloader) → `fastboot_flash` 带确认令牌。**顺序关键：备份必须在进 bootloader 之前。** 之前 `fastboot_flash` 因 `backup_done=False` 硬编码而对 boot/system/recovery 永远返回 `BACKUP_REQUIRED`，已修。
- **`device_reboot` 会阻塞到开机完成**（约 90 秒）；任何"等掉线"的前置窗口要设 >420s。
- **Android 态 debugfs 未挂载**（`/sys/kernel/debug/ipa` 不存在），IPA 表只在 recovery 态可读，且 `cat` 返回 0 字节、**内容进 dmesg**——必须"记行数 → 触发 dump → 取增量"，**绝不用 `dmesg -c`**。
- **`ip4_flt` 软件视图不完整**，diff 必须用 `ip4_flt_hw`；软件 `tbl_idx`(11–14) 与过滤规则里的 `rt_tbl_idx`(2–6) 不是同一索引空间。
- **一条规则跨多行**：`rule_idx` 与 `rt_tbl_idx` 未必同行，解析别按单行。
- **手机分身的三个副作用**：① 开分身会关掉 USB 调试（adb 里彻底看不到设备，不是 `unauthorized`；用 `Get-PnpDevice` 看 VID 判别）② 解密出现两个凭据 ③ 未解密时 `/data/local/tmp` 不可写 → 工具链放 `/tmp`（tmpfs，重启就没）。
- **MCP 掉线的表现**是调用只回客户端层的 `Not connected`（包源码里搜不到这个字符串，可据此判断是进程死了），且 MCP 只对新会话生效。

---

## 七、下一步（按优先级）

1. **先解开 recovery 里注册不上的阻塞**（第三节末）。这是当前最靠前的一堵墙：没有连通的通话，IPA 那条线无从测起，两个回读修正也验证不了。建议先查候选 **A**——为什么 recovery 里 slot 1 一直 `initializing` 而 Android 里是 `LOADED`。
2. **验证 PR #10 的两个回读修正**：一旦 dial 能连上，看 `data-port:` 与 `format:` 是否与修正前的原文不同。
3. **P1 下行**：等上面两步通了，沿 `msg` 表全零这条线查驱动与 modem 固件为何零交互。
4. **P3 充电**：电池仍不进电；先修"recovery 里电流读数不可信"这个判据问题，再做原装充电器对照。
5. **自动选卡 / P4 双卡**：`sim()` 回退已在真机生效（日志 `the card is changed`），但它只挑"就绪"的卡，**而 ready ≠ 能注册**——这一轮就换到了一张 `radio=none` 的卡上。完整双卡仍未做。
6. 仍挂着的旧项：Magisk/SukiSU 完整 round-trip（移除+还原）、在线更新 Magisk 本体、fork release 通道停在 `bedecf2`、`PUT_RT_TBL` 的 `tbl_ref` 每次 dial +2 泄漏（无害）。

---

## 八、本机待你处理的两件小事

1. **本地还留着 6 个已合并的分支**（`feat/ipa-flt-probe`、`feat/port-info-probe`、`feat/qmi-path-diagnostics`、`fix/sim-ready-fallback`、`fix/wda-readbacks` 等）。内容都已在新历史里，要清可以清。
2. **远端也还留着 5 个旧分支**（`fix/*` 4 个 + `docs/ksu-lkm-findings`），已被重写过、内容干净，留着只是分支多。
3. 镜像与备份已经收敛成**三状态**：`skyward-xuanyuan-OS4.0.5.0.XOACNXM.img`（当前测试版，每次覆盖）、`backup/recovery_a_preflash.img`（刷机前，两槽相同时只存一份 + `recovery_preflash.SAME_SLOTS.txt` 标记）、仓库里的 `stock/recovery.img`（原厂）。**刷机备份不要另起带时间戳的文件名**，否则很快堆出一堆 100 MB 的冗余。
