# 参照資料

リンクは upstream の固定SHAを指す。`T` = 監査対象 `25a3404639c4f7c2ac669cfb57a84a9edcf64143`、`V` = 比較元 v3.5.0 `a6eef0ba3755f2530c5ce93524e5ac4f5be30194`。

- ファイル: `https://github.com/zephyrproject-rtos/zephyr/blob/<SHA>/<path>#L<line>`
- コミット: `https://github.com/zephyrproject-rtos/zephyr/commit/<sha>`
- HAL: `https://github.com/zephyrproject-rtos/hal_telink/blob/4226c7fc17d5a34e557d026d428fc766191a0800/<path>`

監査中の参照はすべてローカルの clone (`git show`, `git log`, `git blame`) で行い、GitHub の Web 画面、Issue、Pull Request は開いていない。

## 1. Zephyr 対象SHAのソース (B91 固有)

| パス | 用途 |
|---|---|
| [soc/telink/tlsr/tlsr951x/start.S](https://github.com/zephyrproject-rtos/zephyr/blob/25a3404639c4f7c2ac669cfb57a84a9edcf64143/soc/telink/tlsr/tlsr951x/start.S) | 起動エントリ、ILM への retention_data / ram_code コピー (F-02) |
| [soc/telink/tlsr/tlsr951x/linker.ld](https://github.com/zephyrproject-rtos/zephyr/blob/25a3404639c4f7c2ac669cfb57a84a9edcf64143/soc/telink/tlsr/tlsr951x/linker.ld) | RAM_ILM、aes_data / retention_data / ram_code セクション |
| [soc/telink/tlsr/tlsr951x/soc.c](https://github.com/zephyrproject-rtos/zephyr/blob/25a3404639c4f7c2ac669cfb57a84a9edcf64143/soc/telink/tlsr/tlsr951x/soc.c) | `soc_early_init_hook()`、クロック、リブート |
| [soc/telink/tlsr/tlsr951x/Kconfig](https://github.com/zephyrproject-rtos/zephyr/blob/25a3404639c4f7c2ac669cfb57a84a9edcf64143/soc/telink/tlsr/tlsr951x/Kconfig)、[Kconfig.defconfig](https://github.com/zephyrproject-rtos/zephyr/blob/25a3404639c4f7c2ac669cfb57a84a9edcf64143/soc/telink/tlsr/tlsr951x/Kconfig.defconfig) | SoC の select と既定値 (F-04) |
| soc/telink/tlsr/tlsr951x/{soc_irq.S, soc_context.h, soc_offsets.h, pinctrl_soc.h, CMakeLists.txt, init.ld, Kconfig.soc}、soc/telink/tlsr/{soc.yml, Kconfig*, CMakeLists.txt} | SoC 層の残り |
| [dts/riscv/telink/telink_b91.dtsi](https://github.com/zephyrproject-rtos/zephyr/blob/25a3404639c4f7c2ac669cfb57a84a9edcf64143/dts/riscv/telink/telink_b91.dtsi) | SoC devicetree (F-01, F-03) |
| boards/telink/tlsr9518adk80d/ 一式 ([dts](https://github.com/zephyrproject-rtos/zephyr/blob/25a3404639c4f7c2ac669cfb57a84a9edcf64143/boards/telink/tlsr9518adk80d/tlsr9518adk80d.dts)、pinctrl.dtsi、defconfig、Kconfig.defconfig、board.yml、.yaml、board.cmake、doc/index.rst) | ボード定義 |
| drivers/gpio/gpio_b91.c、drivers/pinctrl/pinctrl_b91.c、drivers/serial/uart_b91.c、drivers/spi/spi_b91.c、drivers/i2c/i2c_b91.c、drivers/pwm/pwm_b91.c、drivers/adc/adc_b91.c、drivers/flash/soc_flash_b91.c、drivers/entropy/entropy_b91_trng.c、drivers/ieee802154/ieee802154_b91.[ch]、各 Kconfig.b91 | ドライバ |
| dts/bindings/*/telink,b91-*.yaml、dts/bindings/cpu/telink,b91.yaml、include/zephyr/dt-bindings/{adc/b91-adc.h, pinctrl/b91-pinctrl.h} | binding |
| modules/Kconfig.telink、scripts/west_commands/runners/spi_burn.py、boards/common/spi_burn.board.cmake | HAL 連携、runner |
| tests/drivers/{gpio/gpio_basic_api, adc/adc_api, spi/spi_loopback}/boards/tlsr9518adk80d.overlay、samples/drivers/adc/adc_dt/boards/tlsr9518adk80d.overlay、samples/net/openthread/coprocessor/boards/tlsr9518adk80d.{conf,overlay}、samples/net/sockets/echo_{server,client}/tests.yaml、tests/drivers/build_all/ieee802154/tests.yaml | テスト/サンプル |

## 2. Zephyr 対象SHAのソース (共通部)

| パス | 用途 |
|---|---|
| [arch/riscv/custom/andes/reset.S](https://github.com/zephyrproject-rtos/zephyr/blob/25a3404639c4f7c2ac669cfb57a84a9edcf64143/arch/riscv/custom/andes/reset.S#L115-L159) | Andes 共通 `__reset` (F-01, F-02) |
| arch/riscv/custom/andes/{CMakeLists.txt, Kconfig, andes_csr.h, csr_irq.inc, csr_context.h, csr_offsets.h}、arch/riscv/custom/CMakeLists.txt | Andes 拡張 CSR 共通コード |
| [dts/bindings/sram/andestech,ilm.yaml](https://github.com/zephyrproject-rtos/zephyr/blob/25a3404639c4f7c2ac669cfb57a84a9edcf64143/dts/bindings/sram/andestech,ilm.yaml)、andestech,dlm.yaml、dts/riscv/andes/andes_v5_ae350.dtsi | ILM/DLM の binding と使用例 |
| [drivers/interrupt_controller/intc_plic.c](https://github.com/zephyrproject-rtos/zephyr/blob/25a3404639c4f7c2ac669cfb57a84a9edcf64143/drivers/interrupt_controller/intc_plic.c#L960-L962)、Kconfig.plic、Kconfig.multilevel、include/zephyr/drivers/interrupt_controller/riscv_plic.h | PLIC (F-04, F-05) |
| [soc/common/riscv-privileged/soc_common_irq.c](https://github.com/zephyrproject-rtos/zephyr/blob/25a3404639c4f7c2ac669cfb57a84a9edcf64143/soc/common/riscv-privileged/soc_common_irq.c#L54-L95)、vector.S | `arch_irq_enable()` (F-03) |
| include/zephyr/irq_multilevel.h、include/zephyr/sw_isr_table.h、include/zephyr/devicetree.h | 多段割り込みのエンコード |
| [drivers/timer/riscv_machine_timer.c](https://github.com/zephyrproject-rtos/zephyr/blob/25a3404639c4f7c2ac669cfb57a84a9edcf64143/drivers/timer/riscv_machine_timer.c#L22)、dts/bindings/timer/riscv,machine-timer.yaml | システムタイマ (F-03) |
| include/zephyr/arch/riscv/common/linker.ld、Kconfig.zephyr、kernel/init.c | リンカ、`FLASH_LOAD_OFFSET`、初期化順序 |
| include/zephyr/drivers/{gpio.h, uart.h, spi.h, i2c.h, pwm.h, adc.h, flash.h, entropy.h}、drivers/spi/spi_context.h、drivers/adc/adc_context.h、include/zephyr/drivers/gpio/gpio_utils.h | ドライバ API 契約 |
| include/zephyr/net/ieee802154_radio.h、subsys/net/l2/ieee802154/、subsys/net/lib/config/、modules/openthread/platform/radio.c | 802.15.4 radio API と L2 |
| scripts/west_commands/runners/core.py | runner 共通 API |
| doc/releases/migration-guide-3.6.rst 〜 migration-guide-4.5.rst、migration-guide-draft.rst、release-notes-draft.rst (関連節)、doc/hardware/peripherals/entropy.rst、MAINTAINERS.yml、west.yml | 文書、マニフェスト |

## 3. Zephyr の過去リビジョン

| リビジョン | 参照したもの |
|---|---|
| v3.5.0 (`a6eef0ba375`) | B91 固有ファイル全体 (旧パス `soc/riscv/riscv-privileged/telink_b91/`, `boards/riscv/tlsr9518adk80d/`)、drivers/interrupt_controller/intc_plic.c、drivers/timer/riscv_machine_timer.c、scripts/dts/gen_defines.py、soc/riscv/riscv-privileged/common/soc_common_irq.c、include/zephyr/net/ieee802154_radio.h、modules/openthread/platform/radio.c、west.yml。hello_world をビルドして生成物を確認 |
| v3.4.0 | dts/riscv/telink/telink_b91.dtsi、drivers/timer/riscv_machine_timer.c、drivers/interrupt_controller/{intc_plic.c, Kconfig.plic} (`5b9f82668b4` 以前の構成の確認) |
| v3.6.0, v3.7.0, v4.0.0 | drivers/interrupt_controller/intc_plic.c、Kconfig.multilevel (`nr_irqs` の変遷) |

## 4. 原因・経緯の特定に使ったコミット (すべて対象SHAの祖先)

| コミット | 収録 | 件名 | 関連 |
|---|---|---|---|
| [5b9f82668b4](https://github.com/zephyrproject-rtos/zephyr/commit/5b9f82668b4680072a94ede9d3aa632d89615086) | v3.5.0-rc1 | riscv: telink_b91: fix compilation | F-03, F-05 の起源 |
| [e538b0e5a67](https://github.com/zephyrproject-rtos/zephyr/commit/e538b0e5a67) | v3.6.0 | drivers: plic: support multiple instances for multi-level | PLIC API の引数契約変更 (F-05) |
| [76a7b3cf1c4](https://github.com/zephyrproject-rtos/zephyr/commit/76a7b3cf1c4) | v3.6.0 | drivers: intc: plic: initial refactor for multi-instance support | `num_irqs` = ndev |
| [dd7193e4913](https://github.com/zephyrproject-rtos/zephyr/commit/dd7193e4913) | v3.6.0 | drivers: intc: plic: simplify the handling of the `irq_count` array | `PLIC_MIN_IRQ_NUM` 導入 |
| [c710f8892be](https://github.com/zephyrproject-rtos/zephyr/commit/c710f8892be) | v4.0.0 | drivers: intc: plic: implement irq affinity configuration | F-04 の導入 |
| [f11f68eade4](https://github.com/zephyrproject-rtos/zephyr/commit/f11f68eade4) | v4.1.0 | drivers: timer: Harmonize mtime-based RISC-V timers | F-03 の持ち越し |
| [679ce42f15a](https://github.com/zephyrproject-rtos/zephyr/commit/679ce42f15a) | v4.3.0 | arch: riscv: custom: add Andes CSR support | Andes 共通 `__reset` |
| [7ee9fd978c0](https://github.com/zephyrproject-rtos/zephyr/commit/7ee9fd978c0a5622c8ffce04de27f81fe2a366ac) | v4.3.0 | soc: telink: tlsr951x: use RISC-V custom CSR common code | F-01 の前提、F-02 の導入 |
| [e1dfe8e7fb2](https://github.com/zephyrproject-rtos/zephyr/commit/e1dfe8e7fb2051d5df85afb3c5ca7a31eb3b2068) | main (未リリース) | arch: riscv: andes: add support for ILM/DLM initialization | F-01 の導入 |
| [081a58a286f](https://github.com/zephyrproject-rtos/zephyr/commit/081a58a286f) | v4.5.0 | boards: telink: tlsr9518adk80d: Move to mapped partition binding | F-24 |
| [3f6843f3b04](https://github.com/zephyrproject-rtos/zephyr/commit/3f6843f3b04) | v4.5.0 | net: ieee802154: remove deprecated IEEE802154_HW_SLEEP_TO_TX | F-10 |
| [ed3a39dfaec](https://github.com/zephyrproject-rtos/zephyr/commit/ed3a39dfaec) | v4.5.0 | manifest: openthread: include fixes for Enhanced-ACK Link Metrics | F-08 の顕在化 |
| [141293ea231](https://github.com/zephyrproject-rtos/zephyr/commit/141293ea231) | v3.5.0-rc1 | net: l2: ieee802154: settings: make ACK configurable | F-09 の既定構成での顕在化 |
| [f48a57b2a84](https://github.com/zephyrproject-rtos/zephyr/commit/f48a57b2a84) | v3.7.0 | Bluetooth: drivers: Remove unmaintained B91 HCI driver | BLE HCI の削除 |
| [6624ebd156e](https://github.com/zephyrproject-rtos/zephyr/commit/6624ebd156e) | v4.0.0 | soc: telink: move init code from SYS_INIT to hooks | SoC フック |
| [47dc88536d7](https://github.com/zephyrproject-rtos/zephyr/commit/47dc88536d7) | v4.5.0 | drivers: gpio: b91: Fix bit index for GPIO function enable | v3.5.0 時点の不具合の修正 |
| 1c0ed946018, 87018c50cc9, fde0b96bb75, 15818a8245c, 215cdc7a3c5, 99479ecbda7, b7f99d4a477 | v2.7〜v3.2 | B91 各ドライバの導入コミット | 従来からの実装不備の起源 |

api-migration.md の対応表に挙げた全コミット (約150件) の収録タグと祖先確認の一覧は `evidence/main/api-migration-commits.txt` にある。

## 5. HAL (hal_telink)

| パス (`tlsr9/drivers/B91/` 配下) | 用途 |
|---|---|
| [sys.c:87-88](https://github.com/zephyrproject-rtos/hal_telink/blob/4226c7fc17d5a34e557d026d428fc766191a0800/tlsr9/drivers/B91/sys.c#L87-L88)、sys.h:97-104、core.h:31-33, 70-110 | ILM/DLM の CSR 設定、RAM のアドレス対応、mie の bit 定義 (F-01, F-03) |
| plic.h:54-90、plic.c、reg_include/plic_reg.h | PLIC ソース番号 (ソース7 = USB_CTRL_EP_SETUP) |
| i2c.c:209-262、reg_include/i2c_reg.h:49-56 | I2C アドレス形式 (F-06) |
| trng.c | F-07 |
| spi.c、spi.h:66-80、reg_include/spi_reg.h:49-68 | SPI モード、分周 (F-19, F-20) |
| rf.c、rf.h、stimer.c、reg_include/rf_reg.h | 無線 |
| gpio.c、uart.c、pwm.h、adc.c、flash.c、mspi.h、analog.c、clock.c、clock.h、pm.c | 各ドライバとの整合 |
| tlsr9/CMakeLists.txt、tlsr9/Kconfig、zephyr/module.yml、tlsr9/common/compiler.h | Zephyr 統合、セクション属性 |

38573af (v3.5.0 指定) と 4226c7f (対象SHA指定) の差分は 2 コミット (0ccfbae, 4226c7f) で、BLE、PM 用ヘッダ、CMake/Kconfig のみ。`drivers/B91/` のドライバ実装とレジスタ定義に差分は無い。

## 6. OpenThread (west.yml 指定の依存モジュール)

modules/lib/openthread `123c5b2` と、その祖先 `4a8d334`, `e4d97681`, `d62167ee` の `src/core/mac/{mac.cpp, mac_frame.cpp, sub_mac.cpp, data_poll_handler.cpp}`、`src/core/common/frame_data.cpp` (F-08, F-10 の共通側の挙動確認)。

## 7. 外部資料

| 資料 | 結果 |
|---|---|
| Telink TLSR9518 データシート | 入手できず。Web 検索では公式の公開 PDF が見つからず、Telink のサイトは営業窓口への請求を案内している。ボード文書記載の `wiki.telink-semi.cn` は `www.telink-semi.com` へリダイレクトされ内容を取得できなかった (担当Bが2回試行) |
| AndeStar V5 CSR 仕様 (milmb/mdlmb/mmisc_ctl) | 公式仕様書本文は取得できず。upstream の `andestech,ilm`/`andestech,dlm` binding 記述、`andes_csr.h` の定義、HAL の CSR 書き込みを根拠とした。検索結果に第三者サイトのミラーがあったが開いていない |
| RISC-V 特権仕様 | mie/mip、WFI の復帰条件は既知の仕様内容に基づく記述で、今回原文との照合はしていない |
| IEEE 802.15.4 | ACK 長、macAckWaitDuration、Frame Pending、ED 閾値は既知の規格内容に基づく記述で、原文との照合はしていない |
| Zephyr SDK 0.16.3 | https://github.com/zephyrproject-rtos/sdk-ng/releases/tag/v0.16.3 から minimal バンドルと riscv64 ツールチェーンを取得 (v3.5.0 のビルド用) |

Web 検索は2回 (メインセッション)。クエリに利用者やプロジェクトの固有情報は含めていない。

## 8. 禁止資料の偶発参照

| 資料 | 経緯 | 判断への影響 |
|---|---|---|
| fork の `claude/b91-gpio-irq-review` ブランチ先頭3コミットの件名 | セッション開始時、作業ツリーの状態確認のために `git status` と `git log --oneline -3` を実行したところ、同ブランチが checkout されており件名が表示された: 「review: finalize B91 GPIO IRQ independent review record」「review: add B91 GPIO IRQ independent review record (interim)」「drivers: gpio: b91: do not raise an interrupt while configuring one」 | GPIO 割り込みに関する過去の検討と fork 独自の修正が存在することを知った。コミット内容、差分、レビュー記録は開いていない。本監査の GPIO 関連の指摘 (F-05) は対象SHAのソースと生成物から独立に導いたもので、根拠は findings.md に記載のとおり。件名が示唆する「設定中に割り込みが上がる」という論点は本監査では検証対象にしておらず、結論にも使っていない |
| fork の `claude/keen-thompson-qil8f9` (作業ブランチ) の既存内容 | push 先として使うため、`git rev-list --count` で main からの先行数 (4) と、`git ls-tree` で `review/` ディレクトリの有無 (無し) だけを確認した。push 時の出力で先端が `dcbc61b92` であることを見た | 内容は開いていない。影響なし |

上記以外に、第三者の修正パッチ、派生FW、Issue、Pull Request、fork 独自のコミット内容、既存の調査・レビュー記録、対象SHAより後の upstream コミットは参照していない。サブエージェント3体からも偶発参照なしの申告を受けた。upstream のコミットメッセージや移行ガイドに現れる Issue 番号の本文は取得していない。
