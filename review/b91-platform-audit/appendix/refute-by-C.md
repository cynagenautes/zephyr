> 付録: 反証ラウンドの記録 (担当C)。R6=F-04、R7=F-05、R8=F-06、R9=F-07 (非公開扱いのため本文を除いた)。

# 反証ラウンド(エージェントC担当分): R6〜R9

- 対象ツリー: `/root/zephyrproject/zephyr` HEAD `25a3404639c`(読み取りのみ)、HAL `4226c7f`
- 方針: 各指摘について「誤りである/重大度が過大/前提が成り立たない」根拠を探した。追認目的ではない。
- 追加ビルド: **2構成**(qemu_riscv32 の対照ペア、R6用)。QEMU実行2回。B91向けの追加ビルドはなし。
- 確認種別: [静的] ソース読解、[生成物] 既存ELF/`.config`の独自再確認、[実行] QEMU対照実行。
- 新規証拠: `/home/user/wt/agentC/evidence/ctl-{zero,default}-{config,run}.txt`、`build-ctl-*.log`

## 判定一覧

| ID | 判定 | 要点 |
|---|---|---|
| R6 PLIC `nr_irqs`=0 | **反証不成立(維持)** | B91で値を設定する経路は無い。QEMU対照実行で、同じ共通コードが `MAX_IRQ_PER_AGGREGATOR=0` のとき最初のPLIC割り込みで致命的エラー・停止することを確認。発生条件の記述だけ精密化を推奨 |
| R7 B-GPIO-1 | **反証不成立(維持)** | 切り詰め・比較不成立・範囲外アドレスを hello ELF で独自に再確認。PLIC側に範囲チェックなし。フォルト有無のみHW依存 |
| R8 B-I2C-1 | **反証不成立(維持)** | ドライバ・HALのどこにもシフトは無く、HALの文書とコードは一貫して8bit形式。回避策(DTにシフト済みアドレス)がある点は影響記述に追記を推奨 |
| R9 B-ENT-1 (F-07) | 反証不成立(維持)、影響記述は一部修正 | (非公開扱い) |

---

## R6 [Critical案] PLIC の `nr_irqs` が 0

**判定: 反証不成立(指摘は維持)。**

### 試した反証と結果

1. **B91のどこかで `MAX_IRQ_PER_AGGREGATOR` が設定される経路はないか** → 無い。
   - 定義は `drivers/interrupt_controller/Kconfig.multilevel:30-32`(`default 0`)、`MAX_IRQ_PER_2ND_LEVEL_AGGREGATOR` は `:66-68` でそれを既定に取る。`soc/telink`・`boards/telink` に設定は無い(`git grep`)。
   - [生成物] 自分の10構成(OT NCP/RCP、echo_server/client、build_all、adc/spi/gpioテスト)すべての `.config` が `CONFIG_MAX_IRQ_PER_AGGREGATOR=0` / `CONFIG_MAX_IRQ_PER_2ND_LEVEL_AGGREGATOR=0`(`agentC/evidence/dotconfig-*.txt`)。hello_world も同じ。
2. **`plic_config` の実値とハンドラ** → 指摘どおり。
   - [生成物] hello ELF の `plic_config_0`(0x20003f88): `... 03000000 3f000000 00000000 0b000000`。max_prio=3、riscv_ndev=0x3f、**nr_irqs=0**、irq=0x0b。
   - [生成物] `plic_irq_handler`: claim値が0なら return、非0なら `save_irq`/`save_dev` 保存直後に無条件 `jal z_irq_spurious`(0x20000c7e)。比較命令が残っておらず、コンパイラが `local_irq >= 0` を常に真と畳み込んでいる。
