> 付録: 反証ラウンドの記録 (担当B)。R1=F-01、R2=F-02、R3=F-03、R4=F-08、R5=F-09。

# 反証ラウンド結果 (担当: エージェントB)

- 対象: R1〜R5 (メインセッションとエージェントCの Critical / High 候補)。いずれも私が調査を担当していない指摘。
- 方針: 追認ではなく、「誤り」「重大度過大」「前提不成立」を示す根拠を探した。各指摘 1 回。
- 制約: `/root/zephyrproject` は読み取りのみ、HEAD (25a3404639c) の祖先のみ参照、禁止資料は不参照。OpenThread は west.yml 指定の 123c5b2 とその祖先のみ参照。
- 追加ビルド: **1 構成** (許容 4)。`tests/drivers/build_all/ieee802154` を tlsr9518adk80d 向けにビルド (成功、ビルドのみ)。ビルドディレクトリは削除済み。
- 証拠: `/home/user/wt/agentB/evidence/` の `refute-r1-hello-boot.txt`、`refute-r3-hello-mie.txt`、`r2-radio-startup.txt`、`build-r2-radio.log`。
- 実機・エミュレータは無い。ハードウェア挙動に関する結論はすべて未実証。

## 判定一覧

| ID | 判定 | 要点 |
|---|---|---|
| R1 | **反証不成立** (コード経路は確定。起動不能という帰結はハードウェア前提に依存) | `__reset` は確かに B91 の起動経路で実行され、再有効化より前に DLM スタックと ILM コードを使う。ただし「無効化すると 0x0 / 0x80000 が RAM でなくなる」ことは HAL からの推定にとどまる |
| R2 | **反証不成立** (条件の記述に軽微な補正あり) | 非整列コピーを自前のビルドで再現した。該当条件は「retention_data の終端が 4 の倍数でない構成」で、ADC + entropy 併用構成は整列する。トラップするかどうかは MSA_UNA のリセット値次第で未実証 |
| R3 | **反証不成立** | `mie` に新しいビットを立てる経路はイメージ中に 1 箇所 (レベル 1 IRQ 用) しかなく、タイマは 0x80b で PLIC 経路に回る。PLIC ソース 7 がタイマである根拠は無い |
| R4 | **反証不成立** | 長さ計算、OT グルー、OT コアの 3 段とも指摘どおり。顕在化コミットの特定も確認できた |
| R5 | **反証不成立** | 長さ計算と L2 の経路は指摘どおり。影響の実態は「API 上の失敗 + 複数フラグメント送信の中断」で、単一フラグメントは実際には送出される (指摘本文に既に記載あり) |

取り下げ、または重大度の引き下げを要する指摘は無かった。R1 と R2 は「コード上の事実は確認済み、起動不能という症状は未実証のハードウェア前提つき」と明記したうえで維持するのが妥当と考える。

---

## R1 起動時の ILM/DLM 無効化 (Critical 案)

### 試した反証

1. **この `__reset` は B91 の起動経路で実行されないのではないか** → 実行される。
   - `.config`: `# CONFIG_INCLUDE_RESET_VECTOR is not set`。`arch/riscv/custom/andes/CMakeLists.txt` の `zephyr_sources_ifndef(CONFIG_INCLUDE_RESET_VECTOR reset.S)` が有効。
   - map: `0x200000b8` の `reset` セクションは `zephyr/libzephyr.a(reset.S.obj)` (Andes 版)。`arch/riscv/core` 側の `reset.S.obj` は `__initialize` (0x200002ac) のみを提供し、`__reset` の重複定義は無い。
   - 逆アセンブル: `start.S` の `_START` → `j __start` (0x200000a0、gp と mtvec を設定) → `c.j` で 0x200000b8 `__reset` へ。途中に分岐は無い。
