# 指摘事項

対象: upstream `25a3404639c4f7c2ac669cfb57a84a9edcf64143` の Telink B91 (TLSR951x) 対応。行番号は対象SHAのもの。HAL の行番号は hal_telink `4226c7f` の `tlsr9/drivers/B91/` 配下。

- 重大度: Critical (システム停止・重大な破損) / High (正常な利用条件での機能障害) / Medium (限定条件での誤動作・仕様違反) / Low (軽微)。
- 分類: 共通機能変更への追従漏れ / 従来からの実装不備 / Zephyr共通実装の問題 / HALとの不整合 / その他 / 原因未確定。
- 原因コミットの確度: 実行比較で確認済み / ソース上の因果関係から特定 / 状況証拠による推定。本監査には実機の実行比較が無いため「実行比較で確認済み」は無い。v3.5.0 と対象SHAの**生成物比較**で裏付けたものはその旨を書いた。
- 検証手段の記号 (【静的】【ビルド】【生成物】【ホスト実行】) は verification.md 1節。**どの指摘も実機では確認していない。**
- 「確認済みの不具合」(1〜4節) は、ソースと生成物でコード上の事実を確認できたもの。ハードウェアの挙動に依存する帰結は各指摘の「ハードウェア依存の仮定」に分けて書いた。「未確認の懸念」(5節) は、コード上の事実だけでは不具合と断定できないもの。

## 0. 一覧

### 0.1 重大度別の集計 (確認済みの不具合)

| 重大度 | 件数 | 指摘 |
|---|---|---|
| Critical | 4 | F-01、F-02、F-03、F-04 (F-01 と F-02 は症状がハードウェア前提に依存) |
| High | 5 | F-05、F-06、F-07、F-08、F-09 |
| Medium | 14 | F-10〜F-23 |
| Low | 17 | F-24〜F-40 |
| 未確認の懸念 | 11 | U-01〜U-11 |

### 0.2 原因による関連付け

| 根本原因 | 指摘 |
|---|---|
| R-A: v3.5.0-rc1 の `5b9f82668b4` で B91 の IRQ 番号が多段エンコード値になったが、コンパイルを通す修正しか行われなかった | F-03 (タイマ)、F-05 (GPIO)。v3.5.0 時点の UART/802.15.4 の PLIC enable 不整合も同根 (v3.6.0 の共通側変更で解消) |
| R-B: 多段割り込み/PLIC の共通側再設計 (v3.6.0〜v4.0.0) で必要になった Kconfig を B91 が設定していない | F-04。F-40 の ISR テーブル共有も同じ設定群 |
| R-C: Andes 共通コードへの移行 (v4.3.0 `7ee9fd978c0`) とその後の共通側拡張で、B91 固有の起動前提 (ILM/DLM、コピー前の misaligned 許可) が崩れた | F-01、F-02 |
| R-D: 802.15.4 ドライバの ACK 長の扱いが FCS 設定と一致していない (2021年の初版から) | F-08、F-09。F-11、F-14 は同じ ACK 経路 |
| R-E: 各ドライバ導入時 (2021〜2022年) の HAL 呼び出し規約の取り違えと API 契約の未充足 | F-06、F-07、F-16〜F-23、Low の大半 |
| R-F: 保守者不在 (MAINTAINERS に Telink の board/soc/driver 領域が無い)。ツリー全体の機械的な一括変更は適用されるが、B91 の実行時検証が行われていない | 全体の背景 |

### 0.3 指摘の重なり (実機で観測できる順序)

対象SHAでは複数の障害が直列に重なっている。実機で後段の指摘を観測するには前段の修正が必要になる。

1. 起動: F-02 (該当構成のみ) → F-01。ここで止まれば以降は観測できない。
2. 起動できた場合: F-03 (タイムアウトが満了しない)、F-04 (最初の PLIC 割り込みで致命的エラー)。
3. F-04 を直した後に観測可能になるもの: F-05 (GPIO 割り込み)、F-08〜F-15 (無線)、F-16〜F-18 (UART 割り込み駆動)。

---

## 1. Critical

### F-01 Andes 共通 `__reset` が B91 の ILM/DLM を無効化する

- 重大度: Critical (症状はハードウェア依存の仮定つき)
- 分類: 共通機能変更への追従漏れ (共通側の変更時に、既存利用者である B91 の DT が更新されなかった。Zephyr共通実装の問題とも言える)
- 対象: `arch/riscv/custom/andes/reset.S:115-155` (無効化は 133, 154 行)、`dts/riscv/telink/telink_b91.dtsi:46-48, 57-59` (`ram_ilm`/`ram_dlm` は `mmio-sram` のみ)、`boards/telink/tlsr9518adk80d/tlsr9518adk80d.dts:87-93`
- 発生条件: 対象SHAの全ビルド。リセット直後。
- 期待動作: `__reset` 通過後も 0x00000000 (ILM、128 KiB。ram_code と retention_data) と 0x00080000 (DLM、128 KiB。`zephyr,sram`) が RAM として使える。
- 実際の挙動:
  - B91 は `andestech,andescore-v5` compatible を持ち `CONFIG_INCLUDE_RESET_VECTOR` が未設定のため、Andes 共通の `__reset` がリンクされる (map で `reset` セクションが Andes 版の reset.S.obj であることを確認)。
  - DT に `andestech,ilm` / `andestech,dlm` ノードが無いので `#else` 側が選ばれ、`micm_cfg` (0xfc0) / `mdcm_cfg` (0xfc1) のサイズ欄が非0なら `csrci milmb,1` / `csrci mdlmb,1` でイネーブルを落とす。
  - 直後の `__initialize` は sp を DLM 上の `z_interrupt_stacks` に設定してすぐ書き込む。再有効化する経路は HAL `sys_init()` (`soc_early_init_hook()` から。BSS クリアとデータコピーより後) だけで、その `sys_init()` 自身が CSR 書き込みより前に ILM 上の `analog_write_reg8` を呼ぶ。
- 影響: ILM/DLM が切り離されるなら、コンソール出力前に起動が破綻する。対象SHAの B91 は起動しない。
- 技術的根拠:
  - 【生成物】対象SHA hello_world の `__reset` (0x200000b8): `csrr t0,0xfc0; lui t1,0xf8; and; beqz; csrci 0x7c0,1` / `csrr t0,0xfc1; ...; csrci 0x7c1,1` / `jal __initialize` (`evidence/main/target_hello_disasm.txt`)。v3.5.0 の `__reset` は `jal __initialize` のみ (`evidence/main/v350_hello_disasm.txt`)。
  - 【静的】HAL `sys.c:87-88` の `write_csr(NDS_MILMB,0x01); write_csr(NDS_MDLMB,0x80001);`。`sys.h:99-104` は CPU 側の RAM を 0x00000〜/0x80000〜、バス側を 0xc0000000/0xc0200000 と記述し、DMA 用に `convert_ram_addr_cpu2bus()` で変換している。B91 の RAM が Andes のローカルメモリで、DLM のベースが 0x80000 であることを示す。
  - 【静的】`dts/bindings/sram/andestech,ilm.yaml` の説明、`dts/riscv/andes/andes_v5_ae350.dtsi:42, 297` (ae350 は両ノードを宣言)。移行ガイド (3.6〜draft) にこの要件の記載は無い。