3. **`z_irq_spurious` は致命的でない(戻る/ログのみ)可能性** → 無い。
   - [生成物] `z_irq_spurious` は `z_riscv_log_saved_info` の後 `z_riscv_fatal_error(1, NULL)` を呼ぶ(reason 1 = `K_ERR_SPURIOUS_IRQ`)。既定の `k_sys_fatal_error_handler`(`kernel/fatal.c`)は `arch_system_halt()`。`CONFIG_RESET_ON_FATAL_ERROR` は未設定。
4. **当該チェックに到達しない経路** → 無い。`intc_plic.c:587` の `local_irq == 0` 以外は必ず `:609` に来る。
5. **初期化順でPLICのイネーブルが消され、割り込みが届かない可能性** → 無い。
   - `plic_init` は先頭1ワード(ソース0-31)のイネーブルをクリアするが、`CONFIG_INTC_INIT_PRIORITY=40` < `CONFIG_SERIAL_INIT_PRIORITY=50` でPLICが先。UART(19)はその後に有効化される。無線(15)・GPIO(25)は実行時に有効化。
   - 優先度はドライバが `riscv_plic_set_priority()` で1以上を書き、閾値は0なので、割り込みは配送される。
6. **0が「上限なし」を意味する設計の可能性** → 無い。
   - `arch/common/multilevel_irq.c:17-19` は窓サイズ0を「同一レベルの全アグリゲータが同じスロットを共有」として1個構成では許容している。つまり0は `_sw_isr_table` の配置としては合法だが、`intc_plic.c:960-962` の `MIN(ndev+1, 0)` には特例が無い。
7. **対照実行で共通コードの挙動を確かめる** [実行]
   - `qemu_riscv32` + `samples/subsys/shell/shell_module`。違いは `-DCONFIG_MAX_IRQ_PER_AGGREGATOR=0` の有無だけ。
   - 0の場合: 起動直後に `Spurious interrupt detected! cause: 11` → `intc_plic: PLIC interrupt line causing the IRQ: 10` → `>>> ZEPHYR FATAL ERROR 1: Unhandled interrupt on CPU 0` → `Current thread: shell_uart` → `Halting system`。
   - 既定(1024)の場合: プロンプトが出て `kernel version` に `Zephyr version 4.5.99` と応答。
   - これはB91ではなく同じPLICドライバの対照構成での確認。B91側は上記1〜2の生成物で値とコード形を確認している。

### 修正を推奨する記述

- **発生条件**: 「PLIC経由の割り込みが1回でも入ると」は正しいが、ボード既定の `CONFIG_UART_INTERRUPT_DRIVEN=y` だけでは発生しない。`uart_b91` は `uart_irq_rx_enable()`/`uart_irq_tx_enable()` が呼ばれるまでUART側の割り込みマスクを開かない(`uart_b91.c` の irq_*_enable のみが `ctrl0`/`ctrl3` を触る)。hello_world のようなポーリング出力だけのアプリは該当しない。シェル、コンソール入力、OTコプロセッサのUART、802.15.4、GPIO割り込みが該当する。UARTのマスクがリセット時に0であることはHW依存の仮定。
- **分類**: B91の追従漏れで妥当。ただし共通側が任意だったKconfigを実質必須にし、既定0のままビルドアサートも無い点は「Zephyr共通実装の問題」の側面がある(efinix sapphire も未設定)。併記を推奨。
- **他の指摘との関係**: HEADではこの不具合が先に発動するため、無線ドライバの実行時の指摘(agentC の C-RF-1〜8)やGPIO割り込みはB91上で観測できない。修正順はR6が先。

### 残るハードウェア依存の不確実性

- B91のPLICが実際に claim で非0のIDを返すこと(通常のPLIC動作)。UARTの割り込みマスクのリセット値。

---

## R7 [High案] B-GPIO-1: IRQ番号の8bit切り詰め

**判定: 反証不成立(指摘は維持)。**

### 試した反証と結果

