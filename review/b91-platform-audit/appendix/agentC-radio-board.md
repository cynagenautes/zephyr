> 付録: サブエージェントC (無線、PM、ボード、テスト、runner、HAL 統合) の報告書。メインセッションが findings.md に統合する前の原文で、ID は C-xxx のまま。文中の `/home/user/wt/...` はセッション中の一時領域で、主要な証拠は `evidence/radio-board/` に複製した。

# エージェントC 報告: 無線 / PM / ボード・メタデータ / runner / HAL統合

- 監査対象: upstream zephyr `25a3404639c4f7c2ac669cfb57a84a9edcf64143`(以下 HEAD)、比較元 `v3.5.0`
- HAL: hal_telink `4226c7f`(HEAD の west.yml 指定)、v3.5.0 は `38573af`
- OpenThread: `123c5b2022d0`(HEAD の west.yml 指定)、v3.5.0 は `d62167ee34b0`
- 実機・B91エミュレータ無し。各主張の確認種別を **[静的]**(ソース読解)/ **[生成物]**(ビルド生成物の逆アセンブル・.config・シンボル)/ **[ビルド]**(ビルド成功のみ)/ **[ホスト実行]**(依存モジュールのソースをホストでコンパイルして実行)で区別する。ハードウェアの挙動に依存する仮定は各指摘に明記した。
- 証拠ファイルは `/home/user/wt/agentC/evidence/` に保存(ビルドディレクトリは削除済み)。

## 0. 要約

| 仮ID | 重大度案 | 1行要約 | 状態 |
|---|---|---|---|
| C-RF-1 | High | OpenThread構成: ACKフレームをFCS抜き3バイトでL2へ渡すため、HEADのOTコアがACKをパース不能と判定し、ACK済みユニキャスト送信がすべて `NoAck` 扱いになる(OT更新 ed3a39dfaec で顕在化) | 確認済み [静的+生成物+ホスト実行]、実機未確認 |
| C-RF-2 | High | ネイティブ802.15.4 L2構成(`CONFIG_IEEE802154_L2_PKT_INCL_FCS=n`): 受信ACKが長さチェックで破棄され、AR=1の送信が必ず `-EAGAIN` で失敗。in-treeシナリオ `echo_{server,client}.b91_802154` は `ACK_REQUIRED=y` | 確認済み [静的+生成物]、実機未確認 |
| C-RF-3 | Medium | `IEEE802154_HW_SLEEP_TO_TX` 削除(3f6843f3b04)でOTがstop状態から直接 `tx()` を呼ぶようになったが、B91は stop でPLIC IRQを無効化するため必ず `-EIO`(rx-off-when-idle/SED構成) | 確認済み [静的] |
| C-RF-4 | Medium | ACKタイムアウト時に `-ENOMSG` ではなく `k_sem_take()` の `-EAGAIN` を返す。OT側で `CHANNEL_ACCESS_FAILURE` に誤分類 | 確認済み [静的] |
| C-RF-5 | Medium | 自動送信するImm-ACKのFrame Pendingビットが常に0、`ack_fpb` も未設定。Threadの親としてSEDへの間接送信が行われない | 確認済み [静的] |
| C-RF-6 | Medium | 受信フィルタが宛先アドレス無しのフレーム(ビーコン等)を無条件に破棄。アクティブ/パッシブスキャンでビーコンを受信できない | 確認済み [静的] |
| C-RF-7 | Medium | 受信ACKのシーケンス番号を照合せず、待ち時間も10 ms。他ノード宛のACKで送信成功と誤判定 | 確認済み [静的] |
| C-RF-8 | Medium | `tx_buffer` をスレッドの送信とISRのACK送信が排他なしで共有。受信割り込みが `b91_tx()` 冒頭に入ると送信フレームが破壊される | 確認済み [静的](競合の存在)、頻度未評価 |
| C-RF-9 | Low | 状態契約の逸脱: 初期状態がUP相当(init時に受信・IRQ有効)、`tx/cca` が `-ENETDOWN` を返さない、DOWN中に `set_channel`/`tx` が受信機をON | 確認済み [静的] |
| C-RF-10 | Low | CCA: 閾値既定 -50 dBm、200 µs中に1サンプルでも閾値未満ならクリア判定。IEEE 802.15.4のED閾値要件より大幅に緩い | 確認済み [静的](規格適合は実測未確認) |
| C-RF-11 | Low | HALの `RF_POWER_N30dBm`(0xff)は `rf_set_power_level()` 内で `& 0x3F` されるため `RF_POWER_P4p35dBm`(0xbf)と同一レジスタ値。-30〜-26 dBm指定で+4.35 dBm設定になる | 確認済み [静的](レジスタ書込値)、RF出力は未確認 |
| C-RF-12 | 未確認(成立時Critical) | `rf_set_rx_dma(buf, 3, 256)` はHALの説明上4面FIFOローテーションだが、ドライバのバッファは256バイト1面。成立すれば `tx_buffer` 以降へのDMA書込み | 未確認の懸念 [静的]、HW依存 |
| C-RF-13 | Low | ACK待ちフラグを送信完了後に立てるため、スレッド起床が遅れるとACKを取りこぼす | 未確認の懸念 [静的] |
| C-PM-1 | Low(情報) | PM未対応(意図的)。HAL CMakeのPM分岐は到達不能で、参照するblobもリポジトリに無い | 確認済み [静的] |
| C-BRD-1 | Low | ボードyamlの `supported` に `adc` が無く、ADC用overlayがあってもtwisterで選択されない | 確認済み [静的+ビルド] |
| C-BRD-2 | Low | ボードdocの不一致(「OpenOCD+GDB」だがrunnerはICEman、起動ログ例が2.5.0、BLE/PM非対応の記載なし) | 確認済み [静的] |
| C-BRD-3 | Low(情報) | MAINTAINERSにTelinkのboard/soc/driver領域が無い(hal_telinkのみ) | 確認済み [静的] |
| C-HAL-1 | Low | HAL CMakeに未定義シンボル `CONFIG_BT_B91` 参照が残存(BLE削除の残骸、動作影響なし) | 確認済み [静的] |
| C-HAL-2 | 未確認(成立時Critical) | `retention_data` のサイズ次第で `ram_code` の先頭が4バイト境界から外れ、start.S のコピーループが非整列 `lw/sw` を行う(無線・ADC構成で発生)。非整列アクセス許可は後段の `__reset` で設定 | 生成物で非整列を確認、トラップ有無はHW依存で未確認 |
| C-X-1(担当外) | 未確認(成立時Critical) | HEADのB91起動経路に入る `arch/riscv/custom/andes/reset.S` が、`micm_cfg/mdcm_cfg` でILM/DLMが存在すれば `milmb/mdlmb` のイネーブルを落とす。B91はILM/DLMを主記憶に使う | 生成物でコード経路を確認、HW挙動は未確認 |

使用ビルド構成数: **10 / 12**(すべて成功)。ほかにホスト上でOTソース2ファイルをコンパイルした単体実行1回(B91ビルド構成には数えていない)。

