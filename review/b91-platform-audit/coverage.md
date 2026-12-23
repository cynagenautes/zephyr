# 監査カバレッジ

判定: **問題なし** / **指摘あり** (findings.md の番号を併記) / **削除済み** / **未確認**。
検証手段の記号は verification.md 1節のとおり (【静的】【ビルド】【生成物】【ホスト実行】)。実機確認はどの項目にも無い。

## 1. 監査対象一覧 (対象SHA `25a3404639c` の B91 固有実装)

| 区分 | ファイル | 行数 |
|---|---|---|
| SoC | soc/telink/tlsr/{CMakeLists.txt, Kconfig, Kconfig.defconfig, Kconfig.soc, soc.yml}、soc/telink/tlsr/tlsr951x/{CMakeLists.txt, Kconfig, Kconfig.defconfig, Kconfig.soc, init.ld, linker.ld, pinctrl_soc.h, soc.c, soc.h, soc_context.h, soc_irq.S, soc_offsets.h, start.S} | 約 530 |
| Devicetree | dts/riscv/telink/telink_b91.dtsi、dts/bindings/{adc, cpu, flash_controller, gpio, i2c, ieee802154, pinctrl, power, pwm, rng, serial, spi}/telink,b91*.yaml、include/zephyr/dt-bindings/{adc/b91-adc.h, pinctrl/b91-pinctrl.h} | 約 700 |
| ボード | boards/telink/tlsr9518adk80d/{board.yml, board.cmake, Kconfig.defconfig, Kconfig.tlsr9518adk80d, tlsr9518adk80d.dts, tlsr9518adk80d-pinctrl.dtsi, tlsr9518adk80d.yaml, tlsr9518adk80d_defconfig, doc/index.rst}、boards/telink/index.rst | 約 590 |
| ドライバ | drivers/adc/adc_b91.c、drivers/entropy/entropy_b91_trng.c、drivers/flash/soc_flash_b91.c、drivers/gpio/gpio_b91.c、drivers/i2c/i2c_b91.c、drivers/ieee802154/ieee802154_b91.[ch]、drivers/pinctrl/pinctrl_b91.c、drivers/pwm/pwm_b91.c、drivers/serial/uart_b91.c、drivers/spi/spi_b91.c、各 Kconfig.b91 | 約 3,900 |
| HAL 連携 | modules/Kconfig.telink、hal_telink `4226c7f` (tlsr9/CMakeLists.txt、Kconfig、drivers/B91/) | - |
| ツール | scripts/west_commands/runners/spi_burn.py、boards/common/spi_burn.board.cmake | 約 155 |
| テスト/サンプル | tests/drivers/{gpio/gpio_basic_api, adc/adc_api, spi/spi_loopback}/boards/tlsr9518adk80d.overlay、samples/drivers/adc/adc_dt/boards/tlsr9518adk80d.overlay、samples/net/openthread/coprocessor/boards/tlsr9518adk80d.{conf,overlay}、tlsr9518adk80d を名指しする tests.yaml | - |

v3.5.0 に存在し対象SHAに無いもの (旧パス、hci_b91.c、telink,machine-timer binding など) は 4節に記載。

## 2. 領域別の判定

### 2.1 起動・メモリ