2. **無効化命令が生成されていないのではないか** → 生成されている。`__reset` 内に `csrr t0,0xfc0; lui t1,0xf8; and; beqz; csrci 0x7c0,1` と `csrr t0,0xfc1; ...; csrci 0x7c1,1`。DT に `andestech,ilm` / `andestech,dlm` ノードは無い (`ram_ilm` / `ram_dlm` は `mmio-sram`)。
3. **使用前に再有効化する経路があるのではないか** → 無い。
   - `__initialize` は `sp` を `z_interrupt_stacks` (0x802f0 + 0x800、DLM) に設定した直後に `sw s0,0(sp)` / `sw s1,8(sp)` で書き、`lw` で読み戻してから `z_prep_c` を呼ぶ。
   - 再有効化は HAL `sys_init()` の `csrw 0x7c0` (0x20001d2c) と `csrw 0x7c1` (0x20001d36) だけ。`sys_init()` は `soc_early_init_hook()` (`kernel/init.c:533`) から呼ばれ、BSS クリアとデータコピーより後。
   - しかも `sys_init()` 自身が、`csrw 0x7c0` より前の 0x20001cac で ILM 上の `analog_write_reg8` (0xb60) を呼ぶ。DLM が仮に無事でも、ILM が無効なら再有効化に到達できない。
   - `soc_reset_hook` / `soc_prep_hook` は B91 では未使用 (`CONFIG_SOC_EARLY_INIT_HOOK` のみ)。
4. **導入コミットの読み違いではないか** → 読み違いではない。`#else` 節の `nds_lm_disable` は e1dfe8e7fb2 の差分に含まれる (author 2026-02-23、commit 2026-11-13、タグ無し)。v3.5.0 ビルドの `__reset` は `jal __initialize` のみ。
5. **無効化されても RAM が見えるのではないか (ハードウェア側の反証)** → 決め手は得られなかった。下記のとおり、成立を否定する材料も肯定する材料も HAL からは確定しない。

### 残るハードウェア依存の不確実性 (重要)

起動不能という帰結は次の 3 点がすべて成り立つ場合に限る。

- (a) `micm_cfg` / `mdcm_cfg` のサイズ欄が非 0 (B91 の RAM が Andes のローカルメモリとして構成されている)。
- (b) `milmb.IEN` / `mdlmb.DEN` が書き込み可能。
- (c) 無効化後、CPU から見た 0x0 / 0x80000 が RAM として応答しない。

気付いた点として、**v3.5.0 でも Telink SDK の流儀でも、`sys_init()` が MILMB / MDLMB を書くより前に RAM を使っている** (start.S の ILM へのコピー、DLM 上のスタック・BSS・data)。したがってリセット直後の時点で 0x0 / 0x80000 は既に使える。これを説明する仮説は 2 つある。

- H1: リセット時点で IEN = DEN = 1 (ローカルメモリ有効)。`sys_init()` の書き込みは同値の再設定。この場合 `csrci` は RAM を止め、指摘どおり起動不能。
- H2: リセット時点ではローカルメモリ無効で、同じ RAM がバス経由で 0x0 / 0x80000 に見える。`sys_init()` の書き込みは高速化のための有効化。この場合 `__reset` の無効化は実質無害で、指摘は成立しない。

HAL `sys.h:99-112` は DMA 用に CPU アドレスをバスアドレス 0xc0000000 / 0xc0200000 へ変換しており、バス側の RAM の位置が 0x0 / 0x80000 ではないことを示唆する。これは H1 を支持する材料だが、コメントは CPU 側を「IRAM / DRAM」、バス側を「ILM / DLM」と呼んでおり、H2 を完全には排除できない。

### 結論

反証不成立。コード上の事実 (無効化命令が実行され、再有効化前に両メモリを使う) は生成物で確定している。記録では「確認済みの不具合」とする範囲をコード経路までとし、起動不能は「H1 を前提とした帰結 (未実証)」と書き分けることを勧める。

---

## R2 start.S の非整列コピー (Critical 案)

### 試した反証

1. **リンカスクリプト上、本当に非整列になるのか** → なる。独立に再現した。
   - `tests/drivers/build_all/ieee802154` (tests.yaml で tlsr9518adk80d を `platform_allow` に指定するシナリオ) をビルド: `_RETENTION_DATA_VMA_END=0x65`、`_RAMCODE_VMA_START=0x66`、`_RAMCODE_LMA_START=0x2001962a`。どちらも 4 で割ると 2 余る。
   - 理由: `ram_code` 出力セクションのアラインメントは 2 (`readelf -S` の Al 欄)。セクション内の `. = ALIGN(8)` は開始アドレスではなく中身を詰めるだけで、`ADDR(ram_code)` は直前の `retention_data` 終端を 2 バイト境界に切り上げた値になる。先頭の関数 (`spi_b91_rx`) は 0x68 に置かれ、0x66〜0x67 はパディング。