- ハードウェア依存の仮定 (実機未確認): (a) TLSR951x の `micm_cfg`/`mdcm_cfg` がローカルメモリの存在を報告する。(b) `milmb.IEN`/`mdlmb.DEN` が書き込み可能。(c) 無効化後、CPU から見た 0x0/0x80000 が RAM として応答しない。(a)(b) は HAL が同 CSR にベースアドレスつきで書き込んでいることから妥当。(c) については、リセット直後から RAM が使えている事実に2つの説明があり得る: H1「リセット時点で IEN=DEN=1」(この場合は指摘どおり起動不能)、H2「リセット時点では無効で、同じ RAM がバス経由で 0x0/0x80000 に見える」(この場合は無害)。HAL がバス側アドレスを 0xc0000000/0xc0200000 としている点は H1 を支持するが、H2 を完全には排除できない。
- 導入時期と顕在化時期: いずれも `e1dfe8e7fb2` "arch: riscv: andes: add support for ILM/DLM initialization" (2026-11-13 コミット、main 未リリース)。前提は `7ee9fd978c0` (v4.3.0) で B91 が Andes 共通 `__reset` を使い始めたこと。v4.3.0〜v4.5.0 の `__reset` には ILM/DLM 操作が無い。
- 原因コミットの確度: ソース上の因果関係から特定。v3.5.0 と対象SHAの生成物比較でコードの有無を確認。
- 検証方法: 実施済み=【静的】【生成物】。未実施=実機起動。修正の検証には、DT に `andestech,ilm`/`andestech,dlm` を与えたビルドで `__reset` が `csrsi` に変わること、XIP 時の ECC 初期化 (DLM 全域クリア) が B91 の起動手順 (start.S が先に ILM へコピーする) と両立することの確認が要る。
- 反証の結果 (担当B、R1): **反証不成立**。`__reset` が B91 の起動経路で実行されること、無効化命令が生成されていること、使用前に再有効化する経路が無いこと、導入コミットの特定を独立に確認。帰結 (起動不能) は仮定 H1 に依存する点を明記するよう指摘があり、上記に反映した。

### F-02 start.S が misaligned access の許可より前に非整列ワードアクセスで ILM へコピーする

- 重大度: Critical (症状はハードウェア依存の仮定つき。該当構成のみ)
- 分類: 共通機能変更への追従漏れ (Andes 共通コードへの移行で初期化順序が変わった)。リンカスクリプトの整列不備は従来からの実装不備
- 対象: `soc/telink/tlsr/tlsr951x/start.S:53-63` (`_RAMCODE_INIT`)、`soc/telink/tlsr/tlsr951x/linker.ld:33-53`、`arch/riscv/custom/andes/reset.S:157-159`
- 発生条件: リンクされる HAL の retention 変数の合計サイズが4の倍数にならない構成。確認できた範囲では、IEEE 802.15.4 / OpenThread 構成 (ram_code 先頭 0x66) と ADC 単独構成 (0x5e)。hello_world、GPIO、SPI 構成 (0x5c) と、ADC + entropy を含む全周辺ドライバ構成 (0x68) は整列する。
- 期待動作: ram_code の ILM へのコピーが例外なく完了する。
- 実際の挙動: `ram_code` 出力セクションの整列は2で、`. = ALIGN(8)` はセクションの内側にあるため `ADDR(ram_code)` (= `_RAMCODE_VMA_START`) は直前の `retention_data` の終端で決まる。該当構成では VMA も LMA も4バイト境界から外れ、`lw t0,0(t1)` / `sw t0,0(t2)` の全反復が非整列アクセスになる。この時点は `__start` より前で、非整列アクセスを許可する `csrs mmisc_ctl,(1<<8)|(1<<6)` (共通 `__reset` の末尾) より前、mtvec も未設定である。
- 影響: リセット直後の非整列アクセスが例外になるなら、該当構成 (ボードが対応を掲げる OpenThread を含む) は起動しない。
- 技術的根拠:
  - 【生成物】無線6構成で `_RAMCODE_VMA_START`=0x66、`_RAMCODE_LMA_START` も 4n+2。ADC 2構成で 0x5e (`evidence/radio-board/ramcode-alignment-all-builds.txt`)。反証ラウンドで担当Bが `tests/drivers/build_all/ieee802154` を独立にビルドして再現し、コピーループの初期値 (`t1=0x2001962a`, `t2=0x66`) を逆アセンブルで確認。
  - 【静的】v3.5.0 の `start.S` はコピーループより前に `csrs NDS_MMISC_CTL,(1<<8)|(1<<6)` を実行していた。`7ee9fd978c0` がこの14行を start.S から削除し、共通 `__reset` (コピーより後) に委ねた。リンカスクリプトは v3.5.0 と同一。
- ハードウェア依存の仮定 (実機未確認): mmisc_ctl の当該ビットのリセット値が0で、その状態の非整列 `lw`/`sw` が例外になること。ツリーと HAL にリセット値の記述は無く、「Enable misaligned access」というコメントと、ベンダが書いた旧 start.S の順序が既定で無効であることを示唆するにとどまる。MCUboot 経由の起動では、ブートローダ側が許可ビットを立てたまま跳ぶため通る可能性がある。
- 導入時期と顕在化時期: 順序の変化は `7ee9fd978c0` (v4.3.0)。整列不備そのものは SoC 導入時から。
- 原因コミットの確度: ソース上の因果関係から特定 (v3.5.0 との start.S 差分)。
- 検証方法: 実施済み=【静的】【生成物】。未実施=実機で無線構成を起動。
- 反証の結果 (担当B、R2): **反証不成立**。非整列を独立のビルドで再現。該当条件の記述を「無線/ADC 構成」から「retention_data 終端が4の倍数にならない構成」に補正するよう指摘があり、反映した。
- 補足: F-02 の箇所は F-01 の箇所より前に実行される。

### F-03 システムタイマ割り込みが有効化されない (mie.MTIE が立たない)

