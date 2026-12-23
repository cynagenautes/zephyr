> 付録: サブエージェントB (周辺ドライバ監査) の報告書。メインセッションが findings.md に統合する前の原文で、ID は B-xxx のまま。文中の `/home/user/wt/...` はセッション中の一時領域で、主要な証拠は `evidence/drivers/` に複製した。B-ENT-1 の節は非公開扱いとして除いた。

# エージェントB 報告: B91 周辺ドライバ監査 (GPIO / pinctrl / UART / SPI / I2C / PWM / ADC / Flash / Entropy)

- 監査対象: zephyrproject-rtos/zephyr `25a3404639c4f7c2ac669cfb57a84a9edcf64143` (以下 HEAD)、比較元 `v3.5.0`
- HAL: hal_telink `4226c7f` (HEAD の west.yml 指定)、v3.5.0 は `38573af`
- 検証手段の区別: 【静的】=ソース通読、【生成物】=ビルド成果物 (逆アセンブル / .config / map / generated header) の確認、【ビルド】=ビルド成功の確認。
  **実機・エミュレータによる実行確認は一切行っていない。** レジスタの挙動に依存する主張は HAL ソース (レジスタ定義とコメント) からの推定であり、その旨を各所に明記する。
- 行番号はすべて HEAD のもの。HAL の行番号は `tlsr9/drivers/B91/` 配下、`4226c7f` のもの。

## 0. 総括

| 領域 | 結論 | 指摘 |
|---|---|---|
| GPIO | 指摘あり | B-GPIO-1 (High), B-GPIO-2 (Low), B-GPIO-3 (Low) |
| pinctrl | 指摘あり (軽微) + 未確認の懸念 | B-PINCTRL-1 (Low), B-PINCTRL-2 (未確認) |
| UART | 指摘あり | B-UART-1 (Medium), B-UART-2 (Medium), B-UART-3 (Medium), B-UART-4 (Low), B-UART-5 (未確認), B-UART-6 (Low) |
| SPI | 指摘あり | B-SPI-1 (Medium), B-SPI-2 (Medium), B-SPI-3 (Medium), B-SPI-4 (Medium), B-SPI-5 (Low), B-SPI-6 (未確認), B-SPI-7 (Low) |
| I2C | 指摘あり | B-I2C-1 (High), B-I2C-2 (Medium), B-I2C-3 (Low), B-I2C-4 (Low) |
| PWM | 指摘あり (軽微) | B-PWM-1 (Low), B-PWM-2 (未確認) |
| ADC | 未確認の懸念 + 軽微 | B-ADC-1 (未確認, Medium 案), B-ADC-2 (Low) |
| Flash | 指摘あり (軽微) | B-FLASH-1 (Low, 追従漏れ), B-FLASH-2 (Low), B-FLASH-3 (Low) |
| Entropy | 指摘あり | B-ENT-1 (High, セキュリティ), B-ENT-2 (Low) |

重要な全体所見:

1. v3.5.0 以降の共通 API 変更 (DEVICE_API、iterable section、SPI/I2C の RTIO フォールバック、用語変更、`spi_cs_is_gpio`、`irq_update` 削除、mapped-partition など) への**機械的な追従はすべて行われており、全ドライバがビルドできる** (【ビルド】で確認)。
2. 追従漏れと言えるのは 2 件のみ: PLIC API の引数契約変更 (e538b0e5a67, v3.6.0) に GPIO ドライバが追従していない点 (B-GPIO-1 の症状悪化) と、mapped-partition 化 (081a58a286f, v4.5.0) でボードの `Kconfig.defconfig` が取り残された点 (B-FLASH-1)。
3. それ以外の指摘は**すべて v3.5.0 以前から存在する実装不備**で、ドライバ導入時 (2021〜2022 年) のコードに由来する。対象期間中にこれらのロジックは変更されていない。
4. High の 3 件 (B-GPIO-1、B-I2C-1、B-ENT-1) は静的確認と生成物確認が取れているが、いずれも実機での症状確認はできていない。

---

## 1. GPIO (`drivers/gpio/gpio_b91.c`)

### 確認した内容

- API 契約: `include/zephyr/drivers/gpio.h` の `pin_configure` / `port_*_raw` / `pin_interrupt_configure` / `manage_callback`、`gpio_utils.h` の `gpio_fire_callbacks()`。
- HAL: `gpio.c` の `gpio_set_irq()` 系 (L252-)、`gpio_set_up_down_res()` (L350-)、`gpio_input_en()` (L68-)、`reg_include/gpio_reg.h`。レジスタ構造体 `struct gpio_b91_t` のオフセット (in/ie/oen/out/pol/ds/gpio/irq_en)、ポート C/D の IE がアナログレジスタ (0xbd / 0xc0) にある点、プルアップ用アナログレジスタ (0x0e + port*2 + 上位ニブル)、`reg_irq_risc0_en` (0x140338) / `risc1_en` (0x140340)、IRQ 番号 25/26/27 はすべて HAL と一致。
- 履歴: v3.5.0..HEAD の変更は 992f25b0c92 (PLIC ヘッダ追加)、6d178f9cd94 (DEVICE_API)、04f652c4bd1 (GPIO_COMMON_CONFIG_FROM_DT_INST)、47dc88536d7 (actas_gpio のビット修正) の 4 件。
- 47dc88536d7 は正しい修正。修正前は `WRITE_BIT(gpio->actas_gpio, BIT(pin), 1)` で、`WRITE_BIT` が内部で `BIT()` するため `BIT(BIT(pin))` となり、pin 0/1/2 を設定すると pin 1/2/4 が GPIO 機能に切り替わり (例: PB1 を設定すると PB2=UART0 TX が GPIO 化)、pin 3 以上では何も起きなかった。v3.5.0 時点では存在した不具合で、HEAD では解消済み (【静的】)。

### 不具合ではないと判断したもの (候補 2 の反証を含む)

- `GPIO_INT_TRIG_BOTH` に `-ENOTSUP` を返す: ハードウェアは極性ビット 1 本でエッジを選ぶ構造 (HAL も同じ) で、API も `-ENOTSUP` を許容。正常。
- `GPIO_INPUT | GPIO_OUTPUT` に `-ENOTSUP`: API が許容する未対応。正常。
- `GPIO_DISCONNECTED`: oen=1 (出力無効)、ie=0、actas_gpio=1 となり妥当。
- 割り込みハンドラが「割り込んだピン」ではなく irq_en レジスタ値 (有効な全ピン) を `gpio_fire_callbacks()` に渡す点、複数ポートが IRQ 25 を共有できない点: B91 にはピン別の割り込みステータスレジスタが無く (HAL にも無い)、ボード文書 `boards/telink/tlsr9518adk80d/doc/index.rst` の Limitations に「同時に割り込みを生成できる GPIO は最大 3 ピン。各ピンは別ポート・別 IRQ 番号」と明記されている。**文書化されたハードウェア制限であり、不具合として扱わない。**
- `port_get_raw`: `gpio->input` をそのまま返す。問題なし。

### B-GPIO-1 (High) GPIO 割り込みが機能せず、PLIC ドライバに不正な IRQ 番号を渡す

- 対象: `drivers/gpio/gpio_b91.c` L97, L115, L131, L167, L410 (`uint8_t irq = GET_IRQ_NUM(dev)`)、L101-109、L216-217、L546 (`.irq_num = DT_INST_IRQN(n)`)。
- 発生条件: `gpio_pin_interrupt_configure()` を `GPIO_INT_MODE_DISABLED` 以外で呼ぶ (例: `samples/basic/button`、`gpio-keys` 入力ドライバ、`tests/drivers/gpio/gpio_basic_api` の割り込みテスト)。ボード文書が button サンプルの使用方法を案内しているため、正常な利用条件である。
- 期待動作: 対象ピンの `irq_en` ビットが立ち、PLIC ソース 25 が有効化され、コールバックが呼ばれる。
- 実際の挙動:
  1. `DT_INST_IRQN(n)` は多段割り込みエンコード値 `((25+1)<<8)|11 = 0x1a0b`。これを `uint8_t` に代入するため `0x0b` (=11) になり、`IRQ_GPIO(25)` / 26 / 27 のいずれとも一致しない。
  2. `gpiob_b91_irq_en_set()` は else 節 (`__ASSERT(false, "Not supported GPIO IRQ number.")`) に落ち、ピンの `irq_en` ビットは立たない。`gpio_b91_irq_set()` 内のレベル/マスク設定も 0 のまま。
  3. `riscv_plic_irq_enable(0x0b)` が呼ばれる。HEAD の PLIC ドライバは `irq_from_level_2(irq) = ((irq>>8)&0xff) - 1 = 0xFFFFFFFF` を local IRQ として扱い、`irq_en(0xe4002000) + (0xFFFFFFFF>>5)*4` = **0x04001FFC** を read-modify-write (bit31 をセット) する。続く `riscv_plic_set_priority(0x0b, 1)` は **0xE3FFFFFC** に 1 を書く。PLIC ソース 25 は有効化されない。
  4. `CONFIG_ASSERT=y` (ztest の既定) では 2. の `__ASSERT` が必ず発火する。