| # | 項目 | 確認内容 | 判定 | 根拠 / 未確認範囲 |
|---|---|---|---|---|
| A-1 | リセットエントリ (start.S、ROM_START、`.init`) | エントリ位置、TLNK マジック、ILM への aes_data ゼロ化 / retention_data / ram_code コピー、`__start` への分岐 | 指摘あり (F-02) | 【生成物】hello_world のエントリ逆アセンブル。無線/ADC 構成で ram_code 先頭が4バイト境界外 |
| A-2 | `__start` → `__reset` → `__initialize` | gp/mtvec 設定、Andes 共通 `__reset` の内容、v3.5.0 との差 | 指摘あり (F-01) | 【生成物】`__reset` に `csrci 0x7c0,1` / `csrci 0x7c1,1`。v3.5.0 は `jal __initialize` のみ |
| A-3 | キャッシュ有効化 (mcache_ctl)、misaligned access (mmisc_ctl) | 設定値、設定位置の変化 (start.S → 共通 `__reset`) | 未確認 (U-10)。位置の変化は F-02 | プリフェッチ等の追加ビットが TLSR951x で実装されているかは資料なし |
| A-4 | リンカスクリプト (linker.ld、init.ld、RISC-V 共通 linker.ld) | RAM_ILM、ROM/RAM 領域、セクション配置、`SOC_LINKER_SCRIPT`、mapped-partition 時の ROM 基点 | 指摘あり (F-40: Low) | 【生成物】map、セクションヘッダ。ILM 向けセクションの LMA が `.last_section` / `__rom_region_end` より後ろ。アドレス0に HAL の `pmcd` が配置される |
| A-5 | `soc_early_init_hook()` (電源モード、クロック、32k RC) | フックの呼び出し位置、HAL マクロとの整合、DT プロパティ | 問題なし | 【静的】【ビルド】kernel/init.c の順序、HAL clock.h。クロック切替の実動作は未確認 |
| A-6 | リブート (`sys_arch_reboot`) | レジスタ書き込み | 問題なし | 【静的】v3.5.0 から変更なし。実動作は未確認 |
| A-7 | スタックサイズ既定、FPU、GP 相対、StackSafe、PFT コンテキスト保存 | Kconfig 既定と各オプション構成のビルド | 問題なし | 【ビルド】PFT / FPU / HSP / ASSERT 構成が成功。PFT 保存の既定が y→n に変わった点は api-migration.md M-024 |
| A-8 | XIP 設定 | `imply XIP` と defconfig の `default n` | 指摘あり (F-40: Low) | 【生成物】`CONFIG_XIP=y`。`default n` は効果なし |

### 2.2 例外・割り込み

| # | 項目 | 確認内容 | 判定 | 根拠 / 未確認範囲 |
|---|---|---|---|---|
| B-1 | 多段割り込みの構成 (NUM_IRQS、2ND_LVL_*、MAX_IRQ_PER_AGGREGATOR) | Kconfig 値、`_sw_isr_table` の配置 | 指摘あり (F-04、F-40) | 【生成物】`.config`、isr_tables.c |
| B-2 | PLIC ドライバとの整合 (DT ノード、`riscv,ndev`、引数の意味) | `nr_irqs`、ハンドラの範囲検査、enable/priority の引数 | 指摘あり (F-04) | 【生成物】`plic_config_0.nr_irqs`=0。UART/802.15.4 の引数はエンコード値で整合 |
| B-3 | PLIC エッジトリガ処理 | v3.5.0 との挙動差 | 未確認 (U-09) | B91 の各ソースのトリガ種別を示す資料なし |
| B-4 | 例外エントリ、SoC コンテキスト保存 (soc_irq.S、soc_context.h、soc_offsets.h) | Andes 共通マクロとの引数整合 | 問題なし | 【ビルド】PFT 有効構成が成功。【静的】マクロ定義と一致 |
| B-5 | `soc_interrupt_init`、mcause マスク | Kconfig 化への追従 | 問題なし | 【生成物】`.config`、逆アセンブル |

### 2.3 タイマー・クロック

| # | 項目 | 確認内容 | 判定 | 根拠 / 未確認範囲 |
|---|---|---|---|---|
| C-1 | システムタイマ (riscv,machine-timer) | DT ノード、IRQ の親、`irq_enable()` の経路 | 指摘あり (F-03) | 【生成物】`arch_irq_enable(0x80b)` が PLIC 側へ分岐、mie を set する他経路なし |
| C-2 | `timebase-frequency`、`SYS_CLOCK_HW_CYCLES_PER_SEC` | DT 化への追従、値 | 問題なし | 【生成物】32000 (v3.5.0 と同値)。32k RC の実周波数は未確認 |
| C-3 | CPU/バスクロック (`clock-frequency`、HAL `clock_init`) | 対応周波数、HAL マクロ、`sys_clk` を使うドライバとの順序 | 問題なし | 【静的】。soc.c のコメントに軽微な誤記 (F-40) |