- 重大度: Critical
- 分類: 従来からの実装不備 (比較元 v3.5.0 に既に存在。起源は v3.5.0-rc1 の共通機能変更 (多段割り込み) への追従時)。v3.5.0 以降の `f11f68eade4` でも解消されていない
- 対象: `dts/riscv/telink/telink_b91.dtsi:226-231` (`interrupts-extended = <&plic0 7 0>`)、関連: `drivers/timer/riscv_machine_timer.c:22, 183-185`、`soc/common/riscv-privileged/soc_common_irq.c:54-64`
- 発生条件: 常時。
- 期待動作: `sys_clock_driver_init()` の `irq_enable(TIMER_IRQN)` が mie の bit 7 (MTIE) を立て、mtimecmp 一致で `timer_isr` が呼ばれる。
- 実際の挙動: mtimer の割り込み親が plic0 のため `DT_INST_IRQN(0)` はレベル2のエンコード値 0x80b になる。`arch_irq_enable(0x80b)` はレベル2と判定して `riscv_plic_irq_enable()` に回し、PLIC ソース7 (HAL `plic.h:62` では `IRQ7_USB_CTRL_EP_SETUP`) のイネーブルを立てるだけで、mie には触れない。イメージ中で mie に新しいビットを立てる命令は `arch_irq_enable` のレベル1経路だけで、その呼び出しは PLIC 自身 (IRQ 11) のみである。
- 影響: システムティックが進まない。`k_sleep()`、`k_timer`、タイムアウトつき待ち、タイムスライスが満了せず、スリープしたスレッドは復帰しない。hello_world のように時間待ちをしないアプリだけが動く。カーネルの時間管理全体が機能しないため Critical とした。
- 技術的根拠:
  - 【生成物】対象SHA: `sys_clock_driver_init` が a0=0x80b で `z_riscv_irq_priority_set` と `arch_irq_enable` を呼ぶ。`arch_irq_enable` は `(irq>>8)&0xff != 0` なら `riscv_plic_irq_enable` へ分岐。mie への書き込みの全数 (`csrs mie,a5` 1箇所、`csrwi mie,0`、残りは HAL の退避/復元) を列挙 (`evidence/main/target_hello_disasm.txt`)。`devicetree_generated.h`: timer の irq=7、`IRQ_LEVEL 2`。
  - 【生成物】v3.5.0: 生成ヘッダの値 2059 (0x80b)、`arch_irq_enable(0x80b)` → `srli 8; addi -1` → `riscv_plic_irq_enable(7)` (`evidence/main/v350_hello_disasm.txt`)。
  - 【静的】v3.4.0 の DT は plic0 に親割り込みが無く、IRQ 番号は生値7で mie の bit 7 に対応していた。HAL `core.h:105-110` は mie の bit 11/7/3 を並べて扱う。`timer_isr` が `_sw_isr_table[7]` にあるのは、レベル2のオフセットが0でローカル番号7がそのまま index になるためで、PLIC ソース7が割り込んでも優先度0のため通知されない。
- ハードウェア依存の仮定: B91 のマシンタイマ (0xe6000000) の比較一致が標準どおり mip.MTIP (原因7) に接続されていること。v3.4.0 までの upstream 実装と HAL からの推定。
- 導入時期と顕在化時期: いずれも `5b9f82668b4` "riscv: telink_b91: fix compilation" (v3.5.0-rc1)。plic0 に `interrupts-extended = <&hlic 11>` を追加し、配下の全ノードの IRQ 番号がエンコード値になった。`f11f68eade4` (v4.1.0) は他 SoC のタイマノードを CPU 割り込みコントローラ直結の形式にした一方、B91 は plic0 を親にしたまま書き換えた。
- 原因コミットの確度: ソース上の因果関係から特定。v3.5.0 と対象SHAの生成物で同じ挙動を確認。`5b9f82668b4` の直前との比較は v3.4.0 のソース確認による。
- 検証方法: 実施済み=【静的】【生成物】(2リビジョン)。未実施=実機で `k_sleep()`。
- 反証の結果 (担当B、R3): **反証不成立**。mie の bit 7 を立てる別経路、PLIC ソース7経由でタイマが届く可能性、`wfi` 復帰でタイムアウトが処理される可能性を検討し、いずれも否定。重大度は「時間待ちを使わないアプリは動くため High とする余地もある」との指摘があった。カーネルの時間管理全体に及ぶため Critical を維持した。

### F-04 PLIC の `nr_irqs` が 0 になり、PLIC 経由の割り込みがすべて致命的エラーになる

- 重大度: Critical
- 分類: 共通機能変更への追従漏れ。共通側が任意の Kconfig (既定0、ビルド時検査なし) を実質必須にした面もある (Zephyr共通実装の問題)
- 対象: `soc/telink/tlsr/tlsr951x/Kconfig.defconfig` (`MAX_IRQ_PER_AGGREGATOR` の既定が無い)、関連: `drivers/interrupt_controller/intc_plic.c:609-611, 960-962, 1054`、`drivers/interrupt_controller/Kconfig.multilevel:30-32`
- 発生条件: PLIC 経由の割り込みが1回でも発生する。UART 割り込み駆動の送受信 (シェル、コンソール入力、OpenThread の UART)、IEEE 802.15.4、GPIO 割り込み。ボード既定の `CONFIG_UART_INTERRUPT_DRIVEN=y` だけでは発生せず、`uart_irq_*_enable()` が呼ばれた後に発生する。hello_world は該当しない。
- 期待動作: `plic_irq_handler()` が claim したローカル番号の ISR を呼ぶ。
- 実際の挙動: `nr_irqs` = `MIN(riscv,ndev + 1, CONFIG_MAX_IRQ_PER_2ND_LEVEL_AGGREGATOR)` = MIN(64, 0) = 0。ハンドラの `if (local_irq >= config->nr_irqs) z_irq_spurious(NULL);` が常に成立し、`z_irq_spurious()` は致命的エラー (既定ハンドラはシステム停止) になる。`plic_init()` の優先度クリアは0回、イネーブルのクリアは先頭1ワードのみになる。
- 影響: 該当機能を使うと最初の割り込みでシステムが停止する。
- 技術的根拠:
  - 【生成物】`.config`: `CONFIG_MAX_IRQ_PER_AGGREGATOR=0`、`CONFIG_MAX_IRQ_PER_2ND_LEVEL_AGGREGATOR=0` (担当B/C の全構成でも0)。`plic_config_0` の rodata: `... 03000000 3f000000 00000000 0b000000 ...` (max_prio=3、riscv_ndev=0x3f、**nr_irqs=0**、irq=0x0b)。`plic_irq_handler` は claim 値が非0なら無条件に `jal z_irq_spurious` (0x20000c7e)。
  - 【静的】`c710f8892be` の差分で `.num_irqs = DT_INST_PROP(n, riscv_ndev)` が `.nr_irqs = PLIC_MIN_IRQ_NUM(n)` に置き換わった。v3.6.0/v3.7.0 は `num_irqs` = 63、v3.5.0 は `PLIC_IRQS` = 64 で問題ない。v3.6.0〜対象SHAのどの時点でも B91 にこのシンボルの設定は無い (`git grep`)。移行ガイドに設定必須の記載は無い。
  - 【対照実行】反証ラウンドで担当Cが、同じ PLIC ドライバを使う qemu_riscv32 の shell_module を `CONFIG_MAX_IRQ_PER_AGGREGATOR=0` つきでビルド・実行し、起動直後に `FATAL ERROR 1: Unhandled interrupt` → `Halting system` を再現。既定値ではシェルが応答した (B91 ではない対照構成での確認)。