- 影響: GPIO 割り込みが一切届かない (ボタン、gpio-keys、割り込みを使う外部デバイスドライバがすべて無反応)。加えて PLIC の範囲外アドレスへの読み書きが発生する。0x04001FFC / 0xE3FFFFFC が B91 上でバスエラーになるか無視されるかは**未確認 (ハードウェア依存)**。アクセスフォルトになる場合は呼び出し時点でシステム停止となり Critical 相当。
- 技術的根拠:
  - 【生成物】`/home/user/wt/builds/hello/zephyr/zephyr.elf` の rodata: `gpio_b91_config_1` = `10031480 0b1a0000 01000000 ...` (gpio_base=0x80140310, irq_num=0x00001a0b)。
  - 【生成物】`gpio_b91_pin_interrupt_configure`: `lbu a3,8(a5)` (irq_num の下位 1 バイトのみロード) → `li a2,25; bne a3,a2`。
  - 【生成物】`gpio_b91_irq_set`: `lw a7,8(a5); zext.b a6,a7` で比較、末尾で `zext.b a0,a7; jal riscv_plic_irq_enable`。
  - 【生成物】`plic_irq_enable_set_state`: `srli s0,a0,8; zext.b s0,s0; addi s0,s0,-1; ... srli a5,s0,5; slli a5,a5,2; add a0,a0,a5; lw a4,0(a0); ... sw a5,0(a0)`。`riscv_plic_set_priority`: `lui a5,0xe4000; addi a5,a5,-4` (=0xE3FFFFFC) に書き込み。
  - 【生成物】`tests/drivers/gpio/gpio_basic_api` をビルドすると `CONFIG_ASSERT=y` で、`gpio_b91_irq_set` 内の 25/26/27 比較がすべて不一致の経路から L108 の assert 呼び出し (`li a2,108`) に到達する。
  - API 契約: `include/zephyr/drivers/interrupt_controller/riscv_plic.h` 「`@param irq Multi-level encoded interrupt ID`」。
  - 証拠ファイル: `/home/user/wt/agentB/evidence/hello-gpio_*.dis`, `hello-plic_irq_enable_set_state.dis`, `hello-riscv_plic_set_priority.dis`, `hello-gpio_plic_config_rodata.txt`, `hello-dt-irq-macros.txt`, `gpiotest-gpio_b91_irq_set.dis`。
- 検証方法: 実施済み=静的確認、hello_world と gpio_basic_api の逆アセンブル。未実施=実機での割り込み不達とフォルト有無の確認。
- 分類: **従来からの実装不備** (割り込み不動作) + **共通機能変更への追従漏れ** (PLIC API 契約変更後の範囲外アクセス)。
- 導入と顕在化:
  - 導入: 5b9f82668b4 「riscv: telink_b91: fix compilation」(2023-09-12, v3.5.0-rc1)。DTS に `interrupts-extended = <&hlic 11>` を追加して IRQ がエンコードされるようになり、構造体メンバだけ `uint32_t` に広げてローカル変数の `uint8_t` を残した。v3.4.0 では IRQN=25 のままで正常だった (v3.4.0 の DTS と `intc_plic.c` を静的確認)。
  - v3.5.0 時点: すでに割り込み不動作。当時の `riscv_plic_irq_enable()` は local IRQ を取る契約だったので、ソース 11 (HAL `plic.h` では USB endpoint) が誤って有効化されていた。
  - e538b0e5a67 「drivers: plic: support multiple instances for multi-level」(2023-09-20, v3.6.0-rc1) で引数がエンコード値に変わり、以降は範囲外アドレスへの read-modify-write に変化。
- 原因特定の確度: **ソース上の因果関係から特定** (v3.4.0 / v3.5.0 / HEAD のソース比較と HEAD の生成物確認。旧版のビルド・実行比較は未実施)。
- 状態: **確認済みの不具合** (フォルトの有無のみ未確認)。

### B-GPIO-2 (Low) IRQ が 1 本に絞られていないポートでも割り込み設定が成功を返す

- 対象: L40 (`IS_INST_IRQ_EN`)、L419-457、L482-539。
- 発生条件: `interrupts` を 3 本持つポート (dtsi の既定。ボードでは gpiob) に対して `gpio_pin_interrupt_configure()` を呼ぶ。
- 期待動作: ISR が接続されていないポートなので `-ENOTSUP` などのエラー。
- 実際の挙動: `IRQ_CONNECT` は行われないが、`irq_num` は先頭の IRQ (25) を使って設定処理を進め、0 を返す。B-GPIO-1 を直した後は、IRQ 25 を共有する別ポート (gpioc) のハンドラが呼ばれ、当該ポートのコールバックは呼ばれない。同一 IRQ 線でエッジ/レベルを混在させた場合も後勝ちで黙って上書きされる。
- 根拠: 【静的】。文書化された制限 (1 ポート 1 IRQ) をドライバが検証していない点が問題。
- 分類: 従来からの実装不備。導入: 215cdc7a3c5 (2021-07-09、ドライバ導入時)。確度: ソース上の因果関係から特定。状態: 確認済み (現状は B-GPIO-1 に隠れている)。

### B-GPIO-3 (Low) 出力レジスタとアナログレジスタの read-modify-write が排他されていない

- 対象: L331-333, L366, L377, L388, L399 (`gpio->output |= mask` など)、L249, L287-289 (アナログレジスタの read→write)。
- 発生条件: 同一ポートの別ピンをスレッドと ISR (または優先度の異なるスレッド) から同時に操作する。
- 影響: 一方の更新が失われる。HAL にもアトミックな set/clear レジスタは無い (`gpio.h` も `BM_SET` による RMW)。`analog_read_reg8` / `analog_write_reg8` は個々には割り込み禁止だが、read と write の間は保護されない。
- 根拠: 【静的】。分類: 従来からの実装不備。導入: 215cdc7a3c5。状態: 確認済み (発生確率は低い)。

---

## 2. pinctrl (`drivers/pinctrl/pinctrl_b91.c`, `soc/telink/tlsr/tlsr951x/pinctrl_soc.h`, `b91-pinctrl.h`)

### 確認した内容と反証できた候補

- `B91_PULL_POS=19` と `B91_FUNC_MSK=0x3` の重なり (候補 10): **重ならない。** func は bit16-17、pull は bit19-20、bit18 は未使用。port は bit8-15、pin ビットマスクは bit0-7。
- `reg_pull_up_en` の `uint8_t` 切り詰め (候補 10): **意図どおり。** これはメモリアドレスではなく 8bit のアナログレジスタ番号 (0x0e〜0x19)。HAL の `gpio_set_up_down_res()` と同じ計算。
- 初期化順序 (候補 10): `pinctrl_b91_init` は PRE_KERNEL_1 / 優先度 40、UART は PRE_KERNEL_1 / `CONFIG_SERIAL_INIT_PRIORITY`=50 (【生成物】.config)。pad_mul_sel は UART の `pinctrl_apply_state()` より先に設定される。その他のドライバは POST_KERNEL。問題なし。
- `reg_pin_mux` のポート E (+0x20) / ポート F (+0x26) は HAL の `reg_gpio_pe_fuc_l` (0x140350) / `reg_gpio_pf_fuc_l` (0x140356) と一致。ポート F は dt-bindings にマクロが無いだけで、ドライバ側の扱いは正しい。
- プル値 (2=pull-down 100k, 3=pull-up 10k) とビット位置は HAL と一致。
- 履歴: v3.5.0..HEAD でドライバ本体の変更なし。関連は 9a286893759 (binding の typo)、758e169039f (インクルードガード名)、f3a125e0185 (各ドライバが `select PINCTRL`)。いずれも影響なし。

### B-PINCTRL-1 (Low) `pad-mul-sel` が OR 代入で、0 を指定してもクリアされない

- 対象: `pinctrl_b91.c` L74 (`reg_gpio_pad_mul_sel |= DT_INST_PROP(0, pad_mul_sel)`)。
- 発生条件: 前段 (ブートローダや HAL の `hspi_set_pin_mux()` が `BIT(1)` を立てる) がビットを立てた後、アプリの DT が異なる値を指定する。
- 影響: DT の値と実レジスタが一致せず、ピン機能の割り当てが意図と変わる。ボード既定値 (1) では顕在化しない。
- 根拠: 【静的】。分類: 従来からの実装不備。導入: b49dd6b1b4c (2022-02-11。旧 pinmux ドライバ 6c76b416eef の同じ記述を継承)。状態: 確認済み (軽微)。

### B-PINCTRL-2 (未確認の懸念) 機能ピンの入力イネーブル (IE) を設定していない

