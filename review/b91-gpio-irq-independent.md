# Telink B91 GPIO割り込み変更 独立コードレビュー記録

状態: 途中経過 (節目1: コミットメッセージ未参照の独立技術評価)。
最終判定、コミットメッセージ照合、規約チェック結果は後続の節目で追記する。

## 1. 対象

| 項目 | 内容 |
|---|---|
| Repository | https://github.com/cynagenautes/zephyr |
| Branch | `claude/keen-thompson-qil8f9` |
| Base | `25a3404639c4f7c2ac669cfb57a84a9edcf64143` |
| Head | `dcbc61b92248be993c945015c334763a95bd0ac9` |
| Commits | `1befcaac6`, `670a8934c`, `6b835c735`, `dcbc61b92` (この順) |
| Files | `drivers/gpio/gpio_b91.c` (+37/-15), `soc/telink/tlsr/tlsr951x/Kconfig.defconfig` (+3) |
| Target | Telink TLSR951x (B91), RISC-V, `tlsr9518adk80d` |
| HAL | `hal_telink` `4226c7fc17d5a34e557d026d428fc766191a0800` (`west.yml` の指定と一致) |

レビュー記録の保存先は、対象ブランチを変更しないため別ブランチ
`claude/b91-gpio-irq-review` (Headから分岐、追加はこのファイルのみ) とした。

## 2. 進め方と独立性

- 初期評価は `git diff` と `git show --format=` だけで差分を取得し、コミットメッセージを
  読まずに行った。この節目1のcommitはコミットメッセージを読む前に作成している。
- 参照したのは、対象リビジョンのZephyrソース、生成された設定とELF、`hal_telink`、
  Telink公式SDK・ハンドブック・データシート、RISC-V PLIC仕様、Andes公式資料のみ。
  第三者パッチ、派生FW、Issue、PR、過去のレビュー記録、対象外のコミット履歴は参照していない。
- サブエージェントを2体使用した (ハードウェア一次資料の調査、差分の独立レビュー)。
  どちらにも同じ参照制約を課し、ビルドは行わせていない。

## 3. Baseの状態 (変更前に何が壊れているか)

ビルド生成物とエミュレーションで確認した事実。

1. **PLIC割り込みが全て異常終了する。** `CONFIG_MAX_IRQ_PER_AGGREGATOR` は既定値0で
   (`drivers/interrupt_controller/Kconfig.multilevel:30-32`)、B91はこれを上書きしていない。
   その結果 `CONFIG_MAX_IRQ_PER_2ND_LEVEL_AGGREGATOR=0` となり、PLICドライバの
   `nr_irqs = MIN(riscv,ndev + 1, 0) = 0` になる (`intc_plic.c:960-962`)。
   `plic_irq_handler()` は `local_irq >= nr_irqs` を全て `z_irq_spurious()` に落とす
   (`intc_plic.c:609-611`)。GPIOに限らずUART0 (source 19) でも同じ。
2. **GPIO割り込み設定が不正アドレスへアクセスする。** `DT_INST_IRQN(n)` は多段割り込みの
   符号化値 `((25 + 1) << 8) | 11 = 0x1a0b` を返すが、ドライバはこれを `uint8_t` に代入して
   `0x0b` に切り詰めていた。`IRQ_GPIO (25)` と一致しないため mask/level/enable の設定は全て
   空振りし、`riscv_plic_irq_enable(11)` は `irq_from_level_2(11) = 0xffffffff` を
   ローカルIRQとして扱い、`0xe4002000 + 0x1ffffffc` (32bitで `0x04001ffc`) を読み書きする。
3. **ISR未接続ポートでも割り込み設定が成功扱いになる。** SoC dtsiは各ポートに
   `interrupts = <25 1>, <26 1>, <27 1>` を持たせ、ボードが1個に絞ったポートだけ
   `IRQ_CONNECT` される (`IS_INST_IRQ_EN`)。`gpiob` のように絞っていないポートでも
   `pin_interrupt_configure` は0を返していた。