---

## 1. IEEE 802.15.4 ドライバ

対象: `drivers/ieee802154/ieee802154_b91.c`, `ieee802154_b91.h`, `Kconfig.b91`, `dts/bindings/ieee802154/telink,b91-zb.yaml`

結論: **指摘あり**(C-RF-1〜13)。

### 1.1 v3.5.0以降にB91ドライバへ入った変更の正否

| コミット | 版 | 内容 | 判定 |
|---|---|---|---|
| 80e1482dddd | v3.6.0 | API構造体を `static const` 化 | 問題なし [静的] |
| 87bb281a9f8 | v3.6.0 | `riscv_plic.h` のinclude追加 | 問題なし [静的] |
| 9e8e21b36f8 | v3.7.0 | `sys_rand32_get()`×2 → `sys_rand_get(mac_addr, 8)` | 問題なし(同等) [静的] |
| 9d3d67d3d1f | v4.1.0 | `net_recv_data()` の戻り値を `uint8_t` で受けていたのを `int` に修正 | 問題なし(修正前は負値判定が常に偽でpktリーク。v3.5.0時点の既存不備の修正) [静的] |
| 6046368e595 | v4.1.0 | `RAW_MODE \|\| NET_L2_OPENTHREAD` → `CONFIG_IEEE802154_L2_PKT_INCL_FCS` | 既定値が同じ条件なので挙動は不変。ただしACK経路は元からこの設定に追従していない(C-RF-1, C-RF-2) |
| 985d1c03512 | v4.4.0 | `AF_UNSPEC` → `NET_AF_UNSPEC` | 問題なし [ビルド] |
| fed339046dc | v4.5.0より後 | `DEVICE_API(ieee802154_radio, ...)` 化 | 問題なし [ビルド] |
| dd44bd752f7 | 同上 | binding に `ieee802154-radio.yaml` をinclude | 問題なし [生成物: `CLASS_net_if`/`CLASS_ieee802154_radio` 生成を確認] |
| c51c338eabf | 同上 | Kconfigの空行 | 問題なし |
| b209a005e03 | 同上 | `DEVICE_DT_INST_ASSUME_ANY()` | 問題なし(インスタンスは1つ) [ビルド] |

### 1.2 `ieee802154_radio.h` の契約変更(v3.5.0→HEAD)とB91の追従

| 変更 | コミット/版 | B91への影響 | 判定 |
|---|---|---|---|
| `IEEE802154_HW_SLEEP_TO_TX` 削除、OTグルーが常時 `OT_RADIO_CAPS_SLEEP_TO_TX` を広告 | 3f6843f3b04 / v4.5.0 | B91は元々未宣言。stop状態からの `tx()` が成立しない | **追従漏れ(C-RF-3)** |
| capビット再採番(RXTIME=9, TX_SEC=10, RX_ON_WHEN_IDLE=11, SELECTIVE_TXCHANNEL=12) | 3f6843f3b04, 5c6402e76b5, 2fbba82591d | B91はシンボル名で BIT(1,2,5,7) のみ使用 | 影響なし [静的] |
| `tx()` の `-ENOMSG` に「無効なACK受信」を追加 | 4bbf14ff99f / v3.7.0 | B91はそもそも `-ENOMSG` を返さない | 従来からの不備(C-RF-4, C-RF-7) |
| `set_channel()` の `-EALREADY` 削除 | 9e1fdd5ca2f / v4.5.0 | B91は同一チャネルで0を返す | 影響なし [静的] |
| `IEEE802154_EVENT_SLEEP` → `RX_OFF`、RX失敗理由追加 | 62396443fc5, 6fbd02b6828 | B91は `configure()` が全て `-ENOTSUP`(イベント未対応) | 影響なし [静的] |
| `IEEE802154_CONFIG_RX_ON_WHEN_IDLE` と同名cap | 5c6402e76b5 / v3.6.0 | 未宣言。OT SubMacがソフトで処理 | 影響なし [静的] |
| `CSL_RX_TIME` → `EXPECTED_RX_TIME`、`ack_ie` 構造変更、`key_index` → `key_id` | e9d5a98e9da, 80da9ddfef9, 7afeb62e209 / v3.6.0 | 未対応機能(`-ENOTSUP`) | 影響なし [静的] |
| `CSMA_CA_BACKOFFS` 設定、`SELECTIVE_TXCHANNEL` | 26decd74363, 2fbba82591d | CSMA/TXTIME capなし | 影響なし [静的] |
| `continuous_carrier`/`modulated_carrier` を `CONFIG_IEEE802154_CARRIER_FUNCTIONS` で条件化 | e0f94f88230 / v4.1.0 | 未実装(NULL)。OTグルーはNULL検査あり | 影響なし [静的] |
| `struct ieee802154_radio_api` → `ieee802154_radio_driver_api`、`DEVICE_API_EXTENDS` | fed339046dc, 8255e64a572 | 追従済み | 対応済み [ビルド] |
| PLIC API引数が多段エンコードIRQに変更 | e538b0e5a67 / v3.6.0 | 1.5節 | 対応済み(共通側の変更でB91の既存呼び出しが正しくなった) |

### 1.3 契約照合で問題なしと判断した点 [静的]

- TX長: OTグルーは `tx_payload->len = mLength - FCS_SIZE`(`modules/openthread/platform/radio.c:405`)、ネイティブL2もFCS無しのフレームを渡す。ドライバは `tx_buffer[4] = payload_len + 2`、DMA長 `rf_tx_packet_dma_len(payload_len + 1)`(c:184-190)。HAL `rf.h:39` と整合。
- RXのRSSI位置: `rx_buffer[rx_buffer[4] + 11] - 110`(c:165-166)は HAL `rf_zigbee_dma_rx_offset_rssi`(`rf.h:100`)、`rf_get_rssi()`(`rf.c:416-419`)と一致。CRC判定は `rf_zigbee_packet_crc_ok`(`rf.h:101`)。
- `set_channel()`: >26 で `-EINVAL`、<11 で `-ENOTSUP`、`attr_get` はチャネルページ0・範囲11-26。契約どおり。
- `get_capabilities()` の `HW_FCS`: 送信はHWがCRC付加、受信はCRC不一致を破棄。
- `NET_DEVICE_DT_INST_DEFINE` のMTU(125 / 1280)と init優先度80(< `NET_INIT_PRIO` 90)。
- `b91_tx_pwr_lt` の全要素はHAL enumに存在(ただし C-RF-11)。
- ED scan未対応(`-ENOTSUP`、capなし)は任意機能の未対応であり不具合としない。OTのソフトED scanは `otPlatRadioGetRssi()` が0固定を返す共通グルーの制限(`radio.c:956-961`)。

### 1.4 指摘

#### C-RF-1 (High) OpenThread: ACKをFCS抜きでL2へ渡し、HEADのOTコアで全ACK済み送信がNoAckになる