- 内容: HAL は機能ピン設定時に必ず `gpio_input_en()` を呼ぶ (`uart_set_pin`、`i2c_set_pin`、`pspi_set_pin_mux` / `hspi_set_pin_mux`)。Zephyr の pinctrl は func mux と actas_gpio と pull しか触らず、IE を立てない。UART RX (PB3)、I2C SDA/SCL (PE3/PE1)、SPI MISO (PC6 / PA3) の入力が、リセット後の IE 既定値に依存する。
- 判断できない理由: IE レジスタのリセット既定値を HAL から読み取れない (`gpio_default.h` は SDK の `gpio_init()` 用の既定で、Zephyr はこれを呼ばない)。Telink 公式データシートの取得を試みたが、ボード文書記載の `wiki.telink-semi.cn` は `www.telink-semi.com` へ 301 リダイレクトされ取得できなかった。
- 必要な追加検証: データシートの GPIO レジスタ表でリセット値を確認するか、実機で UART RX / I2C / SPI 読み出しを確認する。旧 pinmux ドライバも同じ設計なので、導入当時から同じ。

---

## 3. UART (`drivers/serial/uart_b91.c`)

### 確認した内容

- レジスタ構造体 `struct uart_b91_t` のオフセットは `reg_include/uart_reg.h` と一致 (data_buf 0x00、clk_div 0x04、ctrl0 0x06、ctrl1 0x07、ctrl3 0x09、rxtimeout 0x0a、bufcnt 0x0c、status 0x0d)。HAL の `uart.c` は Zephyr ではコンパイルされず (`tlsr9/CMakeLists.txt`)、ドライバが自前実装している。
- IRQ: `riscv_plic_irq_enable(DT_INST_IRQN(n))` はエンコード値 (uart0 = 0x140b) をそのまま渡しており、HEAD の PLIC 契約に適合 (【生成物】`uart_b91_irq_connect_0`: `addi a0,a0,1035 # 140b` → `jal riscv_plic_irq_enable`)。ISR テーブルの 19 番に `uart_b91_irq_handler` が登録されている (【生成物】isr_tables.c)。
- **履歴上の注記**: v3.5.0 時点の PLIC は local IRQ を取る契約だったため、同じコードが `0x140b` を渡して別コンテキストのイネーブル領域 (0xe4002280) を書いており、UART 割り込みは有効化されていなかった (【静的】v3.5.0 の `intc_plic.c`)。e538b0e5a67 (v3.6.0) の契約変更で結果的に正しくなった。HEAD では問題なし。
- `irq_update` 削除 (41560931215, v4.5.0): HEAD の `uart_irq_update()` は `void` (0dcf6a345a6) で、未実装ドライバを許容する。**対応済み。**
- `irq_tx_ready` の戻り値の意味変更 (5bd53b6e2ec, v4.0.0、「1 回の fifo_fill で書ける最小バイト数」): 1 を返すので形式上は適合。ただし B-UART-1 と矛盾する。
- ボーレート計算: 115200bps / pclk 24MHz で divider=12, bwpc=15 → 115384bps (誤差 0.16%)。オーバーフローなし (`10 * pclk` は最大 4.8e8)。
- `DEVICE_DT_INST_ASSUME_ANY` (4cd98aabbd3): デバイスはすべて `DT_INST_FOREACH_STATUS_OKAY` 由来なので前提は成立。
- `irq_is_pending` / `irq_rx_ready` / `fifo_read` / `poll_in` は契約に適合。

### B-UART-1 (Medium) `fifo_fill()` が RX FIFO にデータがあると 1 バイトも書かずに 0 を返す

- 対象: L391-413 (L405 `if (uart_b91_get_rx_bufcnt(uart) != 0) break;`)。
- 発生条件: `uart_irq_tx_ready()` が 1 を返した直後でも、RX FIFO が空でなければ発生する。(a) ISR 内で RX を読み切った後 TX を書くまでの間に 1 文字受信した場合 (狭いレース)、(b) アプリが RX を読まない / RX 割り込みを使わず TX だけ割り込み駆動する場合 (恒常的)。
- 期待動作: `uart_irq_tx_ready()` の契約は「`uart_fifo_fill()` will succeed and return non-zero」(`include/zephyr/drivers/uart.h` L563-565)。TX FIFO に空きがあれば書き込む。
- 実際の挙動: 0 を返す。(b) では TX が永久に進まない。戻り値を確認しない呼び出し側 (`subsys/console/tty.c` の ISR など) では送信バイトが黙って失われる。
- 根拠: 【静的】+【生成物】`uart_b91_fifo_fill`: `lbu a5,12(s3); andi a5,a5,15; bnez a5,<return>` (bufcnt の下位ニブル = RX 数)。b7f99d4a477 「full duplex mode support: stop and return on RX」(2021-08-10) による意図的な実装だが、API 契約とは両立しない。shell バックエンドは同一 ISR 内で先に RX を読み切るため通常は顕在化しない。
- 分類: 従来からの実装不備。確度: ソース上の因果関係から特定。状態: 確認済み (論理的に確定。実機での再現は未実施)。

### B-UART-2 (Medium) 実行時の `uart_configure()` が RX/TX 割り込みマスクを消す

- 対象: L201-228 `uart_b91_init()` の L206 (`uart->ctrl0 = bwpc;`)、L290 から呼び出し。
- 発生条件: 割り込み駆動で受信中 (`uart_irq_rx_enable()` 済み) に `uart_configure()` でボーレート等を変更する。
- 期待動作: 割り込み許可状態は保持される。HAL の `uart_init()` は `reg_uart_ctrl0 &= ~FLD_UART_BPWC_O; |= bwpc` と下位 4bit だけを書き換える (HAL `uart.c` L163-164)。
- 実際の挙動: ctrl0 全体を bwpc で上書きするため、bit6 (RX IRQ マスク) と bit7 (TX IRQ マスク) が 0 になり、以後の割り込み駆動 RX/TX が止まる。
- 根拠: 【静的】(HAL との差分)。分類: HAL との不整合 / 従来からの実装不備。導入: 15818a8245c (ドライバ導入時)。状態: 確認済み (レジスタのビット割り当ては HAL 定義に基づく)。

### B-UART-3 (Medium) `uart_config_get()` が初期設定を返さず、`configure()` が data_bits を検証しない

- 対象: L299-309、L313-343 (init が `data->cfg` を設定しない)、L248-296。
- 発生条件: `uart_configure()` を一度も呼ばずに `uart_config_get()` を呼ぶ。
- 期待動作: 「can be used to retrieve initial configuration after device was initialized using data from DTS」(`uart.h` L438-439)。115200 8N1 が返る。
- 実際の挙動: ゼロ初期化のままの構造体が返る (baudrate=0, parity=NONE, stop_bits=0 (=0.5bit), data_bits=0 (=5bit))。「取得 → ボーレートだけ変更 → `uart_configure()`」という一般的な手順は stop_bits=0.5 のため `-ENOTSUP` で失敗する。また `configure()` は `data_bits` を見ないので 5/6/7/9bit 指定を 8bit のまま成功扱いにし、`baudrate == 0` や分周不能な高ボーレートも検証しない (L186, L193 で `D_int - 1` がアンダーフローし得る)。init は DT の `parity` / `stop-bits` / `data-bits` を無視して 8N1 固定。
- 根拠: 【静的】。分類: 従来からの実装不備。状態: 確認済み。

### B-UART-4 (Low) `irq_tx_complete` / `err_check` の意味が契約とずれている

- 対象: L470-477、L379-386。
- 内容: `irq_tx_complete` は TX FIFO 数が 0 かどうかだけを見ており、シフトレジスタ送出中でも 1 を返す (HAL には `uart_tx_is_busy()` = status2 の TX_DONE がある)。RS-485 の方向切り替えやスリープ前の送信完了待ちで最終バイトが欠ける可能性がある。`err_check` はエラー種別によらず 1 (= `UART_ERROR_OVERRUN`) を返し、エラーフラグをクリアしない (HAL では `UART_CLR_RX` 書き込みが必要)。`irq_err_enable()` 使用時にエラーが残り続けて割り込みが連続する可能性は**未確認 (ハードウェア依存)**。
- 分類: 従来からの実装不備。状態: 契約とのずれは確認済み、実害は未確認。

### B-UART-5 (未確認の懸念) `tx_byte_index` / `rx_byte_index` の競合とハードウェアポインタとの同期

- 対象: L346-358、L361-376。
- 内容: ハードウェアは data_buf[0..3] を順番に使う前提で、ソフトウェア側のインデックスと同期している必要がある (HAL `uart_send_byte()` も同じ方式)。`poll_out` (スレッド文脈の printk) の「書き込み」と「インデックス更新」の間に UART ISR の `fifo_fill` → `poll_out` が割り込むと同じインデックスに二重書き込みし、以後ずれる可能性がある。また init は status への CLR 書き込みとソフトウェアインデックスのゼロ化だけで、HAL の `uart_reset()` (reg_rst0) を行わないため、MCUboot など前段が出力した後のチェーンロードでずれが残る可能性がある。
- 判断できない理由: インデックスがずれたときのハードウェアの挙動が HAL から読み取れない。追加検証: 実機で printk と割り込み駆動 TX を混在させる。

### B-UART-6 (Low) 素数判定のループ条件