### 2.4 電源管理

| # | 項目 | 確認内容 | 判定 | 根拠 / 未確認範囲 |
|---|---|---|---|---|
| D-1 | Zephyr PM (`pm_state_set` 等) | v3.5.0 と対象SHAでの実装有無 | 問題なし (意図的な未対応) | 【静的】両時点とも未実装。HAL の pm.c はビルドされるが Zephyr PM と未接続 |
| D-2 | CPU アイドル | `RISCV_HAS_CPU_IDLE` 削除後の既定 `wfi` 実装 | 問題なし | 【静的】arch 共通実装に統合済み。F-03 のため `wfi` からタイマで復帰しない点は F-03 に含める |
| D-3 | retention_data セクション | リンカ、start.S | A-1、A-4 に含む | - |
| D-4 | HAL CMake の PM 分岐 | 到達可能性 | 指摘あり (F-39: Low) | 【静的】到達不能な分岐と未定義シンボル参照が残る |

### 2.5 周辺ドライバ

| # | 項目 | 確認内容 | 判定 | 根拠 / 未確認範囲 |
|---|---|---|---|---|
| E-1 | GPIO | API 契約、HAL レジスタ、割り込み、v3.5.0 以降の4変更 | 指摘あり (F-05、F-25、F-26)、未確認 (U-01) | 【生成物】逆アセンブル、rodata。範囲外アクセスがフォルトするかは未確認 |
| E-2 | pinctrl | ビット配置、初期化順序、HAL との一致 | 指摘あり (F-27: Low)、未確認 (U-02) | 【静的】【生成物】。機能ピンの入力イネーブルのリセット値は資料なし |
| E-3 | UART | ポーリング、割り込み駆動 API、ボーレート計算、実行時設定 | 指摘あり (F-16、F-17、F-18、F-28)、未確認 (U-03) | 【静的】【生成物】 |
| E-4 | SPI | 設定、モード、分周、CS、spi_context、RTIO 既定 | 指摘あり (F-19〜F-22、F-29、F-30)、未確認 (U-04) | 【静的】【生成物】 |
| E-5 | I2C | アドレス形式、長さ、STOP/RESTART、RTIO 既定 | 指摘あり (F-06、F-23、F-31) | 【静的】【生成物】 |
| E-6 | PWM | 分周、チャネル、極性、binding | 指摘あり (F-32: Low)、未確認 (U-05) | 【静的】【生成物】 |
| E-7 | ADC | adc_context、スケーリング、DT 定数と HAL の一致 | 指摘あり (F-33: Low)、未確認 (U-06) | 【静的】【生成物】 |
| E-8 | Flash | XIP 中の操作 (ram_code 配置)、erase 能力、ページレイアウト、mapped-partition | 指摘あり (F-24、F-34: Low) | 【生成物】MCUboot 構成のリンクアドレス、ram_code 内から flash への分岐なし |
| E-9 | Entropy | API 契約、HAL の乱数取得経路 | 指摘あり (F-07) | 【静的】【生成物】。詳細は findings.md の F-07 の注記を参照 |

### 2.6 無線

| # | 項目 | 確認内容 | 判定 | 根拠 / 未確認範囲 |
|---|---|---|---|---|
| F-1 | IEEE 802.15.4 ドライバ (radio API 契約) | 全 API の戻り値、capability、FCS、ACK、フィルタ、状態、v3.5.0 以降の10変更 | 指摘あり (F-08〜F-15、F-35〜F-37)、未確認 (U-07、U-08) | 【静的】【生成物】【ホスト実行】。RF の実動作は未確認 |
| F-2 | OpenThread 連携 | `modules/openthread/platform/radio.c` と OT コアの要求 | 指摘あり (F-08、F-10、F-11、F-12) | 【ビルド】NCP / RCP / FTD 構成が成功 |
| F-3 | 無線の割り込み番号 | `IRQ_CONNECT` と PLIC API の引数 | 問題なし (F-04 の影響は受ける) | 【生成物】0x100b、ISR テーブル 15番 |
| F-4 | Bluetooth LE (hci_b91.c) | 削除コミット、残骸 | 削除済み | 4節 |