- ハードウェア依存の仮定: なし (PLIC が claim 値を返せば必ず発生する)。
- 導入時期と顕在化時期: いずれも `c710f8892be` "drivers: intc: plic: implement irq affinity configuration" (v4.0.0)。`PLIC_MIN_IRQ_NUM` 自体は `dd7193e4913` (v3.6.0) でシェル統計用に導入された。
- 原因コミットの確度: ソース上の因果関係から特定。対象SHAは生成物で確認、機序は対照構成の実行で確認。v3.7.0 と v4.0.0 の B91 ビルド比較は未実施。
- 検証方法: 実施済み=【静的】【生成物】、対照構成での実行。未実施=実機。
- 反証の結果 (担当C、R6): **反証不成立**。設定経路が無いこと、致命性、初期化順序を確認し、対照実行で裏付けた。発生条件の記述 (既定構成だけでは発生しない) と分類の併記を勧められ、反映した。
- 関連: 修正時は `2ND_LVL_ISR_TBL_OFFSET`、`MAX_IRQ_PER_AGGREGATOR`、`NUM_IRQS` をまとめて見直す必要がある (F-40)。

---

## 2. High

### F-05 GPIO 割り込みが機能せず、PLIC ドライバに不正な IRQ 番号を渡す

- 重大度: High (範囲外アクセスがバスエラーになる場合は Critical 相当。U-01)
- 分類: 従来からの実装不備 (割り込み不動作、`5b9f82668b4`) + 共通機能変更への追従漏れ (PLIC API の引数契約変更 `e538b0e5a67` 以降の範囲外アクセス)
- 対象: `drivers/gpio/gpio_b91.c:97, 115, 131, 167, 410` (`uint8_t irq = GET_IRQ_NUM(dev)`)、`:101-109`、`:216-217`、`:546`
- 発生条件: `gpio_pin_interrupt_configure()` を `GPIO_INT_MODE_DISABLED` 以外で呼ぶ (samples/basic/button、gpio-keys、gpio_basic_api の割り込みテスト)。ボード文書が button サンプルを案内している。
- 期待動作: 対象ピンの割り込みイネーブルが立ち、PLIC ソース25が有効化され、コールバックが呼ばれる。
- 実際の挙動: `DT_INST_IRQN(n)` = 0x1a0b を `uint8_t` に代入して 0x0b になり、`IRQ_GPIO` (25) / 26 / 27 との比較がすべて不成立。ピンの割り込みイネーブルは立たず (`__ASSERT(false, ...)` に到達)、`riscv_plic_irq_enable(0x0b)` は `irq_from_level_2(0x0b)` = 0xFFFFFFFF をローカル番号として 0x04001FFC を read-modify-write し、`riscv_plic_set_priority(0x0b, 1)` は 0xE3FFFFFC に書く。
- 影響: GPIO 割り込みが一切届かない。加えて PLIC レジスタ範囲外への読み書きが発生する。
- 技術的根拠: 【生成物】`gpio_b91_config_1` の rodata (`irq_num` = 0x00001a0b)、`gpio_b91_irq_set` の `lw a7,8(a5); zext.b a6,a7` 後の比較と `zext.b a0,a7; jal riscv_plic_irq_enable` (`evidence/drivers/hello-gpio_*.dis`、`hello-plic_irq_enable_set_state.dis`、`hello-riscv_plic_set_priority.dis`)。gpio_basic_api (`CONFIG_ASSERT=y`) では assert 経路に到達する (`gpiotest-gpio_b91_irq_set.dis`)。API 契約は `riscv_plic.h` の「`@param irq Multi-level encoded interrupt ID`」。
- 導入時期と顕在化時期: 切り詰めの導入は `5b9f82668b4` (v3.5.0-rc1。構造体メンバだけ `uint32_t` に広げ、ローカル変数の `uint8_t` を残した)。この時点で割り込み不動作 (当時は PLIC ソース11を誤って有効化)。範囲外アクセスになったのは `e538b0e5a67` (v3.6.0)。v3.4.0 は IRQ=25 の生値で整合していた。
- 原因コミットの確度: ソース上の因果関係から特定 (v3.4.0 / v3.5.0 / 対象SHAのソース比較と対象SHAの生成物)。
- 検証方法: 実施済み=【静的】【生成物】。未実施=実機。
- 反証の結果 (担当C、R7): **反証不成立**。IRQ 番号が生値にならないこと、切り詰め、PLIC 側に範囲検査が無いこと、アドレスの再計算を確認。
- 関連: F-04 を直さない限り、本件を直しても GPIO 割り込みは致命的エラーになる。

### F-06 I2C: 7bit アドレスを左シフトせずに HAL へ渡している

- 重大度: High
- 分類: HALとの不整合 / 従来からの実装不備
- 対象: `drivers/i2c/i2c_b91.c:104, 106`
- 発生条件: すべての I2C 転送。
- 期待動作: Zephyr の `addr` は7bitアドレスで、バス上の先頭バイトは `(addr << 1) | R/W`。
- 実際の挙動: HAL の `id` 引数は R/W ビットを含む8bit形式 (`i2c.c:215` `id & ~BIT(0)`、`:257` `id | BIT(0)`、`i2c_reg.h:49-56`「BIT[0] write/read、BIT[7:1] ID」)。ドライバは `addr` をそのまま渡すので、バス上では7bitアドレス `addr >> 1` を指定したことになる (例: `reg = <0x50>` のデバイスに対して 0x28 を呼ぶ)。
- 影響: 標準の7bit指定では目的のデバイスが NACK (`-EIO`) になるか、別アドレスのデバイスにアクセスする。`7bit << 1` を渡せば届くため、回避は可能だが Zephyr の I2C API とデバイスドライバ (DT の `reg`) の前提に反する。
- 技術的根拠: 【静的】HAL ソース。【生成物】`i2c_b91_transfer` は `addr` をシフトなしで `i2c_master_read/write` に渡し、`i2c_master_write` は `andi a0,a0,254` の結果をデータレジスタに書く (`evidence/drivers/allperiph-i2c_b91_transfer.dis`、`allperiph-i2c_master_write.dis`)。
- ハードウェア依存の仮定: データレジスタに書いた先頭バイトがそのまま送出されること (HAL の実装とコメントからの推定)。
- 導入時期: `fde0b96bb75` (v2.7.0、ドライバ導入時)。v3.5.0 でも同一。HAL の `i2c.c` も v3.5.0 指定版と同一。
- 原因コミットの確度: ソース上の因果関係から特定。
- 検証方法: 実施済み=【静的】【生成物】。未実施=実機でのバス波形。
- 反証の結果 (担当C、R8): **反証不成立**。ドライバにシフト演算が無いこと、HAL が一貫して8bit形式であること、in-tree に B91 向けの I2C overlay やアドレス形式の注記が無いことを確認。「バスが実質的に使えない」は強すぎるとの指摘があり、影響の記述を修正した。