1. **`DT_INST_IRQN` が生値になる構成** → 無い。PLICが `MULTI_LEVEL_INTERRUPTS` を常にselectする。[生成物] hello ELF の `gpio_b91_config_{0,1}` は `irq_num = 0x00001a0b`(gpiob 0x80140308、gpioc 0x80140310 の両方)。
2. **切り詰め後の値でも動く経路** → 無い。[生成物] `gpio_b91_irq_set` は `lw a7,8(a5)` → `zext.b a6,a7`(=0x0b)を 25/26/27 と比較。どれにも一致しない。`gpio_b91_irq_status_clr()`(`gpio_b91.c:146-159`)も同じ比較で、status=0 を書くだけになる。
3. **PLIC側の範囲チェック** → 無い。`riscv_plic_irq_enable()`/`riscv_plic_set_priority()`(`intc_plic.c:323-333, 408-421`)に `nr_irqs` 検査もアサートも無い(検査があるのは `riscv_plic_irq_set_affinity()` だけ)。
4. **アドレス計算の再確認** [生成物]
   - `plic_irq_enable_set_state`: `srli s0,a0,8; zext.b; addi s0,s0,-1` → 0x0b では 0xFFFFFFFF。`srli a5,s0,5; slli a5,a5,2` を `get_context_en_addr()` の戻り値(0xe4002000)に加算 → **0x04001FFC** を `lw`/`sw`(bit31をセット)。
   - `riscv_plic_set_priority`: `lui a5,0xe4000; addi a5,a5,-4` → **0xE3FFFFFC** に優先度を書く。
   - 指摘の値と一致。
5. **gpioc以外のポート** → gpiob も同じ `irq_num`(dtsi既定の3本のうち先頭の25)。A/D/Eは既定で無効だがコードは共通。
6. **v3.5.0との比較の誤り** → 誤りではない。5b9f82668b4 の差分は構造体メンバを `uint8_t` → `uint32_t` にしただけで、ローカル変数は `uint8_t` のまま。v3.5.0 の `riscv_plic_irq_enable(irq)` は `en += irq >> 5` でローカル番号前提なので、0x0b はソース11の有効化になる。

### 重大度について

- 「GPIO割り込みが機能しない」は確定。ボードdocが button サンプルを案内しており、正常な利用条件に当たる。Highは妥当。
- 0x04001FFC はHALのメモリマップ記述(`sys.h:98-101`: IRAM 0x0-0x1FFFF、DRAM 0x80000-0x9FFFF、バス側 0xc0000000/0xc0200000)のどこにも入らない。アクセスフォルトになれば呼び出し時点で停止しCritical相当だが、判断材料が無い。
- R6があるため、本件だけ直しても最初のGPIO割り込みで停止する。

### 残るハードウェア依存の不確実性

- 範囲外アドレス 0x04001FFC(読み書き)、0xE3FFFFFC(書き込み)へのアクセス結果。

---

## R8 [High案] B-I2C-1: 7bitアドレスを未シフトでHALへ渡す

**判定: 反証不成立(指摘は維持)。**

### 試した反証と結果

1. **ドライバの別箇所でシフトしていないか** → していない。`drivers/i2c/i2c_b91.c` に `<<`/`>>` は1つも無い。`:104,106` で `addr` をそのまま渡す。
2. **HALがシフトする根拠** → 無い。逆の根拠だけがある。
   - `i2c.c:215` `reg_i2c_data_buf(0) = id & (~FLD_I2C_WRITE_READ_BIT)`、`:257` `id | FLD_I2C_WRITE_READ_BIT`。bit0をR/Wとして上書きするだけ。
   - `i2c.c:354, 378` の別系統の関数も `reg_i2c_id = id & ~BIT(0)` / `id | BIT(0)` で同じ扱い。
   - `i2c_reg.h:49-56`: 「BIT[0] write/read、BIT[7:1] ID」。
   - `i2c.c:192-194`(`i2c_slave_init`): 「id は write/read ビットを含む。ID|0x01 が read、ID&0xfe が write」。
   - 各関数コメントの例「kite slave ID=0x5c、eagle slave ID=0x5a」は偶数で、8bit形式の書き方。
   - [生成物] agentB の `i2c_master_write` 逆アセンブル: `andi a0,a0,254` → `sb a0,648(a5)`(0x80140288 = data_buf0)→ `sct1 = 0x12`(START+ADDRサイクル)。シフト命令は無い。