### 2.7 ボード・ビルド・ツール

| # | 項目 | 確認内容 | 判定 | 根拠 / 未確認範囲 |
|---|---|---|---|---|
| G-1 | HWMv2 構成 (board.yml、soc.yml、Kconfig.*) | 規約適合 | 問題なし | 【ビルド】 |
| G-2 | ボード DTS、pinctrl、パーティション | binding 適合、mapped-partition | 指摘あり (F-24: Low) | 【生成物】 |
| G-3 | ボード yaml (twister メタデータ)、ドキュメント | supported、記載内容と実装の一致 | 指摘あり (F-38: Low) | 【静的】【ビルド】 |
| G-4 | tests/samples の B91 向け overlay と tests.yaml | 名指しの9シナリオ中6件、overlay 付き4件、汎用6件をビルド | 問題なし (ビルド可否のみ) | 【ビルド】未ビルド: coprocessor.debug、coprocessor.rcp.thread_1_4、echo_client.openthread。実行結果は未確認 |
| G-5 | runner (spi_burn.py) | runners/core.py の API 適合 | 指摘あり (F-24: Low) | 【静的】【生成物】runners.yaml。SPI_burn ツールの挙動は未確認 |
| G-6 | HAL の Zephyr 統合 (CMake、Kconfig、セクション属性) | 参照シンボルの定義有無、ビルド対象 | 指摘あり (F-39: Low) | 【静的】【生成物】 |
| G-7 | ツールチェーン (zephyr / andes / cross-compile) | Zephyr SDK 1.0.1 でのビルド | 問題なし (zephyr のみ) / 未確認 (andes、cross-compile) | Andes ツールチェーンは入手していない |
| G-8 | MAINTAINERS | Telink 領域 | 問題なし (情報) | 【静的】board/soc/driver の領域定義なし (hal_telink のみ)。保守者不在が各指摘の背景 |

### 2.8 共通仕様変更への追従

api-migration.md に 93 行の対応表を作成した。判定の内訳は同ファイル末尾を参照。

## 3. 未確認項目と必要な追加検証

| ID | 項目 | 未確認の理由 | 必要な追加検証 |
|---|---|---|---|
| (F-01) | ILM/DLM 無効化後の実機挙動 | CSR のクリアが実際に RAM を切り離すかは実機でのみ確認できる | 実機で対象SHAの hello_world を起動。または Telink/Andes の資料で micm_cfg/mdcm_cfg と milmb/mdlmb の仕様を確認 |
| (F-02) | 非整列 lw/sw がリセット直後にトラップするか | mmisc_ctl の当該ビットのリセット値の資料なし | 実機で無線構成を起動。またはコアのデータシート |
| (F-03, F-04) | 割り込みの実到達 | 実機なし | 実機で `k_sleep()` と UART 割り込み駆動 (シェル) を確認 |
| U-01 | GPIO 割り込み設定時の PLIC 範囲外アクセス (0x04001FFC、0xE3FFFFFC) がバスエラーになるか | メモリマップの資料なし | 実機で `gpio_pin_interrupt_configure()` を呼ぶ |
| U-02 | 機能ピン (UART RX、I2C、SPI MISO) の入力イネーブルのリセット値 | HAL から読み取れない | データシートの GPIO レジスタ表、実機での受信確認 |
| U-03 | UART の `tx_byte_index` / `rx_byte_index` とハードウェアポインタの同期 | ずれた場合のハードウェア挙動が不明 | 実機で printk と割り込み駆動 TX を混在 |
| U-04 | SPI 転送ループの FIFO クリアのタイミング依存、長さ0転送 | HAL から確定できない | 実機で17バイト以上の転送中に割り込み負荷 |
| U-05 | PWM 32K クロックモードでのデューティ更新 | HAL の専用関数の要否が不明 | 実機 |
| U-06 | ADC の符号ビット (bit13) の扱い | レジスタ上位ビットの内容が不明 | データシート、実機で 0V と差動負入力 |
| U-07 | RX DMA の FIFO 面数 (マスク3) とバッファ1面 | HAL の説明どおりなら隣接メモリ破壊だが、ISR の DMA 再起動で先頭に戻る可能性があり判断できない | 実機で連続受信後の DMA 書き込みポインタ確認、Telink Driver SDK 文書 |
| U-08 | ACK 待ちフラグを TX 完了後に立てるタイミング | 起床遅延の実測なし | 実機で負荷試験 |
| U-09 | PLIC エッジトリガ処理が B91 で無効になった影響 | 各ソースのトリガ種別が不明 | データシート、実機で割り込み取りこぼし確認 |
| U-10 | mcache_ctl の追加ビット (プリフェッチ、write-around)、`fence.i` の省略 | 実装有無の資料なし | 実機、コアのデータシート |
| U-11 | `CONFIG_CACHE_MANAGEMENT=y` 時の Andes キャッシュドライバ | 既定で無効、未ビルド | 当該構成のビルドと実機 |
| - | テストの実行結果全般 | 実行環境なし | 実機で twister |
| - | Andes ツールチェーン、cross-compile でのビルド | ツールチェーン未入手 | 当該ツールチェーンでのビルド |