2. **コピーループは実際に非整列アドレスに触れるのか** → 触れる。逆アセンブルで `_RAMCODE_INIT` は `t1 = 0x2001962a`、`t2 = 0x66` を設定し、`lw t0,0(t1)` / `sw t0,0(t2)` を 4 バイト刻みで繰り返す。全反復が非整列のワードアクセス。
3. **retention_data 側のループは整列か** → 整列している。VMA 開始 0x0、LMA 開始 0x200195c4。こちらは問題ない (終端を 2〜3 バイト越えて書くが、直後に ram_code のコピーが上書きする)。
4. **コピーより前に mmisc_ctl を設定する箇所が残っていないか** → 無い。HEAD の `start.S` に CSR 操作は無く、`csrs 0x7d0` は `__reset` の末尾 (0x200000fc) だけ。7ee9fd978c0 の差分は `start.S` から 14 行を削除している。
5. **v3.5.0 でも同じだったのではないか** → リンカスクリプトは同一なので非整列は起こり得たが、v3.5.0 の `start.S:41-43` はコピーループの前に `csrs NDS_MMISC_CTL, (1<<8)|(1<<6)` を実行していた。順序が変わったのは 7ee9fd978c0。
6. **該当構成の範囲は指摘どおりか** → 概ねそのとおりだが補正が要る。
   - 非整列: 無線構成 (0x66、エージェントC の 6 構成と私の 1 構成)、ADC 単独構成 (0x5e、エージェントC の 2 構成)。
   - 整列: hello_world / GPIO / SPI (0x5c)、**ADC + entropy + 全周辺ドライバ有効の構成 (0x68、私の前回ビルド `allperiph-ilm-symbols.txt`)**。
   - つまり条件は「無線 / ADC 構成」ではなく「リンクされる HAL の retention 変数の合計で終端が 4 の倍数にならない構成」。ADC でも entropy を併用すると整列する。

### 残るハードウェア依存の不確実性

- `mmisc_ctl` bit6 (非整列アクセス許可) のリセット値が 0 で、その状態の非整列 `lw` / `sw` が例外になること。ツリー内と HAL にはリセット値を示す記述が無い (`arch/riscv/custom/andes/reset.S:157` と v3.5.0 の `start.S` の「Enable misaligned access」というコメントが、既定では無効であることを示唆するのみ)。
- 例外になった場合、この時点では `mtvec` 未設定なので復帰できない。
- MCUboot 経由の起動では、ブートローダ側の `__reset` が bit6 を立てたままアプリへ跳ぶため、アプリ側のコピーは通る可能性がある (ブートローダ自身の配置が整列している場合)。

### 結論

反証不成立。ソフトウェア側の事実は独立に再現できた。条件の記述だけ上記 6 のとおり補正を勧める。重大度は MSA_UNA のリセット値が未確認である点を明記したうえで維持可能。なお R2 の箇所 (start.S) は R1 の箇所 (`__reset`) より前に実行される。

---

## R3 システムタイマ割り込みが有効化されない (Critical 案)

### 試した反証

1. **`mie` bit7 を立てる別経路があるのではないか** → 無い。ターゲット hello の全逆アセンブルから `mie` へのアクセスを列挙した (`refute-r3-hello-mie.txt`)。
   - 新しいビットを立てるのは `arch_irq_enable` のレベル 1 経路 (0x2000057a `csrs mie,a5`) だけ。
   - `soc_interrupt_init` は `csrwi mie,0`。
   - 残りはすべて HAL の「読み出し → bit3/7/11 クリア → 保存値を復元」(`core_interrupt_disable` / `core_restore_interrupt`) で、もともと立っていないビットは立たない。
   - HAL `core.h:105-110` の `core_interrupt_enable()` (bit11 | bit7 | bit3 を立てる) は Zephyr ビルドから呼ばれない。