- 対象: `drivers/ieee802154/ieee802154_b91.c:214-223`(`b91_handle_ack`)、`:291-297`
- 発生条件: `CONFIG_NET_L2_OPENTHREAD=y`(`CONFIG_IEEE802154_L2_PKT_INCL_FCS=y`、Thread 1.2以上=既定1.4)。FTD/MTDでAR=1のユニキャスト送信がACKされたとき。RCPではホスト側OTが同等の版の場合。
- 期待動作: `INCL_FCS=y` のときL2へ渡すACKはFCS 2バイトを含む5バイト(OTグルーは `ACK_PKT_LENGTH 5` と `mLength` にFCS込み長を前提、`radio.c:50-55,172-203`)。ACK済み送信は `OT_ERROR_NONE` で完了する。
- 実際の挙動: RX ISRは `length == 5` でACKと判定するが、`b91_handle_ack()` は `B91_ACK_FRAME_LEN`(3)バイトだけ確保・コピーして `ieee802154_handle_ack()` に渡す。OTグルーは `ack_frame.mLength = 3` として `otPlatRadioTxDone()` に渡す(`radio.c:506-509`)。OTコアは `Mac::HandleTransmitDone()` → `ParseInfo::ParseFrom(kParseFully)`(`src/core/mac/mac.cpp:1400-1403`)でFCF 2 + DSN 1 を読んだ後 `RemoveFooter(GetFcsSize()=2)` が残り0バイトで失敗(`mac_frame.cpp:337`, `frame_data.cpp:89-98`)し `mParsedFully=false`。続く `ProcessTxDone()` → `ProcessEnhAckSecurity()` 冒頭の `VerifyOrExit(aAckFrameInfo.mParsedFully, error = kErrorParse)`(`mac.cpp:1757`)でエラーとなり `aError = kErrorNoAck`(`mac.cpp:1278-1282`)。
- 影響: 相手に届きACKも受けた送信が上位では失敗扱いになる。MeshForwarderのリンク失敗カウント加算、フラグメント送信の打ち切り、データポール失敗扱いなど。Threadネットワークへの参加・維持が成立しない可能性が高い。
- 技術的根拠:
  - [生成物] OTビルドの `b91_rf_isr` 逆アセンブルで、ACK経路の `net_pkt_rx_alloc_with_buffer()` 第2引数が `li a1,3`(`evidence/disasm-b91_rf_isr-echo-server-ot.txt`)。同ELFに `ot::Mac::Mac::ProcessEnhAckSecurity` が存在(`evidence/nm-ot-keysyms-echo-server-ot.txt`)。`.config` は `OPENTHREAD_THREAD_VERSION="1.4"`, `IEEE802154_L2_PKT_INCL_FCS=y`。
  - [ホスト実行] OT 123c5b2 の `mac_frame.cpp` と `frame_data.cpp` をホストでコンパイルし、Imm-Ack(02 00 5a)を `mLength=3` と `5` で `ParseFrom()` に通した結果: `mLength=3 → error=6(kErrorParse), mParsedFully=0`、`mLength=5 → error=0, mParsedFully=1`(`evidence/ot-host-ack-parse.txt`、テストは `ot-host-ack-parse-test.cpp`)。暗号ヘッダはスタブ、未解決シンボルは無視してリンクした。`ProcessTxDone` 以降はソース読解のみ。
- 分類: 従来からの実装不備(ACK長がFCS設定に追従していない)。**共通側の変更で顕在化**。
- 導入: 1c0ed946018(2021-07-29、ドライバ初版)。顕在化: ed3a39dfaec(2026-09-15、v4.5.0-rc1。OTを `4a8d334` に更新し、OT 608ab60f0 の `mParsedFully` 検査が入った)。直前のピン `e4d97681` と v3.5.0 の `d62167ee` では `ProcessEnhAckSecurity()` が `VerifyOrExit(aAckFrame.GetSecurityEnabled(), error = kErrorNone)` で先に抜けるため無害。
- 原因特定の確度: ソース上の因果関係から特定(OT側パース結果のみホスト実行で確認)。旧版との実行比較は未実施。
- ハードウェア依存の仮定: 実機でACK受信割り込みが `length==5` で上がること。
- 未実施の検証: 実機でのThread参加試験、OTログでの `NoAck` 確認。

#### C-RF-2 (High) ネイティブL2: ACKを認識できず、AR=1の送信が常に失敗

- 対象: `ieee802154_b91.c:275-297`、`ieee802154_b91.h:16`(`B91_PAYLOAD_MIN 5`)
- 発生条件: `CONFIG_NET_L2_IEEE802154=y` かつ `CONFIG_IEEE802154_L2_PKT_INCL_FCS=n`(既定)で、AR=1のフレームを送信。`CONFIG_NET_CONFIG_IEEE802154_ACK_REQUIRED` は既定y(`subsys/net/lib/config/Kconfig:178-183`)。
- 期待動作: ACK受信で `tx()` が0を返す。
- 実際の挙動: `length = rx_buffer[4] - 2` によりImm-Ack(PHR=5)は `length=3`。`length < B91_PAYLOAD_MIN(5)` で "Invalid length" として破棄される。仮に通ってもACK判定は `length == B91_ACK_FRAME_LEN + B91_FCS_LENGTH (5)` でFCS込み長を前提にしている。結果として `k_sem_take(&ack_wait, 10 ms)` がタイムアウトし `-EAGAIN` を返す。ネイティブL2は `HW_TX_RX_ACK` ドライバの `tx()` エラーを再送せずそのまま返す(`subsys/net/l2/ieee802154/ieee802154.c:227-233`)ので、`ieee802154_send()` は最初のフラグメントで中断する(`:644-647`)。
- 影響: 相手は受信しているが送信側は毎回失敗。6LoWPANフラグメントを要するパケットは2個目以降が送られない。`samples/net/sockets/echo_server` / `echo_client` の `b91_802154` シナリオ(`802154.conf`)はこの構成そのもの。
- 技術的根拠: [生成物] `echo_server + 802154.conf` のELFで `b91_rf_isr` は `(rx_buffer[4]-7)&0xff > 122` なら破棄、その後 `rx_buffer[4]-2 != 5` ならACK経路に入らない(`evidence/disasm-b91_rf_isr-echo-server-802154.txt`)。`.config` は `NET_CONFIG_IEEE802154_ACK_REQUIRED=y`、`IEEE802154_L2_PKT_INCL_FCS is not set`(`evidence/dotconfig-echo-server-802154.txt`、echo_client も同じ)。
- 分類: 従来からの実装不備。
- 導入: 1c0ed946018(2021-07-29)。既定のサンプル構成で顕在化: 141293ea231(2023-09-07、v3.5.0に含まれる。net_config がACK要求を既定で設定するようになった)。v3.5.0時点で既に同じ挙動(6046368e595 は条件式の置換のみ)。
- 原因特定の確度: ソース上の因果関係から特定。
- ハードウェア依存の仮定: `rx_buffer[4]` がFCS込みのPHR長であること(HAL `rf.h:97-101` のオフセット定義と整合)。

