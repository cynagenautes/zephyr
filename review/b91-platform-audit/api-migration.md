# API 移行対応表: v3.5.0 以降の共通仕様変更と B91 側の対応状況

- 監査対象: zephyrproject-rtos/zephyr `25a3404639c4f7c2ac669cfb57a84a9edcf64143` (以下 HEAD)
- 比較元: `v3.5.0` (`a6eef0ba3755f2530c5ce93524e5ac4f5be30194`)
- HAL: hal_telink `4226c7f` (HEAD の west.yml) / `38573af` (v3.5.0 の west.yml)
- 範囲: B91 固有実装とその依存先が実際に利用する共通機能に限定した。
- 判定区分: 対応済み / 影響なし / 追従漏れ / 削除済み / 未確認。「共通 API 変更後に B91 側の変更がない」だけでは追従漏れとせず、契約変更によって誤動作や仕様違反になる因果をソース上で示せたものだけを追従漏れとした。
- 導入バージョンは `git describe --contains` の最初のタグから rc を除いたもの。どのタグにも含まれないものは「main(未リリース)」。引用した全コミットが HEAD の祖先であることを `git merge-base --is-ancestor` で確認した (一覧: `evidence/main/api-migration-commits.txt`)。
- 対応表の作成はサブエージェントA (静的確認と hello_world 生成物の読み取り) が担当し、メインセッションが抜き取り検証と、他担当の結果 (ビルド、反証) に基づく判定の修正 (M-021、M-083、M-093) を行った。「生成物」は対象SHAの hello_world ビルド (verification.md の #1) を指す。
- findings.md との対応: M-022 → F-01、M-021 の注記 → F-02、M-014 → F-03、M-006 → F-04、M-003 → F-05、M-093 → F-08、M-083 → F-10、M-046 → F-24。

## 0. 要約(先に読むべき点)

1. **比較元 v3.5.0 自体が、B91 の割り込み系について既に実行時不整合を含む。** 原因は v3.5.0-rc1 に入った `5b9f82668b4`("riscv: telink_b91: fix compilation")。これ以前は plic0 に親割り込みが無く DT の IRQ 番号は生値だったが、このコミットで `plic0` に `interrupts-extended = <&hlic 11>` が付き、全 B91 ノードの IRQ 番号が多段エンコード値になった。ドライバ側は `gpio_b91_config.irq_num` の型を広げただけで、(a) mtimer の親が plic0 のまま、(b) `riscv_plic_irq_enable()` へエンコード値を渡す(当時はローカル番号を要求)、(c) GPIO ドライバが `uint8_t` へ切り詰める、という 3 点が残った。(b) だけは v3.6.0 の `e538b0e5a67` で共通側の契約が変わり結果的に整合した。
2. v3.5.0 以降の共通仕様変更に対する**追従漏れ**として、ソース上の因果関係を示せたものは 7 件(M-003, M-006, M-014, M-022, M-046 と、他担当の結果から追加した M-083, M-093)。このほか M-021 に、起動コードの順序変化による追従漏れの注記 (F-02) がある。うち M-006(v4.0.0 以降、PLIC 経由の割り込みが全て spurious 扱い)と M-022(main 未リリース、Andes 共通 `__reset` が ILM/DLM を無効化)はビルド生成物の逆アセンブルでコードの存在まで確認した。実行時の結果は実機未確認。
3. ドライバ API(DEVICE_API、RTIO、用語変更、FCS、net API 改名など)の機械的な追従は、ツリー全体を対象にした一括コミットで行われており、B91 側に漏れは見つからなかった。

## 1. 対応表

「影響対象」の行番号は HEAD のもの。「生成物」は `/home/user/wt/builds/hello/zephyr/` 配下。

### 1.1 割り込み(DT エンコード、PLIC、多段割り込み)

| ID | 領域 | 共通仕様の変更内容 | 導入コミット | 導入バージョン | 影響対象(B91) | 判定 | 検証根拠 |
|---|---|---|---|---|---|---|---|
| M-001 | DT/IRQ | 多段割り込み番号のエンコードを gen_defines.py から devicetree.h マクロへ移行。`DT_IRQ(.., irq)` 系は DT 記載の生値、`DT_IRQN` 系がエンコード値を返す(`CONFIG_MULTI_LEVEL_INTERRUPTS` 時) | `df2c0681d3f0` devicetree: encode multi-level interrupt number in C devicetree magic / `734a7db5c4e9` rework multilevel interrupt encoding macros / `3799e0f498f1` switch to DT_IRQ_INTC_BY_IDX | v3.6.0(3799e0f は v3.7.0) | drivers/serial/uart_b91.c:608-613、drivers/gpio/gpio_b91.c:486-546、drivers/ieee802154/ieee802154_b91.c:384-386 | 対応済み | B91 は v3.5.0 時点から `DT_INST_IRQN()` と `DT_INST_IRQ(n, priority)` のみ使用し、`DT_INST_IRQ(n, irq)` を使っていない。生成物 devicetree_generated.h:1132(`..gpio_80140310_IRQ_IDX_0_VAL_irq 25`)、zephyr.elf `uart_b91_irq_connect_0` が 0x140b を渡す。doc/releases/migration-guide-3.6.rst "Multi-level Interrupts" |
| M-002 | PLIC | `riscv_plic_irq_enable/disable/is_enabled/set_priority` の `irq` 引数が「PLIC ローカル番号」から「多段エンコード値」へ変更。同時に `arch_irq_enable()` 等から `irq_from_level_2()` による変換を削除 | `e538b0e5a67e` drivers: plic: support multiple instances for multi-level | v3.6.0 | uart_b91.c:612-613、ieee802154_b91.c:385-386, 509, 523 | 対応済み | B91 は `DT_INST_IRQN()` をそのまま渡す。v3.5.0 ではこの呼び出しが契約違反(エンコード値 0x140b を local として解釈、`en += 0x140b>>5`)だったが、本変更で整合した。B91 側のコード変更は無い。include/zephyr/drivers/interrupt_controller/riscv_plic.h の `@param irq Multi-level encoded interrupt ID`、drivers/interrupt_controller/intc_plic.c:250-265 |
| M-003 | PLIC/GPIO | 同上(M-002 と同じ契約変更) | `e538b0e5a67e` | v3.6.0 | gpio_b91.c:82(`uint32_t irq_num`)、97, 115, 131, 167, 410(`uint8_t` へ代入)、216-217(`riscv_plic_irq_enable(irq_num)`/`riscv_plic_set_priority`) | **追従漏れ** | 2.1 参照。生成物 gpio_b91.c.obj: `.rodata.gpio_b91_config_0/1` の irq_num = `0b1a0000`(0x1a0b)、`gpio_b91_irq_set` は `zext.b a6,a7` 後に 25/26/27 と比較し、`zext.b a0,a7` を `riscv_plic_irq_enable` に渡す |
| M-004 | PLIC | `soc_common.h` 廃止により PLIC ヘッダの暗黙 include が無くなり、ドライバで `<zephyr/drivers/interrupt_controller/riscv_plic.h>` の明示 include が必要 | `6876f9eea1a0` soc: riscv: riscv-privileged: drop soc_common.h | v3.6.0 | gpio_b91.c:13、uart_b91.c:14、ieee802154_b91.c:29 | 対応済み | `992f25b0c92`、`3ed16b38e55`、`87bb281a9f8`(いずれも v3.6.0) |
| M-005 | 多段割り込み | 多段割り込み基盤の再設計。`IRQ_PARENT_ENTRY_DEFINE`、`INTC_INST_ISR_TBL_OFFSET()`、PLIC ハンドラが `config->isr_table[local_irq]` を参照。アグリゲータ位置は `CONFIG_2ND_LVL_INTR_xx_OFFSET` と親 IRQ の照合で決まる | `c5f5b964c15b` arch: sw_isr: revamp multi-level interrupt architecture / `8f9ebb652f89` plic: simplify isr handling | v3.7.0 | soc/telink/tlsr/tlsr951x/Kconfig.defconfig:24-25(`2ND_LVL_INTR_00_OFFSET` = 11) | 対応済み | 親 IRQ 11 と一致しアグリゲータ index 0。生成物 isr_tables.c: 19=UART、25=GPIO、11=PLIC ハンドラ、`.rodata.plic_config_0` の isr_table 再配置が `_sw_isr_table+0`。doc/releases/migration-guide-3.7.rst "Interrupt Controller" |
| M-006 | PLIC | PLIC が扱う IRQ 数 `nr_irqs` を `MIN(riscv,ndev, CONFIG_MAX_IRQ_PER_AGGREGATOR)` とし、ハンドラの範囲検査(`local_irq >= nr_irqs` で `z_irq_spurious()`)と初期化ループに使用。後に `ndev + 1`、レベル別シンボル `MAX_IRQ_PER_2ND_LEVEL_AGGREGATOR`(既定 = `MAX_IRQ_PER_AGGREGATOR`)へ変更 | `c710f8892be5` drivers: intc: plic: implement irq affinity configuration / `cb6bfc09893` fix off-by-one in tracked IRQ count / `63cdaea216b` sw_isr_table: size aggregator windows per interrupt level | v4.0.0 / v4.5.0 / main(未リリース) | soc/telink/tlsr/tlsr951x/Kconfig.defconfig(`MAX_IRQ_PER_AGGREGATOR` の既定が無い。9-10 行に NUM_IRQS、24-25 行に INTR_00_OFFSET のみ) | **追従漏れ** | 2.2 参照。生成物 .config: `CONFIG_MAX_IRQ_PER_AGGREGATOR=0`、`CONFIG_MAX_IRQ_PER_2ND_LEVEL_AGGREGATOR=0`。intc_plic.c.obj `.rodata.plic_config_0` の nr_irqs = 0、`plic_irq_handler` は claim 値が非 0 なら無条件に `z_irq_spurious` を呼ぶコードに畳み込まれている |
| M-007 | 多段割り込み | `CONFIG_2ND_LVL_ISR_TBL_OFFSET` の既定値と意味 | (既定値の変更なし。意味の変更は M-005) | - | soc Kconfig.defconfig:9-10(`NUM_IRQS` = 64)。`2ND_LVL_ISR_TBL_OFFSET` は未設定で 0 | 影響なし | v3.5.0、HEAD とも drivers/interrupt_controller/Kconfig.multilevel で `default 0`。B91 は両時点で 0。生成物 isr_tables.c 先頭 "Level 2 interrupts start here (offset: 0)"。注記: レベル 1 とレベル 2 が同じ 0〜63 のスロットを共有するため、PLIC ソース 7/11 に ISR を登録するとレベル 1 の 7(mtimer)/11(PLIC)と衝突する。現行 B91 ドライバは該当ソースを使わない |
| M-008 | PLIC | エッジトリガ対応。v3.5.0 は全 PLIC でトリガ種別レジスタ(0x1080)を参照。v3.6.0 で `andestech,nceplic100` compatible 限定、v4.0.0 で Kconfig(`PLIC_SUPPORTS_TRIG_TYPE`/`_EDGE`)化 | `8db1a5add22` support trigger type by default(v3.5.0-rc2) / `0a3fe405050` set edge-triggered register address using compat / `9109cfe3466` convert trigger type to use Kconfig | v3.6.0 / v4.0.0 | dts/riscv/telink/telink_b91.dtsi:214-224(plic0 は `sifive,plic-1.0.0` のみ) | 未確認 | 2.6 参照。HEAD では B91 はレベル扱い(ISR 後に complete)。HAL plic.h:218-230 は claim → 処理 → complete の順で、トリガ種別レジスタの定義は plic_reg.h に無い。B91 の各ソースのトリガ種別は HAL から判断できない |
| M-009 | PLIC | 複数インスタンス対応、全 hart コンテキストの有効化、hart ID → コンテキスト表(`plic_hart_contexts_n`)、DT ノード順非依存化 | `76a7b3cf1c4`、`4e825f572c0`、`0b798b26732` | v3.6.0〜main(未リリース) | telink_b91.dtsi:214-224 | 影響なし | 単一インスタンス、`interrupts-extended = <&hlic 11>` 1 エントリ、cpu@0 のみ。生成物 `plic_irq_handler` は `mhartid` で `plic_hart_contexts_0` を引く(B91 の mhartid = 0 が前提。`__initialize` の boot hart 判定と同じ前提) |
| M-010 | PLIC | claim ID 0 を spurious として無視、無効化済み IRQ の complete、優先度初期化のスキップ(`PLIC_WARM_BOOT`)、per-instance spinlock | `269f0c56e43`、`b97f1a150f1`、`1fd1b30b53b`、`68432401963` | v4.1.0〜main(未リリース) | (B91 固有コードなし) | 影響なし | intc_plic.c:280-298, 587-589。B91 側に依存コードなし |
| M-011 | arch/IRQ | ネスト割り込みオプション(`RISCV_NESTED_INTERRUPTS`、PLIC が `RISCV_HAS_NESTED_INTERRUPTS` を select) | `7ce466b21a1`、`bc8b7e9f384`、`c21fd1760c1` | main(未リリース) | (既定構成) | 影響なし | 生成物 .config: `# CONFIG_RISCV_NESTED_INTERRUPTS is not set` |
| M-012 | arch/IRQ | riscv-privileged 共通コードの移動と `RISCV_PRIVILEGED` 導入、`RISCV_HAS_PLIC` の promptless 化(SoC が select する) | `6443c50bd04`、`0106e8d14c3`、`2dcbb0ee3fb`、`49e2bc69a2f` | v3.6.0 | soc/telink/tlsr/tlsr951x/Kconfig:6-8 | 対応済み | `72e52a06aa4`(v3.6.0)で `select RISCV_PRIVILEGED`/`RISCV_HAS_PLIC`。生成物 .config に両方 y |
| M-013 | arch/IRQ | `arch_irq_enable()` への S-mode/AIA 分岐追加、RV64 のシフト修正 | `1cf1de81a1b`、`06a4f9cf5d6`、`1ec435ab05c` | v4.5.0 | (B91 固有コードなし) | 影響なし | soc/common/riscv-privileged/soc_common_irq.c:54-95。M モード、PLIC 経路は不変。生成物 `arch_irq_enable` 逆アセンブル |
| M-014 | DT/タイマ | 多段エンコード下では、ノードの `interrupt-parent`/`interrupts-extended` の指す先がレベルを決める。`riscv,machine-timer` の IRQ は hart ローカル(レベル 1 の 7)である必要がある(移行ガイドの例は `<&cpu0_intc 7>`) | 原因: `5b9f82668b4`(v3.5.0-rc1、比較元より前)。持ち越し: `f11f68eade4c` drivers: timer: Harmonize mtime-based RISC-V timers | (原因は v3.5.0 以前)/ v4.1.0 | telink_b91.dtsi:226-231(`interrupts-extended = <&plic0 7 0>`) | **追従漏れ**(比較元時点で既に存在。回帰ではない) | 2.3 参照。生成物 zephyr.elf `sys_clock_driver_init`: `arch_irq_enable(0x80b)`、`arch_irq_enable` は上位バイト非 0 で `riscv_plic_irq_enable` へ分岐。HAL plic.h:62 で PLIC ソース 7 は `IRQ7_USB_CTRL_EP_SETUP` |

### 1.2 システムタイマ

| ID | 領域 | 共通仕様の変更内容 | 導入コミット | 導入バージョン | 影響対象(B91) | 判定 | 検証根拠 |
|---|---|---|---|---|---|---|---|
| M-015 | タイマ/DT | mtime 系タイマを `riscv,machine-timer` に統一。`telink,machine-timer` 等を削除。`reg` は mtime と mtimecmp の 2 領域 | `f11f68eade4c` | v4.1.0 | telink_b91.dtsi:226-228 | 対応済み(binding 構文)。旧 binding は削除済み(3 章) | 同コミットで dtsi を書き換え。doc/releases/migration-guide-4.2.rst "Timer"。IRQ の親は M-014 |
| M-016 | タイマ/DT | `reg-names`("mtime", "mtimecmp")を必須化 | `42fb9067e47` riscv_machine_timer: Use reg-names to access registers | v4.2.0 | telink_b91.dtsi:229 | 対応済み | drivers/timer/riscv_machine_timer.c:18-21、dts/bindings/timer/riscv,machine-timer.yaml |
| M-017 | タイマ/Kconfig | `CONFIG_SYS_CLOCK_HW_CYCLES_PER_SEC` を `/cpus` の `timebase-frequency` から取得。mtimer は `clock-frequency` ではなく `timebase-frequency` を使用 | `dfa08eff2c5` soc: telink: take SYS_CLOCK_HW_CYCLES_PER_SEC from devicetree / `786153be629` | v4.5.0 / main(未リリース) | telink_b91.dtsi:22 | 対応済み | 生成物 .config: `CONFIG_SYS_CLOCK_HW_CYCLES_PER_SEC=32000`(v3.5.0 の Kconfig 既定 32000 と同値) |
| M-018 | タイマ | 汎用タイマコア(`system_timer_generic.h`)への移行、`sys_clock_set_timeout`/`announce` の unsigned 化、ISR 内で比較値を無効化、`sys_clock_lock()` | `742f7c3d222`、`f4a2a270715`、`cfd647a1d51`、`8daab8d5d0d` | v4.5.0(8daab8d は v4.4.0) | (共通ドライバ内。B91 固有コードなし) | 影響なし | riscv_machine_timer.c:115-187。B91 は 32 bit CPU で `mtime_low()/mtime_high()` 経路。M-014 のため ISR が起動するかは別問題 |
| M-019 | タイマ | `<zephyr/sys_clock.h>` 非推奨 | (migration-guide-4.5 "Common") | v4.5.0 | (B91 は未使用) | 影響なし | B91 固有ファイルと HAL に include なし(grep) |

### 1.3 起動、arch、SoC

| ID | 領域 | 共通仕様の変更内容 | 導入コミット | 導入バージョン | 影響対象(B91) | 判定 | 検証根拠 |
|---|---|---|---|---|---|---|---|
| M-020 | 初期化 | SoC 初期化を `SYS_INIT` から `soc_early_init_hook()`(`CONFIG_SOC_EARLY_INIT_HOOK`)へ | `e260d036866` init: introduce soc and board hooks / `6624ebd156e` soc: telink: move init code from SYS_INIT to hooks | v4.0.0 | soc/telink/tlsr/tlsr951x/soc.c:74、Kconfig:19 | 対応済み | v3.5.0 は `SYS_INIT(soc_b91_init, PRE_KERNEL_1, 0)`。HEAD のフックは kernel/init.c:533 で、547 行の PRE_KERNEL_1 実行の直前に呼ばれる。生成物 .config `CONFIG_SOC_EARLY_INIT_HOOK=y` |
| M-021 | 起動/キャッシュ | Andes 拡張 CSR の共通化。`INCLUDE_RESET_VECTOR` の select を外し、`arch/riscv/custom/andes/reset.S` の `__reset` がキャッシュ有効化と misaligned access 設定を行う。`CPU_HAS_DCACHE/ICACHE`、`CACHE_TYPE` = `EXTERNAL_CACHE` | `679ce42f15a` arch: riscv: custom: add Andes CSR support / `7ee9fd978c0` soc: telink: tlsr951x: use RISC-V custom CSR common code | v4.3.0 | soc Kconfig:11-12、Kconfig.defconfig:30-32、start.S(キャッシュ/mmisc_ctl 設定を削除)、telink_b91.dtsi:25(`andestech,andescore-v5` 追加) | 対応済み(キャッシュ設定と `__reset` への移行自体)。ただし misaligned access の許可が start.S のコピーループより後になった点は **追従漏れ** (F-02、ハードウェア依存) | 生成物 zephyr.elf `__reset`(0x200000b8): mcache_ctl 設定、mmisc_ctl に 0x140。`__start` → `__reset` → `__initialize` の順。.config: `# CONFIG_INCLUDE_RESET_VECTOR is not set`、`CONFIG_ICACHE=y`、`CONFIG_DCACHE=y` |
| M-022 | 起動/メモリ | Andes `__reset` に ILM/DLM 初期化を追加。DT に `andestech,ilm`/`andestech,dlm` compatible のノードがあれば有効化(XIP 時は ECC 用にクリア)、**無ければ `micm_cfg`/`mdcm_cfg` がローカルメモリの存在を示す場合に `milmb.IEN`/`mdlmb.DEN` をクリアして無効化** | `e1dfe8e7fb20` arch: riscv: andes: add support for ILM/DLM initialization | main(未リリース) | telink_b91.dtsi:46-48(`ram_ilm`)、57-59(`ram_dlm`)。いずれも `mmio-sram` のみ | **追従漏れ**(実行時の結果は実機未確認) | 2.4 参照。生成物 zephyr.elf `__reset` 0x200000d0-0x200000f4: `csrr t0,0xfc0` … `csrci 0x7c0,1`、`csrr t0,0xfc1` … `csrci 0x7c1,1`。HAL tlsr9/drivers/B91/sys.c:87-88 は `write_csr(NDS_MILMB,0x01); write_csr(NDS_MDLMB,0x80001);` |
| M-023 | 起動/キャッシュ | mcache_ctl のフィールド定義追加。I/D プリフェッチ(IPREF_EN/DPREF_EN)、D キャッシュ write-around を有効化 | `39c7d8ff375`、`ed14b0433f8` | main(未リリース) | (共通 `__reset`。旧 B91 start.S は IC_EN/DC_EN のみ設定) | 未確認 | 2.7 参照。生成物 `__reset`: `csrs 0x7ca, 0x201`、`csrc 0x7ca, 0x6000`、`csrs 0x7ca, 0x2402`。TLSR951x(D25F)でこれらのビットが実装されているかは未確認 |
| M-024 | arch/コンテキスト | SoC コンテキスト保存を Andes 共通マクロ(`CUSTOM_CSR_ESF_MEMBERS` 等)へ。`TELINK_B91_HWDSP`/`TELINK_B91_PFT_ARCH` を非推奨化し、`RISCV_CUSTOM_CSR_ANDES_HWDSP`/`_PFT` へ | `7ee9fd978c0` | v4.3.0 | soc_context.h:10-19、soc_offsets.h:10-16、soc_irq.S:9-27、soc Kconfig:13-17 | 対応済み | 既定動作の変化: v3.5.0 は `TELINK_B91_PFT_ARCH` が既定 y で mxstatus を保存していた。HEAD は `RISCV_CUSTOM_CSR_ANDES_PFT` が既定 n で `RISCV_SOC_CONTEXT_SAVE` も n(生成物 .config)。PowerBrake を使わない限り保存不要。旧 Kconfig は 3 章 |
| M-025 | arch/コンテキスト | `__custom_csr_restore_context` の引数を 2 個から 4 個へ(N22 CLIC 対応、lr/sr マクロ化、RV64 サイズ修正) | `ff2456f6b73`、`5849c9fcbe2`、`e7b581cb751` | main(未リリース) | soc_irq.S:19, 25 | 対応済み | arch/riscv/custom/andes/csr_irq.inc の `.macro __custom_csr_restore_context __soc_esf_reg reg0 reg1 reg2` と一致。N22/CLIC 分岐は B91 では無効 |
| M-026 | arch | Andes StackSafe(カスタムスタックガード) | `109ae98c1cd`、`56d8837c812` | v4.4.0 | soc Kconfig:15(`select CPU_HAS_ANDES_HSP`) | 対応済み | 任意機能(`RISCV_CUSTOM_CSR_ANDES_HSP` は既定 n)。生成物 .config |
| M-027 | arch/DT | ISA を `riscv,isa-base`/`riscv,isa-extensions` から決定。SoC Kconfig での `RISCV_ISA_*` select を廃止。`riscv,isa` 非推奨 | `e2fd8e6de74`、`72bd920bfa6` telink: riscv: use riscv,isa-extensions dt prop | v4.4.0 | telink_b91.dtsi:28-29 | 対応済み | 生成物 .config: RV32I、M、A、F、C、ZICSR、ZIFENCEI。doc/releases/migration-guide-4.4.rst "Architectures" |
| M-028 | arch/FPU | `CPU_HAS_FPU` を `RISCV_ISA_EXT_F` から導出 | `24669df2078` | v4.3.0 | telink_b91.dtsi:29("f" を含む) | 対応済み | v3.5.0 は `select CPU_HAS_FPU`(ISA 文字列に f なし)。HEAD は DT の "f" で同じ結果。`-march` への f 付与は `CONFIG_FPU` 時のみ(cmake/compiler/gcc/target_riscv.cmake)で、既定は `CONFIG_FPU` 未設定 |
| M-029 | arch | `ATOMIC_OPERATIONS_BUILTIN` を `RISCV_ISA_EXT_A` から選択 | `514258aa23d` | v4.2.0 | soc Kconfig(個別 select を削除) | 対応済み | 生成物 .config `CONFIG_ATOMIC_OPERATIONS_BUILTIN=y` |
| M-030 | arch/Kconfig | `imply XIP` を arch(`config RISCV`)から各 SoC へ移動 | `cb583995b8e` | v4.0.0 | soc Kconfig:18 | 対応済み | 生成物 .config `CONFIG_XIP=y`。注記: Kconfig.defconfig:12-13 の `config XIP default n` は imply が優先されるため HEAD では効果が無い(生成物で確認)。v3.5.0 も arch 側に `imply XIP` があり、同じ結果になるはず(Kconfig の意味からの推論) |
| M-031 | arch/Kconfig | `RISCV_GP_PURPOSE` choice。GP 相対アドレッシングは `RISCV_SOC_HAS_GP_RELATIVE_ADDRESSING` で宣言 | `e6dd68ec894` | v4.1.0 | soc Kconfig:9、CMakeLists.txt:16 | 対応済み | 生成物 .config `CONFIG_RISCV_GP=y`、`__start` で gp 設定 |
| M-032 | arch/DT | CPU binding を `riscv-common.yaml` に共通化。`CONFIG_RISCV` は DT に `riscv` compatible を要求 | `066164ac3a5` | v4.4.0 | dts/bindings/cpu/telink,b91.yaml:6、telink_b91.dtsi:25 | 対応済み | ビルド成功(生成物) |
| M-033 | arch/例外 | `struct arch_esf` への改名、`RISCV_SOC_EXCEPTION_FROM_IRQ` 削除、`__soc_is_irq` の任意化 | `3998e18ec46`、`1d67c392a71`、`68799d507da` | v3.7.0 / v4.4.0 / v3.6.0 | soc_context.h、soc_irq.S | 影響なし | B91 は `SOC_ESF_MEMBERS`/`SOC_ESF_INIT` と `__soc_save_context`/`__soc_restore_context` のみ提供し、該当シンボルを使わない |
| M-034 | arch/アイドル | riscv-privileged の独自アイドル実装と `RISCV_HAS_CPU_IDLE` を削除 | `7631e0ddfaa` | v3.6.0 | soc Kconfig.defconfig(該当既定を削除) | 対応済み | `72e52a06aa4` で除去 |
| M-035 | arch/例外 | `SOC_MCAUSE_EXP_MASK` 等を `CONFIG_RISCV_MCAUSE_EXCEPTION_MASK` へ、`soc_interrupt_init` のプロトタイプをローカル化 | `a364420b30f`、`452a2f67cda`、`0addc80d102` | v3.6.0 | soc.h(空)、Kconfig.defconfig:6-7(`RISCV_SOC_INTERRUPT_INIT`) | 対応済み | 生成物 .config `CONFIG_RISCV_MCAUSE_EXCEPTION_MASK=0x7FFFFFFF`、`CONFIG_RISCV_SOC_INTERRUPT_INIT=y` |
| M-036 | arch/スタック | アイドルスタック等の arch 既定値変更 | `5bf87816ff5`、`59325044d24` | v4.5.0 / main(未リリース) | Kconfig.defconfig:15-22(MAIN 2048、IDLE 1536、TEST_EXTRA 1024) | 影響なし | B91 は独自既定を持ち、arch 既定(IDLE: TRACING 時 1024)以上 |
| M-037 | キャッシュ | `arch_cache_init()` 導入、Andes キャッシュドライバ(`CACHE_ANDES`、`DT_HAS_ANDESTECH_ANDESCORE_V5_ENABLED` 依存) | `6ec74d02b6e` ほか | v4.0.0 | Kconfig.defconfig:30-32 | 未確認 | 2.8 参照。既定は `CONFIG_CACHE_MANAGEMENT` 未設定で経路に入らない。有効化時の動作は未検証 |

### 1.4 ハードウェアモデル、ビルド、リンカ、ツール

| ID | 領域 | 共通仕様の変更内容 | 導入コミット | 導入バージョン | 影響対象(B91) | 判定 | 検証根拠 |
|---|---|---|---|---|---|---|---|
| M-038 | HWMv2 | ハードウェアモデル v2(soc.yml、board.yml、Kconfig.soc、ボード修飾子)。HWMv1 は v4.2 で削除 | `8dc3f856229c` hwmv2: Introduce Hardware model version 2 and convert devices | v3.7.0 | soc/telink/tlsr/**、boards/telink/tlsr9518adk80d/** | 対応済み | 生成物 .config: `CONFIG_BOARD_TARGET="tlsr9518adk80d/tlsr9518"`、`CONFIG_SOC_FAMILY="telink_tlsr"` |
| M-039 | HWMv2 | board.yml の `full_name` | `05d59f72073` | v4.0.0 | board.yml:3 | 対応済み | ファイル確認 |
| M-040 | ビルド | RISC-V SoC のリンカスクリプトを `SOC_LINKER_SCRIPT` で指定 | `10fea41f5ca` | v3.6.0 | soc/telink/tlsr/tlsr951x/CMakeLists.txt:19 | 対応済み | 同コミットで対応 |
| M-041 | ビルド | CMake 変数 `SOC_NAME`/`SOC_SERIES`/`SOC_FAMILY` 非推奨 | `b108bbbc444` | v4.5.0 | soc/telink/tlsr/CMakeLists.txt:4(`${CONFIG_SOC_SERIES}`) | 対応済み | 同コミットで対応 |
| M-042 | ビルド | 生成ヘッダを `zephyr/` 名前空間へ。`LEGACY_GENERATED_INCLUDE_PATH` は v4.5 で既定無効 | `bbe5e1e6ebf` | v3.7.0 | soc_irq.S:7(`<zephyr/offsets.h>`) | 対応済み | B91 固有ファイルと HAL に旧パスの include なし(grep) |
| M-043 | DT | `DT_REG_ADDR`/`DT_REG_SIZE` が符号なしリテラルを返す | `f98fde07b30` | v4.0.0 | linker.ld:16、gpio_b91.c:30-37、pinctrl_b91.c:24-47、soc_flash_b91.c:8-9 | 影響なし | ビルド成功(生成物 linker.cmd、zephyr.map) |
| M-044 | DT/Flash | `zephyr,mapped-partition`(フラッシュノードに `ranges`、パーティションの reg は絶対アドレスへ変換)。`FIXED_PARTITION_*` マクロ非推奨、`FLASH_USES_MAPPED_PARTITION` | `081a58a286f` boards: telink: tlsr9518adk80d: Move to mapped partition binding | v4.5.0 | boards/telink/tlsr9518adk80d/tlsr9518adk80d.dts:95-137 | 対応済み(ボード DTS) | 生成物 devicetree_generated.h:6968(`partition_10000_REG_IDX_0_VAL_ADDRESS` = 0x20010000) |
| M-045 | リンカ | RISC-V 共通 linker.ld の ROM 領域算出(mapped partition かつ XIP ならコードパーティションの reg、それ以外は `zephyr,flash` + `FLASH_LOAD_OFFSET`) | `8dcea32c8dd` arch: arm: riscv: linker: Add support for zephyr,mapped-partition | v4.4.0 | soc/telink/tlsr/tlsr951x/linker.ld:14-19 | 影響なし | include/zephyr/arch/riscv/common/linker.ld:38-88。既定ビルドは `USE_DT_CODE_PARTITION` 未設定で ROM = 0x20000000(生成物 zephyr.map、`__reset` のアドレス) |
| M-046 | ランナー/Kconfig | mapped partition では書き込み先アドレスを `ZephyrBinaryRunner.flash_address_from_build_conf()`(コードパーティションの reg)から得る。`FLASH_LOAD_OFFSET` は `!FLASH_USES_MAPPED_PARTITION` の下でのみ定義される | `b8168a20265` scripts: west_commands: runners: Support mapped partitions / `baee6fb6ab7` kconfig: Fix Kconfigs wrongly appearing with mapped bindings(ボード移行は `081a58a286f`) | v4.5.0 / v4.4.0 | scripts/west_commands/runners/spi_burn.py:59-65、boards/telink/tlsr9518adk80d/Kconfig.defconfig:12-13 | **追従漏れ**(条件限定。Kconfig の実評価は未実施) | 2.5 参照。scripts/west_commands/runners/core.py:829-845、Kconfig.zephyr:105-158 |
| M-047 | ビルド | 既定 C 規格を C17 に(C11 以前は v4.5 で削除)、最小 SDK 1.0.0、CMake 3.28 | (migration-guide-4.4/4.5) | v4.4.0 / v4.5.0 | HAL 含むビルド全体 | 影響なし | hello_world のビルド成功(SDK 1.0.1、gcc 14.3.0)。hello_world に含まれない HAL ソース(adc.c、i2c.c、rf.c 等)は要ビルド検証 |
| M-048 | ツールチェーン | Andes GCC/Clang ツールチェーン対応、`TOOLCHAIN_SUPPORTS_ANDES_ISA_EXTENSIONS` | `0963d91280a`、`18421627038` | main(未リリース) | boards/telink/tlsr9518adk80d/tlsr9518adk80d.yaml:5-8 | 対応済み | yaml に `andes` を追加済み。`RISCV_CUSTOM_CSR_ANDES_HWDSP` は Andes ツールチェーン時のみ選択可能 |
| M-049 | twister | arch 名を `riscv32`/`riscv64` から `riscv` へ | `6810a53297a` | v3.7.0 | tlsr9518adk80d.yaml:4 | 対応済み | 同コミットで対応 |
| M-050 | ランナー | `run_client()` を `check_call_ignore_sigint()` へ改名。`--dt-flash` は bool として扱う | `c3bccd42693` / `783103ebf60` | v4.5.0 / v4.2.0 | spi_burn.py:148 / 59 | 対応済み | 両コミットで対応。注記: 783103ebf60 以前は `args.dt_flash == 'y'` が常に偽で、`--dt-flash` は効いていなかった |

### 1.5 デバイスモデル共通

| ID | 領域 | 共通仕様の変更内容 | 導入コミット | 導入バージョン | 影響対象(B91) | 判定 | 検証根拠 |
|---|---|---|---|---|---|---|---|
| M-051 | デバイスモデル | ドライバ API を iterable section に配置(`DEVICE_API()`)。v4.5 で必須化、`DEVICE_API_GET()` がクラスを検査 | `8442b6a83fc`(adc)、`90ccb28fe9d`(entropy)、`6d178f9cd94`(gpio)、`9dd07da0a17`(flash)、`ee6f51537a4`(i2c)、`e5017da2b03`(pwm)、`29c9b91340e`(serial)、`812347fae88`(spi) | v4.1.0 | adc_b91.c:455、entropy_b91_trng.c:62、gpio_b91.c:470、soc_flash_b91.c:223、i2c_b91.c:154、pwm_b91.c:113、uart_b91.c:556、spi_b91.c:459 | 対応済み | 各コミットで対応。doc/releases/migration-guide-4.1.rst、migration-guide-4.5.rst |
| M-052 | デバイスモデル | `ieee802154_radio_api` をデバイス API クラス化 | `fed339046dc` | main(未リリース) | ieee802154_b91.c:625 | 対応済み | 同コミットで対応 |
| M-053 | デバイスモデル/DT | binding の `class:` 宣言と `CONFIG_DEVICE_DT_CLASS_CHECK`(binding が宣言していないクラスの API でデバイスを定義するとビルド失敗)。対象は binding がクラスを宣言しているもの(adc、i2c、ieee802154 など) | `dd44bd752f7` dts: ieee802154: Add common binding ほか | main(未リリース) | telink,b91-adc.yaml:6(adc-controller.yaml)、telink,b91-i2c.yaml:4(i2c-controller.yaml)、telink,b91-zb.yaml:6(ieee802154-radio.yaml) | 対応済み(静的確認。要ビルド検証) | 各 binding が基底 binding を include。gpio/uart/spi/pwm/flash/entropy は `class:` 宣言が無く検査対象外(`git grep '^class:' dts/bindings`)。doc/releases/migration-guide-draft.rst |
| M-054 | デバイスモデル | `DEVICE_DT_INST_ASSUME_ANY()`(デバイス同一性をコンパイラに約束) | `c07d1b41f98`(i2c)、`b209a005e03`(ieee802154)、`4cd98aabbd3`(serial)、`986f8ea4916`(spi) | main(未リリース) | i2c_b91.c:80, 126、ieee802154_b91.c:368, 402, 538、uart_b91.c 各 API、spi_b91.c:368, 389, 445 | 対応済み | 各コミットで対応 |
| M-055 | デバイスモデル | `device_init()` の戻り値符号修正、init 優先度検査 | (migration-guide-4.3 "Kernel") | v4.3.0 | 各ドライバの init | 影響なし | B91 ドライバは 0 または負の errno を返す。hello_world ビルドで優先度検査を通過 |
| M-056 | Kconfig | ドライバが `PINCTRL` を select。SoC defconfig の `PINCTRL` 既定を削除 | `f3a125e0185` / `253af41150b` | v4.1.0 | drivers/{i2c,pwm,serial,spi}/Kconfig.b91 | 対応済み | 生成物 .config `CONFIG_PINCTRL=y`(UART 経由) |

### 1.6 各ドライバ API

| ID | 領域 | 共通仕様の変更内容 | 導入コミット | 導入バージョン | 影響対象(B91) | 判定 | 検証根拠 |
|---|---|---|---|---|---|---|---|
| M-057 | GPIO | `GPIO_COMMON_CONFIG_FROM_DT_INST()` | `04f652c4bd1`(マクロ追加は `aeed5f5c7c9`) | v4.4.0 | gpio_b91.c:544 | 対応済み | 同コミットで対応 |
| M-058 | GPIO | 範囲外ピンの実行時拒否、`GPIO_INT_WAKEUP` の伝播、`enum gpio_int_trig` の拡張 | `d145faab7e3`、`c29aa88f9e0`、`9a8b6d9a38c` | v4.5.0 / v4.3.0 | gpio_b91.c:315, 419-457 | 影響なし | ドライバは pin > 7 を `-ENOTSUP`、未知の mode/trig を `-ENOTSUP` で返す。注記: binding に `ngpios` が無く `port_pin_mask` は 0xffffffff(生成物 `.rodata.gpio_b91_config_*` 先頭 4 バイト) |
| M-059 | UART | `uart_irq_tx_ready()` の戻り値が「FIFO に投入可能なバイト数の下限(> 0)」に | `5bd53b6e2ec` | v4.0.0 | uart_b91.c:459-467 | 影響なし | 1 または 0 を返し、新契約の下限 1 として成立。doc/releases/migration-guide-4.0.rst "Serial" |
| M-060 | UART | `irq_update` の戻り値を void に。空実装を削除 | `0dcf6a345a6` / `41560931215` | v4.5.0 | uart_b91.c:556-579 | 対応済み | 同コミットで B91 の空実装を削除。include/zephyr/drivers/uart/uart_internal.h:441-451 は NULL を許容 |
| M-061 | SPI | `spi_driver_api` を static const に | `3ffcd754697` | v3.6.0 | spi_b91.c:459 | 対応済み | 同コミットで対応 |
| M-062 | SPI | RTIO 既定 submit(`spi_rtio_iodev_default_submit`)。ヘッダを `drivers/spi/spi_rtio.h` へ移動 | `64a038aca3e` / `d99b89ff962` | v4.0.0 / v4.5.0 | spi_b91.c:22, 465-467 | 対応済み(`CONFIG_SPI_RTIO=y` は要ビルド検証) | 両コミットで対応 |
| M-063 | SPI | `SPI_DEVICE_DT_INST_DEFINE()` | `c4e840af564` | v4.1.0 | spi_b91.c:489 | 対応済み | 同コミットで対応 |
| M-064 | SPI | `spi_context_cs_control()` 前の `spi_cs_is_gpio()` 重複検査を削除 | `bea75bb1388` | v4.3.0 | spi_b91.c:406, 412 | 対応済み | 同コミットで対応。78 行の `spi_cs_is_gpio()` はハードウェア CS 無効化の判定で用途が別 |
| M-065 | SPI | 用語変更(controller/peripheral)。`spi_config.slave` → `peripheral`、`SPI_OP_MODE_PERIPHERAL`、`spi_context_is_peripheral()` | `423f047bbea`、`9518fd3cbe0`、`2d45909af47` | v4.5.0 | spi_b91.c:87-105, 288 | 対応済み | 2d45909af47 で対応。doc/releases/migration-guide-4.5.rst "SPI" |
| M-066 | SPI | ドライバ config 構造体の const 化 | `222fa0559fc` | main(未リリース) | spi_b91.c:481 | 対応済み | 同コミットで対応 |
| M-067 | SPI | `spi_context` の変更(ロック済み時の状態更新、CS GPIO コードの条件化、ISR からのブロックを assert) | `13df3b9f62d`、`3f4f8965f3d`、`753b285285c` | v4.1.0〜v4.5.0 | spi_b91.c:384-419 | 影響なし | drivers/spi/spi_context.h:138-164。B91 はスレッド文脈で `spi_context_lock()` を呼ぶ |
| M-068 | I2C | 最終メッセージに STOP を強制 | `01c5b8d6ac7`、`e7487f17779` | v3.7.0 / v4.0.0 | i2c_b91.c:99-100 | 影響なし | メッセージごとに `I2C_MSG_STOP` を見て `i2c_master_send_stop()` を設定 |
| M-069 | I2C | RTIO 既定 submit(`i2c_iodev_submit_fallback`) | `8974c248cf1` | v4.0.0 | i2c_b91.c:157-159 | 対応済み(`CONFIG_I2C_RTIO=y` は要ビルド検証) | 同コミットで対応 |
| M-070 | I2C | 用語変更(controller/target) | `b1ea512e795` | v4.5.0 | i2c_b91.c:43-47 | 対応済み | 同コミットで対応 |
| M-071 | PWM | 基底 binding に `channels` プロパティを共通化 | `22f53a6bb19` | v4.4.0 | dts/bindings/pwm/telink,b91-pwm.yaml(`channels: const: 6`)、pwm_b91.c:125、telink_b91.dtsi:189 | 対応済み | 同コミットで binding を整理 |
| M-072 | PWM | イベント API 等の任意コールバック追加 | `c6e64a13379`、`ddf577db30a` | v4.4.0 | pwm_b91.c:113-116 | 影響なし | 任意 API。B91 は `set_cycles`/`get_cycles_per_sec` のみ |
| M-073 | ADC | スレッドエントリ関数のシグネチャを `k_thread_entry_t` に合わせる | `49ce0542005` | v3.6.0 | adc_b91.c:219-225, 265-267 | 対応済み | 同コミットで対応 |
| M-074 | ADC | `adc_context` の失敗時タイマ停止、`ref_get` コールバック追加(`ref_internal` はフォールバックとして存続) | `3fd1ac26d28`、`c8646679589` | main(未リリース) / v4.5.0 | adc_b91.c:461 | 影響なし | include/zephyr/drivers/adc.h:1054-1068 |
| M-075 | ADC/サンプル | `samples/drivers/adc` を `adc_dt` へ移動 | `6173f71d42c` | v3.7.0 | samples/drivers/adc/adc_dt/boards/tlsr9518adk80d.overlay | 対応済み | overlay も移動済み |
| M-076 | Flash | 明示的消去の能力宣言(`FLASH_HAS_EXPLICIT_ERASE`、`flash_parameters.caps`) | `ea627fda7e3`、`b3c9f957c6e` | v3.7.0 | drivers/flash/Kconfig.b91:10、soc_flash_b91.c:32-35 | 対応済み | Kconfig で select。caps 未設定は「明示的消去が必要」の意味 |
| M-077 | Flash | 任意 API の追加(`get_size`、fill、消去値不定の能力など) | `13fa2331da6` ほか | v4.1.0〜main(未リリース) | soc_flash_b91.c:223-231 | 影響なし | 任意コールバック。B91 は read/write/erase/get_parameters/page_layout を提供 |
| M-078 | Entropy/Random | `sys_rand_get()` の直接使用 | `9e8e21b36f8` | v3.7.0 | ieee802154_b91.c:113 | 対応済み | 同コミットで対応 |
| M-079 | Entropy/Random | 未実装時のエラーコード変更、`ENTROPY_BUSYWAIT` の説明明確化、`CSPRNG_AVAILABLE` → `ENTROPY_NODE_ENABLED` | `dc2a48b81e5`、`9528e539bea` | v4.4.0 / v4.5.0 | entropy_b91_trng.c:25-59 | 影響なし | B91 は両 API を実装。生成物 .config `CONFIG_ENTROPY_NODE_ENABLED=y` |
| M-080 | 802.15.4 | `ieee802154_radio_api` を static const に | `80e1482dddd` | v3.6.0 | ieee802154_b91.c:625 | 対応済み | 同コミットで対応 |
| M-081 | 802.15.4 | L2 へ渡すパケットに FCS を含めるかを `CONFIG_IEEE802154_L2_PKT_INCL_FCS` に統一 | `6046368e595` | v4.1.0 | ieee802154_b91.c:275-279 | 対応済み | 同コミットで対応(旧条件 `IEEE802154_RAW_MODE` または `NET_L2_OPENTHREAD` と既定値が等価) |
| M-082 | 802.15.4/net | net API の改名(`NET_AF_UNSPEC` 等) | `985d1c03512` | v4.4.0 | ieee802154_b91.c:215, 312 | 対応済み | 同コミットで対応 |
| M-083 | 802.15.4 | `IEEE802154_HW_SLEEP_TO_TX` 削除、`IEEE802154_RX_ON_WHEN_IDLE` 追加、`set_channel` の `-EALREADY` 廃止 | `3f6843f3b04`、`5c6402e76b5`、`9e1fdd5ca2f` | v4.5.0 / v3.6.0 / v4.5.0 | ieee802154_b91.c:415-421, 440-459 | **追従漏れ** (F-10。`SLEEP_TO_TX` 削除の件。`RX_ON_WHEN_IDLE` と `set_channel` は影響なし) | `3f6843f3b04` は「全 OT 対応ドライバが低電力状態から直接送信できる」ことを前提に、OT グルーが常に `OT_RADIO_CAPS_SLEEP_TO_TX` を広告するよう変更した (modules/openthread/platform/radio.c:1004)。B91 はこの capability を宣言しておらず、`b91_stop()` が PLIC の IRQ を無効化するため、stop 状態からの `tx()` は TX 完了割り込みを受けられず `-EIO` になる。v3.5.0 の radio.c:793, 873-875 は capability が無いドライバでは受信状態を経由させていた |
| M-084 | 802.15.4 | `tx()` の `-ENOMSG` に「無効な ACK を受信した場合」を追記 | `4bbf14ff99f` | v3.7.0 | ieee802154_b91.c:573-580 | 影響なし | ACK 未受信時に `-ENOMSG` を返す契約は v3.5.0 から存在。B91 は `k_sem_take()` の `-EAGAIN` を返す(従来からの挙動。7 章) |
| M-085 | 802.15.4 | 共通 binding `ieee802154-radio.yaml` | `dd44bd752f7` | main(未リリース) | dts/bindings/ieee802154/telink,b91-zb.yaml:6 | 対応済み | 同コミットで対応 |
| M-086 | OpenThread | OpenThread 統合をモジュール(`modules/openthread/`)へ移動。旧 API 非推奨 | (migration-guide-4.2 "OpenThread") | v4.2.0 | ieee802154_b91.c:25-27, 235, 329, 645-648 | 影響なし(要ビルド検証) | ドライバは `ieee802154_handle_ack()` と `net_recv_data()` のみ使用。samples/net/openthread/coprocessor の B91 用 conf/overlay が参照するシンボルとラベルは HEAD に存在 |
| M-087 | 802.15.4 | チャネルページ属性(`attr_get`) | `a12a6ab5b94` | v3.5.0(比較元に含まれる) | ieee802154_b91.c:610-622 | 影響なし | v3.5.0 時点で対応済み。以降の変更なし |
| M-093 | OpenThread | west.yml の OpenThread 更新により、OT コアが ACK フレームを完全にパースできない場合 (`mParsedFully` 偽) に送信結果を `NoAck` とするようになった | `ed3a39dfaec` manifest: openthread: include fixes for Enhanced-ACK Link Metrics | v4.5.0 | ieee802154_b91.c:214-223, 291-297 (`b91_handle_ack()` が FCS 抜き 3 バイトを渡す) | **追従漏れ** (従来からの実装不備が共通側の更新で顕在化。F-08) | `CONFIG_IEEE802154_L2_PKT_INCL_FCS=y` では FCS 込み 5 バイトが期待値 (radio.c の `ACK_PKT_LENGTH`)。OT `mac_frame.cpp` の `ParseFrom()` を長さ 3 と 5 でホスト実行 (`evidence/radio-board/ot-host-ack-parse.txt`)。OT ビルドの ISR 逆アセンブルで確保長 3 |

### 1.7 電源管理、テスト、その他

| ID | 領域 | 共通仕様の変更内容 | 導入コミット | 導入バージョン | 影響対象(B91) | 判定 | 検証根拠 |
|---|---|---|---|---|---|---|---|
| M-088 | PM | PM サブシステムの変更(S2RAM の DT 管理化、タイマ LPM コンパニオンなど) | (migration-guide-4.3〜4.5) | v4.3.0〜 | (該当コードなし) | 影響なし | v3.5.0、HEAD とも upstream の B91 SoC/ボードは `HAS_PM` を select せず、`pm_state_set()`、power-states ノード、PM device コールバックを持たない(git grep)。HAL には pm.c があり常にビルドされるが、Zephyr PM とは未接続 |
| M-089 | Bluetooth | HCI ドライバ API の変更(パケット種別、DT ベース化など) | `3d39926f94e` ほか | v3.7.0 | (drivers/bluetooth/hci/hci_b91.c) | 削除済み | 3 章。`f48a57b2a84` で削除 |
| M-090 | Bluetooth | HCI ECC エミュレーション削除 | `09e86f3b69b` | v4.1.0 | (samples/bluetooth/peripheral_sc_only/boards/tlsr9518adk80d.conf) | 削除済み | 3 章 |
| M-091 | DT スタイル | プロパティ名のハイフン統一、binding での status/#address-cells 既定の禁止、DTS の整形 | (migration-guide-4.2/4.4)、`81679451ec2` ほか | v4.2.0 / v4.4.0 | dts/bindings/*/telink,b91-*.yaml、telink_b91.dtsi | 影響なし | B91 の binding プロパティ名はハイフン区切り。`reg-names` の "pin_mux" 等は値であり対象外。ビルド成功 |
| M-092 | テスト | テスト用 overlay(adc_api、gpio_basic_api、spi_loopback) | - | - | tests/drivers/{adc/adc_api,gpio/gpio_basic_api,spi/spi_loopback}/boards/tlsr9518adk80d.overlay | 影響なし(要ビルド検証) | 3 ファイルとも HEAD に存在。gpio_basic_api は GPIO 割り込みを使うため M-003/M-006 の影響を受ける |

判定別件数(93 行): 対応済み 54、影響なし 27、追従漏れ 7 (M-003、M-006、M-014、M-022、M-046、M-083、M-093)、削除済み 2、未確認 3。複数の判定語を含む行(M-015 など)は先頭の語で数えた。削除された機能の全体は 3 章にまとめた(対応表で「削除済み」とした 2 行以外に、binding と Kconfig の削除を含む)。

## 2. 「追従漏れ」「未確認」の詳細

### 2.0 割り込み番号の扱いの時系列(メインセッションからの依頼事項)

| 時点 | (a) DT の IRQ 番号 | (b) `riscv_plic_irq_enable()` 等の引数 | (c) `arch_irq_enable()` の変換 | (d) `2ND_LVL_ISR_TBL_OFFSET` | B91 での結果 |
|---|---|---|---|---|---|
| `5b9f82668b4` より前(v3.4.0 系) | gen_defines.py が親コントローラの `interrupts` を辿ってエンコード。B91 の plic0 は親割り込みを持たないため、uart0 = 19、mtimer = 7 の生値 | ローカル番号 | レベル 2 なら `irq_from_level_2()` で剥がして PLIC へ。それ以外は `mie` | 既定 0(B91 は未設定) | mtimer: `irq_enable(7)` → mie.MTIE。UART 等: `IRQ_CONNECT(19)` と `riscv_plic_irq_enable(19)`、ハンドラは `_sw_isr_table[19 + 0]`。平坦な番号として整合 |
| `5b9f82668b4`(v3.5.0-rc1)〜 v3.5.0 | plic0 に `interrupts-extended = <&hlic 11>` を追加。uart0 = 0x140b、gpio = 0x1a0b、mtimer = 0x80b | ローカル番号(変更なし) | 変更なし | 0。`2ND_LVL_INTR_00_OFFSET` = 11 を追加 | mtimer: レベル 2 と判定され `riscv_plic_irq_enable(7)`、MTIE は立たない。UART/802.15.4: ドライバが 0x140b をローカル番号として直接渡し、別のレジスタ(オフセット 0x140b >> 5 ワード)を書く。GPIO: `uint8_t` へ切り詰めて 0x0b を渡し、PLIC ソース 11 を有効化 |
| `df2c0681d3f`(v3.6.0) | エンコードを devicetree.h マクロへ移行。`DT_IRQN` はエンコード値、`DT_IRQ(.., irq)` は生値 | - | - | - | B91 は `DT_INST_IRQN` のみ使用のため値は同じ |
| `e538b0e5a67`(v3.6.0) | - | **エンコード値**に変更(内部で `irq_from_level_2()`) | `irq_from_level_2()` の剥がしを削除し、エンコード値のまま PLIC へ | - | UART/802.15.4: 整合。GPIO: 0x0b を渡すため `irq_from_level_2(0x0b)` = 0xFFFFFFFF。mtimer: 変わらず PLIC ソース 7 |
| `c5f5b964c15`/`8f9ebb652f8`(v3.7.0) | - | - | - | `INTC_INST_ISR_TBL_OFFSET()` = `2ND_LVL_ISR_TBL_OFFSET` + index × `MAX_IRQ_PER_AGGREGATOR` に意味が変わる | B91 は 0 + 0 × 0 = 0 で従来と同じ |
| `c710f8892be`(v4.0.0) | - | - | - | - | `nr_irqs` = MIN(63, 0) = 0。PLIC 割り込みは全て spurious 扱い(M-006) |
| `f11f68eade4`(v4.1.0) | mtimer ノードを `riscv,machine-timer` + `interrupts-extended = <&plic0 7 0>` に書き換え | - | - | - | 値は 0x80b のまま |
| HEAD | 同上 | 同上 | S-mode/AIA 分岐追加(M モード PLIC 経路は不変) | 既定 0 | 生成物で 0x80b、0x140b、0x1a0b、nr_irqs = 0 を確認 |

`5b9f82668b4` の内容: gpio_b91.c の `irq_num` を `uint8_t` から `uint32_t` へ、dtsi に hlic ノードと plic0 の `interrupts-extended = <&hlic 11>`/`interrupt-parent = <&cpu0>` を追加、SoC defconfig に `2ND_LVL_INTR_00_OFFSET` = 11 を追加。コミットメッセージは "Fix compilation failure due to multilevel interrupt." のみで、同じ系列に `7afbcdc6199`(plic: fix the calculation of trig register)と `9b7c2cba3a6`(tests: add intc_plic build_all test)がある。

### 2.1 M-003: gpio_b91 が多段エンコード IRQ 番号を 8 bit に切り詰める

- 分類案: 従来からの実装不備(`5b9f82668b4`、v3.5.0-rc1 で導入)に、共通機能変更(`e538b0e5a67`、v3.6.0)への追従漏れが重なったもの。
- 発生条件: B91 の GPIO ピンに割り込みを設定する(`gpio_pin_interrupt_configure()` で `GPIO_INT_MODE_DISABLED` 以外、または無効化)。ボード DTS では gpioc のみが割り込み 1 本(IRQ 25)を持つ。
- 期待動作: `irq_num`(0x1a0b)から PLIC ローカル番号 25 を得て、GPIO 側の割り込み種別(25/26/27)を判定し、PLIC にはエンコード値 0x1a0b を渡す。
- 実際の挙動(ソース上):
  - gpio_b91.c:97, 115, 131, 167, 410 で `uint8_t irq = GET_IRQ_NUM(dev);` とし、0x1a0b が 0x0b になる。`IRQ_GPIO`(25)等との比較はどれも成立しない。
  - その結果 `gpiob_b91_irq_en_set()`(95-110 行)は GPIO 側の割り込みイネーブルを設定せず、`__ASSERT(false, ...)` に到達する。`gpio_b91_irq_set()` は `irq_lvl`/`irq_mask` が 0 のまま進む。
  - 216-217 行で `riscv_plic_irq_enable(0x0b)`、`riscv_plic_set_priority(0x0b, prio)` を呼ぶ。HEAD の PLIC ドライバは `irq_from_level_2(0x0b)` = `FIELD_GET(0xff00, 0x0b) - 1` = 0xFFFFFFFF をローカル番号とし、`irq_en + (0xFFFFFFFF >> 5) * 4`(0xe4002000 + 0x1FFFFFFC、32 bit で 0x04001FFC)を読み書きし、優先度は 0xe4000000 + 0xFFFFFFFF × 4(0xe3fffffc)へ書く。
  - v3.5.0 では同じ呼び出しがローカル番号 11(HAL plic.h:66 の `IRQ11_USB_ENDPOINT`)の有効化と優先度設定になっていた。
- 影響: GPIO 割り込みが機能しない。加えて PLIC のレジスタ範囲外への読み書きが発生する。そのアドレスへのアクセスが B91 でバスエラーになるかは実機未確認。
- 根拠: 上記ソースのほか、生成物 gpio_b91.c.obj の `.rodata.gpio_b91_config_0`(`ffffffff 08031480 0b1a0000 ...`)と `gpio_b91_irq_set` の逆アセンブル(`lw a7,8(a5)` → `zext.b a6,a7` → 25/26/27 と比較、`zext.b a0,a7` → `riscv_plic_irq_enable`)。
- 導入時期と顕在化時期: 切り詰めの導入は `5b9f82668b4`(v3.5.0-rc1)。この時点で GPIO 割り込みは機能しなくなった。範囲外アクセスになったのは `e538b0e5a67`(v3.6.0)。
- 原因コミット特定の確度: ソース上の因果関係から特定(実行比較は未実施)。
- 関連: M-006 があるため、仮に本件だけを直しても GPIO 割り込みは spurious 扱いになる。

### 2.2 M-006: `MAX_IRQ_PER_AGGREGATOR` 未設定により PLIC の `nr_irqs` が 0 になる

- 分類案: 共通機能変更への追従漏れ。
- 発生条件: B91 で PLIC 経由の割り込みが 1 つでも発生する(UART 割り込み駆動の送受信、IEEE 802.15.4 無線、GPIO 割り込み)。hello_world は UART のポーリング出力のみで、UART の割り込みマスクを開かないため該当しない。
- 期待動作: `plic_irq_handler()` が claim したローカル番号の ISR を `_sw_isr_table` から呼ぶ。
- 実際の挙動(ソース上): intc_plic.c:960-962 の `PLIC_MIN_IRQ_NUM(n)` = `MIN(riscv,ndev + 1, CONFIG_MAX_IRQ_PER_2ND_LEVEL_AGGREGATOR)`。B91 はこのシンボルを設定せず既定 0 のため `nr_irqs` = 0。ハンドラ 609-611 行の `if (local_irq >= config->nr_irqs) z_irq_spurious(NULL);` が常に成立し、`z_irq_spurious()` は `K_ERR_SPURIOUS_IRQ` の致命的エラーになる。`plic_init()` の優先度クリアループ(697-699 行)は 0 回、イネーブルのクリアは先頭 1 ワードのみになる。
- 影響: PLIC 経由の割り込みを使う機能は、最初の割り込みでシステムが停止する。シェル(UART 割り込み駆動)、OpenThread/802.15.4、GPIO 割り込みが該当する。
- 根拠:
  - 生成物 .config: `CONFIG_MAX_IRQ_PER_AGGREGATOR=0`、`CONFIG_MAX_IRQ_PER_2ND_LEVEL_AGGREGATOR=0`。
  - 生成物 intc_plic.c.obj `.rodata.plic_config_0`: `000000e4 002000e4 000020e4 03000000 3f000000 00000000 0b000000 ...`(prio、irq_en、reg、max_prio = 3、riscv_ndev = 0x3f、**nr_irqs = 0**、irq = 0x0b)。
  - 同 `plic_irq_handler` 逆アセンブル: claim 値が 0 なら return、非 0 なら save_irq/save_dev を保存した直後に無条件で `z_irq_spurious` を呼ぶ。
  - `c710f8892be` の差分: `.num_irqs = DT_INST_PROP(n, riscv_ndev)` が `.nr_irqs = PLIC_MIN_IRQ_NUM(n)` に置き換わった。v4.0.0 時点の定義は `MIN(DT_INST_PROP(n, riscv_ndev), CONFIG_MAX_IRQ_PER_AGGREGATOR)`。
  - `RISCV_HAS_PLIC` を select する SoC ディレクトリのうち、`MAX_IRQ_PER_AGGREGATOR` を設定していないのは `soc/telink/tlsr/tlsr951x` と `soc/efinix/sapphire` の 2 つだけだった(git grep。ae350、fe300、fu500、fu700、qemu virt_riscv、opentitan、polarfire、jh71xx などは設定している)。この差異だけを根拠にはしていない。
  - 移行ガイド 3.6〜draft にこのシンボルの設定が必須になった旨の記載は無い(release-notes-draft.rst:176 に言及があるのみ)。
- 導入時期と顕在化時期: いずれも `c710f8892be`(v4.0.0)。v3.6.0〜v3.7.0 は `num_irqs` = `riscv,ndev`(63)で、この問題は無い。
- 原因コミット特定の確度: ソース上の因果関係から特定。HEAD については生成物でコードの形まで確認。v3.7.0 と v4.0.0 の実行比較は未実施。

### 2.3 M-014: mtimer の割り込みが PLIC 配下として記述され、mie.MTIE が有効化されない

- 分類案: 従来からの実装不備(比較元 v3.5.0 に既に存在)。v3.5.0 以降の変更(`f11f68eade4`)でも解消されていない。
- 発生条件: 常時(システムタイマの初期化)。
- 期待動作: `sys_clock_driver_init()` の `irq_enable(TIMER_IRQN)` が mie の bit 7(MTIE)を立て、mtimecmp 一致で `timer_isr` が呼ばれる。
- 実際の挙動(ソース上): telink_b91.dtsi:230 の `interrupts-extended = <&plic0 7 0>` により `DT_INST_IRQN(0)` = `IRQ_TO_L2(7) | 11` = 0x80b。`arch_irq_enable(0x80b)` は `irq_get_level()` = 2 と判定して `riscv_plic_irq_enable()` を呼び、PLIC ソース 7 のイネーブルを立てる。HAL plic.h:62 でソース 7 は `IRQ7_USB_CTRL_EP_SETUP`。mie.MTIE を立てる経路は M モードには他に無い(arch/riscv/core/reset.S:196-197 の `csrs mie, MIP_MTIP` は S モード用。HAL の `core_interrupt_enable()` は Zephyr ビルドから呼ばれない。`soc_interrupt_init()` は mie を 0 にする)。
- 影響: システムティックが進まず、タイムアウト、`k_sleep()`、タイムスライスが機能しないはず。hello_world は 1 回出力するだけなので表面化しにくい。
- 根拠: 生成物 zephyr.elf の `sys_clock_driver_init`(`lui a0,0x1; addi a0,a0,-2037` = 0x80b を `z_riscv_irq_priority_set` と `arch_irq_enable` に渡す)と `arch_irq_enable`(`srli a4,a0,8; zext.b; bnez` → `riscv_plic_irq_enable`、0 のときのみ `csrs mie`)。isr_tables.c の 7 番に timer_isr が入っているのは、レベル 2 のオフセットが 0 でローカル番号 7 がそのまま index になるため。
- 導入時期と顕在化時期: いずれも `5b9f82668b4`(v3.5.0-rc1)。それ以前は plic0 に親が無く IRQ 番号 7 がそのまま mie の bit 7 になっていた。`f11f68eade4`(v4.1.0)は他 SoC のノードを `<&cpuN_intc 7>` 形式で書いた一方、B91 は旧来の `interrupt-parent = <&plic0>` を `<&plic0 7 0>` に機械的に置き換えた。
- 原因コミット特定の確度: ソース上の因果関係から特定。v3.4.0 系との実行比較は未実施。
- ハードウェア依存の仮定: B91 のマシンタイマ割り込みが標準どおり mip.MTIP(原因 7)に接続されていること。0xe6000000 の mtime/mtimecmp 配置は Andes PLMT と同じで、v3.4.0 系の Zephyr はこの前提で動作する構成だった。実機未確認。

### 2.4 M-022: Andes 共通 `__reset` が B91 の ILM/DLM を無効化する

- 分類案: 共通機能変更への追従漏れ(Zephyr 共通実装側の前提が B91 に合っていない、という見方もできる)。
- 発生条件: HEAD(main 未リリース)での全ビルド。リセット直後。
- 期待動作: `__reset` 通過後も 0x00000000(ILM、128 KiB)と 0x00080000(DLM、128 KiB、`zephyr,sram`)が RAM として使える。
- 実際の挙動(ソース上): arch/riscv/custom/andes/reset.S:115-155。B91 の DT には `andestech,ilm`/`andestech,dlm` compatible のノードが無いため `#else` 側が選ばれ、`nds_lm_disable` が `micm_cfg`(0xfc0)/`mdcm_cfg`(0xfc1)のサイズフィールドが非 0 なら `csrci milmb, 1`/`csrci mdlmb, 1` を実行する。直後の `__initialize` は sp を `z_interrupt_stacks`(0x802f0、DLM 内)に設定してスタックへ書き込み、`z_prep_c` が .data コピーと .bss クリアを DLM に対して行う。B91 の start.S はその前に retention data と ram_code を ILM へコピーしている。HAL の `sys_init()`(sys.c:87-88)が MILMB/MDLMB を再設定するのは `soc_early_init_hook()` の中で、スタックと .data を使い始めた後になる。
- 影響: ILM/DLM が無効化されるなら、起動直後にスタックと RAM へのアクセスが失敗し、コンソール出力前に停止する。
- 根拠:
  - 生成物 zephyr.elf `__reset`: `200000d0: csrr t0,0xfc0` / `200000d4: lui t1,0xf8` / `and` / `beqz` / `200000e0: csrci 0x7c0,1` / `200000e4: csrr t0,0xfc1` / … / `200000f4: csrci 0x7c1,1` / `20000100: jal __initialize`。
  - HAL sys.c:87-88 `write_csr(NDS_MILMB,0x01); write_csr(NDS_MDLMB,0x80001);`、core.h:32-33 の CSR 番号、sys.h:97-104 のコメント(IRAM 0x00000〜、DRAM 0x80000〜、バス側の ILM/DLM は 0xc0000000/0xc0200000)。B91 の RAM が Andes コアのローカルメモリ(ILM/DLM)として実装され、MDLMB のベースが 0x80000 であることを示す。
  - ae350 は dts/riscv/andes/andes_v5_ae350.dtsi:42, 297 で `andestech,ilm`/`andestech,dlm` ノードを宣言している。
- 導入時期と顕在化時期: いずれも `e1dfe8e7fb2`(main 未リリース)。B91 が Andes 共通 `__reset` を使い始めたのは `7ee9fd978c0`(v4.3.0)で、v4.3.0〜v4.5.0 の `__reset` には ILM/DLM の操作が無い。
- 原因コミット特定の確度: ソース上の因果関係から特定。生成物でコードの存在を確認。
- ハードウェア依存の仮定(実機未確認): (1) TLSR951x の `micm_cfg`/`mdcm_cfg` がローカルメモリの存在を報告する、(2) `milmb.IEN`/`mdlmb.DEN` のクリアが実際に効く、(3) 無効化後の 0x80000 番地へのアクセスが RAM に届かない。(1)(2) は HAL が同 CSR に書き込んでいることから妥当と考えるが、(3) を含め実機またはベンダ資料での確認が必要。

### 2.5 M-046: mapped partition 移行後の `FLASH_LOAD_OFFSET` と spi_burn ランナー

- 分類案: 共通機能変更への追従漏れ(限定条件)。
- 発生条件: MCUboot 連携など `CONFIG_USE_DT_CODE_PARTITION=y` のビルドで、`west flash --dt-flash=y` を使う。既定の `--dt-flash` は無効。
- 期待動作: アプリケーションイメージを slot0(フラッシュ先頭から 0x10000)へ書き込む。
- 実際の挙動(ソース上の推論):
  - `081a58a286f` でボード DTS のフラッシュノードに `ranges = <0x0 0x20000000 0x100000>` が付き、パーティションの reg は 0x20010000 に変換される(生成物 devicetree_generated.h:6968)。
  - Kconfig.zephyr:130-158 は `FLASH_LOAD_OFFSET` を `if !FLASH_USES_MAPPED_PARTITION` の内側で定義するが、boards/telink/tlsr9518adk80d/Kconfig.defconfig:12-13 は同シンボルに `default $(dt_chosen_reg_addr_hex,zephyr,code-partition) if USE_DT_CODE_PARTITION` を与え続けている。ボード側の定義は `FLASH_USES_MAPPED_PARTITION` に依存しないため、シンボルは可視のままで値は 0x20010000 になると考えられる(従来の fixed-partitions では 0x10000)。
  - spi_burn.py:59-65 は `CONFIG_HAS_FLASH_LOAD_OFFSET` が y なら `CONFIG_FLASH_LOAD_OFFSET` をそのまま `--addr` に渡す。共通の `flash_address_from_build_conf()`(core.py:829-845、mapped partition を処理する)を使っていない。この共通関数を mapped partition 対応にした `b8168a20265` のメッセージは「mapped partition では `CONFIG_FLASH_LOAD_OFFSET` はもう設定されないので、DT の reg アドレスを使う」としており、spi_burn.py はこの変更の対象外だった。
  - 仮にボード側の既定が効かず `CONFIG_FLASH_LOAD_OFFSET` が .config に出ない場合は、`build_conf['CONFIG_FLASH_LOAD_OFFSET']` の参照が失敗する。どちらの場合も spi_burn の `--dt-flash` 経路は成立しない。
- 影響: SPI_burn に 0x20010000 がオフセットとして渡る。書き込み失敗か誤った位置への書き込みになる。リンクアドレスは共通 linker.ld が DT から求めるため影響しない。
- 根拠の限界: Kconfig の実評価をしていない。MCUboot 構成の .config で `CONFIG_FLASH_LOAD_OFFSET` と `CONFIG_FLASH_USES_MAPPED_PARTITION` を確認する必要がある(4 章)。
- 導入時期と顕在化時期: いずれも `081a58a286f`(v4.5.0)。`783103ebf60`(v4.2.0)より前は `--dt-flash` 自体が効かず、常に `--addr`(既定 0x0)が使われていた。
- 原因コミット特定の確度: ソース上の因果関係から特定(Kconfig 評価は推論)。

### 2.6 M-008(未確認): PLIC のエッジトリガ処理が B91 では無効

- 事実: HEAD では `PLIC_SUPPORTS_TRIG_TYPE`/`_EDGE` が `DT_HAS_ANDESTECH_NCEPLIC100_ENABLED` に依存し、B91 の plic0 は `sifive,plic-1.0.0` のみのため、全ソースをレベルトリガとして扱う(ISR 実行後に complete)。v3.5.0 は全 PLIC で 0xe4001080 のトリガ種別レジスタを参照し、エッジなら ISR 前に complete していた。
- 不具合と判定しない理由: HAL(plic.h:218-230)は claim → 処理 → complete の順で、トリガ種別レジスタの定義を持たない。B91 のソースがエッジトリガかどうかを示す一次資料が手元に無い。
- 必要な追加検証: Telink のデータシートまたは SDK 文書で PLIC のトリガ種別を確認する。実機で UART/RF 割り込みの取りこぼしを確認する。M-006 の解消が前提。

### 2.7 M-023(未確認): mcache_ctl の追加ビット

- 事実: 旧 B91 start.S は mcache_ctl の bit 0(IC_EN)と bit 1(DC_EN)のみ設定していた。HEAD の共通 `__reset` は 0x201(IC_EN、IPREF_EN)と 0x2402(DC_EN、DPREF_EN、write-around 4 ライン)を設定する。また旧コードにあった `fence.i` は無い。
- 必要な追加検証: TLSR951x(D25F)でこれらのフィールドが実装されているか(未実装なら書き込みは無視されるはず)、XIP フラッシュ上での性能や安定性に差が出ないかを実機で確認する。

### 2.8 M-037(未確認): `CONFIG_CACHE_MANAGEMENT=y` 時の Andes キャッシュドライバ

- 事実: B91 は `CACHE_TYPE` の既定を `EXTERNAL_CACHE` とし、`andestech,andescore-v5` compatible により `CACHE_ANDES` が有効になる。既定構成は `CACHE_MANAGEMENT` 未設定でこの経路を通らない。
- 必要な追加検証: `CONFIG_CACHE_MANAGEMENT=y` でのビルドと、drivers/cache/cache_andes.c が使う CCTL 系 CSR が TLSR951x で使えるかの実機確認。

## 3. 削除済み機能の一覧

| 機能 | 削除コミット | 導入バージョン | 削除理由(コミットメッセージ等で確認できたもの) | 移動、統合、代替 |
|---|---|---|---|---|
| Bluetooth HCI ドライバ `drivers/bluetooth/hci/hci_b91.c`、`CONFIG_BT_B91`、ボード defconfig の BT 関連既定 | `f48a57b2a84` Bluetooth: drivers: Remove unmaintained B91 HCI driver | v3.7.0 | hal_telink に west blobs 対応が無くビルドできない。blob を手で用意してもコードが古くビルドできない。数年間保守されていない | 代替なし。同コミットで west.yml の hal_telink を `4226c7f`("drivers: Disable BLE support")へ更新。HAL の CMake には `CONFIG_BT_B91` 参照が残るが、未定義で偽になる |
| `samples/bluetooth/peripheral_sc_only/boards/tlsr9518adk80d.conf` | `09e86f3b69b` Bluetooth: Host: Remove HCI ECC emulation | v4.1.0 | HCI ECC エミュレーション自体の削除に伴う | 代替なし(HCI ドライバが既に無い) |
| DT binding `dts/bindings/timer/telink,machine-timer.yaml`(compatible `telink,machine-timer`) | `f11f68eade4` drivers: timer: Harmonize mtime-based RISC-V timers | v4.1.0 | mtime 系タイマの binding と ifdef を単一の拡張可能な binding に統合 | `riscv,machine-timer` へ統合。B91 の dtsi は同コミットで移行(M-015。IRQ の親は M-014) |
| Kconfig `TELINK_B91_HWDSP`、`TELINK_B91_PFT_ARCH` | 非推奨化 `7ee9fd978c0`(v4.3.0)、削除 `b6f070f06b2` soc: telink: tlsr: tlsr951x: kconfig: Remove deprecated Kconfigs(v4.5.0) | v4.5.0 | 非推奨期間の終了 | `RISCV_CUSTOM_CSR_ANDES_HWDSP`、`RISCV_CUSTOM_CSR_ANDES_PFT`。PFT は既定 y から既定 n に変わった。HWDSP は Andes ツールチェーンが必要 |
| SoC Kconfig の `RISCV_HAS_CPU_IDLE`、`RISCV_HAS_PLIC`、`RISCV_GP`、`PINCTRL`、`SYS_CLOCK_HW_CYCLES_PER_SEC` の defconfig 既定、`select INCLUDE_RESET_VECTOR`、`select CPU_HAS_FPU`、`select ATOMIC_OPERATIONS_BUILTIN`、ISA の個別 select | `72e52a06aa4`、`253af41150b`、`dfa08eff2c5`、`7ee9fd978c0`、`24669df2078`、`514258aa23d`、`72bd920bfa6` | v3.6.0〜v4.5.0 | 共通側の仕組みへの移行 | それぞれ M-034、M-012、M-031、M-056、M-017、M-021、M-028、M-029、M-027 |
| 旧パス `soc/riscv/riscv-privileged/telink_b91/`、`boards/riscv/tlsr9518adk80d/` | `72e52a06aa4`、`8dc3f856229` | v3.6.0 / v3.7.0 | SoC フォルダ再編、HWMv2 | `soc/telink/tlsr/tlsr951x/`、`boards/telink/tlsr9518adk80d/` へ移動 |
| `samples/drivers/adc/boards/tlsr9518adk80d.overlay` | `6173f71d42c` | v3.7.0 | サンプルの改名 | `samples/drivers/adc/adc_dt/boards/` へ移動 |

`tests/drivers/adc/adc_api`、`tests/drivers/gpio/gpio_basic_api`、`tests/drivers/spi/spi_loopback` の B91 overlay と `samples/net/openthread/coprocessor` の conf/overlay は HEAD に残っている(削除されていない)。

## 4. ビルド検証の実施状況

対応表の作成時点で「要ビルド検証」とした項目の実施状況 (ビルド構成の番号は verification.md 4節)。

| 項目 | 実施状況 |
|---|---|
| M-046: MCUboot 構成の `.config` とリンクアドレス | 実施 (#15)。`CONFIG_FLASH_LOAD_OFFSET=0x20010000`、ROM 0x20010000/0x70000。推論どおり (F-24) |
| 各ドライバのビルド (ADC、I2C、SPI、PWM、Flash、Entropy、IEEE 802.15.4、OpenThread)。M-047、M-053、M-086 を兼ねる | 実施 (#14、#17〜#26)。すべて成功 |
| オプション構成: `RISCV_CUSTOM_CSR_ANDES_PFT`、`RISCV_CUSTOM_CSR_ANDES_HSP`、`CONFIG_ASSERT` | 実施 (#3、#6、#7)。成功 |
| M-006 の対照 (`CONFIG_MAX_IRQ_PER_AGGREGATOR` の有無) | 反証ラウンドで qemu_riscv32 (同じ PLIC ドライバ) の対照ペアを実行。0 を与えると最初の PLIC 割り込みで致命的エラー、既定値では正常 (findings.md F-04) |
| M-014、M-022 の対照 (overlay で DT を変えたビルド) | 未実施。修正案の検証に相当するため、修正 PR の検証項目として findings.md に記載 |
| v3.7.0、v4.0.0、v4.5.0 での履歴ビルド | 未実施。`git show` によるソース比較で判断した (v3.5.0 のみビルド済み、#2) |
| RTIO 経路 (`CONFIG_SPI_RTIO`、`CONFIG_I2C_RTIO`)、`CONFIG_CACHE_MANAGEMENT=y`、`CONFIG_PLIC_SHELL=y` | 未実施 (coverage.md の未確認項目) |

## 5. 参照した一次資料

### 5.1 Zephyr ソース(HEAD `25a3404639c`)

- B91 固有: `soc/telink/tlsr/**`、`boards/telink/tlsr9518adk80d/**`、`dts/riscv/telink/telink_b91.dtsi`、`dts/bindings/*/telink,b91-*.yaml`、`dts/bindings/cpu/telink,b91.yaml`、`drivers/{adc/adc_b91.c, entropy/entropy_b91_trng.c, flash/soc_flash_b91.c, gpio/gpio_b91.c, i2c/i2c_b91.c, ieee802154/ieee802154_b91.[ch], pinctrl/pinctrl_b91.c, pwm/pwm_b91.c, serial/uart_b91.c, spi/spi_b91.c}`、各 `Kconfig.b91`、`modules/Kconfig.telink`、`scripts/west_commands/runners/spi_burn.py`、`boards/common/spi_burn.board.cmake`、samples/tests 配下の B91 用 overlay/conf
- 共通: `drivers/interrupt_controller/intc_plic.c`、`Kconfig.plic`、`Kconfig.multilevel`、`include/zephyr/drivers/interrupt_controller/riscv_plic.h`、`include/zephyr/irq_multilevel.h`、`include/zephyr/sw_isr_table.h`、`include/zephyr/devicetree.h`(3464-3551 行)、`soc/common/riscv-privileged/{soc_common_irq.c, vector.S, soc_irq.S, Kconfig}`、`arch/riscv/core/reset.S`、`arch/riscv/Kconfig`、`arch/riscv/custom/andes/{reset.S, Kconfig, Kconfig.core, csr_irq.inc, csr_context.h, andes_csr.h, CMakeLists.txt}`、`arch/Kconfig`(CACHE_TYPE)、`drivers/cache/Kconfig.andes`、`drivers/timer/riscv_machine_timer.c`、`drivers/timer/Kconfig.riscv_machine`、`dts/bindings/timer/riscv,machine-timer.yaml`、`dts/bindings/sram/andestech,{ilm,dlm}.yaml`、`dts/riscv/andes/andes_v5_ae350.dtsi`、`include/zephyr/arch/riscv/common/linker.ld`、`Kconfig.zephyr`(85-158 行)、`scripts/kconfig/kconfiglib.py`、`scripts/kconfig/kconfig.py`、`scripts/kconfig/kconfigfunctions.py`、`scripts/west_commands/runners/core.py`(815-845 行)、`cmake/compiler/gcc/target_riscv.cmake`、`drivers/spi/spi_context.h`、`include/zephyr/drivers/{uart.h, uart/uart_internal.h, adc.h}`、`include/zephyr/device.h`(1446-1497 行)、`kernel/Kconfig.device`、`west.yml`
- 文書: `doc/releases/migration-guide-3.6.rst`、`-3.7.rst`、`-4.0.rst`、`-4.1.rst`、`-4.2.rst`、`-4.3.rst`、`-4.4.rst`、`-4.5.rst`、`-draft.rst`、`doc/releases/release-notes-draft.rst`(MAX_IRQ_PER_AGGREGATOR の言及箇所のみ)

移行ガイドは 3.6 を該当章ごとに読み、3.7 以降は Build System、Kernel、Devicetree、Device Drivers(共通部、ADC、Entropy、Flash、GPIO、I2C、IEEE 802.15.4、Interrupt Controller、Pin Control、PWM、Radio、Serial、SPI、Timer、Power Management)、Other subsystems(Flash map、Random、Logging、RTIO)、Tools、Architectures、OpenThread の各節を抽出して読んだ。Bluetooth、個別ベンダ(STM32、NXP、Nordic など)、Networking 本体、Boards 節の個別ボード項目は、B91 関連語(telink、tlsr、b91、riscv、andes、802.15.4、openthread)の検索のみ。リリースノートは通読していない。

### 5.2 Zephyr の過去リビジョン(`git show` で参照)

- `v3.5.0`: `scripts/dts/gen_defines.py`(write_interrupts)、`include/zephyr/irq.h`、`soc/riscv/riscv-privileged/common/soc_common_irq.c`、`drivers/interrupt_controller/intc_plic.c`、`drivers/timer/riscv_machine_timer.c`、`dts/bindings/timer/telink,machine-timer.yaml`、`soc/riscv/riscv-privileged/telink_b91/{Kconfig.series, Kconfig.soc, Kconfig.defconfig.series, CMakeLists.txt}`、`arch/Kconfig`、`include/zephyr/net/ieee802154_radio.h`、B91 ドライバ各ファイル、`west.yml`
- `5b9f82668b4^`: `soc/riscv/riscv-privileged/telink_b91/Kconfig.defconfig.series`、`dts/riscv/telink/telink_b91.dtsi`、`drivers/serial/uart_b91.c`、`drivers/interrupt_controller/{Kconfig.multilevel, Kconfig.plic, intc_plic.c}`
- `v4.0.0`: `drivers/interrupt_controller/intc_plic.c`(PLIC_MIN_IRQ_NUM)

### 5.3 コミット(差分またはメッセージを確認したもの)

`5b9f82668b4`、`e538b0e5a67`、`df2c0681d3f`、`734a7db5c4e`、`3799e0f498f`、`c5f5b964c15`、`8f9ebb652f8`、`c710f8892be`、`63cdaea216b`、`cb6bfc09893`、`0a3fe405050`、`8db1a5add22`、`9109cfe3466`、`f11f68eade4`、`42fb9067e47`、`dfa08eff2c5`、`786153be629`、`7ee9fd978c0`、`679ce42f15a`、`e1dfe8e7fb2`、`cb583995b8e`、`081a58a286f`、`783103ebf60`、`41560931215`、`bea75bb1388`、`22f53a6bb19`、`6046368e595`、`4bbf14ff99f`、`753b285285c`、`9528e539bea`、`d145faab7e3`、`b6f070f06b2`、`f48a57b2a84`。表に挙げたその他のコミットは `git log` の件名、対象パス、含有タグで確認した。対応表の全コミットについて、HEAD の祖先であることと含有タグを確認した一覧は `/home/user/wt/agentA/commits.txt`。

### 5.4 HAL(hal_telink `4226c7f`、一部 `38573af` と比較)

`tlsr9/CMakeLists.txt`、`Kconfig`、`zephyr/module.yml`、`tlsr9/Kconfig`、`tlsr9/drivers/B91/{core.h, plic.h, plic.c, sys.c, sys.h}`、`tlsr9/drivers/B91/reg_include/plic_reg.h`

### 5.5 ビルド生成物(読み取りと逆アセンブルのみ)

`/home/user/wt/builds/hello/zephyr/{.config, zephyr.dts, isr_tables.c, zephyr.elf, include/generated/zephyr/{autoconf.h, devicetree_generated.h}}`、`zephyr/drivers/gpio/CMakeFiles/drivers__gpio.dir/gpio_b91.c.obj`、`zephyr/drivers/interrupt_controller/CMakeFiles/drivers__interrupt_controller.dir/intc_plic.c.obj`、`CMakeCache.txt`。逆アセンブルには `/root/zephyr-sdk-1.0.1/gnu/riscv64-zephyr-elf/bin/riscv64-zephyr-elf-objdump` を使用。

Telink のデータシート、SDK 文書、RISC-V 仕様書の本文は参照していない(対応表の作成では Web アクセスなし)。ハードウェアに関する記述は HAL のソースとコメントに基づく。

## 6. 禁止資料の偶発参照

なし。`/home/user/zephyr`、fork、GitHub の Issue/PR、第三者パッチ、派生 FW、既存のレビュー記録は参照していない。Web 検索と Web 取得は行っていない。コミットメッセージや移行ガイドに現れる Issue/PR 番号の本文は取得していない。HEAD の祖先でない参照(`remotes/origin/*` など)は見ていない。

## 7. 対応表の範囲外で気付いた点(従来からの実装に関するもの)

API 移行の観点では「影響なし」だが、対応表の作成中に気付いた点。いずれも v3.5.0 から同じコード。その後、担当B/C の調査で確認され、findings.md に収録した (順に F-16、F-09、F-11、F-22、F-40、(M-058 の注記)、F-40)。

- uart_b91.c:405: `uart_b91_fifo_fill()` が送信ループ内で **RX** バッファ数(`uart_b91_get_rx_bufcnt`)を見て中断している。TX の空きを見る意図と思われる。
- ieee802154_b91.c:275-297: `CONFIG_IEEE802154_L2_PKT_INCL_FCS=n`(ネイティブ 802.15.4 L2 の既定)では ACK フレームの `length` が 3 になり、`B91_PAYLOAD_MIN`(5)の検査で "Invalid length" として捨てられる。291 行の ACK 判定(`length == 3 + 2`)にも到達しない。OpenThread(FCS 込み)では成立する。
- ieee802154_b91.c:576-580: ACK 待ちのタイムアウトで `-EAGAIN` を返す。無線 API の契約は `-ENOMSG`(M-084)。
- spi_b91.c:396-402: `spi_b91_config()`(ハードウェア設定と `ctx.config` の更新)を `spi_context_lock()` の前に呼んでいる。
- soc Kconfig.defconfig:12-13: `config XIP default n` は imply により効果が無い(M-030)。
- telink,b91-gpio.yaml に `ngpios` の既定が無く、8 ピンのポートに対して `port_pin_mask` が 0xffffffff になる(M-058)。
- M-007 の注記のとおり、`NUM_IRQS` = 64 かつ `2ND_LVL_ISR_TBL_OFFSET` = 0 で、レベル 1 とレベル 2 が ISR テーブルのスロットを共有している。M-006 を直す際は、`2ND_LVL_ISR_TBL_OFFSET`、`MAX_IRQ_PER_AGGREGATOR`、`NUM_IRQS` をまとめて見直す必要がある(ae350 は 12 / 52 の組み合わせ)。