2. **`arch_irq_enable` をレベル 1 の IRQ 7 で呼ぶ箇所があるのではないか** → 無い。呼び出しは `plic_irq_config_func_0` の `li a0,11` (MEIE) と `sys_clock_driver_init` の `a0 = 0x80b` の 2 箇所。後者は `(irq>>8)&0xff != 0` なので `riscv_plic_irq_enable` へ分岐する。イメージ全体の `mie` 走査で他に書き込みが無いので、timer core 側にも別経路は無い。SMP / IPI / PM の経路は B91 のビルドに含まれない。
3. **B91 の mtime 割り込みは PLIC ソース 7 経由で届くのではないか** → その根拠は無い。HAL `plic.h` の PLIC ソース 7 は `IRQ7_USB_CTRL_EP_SETUP`、ソース 1 が `IRQ1_SYSTIMER` (Telink 独自の stimer で、0xe6000000 の mtime とは別物)。v3.4.0 の DTS は `interrupts = <7 0>; interrupt-parent = <&plic0>` で、plic0 に親が無かったため IRQ 7 がそのまま `mie` bit7 に対応していた。HAL が `mie` bit7 を他の 2 ビットと並べて扱っていることも、タイマがコアレベルの割り込みであることと整合する。
4. **PLIC ソース 7 が有効化されればタイマ ISR が呼ばれるのではないか** → 呼ばれない。`IRQ_CONNECT(TIMER_IRQN, 0, ...)` の優先度 0 が `riscv_plic_set_priority(0x80b, 0)` に渡り、PLIC では優先度 0 は割り込み不可。ソース自体も USB。
5. **wfi の復帰でタイムアウトが処理されるのではないか** → されない。`arch_cpu_idle` は `wfi; csrsi mstatus,8`。タイムアウトの満了処理は `timer_isr` → announce でしか行われず、他の割り込みで起床しても `timer_isr` は走らない。
6. **v3.5.0 では動いていたのではないか** → 同じ。`v350_hello_disasm.txt` で `arch_irq_enable(0x80b)` → `srli 8; addi -1` → `riscv_plic_irq_enable(7)`。`mie` への書き込みは同じ構成。

### 残るハードウェア依存の不確実性

- mtime 比較一致が `mip.MTIP` としてコアに届くこと (v3.4.0 までの設計と HAL からの推定)。
- リセット後の `mie` は `soc_interrupt_init` が 0 にするため、ブート ROM 等の初期値には依存しない。

### 結論

反証不成立。重大度について補足すると、hello_world のようにタイムアウトを使わないアプリは動作し、クラッシュやメモリ破壊は起きない。`k_sleep()` や `k_timer`、タイムスライスを使う時点で該当スレッドが永久に戻らなくなる。Critical と High のどちらの定義を当てるかは判断の余地があるが、事実関係に誤りは無い。

---

## R4 C-RF-1 OpenThread で ACK を FCS 抜きで渡す (High 案)

### 試した反証

1. **長さ計算の読み違いではないか** → 読み違いではない。
   - `ieee802154_b91.c:275-279`: `INCL_FCS=y` では `length = rx_buffer[4]`。Imm-Ack の PHR 長は 5 で、`length == B91_ACK_FRAME_LEN + B91_FCS_LENGTH` (L291) に一致して ACK 経路に入る。
   - `b91_handle_ack()` (L214, L222-223) は FCS 設定に関係なく `B91_ACK_FRAME_LEN` (3) バイトだけ確保・コピーする。エージェントC の逆アセンブルでも `li a1,3`。
   - `rx_buffer[4]` が FCS 込みの長さであることは、HAL `rf.h:97-101` の `rf_zigbee_dma_rx_offset_crc(p) = p[4]+3` (ペイロード開始 5 + 長さ − 2) と、送信側の `tx_buffer[4] = payload_len + 2` (L190) の両方と整合する。