### F-07 エントロピードライバの出力品質 (セキュリティ上の指摘、詳細は非公開扱い)

- 重大度: High (セキュリティ軸の評価。機能障害の基準では Medium 相当)
- 分類: HALとの不整合 / 従来からの実装不備
- 対象: `drivers/entropy/entropy_b91_trng.c`、HAL `trng.c`
- 概要: エントロピー API が想定する乱数源の性質を、ドライバが HAL 経由で供給する値が満たしていない。既定構成では乱数サブシステムの暗号用途の供給源になる。同ドライバにはスレッド安全性の不足もある。
- 記載範囲について: リポジトリの `AGENTS.md` と `.github/SECURITY.md` は、未公開の脆弱性を公開の場に記述しないよう求めている。このブランチは GitHub 上の fork にあるため、機序、根拠、再現方法、修正方針はこの記録に含めていない。詳細は作業ツリーの `review/b91-platform-audit/private/F-07-entropy.md` (commit していない) と、監査セッションの最終報告に記載した。upstream への連絡は Zephyr のセキュリティ報告手順に従うことを勧める。
- 導入時期: ドライバ導入時 (2021年)。v3.5.0 でも同一。
- 検証方法: 実施済み=【静的】【生成物】。未実施=実機での出力系列の評価。
- 反証の結果 (担当C、R9): **反証不成立** (事実関係は維持)。影響の表現に言い過ぎがあるとの指摘を受け、非公開の詳細記述を修正した。重大度はセキュリティ軸の評価であることを明記した。

### F-08 802.15.4 (OpenThread): 受信 ACK を FCS 抜きで L2 に渡し、ACK 済み送信が NoAck と報告される

- 重大度: High
- 分類: 従来からの実装不備 (ACK 長が FCS 設定と一致していない)。共通側の更新で顕在化 (api-migration.md M-093)
- 対象: `drivers/ieee802154/ieee802154_b91.c:214-223` (`b91_handle_ack`)、`:291-297`
- 発生条件: `CONFIG_NET_L2_OPENTHREAD=y` (`CONFIG_IEEE802154_L2_PKT_INCL_FCS=y`、Thread 1.2 以上。既定は 1.4)。AR=1 のユニキャスト送信が ACK されたとき。
- 期待動作: FCS を含める設定では、L2 に渡す ACK は FCS 2バイトを含む5バイト。ACK 済み送信は成功として完了する。
- 実際の挙動: RX ISR は長さ5で ACK と判定するが、`b91_handle_ack()` は3バイトだけ確保・コピーして渡す。OpenThread グルーはこれを `mLength=3` として OT コアに渡し、OT コアは FCS の除去に失敗して完全パース不可と判定、`ProcessEnhAckSecurity()` 冒頭の検査で `kErrorNoAck` とする。
- 影響: 相手に届き ACK も受けた送信が、MAC 層で NoAck と報告される。リンク失敗の計上、フラグメント送信の打ち切りなどにつながる。Thread ネットワークへの参加・維持が実際に成立しないかどうかは実機試験が無く未確認。
- 技術的根拠: 【生成物】OpenThread 構成の `b91_rf_isr` で ACK 経路の確保長が3 (`evidence/radio-board/disasm-b91_rf_isr-echo-server-ot.txt`)。【ホスト実行】OT `123c5b2` の `ParseFrom()` に Imm-Ack を長さ3で通すと `kErrorParse`、長さ5で成功 (`evidence/radio-board/ot-host-ack-parse.txt`)。【静的】`modules/openthread/platform/radio.c:172-205, 506-509`、OT `src/core/mac/mac.cpp:1400-1406, 1757`。他ドライバ (`ieee802154_nrf5.c:431-435`) は FCS 込みの長さで渡している。
- ハードウェア依存の仮定: 実機で Imm-Ack の受信割り込みが CRC 正常、PHR 長5で上がること。
- 導入時期と顕在化時期: 導入は `1c0ed946018` (v2.7.0、ドライバ初版)。顕在化は `ed3a39dfaec` (v4.5.0。west.yml の OpenThread 更新で `mParsedFully` の検査が入った)。直前のピンと v3.5.0 の OpenThread では無害。
- 原因コミットの確度: ソース上の因果関係から特定 (OT 側のパース結果のみホスト実行で確認)。
- 検証方法: 実施済み=【静的】【生成物】【ホスト実行】。未実施=実機での Thread 参加試験。
- 反証の結果 (担当B、R4): **反証不成立**。長さ計算、OT グルー、OT コアの3段と顕在化コミットを確認。
- 関連: F-04 が先に発動するため、対象SHAの実機では観測できない。

### F-09 802.15.4 (ネイティブ L2): 受信 ACK を認識できず、AR=1 の送信が常に失敗を返す

- 重大度: High
- 分類: 従来からの実装不備
- 対象: `drivers/ieee802154/ieee802154_b91.c:275-297`、`drivers/ieee802154/ieee802154_b91.h:16` (`B91_PAYLOAD_MIN 5`)
- 発生条件: `CONFIG_NET_L2_IEEE802154=y` かつ `CONFIG_IEEE802154_L2_PKT_INCL_FCS=n` (既定) で AR=1 のフレームを送信。`CONFIG_NET_CONFIG_IEEE802154_ACK_REQUIRED` は既定 y。in-tree の `samples/net/sockets/echo_{server,client}` の B91 向け 802.15.4 シナリオがこの構成。
- 期待動作: ACK 受信で `tx()` が0を返す。
- 実際の挙動: `length = rx_buffer[4] - 2` により Imm-Ack は長さ3になり、最小長検査 (5) で破棄される。ACK 判定も FCS 込みの長さ5との比較である。`tx()` は10 msのタイムアウト後 `-EAGAIN` を返し、ネイティブ L2 は再送せずそのまま返す。
- 影響: フレームは送出され相手は受信するが、送信側は毎回失敗を受け取る。複数フラグメントが必要なパケットは2個目以降が送られない。
- 技術的根拠: 【生成物】`echo_server` + `802154.conf` の `b91_rf_isr` 逆アセンブルと `.config` (`evidence/radio-board/disasm-b91_rf_isr-echo-server-802154.txt`、`config-echo-server-802154.txt`)。【静的】`subsys/net/l2/ieee802154/ieee802154.c:227-233, 644-647`。
- ハードウェア依存の仮定: `rx_buffer[4]` が FCS 込みの PHR 長であること (HAL `rf.h:97-101` と送信側の設定から支持される)。
- 導入時期と顕在化時期: 導入は `1c0ed946018` (v2.7.0)。既定のサンプル構成での顕在化は `141293ea231` (v3.5.0-rc1。ACK 要求が既定で設定されるようになった)。v3.5.0 時点で既に同じ挙動。
- 原因コミットの確度: ソース上の因果関係から特定。
- 検証方法: 実施済み=【静的】【生成物】。未実施=実機。
- 反証の結果 (担当B、R5): **反証不成立**。影響の実態は「API 上の失敗と複数フラグメント送信の中断」である点を確認。

