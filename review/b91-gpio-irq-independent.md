# Telink B91 GPIO割り込み変更 独立コードレビュー記録

状態: 最終版。

## 0. 結論

**条件付きで提出可。** コード変更そのものに、今回の変更による回帰や提出を妨げる技術的欠陥は
見つからなかった。提出前に人間が行う必要のある作業が1件残っている (7章のB-1)。

- 4コミットは全て必要で、順序と分割も妥当。各コミットは単独でビルドでき、親より悪化しない。
- `1befcaac6`、`670a8934c`、`6b835c735` の正しさは、ソース、生成物、エミュレーションで確認できた。
- `dcbc61b92` はハードウェア挙動に依存する。データシートの割り込み要求式とTelink公式SDKの
  修正内容が根拠になるが、「MASK中の割り込み源はPLICに届かない」という前提は一次資料で
  確認できなかった。この前提が外れても直前コミットより悪化はしない。
- 実機では未検証。対象外の既存不具合が2件あり、実機での確認を妨げる (P-1, P-2)。
  PR本文での開示を推奨する。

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
対象ブランチ `claude/keen-thompson-qil8f9` は `dcbc61b92` のまま変更していない。

## 2. 進め方と独立性

- 初期評価は `git diff` と `git show --format=` だけで差分を取得し、コミットメッセージを
  読まずに行った。3章から6章の内容はメッセージを読む前に確定し、commit `3339f49fc` として
  先にpushしてある。メッセージとの照合は8章。
- 参照したのは、対象リビジョンのZephyrソース、生成された設定とELF、`hal_telink`、
  Telink公式SDK・ハンドブック・データシート、RISC-V PLIC仕様、Andes公式資料、
  Zephyr公式文書のみ。第三者パッチ、派生FW、Issue、PR、過去のレビュー記録、
  対象外のコミット履歴は参照していない。
- サブエージェントを2体使用した (ハードウェア一次資料の調査、差分の独立レビュー)。
  どちらにも同じ参照制約を課し、ビルドは行わせていない。ハードウェア調査の主要な引用
  (データシートの要求式、SDKの設定順序の注記、無効化時の注記) は取得済み原文と照合した。
  差分の独立レビューは、回帰なし、4コミットとも必要、という同じ結論に独立に達した。
- コミット件名の接頭辞がファイル履歴の慣例と一致するかは、対象外履歴を参照しない制約のため
  確認していない (`git log --format=%s -20 -- <path>` での確認は提出者に委ねる)。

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
3. **ISR未接続ポートでも割り込み設定が拒否されない。** SoC dtsiは各ポートに
   `interrupts = <25 1>, <26 1>, <27 1>` を持たせ、ボードが1個に絞ったポートだけ
   `IRQ_CONNECT` される (`IS_INST_IRQ_EN`)。`gpiob` のように絞っていないポートでも
   `pin_interrupt_configure` はエラーを返さなかった。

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
  enableワード3個を0で初期化するようになる。PLICは全ての利用側より先に初期化され、
  B91の各ドライバはその後に優先度を設定するので問題ない。
- 他SoC (`qemu/virt_riscv`, `starfive/jh71xx`, `egis/et171`, `shakti/ganga` など) も
  同じシンボルをSoCのdefconfigで設定しており、方法は周囲の慣例と一致する。
- 判定: 必要かつ正しい。単独で成立し、後続コミットの前提になる。

### 4.2 `670a8934c` `drivers/gpio/gpio_b91.c`

- 内容: `irq_connected` を設定構造体に追加し、ISR未接続ポートへの割り込み有効化要求を
  `-ENOTSUP` で拒否する。`GPIO_INT_MODE_DISABLED` は従来どおり通す。
- 効果: `gpiob` (interrupts 3個) や interrupts 2個のポートで、レジスタに一切触れずに
  `-ENOTSUP` を返す。戻り値はGPIO APIの「設定オプション未対応」に合致する
  (`include/zephyr/drivers/gpio.h:1003-1004`)。
- `6b835c735` より前に置く順序は正しい。逆順だと、未接続ポートでsource 25を
  ハンドラなしで有効化する中間状態ができる。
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
- 判定: 妥当な修正。`6b835c735` に文脈上依存する。残る前提はU-1。

### 4.5 分割、依存関係、bisect

- 依存: `6b835c735` が機能するには `1befcaac6` が必要 (ビルド依存はない)。
  `dcbc61b92` は `6b835c735` の変数名に依存する。`670a8934c` は独立だが `6b835c735` より前に必要。
- 4コミットともボタンサンプルが単独でビルドでき、各中間状態は親より悪化しない。
- 1コミット1論理変更になっており、分割は妥当。

## 5. 実施した検証

ビルド構成は30個 (上限30に到達)。テストスイート実行は約12回 (上限50)。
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
| 6 | head | `gpioa`=`<26 1>`、`gpioe`=`<27 2>` を追加 (文書上の最大構成) | 成功 |
| 7 | head | `gpioa` と `gpioc` が同じsource 25 (未対応構成) | ビルドエラー (`gen_isr_tables.py: multiple registrations at table_index 25`)。期待どおり |
| 8 | head | `gpioa` に `interrupts = <26 1>, <27 1>` | 成功 |
| 9 | head | `gpioa` の interrupts を削除 | コンパイルエラー (既存行 `DT_INST_IRQN(n)` が原因。変更前から同じ) |
| 10 | head | #6 + `CONFIG_ASSERT=y` | 成功 |
| 11-22 | head | `west twister -p tlsr9518adk80d --build-only` で `samples/basic/button`, `samples/hello_world`, `tests/drivers/gpio`, `tests/drivers/build_all/gpio`, `tests/drivers/build_all/ieee802154`, `tests/drivers/uart/uart_basic_api` | 12構成中10構成ビルド成功、2構成はビルド時フィルタで除外、失敗0 |
| 23-28 | head | 同 `--build-only` で `arch.interrupt`, `arch.interrupt.minimallibc`, `arch.interrupt.riscv_nested`, `arch.shared_interrupt`, `arch.interrupt.multilevel`, `arch.interrupt.multilevel_l3` | 6構成ともビルド成功 |
| 29-30 | head | 対照: `qemu_riscv32` の `samples/drivers/uart/echo_bot`、既定値と `-DCONFIG_MAX_IRQ_PER_AGGREGATOR=0` | 5.4節 |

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
設定構造体のサイズは20バイトで変わらない。