2. **OT グルーが長さを補正または無視するのではないか** → しない。`modules/openthread/platform/radio.c:172-205` は `ack_len = net_pkt_get_len(pkt)` をそのまま `ack_frame.mLength` に入れる。上限チェックは `> ACK_PKT_LENGTH` (Thread 1.2 以上では 127) だけ。`handle_tx_done()` (L508) は `mLength != 0` なら ACK フレームを OT に渡す。
3. **`HW_TX_RX_ACK` の場合、OT は ACK の中身を使わないのではないか** → 使う。`otPlatRadioTxDone()` → `SubMac::HandleTransmitDone()` (ACK の中身は検査しない) → `Mac::HandleTransmitDone()` (`mac.cpp:1400-1406`) で ACK を `ParseFrom(kParseFully)` し、`ProcessTxDone()` に渡す。
4. **OT 側のチェックがこの構成で実行されないのではないか** → 実行される。
   - `mac_frame.cpp:337` の `RemoveFooter(GetFcsSize())` は、3 バイト (FCF 2 + DSN 1) を読み切った後に 2 バイトを要求して `kErrorParse` で抜け、`mParsedFully` は false のまま。
   - `ProcessTxDone()` は AR=1、ACK あり、エラーなしのとき `ProcessEnhAckSecurity()` を呼び (`#if OPENTHREAD_CONFIG_THREAD_VERSION >= OT_THREAD_VERSION_1_2`、既定は 1.4)、その冒頭 `mac.cpp:1757` の `VerifyOrExit(aAckFrameInfo.mParsedFully, error = kErrorParse)` で失敗して `aError = kErrorNoAck` になる。
   - MAC フィルタや CSL の設定には依存しない。Thread 1.1 を明示選択した場合だけ該当しない。
5. **顕在化コミットの特定が誤っているのではないか** → 誤っていない。OT 608ab60f0 (2026-09-02) は 4a8d334 の祖先で e4d97681 の祖先ではない。e4d97681 の `ProcessEnhAckSecurity()` は先頭が `VerifyOrExit(aAckFrame.GetSecurityEnabled(), error = kErrorNone)` で、3 バイトの ACK でも無害に抜ける。ed3a39dfaec の west.yml 差分は e4d97681 → 4a8d334。
6. **不具合の所在はドライバではなく共通グルーではないか** → ドライバ側と判断できる。`ieee802154_handle_ack()` の API 文書は FCS の有無を明記していないが、`ieee802154_nrf5.c:431-435` など他のドライバは `INCL_FCS=y` のとき ACK も FCS 込みの長さで渡している。

### 残るハードウェア依存の不確実性

- 実機で Imm-Ack の受信割り込みが CRC 正常、PHR 長 5 で上がること。
- 影響の程度 (参加や維持が実際に成立しないか) は OT の再送・リンク失敗カウントの動作に依存し、実機試験が無い。フレーム自体は相手に届いているため、MLE の応答は返ってくる。確実に言えるのは「ACK 済みユニキャストが MAC 層で NoAck と報告される」まで。

### 結論

反証不成立。

---

## R5 C-RF-2 ネイティブ L2 で ACK を認識できない (High 案)

### 試した反証

1. **長さ計算の読み違いではないか** → 読み違いではない。`INCL_FCS=n` では `length = rx_buffer[4] - 2` (L278)。Imm-Ack は 5 − 2 = 3 で、`length < B91_PAYLOAD_MIN (5)` (L282) により「Invalid length」で破棄される。仮に通っても ACK 判定 (L291) は 5 との比較なので一致しない。エージェントC の逆アセンブル (`addi a5,s1,-7; zext.b; li a4,122; bgeu` → 破棄) と一致する。
2. **既定構成で AR=1 にならないのではないか** → なる。`subsys/net/lib/config/Kconfig` の `NET_CONFIG_IEEE802154_ACK_REQUIRED` は `default y`。`ieee802154_settings.c:48-49` が `NET_REQUEST_IEEE802154_SET_ACK` を発行し、`ieee802154_frame.c:687` がデータフレームの AR を `ctx->ack_requested` から設定する。`echo_server` + 802154 構成の `.config` で両方とも y、`INCL_FCS` は未設定。
3. **L2 が再送や補正で救うのではないか** → 救わない。`ieee802154_radio_send()` (`ieee802154.c:227-233`) は `tx()` の非 0 をそのまま返す。再送ループは `HW_TX_RX_ACK` を持たないドライバの ACK 待ち失敗時にしか回らない。`ieee802154_send()` (L644-647) は最初に失敗したフラグメントで戻る。
4. **`tx()` がエラーを返さないのではないか** → 返す。`b91_tx()` (L574-580) は AR ビットが立っていれば `k_sem_take(&ack_wait, 10ms)` の結果 (`-EAGAIN`) をそのまま返す。
5. **L2 側の `ieee802154_handle_ack()` が何かするのではないか** → ネイティブ L2 では `HW_TX_RX_ACK` ドライバに対して `NET_OK` を返すだけで、そもそも B91 の ISR はそこまで到達しない。