#### C-RF-3 (Medium) stop状態からの送信が成立しない(SLEEP_TO_TX削除への追従漏れ)

- 対象: `ieee802154_b91.c:517-530`(`b91_stop`)、`:533-581`(`b91_tx`)。共通側: `modules/openthread/platform/radio.c:923, 1003-1004`
- 発生条件: OpenThreadでrx-off-when-idle(SED等)。SubMacはCSMAバックオフ中に `Sleep()` を呼び(`sub_mac.cpp` `StartTimerForBackoff`)、`kCapSleepToTx` があると `Receive()` を挟まずに `Transmit()` する(`sub_mac.cpp:549-552`)。
- 期待動作: 3f6843f3b04 のコミットメッセージと migration-guide-4.5 は「全in-treeドライバが低電力状態から直接送信できる」と述べる。
- 実際の挙動: `b91_stop()` は `riscv_plic_irq_disable()` と `rf_set_tx_rx_off()` を行う。`b91_tx()` は `is_started` を見ずに送信を開始するが、TX完了割り込みがPLICで止まっているため `k_sem_take(&tx_wait, 10 ms)` がタイムアウトし、`rf_set_rxmode()` を実行して `-EIO`(→ `OT_ERROR_ABORT`)を返す。直前の `b91_cca()` は受信機OFFのRSSIレジスタを読むだけになる。
- 影響: 該当ロールでは全送信が失敗。副作用としてDOWN状態のまま受信機がONになる。
- 根拠: [静的]。v3.5.0の `radio.c:793,873-875` は `IEEE802154_HW_SLEEP_TO_TX` を持たないドライバではOTに `Receive()`(→ `start()`)を先行させていた。
- 分類: 共通機能変更への追従漏れ(共通側コミットの前提「全ドライバ対応済み」がB91に当てはまらない点はZephyr共通実装側の問題とも言える)。
- 導入・顕在化: 3f6843f3b04(2026-08-25、v4.5.0-rc1)。
- 原因特定の確度: ソース上の因果関係から特定。
- ハードウェア依存の仮定: なし(`-EIO` はPLIC無効化とセマフォタイムアウトのみで決まる)。実際に電波が出るかは未確認。

#### C-RF-4 (Medium) ACKタイムアウトの戻り値が `-ENOMSG` でない

- 対象: `ieee802154_b91.c:574-580`
- 期待: `tx()` は「ACKで確認されなかった」場合 `-ENOMSG`(v3.5.0のヘッダにも記載)。
- 実際: `status = k_sem_take(&b91->ack_wait, K_MSEC(10))` をそのまま返すため `-EAGAIN`。OTグルーは `default:` で `OT_ERROR_CHANNEL_ACCESS_FAILURE` に変換(`radio.c:473-488`)。SubMacはCCA失敗として扱い、CSMAバックオフ回数分の再送を先に行う(`sub_mac.cpp:626-651`)。最終エラーが `NoAck` でないため隣接ノードのリンク失敗計上に使われない。
- 分類: 従来からの実装不備。導入 1c0ed946018。原因特定: ソース上の因果関係。
- C-RF-1 と合わせると、HEADのOT構成では「ACKあり→NoAck」「ACKなし→ChannelAccessFailure」になる。

#### C-RF-5 (Medium) Imm-ACKのFrame Pendingが常に0

- 対象: `ieee802154_b91.c:247-258`(`ack_buf[] = { B91_ACK_TYPE, 0, seq_num }`)、`:597-608`(`configure` は全て `-ENOTSUP`)
- 期待: `IEEE802154_CONFIG_AUTO_ACK_FPB` の説明(`ieee802154_radio.h:655-666`)は、アドレス照合が無効な場合Data Requestへのackで Frame Pending を1にすることを求める。
- 実際: 常に0。`net_pkt_set_ieee802154_ack_fpb()` も呼ばない。OTの親側は `!IsAckedWithFramePending()` のときデータポールへの間接送信を行わない(`src/core/mac/data_poll_handler.cpp:110-118`)。
- 影響: B91がThreadの親(Router/Leader、RCPのホスト含む)のとき、rx-off-when-idleの子への下り送信ができない。
- 分類: 従来からの実装不備。導入 1c0ed946018。根拠 [静的]。FPBテーブル未対応そのものは未対応機能だが、`HW_RX_TX_ACK` を宣言した上でのFP=0固定は契約と不一致。
- 重大度の注記: SEDを含むThread網は一般的なので、High寄りと判断する余地がある。

#### C-RF-6 (Medium) 宛先アドレス無しフレームを全て破棄

- 対象: `ieee802154_b91.c:68-105`(`default: return false;` は `:100-101`)
- 実際: オフセット3を宛先PAN ID、5を宛先アドレスと固定解釈し、宛先アドレスモードが short/extended 以外なら破棄。ビーコン(宛先アドレス無し)は必ず落ちる。
- 影響: ネイティブL2のアクティブ/パッシブスキャン、OTのアクティブスキャンがビーコンを受け取れない(Threadの参加手順はMLE Discoveryなので影響しない)。
- 分類: 従来からの実装不備。導入 1c0ed946018。根拠 [静的]。

#### C-RF-7 (Medium) ACKのDSNを照合しない

- 対象: `ieee802154_b91.c:209-244, 291-297`、`ieee802154_b91.h:12`
- 実際: ACK待ち中(最大10 ms。規格のmacAckWaitDurationは2.4 GHzで54シンボル=864 µs)に受信したACKフレームはDSNを見ずに `ack_wait` を解放。ネイティブL2の `ieee802154_handle_ack()` は `HW_TX_RX_ACK` ドライバでは照合せず `NET_OK`(`ieee802154.c:133-137`)、OTコアも `ACK_TIMEOUT` capのラジオには照合を委ねる。
- 影響: 自フレームが失われても、同一チャネルの他ノード間のACKが10 ms以内に来れば成功扱い。
- 分類: 従来からの実装不備。4bbf14ff99f(v3.7.0)が「無効なACKは `-ENOMSG`」を明文化。根拠 [静的]。

#### C-RF-8 (Medium) `tx_buffer` の共有と排他欠如

- 対象: `ieee802154_b91.c:174-194, 247-258, 551-564`
- 実際: `b91_tx()` は `b91_set_tx_payload()` で `data.tx_buffer` を埋めてから `rf_set_txmode()` を呼ぶまでIRQをロックしない。その間にRX割り込みが入りAR=1のフレームだった場合、ISRの `b91_send_ack()` が同じ `tx_buffer` の先頭(DMA長、PHR、先頭3バイト)を上書きしてACKを送信開始する。復帰後のスレッドは `rf_set_txmode()` で状態機械をリセットし、壊れたバッファを送信する。
- 影響: 送信フレームの欠落(AR=0なら検出されない)と、相手へのACK未達。
- 分類: 従来からの実装不備。根拠 [静的]。発生確率は窓(数µs〜数十µs)とトラフィック次第で未評価。