- 対象: L131 (`i * i < n`)。25、121、289、529 など 6k-1 型素数の平方を素数と誤判定する。HAL の `uart_is_prime()` (L692) と同一の実装。pclk 16/24MHz と標準ボーレートの組み合わせでは該当値にならず、実害は確認できない。分類: HAL 由来 / 従来から。状態: 確認済み (軽微)。

---

## 4. SPI (`drivers/spi/spi_b91.c`)

### 確認した内容

- HAL の `spi.c` を `#include` で取り込む構成。`spi_master_init()` (L265)、`spi_master_config()` (L405)、`pspi_set_pin_mux()` / `*_cs_pin_en/dis()`、`spi_tx_cnt` / `spi_rx_cnt` (24bit)、FIFO 状態ビットは HAL 定義と一致。`peripheral-id` の enum 順 (PSPI=0, HSPI=1) も HAL の `spi_sel_e` と一致。
- `spi_b91_txrx()` のチャンク処理 (先頭は 1 バイト少なく読み、末尾で 1 バイト多く読む) は HAL の `spi_master_write_read_loopback()` (L572-625) と同じ手順で、ベンダーの参照実装に由来する。
- v3.5.0..HEAD の変更 (3ffcd754697、64a038aca3e、812347fae88、c4e840af564、bea75bb1388、d99b89ff962、2d45909af47、222fa0559fc、986f8ea4916) はすべて機械的な追従で、正しい。
  - bea75bb1388 (v4.3.0) で `spi_cs_is_gpio()` の事前チェックを外したが、`_spi_context_cs_control()` 側が `ctx->config && spi_cs_is_gpio(ctx->config)` を確認するので整合。ボード DT には `cs-gpios` が無く `DT_SPI_CTX_HAS_NO_CS_GPIOS` となり、CS 制御はマクロで無効化される。
  - a60f93d742a (v4.3.0) で `spi_cs_is_gpio()` が `cs.cs_is_gpio` フラグ参照に変わったが、ドライバはヘルパ経由なので影響なし。
  - 2d45909af47 の `config->peripheral` は `struct spi_config` の union メンバとして存在する。
- `spi_context` の complete → wait → release の順序、`spi_b91_release()` は標準的。

### B-SPI-1 (Medium) CPOL と CPHA の対応が逆 (SPI モード 1 と 2 が入れ替わる)

- 対象: L317-329。
- 発生条件: `SPI_MODE_CPOL` と `SPI_MODE_CPHA` の片方だけを指定する (標準のモード 1 またはモード 2)。モード 0 と 3 は影響なし。
- 期待動作: CPOL=1/CPHA=0 → ハードウェアの CPOL ビットのみセット。
- 実際の挙動: CPHA=0/CPOL=1 に `SPI_MODE1` (値 1)、CPHA=1/CPOL=0 に `SPI_MODE2` (値 2) を割り当てている。HAL は `mode << 5` を mode0 レジスタに書き、`spi_reg.h` L49 は「bit5: CPHA, bit6: CPOL」、`spi.h` L71-78 と `spi.c` L258-262 は「MODE1: CPOL=0, CPHA=1 / MODE2: CPOL=1, CPHA=0」。したがって CPOL だけ指定すると CPHA が立ち、CPHA だけ指定すると CPOL が立つ。
- 影響: モード 1/2 を要求するデバイスと通信できない (データが半クロックずれる)。
- 根拠: 【静的】+【生成物】`spi_b91_transceive`: `andi a4,a5,2` (CPOL) / `andi a5,a5,4` (CPHA) → CPHA=0 のとき `a2 = CPOL>>1`、CPHA=1 のとき `a2 = (CPOL!=0)+2`。ビットの意味は HAL のコメントに依拠 (**ハードウェア依存の仮定**)。
- 分類: HAL との不整合 / 従来からの実装不備。導入: 87018c50cc9 (2021-08-05、ドライバ導入時。HAL の enum 値は 2021-01-13 に入れ替えられたとコメントにあり、導入時点から不一致)。確度: ソース上の因果関係から特定。状態: 確認済み (実機未確認)。

### B-SPI-2 (Medium) 分周計算が要求周波数を上回る / 範囲外を検出しない

- 対象: L304, L332-333 (`clk_src * 1000000 / (2 * config->frequency) - 1` を `unsigned char` に渡す)。
- 実際の挙動 (PSPI、pclk=24MHz の例):
  - 除数を切り捨てるため、約数でない周波数は**要求より速く**なる。8MHz → div=0 → 12MHz、5MHz → div=1 → 6MHz、7MHz → 12MHz。
  - `frequency > clk/2` では 0 - 1 = 0xFFFFFFFF → 0xFF。`spi_reg.h` L68 のコメントは「max_value=0xff, spi_clock==source_clock」で、これが正しければ 24MHz で動作する (要求超過)。コメントが誤りなら 46.9kHz (極端に遅い)。どちらになるかは未確認だが、どちらでも要求どおりではない。
  - `frequency < clk/512` (約 46.9kHz 未満) では除数が 8bit に切り詰められ、要求よりはるかに速くなる (10kHz → 0xAF → 68kHz)。
  - `frequency == 0` は検証されない。
- 影響: デバイスの `spi-max-frequency` を超えるクロックで駆動し得る。upstream の `tests/drivers/spi/spi_loopback/boards/tlsr9518adk80d.overlay` の `fast@0` (16MHz) は上記 2 番目のケースに該当する。
- 根拠: 【静的】+【生成物】(`mul` → `divu` → `addi -1` → `zext.b`)。分類: 従来からの実装不備。導入: 87018c50cc9。状態: 確認済み。

### B-SPI-3 (Medium) ペリフェラル (スレーブ) モードの要求を拒否しない

- 対象: L242-294 の L288-291 (`bool` 関数内の `return -ENOTSUP;`)。
- 実際の挙動: `-ENOTSUP` は `bool` では true になるため「サポート済み」と判定され、コントローラ (マスター) としてクロックを駆動する。ボード文書の「SPI Slave mode is not implemented」に対して、意図されたエラー返却が機能していない。
- 影響: ペリフェラルモードを要求したアプリが、エラーを受け取らずにバスを駆動する (バス衝突)。
- 根拠: 【静的】+【生成物】設定チェックのマスクが `0x4818` (bit14/11/4/3) で、bit0 (`SPI_OP_MODE_PERIPHERAL`) の判定が生成コードに存在しない。分類: 従来からの実装不備。導入: 87018c50cc9。状態: 確認済み。

### B-SPI-4 (Medium) ハードウェア再設定と `ctx->config` の更新がロック取得前に行われる

- 対象: L384-419 (L393 と L396 が L402 の `spi_context_lock()` より前)、L360。
- 発生条件: 同一バスを複数スレッドから使う (バス上に複数デバイス)。転送はポーリングループでプリエンプト可能。
- 実際の挙動: 後から来たスレッドが、先行スレッドの転送中に分周・モード・HW CS ピン設定を書き換え、`ctx->config` も差し替えてからロック待ちに入る。先行スレッドは途中から別設定で転送を続け、終了時の `spi_context_cs_control(false)` と `spi_context_release()` は差し替えられた config を参照する (GPIO CS の場合は別デバイスの CS を操作し、`SPI_LOCK_ON` の判定も他人の設定で行う)。`SPI_LOCK_ON` でバスを保持中の他スレッドに対しても同様。
- 根拠: 【静的】。分類: 従来からの実装不備。導入: 87018c50cc9。状態: 確認済み (論理的に確定)。

### B-SPI-5 (Low) `tx_bufs` / `rx_bufs` の NULL 参照 (現状は偶然無害)

- 対象: L129-150 (L134-135, L138, L144)、L393。
- 発生条件: `spi_write()` (rx_bufs=NULL)、`spi_read()` (tx_bufs=NULL)。API は NULL を許容する (`spi.h` L1057-1060)。
- 実際の挙動: アドレス 0 と 4 を読む。B91 ではアドレス 0 が ILM RAM で有効なためフォルトしない。HEAD のリンク配置ではアドレス 0 は HAL `pm.c` の retention 変数 `pmcd` (`ref_tick` と `ref_tick_32k`) で、初期値 0。これを書き換えるのは `pm_update_32k_rc_sleep_tick()` ← `pm_sleep_wakeup()` だけで、upstream には呼び出し元が無い。そのため `buffers=NULL, count=0` と読め、長さ 0 として扱われて結果的に正しく動く。
- 影響: 現状の upstream 構成では実害なし。リンク配置の変化や PM (スリープ) の導入で `pmcd` が非ゼロになると、不定な長さの転送や不正ポインタ参照になる。
- 根拠: 【生成物】`spi_b91_transceive` 冒頭 `lw a3,0(a2); lw a4,0(s6); lw a2,4(a2); ... lw a3,4(s6)` (NULL チェックなし)。全ドライバ有効ビルドのシンボル表 (`00000000 D pmcd`) と retention_data ダンプ (先頭 44 バイトが 0)。証拠: `allperiph-spi_b91_transceive.dis`, `allperiph-ilm-symbols.txt`, `allperiph-retention_data.txt`。
- 分類: 従来からの実装不備。導入: 87018c50cc9。状態: 確認済み (潜在的)。