### 影響の実態 (重大度の検討材料)

- フレームは実際に送出され、相手は受信する。失敗するのは API 上の結果。
- 単一フラグメントのユニキャストは、毎回 10ms のタイムアウトと L2 のエラーを伴いつつ空中には出る。上位 (UDP など) は多くの場合エラーを見ない。
- 複数フラグメントが必要なパケット (6LoWPAN で概ね 100 バイト超) は 2 個目以降が送られず、確実に届かない。
- この内容は指摘本文に既に書かれており、High (正常な利用条件での機能障害) の範囲に収まると考える。Medium へ下げる根拠にはならなかった。

### 残るハードウェア依存の不確実性

- `rx_buffer[4]` が FCS 込みの PHR 長であること (HAL のオフセット定義と送信側の設定から強く支持される)。

### 結論

反証不成立。

---

## 使用したビルド

| # | アプリ | 設定 | 結果 | 用途 |
|---|---|---|---|---|
| 1 | `tests/drivers/build_all/ieee802154` | 既定 (prj.conf) | 成功 (ビルドのみ) | R2: ram_code の開始アドレスとコピーループの確認 |

反証ラウンドのビルドは 1 / 4。前回分と合わせたエージェントB の累計は 4 / 10。テスト実行は 0。

## 参照した資料 (反証ラウンド分)

- Zephyr HEAD: `arch/riscv/custom/andes/{reset.S, CMakeLists.txt, andes_csr.h}`、`soc/telink/tlsr/tlsr951x/{start.S, linker.ld}`、`soc/common/riscv-privileged/soc_common_irq.c`、`drivers/timer/riscv_machine_timer.c`、`kernel/init.c`、`drivers/ieee802154/{ieee802154_b91.c, ieee802154_b91.h, ieee802154_nrf5.c, Kconfig}`、`modules/openthread/platform/radio.c`、`subsys/net/l2/ieee802154/{ieee802154.c, ieee802154_frame.c}`、`subsys/net/lib/config/{Kconfig, ieee802154_settings.c}`、`include/zephyr/net/ieee802154_radio.h`、`tests/drivers/build_all/ieee802154/{tests.yaml, prj.conf}`
- Zephyr 履歴: e1dfe8e7fb2、7ee9fd978c0、679ce42f15a、3de6c05f635、ed3a39dfaec、`v3.5.0:soc/riscv/riscv-privileged/telink_b91/{start.S, linker.ld}`、`v3.4.0:dts/riscv/telink/telink_b91.dtsi`、`v3.4.0:drivers/timer/riscv_machine_timer.c`
- hal_telink 4226c7f: `tlsr9/drivers/B91/{sys.c, sys.h, core.h, plic.h, rf.h}`
- OpenThread 123c5b2 と祖先 e4d97681、4a8d334、608ab60f0: `src/core/mac/{mac.cpp, sub_mac.cpp, mac_frame.cpp}`、`src/core/common/frame_data.cpp`、`src/core/radio/radio_platform.cpp`
- 生成物: `/home/user/wt/builds/hello` (ターゲット hello)、`/home/user/wt/evidence/v350_hello_*`、`/home/user/wt/agentC/evidence/*`
- 他エージェントのメモ: `main-soc.md`、`agentC-radio-board.md` 1.4 節 (反証対象の記述として参照)

## 禁止資料の偶発参照

なし。