---

## 3. Medium

各項目の詳細な根拠は付録 (`appendix/agentB-drivers.md`、`appendix/agentC-radio-board.md`) の該当 ID の節にある。括弧内は付録での ID。

| ID | 対象 | 発生条件 → 実際の挙動 (期待との差) | 分類 / 導入 | 検証 |
|---|---|---|---|---|
| F-10 (C-RF-3) | `ieee802154_b91.c:517-530, 533-581` | OpenThread の rx-off-when-idle 構成で、stop 状態から直接 `tx()` が呼ばれる。`b91_stop()` が PLIC の IRQ を無効化しているため TX 完了を受け取れず `-EIO`。副作用として DOWN 状態で受信機が ON になる | 共通機能変更への追従漏れ (共通側の「全ドライバが対応済み」という前提が B91 に当てはまらない)。`3f6843f3b04` (v4.5.0) | 【静的】 |
| F-11 (C-RF-4) | `ieee802154_b91.c:574-580` | ACK タイムアウトで契約の `-ENOMSG` ではなく `-EAGAIN` を返す。OpenThread では CCA 失敗として扱われる | 従来からの実装不備。`1c0ed946018` | 【静的】 |
| F-12 (C-RF-5) | `ieee802154_b91.c:247-258, 597-608` | 自動送信する Imm-ACK の Frame Pending が常に0で、`ack_fpb` も設定しない。Thread の親として動作する場合、スリープする子への間接送信が行われない | 従来からの実装不備。`1c0ed946018` | 【静的】 |
| F-13 (C-RF-6) | `ieee802154_b91.c:68-105` | 受信フィルタが宛先アドレスの無いフレーム (ビーコン) をすべて破棄する。スキャンでビーコンを受け取れない | 従来からの実装不備。`1c0ed946018` | 【静的】 |
| F-14 (C-RF-7) | `ieee802154_b91.c:209-244, 291-297` | ACK の DSN を照合せず、待ち時間も10 ms。他ノード宛の ACK で送信成功と誤判定する | 従来からの実装不備。`1c0ed946018` | 【静的】 |
| F-15 (C-RF-8) | `ieee802154_b91.c:174-194, 247-258, 551-564` | `tx_buffer` をスレッドの送信と ISR の ACK 送信が排他なしで共有する。送信準備中に AR=1 のフレームを受信すると送信フレームが壊れる | 従来からの実装不備。発生頻度は未評価 | 【静的】 |
| F-16 (B-UART-1) | `uart_b91.c:391-413` (405行) | `uart_irq_tx_ready()` が1を返していても、RX FIFO が空でないと `fifo_fill()` が1バイトも書かず0を返す。RX を読まない構成では TX が進まない | 従来からの実装不備。`b7f99d4a477` (v2.7.0) による意図的な実装だが API 契約と両立しない | 【静的】【生成物】 |
| F-17 (B-UART-2) | `uart_b91.c:201-228` (206行) | 実行時の `uart_configure()` が ctrl0 全体を上書きし、RX/TX 割り込みマスクを消す。HAL は下位4bitだけ書き換える | HALとの不整合 / 従来からの実装不備。`15818a8245c` | 【静的】 |
| F-18 (B-UART-3) | `uart_b91.c:248-343` | `uart_config_get()` が初期設定ではなくゼロの構造体を返す。`configure()` は data_bits とボーレート範囲を検証しない | 従来からの実装不備 | 【静的】 |
| F-19 (B-SPI-1) | `spi_b91.c:317-329` | CPOL と CPHA の対応が逆で、SPI モード1と2が入れ替わる (HAL は bit5=CPHA、bit6=CPOL) | HALとの不整合 / 従来からの実装不備。`87018c50cc9` (v2.7.0) | 【静的】【生成物】。ビットの意味は HAL コメントに依拠 |
| F-20 (B-SPI-2) | `spi_b91.c:304, 332-333` | 分周計算が切り捨てのため要求より速いクロックになる (24 MHz で 8 MHz 要求 → 12 MHz)。範囲外 (高すぎ/低すぎ/0) を検出しない | 従来からの実装不備。`87018c50cc9` | 【静的】【生成物】 |
| F-21 (B-SPI-3) | `spi_b91.c:242-294` (288-291行) | `bool` 関数内の `return -ENOTSUP` が真になり、ペリフェラルモードの要求を拒否せずコントローラとして動作する | 従来からの実装不備。`87018c50cc9` | 【静的】【生成物】 |
| F-22 (B-SPI-4) | `spi_b91.c:384-419` | ハードウェアの再設定と `ctx->config` の更新を `spi_context_lock()` より前に行う。同一バスを複数スレッドで使うと転送中の設定が書き換わる | 従来からの実装不備。`87018c50cc9` | 【静的】 |
| F-23 (B-I2C-2) | `i2c_b91.c:104, 106` | メッセージ長が8bitに切り詰められ、256バイト以上は欠落したまま成功を返す。長さ0の write は STOP が出ない | HALとの不整合 / 従来からの実装不備。`fde0b96bb75` | 【静的】【生成物】(切り詰め)。長さ0のバス状態は未確認 |

Medium はいずれも反証ラウンドの対象外 (対象は Critical/High)。原因コミットの確度はすべて「ソース上の因果関係から特定」。

---

## 4. Low