### B-SPI-6 (未確認の懸念) 転送ループのタイミング依存、長さ 0、タイムアウトなし

- 対象: L191-239、L165, L178, L234。
- 内容: (a) チャンクごとの TX/RX FIFO クリア (L229-230) は、先頭チャンクで未読の 1 バイトが FIFO に到着する前に実行される前提。スレッドが RX 読み出しと FIFO クリアの間でプリエンプトされて 1 バイト分以上遅れると、そのバイトが捨てられ、末尾の「1 バイト多く読む」ループ (L178 の無限待ち) が終わらなくなる可能性がある。(b) 長さ 0 の転送では `spi_tx_cnt(0)` が 0xFFFFFF を書き込み、`spi_set_cmd()` で転送が始まる。(c) すべての待ちループにタイムアウトが無い。
- 判断できない理由: FIFO クリアや cmd 書き込みの正確な挙動が HAL から確定できない。HAL の参照実装と同じ手順なので、ベンダー設計としては意図どおりの可能性がある。追加検証: 実機で 17 バイト以上の転送中に割り込み負荷をかける、長さ 0 の `spi_transceive()` を試す。

### B-SPI-7 (Low) CS 関連フラグの扱い

- 対象: L268-272。`SPI_CS_ACTIVE_HIGH` を GPIO CS の場合も一律に拒否する (メッセージは「for HW flow control」)。HW CS 使用時の `SPI_HOLD_ON_CS` は保持できないのに拒否しない。分類: 従来からの実装不備。状態: 確認済み (軽微)。

---

## 5. I2C (`drivers/i2c/i2c_b91.c`)

### 確認した内容

- HAL `i2c_master_write()` / `i2c_master_read()` の戻り値は「0 = アドレス NACK (STOP 送出済み)、1 = 成功」で、ドライバの `if (!status) return -EIO;` は正しい (候補 6 の戻り値部分は問題なし)。データフェーズの NACK は HAL が検出しない (HAL の制限)。
- `i2c_master_send_stop()` による STOP 制御、write (STOP なし) → read の Repeated START は HAL の動作と整合。
- 速度計算 `pclk*1e6 / (4*speed)` は 100k → 60、400k → 15 (pclk=24MHz) で 8bit に収まる。Fast+ 以上は `-ENOTSUP` (意図的な未対応)。10bit アドレスとターゲットモードも `-ENOTSUP` (文書化済み)。
- RTIO フォールバック (8974c248cf1, v4.0.0)、用語変更 (b1ea512e795)、DEVICE_API、`DEVICE_DT_INST_ASSUME_ANY` は正しく追従。

### B-I2C-1 (High) 7bit アドレスを左シフトせずに HAL へ渡している

- 対象: L104, L106 (`i2c_master_read(addr, ...)` / `i2c_master_write(addr, ...)`)。
- 発生条件: すべての I2C 転送。
- 期待動作: Zephyr の `addr` は 7bit アドレス。バス上の先頭バイトは `(addr << 1) | R/W`。
- 実際の挙動: HAL の `id` 引数は R/W ビットを含む 8bit 形式。`i2c_master_write()` は `reg_i2c_data_buf(0) = id & ~BIT(0)` (HAL `i2c.c` L215)、`i2c_master_read()` は `id | BIT(0)` (L257) を先頭バイトとして送出する。`i2c_reg.h` も「BIT[0] write/read、BIT[7:1] ID」と定義し、関数コメントの例 (0x5a / 0x5c) も 8bit 形式。ドライバは `addr` をそのまま渡すので、バス上では 7bit アドレス `addr >> 1` を指定したことになる (例: DT で `reg = <0x50>` のデバイスに対し、実際には 0x28 を呼び出す)。奇数アドレスは write と read で bit0 の扱いが変わるだけで、やはり `addr >> 1` になる。
- 影響: 正しい 7bit アドレスを指定した I2C デバイスが NACK となり `-EIO`、または別アドレスのデバイスにアクセスする。I2C バスが実質的に使えない。
- 根拠: 【静的】+【生成物】`i2c_b91_transfer`: `zext.b s1,s1` → `mv a0,s1` → `jal i2c_master_read / i2c_master_write` (シフトなし)。`i2c_master_write`: `andi a0,a0,254` → `sb a0,648(a5)` (0x80140288 = data_buf0)。証拠: `allperiph-i2c_b91_transfer.dis`, `allperiph-i2c_master_write.dis`。先頭バイトがそのまま 8bit 送出されるという点は HAL の実装とコメントからの推定 (**ハードウェア依存の仮定**)。
- 検証方法: 実施済み=静的・逆アセンブル。未実施=実機でのバス波形確認。
- 分類: HAL との不整合 / 従来からの実装不備。導入: fde0b96bb75 (2021-07-30、ドライバ導入時)。v3.5.0 でも同一。確度: ソース上の因果関係から特定。状態: 確認済み (実機未確認)。

### B-I2C-2 (Medium) メッセージ長が 8bit に切り詰められる / 長さ 0 の扱い

- 対象: L104, L106 (`msgs[i].len` は `uint32_t`、HAL 引数は `unsigned char len`)。
- 実際の挙動: 256 バイト以上のメッセージは下位 8bit 分だけ転送され、成功 (0) を返す。ちょうど 256 の倍数では長さ 0 扱いになり、read ではバッファが未更新のまま成功、write ではアドレスフェーズのみで STOP が送出されない (HAL は最初のデータ書き込み時に STOP を予約する構造)。長さ 0 の write (`i2c scan` のプローブ) でも STOP が出ない。
- 影響: 大きなメッセージ (ディスプレイのフレームバッファ、EEPROM の一括読み出しなど) でデータが黙って欠ける。
- 根拠: 【静的】+【生成物】`lbu a2,4(s0)` (len の下位 1 バイトのみ)。長さ 0 時のバス状態はハードウェア依存。分類: HAL との不整合 / 従来から。導入: fde0b96bb75。状態: 切り詰めは確認済み。

### B-I2C-3 (Low) `I2C_MSG_RESTART` なしの連続メッセージに Repeated START + アドレスが挿入される

- 対象: L90-115。HAL の read/write は毎回 START + アドレスを送るため、`i2c_burst_write()` (write + write) が「S addr reg Sr addr data P」になる。`i2c.h` はこの API の移植性に関する警告を載せており、未対応自体は許容範囲だが、ドライバは `-ENOTSUP` を返さず成功扱いにする。分類: 従来から。状態: 確認済み。

### B-I2C-4 (Low) `configure()` が排他されていない / 待ちループにタイムアウトがない

- 対象: L31-72、HAL の `while(i2c_master_busy())`。転送中の `i2c_configure()` がクロック設定を書き換え得る。バスが固着すると `k_sem_take(K_FOREVER)` を持ったまま戻らない。分類: 従来から。状態: 確認済み (軽微)。

---

## 6. PWM (`drivers/pwm/pwm_b91.c`)

### 確認した内容

- HAL の `pwm_set_clk()` (`reg_pwm_clkdiv`、pclk/(div+1))、`pwm_set_tcmp/tmax()` (16bit)、`pwm_start()`、`pwm_invert_en/dis()`、`pwm_32k_chn_en()` と引数の型・意味が一致。
- 分周: ボード既定 93750Hz / pclk 24MHz → 255 (上限ちょうど)。255 を超えると `-EINVAL`。`get_cycles_per_sec` は実レジスタから逆算するので丸め誤差は呼び出し側に見える。
- `channels` (22f53a6bb19 で base binding に移動)、極性、16bit 範囲チェックは問題なし。`period=0` は tmax=0 を書くだけ (挙動はハードウェア依存だが API 上の異常ではない)。

### B-PWM-1 (Low) pinctrl の失敗が検出されない

- 対象: L26 (`uint32_t status`)、L49-52 (`if (status < 0)`)。
- 実際の挙動: 符号なしのため常に偽。`pinctrl_apply_state()` が失敗しても init は 0 を返す。
- 根拠: 【生成物】`pwm_b91_init` は pinctrl 呼び出し後に無条件で `li a0,0; ret`。証拠: `allperiph-pwm_b91_init.dis`。
- 分類: 従来からの実装不備。導入: 4089ef71e5c (2022-02-11、pinctrl 移行時)。状態: 確認済み (エラー経路のみ)。

### B-PWM-2 (未確認の懸念) 32K クロックモードのデューティ更新

- HAL には `pwm_32k_chn_update_duty_cycle()` があり、32K モードではデューティ更新にこの操作が必要と読める。ドライバは呼んでいない。`clk32k-chN-enable` 使用時に `pwm_set_cycles()` の変更が反映されない可能性がある。ハードウェア依存で未確認。

---

## 7. ADC (`drivers/adc/adc_b91.c`)

### 確認した内容と反証できた候補