#### C-RF-9 (Low) インタフェース状態の契約逸脱

- `b91_init()` が受信モード・IRQを有効にし `is_started = true`(c:381-390)。契約は初期状態DOWN。iface初期化(prio 90)前に受信すると `data.iface == NULL` のまま `net_if_get_link_addr(NULL)` を呼ぶ経路がある(c:93、拡張アドレス宛の場合)。B91はアドレス0がRAMなのでフォルトにはならない想定(未確認)。
- `tx()`/`cca()` が非UPで `-ENETDOWN` を返さない(C-RF-3の土台)。
- `set_channel()`(c:452-456)と `tx()` のタイムアウト経路(c:569)がDOWN中でも `rf_set_rxmode()` を呼ぶ。
- 分類: 従来からの実装不備。根拠 [静的]。

#### C-RF-10 (Low) CCAの判定

- 対象: `ieee802154_b91.c:424-437`、`Kconfig.b91:26-31`
- 200 µs以内に1回でも `rf_get_rssi() < -50 dBm` ならクリア。IEEE 802.15.4-2020 の2.4 GHz O-QPSK PHYはED閾値を受信感度+10 dB以下と定める(感度要件-85 dBmなら-75 dBm以下)。既定-50 dBmでは通常の信号強度でビジーにならない。
- 分類: 従来からの実装不備(既定値)。規格条項番号とRSSIの較正は未照合のためLow。

#### C-RF-11 (Low) -30 dBmテーブル値がHAL内で+4.35 dBm設定と同値

- 対象: `ieee802154_b91.h:49-53`、HAL `tlsr9/drivers/B91/rf.h:175`(`RF_POWER_N30dBm = 0xff`)、`rf.c:462-477`
- `rf_set_power_level()` は `level & BIT(7)` でVANT選択、`value = level & 0x3F` を設定する。0xff と `RF_POWER_P4p35dBm`(`BIT(7)|63` = 0xbf)は同じ書込み値になる。
- 影響: `set_txpower()` に-30〜-26 dBmを指定すると最小ではなく+4.35 dBm相当の設定になる。OT/ネイティブL2の既定0 dBmでは発生しない。
- 分類: HALとの不整合(HAL内部の定義不整合)。根拠 [静的]。実RF出力は未確認。

#### C-RF-12 (未確認の懸念、成立時Critical) RX DMAのFIFO面数とバッファサイズ

- 対象: `ieee802154_b91.c:380`(`rf_set_rx_dma(data.rx_buffer, 3, B91_TRX_LENGTH)`)、`ieee802154_b91.h:94-95`
- HAL `rf.h:451-459` は `rf_set_rx_dma_fifo_num()` の引数を「`rx_wptr_real = rx_wptr & mask`。4パケット受信後に元のアドレスへ戻る」と説明し、`rf.h:462-474` は単一FIFO運用時はマスクを0にする旨を書く。`rf.h:854` には面を巡回する `rf_get_rx_packet_addr(fifo_num, fifo_dep, addr)` の宣言がある(定義はHALに無い)。
- ドライバはマスク3(4面)で256バイト1面しか持たず、常に `rx_buffer` 先頭を読む。説明どおりなら2〜4面目は `rx_buffer+256/512/768` に書かれる。OTビルドでは `data`(0x24c バイト)の直後が `uart_b91_data_0` と `_mbedtls_heap`(`evidence/nm-echo-server-ot.txt`)。
- ISRが毎回 `dma_chn_dis(DMA1)`/`dma_chn_en(DMA1)` を行うことで書込み先が先頭に戻る可能性があり、判断できない。ベンダ自身が書いたドライバであることも、問題が無い側の状況証拠。
- 分類: HALとの不整合の疑い、原因未確定。必要な追加検証: 実機で連続受信後に `reg_rf_dma_rx_wptr` と `tx_buffer` を確認、またはTelink Driver SDKハンドブックのRF章。

#### C-RF-13 (Low、未確認の懸念) ACK待ちフラグの設定タイミング

- `ack_handler_en` はTX完了セマフォ取得後に立つ(c:567-576)。スレッド起床がACK到着(TX終了から約0.5 ms)より遅れるとISRがACKを捨て、10 ms後にACKなし扱いになる。

### 1.5 割り込み番号の整合 [静的+生成物]

- `DT_INST_IRQN(0)` はHEADで多段エンコード値(ローカル15、親11 → `((15+1)<<8)|11`)。HEADの `riscv_plic_irq_enable/disable/set_priority()` は「Multi-level encoded interrupt ID」を受け `irq_from_level_2()` で復号する(`drivers/interrupt_controller/intc_plic.c:250-262, 323-352, 408-421`)。**一致**。
- [生成物] OTビルドの `_sw_isr_table` はインデックス15が `b91_rf_isr`、11が `plic_irq_handler`、19が `uart_b91_irq_handler`(`evidence/sw_isr_table-echo-server-ot.txt`)。
- v3.5.0: 5b9f82668b4(2023-09-12)でPLICが `hlic 11` にぶら下がり、`gen_defines.py` が `irq` セルをエンコードするようになった一方、当時の `riscv_plic_irq_enable(irq)` はローカル番号前提(`en += irq >> 5`)。ソース上はv3.5.0時点でRF/UARTのPLIC有効化が誤ったレジスタを指していた。e538b0e5a67(v3.6.0)でAPIがエンコード値前提に変わり解消。v3.5.0のビルド・実行比較はしていない。
- 判定: HEADは問題なし。

### 1.6 サンプル・テストでのB91の扱い

| シナリオ | 結果 |
|---|---|
| `sample.net.openthread.coprocessor`(NCP) | ビルド成功。実動作は C-RF-1/4/5 の影響下 |
| `sample.net.openthread.coprocessor.rcp` | ビルド成功。`rcp.thread_1_4` は既定が1.4のため実質同一(個別ビルドなし) |
| `sample.net.openthread.coprocessor.debug` | 未ビルド(予算配分) |
| `sample.net.sockets.echo_server.b91_802154` | ビルド成功。**C-RF-2により動作しない構成** |
| `sample.net.sockets.echo_server.openthread` | ビルド成功。C-RF-1 |
| `sample.net.sockets.echo_client.b91_802154` | ビルド成功。C-RF-2 |
| `sample.net.sockets.echo_client.openthread` | 未ビルド(echo_serverと同系) |
| `drivers.ieee802154.build.telink_b91` | ビルド成功 |

- `samples/net/openthread/coprocessor/boards/tlsr9518adk80d.conf` は `RANDOM_MAC=n` と固定MAC下位4バイト(01:02:03:04)を設定。同サンプルを複数台に書くと同一EUI-64になる(サンプル設定であり不具合とはしない)。
- overlayはv3.5.0からプロパティ順の整形のみ。

---

## 2. 削除されたBLE HCIドライバ

結論: **削除済み**。Zephyrツリー内の残骸なし。HAL側に残骸あり(C-HAL-1)。