## 4. 削除済み機能

| 機能 | 削除コミット | 収録 | 理由 (コミットで確認) | 移動・統合・代替 |
|---|---|---|---|---|
| Bluetooth HCI ドライバ `drivers/bluetooth/hci/hci_b91.c`、`CONFIG_BT_B91` | `f48a57b2a84` Bluetooth: drivers: Remove unmaintained B91 HCI driver | v3.7.0 | hal_telink が west blobs に未対応でビルドできず、blob を手で用意してもコードが古くビルドできない。数年間保守されていない | 代替なし。同コミットで west.yml の hal_telink を `4226c7f` (BLE 無効化) に更新 |
| `samples/bluetooth/peripheral_sc_only/boards/tlsr9518adk80d.conf` | `09e86f3b69b` Bluetooth: Host: Remove HCI ECC emulation | v4.1.0 | HCI ECC エミュレーションの削除に伴う | 代替なし |
| binding `telink,machine-timer` | `f11f68eade4` | v4.1.0 | mtime 系タイマ binding の統合 | `riscv,machine-timer` へ統合 (IRQ の親は F-03) |
| Kconfig `TELINK_B91_HWDSP`、`TELINK_B91_PFT_ARCH` | 非推奨化 `7ee9fd978c0` (v4.3.0)、削除 `b6f070f06b2` (v4.5.0) | v4.5.0 | 非推奨期間の終了 | `RISCV_CUSTOM_CSR_ANDES_HWDSP` / `_PFT` (PFT は既定 y→n) |
| 旧パス `soc/riscv/riscv-privileged/telink_b91/`、`boards/riscv/tlsr9518adk80d/` | `72e52a06aa4`、`8dc3f856229` | v3.6.0 / v3.7.0 | SoC フォルダ再編、HWMv2 | `soc/telink/tlsr/tlsr951x/`、`boards/telink/tlsr9518adk80d/` へ移動 |
| `samples/drivers/adc/boards/tlsr9518adk80d.overlay` | `6173f71d42c` | v3.7.0 | サンプルの改名 | `samples/drivers/adc/adc_dt/boards/` へ移動 |
| SoC defconfig の各既定 (`RISCV_HAS_CPU_IDLE`、`PINCTRL`、`SYS_CLOCK_HW_CYCLES_PER_SEC` 等)、`select INCLUDE_RESET_VECTOR` | `72e52a06aa4`、`253af41150b`、`dfa08eff2c5`、`7ee9fd978c0` ほか | v3.6.0〜v4.5.0 | 共通の仕組みへ移行 | api-migration.md の該当行 |

`tests/drivers/{adc/adc_api, gpio/gpio_basic_api, spi/spi_loopback}` の B91 overlay と `samples/net/openthread/coprocessor` の conf/overlay は対象SHAに残っている。