- `adc_context` の使い方 (lock → start_read → wait → release、取得スレッドからの `adc_context_on_sampling_done()`、`ADC_CONTEXT_USES_KERNEL_TIMER`) は標準的。49ce0542005 (スレッド関数シグネチャ) と 04a0cf7d79f (`K_KERNEL_STACK_MEMBER`) に追従済み。
- 候補 8「differential 時に DT 値を HAL に渡す型整合」: **問題なし。** `DT_ADC_GPIO_PB0`..`PD1` (0x01〜0x0a) と `DT_ADC_VBAT` (0x0f) は HAL の `adc_input_pch_e` / `adc_input_nch_e` の値と意図的に同じ。`adc_set_diff_input(channel_cfg->input_positive, ...)` は正しいチャネル番号を渡している。`adc_pin_config()` には別途 HAL のピン定義へ変換した値を渡している。
- `.ref_internal = cfg_0.vref_internal_mv` (L461): GCC 14 (SDK 1.0.1) でビルドできる (【ビルド】)。厳密な定数式ではないのでコンパイラ依存の移植性の注意点だが、対象ツールチェーンでは不具合ではない。
- スケーリング: 13bit 絶対値 + 符号の生値を分解能で割り、シングルエンドは 2 倍して `adc_raw_to_millivolts()` の前提 (フルスケール = 2^resolution) に合わせている。HAL の `adc_calculate_voltage()` (>>13) と整合する。
- `samples/drivers/adc/adc_dt` と `tests/drivers/adc/adc_api` の overlay (VBAT、ゲイン 1/4、12bit) はドライバの対応範囲内。

### B-ADC-1 (未確認の懸念、Medium 案) 符号ビット (bit13) を処理していない

- 対象: L24 (`SIGN_BIT_POSITION` は未使用)、L135-148、L238-247。
- 内容: HAL の `adc_get_code()` は `if (adc_code & BIT(13)) adc_code = 0; else adc_code &= 0x1FFF;` (L341-346) と、bit13 を符号、有効データを bit0-12 として扱う。ドライバは 16bit の生値をそのまま `int16_t` として割り算し、シングルエンドでは 2 倍してから `< 0` を判定する。レジスタ上位 (bit14-15) が符号拡張されていなければ、負のコード (0V 付近のオフセットや差動の負側) は 0 にならず、フルスケール付近の正の値として返る。差動モードの負値も正しく表現されない。
- 根拠: 【静的】+【生成物】(`slli/srai 16` → `div` のみで bit13 のマスク・符号拡張なし)。
- 判断できない理由: `areg_adc_misc_h` の bit14-15 の内容が HAL から確定できない (符号拡張されていればドライバは正しい)。追加検証: データシートのレジスタ定義、または実機で 0V 入力と差動負入力を測る。あわせて、分解能設定 (`adc_set_resolution()`) が出力コードの桁を変えるかどうかも未確認 (HAL は常に 14bit 固定で使う)。変える場合はドライバの `resolution_divider` と二重スケーリングになる。

### B-ADC-2 (Low) 入力検証とタイムアウト

- L378-387: シングルエンドで未知の `input_positive` (0 や 0x0b〜0x0e) を拒否しない (`NOINPUTN` のまま `adc_pin_config()` に進む)。
- L233-235: データレディ待ちにタイムアウトがなく、優先度 0 のスレッドがビジーループする。
- L345-375: `ADC_ACQ_TIME_DEFAULT` を常に 6 サイクルに設定する。HAL の `adc_set_sample_rate()` は 23K → 24 サイクル、48K → 12 サイクルを「サンプリング周波数に合わせる必要がある」として設定しており、`sample-freq` が 96000 以外では HAL の推奨と食い違う (ボード既定は 96000 で一致)。
- 分類: 従来から (99479ecbda7、2022-06-15)。状態: 確認済み (軽微)。

---

## 8. Flash (`drivers/flash/soc_flash_b91.c`, ボードの flash/partition 定義)

### 確認した内容

- HAL `flash.c` の全操作関数は `_attribute_ram_code_sec_noinline_` で、内部で `plic_enter_critical_sec()` により割り込みを禁止し、`mspi_stop_xip()` 後に MSPI を直接操作する。`mspi.h` のヘルパもすべて `.ram_code` 属性付き。
  【生成物】全ドライバ有効ビルドで、`flash_*_ram` と `mspi_*`、`plic_enter/exit_critical_sec` (0x10b2〜0x1848) から flash 領域 (0x2000xxxx) への分岐が無いことを確認した (`allperiph-ram_code.dis`)。XIP 実行中の flash 操作は設計どおり成立している。
- 書き込み元が flash 上にある場合の RAM への退避 (L143-158) は、XIP 停止中に元データを読めないための正しい対処。`k_malloc()` 失敗時は `-ENOMEM`。
- ページレイアウト (256 バイト × 4096) と erase の整列条件 (256) は一致しており、HAL の page erase コマンドを使う。`write-block-size = <1>` と `erase_value = 0xff` も妥当。
- ea627fda7e3 (v3.7.0、明示的 erase の capability): `Kconfig.b91` に `select FLASH_HAS_EXPLICIT_ERASE` があり、`flash_parameters.caps` は既定 (explicit erase) で正しい。**対応済み。**
- `get_size` (13fa2331da6, v4.1.0) は任意 API で未実装 (`-ENOSYS`)。影響なし。
- **mapped-partition 化 (081a58a286f, v4.5.0) の検証** (`CONFIG_BOOTLOADER_MCUBOOT=y` でビルド、【生成物】):
  - リンクアドレスは正しい。`ROM: ORIGIN 0x20010000, LENGTH 0x70000`、`rom_start` = 0x20010000、`CONFIG_ROM_START_OFFSET=0x200`。RISC-V 共通リンカスクリプトの `CONFIG_FLASH_USES_MAPPED_PARTITION && CONFIG_XIP` 分岐が `DT_REG_ADDR(DT_CHOSEN(zephyr_code_partition))` を使う。
  - `flash_area` / `PARTITION_OFFSET()` は `DT_MAPPED_PARTITION_OFFSET()` (= ノードの絶対アドレス − flash ノードのアドレス) を使うので 0x10000 となり正しい (【静的】`include/zephyr/storage/flash_map.h`, `devicetree/mapped-partition.h`)。
  - 非 MCUboot ビルドは `CONFIG_FLASH_LOAD_OFFSET=0` で 0x20000000 にリンクされる (hello ビルド)。
- 仕様上の特性 (不具合としない): 消去・書き込み・読み出しの間は全割り込みが禁止される (64K ブロック消去では長時間)。読み出しも MSPI コマンド経由で割り込み禁止。HAL の設計。

### B-FLASH-1 (Low) mapped-partition 化後もボードの `FLASH_LOAD_OFFSET` 定義が残り、絶対アドレスになる

- 対象: `boards/telink/tlsr9518adk80d/Kconfig.defconfig` L9-13、`scripts/west_commands/runners/spi_burn.py` L59-66。
- 発生条件: `CONFIG_USE_DT_CODE_PARTITION=y` (MCUboot 構成で自動選択)。
- 期待動作: 4.4 の Migration Guide は mapped-partition 使用時に `CONFIG_FLASH_LOAD_OFFSET` を使わないとしている (`doc/releases/migration-guide-4.4.rst` L231-240)。`Kconfig.zephyr` の定義は `if !FLASH_USES_MAPPED_PARTITION` で囲まれている。
- 実際の挙動: ボード側の `config FLASH_LOAD_OFFSET default $(dt_chosen_reg_addr_hex,...)` がこのガードの外にあり、`ranges` で変換された絶対アドレスを拾う。【生成物】`CONFIG_FLASH_LOAD_OFFSET=0x20010000` (081a58a286f 以前は 0x10000)。
- 影響: リンクと flash_map は別経路なので正しい。影響するのは `CONFIG_HAS_FLASH_LOAD_OFFSET` と組で値を使う箇所で、B91 では `west flash --dt-flash=y` (spi_burn ランナー) が `--addr 0x20010000` を渡すようになる。既定 (`--dt-flash` なし) は従来どおり `--addr 0x0`。SPI_burn ツールがこのアドレスをどう扱うかは未確認。
- 根拠: 【生成物】`mcuboot-config-excerpt.txt`, `mcuboot-map-memory.txt`, `mcuboot-dt-slot0.txt`。
- 分類: **共通機能変更への追従漏れ**。導入・顕在化: 081a58a286f (2026-08-24, v4.5.0-rc1)。確度: ソース上の因果関係から特定 (HEAD のビルドで値を確認。081a58a286f 以前のビルド比較は未実施)。状態: 確認済み。

### B-FLASH-2 (Low) 範囲チェックの整数オーバーフロー

- 対象: L39-52 (L47 `(offset + len) > FLASH_SIZE`)。`off_t` (32bit 符号付き) と `size_t` の加算が 32bit でラップするため、`offset=0x10, len=0xFFFFFFF8` のような引数が検査を通過し、そのまま HAL に渡る。呼び出し側のバグが前提。分類: 従来からの実装不備。導入: fe0b9e85a35 (ドライバ導入時)。状態: 確認済み。