3. **`FLD_I2C_LS_ADDR` サイクルがハードウェア側でシフトする可能性** → 否定はできないが、根拠も無い。`i2c_reg.h:105-126` は BIT[1] を「launch i2c address cycle」とだけ説明する。HALがバッファに入れる前にbit0をR/Wで上書きしていることから、バッファの1バイトがそのまま送出される前提でHALが書かれていると読むのが自然。
4. **HALの履歴で後からシフトが入った/消えた可能性** → `i2c.c` を変更したのは初版 ffcfd62 と 95431ef のみ。v3.5.0指定の 38573af と HEAD指定の 4226c7f で同一。
5. **in-treeのoverlayやテストが8bit形式を前提にしている可能性** → B91向けのI2Cテスト・サンプルoverlayは存在しない。ボードdtsの `&i2c` に子ノードは無い。
6. **導入コミットやdocの記述** → fde0b96bb75 のメッセージは「I2C driver basic support」のみ。ボードdocにアドレス形式の注記は無い。
7. **Zephyr側の慣例** → `i2c_bitbang.c:241` は `target_address << 1`。Zephyrの `addr` は右詰め7bit。

### 修正を推奨する記述

- 「I2Cバスが実質的に使えない」はやや強い。DTの `reg` や `i2c_transfer()` の引数に `(7bitアドレス << 1)` を与えれば、このドライバでも目的のデバイスに届く(`addr` は `uint16_t`、HAL引数は `unsigned char`)。ただしZephyrの慣例に反し、in-treeのセンサドライバや `i2c scan`(0x00-0x7F)は正しく動かない。「標準の7bitアドレス指定では別アドレスにアクセスする」と書くのが正確。Highは維持でよい。

### 残るハードウェア依存の不確実性

- data_buf0 に書いたバイトがアドレスサイクルでそのまま8bit送出されること(HALの実装とコメントからの推定)。実機の波形確認が必要。

---

## R9 [High案・セキュリティ] B-ENT-1 (F-07)

(この節は非公開扱い。findings.md の F-07 を参照。判定は「反証不成立 (事実関係は維持)、影響の表現と重大度の軸を修正」。)

## 使用した検証予算(このラウンド)

| # | 構成 | 引数 | 結果 |
|---|---|---|---|
| 11 | `qemu_riscv32` + `zephyr/samples/subsys/shell/shell_module` | `-DCONFIG_MAX_IRQ_PER_AGGREGATOR=0` | ビルド成功。QEMU実行で起動直後に FATAL ERROR 1、Halting system |
| 12 | 同上 | なし(既定1024) | ビルド成功。QEMU実行でシェル応答あり |

- QEMUは `/root/zephyr-sdk-1.0.1/hosttools/.../qemu-system-riscv32`(10.0.2)。各15秒の `timeout` 付きで実行し、標準入力から `kernel version` を送った。
- エージェントCの累計: **12 / 12 ビルド構成**、QEMU実行2回、ホスト単体実行1回。ビルドディレクトリは削除済み。

## 制約に関する申告

- 禁止資料の参照: なし。Web検索・取得なし。`/home/user/zephyr` は未参照。
- 参照した他エージェントの資料: `main-soc.md`(F-C)、`agentA-api-migration.md`(2.1、2.2)、`agentB-drivers.md`(指定行)、`/home/user/wt/agentB/evidence/` の一部、`/home/user/wt/evidence/target_hello.config`、`/home/user/wt/builds/hello`。
- `/root/zephyrproject` 配下は未変更。