- 削除コミット: f48a57b2a84(2024-05-25、v3.7.0-rc1)"Bluetooth: drivers: Remove unmaintained B91 HCI driver"。削除対象は `drivers/bluetooth/hci/hci_b91.c`、`CONFIG_BT_B91`、ボード `Kconfig.defconfig` の `if BT` ブロック、`subsys/bluetooth/host/Kconfig` の参照。同コミットで west.yml の hal_telink を `4226c7f` に更新。
- 理由(コミットメッセージ): hal_telinkに west blobs 対応が無くビルド不能、blobを手動で用意してもコードが腐っておりビルドできない、数年間放置。
- HAL側: 4226c7f "drivers: Disable BLE support" が `tlsr9/Kconfig` の `rsource "ble/vendor/controller/Kconfig"` をコメントアウト。
- 移動・統合・代替: なし。HEADに `BT_B91`/`B91_BLE`/`hci_b91`/`b91_bt` の参照は無い(`git grep`、doc/releases除く)。
- 関連: `samples/bluetooth/peripheral_sc_only/boards/tlsr9518adk80d.conf`(`CONFIG_BT_TINYCRYPT_ECC=n`)は 09e86f3b69b(2024-12-09、v4.1.0、HCI ECCエミュレーション削除)で消えた。v3.7〜v4.0の間は使われない設定として残っていた。
- リリースノート: `doc/releases/release-notes-3.7.rst:358` "Removed unmaintained B91 driver."
- ボードyamlの `supported` にはv3.5.0時点から `ble` が無い。docの機能表にあった "Bluetooth" は `zephyr:board-supported-hw` への置換で消えた。Overview の "Bluetooth 5.2 ..." はキットの一般説明(C-BRD-2)。
- 確認種別: [静的]。

---

## 3. 電源管理

結論: **未対応(意図的な未対応機能として不具合としない)**。指摘は情報レベル(C-PM-1)。

- v3.5.0・HEADともB91に `HAS_PM` のselect、`pm_state_set()`、PMデバイス実装は無い。`CONFIG_PM` は `depends on HAS_PM` のため有効化できない。hello_worldの `.config` に `CONFIG_PM` は現れない。
- CPUアイドル: v3.5.0は `RISCV_HAS_CPU_IDLE=y` で `soc/riscv/riscv-privileged/common/idle.c`(割り込み許可→`wfi`)。34d2c4d6b23 / 7631e0ddfaa / f885763b507(いずれもv3.6.0)でarch共通の `arch/riscv/core/cpu_idle.c`(`wfi`→`irq_unlock`)に統合され、Kconfigシンボルは削除。B91側に残骸なし。`wfi` はmstatus.MIEに関わらず許可済み割り込みのペンディングで復帰する(RISC-V特権仕様)ので、マシンタイマとPLIC経由の外部割り込みで復帰する構成と矛盾しない。B91で `wfi` 中に32 kタイマや周辺クロックが動き続けるかは未確認。
- b6f070f06b2(v4.5.0)が削除したのは非推奨の `TELINK_B91_HWDSP`/`TELINK_B91_PFT_ARCH` でPMとは無関係。
- リテンション: `soc/telink/tlsr/tlsr951x/linker.ld:33-42` の `retention_data` と `start.S:41-51` の初期化は、HALの `_attribute_data_retention_sec_` 変数(pm.c, clock.c, trng.c, adc.c)を通常の初期化付きデータとしてILMに置くためだけに機能している。ディープリテンション復帰経路はZephyr側に無い。
- **C-PM-1**: HALの `pm.c` は無条件ビルド(`tlsr9/CMakeLists.txt:18`。`sys.c`/`clock.c` が依存)。`if (NOT CONFIG_PM AND NOT CONFIG_BT_B91)`(`:15`)、`CONFIG_PM` 時の `stimer.c` 追加(`:48`)と `liblt_9518_zephyr.a` リンク(`:74-86`)は到達不能。`ble/proj_lib/lib/` は空で、参照先ライブラリはリポジトリに無い。HAL 0ccfbae がBLE向けPMを足した名残。

---

## 4. ボード定義・メタデータ・ドキュメント

結論: **指摘あり**(C-BRD-1〜3、いずれもLow)。HWMv2の構成は問題なし。

### 4.1 ボードファイル [静的+ビルド]

- `board.yml`、`Kconfig.tlsr9518adk80d`(`select SOC_TLSR9518`)、`soc/telink/tlsr/soc.yml` はHWMv2の規約どおり。defconfigから旧 `CONFIG_SOC_*`/`CONFIG_BOARD_*`/`CONFIG_TELINK_B91_HWDSP` は除去済み。
- `tlsr9518adk80d.yaml`: `arch: riscv`、toolchain に `andes` 追加。`ram: 128`/`flash: 1024` はDTと一致。
- **C-BRD-1**: `supported` は gpio/i2c/pwm/spi/netif:openthread のみ(v3.5.0から不変)。`tests/drivers/adc/adc_api`(`depends_on: adc`)はoverlayがあっても選択されず、`samples/drivers/adc/adc_dt` は `platform_allow` にも無い。両方とも手動ビルドは成功した。
- `Kconfig.defconfig`: BLEブロック削除後は `SOC_FLASH_TELINK_B91`、`FLASH_LOAD_OFFSET`、`IMG_BLOCK_BUF_SIZE` のみ。参照シンボルは定義済み。

### 4.2 ドキュメント(C-BRD-2)

- `doc/index.rst:216` "supports UART debug and OpenOCD+GDB": `board.cmake` のrunnerは `spi_burn` のみで、デバッグはICEman+GDB。
- `:169` 起動ログ例が "Zephyr OS version 2.5.0"。
- `:8-10` のOverviewはBluetooth 5.2等を挙げる(キットの説明)。Limitations(`:48-55`)にBLE・PM・ED scan未対応の記載が無い。
- `:127-129` のTelinkツールチェーン手順(`CONFIG_FPU=y` 必須)は環境が無く未確認。

### 4.3 twisterメタデータの全数

`tlsr9518adk80d` を名指しするyamlは `samples/net/openthread/coprocessor/tests.yaml`(4シナリオ)、`samples/net/sockets/echo_{server,client}/tests.yaml`(各2)、`tests/drivers/build_all/ieee802154/tests.yaml`(1)。結果は1.6節。

overlay:

| ファイル | 確認 |
|---|---|
| `tests/drivers/gpio/gpio_basic_api/boards/tlsr9518adk80d.overlay` | PC6→PC7ループバック。ビルド成功。実行にはフィクスチャが必要 |
| `tests/drivers/spi/spi_loopback/boards/tlsr9518adk80d.overlay` | `slow@0`/`fast@0`。ビルド成功(同一unit-addressのdtc警告は他ボードと共通の書き方) |
| `tests/drivers/adc/adc_api/boards/tlsr9518adk80d.overlay` | ビルド成功。twisterでは選択されない(C-BRD-1) |
| `samples/drivers/adc/adc_dt/boards/tlsr9518adk80d.overlay` | 6173f71d42c(v3.7.0)で `samples/drivers/adc/` から移動。ビルド成功 |