## 4. コミット別の独立評価 (メッセージ未参照)

### 4.1 `1befcaac6` `soc/telink/tlsr/tlsr951x/Kconfig.defconfig`

- 内容: `MAX_IRQ_PER_AGGREGATOR` の既定値を64にする。
- 効果: `nr_irqs` が0から64になり、PLIC source 1..63 が `_sw_isr_table` へ配送される。
  `riscv,ndev = <63>` (`telink_b91.dtsi:223`) に対し `ndev + 1 = 64` で過不足がない。
  データシートの「外部割り込み源63本」とも一致する。
- 影響範囲: `if SOC_SERIES_TLSR951X` 内なので、対象は `tlsr9518adk80d` だけ。
  GPIO専用ではなく、UART (18, 19) と IEEE 802.15.4 (15) の割り込みも同時に直る。
- 副作用: `_sw_isr_table` が64から128エントリになり、ROMが544バイト増える
  (25856 B から 26400 B、RAMは不変)。`plic_init()` が優先度レジスタ0..63と
  enableワード3個を0で初期化するようになる。B91の各ドライバはPLIC初期化後に
  優先度を設定しているので問題ない。
- 他SoC (`qemu/virt_riscv`, `starfive/jh71xx`, `egis/et171`, `shakti/ganga` など) も
  同じシンボルをSoCのdefconfigで設定しており、方法は周囲の慣例と一致する。
- 判定: 必要かつ正しい。単独で成立し、後続コミットの前提になる。

### 4.2 `670a8934c` `drivers/gpio/gpio_b91.c`

- 内容: `irq_connected` を設定構造体に追加し、ISR未接続ポートへの割り込み有効化要求を
  `-ENOTSUP` で拒否する。`GPIO_INT_MODE_DISABLED` は従来どおり通す。
- 効果: `gpiob` (interrupts 3個) や interrupts 2個のポートで、レジスタに一切触れずに
  `-ENOTSUP` を返す。戻り値はGPIO APIの「設定オプション未対応」に合致する。
- 判定: 必要かつ正しい。単独では接続済みポートの不具合 (3章の2) は残るが、親より悪化しない。

### 4.3 `6b835c735` `drivers/gpio/gpio_b91.c`

- 内容: dtsの生のPLIC source番号を `irq_src` (`DT_INST_IRQ(n, irq)`) として別に保持し、
  ハードウェアレジスタ選択には `irq_src` を、PLIC APIには符号化済みの `irq_num`
  (`uint32_t`) を使う。
- 効果: mask/level/enable/clear が正しいレジスタに届き、PLICのenableと優先度も
  source 25..27 に対して設定される。ISRも正しいenableレジスタを読む。
- 同SoCの `uart_b91.c:612-613` と `ieee802154_b91.c:385-386` も
  `riscv_plic_irq_enable(DT_INST_IRQN(n))` を使っており、符号化値を渡すのが正しい。
- 判定: 本件の中心となる修正。必要かつ正しい。

### 4.4 `dcbc61b92` `drivers/gpio/gpio_b91.c`

- 内容: 設定手順を「MASKを落とす → 極性/LVL設定 → ピンenable → ステータスクリア →
  MASKを立てる」に並べ替える。
- 根拠: データシートの割り込み要求式は `|((input ^ polarity) & enable)` で、極性変更や
  アクティブなピンのenableは要求線に0→1遷移を作る。直前コミットまでの順序
  (クリア → MASK → enable) は、Telink公式SDKが「誤割り込みを起こす」として修正した順序と同じ。
  公式SDKの現行手順は「enable → 極性/LVL → クリア → MASK」で、enableと極性の両方の後に
  クリアし、その後でMASKを立てる点が本コミットと一致する。
- 先頭でMASKを落とす処理は公式手順にはないが、再設定時に要求線の遷移がPLICへ伝わるのを
  防ぐ目的で妥当。PLICは一度受け付けた要求を取り消せない (RISC-V PLIC仕様) ため、
  ステータスクリアだけでは再設定時の誤割り込みを防げない。