### B-FLASH-3 (Low) 競合時に待たずに `-EACCES` を返す

- 対象: L86-88, L139-141 (`k_sem_take(..., K_NO_WAIT)`)。HAL の操作は 1 ページ / 1 ブロックごとに割り込みを戻すので、複数ページ書き込みや複数ブロック消去の途中でプリエンプトされ得る。そのとき別スレッドの write/erase は即座に `-EACCES` で失敗する (例: 設定保存と DFU 書き込みの同時実行)。read はロックを取らない。分類: 従来からの実装不備。導入: fe0b9e85a35 (2021-07-26、ドライバ導入時)。状態: 確認済み。設計判断とも取れるため重大度は Low とした。

---

## 9. Entropy (`drivers/entropy/entropy_b91_trng.c`)

### 確認した内容

- `get_entropy_isr()` (候補 9): フラグを無視して常に即時に `length` を返す。ブロックしないので `ENTROPY_BUSYWAIT` の有無にかかわらず契約 (「number of bytes filled」) に適合。**問題なし。**
- 初期化は PRE_KERNEL_1 / 優先度 50。`trng_init()` は DRDY をビジーウェイトするが、初期化時のみ。

### B-ENT-1 (High、セキュリティ) エントロピードライバの出力品質

(この節は非公開扱い。未公開の脆弱性を公開の場に記述しないという `AGENTS.md` / `.github/SECURITY.md` の指示に従い、機序と根拠は push する記録から除いた。findings.md の F-07 を参照。)

### B-ENT-2 (Low) スレッド安全でない

- `trng_rand()` はグローバル 2 変数を排他なしで更新する。エントロピー API は「This call has to be thread safe」(`entropy.h` L51-52) を求める。スレッドと ISR の同時呼び出しで同じ内部状態から値が作られ得る。B-ENT-1 を直す際に併せて解消すべき項目。状態: 確認済み (軽微)。

---

## 10. HAL リビジョン差分 (38573af → 4226c7f) の影響

`git diff 38573af 4226c7f --stat` は 7 ファイル (BLE コントローラ、`ext_pm.h`、`tlsr9/CMakeLists.txt`、`tlsr9/Kconfig`)。`tlsr9/drivers/B91/*.c` と `reg_include/` のドライバ実装・レジスタ定義に差分は無い。CMake の変更は `CONFIG_PM` / `CONFIG_BT_B91` 時のソース選択だけで、upstream HEAD ではどちらも有効にならない。**本報告の周辺ドライバには影響なし。**

## 11. 共通 API 変更への対応状況 (担当範囲、api-migration.md 用の素材)

| 共通変更 | コミット | 導入版 | B91 側 | 判定 | 根拠 |
|---|---|---|---|---|---|
| IRQ 番号の多段エンコードを gen_defines から C マクロへ移動 | df2c0681d3f | v3.6.0 | `DT_INST_IRQN()` を使用。`CONFIG_MULTI_LEVEL_INTERRUPTS=y` で値は同じ (0x1a0b / 0x140b) | 影響なし | 【生成物】generated header と rodata |
| `riscv_plic_*()` の引数がエンコード済み IRQ に変更 | e538b0e5a67 | v3.6.0 | UART: エンコード値を渡しており整合。GPIO: 8bit 切り詰め値を渡す | UART 対応済み / **GPIO 追従漏れ** (B-GPIO-1) | 【生成物】逆アセンブル |
| PLIC ヘッダの明示インクルード | 992f25b0c92, 3ed16b38e55 | v3.6.0 | 追加済み | 対応済み | 【ビルド】 |
| ADC スレッド関数シグネチャ / `K_KERNEL_STACK_MEMBER` | 49ce0542005, 04a0cf7d79f | v3.6.0 | 修正済み | 対応済み | 【ビルド】 |
| `spi_driver_api` を `static const` に | 3ffcd754697 | v3.6.0 | 修正済み | 対応済み | 【ビルド】 |
| Flash の明示的 erase capability | ea627fda7e3 | v3.7.0 | `select FLASH_HAS_EXPLICIT_ERASE` | 対応済み | 【生成物】.config |
| `uart_irq_tx_ready()` の戻り値の意味 | 5bd53b6e2ec | v4.0.0 | 1 を返す。ただし fifo_fill が 0 を返し得る | 影響なし (B-UART-1 は従来からの別問題) | 【静的】 |
| SPI / I2C の RTIO 既定 submit | 64a038aca3e, 8974c248cf1 | v4.0.0 | フォールバックを登録 | 対応済み | 【ビルド】 |
| SoC 初期化を SYS_INIT からフックへ | 6624ebd156e | v4.0.0 | `soc_early_init_hook()`。`sys_clk` はドライバ init より前に確定 | 対応済み (担当外、ドライバ依存の順序のみ確認) | 【静的】 |
| DEVICE_API / iterable section | 6d178f9cd94, 90ccb28fe9d, 8442b6a83fc, 812347fae88, 9dd07da0a17, 29c9b91340e, e5017da2b03, ee6f51537a4 | v4.1.0 | 全ドライバ変換済み | 対応済み | 【ビルド】 |
| `SPI_DEVICE_DT_INST_DEFINE` | c4e840af564 | v4.1.0 | 使用 | 対応済み | 【ビルド】 |
| 各ドライバが `select PINCTRL` | f3a125e0185 | v4.1.0 | UART/SPI/I2C/PWM に追加 | 対応済み | 【生成物】.config |
| Flash `get_size` API (任意) | 13fa2331da6 | v4.1.0 | 未実装 (`-ENOSYS`) | 影響なし | 【静的】 |
| `spi_cs_is_gpio()` が `cs_is_gpio` フラグ参照に | a60f93d742a | v4.3.0 | ヘルパ経由で使用 | 影響なし | 【静的】 |
| `spi_cs_is_gpio` 事前チェックの削除 | bea75bb1388 | v4.3.0 | 削除済み。ヘルパ側が判定 | 対応済み | 【静的】 |
| `GPIO_COMMON_CONFIG_FROM_DT_INST` | 04f652c4bd1 | v4.4.0 | 使用 | 対応済み | 【ビルド】 |
| PWM `channels` を base binding へ | 22f53a6bb19 | v4.4.0 | binding 更新済み | 対応済み | 【ビルド】 |
| `irq_update` の削除と `void` 化 | 41560931215, 0dcf6a345a6 | v4.5.0 | 削除済み | 対応済み | 【静的】 |
| SPI / I2C の用語変更 (`peripheral`) | 2d45909af47, b1ea512e795 | v4.5.0 | 置換済み | 対応済み | 【ビルド】 |
| mapped-partition への移行 | 081a58a286f | v4.5.0 | DTS は移行済み。ボードの `FLASH_LOAD_OFFSET` 定義が残存 | **追従漏れ** (B-FLASH-1)。リンクと flash_map は正しい | 【生成物】MCUboot ビルド |
| actas_gpio ビット修正 | 47dc88536d7 | v4.5.0 | B91 固有の修正 | 対応済み (v3.5.0 の不具合を解消) | 【静的】 |
| `DEVICE_DT_INST_ASSUME_ANY` | 4cd98aabbd3, 986f8ea4916, c07d1b41f98 | v4.5.0 より後 (main) | UART/SPI/I2C に追加。前提は成立 | 対応済み | 【生成物】単一インスタンスで定数畳み込みを確認 |
| `spi_xxx_config` の const 化 | 222fa0559fc | v4.5.0 より後 (main) | 修正済み | 対応済み | 【ビルド】 |

## 12. 修正する場合の PR 分割案 (修正コードは作成していない)

| PR 案 | 含める指摘 | 依存関係 | 検証方法 | 実機依存度 |
|---|---|---|---|---|
| PR-B1 `drivers: gpio: b91:` IRQ 番号の扱い | B-GPIO-1 (+ B-GPIO-2 を同一ファイルの別コミットで) | なし。最優先 | 逆アセンブルで比較値と PLIC 引数を確認、`gpio_basic_api` | 高 (割り込み到達は実機のみ) |
| PR-B2 `drivers: i2c: b91:` アドレスと長さ | B-I2C-1, B-I2C-2 (別コミット)、B-I2C-3/4 は任意 | なし | 逆アセンブル、実機でロジアナ / 既知デバイス | 高 |
| PR-B3 `drivers: entropy: b91:` (非公開) | B-ENT-1, B-ENT-2 | HAL 側の変更が必要になる可能性 (hal_telink の別 PR)。公開前に SECURITY.md の手順を確認 | 静的確認、実機で統計検定 | 高 |
| PR-B4 `drivers: spi: b91:` モードと設定検証 | B-SPI-1, B-SPI-2, B-SPI-3, B-SPI-7 (コミット分割) | なし | `spi_loopback` (モード別)、逆アセンブル | 中〜高 |
| PR-B5 `drivers: spi: b91:` ロック順序と NULL バッファ | B-SPI-4, B-SPI-5 | PR-B4 と同一ファイルのため順序調整 | 静的確認、`spi_loopback` | 低〜中 |
| PR-B6 `drivers: serial: b91:` API 契約 | B-UART-1, B-UART-2, B-UART-3 (コミット分割)、B-UART-4 は任意 | なし | `uart_basic_api`、実機でシェル | 中 |
| PR-B7 `boards: telink: tlsr9518adk80d:` FLASH_LOAD_OFFSET 整理 | B-FLASH-1 | spi_burn ランナーの扱いと併せて判断 | MCUboot ビルドの .config と runners.yaml | 低 (ツール動作のみ実機) |
| PR-B8 軽微な修正 | B-PWM-1、B-FLASH-2、B-FLASH-3、B-PINCTRL-1、B-GPIO-3、B-ADC-2 (領域ごとに別 PR が望ましい) | なし | ビルド、静的確認 | 低 |