### 5.3 実ELFの関数単位エミュレーション

実機もB91のエミュレータもないため、ビルドした `zephyr.elf` の関数をUnicorn (RV32) 上で
直接実行し、MMIOアクセス列を記録した。GPIO割り込みブロックとPLICはレジスタモデルで代用した。
モデルの要求式はデータシートの式に従う。エッジ検出の内部挙動 (MASK中にラッチするか) は
一次資料に記載がないため、両方の仮定で実行した。**実機の挙動を証明するものではない。**
ハーネスは付録A。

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
interrupts 2個のポート (#8) は有効化要求に `-ENOTSUP` を返し、レジスタに触れない。

### 5.4 対照構成 (qemu_riscv32)

`samples/drivers/uart/echo_bot` をQEMUで実行し、標準入力から `hi` + Enter を送った。

| `CONFIG_MAX_IRQ_PER_AGGREGATOR` | 結果 |
|---|---|
| 1024 (SoC既定値) | `Echo: hi` を出力 |
| 0 | 最初のUART割り込みで `ZEPHYR FATAL ERROR 1: Unhandled interrupt on CPU 0` |

Baseの症状 (3章の1) がPLICを持つ別プラットフォームの実行でも再現した。

### 5.5 規約チェック

`scripts/ci/check_compliance.py -c 25a340463..dcbc61b92` を Gitlint, Checkpatch, ClangFormat,
Nits, GitDiffCheck, KconfigBasic, KconfigFormat, TextEncoding, LicenseAndCopyrightCheck,
CodingGuidelines で実行した。

- 失敗: Gitlintのみ。4コミットとも `UC2 Commit message does not contain a 'Signed-off-by:' line`。
- 警告: ClangFormat (助言扱い)。`GET_IRQ_NUM`/`GET_IRQ_SRC` と `GPIO_B91_INIT` の桁揃えで、
  周囲の既存行と同じ書式。マクロ表を組み替える提案なので適用不要 (`AGENTS.md` の方針どおり)。
- `checkpatch.pl --no-signoff` は4コミットとも 0 errors, 0 warnings。
- 件名75桁以内、本文75桁折り返し、末尾の `Assisted-by:` トレーラ1個の形式は適合。

## 6. 未検証事項

- 実機での動作 (割り込み発生、チャタリング、キーマトリクス配線時の挙動)。
- MASKビットが0の間にエッジがステータスへラッチされるか、MASKがPLICへの要求線を
  遮断するか。公式資料に記載がない。
- レベルモードでのステータスフラグの挙動。
- twisterはビルドのみで、B91向けの実行はしていない。
- コミットメッセージにあるRenodeでの試験結果は再現していない (U-3)。
- Baseの不正アクセス (`0x04001ffc`, `0xe3fffffc`) が実チップで何を起こすか。

## 7. 指摘事項

重大度: Critical = システム停止・重大な破損・広範囲の動作不能、High = サポート対象の
正常な利用条件での機能障害、Medium = 限定条件での誤動作や仕様・規約違反、Low = 軽微。

### 7.1 提出を妨げる問題

**B-1 Signed-off-by がなく、Authorが提出者本人ではない (Medium、規約、確認済み)**
- 対象: 4コミット全て。
- 条件と影響: Gitlint (CI必須チェック) が失敗する。Authorは `Claude <noreply@...>` で、
  DCOは責任を持つ人間の氏名とメールで署名し、Authorと一致させる必要がある
  (`doc/contribute/guidelines.rst`、`AGENTS.md`)。
- 対応: 提出者本人が `--reset-author` と `-s` で付け直す。AIが代行できない作業で、
  今回のレビュー範囲外。コード上の問題ではない。

これ以外に提出を妨げる問題はなし。

### 7.2 今回の変更による回帰

**なし。** Critical、High、Medium、Low のいずれも確認されなかった。

### 7.3 今回の変更に対する軽微な指摘 (いずれもLow、任意対応)

**R-1 `670a8934c` のメッセージがその時点の挙動と合わない (Low、確認済み)**
- メッセージは、未接続ポートへの要求が "set up the first listed source and returned 0"
  だったと述べる。しかしこのコミットの親 (`1befcaac6`) ではIRQ番号が切り詰められており、
  最初のsourceは設定されない。実際は極性ビットの書き込みと不正なPLICアクセスだけが起きる
  (5.3節、`gpiob` の行)。記述が成り立つのは `6b835c735` 適用後のロジックに対してだけ。
- 対応案: 「要求を拒否せずハードウェアに書き込んでいた」程度に改める。順序の入れ替えは不要。

**R-2 `6b835c735` のメッセージの "still returned 0" は未確認 (Low、未確認の懸念)**
- 範囲外アドレスへのアクセスの後に0が返るかは、そのアドレスの実チップでの扱いに依存する。
  エミュレーションでは未マップ領域の読み出しで停止した。
- 対応案: Renode上の観測であることを明記するか、戻り値への言及を外す。

**R-3 `1befcaac6` の影響範囲をPRで明示する (Low、確認済み)**
- 対象: `soc/telink/tlsr/tlsr951x/Kconfig.defconfig:27-28`。
- このコミットはGPIOではなくSoC全体のPLIC割り込み (UART、802.15.4) を直す。
  コミットメッセージは正しく書けている。`MAINTAINERS.yml` 上は "Boards/SoCs" と
  "Drivers: GPIO" の2領域にまたがる。
- 対応案: PRの題名と本文でGPIO専用でないことを示す。後続が機能上依存するので
  1つのPRにまとめる判断は妥当。別PRに分けてもよい。

**R-4 `670a8934c` の新しい実行時エラー条件がボード文書にない (Low、確認済み)**
- 対象: `boards/telink/tlsr9518adk80d/doc/index.rst:51`、`gpio_b91.c:441-444`。
- 「割り込みを使うポートはDTSで `interrupts` を1個に絞る必要がある」ことが文書にない。
  絞っていないポートは今後 `-ENOTSUP` を返す。
- 対応案: Limitationsに1行追加する。必須ではない。

**R-5 `1befcaac6` で `configdefault` を使える (Low、確認済み)**
- `config ... default` の再定義はシンボルの依存関係を弱める
  (`doc/build/kconfig/setting.rst:357-359`)。このSoCはPLICが常に `MULTI_LEVEL_INTERRUPTS` を
  選択するので実害はなく、隣の `2ND_LVL_INTR_00_OFFSET` や他SoCと同じ書き方。現状維持でよい。

**R-6 `6b835c735` で用語が一部古いまま (Low、確認済み)**
- `gpio_b91.c:99, 117` のコメントと `:113` のassert文言は "IRQ number" のまま。
  `GET_IRQ_NUM` だけ `(dev)` に括弧が付き、`GET_GPIO`/`GET_IRQ_PRIORITY` は元のまま。
  未変更行なので対応不要 (無関係な整形を混ぜない方針に合う)。

### 7.4 既存の問題 (今回の変更では未修正、対象外)

**P-1 システムタイマ割り込みが有効化されない (ボード全体ではCritical相当、静的解析とエミュレーションで確認、実機影響は未確認)**
- 根拠: `dts/riscv/telink/telink_b91.dtsi:230` が `mtimer` を
  `interrupts-extended = <&plic0 7 0>` としている。`TIMER_IRQN` は `0x80b` (level 2) になり、
  `irq_enable()` (`drivers/timer/riscv_machine_timer.c:185`) は
  `riscv_plic_irq_enable()` に回る (`soc/common/riscv-privileged/soc_common_irq.c:60-63`)。
  有効になるのはPLIC source 7 (USB、優先度0) で、`mie.MTIE` は立たない。
  エミュレーションでも `sys_clock_driver_init()` の前後で `mie` は `0x800` のまま。
- 影響: カーネルのタイムアウト (`k_sleep`、遅延ワーク) が動かないと考えられる。
  GPIOコールバック自体は妨げないが、実機での確認手順を制約する。baseでもheadでも同じ。
- 今回の変更との関係: 成立には影響しない。`6b835c735` のメッセージが
  「マシンタイマをコアローカル割り込み7へ回すoverlayを使うと `gpio_basic_api` が通る」と
  触れており、作者は把握している。PR本文で既存不具合として明示し、別Issue・別PRで扱うことを勧める。

**P-2 ボードのボタン (gpio-keys) は変更後も使えない (Medium相当、確認済み、意図された制限)**
- 根拠: `samples/basic/button` はinputサブシステム経由で、`drivers/input/input_gpio_keys.c:172` が
  `GPIO_INT_EDGE_BOTH` を要求する。ドライバは両エッジに `-ENOTSUP` を返す
  (`gpio_b91.c:461-468`)。baseでもheadでも同じ。
- 影響: ツリー内に、このボードで片エッジやレベルのGPIO割り込みを実際に使うサンプルやテストがない。
  ボード文書 (`doc/index.rst:44`) の "button" サンプルの注記は現状と合わない。
- 両エッジ対応は対象外という前提に沿う。PR本文で触れておくとレビューアの混乱を防げる。

**P-3 割り込み無効化がピンenableだけを落とす (Low、確認済み)**
- 対象: `gpio_b91.c:447-449`。Telink公式SDKは無効化にMASKビットを使うよう求め、
  ピンenableを落とすと "may generate a false interrupt" と注記している。
- 影響: 文書の制限内 (1ソース1ピン) では、誤割り込みが起きてもISRは有効ピンなしで
  コールバックを呼ばない。

**P-4 共有レジスタの読み書きが排他されていない (Low、確認済み)**
- 対象: `gpio_b91.c:190, 196-211, 227` の `reg_gpio_irq_risc_mask` (3ソース共有)。
- 条件: あるポートの設定中に、別ソースのISRコールバックや別スレッドが別ポートを設定する。
  `gpio_pin_interrupt_configure()` はISRから呼べるAPI。影響はMASK/LVLビットの更新消失。
- `dcbc61b92` は同じレジスタへの読み書きを1回増やすが、問題の性質は変更前と同じ。

**P-5 未対応のdevicetree形状の扱い (Low、確認済み)**
- interrupts 0個: ビルドエラー (`gpio_b91.c:566-568`)。バインディングは必須指定していない。
- 25..27以外のsource 1個: 0を返してPLICだけ有効化する。assert有効時のみ検出 (`:113`)。
- 2個以上は今回 `-ENOTSUP` になった。同一sourceの共有はビルドエラーで検出される。

**P-6 level 1とlevel 2のISRテーブル領域が重なる (Low、確認済み)**
- `CONFIG_2ND_LVL_ISR_TBL_OFFSET=0` のため、PLIC source N がlevel 1のIRQ Nと同じスロットを使う
  (7 = タイマ、11 = PLIC自身)。`1befcaac6` 以降、PLIC source 7や11の割り込みは
  異常終了ではなくそのスロットのISRを呼ぶ。現状どちらも発生しない (source 7は優先度0)。

**P-7 設定のたびにPLICのenableと優先度を書く (Low、確認済み)**
- 対象: `gpio_b91.c:230-231`。Telink公式SDKは対応関数をISRから呼ばないよう求めている。
  書く値は毎回同じ。

### 7.5 意図された制限

- **L-1** 割り込みは最大3ピン、ポートごとに1ピン、ソースは別々
  (`doc/index.rst:51`)。ISRはポートの有効ピン全てにコールバックを呼び、LVLビットは
  ソース単位。ドライバは制限を強制しない。公式ハンドブックも1ソースへの複数ピン割り当てを
  非推奨としている。
- **L-2** 両エッジ検出は未対応 (`-ENOTSUP`)。
- **L-3** `dcbc61b92` は設定中にソース全体をマスクしてステータスをクリアするため、
  同じソースを共有する別ピンのエッジはその間失われる。L-1の範囲内では起きない。

### 7.6 未確認の懸念

- **U-1** `dcbc61b92` の前提「MASK中のソースはPLICに届かない」は一次資料で未確認
  (メッセージに前提として明記済み)。エッジ検出がMASKゲートの後段にある場合、設定時に
  既にアクティブなピンはMASK解除時に1回誤割り込みを起こし得る。その場合も
  直前コミットより悪化はしない。実機で「Highに固定したピンへ立ち上がりエッジを設定し、
  コールバックが呼ばれない」ことを確認すれば解消する。
- **U-2** Baseの不正アクセスの実チップでの影響。
- **U-3** メッセージ記載のRenode試験 (B91 GPIOモデル) は再現していない。Renodeもモデルも
  この環境とツリーにない。自作モデルに対する試験はロジックの整合性確認であり、
  ハードウェア挙動の裏付けにはならない点をPR本文で区別するとよい。
- **U-4** レベルモードでのステータスフラグの挙動。

## 8. コミットメッセージとの照合

独立評価の後に4件のメッセージを読んだ。

| コミット | 件名 | 照合結果 |
|---|---|---|
| `1befcaac6` | soc: telink: tlsr951x: set MAX_IRQ_PER_AGGREGATOR | 独立評価と一致。`plic_init()` がsource 32..63のenableと優先度を初期化していなかった点、ISRテーブルが64エントリ増える点も正しい。qemu_riscv32での記述は5.4節で再現した |
| `670a8934c` | drivers: gpio: b91: reject interrupts on ports without an ISR | 目的と挙動は一致。変更前の挙動の記述に不正確な点 (R-1) |
| `6b835c735` | drivers: gpio: b91: fix interrupts with multi-level IRQ numbers | 独立評価と一致 (`0x1a0b`、切り詰め、PLIC範囲外アクセス)。"still returned 0" は未確認 (R-2)。タイマoverlayへの言及はP-1と符合する |
| `dcbc61b92` | drivers: gpio: b91: do not raise an interrupt while configuring one | 独立評価と一致。要求式の説明はデータシートと合う。未確認の前提を明記している点は適切 |

4件とも、変更内容、理由、試験範囲、実機未検証であることを記載しており、
`AGENTS.md` のメッセージ様式 (プロンプトや作業経緯への言及なし) に適合する。

## 9. 検証の十分性とupstream要件

- **回帰テスト**: 追加なしで妥当。`contributor_expectations` が回帰テストを求めるのは
  ハードウェア非依存のバグ修正で、本件はSoC固有のKconfigとドライバの修正。
- **リリース文書**: 不要。新機能でもユーザー側の対応が必要な変更でもない。
- **API版数**: 対象外 (公開APIの変更なし)。
- **PR本文に書くべきこと** (`contributor_expectations` の "Explain what you tested"):
  ビルド、エミュレーション、実機の区別。実機未検証であること。`1befcaac6` がUARTと
  802.15.4にも効くこと。P-1とP-2の既存制約。U-1の前提と実機での確認方法。
- **検証の十分性**: 最初の3コミットは挙動がコードと生成物から決まり、ビルド、ELFの静的確認、
  実ELFのエミュレーションで十分に裏付けられる。`dcbc61b92` は公式資料と整合するが、
  最終確認は実機でしかできない。実機を持つレビューアへの確認依頼を勧める。

## 10. 残作業

1. (必須、提出者) 4コミットのAuthorを本人に直し、Signed-off-byを付ける (B-1)。
2. (推奨) PR本文に9章の項目を書く。
3. (任意) R-1、R-2のメッセージ修正、R-4の文書追記。
4. (任意、別PR) P-1のタイマ割り込み、P-2の両エッジ対応またはポーリング設定。
5. (推奨) 件名の接頭辞をファイル履歴の慣例と照合する。

## 11. 参照した一次資料

- Zephyrソース (対象リビジョン): `drivers/gpio/gpio_b91.c`,
  `drivers/interrupt_controller/intc_plic.c`, `Kconfig.multilevel`,
  `arch/common/multilevel_irq.c`, `arch/common/isr_tables.c`, `include/zephyr/sw_isr_table.h`,
  `include/zephyr/irq_multilevel.h`, `include/zephyr/drivers/gpio.h`,
  `scripts/build/gen_isr_tables.py`, `soc/common/riscv-privileged/soc_common_irq.c`,
  `soc/telink/tlsr/tlsr951x/*`, `dts/riscv/telink/telink_b91.dtsi`,
  `boards/telink/tlsr9518adk80d/*`, `dts/bindings/gpio/telink,b91-gpio.yaml`,
  `drivers/serial/uart_b91.c`, `drivers/ieee802154/ieee802154_b91.c`,
  `drivers/timer/riscv_machine_timer.c`, `drivers/input/input_gpio_keys.c`,
  `doc/contribute/*`, `doc/build/kconfig/setting.rst`, `AGENTS.md`, `MAINTAINERS.yml`。
- `hal_telink` `4226c7fc`: `tlsr9/drivers/B91/gpio.c`, `gpio.h`, `plic.h`,
  `reg_include/gpio_reg.h`, `reg_include/plic_reg.h`, `core.h`, `timer.c`。
- Telink公式SDK `telink-semi/tl_platform_sdk` (`16fc4fc8`): `chip/b91/drivers/gpio.c`
  (設定順序の注記)、`gpio.h`、`lib/include/plic.h`、`demo/vendor/GPIO_Demo/app.c`、
  リリースノート。
- Telink B91 Driver SDK ハンドブック、Telink Platform SDK Developer Handbook
  (`doc.telink-semi.cn`): GPIO章、Interrupt章。
- データシート DS-TLSR9517-E16 Ver 1.1.7: 9章 Interrupt System、10.1節 GPIO
  (割り込み要求式、PLIC source表)。TLSR9518のデータシートは取得できず、同じTLSR951x系の
  9517版を用いた。PLIC source番号とGPIOレジスタアドレスはHALと一致する。
- RISC-V PLIC Specification (Interrupt Gateways、Interrupt Completion)。
- AndesCore AX45MP リファレンスマニュアル (NCEPLIC100章。D25F専用の公開資料は見つからず)。
- Zephyr公式文書: `https://docs.zephyrproject.org/latest/contribute/contributor_expectations.html`
  (取得して確認)。

## 付録A. エミュレーションハーネス

再現用。`uv add unicorn pyelftools` の環境で、5.1節のビルド出力に対して実行する。
ビルド出力のパス (`S`) は環境に合わせて変更する。
UART0のディスパッチ確認は `e.forced_claim = 19; e.call("plic_irq_handler", plic)`、
P-1の確認は `0xe6000000` に4KBをマップして `e.call("sys_clock_driver_init")` を実行し、
前後の `mie` を読む形で、同じ `Emu` クラスを使って行った。

### `emu.py`

```python
"""Function-level emulation of the B91 Zephyr ELF (review-only harness).

Runs individual functions of the real zephyr.elf on Unicorn (RV32) with a
register model of the B91 GPIO interrupt block and of the PLIC. The model is
derived from the Telink HAL register definitions; the edge-latch behaviour is
an ASSUMPTION of this harness and is run in two variants (latch while masked
or not).
"""
import struct
import sys

from elftools.elf.elffile import ELFFile
from unicorn import (UC_ARCH_RISCV, UC_HOOK_CODE, UC_HOOK_MEM_UNMAPPED, UC_MODE_RISCV32, Uc,
                     UcError)
from unicorn import riscv_const as R

MMIO_BASE = 0x80140000
PLIC_BASE = 0xE4000000
SENTINEL = 0x60001000
CB_ADDR = 0x60000000
STACK_TOP = 0x70010000
SCRATCH = 0x71000000

NAMES = {0x352: "irq_risc_mask", 0x353: "irq_ctrl", 0x358: "irq_clr"}
for _p, _n in enumerate("ABCDE"):
    for _o, _r in enumerate(("in", "ie", "oen", "out", "pol", "ds", "gpio", "irq_en")):
        NAMES[0x300 + 8 * _p + _o] = f"P{_n}.{_r}"
    NAMES[0x338 + _p] = f"P{_n}.risc0_en"
    NAMES[0x340 + _p] = f"P{_n}.risc1_en"


class Emu:
    def __init__(self, elf_path, latch_when_masked=True, quiet=False):
        self.quiet = quiet
        self.latch_when_masked = latch_when_masked
        self.f = open(elf_path, "rb")
        self.elf = ELFFile(self.f)
        self.syms = {}
        for s in self.elf.get_section_by_name(".symtab").iter_symbols():
            if s.name:
                self.syms[s.name] = (s["st_value"], s["st_size"])
        self.addr2name = {v[0]: k for k, v in self.syms.items() if v[1] > 0}
        uc = self.uc = Uc(UC_ARCH_RISCV, UC_MODE_RISCV32)
        uc.mem_map(0x00000000, 0x20000)       # RAM_ILM
        uc.mem_map(0x00080000, 0x20000)       # RAM (DLM)
        uc.mem_map(0x20000000, 0x100000)      # flash
        uc.mem_map(0x60000000, 0x2000)        # callback + sentinel
        uc.mem_map(0x70000000, 0x10000)       # stack
        uc.mem_map(SCRATCH, 0x1000)           # scratch objects
        uc.mem_write(CB_ADDR, struct.pack("<I", 0x00008067))  # ret
        uc.mem_write(SENTINEL, struct.pack("<I", 0x00008067))
        for seg in self.elf.iter_segments():
            if seg["p_type"] == "PT_LOAD" and seg["p_filesz"] > 0:
                uc.mem_write(seg["p_vaddr"], seg.data())
        uc.mmio_map(MMIO_BASE, 0x1000, self._gpio_rd, None, self._gpio_wr, None)
        uc.mmio_map(PLIC_BASE, 0x400000, self._plic_rd, None, self._plic_wr, None)
        uc.hook_add(UC_HOOK_MEM_UNMAPPED, self._unmapped)
        uc.hook_add(UC_HOOK_CODE, self._code, begin=CB_ADDR, end=CB_ADDR + 3)
        self.traps = {}
        for name in ("z_irq_spurious", "z_riscv_fatal_error", "assert_post_action",
                     "z_fatal_error"):
            if name in self.syms:
                a = self.syms[name][0]
                self.traps[a] = name
                uc.hook_add(UC_HOOK_CODE, self._code, begin=a, end=a + 1)
        self.trace = []
        self.events = []
        # GPIO block state
        self.reg = bytearray(0x1000)
        self.inp = [0] * 5
        self.latched = [0, 0, 0]
        self.prev_sig = [0, 0, 0]
        # PLIC state
        self.plic_prio = [0] * 64
        self.plic_en = [0, 0, 0, 0]
        self.plic_thr = 0
        self.claimed = None
        self.forced_claim = None
        self.pending_log = []

    # ---- hardware model -------------------------------------------------
    def _sig(self, s):
        v = 0
        for p in range(5):
            base = 0x300 + 8 * p
            en = self.reg[(base + 7) if s == 0 else ((0x338 if s == 1 else 0x340) + p)]
            v |= en & (self.inp[p] ^ self.reg[base + 4])
        return 1 if v else 0

    def _update(self):
        mask = self.reg[0x352]
        for s in range(3):
            sig = self._sig(s)
            masked = not (mask >> s) & 1
            if sig and not self.prev_sig[s]:
                if self.latch_when_masked or not masked:
                    self.latched[s] = 1
            self.prev_sig[s] = sig

    def set_input(self, port, value):
        self.inp[port] = value & 0xFF
        self._update()

    def gpio_pending(self, s):
        mask = self.reg[0x352]
        lvl = (mask >> (4 + s)) & 1
        st = self._sig(s) if lvl else self.latched[s]
        if s == 0 and not (self.reg[0x353] & 0x08):
            return 0
        return 1 if (st and (mask >> s) & 1) else 0

    def plic_pending_src(self):
        best = None
        for s in range(3):
            src = 25 + s
            if self.gpio_pending(s) and (self.plic_en[src >> 5] >> (src & 31)) & 1 \
                    and self.plic_prio[src] > self.plic_thr:
                if best is None or self.plic_prio[src] > self.plic_prio[best]:
                    best = src
        return best

    def _gpio_rd(self, uc, off, size, ud):
        val = 0
        for i in range(size):
            o = off + i
            b = self.reg[o]
            if 0x300 <= o < 0x328 and (o & 7) == 0:
                b = self.inp[(o - 0x300) >> 3]
            val |= b << (8 * i)
        self.trace.append(("R", MMIO_BASE + off, size, val))
        return val

    def _gpio_wr(self, uc, off, size, val, ud):
        self.trace.append(("W", MMIO_BASE + off, size, val))
        for i in range(size):
            o = off + i
            b = (val >> (8 * i)) & 0xFF
            if o == 0x358:
                for s in range(3):
                    if (b >> s) & 1:
                        self.latched[s] = 0
                continue
            self.reg[o] = b
        self._update()
        src = self.plic_pending_src()
        if src is not None:
            self.pending_log.append((len(self.trace) - 1, src))

    def _plic_rd(self, uc, off, size, ud):
        if off < 0x100:
            val = self.plic_prio[off >> 2]
        elif 0x2000 <= off < 0x2010:
            val = self.plic_en[(off - 0x2000) >> 2]
        elif off == 0x200000:
            val = self.plic_thr
        elif off == 0x200004:
            val = self.forced_claim if self.forced_claim is not None else \
                (self.plic_pending_src() or 0)
            self.forced_claim = None
            self.claimed = val
        else:
            val = 0
            self.events.append(f"PLIC read of unmodelled offset {off:#x}")
        self.trace.append(("R", PLIC_BASE + off, size, val))
        return val

    def _plic_wr(self, uc, off, size, val, ud):
        self.trace.append(("W", PLIC_BASE + off, size, val))
        if off < 0x100:
            self.plic_prio[off >> 2] = val
        elif 0x2000 <= off < 0x2010:
            self.plic_en[(off - 0x2000) >> 2] = val
        elif off == 0x200000:
            self.plic_thr = val
        elif off == 0x200004:
            self.events.append(f"PLIC complete {val}")
        else:
            self.events.append(f"PLIC write of unmodelled offset {off:#x} val {val:#x}")

    def _unmapped(self, uc, access, addr, size, value, ud):
        pc = uc.reg_read(R.UC_RISCV_REG_PC)
        self.events.append(f"UNMAPPED access type={access} addr={addr:#010x} size={size} "
                           f"value={value:#x} pc={pc:#x}")
        return False

    def _code(self, uc, addr, size, ud):
        if addr == CB_ADDR:
            a = [uc.reg_read(r) for r in (R.UC_RISCV_REG_A0, R.UC_RISCV_REG_A1,
                                          R.UC_RISCV_REG_A2)]
            self.events.append(f"CALLBACK port_dev={a[0]:#x} cb={a[1]:#x} pins={a[2]:#04x}")
        elif addr in self.traps:
            self.events.append(f"TRAP {self.traps[addr]}")
            uc.emu_stop()

    # ---- helpers ---------------------------------------------------------
    def sym(self, name):
        return self.syms[name][0]

    def rd32(self, addr):
        return struct.unpack("<I", self.uc.mem_read(addr, 4))[0]

    def device_by_config(self, cfg_sym):
        cfg = self.sym(cfg_sym)
        for n, (a, sz) in self.syms.items():
            if n.startswith("__device_dts_ord_") and self.rd32(a + 4) == cfg:
                return a
        raise KeyError(cfg_sym)

    def gpio_dev(self, base):
        for n, (a, sz) in self.syms.items():
            if n.startswith("gpio_b91_config_"):
                if self.rd32(a + 4) == base:
                    return self.device_by_config(n), n
        raise KeyError(hex(base))

    def call(self, func, *args, max_insn=200000):
        uc = self.uc
        addr = self.sym(func) if isinstance(func, str) else func
        regs = (R.UC_RISCV_REG_A0, R.UC_RISCV_REG_A1, R.UC_RISCV_REG_A2, R.UC_RISCV_REG_A3)
        for r, v in zip(regs, args):
            uc.reg_write(r, v & 0xFFFFFFFF)
        uc.reg_write(R.UC_RISCV_REG_RA, SENTINEL)
        uc.reg_write(R.UC_RISCV_REG_SP, STACK_TOP - 0x100)
        uc.reg_write(R.UC_RISCV_REG_GP, self.sym("__global_pointer$"))
        self.trace = []
        self.events = []
        self.pending_log = []
        try:
            uc.emu_start(addr, SENTINEL, count=max_insn)
        except UcError as e:
            self.events.append(f"EMU ERROR {e} pc={uc.reg_read(R.UC_RISCV_REG_PC):#x}")
        pc = uc.reg_read(R.UC_RISCV_REG_PC)
        ret = uc.reg_read(R.UC_RISCV_REG_A0)
        done = pc == SENTINEL
        if not done and not any(e.startswith(("TRAP", "EMU ERROR", "UNMAPPED"))
                                for e in self.events):
            self.events.append(f"NOT RETURNED pc={pc:#x} ({self.addr2name.get(pc, '?')})")
        return (ret - (1 << 32) if ret & 0x80000000 else ret), done

    def fmt_trace(self):
        out = []
        for rw, addr, size, val in self.trace:
            if MMIO_BASE <= addr < MMIO_BASE + 0x1000:
                name = NAMES.get(addr - MMIO_BASE, "?")
            else:
                off = addr - PLIC_BASE
                if off < 0x100:
                    name = f"PLIC.prio[{off >> 2}]"
                elif 0x2000 <= off < 0x2010:
                    name = f"PLIC.enable[{(off - 0x2000) >> 2}]"
                elif off == 0x200000:
                    name = "PLIC.threshold"
                elif off == 0x200004:
                    name = "PLIC.claim/complete"
                else:
                    name = "PLIC.?"
            out.append(f"    {rw} {addr:#010x} {name:<20} = {val:#x}")
        return "\n".join(out)

    def add_callback(self, dev, pins, slot=0):
        cb = SCRATCH + 0x20 * slot
        self.uc.mem_write(cb, struct.pack("<III", 0, CB_ADDR, pins))
        return self.call("gpio_b91_manage_callback", dev, cb, 1)


GPIO_INT_MODE_DISABLED = 1 << 21
GPIO_INT_MODE_LEVEL = 1 << 22
GPIO_INT_MODE_EDGE = (1 << 22) | (1 << 24)
GPIO_INT_TRIG_LOW = 1 << 25
GPIO_INT_TRIG_HIGH = 1 << 26
GPIO_INT_TRIG_BOTH = GPIO_INT_TRIG_LOW | GPIO_INT_TRIG_HIGH

if __name__ == "__main__":
    print("module only")
```

### `t_basic.py`

```python
"""Scenario set 1: register sequence and dispatch chain, per revision."""
import sys
sys.path.insert(0, sys.path[0])
from emu import *

S = "/tmp/claude-0/s/257049768627/scratchpad/build"
GPIOB, GPIOC = 0x80140308, 0x80140310


def run(rev):
    print(f"\n################ {rev}")
    e = Emu(f"{S}/{rev}-button/zephyr/zephyr.elf")
    devc, cfgc = e.gpio_dev(GPIOC)
    devb, cfgb = e.gpio_dev(GPIOB)
    plic = e.device_by_config("plic_config_0")
    print(f"gpioc dev={devc:#x} ({cfgc}) gpiob dev={devb:#x} ({cfgb}) plic dev={plic:#x}")

    print("-- T1: gpioc pin 2, EDGE rising, input low (PC2 idle with pull-down)")
    e.set_input(2, 0x00)
    ret, done = e.call("gpio_b91_pin_interrupt_configure", devc, 2, GPIO_INT_MODE_EDGE,
                       GPIO_INT_TRIG_HIGH)
    print(f"  ret={ret} returned={done} events={e.events}")
    print(e.fmt_trace())
    print(f"  model: mask={e.reg[0x352]:#04x} ctrl={e.reg[0x353]:#04x} PC.pol={e.reg[0x314]:#04x} "
          f"PC.irq_en={e.reg[0x317]:#04x} plic_en={[hex(x) for x in e.plic_en[:2]]} "
          f"prio25={e.plic_prio[25]} pending_src={e.plic_pending_src()}")

    print("-- T2: callback registration, then rising edge on PC2 and PLIC dispatch")
    r, d = e.add_callback(devc, 1 << 2)
    print(f"  manage_callback ret={r} returned={d} events={e.events}")
    e.set_input(2, 0x04)
    print(f"  after edge: gpio latched={e.latched} pending_src(model)={e.plic_pending_src()}")
    # Dispatch through the real PLIC handler; force the claim to 25 so that the
    # dispatch chain is exercised even where the driver failed to arm the source.
    e.forced_claim = 25
    ret, done = e.call("plic_irq_handler", plic)
    print(f"  plic_irq_handler(claim=25): returned={done} events={e.events}")
    print(e.fmt_trace())

    print("-- T3: gpiob (3 interrupts in dts, no ISR connected) pin 3, EDGE rising")
    e2 = Emu(f"{S}/{rev}-button/zephyr/zephyr.elf")
    devb, _ = e2.gpio_dev(GPIOB)
    ret, done = e2.call("gpio_b91_pin_interrupt_configure", devb, 3, GPIO_INT_MODE_EDGE,
                        GPIO_INT_TRIG_HIGH)
    print(f"  ret={ret} returned={done} events={e2.events}")
    print(e2.fmt_trace())
    print("-- T4: gpiob pin 3, DISABLED")
    ret, done = e2.call("gpio_b91_pin_interrupt_configure", devb, 3, GPIO_INT_MODE_DISABLED, 0)
    print(f"  ret={ret} returned={done} events={e2.events}")
    print(e2.fmt_trace())
    print("-- T5: gpioc pin 2, EDGE both / LEVEL both / unknown mode / DISABLED")
    devc, _ = e2.gpio_dev(GPIOC)
    for nm, mode, trig in (("EDGE both", GPIO_INT_MODE_EDGE, GPIO_INT_TRIG_BOTH),
                           ("LEVEL none", GPIO_INT_MODE_LEVEL, 0),
                           ("DISABLED", GPIO_INT_MODE_DISABLED, 0)):
        ret, done = e2.call("gpio_b91_pin_interrupt_configure", devc, 2, mode, trig)
        print(f"  {nm}: ret={ret} returned={done} events={e2.events} "
              f"writes={[(hex(a), hex(v)) for rw, a, s, v in e2.trace if rw == 'W']}")


for rev in sys.argv[1:]:
    run(rev)
```

### `t_edges.py`

```python
"""Scenario set 2: spurious/legit interrupt behaviour of the configure sequence.

Model-based: the edge latch semantics are an assumption (see emu.py); both
variants (latch while masked / no latch while masked) are run.
"""
import sys
from emu import *

S = "/tmp/claude-0/s/257049768627/scratchpad/build"
GPIOC = 0x80140310
PC = 2
RISING = (GPIO_INT_MODE_EDGE, GPIO_INT_TRIG_HIGH)
FALLING = (GPIO_INT_MODE_EDGE, GPIO_INT_TRIG_LOW)
HIGH = (GPIO_INT_MODE_LEVEL, GPIO_INT_TRIG_HIGH)
LOW = (GPIO_INT_MODE_LEVEL, GPIO_INT_TRIG_LOW)


def cfg(e, dev, pin, mt):
    ret, done = e.call("gpio_b91_pin_interrupt_configure", dev, pin, mt[0], mt[1])
    assert done and ret == 0, (ret, done, e.events)
    during = sorted({src for _, src in e.pending_log})
    return during, e.plic_pending_src()


def scen(rev, lwm):
    res = {}

    def mk():
        e = Emu(f"{S}/{rev}-button/zephyr/zephyr.elf", latch_when_masked=lwm)
        dev, _ = e.gpio_dev(GPIOC)
        return e, dev

    e, dev = mk(); e.set_input(PC, 0x04)
    res["A rising, input already high"] = cfg(e, dev, 2, RISING)
    e, dev = mk(); e.set_input(PC, 0x00)
    res["B falling, input already low"] = cfg(e, dev, 2, FALLING)
    e, dev = mk(); e.set_input(PC, 0x00); cfg(e, dev, 2, RISING)
    res["C reconfig rising->falling, input low"] = cfg(e, dev, 2, FALLING)
    e, dev = mk(); e.set_input(PC, 0x04); cfg(e, dev, 2, FALLING)
    res["D reconfig falling->rising, input high"] = cfg(e, dev, 2, RISING)
    e, dev = mk(); e.set_input(PC, 0x00); cfg(e, dev, 2, RISING)
    res["E reconfig rising->falling, input high"] = (lambda: (e.set_input(PC, 0x04), e.call(
        "gpio_b91_irq_handler", dev), e.set_input(PC, 0x04), cfg(e, dev, 2, FALLING))[-1])()
    e, dev = mk(); e.set_input(PC, 0x04)
    res["F level high, input high (legit pending expected)"] = cfg(e, dev, 2, HIGH)
    e, dev = mk(); e.set_input(PC, 0x00)
    res["G level high, input low"] = cfg(e, dev, 2, HIGH)
    e, dev = mk(); e.set_input(PC, 0x00); cfg(e, dev, 2, RISING)
    e.set_input(PC, 0x04)
    res["H rising, real edge after config (legit pending expected)"] = ([], e.plic_pending_src())
    e, dev = mk(); e.set_input(PC, 0x04); cfg(e, dev, 2, FALLING)
    e.set_input(PC, 0x00)
    res["I falling, real edge after config (legit pending expected)"] = ([], e.plic_pending_src())
    # disable then stale edge
    e, dev = mk(); e.set_input(PC, 0x00); cfg(e, dev, 2, RISING)
    r, d = e.call("gpio_b91_pin_interrupt_configure", dev, 2, GPIO_INT_MODE_DISABLED, 0)
    e.set_input(PC, 0x04)
    res["J rising, disabled, then edge (no pending expected)"] = ([], e.plic_pending_src())
    e.set_input(PC, 0x00)
    res["K re-enable rising after disable, input low"] = cfg(e, dev, 2, RISING)
    return res


for rev in sys.argv[1:]:
    for lwm in (True, False):
        print(f"\n== {rev}  model: latch_when_masked={lwm}")
        print(f"   {'scenario':<58} {'pending during cfg':<20} pending after cfg")
        for k, (during, after) in scen(rev, lwm).items():
            print(f"   {k:<58} {str(during):<20} {after}")
```

### `t_three.py`

```python
"""Scenario set 3: three ports on three sources (documented maximum), and a port with 2 irqs."""
import sys
from emu import *

S = "/tmp/claude-0/s/257049768627/scratchpad/build"
PORTS = {"A": (0x80140300, 0, 26), "C": (0x80140310, 2, 25), "E": (0x80140320, 4, 27)}


def three(build):
    print(f"\n################ {build}")
    e = Emu(f"{S}/{build}/zephyr/zephyr.elf")
    plic = e.device_by_config("plic_config_0")
    devs = {}
    for i, (nm, (base, port, src)) in enumerate(PORTS.items()):
        dev, cfgname = e.gpio_dev(base)
        devs[nm] = dev
        a = e.sym(cfgname)
        raw = bytes(e.uc.mem_read(a, 20))
        print(f"P{nm}: dev={dev:#x} cfg={raw.hex()}")
        r, d = e.add_callback(dev, 0xFF, slot=i)
        assert d and r == 0
        ret, done = e.call("gpio_b91_pin_interrupt_configure", dev, 1 + i, GPIO_INT_MODE_EDGE,
                           GPIO_INT_TRIG_HIGH)
        print(f"  configure pin {1 + i} rising: ret={ret} returned={done} events={e.events}")
        print(e.fmt_trace())
    print(f"  model: mask={e.reg[0x352]:#04x} ctrl={e.reg[0x353]:#04x} plic_en={e.plic_en[0]:#x} "
          f"prio25..27={e.plic_prio[25:28]} pending={e.plic_pending_src()}")
    for i, (nm, (base, port, src)) in enumerate(PORTS.items()):
        e.set_input(port, 1 << (1 + i))
        got = e.plic_pending_src()
        ret, done = e.call("plic_irq_handler", plic)
        print(f"P{nm}: edge on pin {1 + i}: model pending src={got} (expect {src}); "
              f"dispatch returned={done} events={e.events}; pending after={e.plic_pending_src()}")
    # simultaneous: all three inputs toggled low then high again
    for nm, (base, port, src) in PORTS.items():
        e.set_input(port, 0)
    for i, (nm, (base, port, src)) in enumerate(PORTS.items()):
        e.set_input(port, 1 << (1 + i))
    order = []
    for _ in range(4):
        src = e.plic_pending_src()
        if src is None:
            break
        ret, done = e.call("plic_irq_handler", plic)
        order.append((src, [x for x in e.events if x.startswith("CALLBACK")]))
    print("simultaneous edges, dispatch order (priority 27>25=26 per overlay):")
    for o in order:
        print("   ", o)


def two(build):
    print(f"\n################ {build}: port A with 2 interrupts entries")
    e = Emu(f"{S}/{build}/zephyr/zephyr.elf")
    dev, cfgname = e.gpio_dev(0x80140300)
    print(f"PA cfg={bytes(e.uc.mem_read(e.sym(cfgname), 20)).hex()}")
    for nm, mode, trig in (("EDGE rising", GPIO_INT_MODE_EDGE, GPIO_INT_TRIG_HIGH),
                           ("LEVEL low", GPIO_INT_MODE_LEVEL, GPIO_INT_TRIG_LOW),
                           ("DISABLED", GPIO_INT_MODE_DISABLED, 0)):
        ret, done = e.call("gpio_b91_pin_interrupt_configure", dev, 0, mode, trig)
        print(f"  {nm}: ret={ret} returned={done} events={e.events} "
              f"writes={[(hex(a), hex(v)) for rw, a, s, v in e.trace if rw == 'W']}")


three("head-three")
three("head-assert")
two("head-two")
```