- 判定: 妥当な修正。`6b835c735` に文脈上依存する。

### 4.5 分割、依存関係、bisect

- 依存: `6b835c735` が機能するには `1befcaac6` が必要 (ビルド依存はない)。
  `dcbc61b92` は `6b835c735` の変数名に依存する。`670a8934c` は独立。
- 4コミットともボタンサンプルが単独でビルドでき、各中間状態は親より悪化しない。
- 1コミット1論理変更になっており、分割は妥当。

## 5. 実施した検証

ビルド構成は22個 (上限30)、テストスイート実行は twister 1回とエミュレーション5本 (上限50)。
同一条件の失敗再試行はなし。west workspace外のworktreeを指定して起動時に失敗した4回は
CMakeに到達していないため構成数に含めていない。

### 5.1 ビルド

環境: Zephyr SDK 1.0.1 (`riscv64-zephyr-elf`)、west workspace `/home/user`、
Python環境は `uv`。各リビジョンは `git worktree` で展開し `ZEPHYR_BASE` を切り替えた。

```
ZEPHYR_BASE=<tree> ZEPHYR_SDK_INSTALL_DIR=/root/zephyr-sdk-1.0.1 \
  uv run --project <venv> west build -p always -b tlsr9518adk80d -d <build> \
  <tree>/samples/basic/button [-- -DEXTRA_DTC_OVERLAY_FILE=<overlay>]
```

| # | リビジョン | 構成 | 結果 |
|---|---|---|---|
| 1-5 | base, `1befcaac6`, `670a8934c`, `6b835c735`, head | `samples/basic/button` | 全て成功、警告なし |
| 6 | head | `gpioa`=source 26、`gpioe`=source 27 を追加 (文書上の最大構成) | 成功 |
| 7 | head | `gpioa` と `gpioc` が同じsource 25 (未対応構成) | ビルドエラー (`gen_isr_tables.py: multiple registrations at table_index 25`)。期待どおり |
| 8 | head | `gpioa` に interrupts 2個 | 成功 |
| 9 | head | `gpioa` の interrupts を削除 | コンパイルエラー (既存行 `DT_INST_IRQN(n)` が原因。変更前から同じ) |
| 10 | head | #6 + `CONFIG_ASSERT=y` | 成功 |
| 11-22 | head | `west twister -p tlsr9518adk80d --build-only` で `samples/basic/button`, `samples/hello_world`, `tests/drivers/gpio`, `tests/drivers/build_all/gpio`, `tests/drivers/build_all/ieee802154`, `tests/drivers/uart/uart_basic_api` | 12構成中10構成ビルド成功、2構成はビルド時フィルタで除外、失敗0 |

### 5.2 生成物の静的確認

ELFから構造体とISRテーブルを取り出して比較した。

| リビジョン | `plic_config_0.nr_irqs` | `_sw_isr_table` | `gpioc` の `irq_num` / `irq_src` / `irq_connected` | `gpiob` の `irq_connected` |
|---|---|---|---|---|
| base | 0 | 64エントリ | `0x1a0b` / なし / なし | なし |
| `1befcaac6` | 64 | 128エントリ | `0x1a0b` / なし / なし | なし |
| `670a8934c` | 64 | 128エントリ | `0x1a0b` / なし / 1 | 0 |
| `6b835c735` | 64 | 128エントリ | `0x1a0b` / 25 / 1 | 0 |
| head | 64 | 128エントリ | `0x1a0b` / 25 / 1 | 0 |

全リビジョンで `_sw_isr_table[25] = gpio_b91_irq_handler(gpioc)`、
`[19] = uart_b91_irq_handler`、`[11] = plic_irq_handler`、`[7] = timer_isr`。

### 5.3 実ELFの関数単位エミュレーション