v3.5.0にあって消えたもの: `samples/bluetooth/peripheral_sc_only/boards/tlsr9518adk80d.conf`(2節)、`dts/bindings/timer/telink,machine-timer.yaml`(f11f68eade4、v4.2.0でRISC-V mtimerに統合。タイマ担当の範囲)。`adc_api` と `spi_loopback` のoverlayは消えていない。

### 4.4 MAINTAINERS(C-BRD-3)

- "West project: hal_telink"(status: maintained、files: `modules/Kconfig.telink` のみ)だけがTelink関連。v3.5.0から不変。
- `boards/telink/`、`soc/telink/`、`drivers/*/*b91*`、`dts/riscv/telink/` はTelink固有の領域に属さず、汎用領域(Boards/SoCs: odd fixes、RISCV Platforms、各Drivers)に落ちる(`get_maintainer.py path` で確認)。

---

## 5. フラッシュ書き込みrunner

結論: **問題なし** [静的]。専用テストは無い(`test_imports.py:71` の一覧のみ)。実ツール(SPI_burn/ICEman)での動作は未確認。

- `RunnerCaps(commands={'flash','debug'}, erase=True, flash_addr=True)`、`do_add_parser`/`do_create`/`do_run`、`require()`、`popen_ignore_int(cmd, **kwargs)`、`check_call()`、`check_call_ignore_sigint()` はHEADの `runners/core.py` に存在し、シグネチャも合う。
- 783103ebf60(v4.2.0): v3.5.0は `args.dt_flash == 'y'` と比較していたが、`_DTFlashAction` がboolを入れるため常に偽だった。HEADは真偽値で判定し、`CONFIG_HAS_FLASH_LOAD_OFFSET` があれば `CONFIG_FLASH_LOAD_OFFSET` を `--addr` に渡す。SPI_burnの `--addr` はフラッシュ先頭からのオフセットなので妥当。
- c3bccd42693(v4.5.0): `run_client()` → `check_call_ignore_sigint()` に追従済み。
- 軽微: `start_iceman()` は `readline()` がブロックするとタイムアウトが効かない。`debug` でも `SPI_burn` を `require` する。
- `boards/common/spi_burn.board.cmake` はv3.5.0から不変。

---

## 6. HALのZephyr統合

結論: **指摘あり**(C-HAL-1 Low、C-HAL-2 未確認)。

### 6.1 ビルド対象 [静的+生成物]

- `SOC_SERIES_TLSR951X` が `HAS_TELINK_DRIVERS` をselect → `tlsr9/` を追加。
- 常時: `sys.c`, `pm.c`, `clock.c`, `analog.c`。条件付き: `SOC_FLASH_TELINK_B91`(flash.c, plic.c, stimer.c)、`PWM_TELINK_B91`(pwm.c)、`SPI_TELINK_B91`(gpio.c)、`I2C_TELINK_B91`(i2c.c)、`IEEE802154_TELINK_B91`(stimer.c, rf.c)、`ENTROPY_TELINK_B91_TRNG`(trng.c)、`ADC_TELINK_B91`(adc.c, gpio.c)。同一ソースの重複指定は1オブジェクトになる(`evidence/hal-objs-*.txt`)。
- HALが参照する `CONFIG_*` のうち、ビルドに効くドライバ系シンボルはすべてHEADに定義あり。SoCシリーズ名の変更(HWMv2)はHALが `CONFIG_SOC_*` を参照しないため影響なし。
- **C-HAL-1**: `CONFIG_BT_B91`(`tlsr9/CMakeLists.txt:15,51,74`、`drivers/B91/flash.c:35,120`)と `ble/` 配下の `CONFIG_B91_BLE_CTRL_*`/`CONFIG_BT_*` はZephyr・HALとも未定義。偽に評価されるだけでビルドは通る。
- v3.5.0指定(38573af)との差分は 0ccfbae(BLE向けPM、CMakeの条件追加)と 4226c7f(Kconfigのコメントアウト)のみ。`drivers/B91/` のRF・周辺ドライバソースは `ext_pm.h` を除き不変。4226c7f がrfドライバのビルドに与える影響は無い。

### 6.2 セクション

- `.ram_code`、`.retention_data`、`.aes_data` は `linker.ld:23-53` でRAM_ILMに配置、`start.S:31-63` でゼロ化/コピー。`.dlm_data` を使うHALソースは無い。`_attribute_text_sec_`(flash.c)は `.text`。[生成物] `rf_tx_pkt`, `rf_set_rxmode`, `delay_us`, `pm_*` がILMに配置されている。

#### C-HAL-2 (未確認の懸念、成立時Critical) `ram_code` 先頭の非整列

- 対象: `soc/telink/tlsr/tlsr951x/linker.ld:33-53`、`start.S:53-63`
- `ram_code` 出力セクションの整列は2で、`. = ALIGN(8)` はセクション内にあるため `_RAMCODE_VMA_START = ADDR(ram_code)` は直前の `retention_data` の終端で決まる。
- [生成物] hello_world・spi_loopback・gpio_basic_api は 0x5c(整列)。無線系6構成は **0x66**、ADC系2構成は **0x5e**(LMAも同様、`evidence/ramcode-alignment-all-builds.txt`)。
- `start.S` のコピーは `lw`/`sw` を4バイト刻みで行うため、これらの構成では非整列ワードアクセスになる。実行時点は `__start` より前で、非整列アクセスを許可する `csrs mmisc_ctl, (1<<8)|(1<<6)`(`arch/riscv/custom/andes/reset.S:157-159`)より前。
- B91のコアがリセット直後に非整列アクセスでトラップするなら起動不能。許容するなら無害。判断材料が無い。
- 分類: 従来からの実装不備の疑い、原因未確定。必要な追加検証: 実機起動、またはコアのデータシートで `mmisc_ctl` の該当ビットのリセット値を確認。起動担当と重複の可能性あり。

---

## 7. 担当外で見つけた事項(起動担当に確認を依頼)

#### C-X-1 (未確認、成立時Critical) AndesリセットコードがILM/DLMを無効化する経路

- 7ee9fd978c0(v4.3.0)でB91のcpuノードに `"andestech,andescore-v5"` が付き、`arch/riscv/custom/andes/reset.S`(`__reset`)がB91でもビルドされる。
- e1dfe8e7fb2(コミット日2026-11-13、どのタグにも未収録)が追加した分岐により、DTに `andestech,ilm`/`andestech,dlm` ノードが無い場合 `nds_lm_disable`(`reset.S:133, 154`)が実行される。B91のDTはILM/DLMを `mmio-sram` で表現している。
- [生成物] hello_world ELFの `__reset`: `csrr t0,0xfc0; and 0xf8000; beqz; csrci 0x7c0,1` と `csrr t0,0xfc1; ...; csrci 0x7c1,1`(`evidence/disasm-boot-entry-reset-hello.txt`)。
- B91はILM(0x0)にram_code、DLM(0x80000)にdata/bss/stackを置く。`micm_cfg`/`mdcm_cfg` がサイズ非0を返し、`milmb`/`mdlmb` のイネーブルが実際にRAMを切り離すなら起動不能。Telinkの "ILM/DLM" がこのCSRで制御されるローカルメモリかどうかは確認できていない。
- 併せて、同じ `__reset` がI/Dキャッシュを有効化する(B91は `CACHE_TYPE` 既定 `EXTERNAL_CACHE`)。