| ID | 対象 | 内容 | 分類 / 導入 |
|---|---|---|---|
| F-24 (B-FLASH-1、M-046) | `boards/telink/tlsr9518adk80d/Kconfig.defconfig:12-13`、`scripts/west_commands/runners/spi_burn.py:59-65` | mapped-partition 化後もボードの `FLASH_LOAD_OFFSET` 既定が残り、MCUboot 構成で絶対アドレス 0x20010000 になる (【生成物】)。リンクと flash_map は正しい。`west flash --dt-flash=y` で spi_burn に `--addr 0x20010000` が渡る。ランナーは共通の `flash_address_from_build_conf()` を使っていない | 共通機能変更への追従漏れ。`081a58a286f` (v4.5.0) |
| F-25 (B-GPIO-2) | `gpio_b91.c:40, 419-457` | IRQ を1本に絞っていないポートでも割り込み設定が成功を返す (ISR は接続されない) | 従来からの実装不備。`215cdc7a3c5` |
| F-26 (B-GPIO-3) | `gpio_b91.c:331-399, 249, 287-289` | 出力レジスタとアナログレジスタの read-modify-write が排他されていない | 従来からの実装不備 |
| F-27 (B-PINCTRL-1) | `pinctrl_b91.c:74` | `pad-mul-sel` が OR 代入で、0 を指定してもクリアされない | 従来からの実装不備 |
| F-28 (B-UART-4、B-UART-6) | `uart_b91.c:470-477, 379-386, 131` | `irq_tx_complete` が FIFO 空だけを見る。`err_check` が種別を区別せずフラグをクリアしない。素数判定のループ条件 (HAL と同一、標準ボーレートで実害なし) | 従来からの実装不備 |
| F-29 (B-SPI-5) | `spi_b91.c:129-150` | `tx_bufs`/`rx_bufs` の NULL を検査せず参照する (`spi_write()`/`spi_read()`)。B91 はアドレス0が ILM の RAM (HAL の `pmcd`、初期値0) でフォルトせず、現状は長さ0と読めて偶然正しく動く | 従来からの実装不備。`87018c50cc9` |
| F-30 (B-SPI-7) | `spi_b91.c:268-272` | `SPI_CS_ACTIVE_HIGH` を GPIO CS でも一律に拒否する。ハードウェア CS で `SPI_HOLD_ON_CS` を拒否しない | 従来からの実装不備 |
| F-31 (B-I2C-3、B-I2C-4) | `i2c_b91.c:31-72, 90-115` | RESTART 指定の無い連続メッセージに Repeated START とアドレスが入る。`configure()` が排他されず、待ちループにタイムアウトが無い | 従来からの実装不備 |
| F-32 (B-PWM-1) | `pwm_b91.c:26, 49-52` | `uint32_t status` で `< 0` を判定しており、pinctrl の失敗を検出しない | 従来からの実装不備 |
| F-33 (B-ADC-2) | `adc_b91.c:233-235, 345-387` | 不正な正入力を拒否しない。データレディ待ちにタイムアウトが無い。既定のサンプリングサイクルが 96 kHz 以外で HAL の推奨と食い違う | 従来からの実装不備。`99479ecbda7` |
| F-34 (B-FLASH-2、B-FLASH-3) | `soc_flash_b91.c:39-52, 86-88, 139-141` | 範囲検査の `offset + len` が32bitでラップする。競合時に待たず `-EACCES` を返す | 従来からの実装不備 |
| F-35 (C-RF-9) | `ieee802154_b91.c:381-390, 452-456, 569` | インタフェース状態の契約逸脱 (初期状態が UP 相当、`-ENETDOWN` を返さない、DOWN 中に受信機を ON にする経路) | 従来からの実装不備 |
| F-36 (C-RF-10) | `ieee802154_b91.c:424-437`、`Kconfig.b91:26-31` | CCA 閾値の既定が -50 dBm で、1サンプルでクリアと判定する (規格原文は未照合) | 従来からの実装不備 |
| F-37 (C-RF-11) | `ieee802154_b91.h:49-53`、HAL `rf.h:175`、`rf.c:462-477` | 送信電力テーブルの最小値 (-30 dBm) が HAL 内で +4.35 dBm と同じレジスタ値になる | HALとの不整合 (HAL 内部の定義) |
| F-38 (C-BRD-1、C-BRD-2) | `boards/telink/tlsr9518adk80d/tlsr9518adk80d.yaml`、`doc/index.rst` | ボード yaml の `supported` に `adc` が無く、ADC 用 overlay が twister で選択されない。文書の不一致 (デバッグ手順、起動ログ例、BLE/PM 非対応の記載なし、データシートへのリンク切れ) | その他 (メタデータ、文書) |
| F-39 (C-HAL-1、C-PM-1) | hal_telink `tlsr9/CMakeLists.txt:15, 51, 74` ほか | HAL の CMake に未定義の `CONFIG_BT_B91` 参照と到達不能な PM 分岐が残る (動作への影響なし) | HALとの不整合 (残骸) |
| F-40 (SoC 設定の整理) | `soc/telink/tlsr/tlsr951x/Kconfig.defconfig:9-13, 24-25`、`linker.ld`、`soc.c:24` | (a) `NUM_IRQS`=64 かつ `2ND_LVL_ISR_TBL_OFFSET`=0 で、レベル1 (7、11) と PLIC ローカル番号 7、11 が `_sw_isr_table` の同じスロットを共有する (現行ドライバは該当ソースを使わない)。(b) `config XIP default n` は `imply XIP` により効果が無い。(c) ILM 向けセクションの LMA が `.last_section` と `__rom_region_end` より後ろにあり、ROM 使用量を示すシンボルに含まれない。(d) soc.c のコメントの周波数表記の誤り | 従来からの実装不備。(a) は F-04 の修正と一体 |

---

## 5. 未確認の懸念

コード上の事実は確認したが、ハードウェアの挙動または資料が無いため不具合と断定していないもの。必要な追加検証は coverage.md 3節。

| ID | 内容 | 成立した場合の重大度 |
|---|---|---|
| U-01 | F-05 の PLIC 範囲外アクセス (0x04001FFC の read-modify-write、0xE3FFFFFC への書き込み) がバスエラーになるか | Critical |
| U-02 (B-PINCTRL-2) | pinctrl が機能ピンの入力イネーブルを設定しない。HAL は必ず設定する。リセット値次第で UART RX、I2C、SPI MISO が入力できない | High |
| U-03 (B-UART-5) | UART の送受信インデックスが `poll_out` と ISR で競合し、ハードウェアのポインタとずれる可能性 | Medium |
| U-04 (B-SPI-6) | SPI 転送ループの FIFO クリアのタイミング依存、長さ0転送、無限待ち | Medium |
| U-05 (B-PWM-2) | PWM の 32K クロックモードで、HAL の専用のデューティ更新関数を呼んでいない | Low |
| U-06 (B-ADC-1) | ADC の符号ビット (bit13) をマスクも符号拡張もしていない。負のコードが大きな正値になる可能性 | Medium |
| U-07 (C-RF-12) | RX DMA を4面 FIFO のマスクで設定しているが、バッファは256バイト1面。HAL の説明どおりなら隣接メモリを破壊する | Critical |
| U-08 (C-RF-13) | ACK 待ちフラグを TX 完了後に立てるため、スレッドの起床が遅れると ACK を取りこぼす | Low |
| U-09 (M-008) | PLIC のエッジトリガ処理が B91 では無効になった (v3.6.0 以降)。B91 のソースがエッジトリガなら割り込みを取りこぼす可能性 | Medium |
| U-10 (M-023) | 共通 `__reset` が mcache_ctl にプリフェッチと write-around のビットを追加で立てる。旧コードにあった `fence.i` が無い | 不明 |
| U-11 (M-037) | `CONFIG_CACHE_MANAGEMENT=y` 時の Andes キャッシュドライバの動作 | 不明 |

問題なしと判断した候補 (調査中に疑ったが反証できたもの): GPIO ハンドラが有効な全ピンを通知する点と IRQ 共有 (ボード文書の Limitations に明記された制限)、`GPIO_INT_TRIG_BOTH` と入出力同時の `-ENOTSUP`、pinctrl の pull/func ビットの重なり (重ならない)、`reg_pull_up_en` の8bit化 (アナログレジスタ番号)、pinctrl と UART の初期化順序、I2C の HAL 戻り値の解釈、ADC の DT 定数と HAL enum の一致、`get_entropy_isr()` の戻り値、XIP 実行中の flash 操作 (ram_code から flash への分岐なし)、`47dc88536d7` の修正内容、UART/802.15.4 の PLIC 引数 (対象SHAでは整合)。