実機もB91のエミュレータもないため、ビルドした `zephyr.elf` の関数をUnicorn (RV32) 上で
直接実行し、MMIOアクセス列を記録した。GPIO割り込みブロックとPLICはレジスタモデルで代用した。
モデルの要求式はデータシートの式に従う。エッジ検出の内部挙動 (MASK中にラッチするか) は
一次資料に記載がないため、両方の仮定で実行した。**実機の挙動を証明するものではない。**

| シナリオ | base | `1befcaac6` | `670a8934c` | `6b835c735` | head |
|---|---|---|---|---|---|
| `gpioc` pin 2 立ち上がりエッジ設定 | `0x04001ffc` への不正アクセスで停止 | 同左 | 同左 | 戻り値0、レジスタ列は正しい | 戻り値0、新しい順序 |
| PLIC claim=25 のディスパッチ | `z_irq_spurious` | GPIO ISR到達、コールバックなし | 同左 | コールバック `pins=0x04`、complete 25 | 同左 |
| PLIC claim=19 (UART0) のディスパッチ | `z_irq_spurious` | UART ISR到達 | - | - | UART ISR到達 |
| `gpiob` pin 3 立ち上がりエッジ設定 | 不正アクセスで停止 | 同左 | `-ENOTSUP`、MMIOアクセスなし | 同左 | 同左 |
| `gpiob` pin 3 割り込み無効化 | 0 | 0 | 0 | 0 (`PB.irq_en` の該当ビットを0に書くだけ) | 同左 |
| 両エッジ指定、トリガなしレベル指定 | `-ENOTSUP` | 同左 | 同左 | 同左 | 同左 |

headのレジスタ列 (`gpioc` pin 2、立ち上がりエッジ):

```
R/W 0x80140352 irq_risc_mask  MASKビットを0に
R/W 0x80140314 PC.pol         極性
R/W 0x80140352 irq_risc_mask  LVLビット
R/W 0x80140353 irq_ctrl       = 0x8 (source 25のみ)
R/W 0x80140317 PC.irq_en      = 0x4
W   0x80140358 irq_clr        = 0x1
R/W 0x80140352 irq_risc_mask  = 0x1
R/W 0xe4002000 PLIC.enable[0] = 0x2000000
W   0xe4000064 PLIC.prio[25]  = 0x1
```

誤割り込みシナリオ (モデル依存、`6b835c735` と head の比較、両仮定で同じ結果):

| シナリオ | `6b835c735` | head |
|---|---|---|
| A 立ち上がり設定時に入力が既にHigh | 設定後に誤割り込み保留 | なし |
| B 立ち下がり設定時に入力が既にLow | 設定後に誤割り込み保留 | なし |
| C 立ち上がり→立ち下がり再設定 (入力Low) | 設定中にPLICへ要求が出る | なし |
| D 立ち下がり→立ち上がり再設定 (入力High) | 設定中にPLICへ要求が出る | なし |
| F Highレベル設定時に入力がHigh (正当な割り込み) | 保留あり | 保留あり |
| H, I 設定後の実エッジ (正当な割り込み) | 保留あり | 保留あり |
| J 無効化後のエッジ | なし | なし |

3ポート構成 (#6, #10): `gpioa` は `risc0_en` (0x80140338)、MASK bit1、clr bit1、PLIC 26。
`gpioe` は `risc1_en` (0x80140344)、MASK bit2、clr bit2、PLIC 27、優先度2。
`gpioc` は `irq_en`、MASK bit0、PLIC 25。各sourceのエッジは対応するポートのコールバックだけを
呼び、同時発生時は優先度順 (27 → 25 → 26) に処理された。`CONFIG_ASSERT=y` でも同じ結果。

再現用スクリプトはセッションのスクラッチ領域にあり、リポジトリには含めていない。

## 6. 未検証事項

- 実機での動作 (割り込み発生、チャタリング、キーマトリクス配線時の挙動)。
- MASKビットが0の間にエッジがステータスへラッチされるか、MASKがPLICへの要求線を
  遮断するか。公式資料に記載がない。
- レベルモードでのステータスフラグの挙動。
- twisterはビルドのみで、実行はしていない。