---

## 8. 修正PRの分割案(修正コードは未作成)

| PR | 対象 | 依存 | 検証 | 実機依存 |
|---|---|---|---|---|
| A | C-RF-1 + C-RF-2: ACKの判定・長さを `INCL_FCS` に揃える(RX ISRの最小長、ACK判定長、`b91_handle_ack` のコピー長)。同一関数の同一原因 | なし | 両L2構成のビルド、生成コード確認、実機でACK往復 | 高 |
| B | C-RF-4 + C-RF-7: ACK待ちの戻り値を `-ENOMSG` に、DSN照合と待ち時間 | Aの後が望ましい | 同上 | 中 |
| C | C-RF-3 + C-RF-9: 状態管理(`is_started`、`-ENETDOWN`、stop状態からのtx方針) | なし | OT SED構成で確認 | 高 |
| D | C-RF-5: ACKのFrame Pendingと `ack_fpb` | なし | Thread親+SED子 | 高 |
| E | C-RF-6: フィルタ(宛先無しフレーム) | なし | スキャンでビーコン受信 | 中 |
| F | C-RF-8 + C-RF-13: TX経路の排他とACK待ちフラグの順序 | Cと同じ箇所に触るため順序調整 | 負荷試験 | 高 |
| G | C-RF-10 + C-RF-11: CCA既定値、電力テーブル最小値 | なし(11はhal_telink側の修正が本筋) | RF測定 | 高 |
| H | C-BRD-1/2: ボードyaml・doc | なし | twisterの選択結果 | なし |
| I | C-HAL-1 + C-PM-1: hal_telink CMakeの整理 | hal_telinkリポジトリ | ビルド | なし |
| — | C-RF-12、C-HAL-2、C-X-1 | 実機またはベンダ資料で成否を確定してから | — | 必須 |

---

## 9. 使用したビルド構成(10 / 12、再試行なし、すべて exit 0)

コマンド形式: `cd /root/zephyrproject && ZEPHYR_SDK_INSTALL_DIR=/root/zephyr-sdk-1.0.1 uv run west build -p always -b tlsr9518adk80d -d /home/user/wt/agentC/build-<name> <app> -- <args>`

| # | name | アプリ | 追加引数 |
|---|---|---|---|
| 1 | ot-ncp | `zephyr/samples/net/openthread/coprocessor` | なし |
| 2 | ot-rcp | 同上 | `-DEXTRA_CONF_FILE=rcp.conf` |
| 3 | echo-server-802154 | `zephyr/samples/net/sockets/echo_server` | `-DEXTRA_CONF_FILE=802154.conf` |
| 4 | echo-server-ot | 同上 | `-DEXTRA_CONF_FILE=ot.conf` |
| 5 | buildall-802154 | `zephyr/tests/drivers/build_all/ieee802154` | なし |
| 6 | adc-api | `zephyr/tests/drivers/adc/adc_api` | なし |
| 7 | spi-loopback | `zephyr/tests/drivers/spi/spi_loopback` | なし |
| 8 | gpio-basic-api | `zephyr/tests/drivers/gpio/gpio_basic_api` | なし |
| 9 | adc-dt | `zephyr/samples/drivers/adc/adc_dt` | なし |
| 10 | echo-client-802154 | `zephyr/samples/net/sockets/echo_client` | `-DEXTRA_CONF_FILE=802154.conf` |

- twisterは使わず `west build` で同等の引数を与えた(`CONFIG_BUILD_ONLY_NO_BLOBS=y` 等のtwister固有の追加引数は付けていない)。
- 各構成のログ(`build-<name>.log`)、`.config`(`dotconfig-<name>.txt`)、HALオブジェクト一覧を証拠に保存。
- ホスト実行1回: OT 123c5b2 のソースを `.git` 抜きで一時領域にコピーし、`mac_frame.cpp` + `frame_data.cpp` + テストを `g++` でビルドして実行。先にOT付属CMakeでのビルドを試みたが、モジュールに `third_party/mbedtls/repo` が無く構成失敗したため切り替えた。コピーは削除済み。

## 10. 参照した一次資料

- zephyr HEAD と祖先の履歴: 上記の各ファイル・コミット。`include/zephyr/net/ieee802154_radio.h`(差分は `evidence/radio_h_v350_HEAD.diff`)、`modules/openthread/platform/radio.c`、`subsys/net/l2/ieee802154/`、`subsys/net/lib/config/`、`drivers/interrupt_controller/intc_plic.c`、`scripts/west_commands/runners/{core,spi_burn}.py`、`arch/riscv/custom/andes/`、`arch/riscv/core/cpu_idle.c`、`doc/releases/release-notes-3.7.rst`、`migration-guide-4.5.rst`(コミット差分経由)。
- hal_telink `4226c7f`/`38573af`/`0ccfbae`: `tlsr9/CMakeLists.txt`、`tlsr9/Kconfig`、`tlsr9/common/compiler.h`、`tlsr9/drivers/B91/{rf.c,rf.h,stimer.c,stimer.h,pm.c,flash.c}`、`reg_include/rf_reg.h`。
- OpenThread `123c5b2`(および `4a8d334`, `e4d97681`, `d62167ee`): `src/core/mac/{mac.cpp,mac_frame.cpp,sub_mac.cpp,sub_mac.hpp,data_poll_handler.cpp}`、`src/core/common/frame_data.cpp`、`src/core/radio/radio_frame.{hpp,cpp}`。west.ymlが指定する依存モジュールとして、ピンされたリビジョンの祖先の履歴を参照した(OTコミット 608ab60f0 の特定)。
- 規格・仕様は記憶に基づく引用で、原文との照合はしていない(IEEE 802.15.4のED閾値・macAckWaitDuration・Frame Pending、RISC-V特権仕様のWFI、AndeStar V5のCSR名)。Telinkのデータシート・SDK文書は取得していない。

## 11. 制約に関する申告

- 禁止資料(第三者パッチ、派生FW、Issue/PR本文、fork、既存レビュー記録、`/home/user/zephyr`)の参照: **なし**。upstreamのコミットメッセージとヘッダコメントにIssue番号の記載があったが、Issue自体は開いていない。
- Web検索・Web取得は行っていない。
- 手順上の逸脱1件: `scripts/get_maintainer.py` を一度 `uv run` を介さず直接実行した(`ModuleNotFoundError` で即終了、ファイル変更なし)。以後は `uv run` 経由。
- `/root/zephyrproject` 配下への書込み、git状態の変更は行っていない。