未確認の懸念 (B-PINCTRL-2、B-UART-5、B-SPI-6、B-PWM-2、B-ADC-1) は、データシートまたは実機で事実確認してから PR 化の要否を決めるべき。

## 13. 使用したビルド構成 (3 / 10)

| # | アプリ | 追加設定 | 結果 | 用途 |
|---|---|---|---|---|
| 1 | `samples/hello_world` | `conf/allperiph.conf`: FLASH, FLASH_PAGE_LAYOUT, SPI, I2C, PWM, ADC, ENTROPY_GENERATOR, GPIO, LOG=n | 成功 (警告なし) | 全周辺ドライバのコンパイル確認、逆アセンブル、ILM 配置 |
| 2 | `samples/hello_world` | `conf/mcuboot.conf`: BOOTLOADER_MCUBOOT, FLASH | 成功 (未署名の CMake 警告のみ) | mapped-partition 後のリンクアドレスと FLASH_LOAD_OFFSET |
| 3 | `tests/drivers/gpio/gpio_basic_api` | なし (ボード overlay 使用) | 成功 (ビルドのみ、実行なし) | `CONFIG_ASSERT=y` 時の assert 経路 |

- コマンド: `cd /root/zephyrproject && ZEPHYR_SDK_INSTALL_DIR=/root/zephyr-sdk-1.0.1 uv run west build -p always -b tlsr9518adk80d -d /home/user/wt/agentB/build-<name> <app> -- -DEXTRA_CONF_FILE=<conf>`
- 同一条件の再試行: 0 回。テストスイート実行: 0 回。
- 既存の `/home/user/wt/builds/hello` は読み取りのみで使用 (GPIO / PLIC / UART の逆アセンブル)。
- 証拠は `/home/user/wt/agentB/evidence/` (逆アセンブル、.config、map 抜粋、ビルドログ)、設定は `/home/user/wt/agentB/conf/`。ビルドディレクトリは削除済み。
- `/root/zephyrproject` 配下のソース・git 状態は変更していない (作業後に `git status` がクリーンであることを確認)。

## 14. 検証上の限界

- 実機・エミュレータなし。割り込みの到達、バス波形、レジスタのリセット値、範囲外アドレスアクセスの結果、FIFO のタイミングは確認できていない。
- v3.5.0 や中間リビジョンのビルド・実行比較は行っていない (読み取り専用制約と旧 SDK 環境が必要なため)。導入コミットの特定はすべて `git show` / `git blame` / `git log -S` によるソース比較。
- Telink 公式データシートは取得できなかった (`wiki.telink-semi.cn` の 2 URL が `www.telink-semi.com` へ 301)。ハードウェア仕様の根拠は hal_telink のソースとコメントのみ。ボード文書の参照リンクが切れている点は文書側の軽微な問題として付記する。
- 担当外だが気付いた点 (エージェント A / メインセッション向け): hello ビルドの `.config` で `CONFIG_2ND_LVL_ISR_TBL_OFFSET=0`、`CONFIG_MAX_IRQ_PER_AGGREGATOR=0`。`_sw_isr_table` (64 エントリ) で第 1 レベル IRQ 7 (mtimer) / 11 (PLIC) と PLIC ソース 7 / 11 が同じ添字を共有している。意図的かどうかは未調査。

## 15. 参照した一次資料

- Zephyr (HEAD 25a3404639c とその祖先のみ):
  - ドライバ: `drivers/{gpio/gpio_b91.c, pinctrl/pinctrl_b91.c, serial/uart_b91.c, spi/spi_b91.c, i2c/i2c_b91.c, pwm/pwm_b91.c, adc/adc_b91.c, flash/soc_flash_b91.c, entropy/entropy_b91_trng.c}`、各 `Kconfig.b91`、`drivers/spi/spi_context.h`、`drivers/interrupt_controller/intc_plic.c`
  - DT: `dts/riscv/telink/telink_b91.dtsi`、`boards/telink/tlsr9518adk80d/*`、`dts/bindings/*/telink,b91-*.yaml`、`include/zephyr/dt-bindings/{pinctrl/b91-pinctrl.h, adc/b91-adc.h}`、`soc/telink/tlsr/tlsr951x/{pinctrl_soc.h, soc.c, linker.ld, Kconfig*}`
  - API: `include/zephyr/drivers/{gpio.h, uart.h, spi.h, i2c.h, flash.h, entropy.h, interrupt_controller/riscv_plic.h}`、`include/zephyr/{devicetree.h, irq_multilevel.h, device.h}`、`include/zephyr/storage/flash_map.h`、`include/zephyr/devicetree/mapped-partition.h`、`include/zephyr/arch/riscv/common/linker.ld`、`Kconfig.zephyr`
  - 文書: `doc/hardware/peripherals/entropy.rst`、`doc/services/crypto/random/index.rst`、`doc/releases/migration-guide-4.4.rst`、`boards/telink/tlsr9518adk80d/doc/index.rst`
  - ツール: `scripts/west_commands/runners/{spi_burn.py, core.py}`、`boards/common/spi_burn.board.cmake`、`v3.5.0:scripts/dts/gen_defines.py`
  - overlay: `tests/drivers/{spi/spi_loopback, gpio/gpio_basic_api, adc/adc_api}/boards/tlsr9518adk80d.overlay`、`samples/drivers/adc/adc_dt/boards/tlsr9518adk80d.overlay`、`samples/net/openthread/coprocessor/boards/tlsr9518adk80d.{conf,overlay}`
  - 過去版: `v3.4.0` / `v3.5.0` の `intc_plic.c`、`telink_b91.dtsi`、SoC Kconfig、各ドライバ (`git show`)、削除済み `drivers/pinmux/pinmux_b91.c` (6c76b416eef)
  - コミット: 5b9f82668b4, e538b0e5a67, df2c0681d3f, 215cdc7a3c5, 47dc88536d7, 04f652c4bd1, 6d178f9cd94, 992f25b0c92, 3ed16b38e55, b7f99d4a477, a696a55e3b5, 15818a8245c, 41560931215, 0dcf6a345a6, 5bd53b6e2ec, 4cd98aabbd3, 87018c50cc9, bea75bb1388, 2d45909af47, 222fa0559fc, 986f8ea4916, c4e840af564, 64a038aca3e, d99b89ff962, 3ffcd754697, a60f93d742a, fde0b96bb75, 8974c248cf1, b1ea512e795, c07d1b41f98, 99479ecbda7, 49ce0542005, 04a0cf7d79f, fe0b9e85a35, e36d4818933, 4089ef71e5c, 3e4e9496a1b, b49dd6b1b4c, 90ccb28fe9d, 8442b6a83fc, 812347fae88, 9dd07da0a17, 29c9b91340e, e5017da2b03, ee6f51537a4, 39433f0669f, ea627fda7e3, 13fa2331da6, 081a58a286f, f3a125e0185, 22f53a6bb19, 758e169039f, 9a286893759, 6624ebd156e, 6c76b416eef
- hal_telink (4226c7f、差分確認に 38573af と ffcfd62): `tlsr9/CMakeLists.txt`、`tlsr9/Kconfig`、`tlsr9/drivers/B91/{gpio.c, gpio.h, gpio_default.h, uart.c, uart.h, spi.c, spi.h, i2c.c, i2c.h, pwm.h, adc.c, adc.h, flash.c, flash.h, mspi.h, plic.c, plic.h, trng.c, analog.c, core.h, pm.c, pm.h, sys.c, clock.h}`、`reg_include/{gpio_reg.h, uart_reg.h, spi_reg.h, i2c_reg.h, pwm_reg.h, adc_reg.h}`、`tlsr9/common/compiler.h`
- 外部: `https://wiki.telink-semi.cn/wiki/chip-series/TLSR951x-Series/` とデータシート PDF の推定 URL への取得を各 1 回試行 (いずれも 301 リダイレクトで内容は取得できず)。ウェブ検索は行っていない。

## 16. 禁止資料の偶発参照

なし。(`/home/user/zephyr` は開いておらず、GitHub の Issue / PR / fork、第三者パッチ、既存レビュー記録、HEAD より後のコミットは参照していない。)