---

## 6. 反証ラウンドの記録

Critical/High の9件について、その調査を担当していないサブエージェントが1回ずつ反証を試みた。

| 指摘 | 最初の調査 | 反証担当 | 判定 | 反映した修正 |
|---|---|---|---|---|
| F-01 | メイン (担当A、Cも独立に検出) | B | 反証不成立 | 帰結が仮定 H1 に依存する点を明記 |
| F-02 | 担当C (メインが v3.5.0 との順序差を追加) | B | 反証不成立 | 該当条件の記述を補正 |
| F-03 | メイン (担当Aも独立に検出) | B | 反証不成立 | 重大度の判断理由を明記 |
| F-04 | メイン (担当Aも独立に検出) | C | 反証不成立 | 発生条件と分類を補正。対照実行を根拠に追加 |
| F-05 | 担当B (メイン、担当Aも独立に検出) | C | 反証不成立 | なし |
| F-06 | 担当B | C | 反証不成立 | 影響の記述を修正 |
| F-07 | 担当B | C | 反証不成立 | 影響の表現と重大度の軸を修正 |
| F-08 | 担当C | B | 反証不成立 | 確実に言える範囲 (MAC 層の報告まで) を明記 |
| F-09 | 担当C | B | 反証不成立 | なし |

取り下げ、または未確認の懸念へ移した指摘は無い。反証ラウンドの全文は `appendix/refute-by-B.md` と `appendix/refute-by-C.md`。追加ビルドは3構成 (担当B: `tests/drivers/build_all/ieee802154` を1、担当C: qemu_riscv32 の対照ペア2) と QEMU 実行2回。

---

## 7. 修正 PR の分割方針

修正コードは作成していない。upstream に出す場合の単位、依存関係、検証方法、実機への依存度を整理する。各 PR は MAINTAINERS の領域ごとに分け、release note / migration guide の要否は各 PR で判断する。

| PR | 対象の指摘 | 内容 | 依存関係 | 検証方法 | 実機依存度 |
|---|---|---|---|---|---|
| P1 `dts: riscv: telink:` / `soc: telink:` 起動 | F-01 | DT に ILM/DLM を Andes のローカルメモリとして記述する (または B91 が共通 `__reset` の ILM/DLM 処理を通らないようにする)。XIP 時の ECC 初期化と start.S の ILM コピーの順序を確認 | なし。最優先 (起動の前提) | `__reset` の逆アセンブル、実機起動 | 高 (仮定 H1/H2 の確定を含む) |
| P2 `soc: telink: tlsr951x:` start.S / linker.ld | F-02、F-40(c) | ram_code の先頭を4バイト境界に揃える、またはコピー前に misaligned access を許可する | なし。P1 と同じ起動経路だが別ファイル | 無線/ADC 構成の `_RAMCODE_VMA_START`、実機起動 | 中 (整列はビルドで確認可能) |
| P3 `dts: riscv: telink:` タイマ割り込み | F-03 | mtimer の割り込み親を CPU 割り込みコントローラ (IRQ 7) にする | P4 と同時に ISR テーブルの配置を見直す | `arch_irq_enable(7)` が `csrs mie` になること、実機で `k_sleep()` | 中 |
| P4 `soc: telink: tlsr951x:` 多段割り込みの Kconfig | F-04、F-40(a) | `MAX_IRQ_PER_AGGREGATOR`、`2ND_LVL_ISR_TBL_OFFSET`、`NUM_IRQS` を整合させる | P3 と相互に関係 (レベル1の7とレベル2のスロット) | `plic_config_0.nr_irqs`、isr_tables.c、実機でシェル | 中 |
| P5 `drivers: gpio: b91:` IRQ 番号 | F-05、F-25 | エンコード値からローカル番号を得て比較し、PLIC にはエンコード値を渡す | P4 (割り込み到達の確認に必要) | 逆アセンブル、gpio_basic_api | 高 |
| P6 `drivers: i2c: b91:` | F-06、F-23、F-31 | アドレス形式、長さ、RESTART の扱い (コミット分割) | なし | 逆アセンブル、実機でバス波形 | 高 |
| P7 `drivers: entropy: b91:` | F-07 | 非公開。Zephyr のセキュリティ報告手順に従って進める。hal_telink 側の変更が必要になる可能性 | セキュリティ手順 | 非公開の詳細に記載 | 高 |
| P8 `drivers: ieee802154: b91:` ACK | F-08、F-09、F-11、F-14 | ACK の判定長とコピー長を FCS 設定に揃える。戻り値、DSN 照合 (コミット分割) | P4 (実機確認に必要) | 両 L2 構成の生成コード、実機で ACK 往復 | 高 |
| P9 `drivers: ieee802154: b91:` 状態管理 | F-10、F-35、F-15、U-08 | stop 状態からの送信方針、`-ENETDOWN`、TX 経路の排他 | P8 と同一ファイル (順序調整) | OpenThread SED 構成、負荷試験 | 高 |
| P10 `drivers: ieee802154: b91:` その他 | F-12、F-13、F-36、F-37 | Frame Pending、フィルタ、CCA 既定値、電力テーブル (F-37 は hal_telink 側が本筋) | なし | Thread 親 + SED 子、スキャン、RF 測定 | 高 |
| P11 `drivers: serial: b91:` | F-16、F-17、F-18、F-28 | API 契約への適合 (コミット分割) | P4 (割り込み駆動の確認) | uart_basic_api、実機でシェル | 中 |
| P12 `drivers: spi: b91:` | F-19〜F-22、F-29、F-30 | モード、分周、設定検証、ロック順序、NULL バッファ (2 PR に分けてもよい) | なし | spi_loopback (モード別)、逆アセンブル | 中〜高 |
| P13 `boards: telink:` / `scripts: runners:` | F-24、F-38 | `FLASH_LOAD_OFFSET` 既定の整理と spi_burn のアドレス取得。ボード yaml と文書 (別 PR) | なし | MCUboot 構成の `.config` と runners.yaml | 低 |
| P14 軽微な修正 | F-26、F-27、F-32、F-33、F-34、F-40(b)(d) | 領域ごとに別 PR | なし | ビルド、静的確認 | 低 |
| P15 hal_telink | F-39 | CMake の残骸整理 | hal_telink リポジトリ | ビルド | なし |

優先順位: P1・P2 (起動) → P3・P4 (タイマと割り込み基盤) → P5、P8、P11 (割り込みを使う機能) → P6、P7、P12 → 残り。P1〜P4 が入るまで、それ以降の修正は実機で効果を確認できない。未確認の懸念 (U-01〜U-11) は、実機またはベンダ資料で事実を確定してから PR 化の要否を決める。

なお、MAINTAINERS に Telink の board/soc/driver 領域が無く、保守者が不在である。実機検証を伴う修正を upstream で進めるには、検証できる保守者の確保が前提になる。
