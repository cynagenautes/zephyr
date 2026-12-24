# Telink B91 サブシステム監査記録

## 0. 状態

| 項目 | 内容 |
|---|---|
| 最終更新 | 2026-12-24 (UTC)、最終版 (全領域の調査と独立反証が完了) |
| 進捗 | 完了。監査対象の全ファイルに構成A・Cの判定を付けた。Critical 1 件と High 2 件は独立反証で支持、High 候補 1 件 (USB-1) は Medium へ変更 |
| 検証予算の使用量 | ビルド 63 / 80、テスト実行 30 / 120、同一条件の再試行は最大 2 回 (台帳は 11 章) |
| 次の作業 | なし。再開する場合は 10 章の未確認事項と実機確認項目から着手する |
| 作業ブランチ | `claude/kind-davinci-87wsgc` (cynagenautes/zephyr) |

### 環境の再構築手順

作業ツリーはコンテナ内の `/home/user/b91-audit` (リポジトリ外、揮発) に置いた。再開時は次の手順で再構築する。

```bash
mkdir -p /home/user/b91-audit && cd /home/user/b91-audit
uv venv venv && . venv/bin/activate && uv pip install west
# 構成A (wsA) と構成C (wsC) のZephyrを指定SHAで取得
for ws in wsA:7823374e872145b5bd018bfe447839eb36042611 wsC:25a3404639c4f7c2ac669cfb57a84a9edcf64143; do
  d=${ws%%:*}; sha=${ws##*:}
  mkdir -p $d/zephyr && (cd $d/zephyr && git init -q && git remote add origin https://github.com/zephyrproject-rtos/zephyr \
    && git fetch -q --depth 1 origin $sha && git checkout -q FETCH_HEAD)
  (cd $d && west init -l zephyr && west update --narrow -o=--depth=1 hal_telink mcuboot mbedtls zcbor cmsis hal_nordic)
done
(cd wsC && west update --narrow -o=--depth=1 tf-psa-crypto)   # 構成CのMCUbootビルドに必要
# 構成AのMCUbootを v2.2.0 に差し替え、構成BのMCUbootを別ディレクトリへ
(cd wsA/bootloader/mcuboot && git fetch -q --depth 1 https://github.com/zephyrproject-rtos/mcuboot 2d61c318933819a0f4954fb2a5a957a62c6128ce && git checkout -q FETCH_HEAD)
mkdir mcuboot-B && (cd mcuboot-B && git init -q && git remote add origin https://github.com/zephyrproject-rtos/mcuboot \
  && git fetch -q --depth 1 origin 346f7374ff4467e40b5594658f8ac67a5e9813c9 && git checkout -q FETCH_HEAD)
uv pip install -r wsC/zephyr/scripts/requirements-base.txt -r wsC/zephyr/scripts/requirements-build-test.txt \
  -r wsC/zephyr/scripts/requirements-run-test.txt -r wsA/zephyr/scripts/requirements-base.txt \
  -r wsC/bootloader/mcuboot/scripts/requirements.txt
# SDK 0.17.0 / 1.0.1 (minimal + riscv64-zephyr-elf + hosttools)。sha256.sum で検証済み
#   https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v0.17.0/{zephyr-sdk-0.17.0_linux-x86_64_minimal.tar.xz,toolchain_linux-x86_64_riscv64-zephyr-elf.tar.xz,hosttools_linux-x86_64.tar.xz}
#   https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v1.0.1/{zephyr-sdk-1.0.1_linux-x86_64_minimal.tar.xz,toolchain_gnu_linux-x86_64_riscv64-zephyr-elf.tar.xz,hosttools_linux-x86_64.tar.xz}
#   0.17.0: toolchain を zephyr-sdk-0.17.0/ 直下へ展開、hosttools は ./zephyr-sdk-x86_64-hosttools-standalone-0.9.sh -y -d $PWD
#   1.0.1 : toolchain を zephyr-sdk-1.0.1/gnu/ へ展開、hosttools は hosttools/zephyr-sdk-x86_64-hosttools-standalone-0.10.sh -y -d $PWD/hosttools
apt-get update && apt-get install -y gcc-multilib    # native_sim (32bit) 用
```

環境変数 (構成A/B は `envA.sh`、構成C は `envC.sh` として保存していた内容):

```bash
# 構成A/B
. /home/user/b91-audit/venv/bin/activate
export ZEPHYR_TOOLCHAIN_VARIANT=zephyr
export ZEPHYR_SDK_INSTALL_DIR=/home/user/b91-audit/sdk/zephyr-sdk-0.17.0
export ZEPHYR_BASE=/home/user/b91-audit/wsA/zephyr
export PATH=$ZEPHYR_SDK_INSTALL_DIR/sysroots/x86_64-pokysdk-linux/usr/bin:$PATH
# 構成C
export ZEPHYR_SDK_INSTALL_DIR=/home/user/b91-audit/sdk/zephyr-sdk-1.0.1
export ZEPHYR_BASE=/home/user/b91-audit/wsC/zephyr
export PATH=$ZEPHYR_SDK_INSTALL_DIR/hosttools/sysroots/x86_64-pokysdk-linux/usr/bin:$PATH
```

## 1. 対象と構成

| 構成 | Zephyr | MCUboot | hal_telink | SDK | 位置付け |
|---|---|---|---|---|---|
| A | v4.1.0 (7823374e) | v2.2.0 (2d61c318) | 4226c7fc | 0.17.0 | 主要監査対象 |
| B | v4.1.0 (7823374e) | 346f7374 (v4.1.0 の west.yml 指定版) | 4226c7fc | 0.17.0 | 対照 |
| C | 4.5.99 (25a34046) | 40b6c74e (west.yml 指定版) | 4226c7fc | 1.0.1 | 主要監査対象 |

評価対象ボードは tlsr9518adk80d (Telink TLSR951x/B91、RISC-V)。実機は利用していない。

独立性の扱い: Issue、PR、コミット履歴、第三者パッチ、派生FW、既存の監査記録、forkの他ブランチは参照していない。ソースは指定SHAを depth 1 で取得したため履歴を持たない。

## 2. 判定一覧

| 監査対象 | 構成A | 構成C | 根拠 |
|---|---|---|---|
| drivers/flash/soc_flash_b91.c | 指摘あり (FL-1〜FL-7、関連 MB-4) | 指摘あり (同左。同一ソース、対象ビルドの機械語も同等) | 4.1 節 |
| subsys/usb/device/usb_transfer.c | 指摘あり (USB-3、USB-10、USB-12 の一部) | 指摘あり (同左。同一ファイルで、依存先の差分は挙動に影響しない) | 4.3 節。モック UDC で両構成とも同じ結果 |
| subsys/usb/device/class/cdc_acm.c | 指摘あり (USB-1、2、4、5、6、7、8、9、11) | 指摘あり (USB-1、2、4、5、7、8、9、11)。USB-6 は実行で解消を確認 | 4.3 節 |
| drivers/console/uart_mcumgr.c | 指摘あり (MGR-1、2、4、5、6、7、9。呼び出し先に MGR-3) | 指摘あり (MGR-1、4、5、8、9)。MGR-2、MGR-6 は実行で解消を確認、MGR-7 は機能変更 (未実行) | 4.4 節。フレーム形式は両構成で仕様適合 |
| include/zephyr/drivers/console/uart_mcumgr.h | 指摘あり (HDR-1、Low のみ) | 指摘あり (HDR-1、Low のみ) | 4.4 節。両構成の差分は Doxygen の1行のみ |
| drivers/console/Kconfig | 指摘あり (KC-1、2、3、5) | 指摘あり (KC-1、3、5)。KC-2 は help の改訂で文書上は解消、KC-4 は移行上の注意 | 4.5 節 |
| subsys/logging/backends/log_backend_uart.c | 指摘あり (LOG-1、LOG-2 は Low、MGR-5/LOG-3 は統合問題) | 指摘あり (同左。LOG-5 は B91 非該当の未確認懸念) | 4.5 節。ポーリング経路は既存テストが両構成で pass |
| MCUboot boot/zephyr/main.c | 指摘あり (MB-1 が Critical。MB-5、MB-6。関連する統合問題 MB-3、MB-4、MB-7) | 指摘あり (MB-2 が High でビルド不能。MB-6。関連する統合問題 MB-3、MB-4、MB-7、MB-8)。MB-1 はコード上解消 (逆アセンブルで確認、未実行)、MB-5 は修正済みコードを確認 | 4.6 節 |
| hal_telink tlsr9/CMakeLists.txt | 指摘あり (Low のみ: HAL-3、HAL-4。include の公開方法は潜在要因) | 指摘あり (MB-2/HAL-1 が High。HAL-3、HAL-4) | 4.2 節 |

## 3. 指摘一覧

| ID | 重大度 | 分類 | 構成 | 概要 | 状態 |
|---|---|---|---|---|---|
| MB-1 | Critical | バージョン固有 (MCUboot) | A、B | RISC-V 用 do_boot() が固定アドレス 0xBE030000 へイメージをコピーしてジャンプする。B91 では起動不能 | 確認済み (逆アセンブル)。反証: 支持 |
| MB-2 | High | リポジトリ間統合 (MCUboot × hal_telink) | C | `<watchdog.h>` の同名ヘッダ衝突により tlsr9518adk80d 向け MCUboot と、MCUboot の bootutil を使うアプリ (img_mgmt など) がビルド不能 | 確認済み (ビルド失敗)。反証: 支持 |
| MB-3 | Medium | ハードウェア固有 (Zephyr soc/telink) | A、B、C | MCUboot 自身のリンク領域が boot_partition (64 KB) で制限されず、超過してもビルドが通る | 確認済み (79,070 B のイメージがリンク成功) |
| MB-4 (FL-X1) | High | リポジトリ間統合 (MCUboot × Zephyr のドライバ・DTS) | A、B、C | MCUboot の最大セクタ数が 128 にフォールバックする一方、Flash ドライバは 256 B ページを報告するためスロットは 1792 セクタとなり、既定構成の MCUboot はどのイメージも起動しない | 確認済み (設定値はビルド、挙動は native_sim のモデルで構成A・C)。反証: 支持 |
| MB-5 | Low | バージョン固有 (MCUboot) | A、B | boot_log_sem の初期値が 1 のため、遅延ログモードでログスレッドの終了を待たずにジャンプする | 確認済み (コード)。構成Cでは修正済みコードを確認 |
| MB-6 | Low | 共通 (MCUboot) | A、B、C | boot_console_init() の失敗が無視される経路がある | 確認済み (コード) |
| MB-7 | Medium | 共通 (MCUboot RISC-V経路) | A、B、C | RISC-V の制御移譲では USB 停止、タイマ停止、キャッシュ無効化が行われない | 共通実装は確認済み、B91 への影響は未確認の懸念 |
| MB-8 (FL-X2) | Low | バージョン固有 (Zephyr boards/telink) | C | `CONFIG_FLASH_LOAD_OFFSET` が絶対アドレス 0x20010000 になり、`west flash --dt-flash y` が書き込みオフセットとして渡す | 値は確認済み、書き込みツールの挙動は未確認 |
| FL-1 | Medium | 共通 (Zephyr ドライバ) | A、C | Flash の排他が待たずに `-EACCES` を返す | 確認済み (モデル) |
| FL-2 | Medium | 共通 (Zephyr ドライバ) | A、C | Flash 上のソースからの書き込みが `k_malloc(len)` に依存し `-ENOMEM` になる | 確認済み (モデル) |
| FL-3 | Low | 共通 (Zephyr ドライバ) | A、C | 範囲検査の 32 bit 桁あふれ | 確認済み (モデル、逆アセンブル) |
| FL-4 | Low | 共通、ハードウェア固有 | A、C | 失敗を検出できず常に 0 を返す。書き込み保護を管理しない | コードは確認済み、実害は未確認 |
| FL-5 | Medium | ハードウェア固有、意図された制限 | A、C | Flash 操作の全区間が割り込み禁止 (read は len 全体) | 構造は確認済み、時間は未確認 |
| FL-6 | Low | ハードウェア固有、設計 | A、C | 消去単位 256 B のレイアウトが settings/NVS、stream_flash、MCUboot に波及 | 設定値は確認済み、チップ対応は未確認 |
| FL-7 | Low | 文書、DT | A、C | Flash 容量・品種の記述不一致、erase-block-size 未定義 | 確認済み |
| FL-8 | (なし) | ハードウェア固有 | A、C | 書き込み後に XIP マップを直接読む場合の D-cache 不整合 | 未確認の懸念 |
| USB-1 | Medium | 共通 (Zephyr Legacy CDC ACM) | A、C | TX が送信中のリングバッファ領域を転送完了前に解放し、未送信データが後続の poll_out で上書きされる | 確認済み (モック UDC)。反証: 重大度変更 (High 候補 → Medium) |
| USB-2 | Medium | 共通 | A、C | 保留中の IN 転送がリセットでキャンセルされると未構成のまま tx_ready が立ち、再構成後に割り込み駆動 TX が停止する | 確認済み (モック UDC) |
| USB-3 | Medium | 共通 | A、C | usb_transfer のエンドポイント検索がキャンセル済みスロットを拾い、完了通知が失われてエンドポイントが恒久 busy になる | 確認済み (モック UDC) |
| USB-4 | Medium | 共通 | A、C | hw-flow-control 有効かつ未構成で、TX リング満杯時に poll_out が永久にブロックする | 確認済み (モック UDC) |
| USB-5 | Medium | 共通 (主因は usb_device.c) | A、C | SET_CONFIGURATION(0) で Address 状態に戻らず、CDC ACM は構成値を確認しない | 確認済み (モック UDC) |
| USB-6 | Low | バージョン固有 | A | DCD 設定時の SERIAL_STATE 通知が定数 | 確認済み。構成Cは実行で解消を確認 |
| USB-7 | Low | 共通 | A、C | 通知の wIndex と Call Management の bDataInterface が固定値 | 確認済み |
| USB-8 | Low | 共通 | A、C | uart_line_ctrl_set() が最大 100 ms ビジーウェイトし、失敗しても 0 を返す | 確認済み |
| USB-9 | Low | 共通 | A、C | SET_LINE_CODING の wLength を検査しない | 確認済み |
| USB-10 | Low | 共通 | A、C | usb_transfer(READ) が開始失敗を返してもスロットが残る | 確認済み |
| USB-11 | Low | 共通 | A、C | usb_transfer() の戻り値を無視。既定の 4 スロットでは CDC ACM の3インスタンス目の RX が停止する | 構成Aは確認済み、構成Cは静的確認 |
| USB-12 | Low | 共通 | A、C | その他の軽微な問題 (未初期化変数のループ条件など) | 静的確認のみ |
| HAL-1 | (MB-2 に統合) | リポジトリ間統合 | C | hal_telink がドライバディレクトリ全体をグローバル include path に公開 | MB-2 を参照 |
| HAL-2 | Medium | 共通 (最適化レベル依存、hal_telink) | A、C | -O0 ビルドで Flash 操作の RAM コードが Flash 上の関数を呼ぶ | 配置は確認済み、実機症状は未確認 |
| HAL-3 | Low | 意図された制限、保守性 | A、C | 未定義の `CONFIG_BT_B91` と到達不能な `CONFIG_PM` の分岐が存在しないライブラリを参照 | 確認済み |
| HAL-4 | Low | 保守性 | A、C | HAL ソースの選択が gc-sections に依存、重複列挙 | 確認済み |
| MGR-1 | Medium | 共通 (Zephyr MCUmgr) | A、B、C | RX バッファ (既定2個) を超える行が1回のコールバックで届くと要求全体が無言で破棄される | 確認済み (モック)。B91 + CDC-ACM での頻度は推測 |
| MGR-2 | Medium | バージョン固有 | A、B | 受信 ISR が「割り込み保留かつ RX データなし」で無限ループする | 確認済み (モック)。構成Cは実行で解消を確認 |
| MGR-3 | Medium | バージョン固有 | A、B | serial_util.c の長さフィールドの下限検査漏れ (メモリ安全性) | 確認済み (native_sim)。構成Cは実行で解消を確認 |
| MGR-4 | Medium | 共通 | A、B、C | 送信経路が poll_out の欠落を検出できず、破棄型の poll_out では応答が黙って切れる | 確認済み (モデル)。CDC-ACM 実体では未確認 |
| MGR-5 (LOG-3、KC-3) | Medium | 共通、統合 | A、B、C | コンソール、ログ、SMP が同一 UART を共有でき、応答フレームがログ行の途中に入る。排他ガードなし | 確認済み (.config とモデル) |
| MGR-6 | Low | バージョン固有 | A、B | 改行のない雑音の後、最初の正当なフレームが失われる | 確認済み。構成Cは実行で解消を確認 |
| MGR-7 | Low | バージョン固有 | A、B | async 経路の RX タイムアウト 0、停止後に再開しない | 静的確認。B91 非該当 |
| MGR-8 | Low | バージョン固有 | C | raw プロトコルで確保失敗時に NULL を参照し得る | ツリー内の利用者では到達しないことを実行で確認 |
| MGR-9、HDR-1 | Low | 共通 | A、C | ヘッダの契約記述と実装の不一致、登録失敗が通知されない | 静的確認 |
| KC-1、KC-5 | Low | 共通 | A、C | UART_MCUMGR に chosen ノードと SERIAL_SUPPORT_INTERRUPT への依存がない | 構成Aはビルドで確認、構成Cは静的確認 |
| KC-2 | Low | バージョン固有 (文書) | A | RX_BUF_COUNT の help の関係式が誤り | 確認済み |
| KC-4 | (移行上の注意) | バージョン固有、意図された変更 | C | MCUMGR_TRANSPORT_UART が UART_MCUMGR を select しなくなった | ビルドで確認 |
| LOG-1、LOG-2 | Low | 共通 | A、C | デバイス準備確認がアサートのみ、async 経路のエラー処理 | 静的確認。async は B91 非該当 |
| LOG-5 | Low | バージョン固有 | C | PM ランタイムの取得がログスレッドの通知に移動 | 未確認の懸念。B91 非該当 |

## 4. 領域別詳細

### 4.1 Flash (drivers/flash/soc_flash_b91.c)

soc_flash_b91.c と hal_telink は構成A・Cでバイト一致 (diff で確認)。行番号は両構成共通。ドライバ論理はホスト用モデル (無改変のドライバソース + モック HAL、`gcc -m32`) で、RAM コードの配置は tlsr9518adk80d 向けビルドの逆アセンブルで検証した。モデルは割り込み、XIP 停止、タイミングを扱わない。

#### FL-1: 排他が待たずに -EACCES を返す

- 重大度: Medium。分類: 共通 (A・C 同一ソース)。リポジトリ: zephyrproject-rtos/zephyr (7823374e、25a34046)。
- ファイルと行: drivers/flash/soc_flash_b91.c 86-88 行 (erase)、139-141 行 (write)。`k_sem_take(&dev_data->write_lock, K_NO_WAIT)` が失敗すると `-EACCES` を返す。read (175-194 行) はセマフォを取らない。
- 発生条件: あるスレッドが複数ステップの erase (90-113 行のループ) または複数ページの write (HAL の flash_write_page() はページごとに割り込みを再許可する。tlsr9/drivers/B91/flash.c 185-194 行) の途中でプリエンプトされ、別スレッドが flash_write()/flash_erase() を呼ぶ。
- 影響: 後から呼んだ側が即座に失敗する。例: img_mgmt がスロットを消去している間に、ワークキューから settings/NVS の保存 (キーマップなど) が走ると保存が失敗する。`-EACCES` は書き込み保護を示す慣例のため、原因の切り分けも難しい。
- 根本原因: ドライバ内にブロックする処理がないのに、待ち合わせではなく失敗を選んでいる。
- 仕様上の根拠: include/zephyr/drivers/flash.h の flash_write()/flash_erase() は同時呼び出しの扱いを明文化していない (構成A: 258-273 行、構成C: 369-384 行)。厳密な契約違反ではなく、ドライバが直列化することを前提にした上位層 (flash_map、NVS、settings、img_mgmt) との不整合である。
- 検証結果: モデルで erase の HAL ステップ中に別コンテキストから write を発行し、`erase rc=0, concurrent write rc=-13` を観測。実機での発生頻度は未確認。
- 構成Cでの状態: 存在 (同一ソース)。
- 修正提案先: zephyrproject-rtos/zephyr (ドライバ)。スレッドコンテキストでは待つ方針が妥当。

#### FL-2: Flash 上のソースからの書き込みが k_malloc(len) に依存する

- 重大度: Medium。分類: 共通。
- ファイルと行: soc_flash_b91.c 143-158 行。drivers/flash/Kconfig.b91 4-12 行 (ヒープへの依存宣言なし)。
- 発生条件: `data` が XIP 領域 (0x20000000 から Flash サイズ分) を指し、かつヒープが無い、`len` が空きヒープを超える、または断片化している場合。ボード既定は `CONFIG_HEAP_MEM_POOL_SIZE=4096` のため、約 4 KB を超える一括書き込みは必ず `-ENOMEM` になる。
- 影響: rodata 上の定数を直接保存する呼び出しが失敗する (settings_save_one() や nvs_write() に const データを渡す場合など)。MCUboot のスワップは RAM バッファ経由のため影響しない。
- 根本原因: HAL の flash_write_page_ram() は XIP 停止中にソースを読むため Flash 上のバッファを渡せない (tlsr9/drivers/B91/flash.c 162-179 行)。ドライバはその回避にページ単位の固定バッファではなく全長の動的確保を使っている。
- 仕様上の根拠: flash.h の flash_write(): "All flash drivers support a source buffer located either in RAM or SoC flash, without alignment restrictions on the source address." (構成A: 261-262 行、構成C: 372-373 行)。
- 検証結果: モデルで、ヒープ 4096 のとき 100 バイトは成功、5000 バイトは `-12`、ヒープ 0 では 16 バイトでも `-12`。失敗後にセマフォが解放されることも確認。
- 構成Cでの状態: 存在。
- 修正提案先: zephyrproject-rtos/zephyr (ページ単位のバウンスバッファで分割書き込みにする方針)。

#### FL-3: 範囲検査の 32 bit 桁あふれ

- 重大度: Low。到達には呼び出し側が約 4 GB の `len` を渡す必要があり、flash_area 経由の呼び出しは事前に境界を検査する。ただし結果は破壊的。分類: 共通。
- ファイルと行: soc_flash_b91.c 39-52 行 (`(offset + len) > FLASH_SIZE`)、67 行 (`int page_nums = len / PAGE_SIZE`)。
- 発生条件: `offset + len` が 2^32 を超えて折り返す引数 (例: offset=0x1000、len=0xFFFFF800)。
- 影響: read/write は 4 GB 近い長さで HAL を呼び RAM を破壊する。erase は 64 KB 単位の消去を続け、HAL は 24 bit アドレスしか送らないため (flash.c 96-104 行)、1 MB デバイスでは折り返して全領域を消去する。
- 検証結果: 構成A・Cのビルドの逆アセンブルで 32 bit の加算と比較を確認。モデルでは read/write が `rc=0` で HAL に `len=0xfffff800` を渡し、erase(0x1000, 0xFFFFF000) が 1 MB 全域を消去した。
- 構成Cでの状態: 存在。
- 修正提案先: zephyrproject-rtos/zephyr (桁あふれしない境界検査)。

#### FL-4: 失敗を検出できず常に 0 を返す。書き込み保護を管理しない

- 重大度: Low (未確認の懸念を含む)。分類: 共通 (ドライバ) とハードウェア固有 (HAL の API 形状)。
- ファイルと行: soc_flash_b91.c 94、99、104、109、161、191 行 (戻り値のない HAL 関数を呼び、無条件に 0 を返す)。HAL flash.c 110-125 行 (flash_wait_done() は 10,000,000 回のループで打ち切り、結果を返さない)。flash_b91_init() (55-62 行) は JEDEC ID の確認も保護解除も行わない。
- 仕様上の根拠: flash.h: "Any necessary write protection management is performed by the driver write implementation itself." (構成A: 266-267 行、構成C: 377-378 行)。HAL には flash_lock()/flash_unlock() があるがドライバは使わない。
- 影響: 保護ビットが立っている個体、タイムアウト、未消去領域への書き込みで、処理が行われなくても成功を返す。
- 検証結果: コード確認のみ。保護ビットによる実害は未確認 (実機とデータシートが必要)。
- 修正提案先: zephyrproject-rtos/zephyr (初期化時の確認、書き込み後のステータス確認)。HAL の戻り値追加は hal_telink。

#### FL-5: Flash 操作の全区間が割り込み禁止

- 重大度: Medium (キースキャン、USB、無線のタイミングに直結するため)。分類: ハードウェア固有、意図された制限。
- ファイルと行: HAL tlsr9/drivers/B91/flash.c 136-147、162-179、204-224、259-325 行 (plic_enter_critical_sec() から flash_wait_done() の完了まで)、plic.c 36-67 行、core.h 80-99 行、flash.c 44-48 行 (`preempt_en = 0` 固定)。
- 確認した構造: erase は1コマンド (ページ、セクタ、32K、64K) の完了待ちまで、write は1ページ (最大 256 B) の完了待ちまで、read は `len` 全体を1回の割り込み禁止区間で処理する。read は分割されない。
- 未確認: 1回の禁止時間。Flash 品種のデータシートを取得できず、消去・書き込み時間は不明。
- 根本原因: XIP 中の Flash へコマンドを発行している間は Flash 上のコード (ISR を含む) を実行できない。HAL には RAM 上の高優先 ISR だけを通す仕組み (flash_plic_preempt_config()) があるが、Zephyr のドライバは使っていない。
- 仕様上の根拠: Flash API に割り込み禁止時間の規定はない。
- 修正提案先: まず文書化 (Zephyr のボード文書)。read の分割は Zephyr のドライバ。HAL の preempt 機構の活用は実機評価が前提。

#### FL-6: 消去単位 256 B のページレイアウトの波及

- 重大度: Low (単体では欠陥と断定できない。MB-4 の一因)。分類: ハードウェア固有、設計上の選択。
- ファイルと行: soc_flash_b91.c 80-83 行 (erase の整列条件が 256)、107-112 行 (flash_erase_page())、207-210 行 (`pages_size = PAGE_SIZE`、1 MB で 4096 ページ)。HAL flash.h 33 行 (`PAGE_SIZE 256`)、66 行 (`FLASH_PAGE_ERASE_CMD = 0x81, //caution: only P25Q40L support this function`)。
- 確認した事実:
  - 消去の分解は要求範囲と厳密に一致する (モデル、ランダム 3000 ケース)。slot0 は 64K × 7、storage は 4K × 11。
  - settings の NVS バックエンドは「ページサイズ × `CONFIG_SETTINGS_NVS_SECTOR_SIZE_MULT`」をセクタサイズにする。既定 (MULT=1、COUNT=8) では 256 B × 8 = 2 KB しか使わず、1エントリのデータ長上限も約 220 B になる。44 KB の storage パーティションを使うには明示設定が必要。
  - `CONFIG_IMG_ERASE_PROGRESSIVELY` を使うと 256 B 単位の消去が 1 スロットで 1792 回になる。
  - MCUboot から見たスロットのセクタ数は 1792 (MB-4)。
- 未確認: 実装されている Flash 品種が 0x81 (256 B ページ消去) に対応するか。ツリー内の記述 (HAL のコメントは P25Q40L のみ、HAL の既知品種は P25Q80U、ボードの Kconfig コメントは P25Q16) が一致しない。非対応品では 4 KB 未満の消去が黙って失敗する (FL-4 により検出できない)。
- 修正提案先: zephyrproject-rtos/zephyr。4 KB セクタへ統一するか、256 B を維持して DT、文書、MCUboot 設定を合わせるかは、品種の確定後に判断する。

#### FL-7: Flash 容量・品種の記述不一致

- 重大度: Low。分類: 文書、DT。
- boards/telink/tlsr9518adk80d/doc/index.rst は 1 MB、Kconfig.defconfig 15-18 行のコメントは P25Q16 (16 Mbit)、DT は 1 MB、HAL の既知品種は P25Q80U (8 Mbit)。telink_b91.dtsi の flash ノードに `erase-block-size` がない (構成A: 64-67 行、構成C: 102-105 行)。
- 修正提案先: zephyrproject-rtos/zephyr。

#### FL-8 (未確認の懸念): 書き込み後に XIP マップを直接読む場合の D-cache 不整合

ドライバは SPI コマンドで書き込み、キャッシュを無効化しない。ドライバの read は SPI コマンド経由のため影響しない。0x20000000 のマップを直接読むコードが、直前に同じ領域を読んでいた場合に古い値を読む可能性がある。標準のフロー (flash_area、NVS、MCUboot) は該当しない。XIP 領域がキャッシュ対象かどうかを含め実機確認が必要。重大度は付けない。

#### 問題なしと判断した点

- 長さ 0 の read/write/erase は 0 を返す。非整列の erase は `-EINVAL`。
- 書き込みはページ境界で分割される (HAL flash.c 180-195 行)。非整列オフセットからの 5000 バイトの書き込みと読み戻しが一致 (モデル)。
- erase は要求範囲を超えて消さない (モデル)。
- flash_parameters (write_block_size=1、erase_value=0xff) とレイアウト (4096 × 256 B) は DT と一致。
- 既定の最適化 (-Os) と -Og では、Flash 操作の RAM コードは RAM 内で完結する (構成A・Cのビルドで Flash アドレスへの呼び出し 0 件)。
- read がセマフォを取らない点は、HAL の read が割り込み禁止で1回に完結するため、単一コアではデータ競合にならない。
- flash_get_size() はドライバ未実装で `-ENOSYS` になるが、任意 API であり B91 向けの呼び出し元もないため欠陥としない。

#### 構成Cでの依存先の変化

| 変化 | 評価 |
|---|---|
| パーティションが `zephyr,mapped-partition` になった | ドライバは soc_nv_flash ノードの reg だけを参照し影響なし。フラッシュマップのオフセットは構成Aと一致。副作用は MB-8 |
| SoC が Andes 共通コードへ移行 | キャッシュは構成Aと同じく有効 (`CONFIG_ICACHE=y`、`CONFIG_DCACHE=y`) |
| SDK 1.0.1 (GCC 14) | RAM 関数から Flash への呼び出しなし。範囲検査の機械語は構成Aと同一 |
| MCUboot 40b6c74e | MB-2 (ビルド不能)。MB-4 は構成Aと同じ |
| Kconfig の改名、mbedtls の更新 | hal_telink が参照するシンボルに変更なし |

### 4.2 hal_telink (tlsr9/CMakeLists.txt)

#### HAL-1: グローバル include path による同名ヘッダの衝突

MB-2 と同一の根本原因であり、指摘としては MB-2 に統合する。hal_telink 側の要因は tlsr9/CMakeLists.txt 9-12 行の `zephyr_include_directories()` で、flash.h、gpio.h、i2c.h、spi.h、uart.h、pwm.h、adc.h、timer.h、clock.h、sys.h、core.h、types.h、watchdog.h など 58 個の一般的な名前のヘッダが Zephyr の全コンパイル単位から見える。tlsr9/drivers/B91/watchdog.h は自己完結していない (`sys_clk` を使うが clock.h を include しない)。構成A・Bでは衝突する参照が MCUboot 側にないため顕在化しないが、要因自体は全構成に共通する。Flash 担当は、構成Cで IMG_MANAGER を有効にした hello_world のビルド失敗と、同じ設定の構成Aでの成功を確認した。Zephyr、MCUboot、mbedtls、zcbor を対象にした検索では、HAL 側に解決される同名 include は構成Cの MCUboot の watchdog.h 3箇所だけだった。

#### HAL-2: -O0 ビルドで RAM コードが Flash 上の関数を呼ぶ

- 重大度: Medium (限定条件。実機での症状は未確認)。分類: 共通 (最適化レベル依存)。リポジトリ: zephyrproject-rtos/hal_telink 4226c7fc。
- ファイルと行: tlsr9/drivers/B91/flash.c 70-73 行 (`static inline int flash_is_busy(void)`、セクション属性なし)、110-125 行 (flash_wait_done() が CS を low にしたまま flash_is_busy() を繰り返し呼ぶ)、gpio.h 252-255 行 (gpio_get_level()、属性なし)、mspi.h 113-118 行 (mspi_stop_xip() が gpio_get_level() を呼ぶ)。
- 発生条件: `CONFIG_NO_OPTIMIZATIONS=y`。インライン展開されない static inline 関数が Flash 側の .text に実体化される。
- 検証結果: 構成Aの -O0 ビルドで、RAM 上の flash_wait_done から Flash 上の flash_is_busy (0x2000ae8e) への呼び出し、mspi_stop_xip から gpio_get_level (0x2000ae46) への呼び出しを確認。-Os と -Og (構成A)、-Os (構成C) では 0 件。構成Cの -O0 ビルドは未実施 (HAL は同一)。
- 影響: XIP 停止中 (手動 SPI トランザクション中) に Flash 上の命令をフェッチすることになる。コントローラの挙動は資料がなく未確認だが、ハングや例外が想定される。I-cache に載っていれば顕在化しない可能性もある。
- 根本原因: RAM 実行が必須の経路にある関数の一部に ram_code 属性 (または always_inline) が付いていない。CMakeLists.txt の問題ではない。
- 修正提案先: zephyrproject-rtos/hal_telink。

#### HAL-3: 到達不能な分岐と存在しないライブラリの参照

- 重大度: Low。分類: 意図された制限 (BLE 無効化)、保守性。
- ファイルと行: tlsr9/CMakeLists.txt 15-17、47-48、50-71、73-86 行。tlsr9/Kconfig 4-6 行。
- 確認した事実: `CONFIG_BT_B91` は構成A・Cの Zephyr にも hal_telink の有効な Kconfig にも定義がない。`CONFIG_PM` は `HAS_PM` に依存し、telink の SoC は select しないため有効化できない。tlsr9/ble/proj_lib/lib/ は空で、CMake が参照する liblt_9518_zephyr.a と liblt_9518.a は存在しない。CMake が参照する他の Kconfig シンボルは両構成で定義されている。77 行の `if(${ZEPHYR_TOOLCHAIN_VARIANT} STREQUAL "zephyr")` は変数が空だと CMake エラーになる書き方だが到達しない。
- 影響: upstream では無害。この HAL リビジョンでは BLE と低消費電力 (PM) を使えないことが、キーボードFWの前提情報になる。派生ツリーで `BT_B91` や `HAS_PM` を有効にするとリンクエラーになる。
- 修正提案先: zephyrproject-rtos/hal_telink (優先度は低い)。

#### HAL-4: ソース選択の脆さ

- 重大度: Low。分類: 保守性。
- ファイルと行: tlsr9/CMakeLists.txt 18-20 行 (pm.c、clock.c、analog.c を無条件に追加)、23-25、37、48 行 (stimer.c の重複)、31、45 行 (gpio.c の重複)、34 行。
- 確認した事実: i2c.c は gpio.c に、analog.c と clock.c の一部の関数は stimer.c に依存するが、CMake の条件はこれを満たさない組み合わせを許す。該当する関数は Zephyr のドライバから呼ばれず、`--gc-sections` で破棄されるためリンクは通る (I2C だけを有効にした構成と Flash 無効の構成で確認)。全 B91 ドライバを有効にした構成は構成A・Cともビルドできる。`.ram_code` は関数単位に分割されないため、未使用の RAM 関数も ILM に常駐する。
- 影響: 現状は実害なし。アプリが HAL の未使用関数を直接呼ぶと、構成によって未定義参照になる。
- 補足: usbhw.c、uart.c、spi.c、timer.c はどの構成でもコンパイルされない。派生ツリーで USB を使うには HAL 側の CMake への追加が必要になる (対象外のため影響の記録のみ)。
- 修正提案先: zephyrproject-rtos/hal_telink (優先度は低い)。

### 4.3 USB (usb_transfer.c、cdc_acm.c)

upstream に B91 用の USB デバイスコントローラがないため、legacy の usb_dc API を実装したモック UDC を native_sim にリンクし、対象ツリーの無改変の usb_device.c、usb_transfer.c、cdc_acm.c を動かして検証した。以下の「確認済み」はこのモック上での実行による再現を指し、B91 への影響はすべて推測である。

- usb_transfer.c と usb_transfer.h は構成A・Cでバイト同一。cdc_acm.c の論理差分は DCD 通知の1行 (USB-6) だけで、ほかは ring_buf API の置換と体裁の変更である。
- 構成Cでは Legacy スタックに非推奨の指定が付いた (Kconfig の `select DEPRECATED`、API の `__deprecated`)。構成Cの doc (doc/services/connectivity/usb/device/usb_device.rst 28-31 行) は v4.5.0 で削除と書いているが、4.5.99 (25a34046) の時点でコード、テスト、サンプル (samples/subsys/usb/legacy/) は残っている (loopback クラスだけ削除)。drivers/usb/device/ のドライバ一覧は両構成で同じである。
- 既存テスト tests/subsys/usb/device は native_sim で構成A・Cとも 5/5 pass。
- モックの仮定: usb_dc_ep_write() は1回につき wMaxPacketSize までコピーして受理する。OUT は usb_dc_ep_read_continue() まで NAK を保持する。コールバックの文脈はスレッド文脈が既定で、ISR 文脈は irq_offload() とタイマで模擬した。native_sim は模擬時間で動く。

#### USB-1: CDC ACM の TX が送信中のリングバッファ領域を転送完了前に解放する

- 重大度: Medium。調査担当は High 候補としたが、独立反証の結果を受けて Medium とした。既定構成 (hw-flow-control 無効) で上書きが起きるのは、正しい実装でもデータの破棄が避けられない過負荷時とホスト停止時に限られ、欠陥の実害は「新しいデータの破棄」が「送信中の古いデータの欠落と重複・逆順」に変わる点である (Medium の下限)。hw-flow-control 有効時は「満杯ならブロックして欠落させない」という契約が、書き込みが排出を上回る場合や転送途中でホストが止まる場合に破れる (Medium の上限)。派生FWが hw-flow-control を有効にし、同じポートへ poll_out で 1 KB を超える連続出力を流す構成では High 相当になり得るが、派生FWは参照していないため未確認である。
- 分類: 共通 (Legacy CDC ACM の実装欠陥)。構成: A、C。リポジトリ: zephyrproject-rtos/zephyr (7823374e、25a34046)。
- ファイルと行: 構成A subsys/usb/device/class/cdc_acm.c 263-297 行 (tx_work_handler: ring_buf_get_claim() → usb_transfer() → 直後に ring_buf_get_finish())。構成C 263-296 行 (ring_buf_get_ptr() → usb_transfer() → 直後に ring_buf_consume())。関連: subsys/usb/device/usb_transfer.c 102-112 行 (書き込みは完了通知ごとに `trans->buffer` から逐次読む)、cdc_acm.c (構成A: 1026-1054 行、構成C: 1021-1049 行。poll_out は tx_ready に関係なくリングへ書く)。
- 発生条件: (1) 送信側が uart_poll_out() を使う (printk コンソール、log_backend_uart、uart_mcumgr の送信)。(2) 1回の USB 転送が完了する前に、送信側がリングを一周して送信中の領域へ達するだけ書き込む。具体的には、ホストが読み出しを止めている間の継続出力、USB の排出速度を上回るバースト、hw-flow-control 有効時の連続出力である。割り込み駆動の uart_fifo_fill() を uart_irq_tx_ready() の成立時だけ呼ぶ利用者は、転送中は tx_ready が偽のため通常は露出しない。
- 影響 (共通実装で確認した事実): ホストは古い未送信データの代わりに新しいデータを受け取り、その新しいデータは後でもう一度送られる (重複、逆順)。過負荷時の本来の挙動である「新しいデータの破棄」(hw-flow-control 無効時) と「空くまでブロック」(有効時) が成立しない。
- 根本原因: usb_transfer() は非同期で、完了コールバックまでバッファの有効性を呼び出し側が保つ必要がある。tx_work_handler はリング内の領域ポインタを渡した直後に領域を解放するため、未送信部分が空き領域として再利用される。
- 仕様上の根拠: doc/kernel/data_structures/ring_buffers.rst の claim/finish の契約、include/zephyr/usb/usb_device.h の usb_transfer() の記述 (構成A: 368-386 行)、CDC ACM の doc (構成A doc/connectivity/usb/device/usb_device.rst 85-87 行、構成C doc/services/connectivity/usb/device/usb_device.rst 84-86 行)。
- 上書きの必要条件 (反証担当が境界を実行で確認): 「送信中でまだ UDC に渡っていないバイト数 + リング内のバイト数」がリング容量 (1024) を超えること。200 バイトの送信開始後に追加で書き込む量が 888 バイトでは不一致 0、889 バイトで 1、1024 バイトで 136 だった。ポートが開かれていない間は転送が始まらないため、書き続けても破棄だけで破損はない。専用ポートで既定サイズ (符号化後約 535 バイト) の応答を返すだけなら、遅いホストでも一致した。
- 検証結果 (構成A・C同一):
  - hw-flow-control 無効、ホスト停滞: 200 バイトを poll_out して転送を開始し (先頭 64 バイトだけ UDC へ)、さらに 1024 バイトを poll_out してからホストが読み出すと、先頭 200 バイトのうち 136 バイトが後続データに置き換わった。
  - hw-flow-control 有効、ホストが 2 ms ごとに1パケット読む、5000 バイトの連続 poll_out: 受信 5000 バイト中 3909 バイトが不一致。これは最悪条件の値である (書き込みスレッドが USB ワークキューと同じ協調優先度、1バイトのコスト 0、ホスト 32 kB/s)。ログスレッドや MCUmgr のワークキューのように USB ワークキューより低い優先度の書き込みではこの形にならない。
  - hw-flow-control 有効、書き込みはプリエンプティブ優先度 (反証担当): 書き込みが排出より遅い組み合わせ (6 us/byte と 250 us/パケットなど) は完全一致。書き込みが排出を上回る組み合わせ、または転送の途中でホストが 50 ms 止まる場合に破損した。
  - hw-flow-control 無効、ホストが 250 us ごとに1パケット読む、書き込みはプリエンプティブ優先度: 1バイトあたり 20 us と 6 us では異常なし。2 us では重複と後退が発生した。速度のパラメータは仮定値である。
- 構成Cでの状態: 存在 (実行で確認)。
- B91 への影響の推測: ログやコンソールを CDC ACM に出す構成で、ホストが読み出しを止めた後に再開したときなどに重複や文字化けが起き得る。uart_mcumgr は poll_out で送信するため、ログと同じポートを共有する場合、符号化後 1 KB を超える応答を返す場合、hw-flow-control を有効にする場合に SMP フレームが壊れ得る (MGR-4 と関連)。専用ポートで既定サイズの応答だけを流す場合は露出しないと推測する。
- 修正提案先: zephyrproject-rtos/zephyr (cdc_acm.c)。領域の解放を完了コールバックまで遅らせる方針。Legacy スタックは非推奨で削除予定のため upstream での受理は不確実であり、派生FW (v4.1.0 系) 側での修正が実質的な対処先になる。

#### USB-2: リセットでキャンセルされた IN 転送の完了が未構成状態で tx_ready を立て、再構成後に割り込み駆動 TX が停止する

- 重大度: Medium。割り込み駆動 TX の利用者と、リセットが1回だけ届く再列挙に限られる。分類: 共通。構成: A、C。
- ファイルと行: cdc_acm.c 構成A 216-250 行 (cdc_acm_write_cb が無条件に `tx_ready = true`、222 行)、361-373 行、394-406 行 (CONFIGURED 処理は tx_ready が偽のときだけ ZLP を仕掛ける、401 行)。構成C 216-250、360-372、393-405 行。関連: usb_device.c 1248-1260 行、usb_transfer.c 138-160 行 (キャンセルも通常完了と同じコールバックで、状態は渡らない)。
- 発生条件: 構成済みでバルク IN に転送が保留中 (典型はホストがポートを開いておらず、構成時に仕掛けた ZLP が未回収) の状態で、リセットが1回届き、未構成の間または再構成の直後に割り込み駆動の TX が行われる。
- 影響 (確認した事実): 未構成なのに tx_ready が真になり、uart_fifo_fill() がデータを受け取る。再構成時は ZLP が仕掛けられず送信ワークも予約されないため、以後 TX のイベントが発生しない。uart_poll_out() が1回でも呼ばれると回復する。リセットが2回届く場合と、切断から再接続する場合は発生しない。
- 仕様上の根拠: include/zephyr/drivers/uart.h の uart_irq_tx_ready() (構成A: 561-581 行)、USB 2.0 9.1.1 (リセット後は Default 状態)。
- 検証結果: 構成A・Cで再現 (1 CDC + HID と 2 CDC の両ビルド)。リセット2回、切断から再接続では停止しないことも確認。
- B91 への影響の推測: uart_mcumgr と log_backend_uart は poll_out を使うため直接は停止しないと推測する。シェルなど割り込み駆動 TX を CDC ACM に載せる場合に該当する。実ホストのリセット回数は未確認。
- 修正提案先: zephyrproject-rtos/zephyr (cdc_acm.c)。

#### USB-3: usb_transfer のエンドポイント検索がキャンセル済みスロットを拾う

- 重大度: Medium。発生条件は限定的だが、発生すると該当エンドポイントが次のバスリセットまで使えなくなる。分類: 共通。構成: A、C (同一ファイル)。
- ファイルと行: usb_transfer.c 49-58 行 (usb_ep_get_transfer(): `status != 0` を有効と見なすため、キャンセルやエラーで終わったスロットも一致する)、60-69、163-198、200-263 行 (busy 判定がロックの外)、265-286 行 (キャンセルの完了処理をワークへ遅延)。
- 発生条件 (API 水準): あるエンドポイントの転送をキャンセルした後、ワークキューがその完了処理を実行する前に、同じエンドポイントで usb_transfer() を呼ぶ。
- 発生条件 (CDC ACM 水準): SETUP を ISR 文脈で処理する UDC で、バルク IN の転送が進行中かつ送信ワークが投入済みの瞬間に、構成済みのまま SET_CONFIGURATION (同値) またはデータインターフェースへの SET_INTERFACE を受ける。スレッド文脈で SETUP を処理する場合は恒久停止は再現せず、送信中のデータ1件の喪失にとどまった。
- 影響 (確認した事実): 新しい転送の完了が失われ、コールバックが呼ばれない。usb_transfer_is_busy() が、進行中でも偽を返し、後に何も進行していなくても真を返し続ける。CDC ACM では TX が恒久停止する。バスリセットで回復する。
- 仕様上の根拠: usb_device.h の usb_transfer()、usb_cancel_transfer()、usb_transfer_is_busy() の記述 (構成A: 368-427 行)。USB 2.0 9.4.7、9.4.10 (構成済み状態での SET_CONFIGURATION と SET_INTERFACE は正当な要求)。
- 検証結果: API を直接使うテストと CDC ACM 経由のテストで、構成A・Cとも再現。CDC ACM のテストは、送信ワークが投入済みというタイミングを busy wait で作っている。
- B91 への影響の推測: 派生 UDC が SETUP を ISR 文脈で処理するなら該当し得る。通常の列挙では発生せず、頻度は低いと推測する。
- 修正提案先: zephyrproject-rtos/zephyr (usb_transfer.c)。

#### USB-4: hw-flow-control 有効時、未構成またはホスト不在で poll_out が永久にブロックする

- 重大度: Medium。DT で hw-flow-control を付けた場合に限る。分類: 共通 (意図された制限と実装コメントの矛盾を含む)。構成: A、C。
- ファイルと行: cdc_acm.c 構成A 1011-1054 行 (コメント 1014-1024 行、条件 1041 行、`k_msleep(1)` 1046 行)。構成C 1006-1049 行。
- 影響 (確認した事実): TX リング (既定 1024 バイト) が満杯になると、次の poll_out が戻らない。コメントは "Do not block if the USB subsystem is not ready" と述べるが、実装は構成状態を見ていない。
- 検証結果: 未構成で 3000 回の poll_out を行うと、hw-flow-control なしのインスタンスは戻り (データは破棄)、ありのインスタンスは 1024 バイトで 10 秒以上停止した (構成A・C)。
- B91 への影響の推測: コンソール、ログ、MCUmgr の CDC ACM に hw-flow-control を付けると、PC 未接続の起動でログスレッドなどが停止し得る。USB-1 と合わせ、hw-flow-control を使わない構成が安全である。
- 修正提案先: zephyrproject-rtos/zephyr (cdc_acm.c、または doc とコメントの修正)。

#### USB-5: SET_CONFIGURATION(0) で Address 状態に戻らない

- 重大度: Medium (仕様違反、限定条件)。分類: 共通。主因は監査対象外の usb_device.c で、cdc_acm.c 側の不備は構成値を確認しない点である。構成: A、C。
- ファイルと行: usb_device.c 689-698 行 (構成A・C同一)。cdc_acm.c 構成A 394-406 行、構成C 393-405 行。
- 影響 (確認した事実): 構成済みで受けた場合、GET_CONFIGURATION は 0 を返すがバルクエンドポイントは有効なままで、CDC ACM は送受信を続ける。未構成で受けた場合、CDC ACM が無効なエンドポイントに対して転送を始める。
- 仕様上の根拠: USB 2.0 9.4.7 "If the configuration value is zero, the device is placed in its Address state"。
- B91 への影響の推測: 実運用での影響は小さい。USB-IF のコンプライアンス試験を受ける場合は該当する。
- 修正提案先: zephyrproject-rtos/zephyr (usb_device.c と cdc_acm.c)。

#### USB-6 (構成A): DCD 設定時の SERIAL_STATE 通知が定数

- 重大度: Low。分類: バージョン固有 (構成A)。
- ファイルと行: 構成A cdc_acm.c 820-827 行 (826 行で定数 SERIAL_STATE_RX_CARRIER を渡す)。構成C 815-822 行 (821 行で現在の状態を渡す)。
- 仕様上の根拠: PSTN 1.2 6.5.4 (SerialState は現在の状態のビットマップ)。
- 検証結果: 構成Aは期待 0x0002 に対し 0x0001 を通知。構成Cは正しい値を通知。
- 構成Cでの状態: 解消 (実行で確認)。

#### USB-7: 通知の wIndex と Call Management の bDataInterface が固定値

- 重大度: Low。分類: 共通。構成: A、C。
- ファイルと行: cdc_acm.c 構成A 780 行、構成C 775 行 (`notification.wIndex = 0U`)。構成A 1113-1120 行、構成C 1108-1115 行 (`.bDataInterface = 1`)。
- 影響 (確認した事実): 2個目のインスタンス (制御インターフェース 3、データインターフェース 4) で両方とも不正な値になる。1 CDC + HID のビルドではリンク順で CDC が先頭 (インターフェース 0 と 1) になり整合した。アプリ定義の機能が先に並ぶ場合は1個目でも不整合になり得る (静的確認)。
- 仕様上の根拠: PSTN 1.2 5.3.1 表3、6.5.4。
- 修正提案先: zephyrproject-rtos/zephyr (cdc_acm.c)。

#### USB-8: uart_line_ctrl_set() が最大 100 ms ビジーウェイトし、失敗しても 0 を返す

- 重大度: Low。分類: 共通。構成: A、C。
- ファイルと行: cdc_acm.c 構成A 769-800 行 (786 行で usb_write() の戻り値を無視、790-797 行で k_busy_wait(1) のループ)、820-875 行。構成C 764-795、815-870 行。
- 影響 (確認した事実): ホストが割り込み IN を読まない状態 (ポート未オープン、サスペンド、未構成) で DCD や DSR を設定すると、呼び出し元が 100 ms 占有され、戻り値は 0 になる。
- B91 への影響の推測: ホスト未接続時に呼ぶ実装では、キースキャンなどが 100 ms 以上止まり得る。
- 修正提案先: zephyrproject-rtos/zephyr (cdc_acm.c)。

#### USB-9: SET_LINE_CODING の wLength を検査しない

- 重大度: Low。分類: 共通。構成: A、C。
- ファイルと行: cdc_acm.c 172-187 行 (両構成)。
- 影響 (確認した事実): wLength=3 でも成功応答し、要求バッファに残っていた前回のデータと合成した値を取り込む。バッファ外の参照はない。
- 仕様上の根拠: PSTN 1.2 6.3.10、USB 2.0 9.2.7。

#### USB-10: usb_transfer(READ) が開始失敗を返してもスロットが残る

- 重大度: Low。分類: 共通。構成: A、C。
- ファイルと行: usb_transfer.c 237-262、314-330 行。
- 影響 (確認した事実): エラーを返した後も usb_transfer_is_busy() は真で、後からデータが届くとコールバックが呼ばれる。usb_transfer_sync(READ) でこの経路に入ると解放済みのスタックへ書き込むが、ツリー内の usb_transfer_sync() の呼び出しはすべて WRITE である (静的確認)。

#### USB-11: usb_transfer() の戻り値を無視し、転送スロットが枯渇すると無言で停止する

- 重大度: Low。分類: 共通 (設定上の制限と無言の失敗)。構成: A、C。
- ファイルと行: cdc_acm.c 構成A 294-297、331-332、402-403 行、構成C 293-296、330-331、401-402 行。subsys/usb/device/Kconfig の USB_MAX_NUM_TRANSFERS (既定 4、構成A: 75-81 行)。doc は約4インスタンスを定義できると述べる (構成A usb_device.rst 94-95 行)。
- 影響: 既定の 4 スロットでは、CDC ACM の3インスタンス目の RX が恒久停止する (構成Aで実行して確認、構成Cは静的確認)。
- B91 への影響の推測: CDC ACM 1インスタンスと HID の組み合わせなら 2 スロットで足りる。

#### USB-12: その他の軽微な問題 (静的確認のみ)

- usb_transfer.c 180-184 行: 転送がない状態で OUT を受けたときのドレインループが、読み出し失敗時に未初期化の変数を条件に使う。
- usb_transfer.c 128 行: usb_dc_ep_mps() が 0 を返す場合の剰余 (247 行は 0 を確認している)。
- usb_transfer.c 207-209 行: busy 判定がロックの外にある。
- usb_transfer.c 71-161 行: usb_transfer_work() は排他なしで、USB ワークキューが協調優先度であることに依存する。
- cdc_acm.c 構成A 476-483 行、構成C 475-482 行: コールバックを再確認せずに呼ぶ。
- cdc_acm.c 構成A 790 行、構成C 785 行: volatile の値キャストはアクセスを volatile にしない。
- Kconfig.cdc の `CONFIG_CDC_ACM_IAD` はツリー内に参照がなく、設定しても効果がない。
- cdc_acm.c: suspended は設定されるだけで参照されない。リセットや切断でリングバッファを空にしない。

#### 意図された制限 (不具合としない)

- uart_poll_out() は既定 (hw-flow-control なし) でブロックせず、リングが満杯のときは破棄する。UART API との差は文書化されている。
- 送信は DTR に依存しない。ホストが IN を読み始めるまで保留し、その後 `CONFIG_CDC_ACM_TX_DELAY_MS` (100 ms) 待つ。
- usb_transfer_sync() は中止や未準備でも 0 を返し得る (usb_device.h に明記)。
- wMaxPacketSize の倍数長の送信は1バイト減らして ZLP を避ける。USB 2.0 5.8.3 と整合する。
- Legacy スタックの非推奨の指定と、新スタックとの差。

### 4.4 MCUmgr (uart_mcumgr.c、uart_mcumgr.h)

検証は、tlsr9518adk80d 向け smp_svr のビルド (.config の確認)、native_sim 上のモック UART を使った ztest (割り込み駆動 UART API のモックと、仕様書から独立に実装した符号化・復号)、qemu_riscv32 上の既存テストで行った。テストのアサートは仕様・契約上あるべき挙動を表し、FAIL が逸脱の記録である (構成A: 5 pass / 6 fail、構成C: 8 pass / 3 fail)。

B91 固有の前提 (両構成の .config で確認): tlsr9518adk80d の chosen は `zephyr,console = &uart0`、`zephyr,shell-uart = &uart0` で、`zephyr,uart-mcumgr` は未定義。smp_svr のシリアル構成で uart-mcumgr を uart0 にすると、`CONFIG_UART_CONSOLE=y`、`CONFIG_LOG_BACKEND_UART=y`、`CONFIG_LOG_MODE_DEFERRED=y`、`CONFIG_UART_MCUMGR_RX_BUF_COUNT=2`、`CONFIG_MCUMGR_TRANSPORT_NETBUF_SIZE=384` となり、コンソール、ログ、SMP が uart0 を共有する (Kconfig 警告なし)。uart_b91 は async API に対応しないため、async 経路は選択できない。

#### 問題なしと確認した点

- フレーム形式: 開始マーカー `06 09`、継続マーカー `04 14`、1行 127 バイト以下、改行終端、長さ = 本体 + 2、CRC16 (多項式 0x1021、初期値 0)。0〜420 バイトの全サイズと 700 バイトの要求で、構成A・Cとも仕様 (doc/services/device_mgmt/smp_transport.rst) に適合。CRLF 終端も受理する。
- 行長超過とバッファ解放: 128 バイトを超える行は破棄され、slab のリークや二重解放はない。
- ISR からの k_mem_slab_alloc(K_NO_WAIT)、k_fifo_put、k_work_submit は ISR から呼べる API である。
- 初期化順序: smp_uart_init は APPLICATION レベルで、uart0 (PRE_KERNEL_1) や CDC-ACM デバイス (POST_KERNEL) より後。

#### MGR-1: RX バッファ (既定2個) を超える行が1回のコールバック内に届くと、要求全体が無言で破棄される

- 重大度: Medium。回避策 (バッファ数の増加) があるため High としない。実機の DFU で恒常的に発生することが確認された場合は High に引き上げるべきである。
- 分類: 共通。構成: A、B、C。リポジトリ: zephyrproject-rtos/zephyr。
- ファイルと行: 構成A drivers/console/uart_mcumgr.c 34-35 行 (slab)、43-57 行 (K_NO_WAIT の確保)、88-96 行 (確保失敗で行を無視)、172-197 行。構成C 40-41、49-63、99-112、206-235 行。呼び出し側は subsys/mgmt/mcumgr/transport/src/smp_uart.c (構成A: 75-79 行、構成C: 85-89 行) で、解放はシステムワークキュー側。設定は drivers/console/Kconfig (構成A: 225-233 行、構成C: 223-235 行)。
- 発生条件: 受信コールバックが続く間にシステムワークキューが実行されず、完了した行が `CONFIG_UART_MCUMGR_RX_BUF_COUNT` (既定 2) を超える。1バイトごとに割り込みが入る UART (115200 bps) では通常起きない。Legacy CDC-ACM は受信コールバックを USB ワークキュー上で実行するため、3行以上の要求 (SMP パケット約 183 バイト以上) がまとめて届くと成立する。
- 影響: 3行目以降が破棄され、応答が返らない。ホストはタイムアウト後に再送する。構成Aではエラー表示がない (構成Cは警告ログを出す)。
- 根本原因: 受信行の保持数が要求の行数ではなく「ワークキューが追いつくこと」を前提にした固定数で、枯渇時は行単位で黙って捨てる。構成Aの Kconfig の help は `RX_BUF_COUNT * RX_BUF_SIZE >= MCUMGR_TRANSPORT_UART_MTU` を満たせばよいと読めるが、base64 による膨張 (4/3 倍と行ごとの 3 バイト) を考慮していない (KC-2)。
- 仕様上の根拠: smp_transport.rst (1フレーム 127 バイト、複数フレームへの分割)。UART API は受信コールバックの実行文脈と1回あたりのデータ量を保証しない。
- 検証結果: 255 バイトの SMP パケット (3行) を1回のコールバックで投入すると、構成A・Cとも応答 0 バイト。1行ごとに割り込みを分けた場合は成功。`CONFIG_UART_MCUMGR_RX_BUF_COUNT=8` では構成Aで成功。
- 構成Cでの状態: 存在 (実行で確認)。help は書き直されたが既定値 2 は変わらない。
- 修正提案先: zephyrproject-rtos/zephyr (MCUmgr)。FW 側の当面の回避は `CONFIG_UART_MCUMGR_RX_BUF_COUNT >= ceil((MCUMGR_TRANSPORT_NETBUF_SIZE + 4) * 4 / 3 / 124)` (384 の場合 5)。
- B91 への影響の推測: CDC-ACM 経由のイメージアップロードでタイムアウトや再送として現れ得る。実 USB のタイミングでの頻度は未確認。

#### MGR-2 (構成A): 受信 ISR が「割り込み保留かつ RX データなし」で無限ループする

- 重大度: Medium。uart-mcumgr と同じ UART を別の利用者が TX 割り込みやエラー割り込みで使う場合に、割り込み文脈で永久にループする。単独使用の uart0 では通常成立しないため High としない。
- 分類: バージョン固有 (構成A・B)。
- ファイルと行: 構成A drivers/console/uart_mcumgr.c 71-78 行 (rx_ready でなければ 0 を返す)、182-188 行 (`while (uart_irq_update() && uart_irq_is_pending())` の中で、読み出しが 0 なら continue)。
- 発生条件: uart_irq_is_pending() が RX 以外の要因で真を返し続ける。例: tlsr9518adk80d でボード既定の `zephyr,shell-uart = &uart0` のまま `CONFIG_SHELL` と UART トランスポートを有効にし、uart-mcumgr も uart0 にした場合。シェルが uart_irq_tx_enable() を呼ぶと、TX 割り込みで uart_mcumgr_isr が呼ばれて抜けられない。
- 影響: 割り込み文脈でのハング。診断出力はない。
- 仕様上の根拠: include/zephyr/drivers/uart.h の uart_irq_is_pending() は要因を問わず保留中の割り込みを報告する。
- 検証結果: モックで RX を空にしたまま保留を立てると、構成Aは is_pending を 10 万回以上呼び続けた (モック側で打ち切り)。構成Cは即座に復帰した。
- 構成Cでの状態: 解消 (実行で確認)。構成C uart_mcumgr.c 216-234 行は rx_ready を確認し、読み出しが 0 になるまで読む形に変わっている。ただし構成Cでも、同じ UART を他の TX 割り込み利用者と共有すると、TX 割り込みが処理されず再発し続ける別の形の停止が残る (静的確認、KC-3)。
- 未確認: B91 の UART が RX エラー時に FIFO が空のまま割り込み状態を保持するか。保持するなら、構成Aは単独使用でも回線雑音でハングする。
- 修正提案先: zephyrproject-rtos/zephyr。main では実装が変わっているため、v4.1 系を使う派生FWでは同等の変更を取り込む。

#### MGR-3 (構成A、呼び出し先の serial_util.c): 長さフィールドの下限検査漏れ

- 重大度: Medium。メモリ安全性の性質を持つ。通常のクライアントは送らないフレームで発生し、同じ経路で任意の SMP 要求を送れる相手に限られるため High としない。
- 分類: バージョン固有 (構成A・B)。uart_mcumgr とシェル経由のトランスポートが共用する実装。
- ファイルと行: 構成A subsys/mgmt/mcumgr/transport/src/serial_util.c 33-41 行 (長さの下限検査なし)、121-139 行 (CRC 分の 2 バイトを引く処理)。
- 影響: 長さフィールドが CRC の大きさに満たないフレームを受けると、受信バッファの長さが桁あふれし、直前の SMP 要求の再処理と、バッファ範囲外の内容の解釈が起きる。
- 仕様上の根拠: smp_transport.rst (長さ = 本体 + CRC16 の 2 バイト)。
- 検証結果: native_sim のモックで再現した (構成A)。構成Cは同じ入力を拒否した。
- 構成Cでの状態: 解消 (実行で確認)。構成C serial_util.c 46-48 行が下限を検査する。
- 修正提案先: v4.1 系に対する対応の要否を、Zephyr のセキュリティ手順 (.github/SECURITY.md) に沿って確認する。本監査は履歴やアドバイザリを参照していないため、既知かどうかは確認していない。
- 記録上の扱い: この記録は公開リポジトリに置かれるため、再現用の入力と検証コードの該当部分は掲載していない。

#### MGR-4: 送信経路が poll_out の欠落を検出できない

- 重大度: Medium。分類: 共通 (UART API 契約の仮定)。構成: A、B、C。
- ファイルと行: 構成A uart_mcumgr.c 203-213 行 (uart_poll_out() を1バイトずつ呼び、常に 0 を返す)。構成C 241-251 行。相手側の Legacy CDC-ACM は subsys/usb/device/class/cdc_acm.c (構成A: 1011-1054 行、構成C: 1021-1049 行) で、リングバッファが満杯のときはデータを破棄する。
- 発生条件: uart-mcumgr が破棄型の poll_out を持つデバイス (Legacy CDC-ACM) で、応答の送出中に TX リングバッファ (既定 1024 バイト) が満杯になる。既定の NETBUF_SIZE=384 (符号化後最大約 535 バイト) だけでは超えない。ログなどと同じ CDC-ACM を共有する場合や NETBUF_SIZE を拡大した場合に成立する。hw-flow-control を有効にした CDC-ACM では逆に、ホストが読まない間 SMP のスレッドが停止する (静的確認)。
- 影響: 応答フレームが途中で欠落し、ホスト側で CRC や長さが一致しない。uart_mcumgr_send() は 0 を返すため SMP 層は成功と認識する。
- 根本原因: uart_mcumgr は「poll_out は送信完了までブロックする」という UART API の記述に依存する。CDC-ACM は意図的にこの契約から外れている。両者の間に流量制御とエラー伝搬の手段がない。
- 検証結果: モックの poll_out を「1024 バイトで満杯、以後破棄」にして 900 バイトの応答を要求すると、構成A・Cとも 230 バイト余りが破棄され、復号できる応答は 0、送信関数はエラーを返さなかった。モデルは送出中にリングが排出されないと仮定している。
- 構成Cでの状態: 存在 (実行で確認)。
- 修正提案先: zephyrproject-rtos/zephyr (MCUmgr)。FW 側の回避は、CDC-ACM を MCUmgr 専用にする、`CONFIG_USB_CDC_ACM_RINGBUF_SIZE` を符号化後の最大応答より大きくする。

#### MGR-5 (LOG-3、KC-3): コンソール、ログ、SMP が同一 UART を共有でき、応答フレームがログ行の途中に入る

- 重大度: Medium。tlsr9518adk80d でシリアル SMP を uart0 に置くと既定でこの構成になる。ログを止めれば回避できる。
- 分類: 共通 (設定ガードの欠如を含む統合問題)。構成: A、B、C。
- ファイルと行: 構成A uart_mcumgr.c 203-213 行 (排他なしの poll_out)、subsys/logging/backends/log_backend_uart.c 101-107 行、subsys/logging/backends/Kconfig.uart 4-8 行、drivers/console/Kconfig 205-213 行 (共有を禁止・警告する依存なし)。構成C uart_mcumgr.c 241-251 行、log_backend_uart.c 97-103 行、Kconfig.uart 4-8 行、drivers/console/Kconfig 204-212 行。
- 発生条件: `zephyr,uart-mcumgr` と `zephyr,console` (または `zephyr,log-uart`) が同じ UART で、ログ処理スレッドの出力中に SMP のスレッドが応答を送る。即時ログモードや、割り込みからの printk では、逆にフレームの途中へログが入る (静的確認)。
- 影響: 行単位で解釈する受信側では応答が失われる。DFU 中にログが出る構成では転送が不安定になる。
- 根本原因: SMP over console はフレーム化により多重化できると文書化されているが、送信側に行単位の排他がなく、Kconfig と DT にも共有を検出する仕組みがない。
- 仕様上の根拠: smp_transport.rst: "uses basic framing of data to allow multiplexing of UART channel"。
- 検証結果: (1) 構成Aの smp_svr で、UART_CONSOLE、LOG_BACKEND_UART、UART_MCUMGR が警告なしに同時に有効になる。構成Cも同じ設定値 (リンクは MB-2 で失敗)。(2) ログバックエンドと uart-mcumgr を同じモック UART に向け、poll_out に1文字分の時間を与えると、構成A・Cとも 5 回中 5 回、応答フレームがログ行の途中に挿入された。
- 構成Cでの状態: 存在 (実行で確認)。構成Cの受信側は行の途中のマーカーで再同期するが、送信側の挿入は変わらない。
- 修正提案先: zephyrproject-rtos/zephyr (同一ノードの場合のビルド時検査、文書への制約の明記、または行単位の排他)。FW 側は uart-mcumgr 専用の UART または CDC-ACM を用意する。

#### MGR-6 (構成A): 改行のない雑音の後、最初の正当なフレームが失われる

- 重大度: Low (再送で回復)。分類: バージョン固有 (構成A・B)。
- ファイルと行: 構成A uart_mcumgr.c 84-121 行 (改行まで状態を保持し、マーカーでの再同期がない)。
- 検証結果: 構成Aは雑音直後のフレームを失い、再送は成功。構成Cは最初のフレームから成功。
- 構成Cでの状態: 解消 (実行で確認)。構成C uart_mcumgr.c 91-97 行がマーカーの先頭バイトで行をリセットする。

#### MGR-7 (構成A): async 経路の RX タイムアウトが 0 で、RX 停止後に再開しない

- 重大度: Low。B91 では選択できず該当しない。静的確認のみ。
- ファイルと行: 構成A uart_mcumgr.c 226 行、147-149 行。
- 構成Cでの状態: 機能変更 (構成C 175-183 行で再有効化、267-268 行でタイムアウトを Kconfig 化)。実行は未確認。

#### MGR-8 (構成C): raw プロトコルで確保失敗時に NULL を参照し得る

- 重大度: Low (潜在)。分類: バージョン固有 (構成C)。
- ファイルと行: 構成C uart_mcumgr.c 101-118、132-134 行。
- 検証結果: ツリー内の利用者 (smp_raw_uart.c) はコールバック内で即時に解放するため、slab は枯渇せず到達しないことを実行で確認した。

#### MGR-9、HDR-1: ヘッダの契約記述と実装の不一致

- 重大度: Low。分類: 共通。静的確認。
- ファイルと行: include/zephyr/drivers/console/uart_mcumgr.h 32-41 行 (「割り込みコンテキストで呼ばれる」とあるが CDC-ACM ではスレッド文脈)、43-51 行 (「失敗時は負のエラー」とあるが実装は常に 0)、60-69 行と uart_mcumgr.c (構成A: 240-247 行、構成C: 282-289 行。デバイスが未準備なら何もせずに戻り、戻り値もログもない)、10 行 (存在しないパスへの参照)。構成A・Cの差分は Doxygen の1行だけ。
- 影響: デバイスが未準備の場合にトランスポートが無言で無効になる。
- 修正提案先: zephyrproject-rtos/zephyr。

#### 担当外の観察 (未検証)

uart_b91 の poll_out は送信位置のインデックスを排他なしで更新する (構成A drivers/serial/uart_b91.c 338-348 行、構成C 346-358 行)。fifo_fill は RX FIFO の件数を見て打ち切る (構成A 389 行、構成C 405 行)。いずれも実機確認が必要であり、指摘には数えない。

### 4.5 設定・ログ (drivers/console/Kconfig、log_backend_uart.c)

#### 問題なしと確認した点

log_backend_uart のポーリング経路は、既存テスト logging.backend.uart.single が構成A・Cとも qemu_riscv32 で pass した。B91 で到達する経路 (ポーリング、遅延モード) 自体に欠陥は確認していない。問題は MCUmgr と同一 UART を既定で共有する統合面 (MGR-5) にある。

#### KC-1、KC-5: UART_MCUMGR に chosen ノードとシリアル機能への依存がない

- 重大度: Low (ビルド時に顕在化)。分類: 共通。
- ファイルと行: drivers/console/Kconfig (構成A: 205-213 行、構成C: 204-212 行)。uart_mcumgr.c (構成A: 18-19 行、構成C: 22-23 行)。
- 発生条件: `zephyr,uart-mcumgr` を持たないボード (tlsr9518adk80d を含む) で UART トランスポートを有効にする。
- 影響: `'__device_dts_ord_DT_CHOSEN_zephyr_uart_mcumgr_ORD' undeclared` という原因の分かりにくいコンパイルエラーになる。`select UART_INTERRUPT_DRIVEN` も `SERIAL_SUPPORT_INTERRUPT` への依存なしに強制する (B91 は対応しているため影響なし)。
- 検証結果: 構成Aはビルドで確認、構成Cは静的確認 (該当行は同一)。
- 修正提案先: zephyrproject-rtos/zephyr。

#### KC-2 (構成A): UART_MCUMGR_RX_BUF_COUNT の help の関係式が誤り

- 重大度: Low。分類: バージョン固有 (文書)。
- ファイルと行: 構成A drivers/console/Kconfig 225-233 行。関連して、構成A subsys/mgmt/mcumgr/transport/Kconfig.uart 55-61 行の MCUMGR_TRANSPORT_UART_MTU は受信サイズを制限しない。
- 構成Cでの状態: help は改訂済み (構成C 223-235 行)。挙動は MGR-1 のとおり同じ。

#### KC-3: uart-mcumgr と他の UART 利用者 (コンソール入力、シェル) の排他がない

- 重大度: Medium (構成Aでは MGR-2 によりハングする。構成Cでもコールバックの上書きによりシェル入力が無言で止まる)。分類: 共通。
- ファイルと行: drivers/console/Kconfig (構成A: 205-213 行、構成C: 204-212 行)。uart_mcumgr.c (構成A: 229-237 行、構成C: 271-280 行。uart_irq_callback_set() で無条件に上書きする)。
- 検証結果: 機構は MGR-2 で確認。B91 での組み合わせは静的確認。
- 修正提案先: zephyrproject-rtos/zephyr (同一ノードの場合のビルド時検査)。シェルと併用するなら、シェルに統合されたトランスポートを使う。

#### KC-4 (構成C): MCUMGR_TRANSPORT_UART が UART_MCUMGR を select しなくなった

- 分類: バージョン固有、意図された変更 (移行上の注意)。doc/releases/migration-guide-4.4.rst 1476-1479 行に記載がある。指摘ではなく移行時の確認項目として記録する。
- ファイルと行: 構成C subsys/mgmt/mcumgr/transport/Kconfig.uart 12-23 行 (`depends on UART_MCUMGR`)。構成Aは 12-22 行で `select UART_MCUMGR`。
- 検証結果: v4.1.0 用の設定をそのまま構成Cに適用すると、`MCUMGR_TRANSPORT_UART was assigned the value 'y' but got the value 'n'` の警告だけで Kconfig が完了し、トランスポートが消える。ビルドは止まらない。
- 影響: 派生FWを新しい Zephyr へ移行する際、設定を直さないと UART 経由の DFU が無言で無効になる。

#### LOG-1: 初期化時のデバイス準備確認がアサートのみ

- 重大度: Low。分類: 共通。静的確認。
- ファイルと行: subsys/logging/backends/log_backend_uart.c (構成A: 153 行、構成C: 155 行)。
- 影響: アサート無効時は、未準備のデバイスに対して出力を続ける。uart0 のような通常のデバイスでは問題にならない。

#### LOG-2: async 経路のエラー処理と実行文脈

- 重大度: Low。B91 では選択できず該当しない。静的確認のみ。
- ファイルと行: log_backend_uart.c (構成A: 109-113、171-181 行。構成C: 105-109、177-187 行)。
- 内容: uart_tx() の失敗はアサートだけで、失敗時もセマフォを無期限に待つ。即時モードで割り込みから呼ばれる組み合わせを Kconfig が排除していない。

#### LOG-5 (構成C): PM ランタイムの取得がログスレッドの通知に移動

- 重大度: Low (未確認の懸念)。B91 は uart_b91 が PM に対応しないため該当しない。
- ファイルと行: 構成C log_backend_uart.c 84-90、112-123、226-256 行。

### 4.6 MCUboot (boot/zephyr/main.c)

#### 前提として確認した事実

- B91 のアプリは XIP。`CONFIG_BOOTLOADER_MCUBOOT=y` の hello_world は構成A・Cとも `__rom_region_start=0x20010000` にリンクされ、イメージ先頭のシンボル `entry` は 0x20010200 にある (slot0 = Flash 0x10000、ヘッダ 0x200)。ELF のエントリポイントは `__start` (構成A: 0x200102bc) だが、ブートローダがジャンプすべき番地はイメージ先頭の `entry` である。
- アプリ先頭は soc/telink/tlsr/tlsr951x/start.S の `entry` (`j start`)。`start` は AES 領域のゼロ化、retention_data と ram_code の Flash から ILM へのコピーを行い `__start` へ進む。
- アプリ側は `CONFIG_RISCV_SOC_INTERRUPT_INIT=y` (soc/telink/tlsr/tlsr951x/Kconfig.defconfig) により z_prep_c で mie/mip をクリアし、PLIC ドライバの初期化で全割り込みを無効化する。したがって、ブートローダが `mstatus.MIE=0` で正しいエントリへジャンプすれば、割り込み状態の引き継ぎはアプリ側で再初期化される。
- 構成Cでは start.S からキャッシュ有効化と mmisc_ctl 設定が削除され、arch/riscv/custom/andes/reset.S (77-112、157-159 行) に移っている。機能は維持されている。

#### MB-1: RISC-V 用 do_boot() が B91 に存在しない固定SRAMアドレスへコピーしてジャンプする

- 重大度: Critical。署名検証に成功してもアプリへ制御を移せず、起動不能になる。限定条件: Flash の破損は確認していない (ブートローダ自体は残り、SWS から再書き込みできる)。初回起動で必ず顕在化する。upstream 無改変の構成A・Bに限った評価であり、派生FWへの該当は確認していない。
- 分類: バージョン固有 (MCUboot v2.2.0 および 346f7374)。
- リポジトリ・リビジョン: zephyrproject-rtos/mcuboot (mcu-tools/mcuboot)、2d61c318 (構成A)、346f7374 (構成B)。
- ファイルと行: boot/zephyr/main.c。構成A: 263 行 (`#elif defined(CONFIG_XTENSA) || defined(CONFIG_RISCV)`)、267 行 (`#define SRAM_BASE_ADDRESS 0xBE030000`)、269-293 行 (copy_img_to_SRAM)、299-321 行 (do_boot、315 行でコピー、318-319 行でジャンプ)。構成B: 270、274、276-300、306-328 行 (322、325-326 行)。
- 発生条件: tlsr9518adk80d (CONFIG_RISCV=y、ESP32 以外) 向けに upstream の MCUboot をそのままビルドして使用する場合。構成に依存せず常に該当する。
- 影響: do_boot() は slot0 の `fa_size - ih_hdr_size` バイト (既定パーティションでは約 458 KB) を `0xBE030000 + ih_hdr_size` へ flash_area_read() で読み出し、その番地へジャンプする。B91 のメモリマップは ILM 0x00000000、DLM 0x00080000、Flash 0x20000000、周辺 0x80000000 台、SRAM バスミラー 0xC0000000/0xC0200000 (hal_telink tlsr9/drivers/B91/sys.h 102-112 行)、PLIC 0xE4000000、mtimer 0xE6000000 であり、HAL と DTS の定義に 0xBE030000 を含む領域はない。アドレスデコードの不完全さによるエイリアスの有無は実機でしか分からないが、B91 の RAM は合計 256 KB でコピー長を収容できず、アプリは 0x2001xxxx の絶対アドレスにリンクされている (非PIC) ため、いずれの場合も起動できない。XIP でリンクされたアプリ (0x20010200) へは到達しない。
- 根本原因: Intel ADSP (Xtensa) 向けの RAM ロード処理が `CONFIG_RISCV` 全体に適用されている。RISC-V の XIP ターゲット向け経路が存在しない。
- 仕様上の根拠: Zephyr のメモリ配置 (boards/telink/tlsr9518adk80d/tlsr9518adk80d.dts の flash/partitions、dts/riscv/telink/telink_b91.dtsi の ram_ilm/ram_dlm/flash)、MCUboot の設計 (docs/design.md: 既定の起動方式は primary slot からの XIP 実行)。MCUboot は boot/zephyr/boards/tlsr9518adk80d_tlsr9518.conf を同梱し、docs/readme-zephyr.md はボード要件を Flash パーティションの定義だけとしている。Zephyr 側もボード DTS のパーティションと SoC の Kconfig で MCUboot の利用を前提にしている。ただし MCUboot のテスト定義に RISC-V ボードはなく、B91 は明示的な対応というより暗黙に受け入れられている状態である。Kconfig やビルド時のガードはなく、ビルドと署名は警告なしで通る。
- 検証結果: 構成A・Bとも tlsr9518adk80d 向け MCUboot を既定構成でビルドし (成功)、逆アセンブルで確認した。構成Aの main 末尾:

  ```
  20000d70: be030637  lui  a2,0xbe030
  20000d74: 9622      add  a2,a2,s0          # dst = 0xBE030000 + ih_hdr_size
  20000d76: 4514      lw   a3,8(a0)          # fa_size
  20000d7a: 8e81      sub  a3,a3,s0
  20000d7c: 54c020ef  jal  ra,200032c8 <flash_area_read>
  ...
  20000d54: be030737  lui  a4,0xbe030
  20000d58: 97ba      add  a5,a5,a4
  20000d5a: 9782      jalr a5                # 0xBE030000 + ih_hdr_size へジャンプ
  ```

  実行による確認は行っていない (B91 のエミュレータがない)。未マップ領域への書き込みがバスエラー (store access fault) になるか無視されるかは実機でしか確認できないが、どちらの場合もアプリは起動しない。
- 構成Cでの状態: コード上は解消。do_boot() は boot/zephyr/arch/riscv.c (26-53 行) に分離され、`flash_device_base() + br_image_off + ih_hdr_size` へ irq_lock() 後にジャンプする。構成Cのビルド成果物 (MB-2 回避のための検証用コピー) で、flash_device_base が 0x20000000 を返すこと、default_flash_map の slot0 が fa_off=0x10000 であること、ジャンプ先 0x20010200 がアプリの entry と一致することを逆アセンブルとシンボルで確認した。実行による確認は未実施。また MB-2 により、構成Cはそのままではビルドできない。
- 修正提案先: mcu-tools/mcuboot。ただし構成Cで実装が置き換わっているため、現行 main への修正提案は不要と判断する。v2.2.0 系列を使い続ける場合の既知の制約として扱い、新しい版への更新か、派生FW側での do_boot() の差し替えが必要になる。
- 反証担当へ渡した主張: 「構成A・Bの MCUboot を無改変で tlsr9518adk80d に使うと、do_boot() は 0xBE030000 へコピーしてジャンプし、アプリ (0x20010200) を起動できない」。

#### MB-2: `<watchdog.h>` の同名ヘッダ衝突で構成Cの MCUboot がビルドできない

- 重大度: High。構成Cでは tlsr9518adk80d 向け MCUboot が既定構成でコンパイルできず、ブートローダを利用できない。ビルド時に検出されるため破損には至らない。
- 分類: リポジトリ間の統合問題 (MCUboot × hal_telink)。
- リポジトリ・リビジョン: zephyrproject-rtos/mcuboot 40b6c74e、zephyrproject-rtos/hal_telink 4226c7fc、Zephyr 25a34046。
- ファイルと行: MCUboot boot/zephyr/include/mcuboot_config/mcuboot_config.h 14 行 (`#include <watchdog.h>`)、boot/zephyr/include/watchdog.h (MCUBOOT_WATCHDOG_SETUP/FEED を定義)、boot/zephyr/watchdog.c 9 行、boot/zephyr/main.c 234-235 行 (マクロの使用箇所)。hal_telink tlsr9/CMakeLists.txt 12 行 (`zephyr_include_directories(drivers/B91)`)、tlsr9/drivers/B91/watchdog.h 82 行。
- 発生条件: 構成Cで `west build -b tlsr9518adk80d bootloader/mcuboot/boot/zephyr` を実行する。追加の設定は不要。
- 影響: コンパイルエラーで MCUboot をビルドできない。sysbuild 経由 (`-DSB_CONFIG_BOOTLOADER_MCUBOOT=y`) でも mcuboot イメージが同じエラーで失敗する。さらに、MCUboot の boot/bootutil/zephyr/CMakeLists.txt (8-12 行) が `boot/zephyr/include` をアプリへ公開し、bootutil_public.h (45 行) が mcuboot_config.h を include するため、`CONFIG_MCUBOOT_BOOTUTIL_LIB` を使うアプリ側のコード (img_mgmt、subsys/dfu/boot/mcuboot.c) も同じ衝突でコンパイルできない。構成Cで smp_svr (serial.conf) と、IMG_MANAGER を有効にした hello_world のビルドが失敗することを確認した。DFU を使うアプリはビルドできない。設定だけで回避する方法は見つかっていない (include は無条件、`-I` の順序は CMake が決める)。

  ```
  modules/hal/telink/tlsr9/drivers/B91/watchdog.h:82:33: error: 'sys_clk' undeclared (first use in this function)
  bootloader/mcuboot/boot/zephyr/main.c:234:5: error: implicit declaration of function 'MCUBOOT_WATCHDOG_SETUP'
  bootloader/mcuboot/boot/zephyr/main.c:235:5: error: implicit declaration of function 'MCUBOOT_WATCHDOG_FEED'
  ```

- 根本原因: (1) hal_telink が HAL のドライバディレクトリ全体をグローバル include path に公開しており、watchdog.h、flash.h、gpio.h、uart.h、timer.h などの一般的な名前のヘッダがアプリ全体から見える。(2) MCUboot が一般的な名前のヘッダを山括弧 include で参照している。コンパイルコマンドでは hal_telink の `-I` が MCUboot の `boot/zephyr/include` より前に並ぶため、HAL 側が選ばれる。
- 検証結果: 構成Cの素のビルドが上記エラーで失敗することを確認した (pristine ビルド)。MCUboot のコピーで include 名だけを変更した検証用ツリー (ヘッダを mcuboot_wdt_shim.h に改名し、参照3箇所を置換) ではビルドが成功し、衝突が唯一の原因であることを確認した。なお、検証の過程で HAL の sys.h が `static inline void sys_reboot(void)` を定義しており、Zephyr の `sys_reboot(int)` (include/zephyr/sys/reboot.h) と衝突することも観測した (HAL の clock.h を全ソースへ強制 include した場合に kernel/fatal.c がコンパイルエラー)。これは同じ根本原因 (1) の別の現れである。
- 構成A・Bでの状態: 発生しない。該当の boot/zephyr/include/watchdog.h が存在せず、構成A・Bの MCUboot は tlsr9518adk80d 向けにビルドできる。
- 修正提案先: 第一に mcu-tools/mcuboot (ヘッダ名を固有にする、または include 方法を変える)。衝突を新たに持ち込んだ側であり、変更が小さく他ボードへの影響もない。併せて hal_telink (グローバル include の範囲を縮小する) にも提案する価値があるが、Zephyr 側ドライバが HAL ヘッダを素の名前で include しているため変更範囲が大きい。
- 反証担当へ渡した主張: 「構成Cの組み合わせでは、tlsr9518adk80d 向け MCUboot は既定構成でビルドできない。原因は watchdog.h の名前衝突である」。

#### MB-3: MCUboot 自身のイメージサイズが boot_partition で制限されない

- 重大度: Medium。MCUboot に機能を追加した場合に限り発生する。超過するとブートローダ末尾と slot0 先頭が重なり、アプリの書き込みやスワップでブートローダ自身が破壊される可能性があるが、ビルド時には何も報告されない。
- 分類: ハードウェア固有 (Zephyr の B91 SoC 設定)。
- リポジトリ・リビジョン: zephyrproject-rtos/zephyr 7823374e、25a34046。
- ファイルと行: soc/telink/tlsr/tlsr951x/Kconfig.defconfig の `config HAS_FLASH_LOAD_OFFSET default y if BOOTLOADER_MCUBOOT` (構成A: 30-31 行、構成C: 27-28 行)。MCUboot boot/zephyr/Kconfig 17 行 (`select USE_DT_CODE_PARTITION if HAS_FLASH_LOAD_OFFSET`)。
- 発生条件: MCUboot のイメージが boot_partition (0x10000 = 65,536 B) を超える構成。
- 根本原因: HAS_FLASH_LOAD_OFFSET が「MCUboot から起動されるアプリ」のときだけ有効になるため、MCUboot 自身のビルドでは USE_DT_CODE_PARTITION が選択されず、FLASH_LOAD_SIZE が 0 のままになる。リンカの ROM 領域は Flash 全体 (1 MB) となる。他の SoC は HAS_FLASH_LOAD_OFFSET を無条件に select しており、boot_partition の大きさがリンク時に検査される。
- 検証結果: 構成Aで、シリアルリカバリと遅延ログなどを有効にした MCUboot (79,070 B) がエラーなくリンクされ、`ROM: 79070 B / 1 MB` と報告されることを確認した。既定構成は 44,366 B (構成A)、46,142 B (構成C)、UART シリアルリカバリ有効時は 51,598 B (構成A)、54,358 B (構成C) で、余裕は 10 KB 程度である。構成Cは同じ機構 (`CONFIG_FLASH_LOAD_SIZE=0`、ROM 領域 1 MB) を .config とリンク結果で確認したが、超過ビルドは行っていない。
- 修正提案先: zephyrproject-rtos/zephyr (soc/telink)。SoC の Kconfig が原因であり、MCUboot 側の変更は不要。

#### MB-4 (FL-X1): 最大セクタ数が 128 にフォールバックし、既定構成の MCUboot がどのイメージも起動しない

- 重大度: High。既定構成のブートローダが毎回の起動で停止する。Critical としない理由は、Flash を破壊しないこと、初回起動で必ず発覚すること、ビルド時に Kconfig と CMake の警告が出ること、設定だけで回避できることである。第1版では Flash のページを 4 KB と仮定して Low としていたが、Flash 担当の調査でドライバのレイアウトが 256 B と分かり、さらに反証担当の実行で影響が「スワップされない」ではなく「起動しない」であると分かったため、評価を改めた。
- 分類: リポジトリ間の統合問題 (MCUboot のボード設定 × Zephyr のドライバと DTS)。
- 該当構成: A、B、C。ただし upstream 無改変の組み合わせでは、構成A・Bは MB-1、構成Cは MB-2 が先に立つため、この問題は単独では表面化しない。MB-1 または MB-2 を解消した時点で現れる。
- ファイルと行:
  - Zephyr drivers/flash/soc_flash_b91.c 205-210 行: ページ 256 B。slot0/slot1 (0x70000) は 1792 セクタ、scratch (0x4000) は 64 セクタ。
  - Zephyr subsys/storage/flash_map/flash_map_layout.c 43-60、97-117 行: flash_area_get_sectors() はドライバのレイアウトを使い、配列を超えると -ENOMEM を返す。DT の erase-block-size を実行時に参照する経路はない。
  - Zephyr dts/riscv/telink/telink_b91.dtsi の flash ノード (構成A: 64-67 行、構成C: 102-105 行): `erase-block-size` なし。
  - MCUboot boot/zephyr/boards/tlsr9518adk80d_tlsr9518.conf 4 行: `CONFIG_BOOT_MAX_IMG_SECTORS=4096`。
  - MCUboot boot/zephyr/Kconfig (構成A: 621-635 行、構成B: 546-560 行、構成C: 921-935 行): BOOT_MAX_IMG_SECTORS は `depends on !BOOT_MAX_IMG_SECTORS_AUTO`、AUTO は既定 y。
  - MCUboot boot/zephyr/include/mcuboot_config/mcuboot_config.h (構成A: 349-359 行、構成B: 322-332 行、構成C: 463-473 行): AUTO で最小セクタ数を計算できない場合は 128。
  - MCUboot boot/bootutil/src/loader.c。構成A・B: boot_prepare_image_for_update() (構成A 2069-2082 行) が primary のセクタ読み出し失敗でイメージヘッダを読む前に戻り、boot_validate_slot() がヘッダ不正と判定する。構成C: context_boot_go() (2019-2031 行) が警告を出し、boot_prepare_image_for_update() を呼ばない。
- 発生条件: `west build -b tlsr9518adk80d bootloader/mcuboot/boot/zephyr` (既定設定)。sysbuild 経由でも同じ値になる。スワップ方式には依存しない (boot_read_sectors() は全方式で共通の入口。静的確認)。
- 影響: 起動のたびに "Failed reading sectors; BOOT_MAX_IMG_SECTORS=128 - too small?"、"Image in the primary slot is not valid!"、"Unable to find bootable image" を出して停止する。slot1 の内容には関係しない。Flash は変更されない。
- 根本原因: ボード conf の代入が BOOT_MAX_IMG_SECTORS_AUTO により無視され、DT に erase-block-size がないため自動計算も失敗する。ドライバのレイアウト、DT、MCUboot のボード設定の3者が整合していない。
- 検証結果:
  - 設定値: 構成A・B・Cのビルドで Kconfig 警告 (`BOOT_MAX_IMG_SECTORS ... was assigned the value '4096' but got the value ''`) と CMake 警告 (`falling back to 128 sector default`) を確認。3つの ELF で sector_buffers が 0xc00 バイト (3 × 128 × 8) であることを確認。
  - 挙動 (モデル): native_sim の Flash シミュレータに B91 と同じパーティション表と 256 B の消去単位を設定し、slot0 と slot1 に署名済みイメージを置いて MCUboot を実行した。最大セクタ数 128 では構成A (v2.2.0) と構成C (40b6c74e、原本ツリー) の両方が上記3行を出して停止した。構成Aで 4096 にすると、スワップ (test) が完了し、再起動で revert された。
  - モデルの仮定: シミュレータは DT の erase-block-size を必須とするため、自動計算のフォールバックは再現できず、`CONFIG_BOOT_MAX_IMG_SECTORS_AUTO=n` と 128 を明示して同じマクロ値にした。構成Bは実行していない (該当関数が構成Aと同一であることを diff で確認)。構成Cの 128 の実行には陽性対照がない。
- 回避設定の副作用 (静的計算、未ビルド): 4096 にすると sector_buffers が 98,304 B になり、B91 向けの RAM 使用量は構成A・Bで約 124 KB (128 KB の 95%)、構成Cでは 128 KB を超えてリンクできない見込みである。必要最小値は 1792 (43,008 B)。また、スワップ状態領域が大きくなるが、imgtool は既定の 128 セクタで見積もるため、スロット末尾に掛かるイメージが署名時に検出されない。
- 修正提案先:
  - mcu-tools/mcuboot: ボード conf に `CONFIG_BOOT_MAX_IMG_SECTORS_AUTO=n` を追加し、値を 1792〜2048 にする。変更が小さく責務も明確。
  - zephyrproject-rtos/zephyr: ドライバのページレイアウトと DT の erase-block-size を一致させる。DT に 4096 を足すだけでは自動計算が 112 になる一方で実行時は 1792 のままとなり、同じ失敗になる。レイアウトを 4 KB に揃える場合は NVS など他の利用者に影響するため、FL-6 の方針と合わせて判断する。
- 実機で確認すべき点: 256 B セクタで運用すると、MCUboot のトレーラ消去が 256 B 単位になり、ドライバは 0x81 のページ消去を使う。搭載 Flash が非対応なら、回避設定でもトレーラが壊れるおそれがある (FL-6)。

#### MB-5: 遅延ログモードでログスレッドの終了を待たない (構成A・B)

- 重大度: Low。ログの欠落のみ。既定の MCUboot 設定 (CONFIG_LOG_MODE_MINIMAL=y) では該当コードはコンパイルされない。
- ファイルと行: boot/zephyr/main.c。構成A: 119 行 (`K_SEM_DEFINE(boot_log_sem, 1, 1)`)、398-408 行。構成B: 119 行、405-415 行。
- 根本原因: セマフォの初期値が 1 のため、zephyr_boot_log_stop() の k_sem_take() が即座に成功し、ログスレッドが残りのメッセージを処理する前に do_boot() へ進む。
- 構成Cでの状態: 修正済みのコードを確認 (main.c 87 行で初期値 0、140-160 行で k_wakeup() と LOG_PANIC() を追加)。実行による確認は行っていない。
- 修正提案先: mcu-tools/mcuboot (v2.2.0 系列のみ。現行版では対応済み)。

#### MB-6: boot_console_init() の失敗が無視される

- 重大度: Low。
- ファイルと行: 構成A main.c 426-427 行 (`__ASSERT(rc == 0, ...)` のみ。アサート無効時は失敗しても boot_serial_start() へ進む)、513 行 (CONFIG_BOOT_SERIAL_WAIT_FOR_DFU、戻り値を確認しない)。構成C main.c 349 行 (同じく確認しない)。構成Cの boot_serial_enter() は 182-186 行で FIH_PANIC に変更済み。
- 影響: コンソール (UART または CDC-ACM) の初期化に失敗した場合、リカバリ待ちが機能しないまま進む。WAIT_FOR_DFU ではタイムアウト後に通常起動するため実害は小さい。
- 修正提案先: mcu-tools/mcuboot。

#### MB-7: RISC-V の制御移譲で周辺の後始末が行われない

- 重大度: Medium (未確認の懸念を含む)。
- 分類: 共通 (MCUboot の RISC-V 経路)。
- ファイルと行: 構成C boot/zephyr/arch/riscv.c 26-53 行 (irq_lock() のみ)。比較対象の boot/zephyr/arch/arm.c は 103 行で sys_clock_disable()、112-123 行で USB の停止、127 行で割り込みの後始末、131-134 行でキャッシュの無効化を行う。構成Cの B91 向け MCUboot では `CONFIG_BOOT_DISABLE_CACHES=y` (boot/zephyr/Kconfig 1335-1343 行、CPU_HAS_ICACHE/DCACHE に依存して既定 y) となるが、RISC-V 経路では参照されず効果がない。構成A・Bも ARM 以外の経路には usb_disable() がない (main.c 180-183 行は ARM 経路内)。
- 共通実装で確認した事実: RISC-V では USB、システムタイマ、キャッシュ、PLIC の状態がブートローダのままアプリへ渡る。BOOT_DISABLE_CACHES の help が述べる動作は RISC-V では実装されていない。
- B91 への影響の推測: UART コンソールだけを使う場合、アプリ側が mie/mip、PLIC、タイマ、UART を再初期化するため問題になりにくい。派生FWが B91 の USB デバイスコントローラを持ち、ブートローダで CDC-ACM のシリアルリカバリ (特に CONFIG_BOOT_SERIAL_WAIT_FOR_DFU) を使う場合は、USB が接続状態のままアプリへ渡り、ホストから見て切断なしにデバイスが再初期化される。この挙動は upstream に B91 の UDC がないため確認できない。
- 修正提案先: mcu-tools/mcuboot (RISC-V 経路の後始末、または BOOT_DISABLE_CACHES の依存関係の見直し)。

#### MB-8: 構成Cで `CONFIG_FLASH_LOAD_OFFSET` が絶対アドレスになる

- 重大度: Low (未確認の懸念を含む)。
- 分類: バージョン固有 (構成Cの Zephyr、boards/telink)。
- ファイルと行: boards/telink/tlsr9518adk80d/Kconfig.defconfig 12-13 行 (`config FLASH_LOAD_OFFSET default $(dt_chosen_reg_addr_hex,...) if USE_DT_CODE_PARTITION`)、scripts/west_commands/runners/spi_burn.py 59-63 行。
- 確認した事実: 構成Cではパーティションが `zephyr,mapped-partition` になり、`CONFIG_BOOTLOADER_MCUBOOT=y` のアプリで `CONFIG_FLASH_LOAD_OFFSET=0x20010000` となる (構成Aは 0x10000)。リンカ (`__rom_region_start=0x20010000`) と MCUboot はこの値を使わないため起動経路には影響しない。一方、spi_burn ランナーは `--dt-flash y` 指定時に `CONFIG_FLASH_LOAD_OFFSET` をそのまま `--addr` として書き込みツールへ渡す。共通ランナー (core.py の flash_address_from_build_conf) は `CONFIG_FLASH_USES_MAPPED_PARTITION` を見て分岐するが、spi_burn.py は対応していない。
- 未確認: 書き込みツール (SPI_burn) が 0x20010000 をどう扱うか。`--dt-flash` の既定は無効で、既定の `--addr` は 0x0 である。
- 修正提案先: zephyrproject-rtos/zephyr (ボードの Kconfig.defconfig の残存定義、または spi_burn.py)。

#### 参考: 既定のスワップ方式の不一致

アプリ側の既定は構成Aが `CONFIG_MCUBOOT_BOOTLOADER_MODE_SWAP_USING_MOVE`、構成Cが `CONFIG_MCUBOOT_BOOTLOADER_MODE_SWAP_USING_OFFSET`、MCUboot 側の既定は構成A・Cとも `CONFIG_BOOT_SWAP_USING_SCRATCH` である。sysbuild を使わずに個別にビルドする場合は利用者が一致させる必要がある。B91 固有ではなく、指摘には数えない。

## 5. 独立反証の結果

Critical と High の指摘 (候補を含む) は、その調査を担当していないサブエージェントに、対象コード、検証可能な主張、再現条件、一次資料を渡して反証を1回試みさせた。反証担当には調査担当の作業メモを見せていない。

| 対象 | 結果 | 根拠 |
|---|---|---|
| MB-1 | 支持 (Critical 維持) | 条件コンパイル、RAM ロードなどの別経路、フックによる回避を検討したがいずれも成立しない。flash_area_read の範囲検査は通り、Flash ドライバが 0xBE030200 へ実際に書き込む。0xBE030000 に対応する HAL/DTS の定義はなく、RAM 容量 (256 KB) でもコピー長を収容できない。限定条件 (破損は未確認、初回起動で顕在化、upstream 無改変の構成に限る) と表現の修正 (エントリの呼び方、「存在しない」の言い方、対応ボードの位置付け) を反映した |
| MB-2 | 支持 (High 維持、影響範囲を拡大) | include 順序をコンパイルコマンドで確認。Kconfig、コマンドライン、sysbuild のいずれでも回避できない (sysbuild は反証担当が追加ビルドで確認)。環境不備の可能性は各リポジトリの HEAD と pristine ビルドで否定。アプリ側の bootutil 利用コードにも波及する点を追加した |
| MB-4 (FL-X1) | 支持 (High 維持、影響の記述を修正) | 256 B のレイアウトが実際に使われること、3構成の ELF で有効値が 128 であること、sysbuild でも変わらないことを確認。native_sim のモデルで構成A・Cを実行し、スワップされないだけでなく slot0 も起動しないことを観測した。回避値 4096 の RAM 上の副作用と、DTS だけでは直らない点を追加した |
| USB-1 | 重大度変更 (High 候補 → Medium) | 機構は成立する (解放が usb_transfer() の直後で、最初のパケットですら解放後に読まれる。ring_buffer.h の契約に反する。ツリー内の実 UDC ドライバはコピー型とポインタ保持型のどちらでも露出する)。ただし上書きの必要条件はリング容量の超過であり、既定構成では破棄が避けられない状況に限られる。hw-flow-control 有効時も「必ず発生」ではなく、書き込みが排出を上回る場合か転送途中のホスト停止に限られる。調査担当の最悪値 (5000 中 3909) は書き込みが協調優先度という条件に依存していた |
| MB-1 の構成Cでの状態 | 支持 | ジャンプ先の計算、flash map、署名済みイメージ先頭 (オフセット 0x200 に `j start`) が一致。`CONFIG_FLASH_LOAD_OFFSET=0x20010000` はリンクと MCUboot に影響しないが、書き込みランナーへの影響 (MB-8) を追加した |

## 6. 問題間の依存関係

- MB-1、MB-2、MB-4: 構成A・Bは MB-1 により起動できず、MB-1 が解消された構成Cは MB-2 によりビルドできない。どちらを解消しても、次に MB-4 により既定構成の MCUboot はイメージを起動しない。upstream の指定リビジョンの組み合わせには、無改変かつ既定設定で B91 のアプリを MCUboot から起動できる構成がない。
- MB-2 は hal_telink の include 公開方法 (4.2 節 HAL-1) と同じ根本原因を持つ。
- MB-4 は FL-6 (256 B のページレイアウト) と FL-7 (DT に erase-block-size がない) に依存する。FL-6 の方針 (4 KB へ統一するか 256 B を維持するか) が決まらないと、MB-4 の DT 側の修正値が決まらない。
- FL-4 (失敗を検出できない) は FL-6 の未確認事項 (0x81 非対応品での消去失敗) を隠す。
- MGR-1 と MGR-4 は、Legacy CDC-ACM の実行文脈 (受信コールバックが USB ワークキュー上で動く) と poll_out の破棄動作に依存する (4.3 節)。
- MGR-5 は KC-3 と LOG-3 を同じ根本原因 (同一 UART の共有を検出する仕組みがない) としてまとめたもの。構成Aでは MGR-2 が同じ共有条件でハングに至る。
- MB-2 により、構成Cでは tlsr9518adk80d 向け smp_svr がリンクできず、構成Cの B91 向け MCUmgr の確認は .config までにとどまる。共通実装は native_sim で確認した。
- USB-1 と MGR-4 は同じ場面 (CDC ACM へ poll_out で大量に送る) で重なる。hw-flow-control を無効にすると満杯時は破棄 (MGR-4)、有効にすると未接続時の永久ブロック (USB-4) と上書き (USB-1) の問題がある。
- USB-2 は、usb_transfer の完了コールバックに状態が渡らない設計 (意図された制限) に起因し、USB-3 と同じく usb_transfer.c の状態管理に依存する。
- MB-7 (制御移譲時に USB を止めない) は、ブートローダで CDC-ACM を使う派生構成でだけ USB の指摘と関係する。
- FL-5 (Flash 操作中の割り込み禁止) の間は UART の受信 FIFO があふれ得る。SMP は要求と応答が交互に進むため通常は重ならないと推測するが、未確認。

## 7. 修正提案先と優先順位

### upstream への提案 (現行 main に存在する問題。構成Cで確認したもの)

| 優先 | 指摘 | 提案先 | 根拠 |
|---|---|---|---|
| 1 | MB-2 (HAL-1) | mcu-tools/mcuboot。併せて zephyrproject-rtos/hal_telink | 現行の組み合わせで B91 向けの MCUboot と DFU アプリがビルドできない。衝突を持ち込んだのは MCUboot 側の一般的な名前のヘッダで、修正が小さく他ボードに影響しない。hal_telink の include 範囲の縮小は Zephyr 側ドライバの include 修正と対になり変更範囲が大きい |
| 2 | MB-4 (FL-X1)、FL-6、FL-7 | mcu-tools/mcuboot (ボード conf) と zephyrproject-rtos/zephyr (ドライバのレイアウトと DT) | MB-2 を直しても既定構成の MCUboot は起動しない。ボード conf の修正は即効性がある。Zephyr 側はレイアウトの方針 (4 KB へ統一するか 256 B を維持するか) を先に決める必要があり、Flash 品種の確定 (実機) が前提になる |
| 3 | FL-1、FL-2、FL-3、FL-4 | zephyrproject-rtos/zephyr (drivers/flash) | ドライバ単体で完結する。FL-3 は重大度こそ Low だが結果が全面消去であり、修正は小さい。1コミット1論理変更で分ける |
| 4 | MB-3、MB-8 | zephyrproject-rtos/zephyr (soc/telink、boards/telink) | SoC とボードの Kconfig が原因。MB-3 はブートローダ自身の破壊につながるがビルド時に検出されない |
| 5 | MGR-1、MGR-4、MGR-5 (KC-3)、KC-1、MGR-9 | zephyrproject-rtos/zephyr (MCUmgr、drivers/console) | 共通実装の問題。既定値の見直しとビルド時検査が中心 |
| 6 | USB-1、USB-2、USB-3、USB-4、USB-5、USB-7〜12 | zephyrproject-rtos/zephyr (subsys/usb/device) | Legacy スタックは非推奨で削除予定のため、受理は不確実。提案前に保守方針を確認する。派生FW側での修正が実質的な対処先になる |
| 7 | HAL-2、HAL-3、HAL-4 | zephyrproject-rtos/hal_telink | HAL-2 はデバッグ用の -O0 ビルドでだけ問題になる |
| 8 | MB-6、MB-7 | mcu-tools/mcuboot | 低優先。MB-7 は B91 の USB を使う構成でだけ意味を持つ |

提案の前提として、AGENTS.md と doc/contribute/ に従い、バグ修正には公開 Issue を伴わせる。MGR-3 のようにセキュリティ上の性質を持つものは公開 Issue にせず、.github/SECURITY.md の手順に従う。

### 現行 main では解消済みで、v4.1.0 系 (構成A) にだけ残る問題

| 指摘 | 対応 |
|---|---|
| MB-1 (Critical) | MCUboot v2.2.0 系の RISC-V 経路は B91 を起動できない。新しい MCUboot へ更新するか、派生FW側で do_boot() を XIP ジャンプに差し替える。現行 main への修正提案は不要 |
| MGR-2、MGR-3、MGR-6 | 派生FWが v4.1.0 相当の uart_mcumgr.c と serial_util.c を使う場合は、現行 main と同等の変更を取り込む。MGR-3 は安定版ブランチへの対応要否をセキュリティ手順で確認する |
| USB-6、MB-5、KC-2 | 同上 (影響は小さい) |

### B91 キーボードFW (構成Aに近い構成) での当面の設定上の対処

- MCUboot: `CONFIG_BOOT_MAX_IMG_SECTORS_AUTO=n` と `CONFIG_BOOT_MAX_IMG_SECTORS=1792` 以上 (RAM 使用量に注意)。ブートローダのサイズが 64 KB を超えないことを自分で確認する。
- MCUmgr: `CONFIG_UART_MCUMGR_RX_BUF_COUNT` を 5 以上にする。uart-mcumgr はコンソール、ログ、シェルと別の UART または CDC-ACM にする。
- CDC ACM: hw-flow-control を付けない。`CONFIG_USB_CDC_ACM_RINGBUF_SIZE` を符号化後の最大応答より大きくする。
- Flash: Flash を複数スレッドから使う場合はアプリ側で直列化する。rodata 上の大きなデータを直接 flash_write() に渡さない。settings の NVS は `CONFIG_SETTINGS_NVS_SECTOR_SIZE_MULT` と `CONFIG_SETTINGS_NVS_SECTOR_COUNT` を明示する。
- ビルド: -O0 (`CONFIG_NO_OPTIMIZATIONS`) で Flash を操作しない。
- Zephyr を新しい版へ移行するときは、KC-4 (UART トランスポートの Kconfig の依存関係の変更) を確認する。

## 8. 再現手順と最小検証コード

検証コードの本体は付録 A に収録した。作業ディレクトリは揮発するため、再現時は付録からファイルを復元する。コマンド中のパスは 0 章の作業ディレクトリからの相対で示す。

### MCUboot (MB-1〜MB-4)

```bash
# MB-1 (構成A): ビルドして逆アセンブル
. envA.sh && cd wsA
west build -b tlsr9518adk80d -d build/A/mcuboot-default bootloader/mcuboot/boot/zephyr
riscv64-zephyr-elf-objdump -d build/A/mcuboot-default/zephyr/zephyr.elf | grep -B3 -A3 'lui.*0xbe030'
# アプリ側のエントリ確認
west build -b tlsr9518adk80d -d build/A/mcuboot-app-hello zephyr/samples/hello_world -- \
  -DCONFIG_BOOTLOADER_MCUBOOT=y -DCONFIG_MCUBOOT_SIGNATURE_KEY_FILE=\"bootloader/mcuboot/root-rsa-2048.pem\"
riscv64-zephyr-elf-nm build/A/mcuboot-app-hello/zephyr/zephyr.elf | grep -E ' (entry|__rom_region_start)$'

# MB-2 (構成C): 素のビルドが失敗する
. envC.sh && cd wsC
west build -p always -b tlsr9518adk80d -d build/C/mcuboot-default bootloader/mcuboot/boot/zephyr

# MB-2 の原因切り分けと構成Cの do_boot 確認 (検証用コピー。対象ツリーは変更しない)
cp -r bootloader/mcuboot /tmp/mcuboot-C-wa && cd /tmp/mcuboot-C-wa
mv boot/zephyr/include/watchdog.h boot/zephyr/include/mcuboot_wdt_shim.h
sed -i 's|#include <watchdog.h>|#include <mcuboot_wdt_shim.h>|' boot/zephyr/watchdog.c boot/zephyr/include/mcuboot_config/mcuboot_config.h
sed -i 's|#include "watchdog.h"|#include "mcuboot_wdt_shim.h"|' boot/zephyr/usbd_dfu.c
west build -p always -b tlsr9518adk80d -d build/C/mcuboot-default-wa /tmp/mcuboot-C-wa/boot/zephyr
riscv64-zephyr-elf-objdump -d build/C/mcuboot-default-wa/zephyr/zephyr.elf --disassemble=do_boot

# MB-3 (構成A): 64 KB を超える MCUboot がリンクできることの確認
# button.overlay: / { aliases { mcuboot-button0 = &key_1; mcuboot-led0 = &led_blue; }; };
west build -p always -b tlsr9518adk80d -d build/A/mcuboot-big bootloader/mcuboot/boot/zephyr -- \
  -DCONFIG_MCUBOOT_SERIAL=y -DCONFIG_BOOT_SERIAL_WAIT_FOR_DFU=y -DCONFIG_BOOT_MGMT_ECHO=y \
  -DCONFIG_LOG_MODE_MINIMAL=n -DCONFIG_LOG_MODE_DEFERRED=y -DCONFIG_MCUBOOT_LOG_LEVEL_DBG=y \
  -DCONFIG_ASSERT=y -DCONFIG_UART_CONSOLE=n -DCONFIG_LOG_BACKEND_UART=n -DCONFIG_CBPRINTF_COMPLETE=y \
  -DEXTRA_DTC_OVERLAY_FILE=button.overlay
```

### Flash、hal_telink

```bash
# ドライバ論理のホスト用モデル (付録 A.1)。FAIL が FL-1、FL-2、FL-3 に対応する
cd work/flash/model
gcc -m32 -O1 -I shim -I . -o model model_main.c /home/user/b91-audit/wsA/zephyr/drivers/flash/soc_flash_b91.c && ./model

# RAM コードの配置 (HAL-2)。-O0 のときだけ Flash アドレスへの呼び出しが現れる
west build -b tlsr9518adk80d -d build/A/flash-common zephyr/tests/drivers/flash/common
west build -b tlsr9518adk80d -d build/A/flash-common-O0 zephyr/tests/drivers/flash/common -- -DCONFIG_NO_OPTIMIZATIONS=y
riscv64-zephyr-elf-objdump -d -j ram_code build/A/flash-common-O0/zephyr/zephyr.elf | grep '# 2000'

# MB-2 (HAL-1) のアプリ側の再現。構成Cで失敗し、構成Aで成功する
#   imgmgr.conf: BOOTLOADER_MCUBOOT、FLASH、FLASH_MAP、STREAM_FLASH、IMG_MANAGER、MCUBOOT_IMG_MANAGER、NVS、SETTINGS、SETTINGS_NVS を y
west build -b tlsr9518adk80d -d build/C/flash-imgmgr zephyr/samples/hello_world -- -DEXTRA_CONF_FILE=imgmgr.conf

# HAL-4: 全 B91 ドライバを有効にした構成と、I2C だけの構成
#   kitchen.conf: FLASH、SPI、I2C、PWM、ADC、ENTROPY_GENERATOR、NETWORKING、NET_L2_IEEE802154、IEEE802154、NET_IPV6、TEST_RANDOM_GENERATOR を y
west build -b tlsr9518adk80d -d build/A/flash-kitchen zephyr/samples/hello_world -- -DEXTRA_CONF_FILE=kitchen.conf
west build -b tlsr9518adk80d -d build/A/flash-i2conly zephyr/samples/hello_world -- -DCONFIG_I2C=y
```

### MB-4 (FL-X1) の native_sim モデル

```bash
# b91like.overlay (付録 A.4) で Flash シミュレータを B91 と同じ配置、消去単位 256 B にする
# sect128.conf: CONFIG_BOOT_MAX_IMG_SECTORS_AUTO=n、CONFIG_BOOT_MAX_IMG_SECTORS=128、CONFIG_FLASH_SIMULATOR_DOUBLE_WRITES=y
west build -b native_sim -d build/A/nsim-128 bootloader/mcuboot/boot/zephyr -- \
  -DEXTRA_DTC_OVERLAY_FILE=b91like.overlay -DEXTRA_CONF_FILE=sect128.conf -DEXTRA_CFLAGS=-DCONFIG_FLASH_BASE_ADDRESS=0
# mkflash.sh (付録 A.4) で slot0 と slot1 に B91 向け hello_world の zephyr.signed.bin を置き、slot1 を test 保留にする
sh mkflash.sh flash.bin build/A/mcuboot-app-hello/zephyr/zephyr.signed.bin build/A/mcuboot-app-hello/zephyr/zephyr.signed.bin
build/A/nsim-128/zephyr/zephyr.exe -flash=flash.bin
# 期待: "Failed reading sectors; BOOT_MAX_IMG_SECTORS=128 - too small?" → "Image in the primary slot is not valid!"
# sect4096.conf (4096) で同じ手順を行うとスワップが完了する。ジャンプ後の異常終了は native_sim では想定どおり
```

### MCUmgr、設定・ログ

```bash
# B91 向けの .config の確認。mcumgr-uart0.overlay: / { chosen { zephyr,uart-mcumgr = &uart0; }; };
west build -b tlsr9518adk80d -d build/A/mcumgr-b91-serial zephyr/samples/subsys/mgmt/mcumgr/smp_svr -- \
  -DEXTRA_CONF_FILE=overlay-serial.conf -DEXTRA_DTC_OVERLAY_FILE=mcumgr-uart0.overlay      # 構成Cは serial.conf
# KC-1: overlay を外すとコンパイルエラーになる

# モック UART の ztest (付録 A.2)
west build -b native_sim -d build/A/mcumgr-ut-smp work/mcumgr/ut -- -DEXTRA_CONF_FILE=smp.conf
build/A/mcumgr-ut-smp/zephyr/zephyr.exe
#   期待: 構成A 5 pass / 6 fail (04、05、06、08、09、10)、構成C 8 pass / 3 fail (04、05、08)
#   緩和策の確認: -DCONFIG_UART_MCUMGR_RX_BUF_COUNT=8 を追加すると 04 と 05 が pass
# 共有 UART (MGR-5)
west build -b native_sim -d build/A/mcumgr-ut-shared work/mcumgr/ut -- -DEXTRA_CONF_FILE=shared-log.conf \
  -DDTC_OVERLAY_FILE=shared-log.overlay -DCONFIG_LOG_BACKEND_NATIVE_POSIX=n -DCONFIG_NATIVE_UART_0_ON_STDINOUT=y
#   構成Cは最後のオプションを -DCONFIG_UART_NATIVE_PTY_0_ON_STDINOUT=y にする
build/A/mcumgr-ut-shared/zephyr/zephyr.exe -test="uart_mcumgr_smp::test_12_shared_uart_log_interleave"

# 既存テスト
west twister -p qemu_riscv32 -T zephyr/tests/subsys/logging/log_backend_uart -s logging.backend.uart.single --outdir out -j 2
```

### USB

```bash
# モック UDC の ztest (付録 A.3)。既定は 2 CDC + HID
west build -b native_sim -d build/A/usb-mock-2cdc work/usb/mock_udc
build/A/usb-mock-2cdc/zephyr/zephyr.exe | grep OBS
# キーボード相当 (1 CDC + HID)
west build -b native_sim -d build/A/usb-mock-1cdc work/usb/mock_udc -- -DDTC_OVERLAY_FILE=one_cdc.overlay
# USB-11 (3 CDC、既定の 4 スロット)
west build -b native_sim -d build/A/usb-mock-3cdc work/usb/mock_udc -- -DDTC_OVERLAY_FILE=three_cdc.overlay -DEXTRA_CONF_FILE=slots_default.conf
build/A/usb-mock-3cdc/zephyr/zephyr.exe -test="usb_audit::test_15_multi_instance_slots"
# 既存テスト
west twister -p native_sim -T zephyr/tests/subsys/usb/device --outdir out -j 2
```

テストとの対応: t03、t04、t14 が USB-1、t05a〜d が USB-2、t07 と t13a〜d が USB-3、t11 が USB-4、t09 が USB-5、t06 が USB-6・7・8、t10 が USB-9、t08 が USB-10、t15 が USB-11。USB-1 の反証では、同じハーネスに境界条件と速度比のケース (r1〜r6) を追加し、ティックを 100 kHz にして実行した。

## 9. 参照資料

- 各リビジョンのソースと doc/: Zephyr 7823374e、25a34046。MCUboot 2d61c318、346f7374、40b6c74e。hal_telink 4226c7fc。
- Zephyr: include/zephyr/drivers/flash.h、doc/hardware/peripherals/flash.rst、include/zephyr/drivers/uart.h、include/zephyr/usb/usb_device.h、include/zephyr/drivers/usb/usb_dc.h、include/zephyr/sys/ring_buffer.h、doc/kernel/data_structures/ring_buffers.rst、doc/services/device_mgmt/smp_transport.rst、doc/connectivity/usb/device/usb_device.rst (構成A)、doc/services/connectivity/usb/device/usb_device.rst (構成C)、doc/releases/migration-guide-4.4.rst、migration-guide-4.5.rst、dts/bindings/mtd/soc-nv-flash.yaml、dts/bindings/mtd/zephyr,mapped-partition.yaml (構成C)。
- MCUboot: docs/design.md、docs/readme-zephyr.md (各リビジョン同梱)。
- hal_telink: tlsr9/drivers/B91 の flash.c、flash.h、mspi.h、plic.c、core.h、gpio.h、sys.h、watchdog.h、reg_include/。
- USB-IF (usb.org から取得): Universal Serial Bus Specification Revision 2.0 (5.8.3、9.1.1、9.2.7、9.4.7、9.4.10)、CDC 1.2 と PSTN Subclass 1.2 (5.3.1、6.3.10、6.3.11、6.5.4)。
- 取得できなかった一次資料: Flash 品種 (Puya P25Q80U、P25Q16 系) のデータシート、Telink TLSR9518 のデータシートと UART のハードウェア仕様、Telink 純正の B91 ドライバ SDK。このため、Flash の消去・書き込み時間、0x81 のページ消去への対応、保護ビットの既定値、未マップ領域へのアクセス時の挙動、UART の割り込み状態ビットの詳細は未確認として扱った。メモリマップは hal_telink のソースと DTS で代替した。
- 参照していないもの: Issue、PR、コミット履歴、第三者パッチ、派生FW、既存の監査記録、fork の他ブランチ。

## 10. 未確認事項と実機で確認すべき項目

### 未確認事項

- B91 固有の実行時挙動の全般。B91 のエミュレータがなく、ビルド、逆アセンブル、ホスト用モデル、native_sim のモックによる確認にとどまる。
- USB の指摘 (USB-1〜12) の B91 での発現。派生 UDC の実装 (コールバックと SETUP の文脈、usb_dc_ep_write() の受理単位とバッファ保持、NAK の保持、RESET 通知の回数) に依存する。
- 構成Bは MCUboot の既定構成のビルドと逆アセンブルだけを行った。その他はソース比較による。
- 構成Cの tlsr9518adk80d 向け MCUboot と smp_svr は、MB-2 のためそのままではリンクできない。MCUboot の実行時経路は include 名だけを変えた検証用コピーで確認した。smp_svr は .config までの確認である。
- 構成Cで実行していないもの: USB の一部のテスト (t05c/d、t13c/d、t15)、-O0 ビルド (HAL-2)、async 経路と PM 経路 (MGR-7、LOG-5。B91 非該当)、64 KB を超える MCUboot のリンク (MB-3)。
- tests/drivers/flash/common は構成A・Cともビルドだけで、実行していない (実機が必要)。
- MGR-3 が既知の問題かどうか (履歴とアドバイザリを参照していない)。
- MB-8 の書き込みツール (SPI_burn) の挙動。
- 実ホスト (Windows、Linux、macOS、UEFI) のリセット回数、SET_CONFIGURATION の再送、通知の wIndex の扱い。
- 新スタック (USB Device Next) の CDC ACM に同種の問題があるかは対象外で調べていない。

### 実機で確認すべき項目

MCUboot

- 構成A・Bの MCUboot が 0xBE030000 へ書き込んだときの挙動 (例外の種類、ハングかリセットループか)。
- MB-1、MB-2、MB-4 を回避した状態で、MCUboot からアプリが起動し、スワップ (test、confirm、revert) が完了すること。スワップの所要時間、scratch の消耗、電断時の復帰。
- 回避設定 (最大セクタ数 1792 以上) での RAM 使用量と、構成Cでのリンク可否。
- sys_init() と clock_init() をブートローダとアプリで2回実行した場合の挙動。MCUboot が残す UART、mtimecmp、PLIC の状態がアプリの再初期化で問題にならないこと。
- USB を有効にしたままアプリへ制御を移した場合の挙動 (MB-7)。
- B91 のブート ROM が Flash 上の複数オフセットで起動イメージを探す場合の、slot1 の内容との関係 (ROM の仕様は未確認)。

Flash

- flash_read_mid() で JEDEC ID を読み、品種と容量を確定する。ステータスレジスタの保護ビットも読む。
- tests/drivers/flash/common を実行する (4 KB 未満の消去で 0x81 の動作を確認)。
- 消去 (256 B、4 KB、64 KB) とページ書き込み中の割り込み遅延を GPIO のトグルで実測し、UART 受信、USB、キースキャンへの影響を確認する。
- 2 スレッドから同時に Flash を使い `-EACCES` の発生を確認する。
- rodata 上の 4 KB を超えるデータを flash_write() に渡し `-ENOMEM` を確認する。
- `CONFIG_NO_OPTIMIZATIONS=y` で Flash の書き込みと消去が動作するか確認する。
- 書き込みの前後に 0x20000000 のマップを直接読み、キャッシュ不整合の有無を確認する。

MCUmgr、ログ

- CDC-ACM 経由で複数行の要求 (イメージのアップロード) を連続送信し、`CONFIG_UART_MCUMGR_RX_BUF_COUNT` が 2 と 8 のときの再送回数と所要時間を比べる (MGR-1)。
- 符号化後 1024 バイトを超える応答が CDC-ACM で欠落するか (MGR-4)。
- B91 の UART が RX エラー時に FIFO が空のまま割り込み状態を保持するか (MGR-2。保持するなら構成Aは単独使用でもハングする)。
- uart0 でログと SMP を共有した状態で、使用するホストツールが行の途中のフレームを復元できるか (MGR-5)。uart_b91 の poll_out の送信位置インデックスの競合で送信が乱れないか。
- MCUboot のシリアルリカバリとの相互運用。

USB

- 端末を一時停止した状態でログを大量に出力し、再開後の出力に重複や逆順がないか (USB-1)。poll_out 1バイトの実コストとバルク IN の排出速度。
- PC の起動 (ファームウェア段階から OS)、スリープ復帰、ハブの抜き差しの後に、CDC ACM 上の割り込み駆動 TX が出力を続けるか (USB-2)。UDC が通知する RESET の回数。
- 構成済みのデバイスへ SET_CONFIGURATION を再送した後も CDC ACM の送信が続くか (USB-3)。
- PC 未接続で起動し、hw-flow-control 付きの CDC ACM へ 1 KB を超えて出力してスレッドが停止しないか (USB-4)。
- uart_line_ctrl_set() をホスト未接続時に呼んだ場合の停止時間 (USB-8)。
- 複合デバイスの記述子で CDC の bDataInterface と Union が一致するか (USB-7)。

## 11. 検証予算の台帳

上限: ビルド 80、テスト実行 120、同一条件の再試行 3。数え方: west build または twister による1構成のビルドを1件 (設定や一時コードを変えた再ビルドも1件)、twister の1シナリオ実行・エミュレータ実行・ホスト用モデルの1回実行をテスト1件とする。ホスト gcc による小さなモデルのコンパイルと静的解析は数えない。

| 担当 | ビルド | テスト | 備考 |
|---|---|---|---|
| main (環境、MCUboot) | 20 | 0 | 環境要因の再試行 4 件 (cryptography 未導入、tf-psa-crypto 未取得、古いビルドディレクトリ、検証用の include 回避策の試行) と設定誤り 2 件を含む |
| flash (Flash、hal_telink) | 10 | 2 | 上限 14 / 15 |
| usb | 11 | 11 | 上限 24 / 45 |
| mcumgr (MCUmgr、設定・ログ) | 15 | 11 | 上限 16 / 25 |
| 反証 (MCUboot) | 1 | 0 | sysbuild 経路の確認 |
| 反証 (セクタ数上限) | 4 | 4 | native_sim のモデル |
| 反証 (USB-1) | 2 | 2 | 境界条件と速度比 |
| 合計 | 63 / 80 | 30 / 120 | 同一条件の失敗再試行は最大 2 回 (上限 3) |

内訳 (構成別): ビルドは構成A 32、構成B 1、構成C 26、対照 (MB-4 の native_sim モデル) 4。テスト実行は構成A 16、構成C 8、両構成共通のホスト用モデル 2、対照 4。

## 12. 制約と代替環境

- 実機なし。B91 のエミュレータもないため、B91 固有の実行時挙動は逆アセンブル、リンク結果、モデルによる検証にとどまる。
- SDK は各リビジョンの指定版 (0.17.0、1.0.1) を使用した。代替環境は使っていない。
- Python は 3.13 の単一 venv を両構成で共用した。
- 構成Cの MCUboot は MB-2 のためそのままではビルドできず、実行時経路の確認には include 名だけを変えた検証用コピーを使った。対象ツリーは変更していない。
- USB は upstream に B91 のデバイスコントローラがないため、native_sim にリンクしたモック UDC で共通実装を検証した。arm のツールチェーンは導入しておらず、他の実ボード向けのビルドは行っていない。
- 数え方の解釈: 検証用の小さなホストプログラムを gcc でコンパイルすることはビルド構成に数えず、その実行をテスト実行1件と数えた。環境要因や設定誤りで失敗したビルドも1件と数えた。
- コミットメッセージには、プロジェクトの AGENTS.md が求める Assisted-by トレーラを付けていない。この作業環境の規則がコミットへのモデル識別子の記載を禁じているためである。Signed-off-by も指示に従い付けていない。

## 付録 A. 検証コード

対象ツリーの外に置いた一時的な検証コードである。修正パッチではない。コメントの一部は英語のまま収録した。

### A.1 Flash ドライバのホスト用モデル (work/flash/model)

<details>
<summary>model_main.c</summary>

```c
/*
 * Host model harness for drivers/flash/soc_flash_b91.c (unmodified driver source).
 * Assumptions: ILP32 host build (-m32) so that off_t/size_t/pointer widths match RV32;
 * the HAL is mocked at API level with NOR semantics (program = AND, erase = 0xFF) over a
 * 1 MiB region mmap'ed at 0x20000000 (XIP address in the B91 devicetree).
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <zephyr/drivers/flash.h>
#include "flash.h"

#define FBASE 0x20000000u
#define FSIZE 0x100000u
extern const struct device model_flash_dev;
extern int (*const model_flash_init)(const struct device *);
static const struct flash_driver_api *api;
static uint8_t *fmem;

/* op log */
enum { OP_EP, OP_ES, OP_E32, OP_E64, OP_W, OP_R };
static unsigned n_ops[6];
static unsigned long last_len;
static int huge_len_seen, src_in_flash_seen;
static unsigned oob_erase_ops;
static size_t heap_limit = 4096;
static int reenter_mode; /* 1: call write from inside erase step (models preempting thread) */
static int reenter_rc = 1;

void *k_malloc(size_t size) { if (size > heap_limit) return NULL; return malloc(size); }
void k_free(void *p) { free(p); }

static void maybe_reenter(void)
{
	if (reenter_mode) {
		static uint8_t d[4] = {1, 2, 3, 4};
		reenter_mode = 0;
		reenter_rc = api->write(&model_flash_dev, 0xF4000, d, sizeof(d));
	}
}
static void er(unsigned long addr, unsigned long sz, int op)
{
	n_ops[op]++;
	if (addr % sz) { printf("  !! erase op %d at unaligned addr 0x%lx\n", op, addr); }
	addr &= ~(sz - 1); /* real NOR erases the containing unit */
	if (addr >= FSIZE) {
		/* HAL sends only addr[23:0]; a 1 MiB device ignores the upper address bits */
		oob_erase_ops++;
		addr &= (FSIZE - 1);
	}
	memset(fmem + addr, 0xff, sz);
	maybe_reenter();
}
void flash_erase_page(unsigned int addr) { er(addr, 256, OP_EP); }
void flash_erase_sector(unsigned long addr) { er(addr, 4096, OP_ES); }
void flash_erase_32kblock(unsigned int addr) { er(addr, 0x8000, OP_E32); }
void flash_erase_64kblock(unsigned int addr) { er(addr, 0x10000, OP_E64); }
void flash_write_page(unsigned long addr, unsigned long len, unsigned char *buf)
{
	n_ops[OP_W]++; last_len = len;
	if ((uintptr_t)buf >= FBASE && (uintptr_t)buf < FBASE + FSIZE) src_in_flash_seen = 1;
	if (len > FSIZE || addr + len > FSIZE) { huge_len_seen = 1; return; }
	for (unsigned long i = 0; i < len; i++) fmem[addr + i] &= buf[i];
}
void flash_read_page(unsigned long addr, unsigned long len, unsigned char *buf)
{
	n_ops[OP_R]++; last_len = len;
	if (len > FSIZE || addr + len > FSIZE) { huge_len_seen = 1; return; }
	memcpy(buf, fmem + addr, len);
}

static int fails;
#define CHECK(name, cond) do { int ok_ = (cond); printf("%-74s %s\n", name, ok_ ? "PASS" : "FAIL"); if (!ok_) fails++; } while (0)
#define OBSERVE(name, fmt, ...) printf("%-74s OBSERVED " fmt "\n", name, __VA_ARGS__)

int main(void)
{
	static uint8_t buf[8192], pat[8192];
	int rc;

	fmem = mmap((void *)FBASE, FSIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
	if (fmem != (void *)FBASE) { perror("mmap"); return 2; }
	api = model_flash_dev.api;
	model_flash_init(&model_flash_dev);
	printf("sizeof(off_t)=%zu sizeof(size_t)=%zu sizeof(void*)=%zu\n", sizeof(off_t), sizeof(size_t), sizeof(void *));

	/* T1 zero length */
	CHECK("T1 read len=0 -> 0", api->read(&model_flash_dev, 0, buf, 0) == 0);
	CHECK("T1 write len=0 -> 0", api->write(&model_flash_dev, 0, buf, 0) == 0);
	CHECK("T1 erase len=0 -> 0", api->erase(&model_flash_dev, 0, 0) == 0);
	CHECK("T1 erase len=0 at out-of-range offset -> 0 (no range check)", api->erase(&model_flash_dev, 0x7fffff00, 0) == 0);

	/* T2 range checks */
	CHECK("T2 read offset<0 -> -EINVAL", api->read(&model_flash_dev, -1, buf, 1) == -EINVAL);
	CHECK("T2 read end==size ok", api->read(&model_flash_dev, FSIZE - 16, buf, 16) == 0);
	CHECK("T2 read end>size -> -EINVAL", api->read(&model_flash_dev, FSIZE - 16, buf, 17) == -EINVAL);
	CHECK("T2 write end>size -> -EINVAL", api->write(&model_flash_dev, FSIZE - 16, buf, 17) == -EINVAL);
	CHECK("T2 erase end>size -> -EINVAL", api->erase(&model_flash_dev, FSIZE - 256, 512) == -EINVAL);
	huge_len_seen = 0; n_ops[OP_R] = 0;
	rc = api->read(&model_flash_dev, 0x1000, buf, 0xFFFFF800u);
	OBSERVE("T2 read offset=0x1000 len=0xFFFFF800 (offset+len wraps to 0x800)", "rc=%d hal_read_calls=%u hal_len=0x%lx huge=%d", rc, n_ops[OP_R], last_len, huge_len_seen);
	CHECK("T2 ...wrapping range must be rejected with -EINVAL", rc == -EINVAL && !huge_len_seen);
	huge_len_seen = 0; n_ops[OP_W] = 0;
	rc = api->write(&model_flash_dev, 0x1000, buf, 0xFFFFF800u);
	OBSERVE("T2 write offset=0x1000 len=0xFFFFF800", "rc=%d hal_write_calls=%u hal_len=0x%lx huge=%d", rc, n_ops[OP_W], last_len, huge_len_seen);
	CHECK("T2 ...wrapping range must be rejected with -EINVAL", rc == -EINVAL && !huge_len_seen);
	memset(n_ops, 0, sizeof(n_ops));
	memset(fmem, 0x00, FSIZE);
	rc = api->erase(&model_flash_dev, 0x1000, 0x7FFFF000u);
	{
		unsigned erased = 0;
		for (unsigned i = 0; i < FSIZE; i++) erased += (fmem[i] == 0xff);
		OBSERVE("T2 erase offset=0x1000 len=0x7FFFF000 (offset+len = 0x80000000)", "rc=%d", rc);
		memset(n_ops, 0, sizeof(n_ops)); oob_erase_ops = 0;
		memset(fmem, 0x00, FSIZE);
		rc = api->erase(&model_flash_dev, 0x1000, 0xFFFFF000u);
		erased = 0;
		for (unsigned i = 0; i < FSIZE; i++) erased += (fmem[i] == 0xff);
		OBSERVE("T2 erase offset=0x1000 len=0xFFFFF000 (offset+len wraps to 0)", "rc=%d ops: page=%u sector=%u 32k=%u 64k=%u, ops beyond device=%u, bytes erased=0x%x of 0x%x", rc, n_ops[OP_EP], n_ops[OP_ES], n_ops[OP_E32], n_ops[OP_E64], oob_erase_ops, erased, FSIZE);
	}
	CHECK("T2 ...wrapping erase range must be rejected with -EINVAL", rc == -EINVAL);

	/* T3 erase decomposition: exactness (no over/under erase), randomized */
	srand(1234);
	int bad = 0; unsigned total_ops = 0;
	for (int it = 0; it < 3000 && !bad; it++) {
		memset(fmem, 0x00, FSIZE);
		unsigned start = (rand() % (FSIZE / 256)) * 256u;
		unsigned maxp = (FSIZE - start) / 256;
		unsigned len = (1 + rand() % maxp) * 256u;
		if (it % 3 == 0) { start &= ~0xfffu; len = (len + 0xfff) & ~0xfffu; if (start + len > FSIZE) len = FSIZE - start; if (!len) continue; }
		memset(n_ops, 0, sizeof(n_ops));
		rc = api->erase(&model_flash_dev, start, len);
		total_ops += n_ops[0] + n_ops[1] + n_ops[2] + n_ops[3];
		if (rc) { bad = 1; printf("  erase rc=%d start=0x%x len=0x%x\n", rc, start, len); break; }
		for (unsigned i = 0; i < FSIZE; i++) {
			uint8_t exp = (i >= start && i < start + len) ? 0xff : 0x00;
			if (fmem[i] != exp) { bad = 1; printf("  mismatch at 0x%x start=0x%x len=0x%x\n", i, start, len); break; }
		}
	}
	CHECK("T3 erase decomposition erases exactly the requested range (3000 random)", !bad);
	memset(n_ops, 0, sizeof(n_ops));
	api->erase(&model_flash_dev, 0x10000, 0x70000);
	OBSERVE("T3 erase slot0 (0x10000,0x70000) op counts", "page=%u sector=%u 32k=%u 64k=%u", n_ops[OP_EP], n_ops[OP_ES], n_ops[OP_E32], n_ops[OP_E64]);
	memset(n_ops, 0, sizeof(n_ops));
	api->erase(&model_flash_dev, 0xF4000, 0xB000);
	OBSERVE("T3 erase storage (0xF4000,0xB000) op counts", "page=%u sector=%u 32k=%u 64k=%u", n_ops[OP_EP], n_ops[OP_ES], n_ops[OP_E32], n_ops[OP_E64]);
	memset(n_ops, 0, sizeof(n_ops));
	api->erase(&model_flash_dev, 0xF4100, 0xF00);
	OBSERVE("T3 erase (0xF4100,0xF00) sub-sector op counts", "page=%u sector=%u", n_ops[OP_EP], n_ops[OP_ES]);
	CHECK("T4 erase unaligned offset -> -EINVAL", api->erase(&model_flash_dev, 0x1001, 256) == -EINVAL);
	CHECK("T4 erase unaligned len -> -EINVAL", api->erase(&model_flash_dev, 0x1000, 255) == -EINVAL);

	/* T5 write/read round trip + flash-resident source */
	for (unsigned i = 0; i < sizeof(pat); i++) pat[i] = (uint8_t)(i * 7 + 3);
	api->erase(&model_flash_dev, 0xF4000, 0x3000);
	CHECK("T5 write 5000 bytes at unaligned offset from RAM", api->write(&model_flash_dev, 0xF4003, pat, 5000) == 0);
	CHECK("T5 read back", api->read(&model_flash_dev, 0xF4003, buf, 5000) == 0 && memcmp(buf, pat, 5000) == 0);
	api->erase(&model_flash_dev, 0xF8000, 0x3000);
	src_in_flash_seen = 0; heap_limit = 4096;
	rc = api->write(&model_flash_dev, 0xF8000, (void *)(FBASE + 0xF4003), 100);
	CHECK("T5 flash->flash write 100 bytes, heap 4096: rc==0, HAL sees RAM buffer", rc == 0 && !src_in_flash_seen);
	rc = api->write(&model_flash_dev, 0xF8100, (void *)(FBASE + 0xF4003), 5000);
	OBSERVE("T5 flash->flash write 5000 bytes with 4096-byte heap", "rc=%d (%s)", rc, rc == -ENOMEM ? "-ENOMEM" : "other");
	CHECK("T5 ...API contract: source in SoC flash must be supported", rc == 0);
	heap_limit = 0;
	rc = api->write(&model_flash_dev, 0xF8100, (void *)(FBASE + 0xF4003), 16);
	OBSERVE("T5 flash->flash write 16 bytes with no heap (HEAP_MEM_POOL_SIZE=0)", "rc=%d", rc);
	CHECK("T5 ...API contract: source in SoC flash must be supported", rc == 0);
	heap_limit = 4096;
	CHECK("T5 semaphore released after -ENOMEM (next write ok)", api->write(&model_flash_dev, 0xF8100, pat, 16) == 0);

	/* T6 contention: second caller while first holds the lock between HAL steps */
	reenter_mode = 1; reenter_rc = 1;
	rc = api->erase(&model_flash_dev, 0x80000, 0x20000);
	OBSERVE("T6 write issued by another context during multi-step erase", "erase rc=%d, concurrent write rc=%d (%s)", rc, reenter_rc, reenter_rc == -EACCES ? "-EACCES" : "other");
	CHECK("T6 ...concurrent caller should be serialized, not failed", reenter_rc == 0);

	/* T7 parameters / layout */
	const struct flash_parameters *p = api->get_parameters(&model_flash_dev);
	const struct flash_pages_layout *l; size_t ls;
	api->page_layout(&model_flash_dev, &l, &ls);
	OBSERVE("T7 parameters", "write_block_size=%zu erase_value=0x%x layout=%zu x %zu bytes", p->write_block_size, p->erase_value, l->pages_count, l->pages_size);
	CHECK("T7 layout covers device", ls == 1 && l->pages_count * l->pages_size == FSIZE);

	printf("failed checks: %d\n", fails);
	return 0;
}
```

</details>

<details>
<summary>shim/flash.h</summary>

```c
/* Mock of hal_telink tlsr9/drivers/B91/flash.h API used by soc_flash_b91.c (host model) */
#pragma once
#define PAGE_SIZE 256
void flash_erase_page(unsigned int addr);
void flash_erase_sector(unsigned long addr);
void flash_erase_32kblock(unsigned int addr);
void flash_erase_64kblock(unsigned int addr);
void flash_write_page(unsigned long addr, unsigned long len, unsigned char *buf);
void flash_read_page(unsigned long addr, unsigned long len, unsigned char *buf);
```

</details>

<details>
<summary>shim/zephyr/device.h</summary>

```c
#pragma once
struct device { const void *api; void *data; };
#define DT_INST(n, c) c
#define DT_REG_SIZE(x) 0x100000
#define DT_REG_ADDR(x) 0x20000000u
#define DT_PROP(x, p) 1
#define POST_KERNEL 0
#define CONFIG_FLASH_INIT_PRIORITY 50
#define CONFIG_FLASH_PAGE_LAYOUT 1
#define DEVICE_API(cls, name) const struct cls##_driver_api name
#define DEVICE_DT_INST_DEFINE(inst, init_fn, pm, data_p, cfg, lvl, prio, api_p) \
	const struct device model_flash_dev = { .api = (api_p), .data = (data_p) }; \
	int (*const model_flash_init)(const struct device *) = (init_fn)
```

</details>

<details>
<summary>shim/zephyr/kernel.h</summary>

```c
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <errno.h>
#include <sys/types.h>
struct k_sem { unsigned int count, limit; };
typedef int k_timeout_t;
#define K_NO_WAIT 0
static inline void k_sem_init(struct k_sem *s, unsigned int c, unsigned int l) { s->count = c; s->limit = l; }
static inline int k_sem_take(struct k_sem *s, k_timeout_t t) { (void)t; if (s->count == 0) return -EBUSY; s->count--; return 0; }
static inline void k_sem_give(struct k_sem *s) { if (s->count < s->limit) s->count++; }
void *k_malloc(size_t size);
void k_free(void *p);
#define ARG_UNUSED(x) (void)(x)
```

</details>

<details>
<summary>shim/zephyr/drivers/flash.h</summary>

```c
#pragma once
#include <zephyr/kernel.h>
#include <zephyr/device.h>
struct flash_parameters { size_t write_block_size; uint8_t erase_value; };
struct flash_pages_layout { size_t pages_count; size_t pages_size; };
struct flash_driver_api {
	int (*read)(const struct device *dev, off_t offset, void *data, size_t len);
	int (*write)(const struct device *dev, off_t offset, const void *data, size_t len);
	int (*erase)(const struct device *dev, off_t offset, size_t size);
	const struct flash_parameters *(*get_parameters)(const struct device *dev);
	void (*page_layout)(const struct device *dev, const struct flash_pages_layout **layout, size_t *layout_size);
};
```

</details>

### A.2 MCUmgr のモック UART テスト (work/mcumgr/ut、work/mcumgr/b91)

<details>
<summary>CMakeLists.txt</summary>

```cmake
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(audit_uart_mcumgr)
target_sources(app PRIVATE src/mock_uart.c src/main.c)
```

</details>

<details>
<summary>prj.conf</summary>

```text
CONFIG_ZTEST=y
CONFIG_ZTEST_STACK_SIZE=4096
CONFIG_IRQ_OFFLOAD=y
CONFIG_SERIAL=y
CONFIG_CONSOLE=y
CONFIG_UART_INTERRUPT_DRIVEN=y
CONFIG_NET_BUF=y
CONFIG_ZCBOR=y
CONFIG_BASE64=y
CONFIG_CRC=y
CONFIG_MCUMGR=y
CONFIG_UART_MCUMGR=y
CONFIG_MCUMGR_GRP_OS=y
CONFIG_MCUMGR_GRP_OS_ECHO=y
CONFIG_MCUMGR_TRANSPORT_NETBUF_SIZE=1100
CONFIG_SYSTEM_WORKQUEUE_STACK_SIZE=4096
CONFIG_MCUMGR_TRANSPORT_WORKQUEUE_STACK_SIZE=4096
CONFIG_UART_CONSOLE=n
CONFIG_POSIX_ARCH_CONSOLE=y
```

</details>

<details>
<summary>smp.conf</summary>

```text
CONFIG_MCUMGR_TRANSPORT_UART=y
```

</details>

<details>
<summary>raw.conf</summary>

```text
CONFIG_UART_MCUMGR_RAW_PROTOCOL=y
CONFIG_MCUMGR_TRANSPORT_RAW_UART=y
CONFIG_AUDIT_RAW=y
```

</details>

<details>
<summary>shared-log.conf</summary>

```text
CONFIG_MCUMGR_TRANSPORT_UART=y
CONFIG_AUDIT_SHARED_LOG=y
CONFIG_LOG=y
CONFIG_LOG_MODE_DEFERRED=y
CONFIG_UART_CONSOLE=y
CONFIG_POSIX_ARCH_CONSOLE=n
CONFIG_LOG_BACKEND_UART=y
CONFIG_LOG_PRINTK=n
CONFIG_LOG_DEFAULT_LEVEL=3
```

</details>

<details>
<summary>app.overlay</summary>

```dts
/ {
	chosen {
		zephyr,uart-mcumgr = &mock_uart;
	};

	mock_uart: mock-uart {
		compatible = "audit,mock-uart";
		status = "okay";
		current-speed = <115200>;
	};
};
```

</details>

<details>
<summary>shared-log.overlay</summary>

```dts
/ {
	chosen {
		zephyr,uart-mcumgr = &mock_uart;
		zephyr,log-uart = &log_uarts;
	};

	mock_uart: mock-uart {
		compatible = "audit,mock-uart";
		status = "okay";
		current-speed = <115200>;
	};

	log_uarts: log_uarts {
		compatible = "zephyr,log-uart";
		uarts = <&mock_uart>;
	};
};
```

</details>

<details>
<summary>src/mock_uart.h</summary>

```c
/* Verification-only mock UART for the uart_mcumgr audit. */
#ifndef AUDIT_MOCK_UART_H_
#define AUDIT_MOCK_UART_H_

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define MOCK_SPIN_LIMIT 100000

struct mock_uart_stats {
	uint32_t is_pending_calls;
	uint32_t cb_calls;
	bool spin_detected;
	uint32_t tx_dropped;
};

void mock_uart_reset(void);
/* queue bytes into the RX FIFO without raising the "interrupt" */
void mock_uart_feed(const uint8_t *data, size_t len);
/* run the registered IRQ callback in the caller's (thread) context: CDC ACM style */
void mock_uart_fire_thread(void);
/* run the registered IRQ callback in real ISR context via irq_offload */
void mock_uart_fire_isr(void);
/* assert an IRQ-pending condition that is not RX (TX-ready/error style) */
void mock_uart_set_non_rx_pending(bool on);
/* limit bytes accepted by poll_out before dropping (0 = unlimited): CDC ACM poll_out model */
void mock_uart_set_tx_capacity(size_t cap);
/* busy-wait this long per transmitted byte (models a real UART character time) */
void mock_uart_set_tx_byte_time_us(uint32_t us);
size_t mock_uart_tx_len(void);
const uint8_t *mock_uart_tx_buf(void);
void mock_uart_tx_clear(void);
size_t mock_uart_rx_pending(void);
const struct mock_uart_stats *mock_uart_stats(void);

#endif
```

</details>

<details>
<summary>src/mock_uart.c</summary>

```c
/*
 * Verification-only mock UART implementing the interrupt-driven UART API.
 * Not a model of any specific controller; behaviours are selected by the test.
 */
#define DT_DRV_COMPAT audit_mock_uart

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/irq_offload.h>
#include <zephyr/version.h>
#include <string.h>
#include "mock_uart.h"

#define RX_CAP 8192
#define TX_CAP 16384

static uint8_t rx_q[RX_CAP];
static size_t rx_head, rx_tail;
static uint8_t tx_cap_buf[TX_CAP];
static size_t tx_len;
static size_t tx_capacity;
static uint32_t tx_byte_us;
static bool rx_irq_en, tx_irq_en, non_rx_pending;
static uart_irq_callback_user_data_t cb;
static void *cb_data;
static struct mock_uart_stats stats;
static const struct device *self;

void mock_uart_reset(void)
{
	rx_head = rx_tail = 0;
	tx_len = 0;
	tx_capacity = 0;
	tx_byte_us = 0;
	non_rx_pending = false;
	memset(&stats, 0, sizeof(stats));
}

void mock_uart_feed(const uint8_t *data, size_t len)
{
	if (rx_head == rx_tail) {
		rx_head = rx_tail = 0;
	}
	__ASSERT_NO_MSG(rx_tail + len <= RX_CAP);
	memcpy(&rx_q[rx_tail], data, len);
	rx_tail += len;
}

size_t mock_uart_rx_pending(void)
{
	return rx_tail - rx_head;
}

void mock_uart_fire_thread(void)
{
	if (cb != NULL && (rx_irq_en || tx_irq_en || non_rx_pending)) {
		stats.cb_calls++;
		cb(self, cb_data);
	}
}

static void offload(const void *p)
{
	ARG_UNUSED(p);
	mock_uart_fire_thread();
}

void mock_uart_fire_isr(void)
{
	irq_offload(offload, NULL);
}

void mock_uart_set_non_rx_pending(bool on)
{
	non_rx_pending = on;
}

void mock_uart_set_tx_capacity(size_t cap)
{
	tx_capacity = cap;
}

void mock_uart_set_tx_byte_time_us(uint32_t us)
{
	tx_byte_us = us;
}

size_t mock_uart_tx_len(void)
{
	return tx_len;
}

const uint8_t *mock_uart_tx_buf(void)
{
	return tx_cap_buf;
}

void mock_uart_tx_clear(void)
{
	tx_len = 0;
}

const struct mock_uart_stats *mock_uart_stats(void)
{
	return &stats;
}

static int m_poll_in(const struct device *dev, unsigned char *c)
{
	if (rx_head == rx_tail) {
		return -1;
	}
	*c = rx_q[rx_head++];
	return 0;
}

static void m_poll_out(const struct device *dev, unsigned char c)
{
	if ((tx_capacity != 0 && tx_len >= tx_capacity) || tx_len >= TX_CAP) {
		stats.tx_dropped++;
		return;
	}
	tx_cap_buf[tx_len++] = c;
	if (tx_byte_us != 0 && !k_is_in_isr()) {
		/* model a blocking UART: one character time per byte */
		k_busy_wait(tx_byte_us);
	}
}

static int m_fifo_fill(const struct device *dev, const uint8_t *d, int len)
{
	for (int i = 0; i < len; i++) {
		m_poll_out(dev, d[i]);
	}
	return len;
}

static int m_fifo_read(const struct device *dev, uint8_t *d, const int size)
{
	int n = 0;

	while (n < size && rx_head != rx_tail) {
		d[n++] = rx_q[rx_head++];
	}
	return n;
}

static void m_irq_tx_enable(const struct device *dev) { tx_irq_en = true; }
static void m_irq_tx_disable(const struct device *dev) { tx_irq_en = false; }
static int m_irq_tx_ready(const struct device *dev) { return tx_irq_en ? 1 : 0; }
static void m_irq_rx_enable(const struct device *dev) { rx_irq_en = true; }
static void m_irq_rx_disable(const struct device *dev) { rx_irq_en = false; }
static int m_irq_tx_complete(const struct device *dev) { return 1; }

static int m_irq_rx_ready(const struct device *dev)
{
	return (rx_irq_en && rx_head != rx_tail) ? 1 : 0;
}

static int m_irq_is_pending(const struct device *dev)
{
	stats.is_pending_calls++;
	if (non_rx_pending) {
		if (stats.is_pending_calls > MOCK_SPIN_LIMIT) {
			/* break the busy loop so the test can report it */
			stats.spin_detected = true;
			non_rx_pending = false;
		}
		return 1;
	}
	return m_irq_rx_ready(dev) || m_irq_tx_ready(dev);
}

#if ZEPHYR_VERSION_CODE >= ZEPHYR_VERSION(4, 5, 0)
static void m_irq_update(const struct device *dev) { }
#else
static int m_irq_update(const struct device *dev) { return 1; }
#endif

static void m_irq_callback_set(const struct device *dev, uart_irq_callback_user_data_t c,
			       void *ud)
{
	cb = c;
	cb_data = ud;
}

static int m_init(const struct device *dev)
{
	self = dev;
	return 0;
}

static DEVICE_API(uart, mock_api) = {
	.poll_in = m_poll_in,
	.poll_out = m_poll_out,
	.fifo_fill = m_fifo_fill,
	.fifo_read = m_fifo_read,
	.irq_tx_enable = m_irq_tx_enable,
	.irq_tx_disable = m_irq_tx_disable,
	.irq_tx_ready = m_irq_tx_ready,
	.irq_rx_enable = m_irq_rx_enable,
	.irq_rx_disable = m_irq_rx_disable,
	.irq_tx_complete = m_irq_tx_complete,
	.irq_rx_ready = m_irq_rx_ready,
	.irq_is_pending = m_irq_is_pending,
	.irq_update = m_irq_update,
	.irq_callback_set = m_irq_callback_set,
};

DEVICE_DT_INST_DEFINE(0, m_init, NULL, NULL, NULL, PRE_KERNEL_1,
		      CONFIG_KERNEL_INIT_PRIORITY_DEVICE, &mock_api);
```

</details>

<details>
<summary>src/main.c (T10 を除く)</summary>

```c
/*
 * Verification-only tests for drivers/console/uart_mcumgr.c + SMP UART transport.
 * The SMP-over-console encoder/decoder below is written from
 * doc/services/device_mgmt/smp_transport.rst and does not reuse serial_util.c.
 *
 * Assertions encode the behaviour expected from the specification / API contract,
 * so a FAIL documents a deviation. "OBS:" lines record raw observations.
 */
#include <zephyr/kernel.h>
#include <zephyr/ztest.h>
#include <zephyr/sys/printk.h>
#include <string.h>
#include "mock_uart.h"

#define SETTLE() k_sleep(K_MSEC(50))

/* ---------- independent helpers ---------- */
static uint16_t crc16_xmodem(const uint8_t *d, size_t n)
{
	uint16_t crc = 0;

	for (size_t i = 0; i < n; i++) {
		crc ^= (uint16_t)d[i] << 8;
		for (int b = 0; b < 8; b++) {
			crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
		}
	}
	return crc;
}

static const char b64c[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static size_t b64_enc(const uint8_t *in, size_t n, char *out)
{
	size_t o = 0;

	for (size_t i = 0; i < n; i += 3) {
		uint32_t v = in[i] << 16;
		size_t rem = n - i;

		if (rem > 1) {
			v |= in[i + 1] << 8;
		}
		if (rem > 2) {
			v |= in[i + 2];
		}
		out[o++] = b64c[(v >> 18) & 63];
		out[o++] = b64c[(v >> 12) & 63];
		out[o++] = rem > 1 ? b64c[(v >> 6) & 63] : '=';
		out[o++] = rem > 2 ? b64c[v & 63] : '=';
	}
	return o;
}

static int b64_val(char c)
{
	const char *p = strchr(b64c, c);

	return (p != NULL && c != '\0') ? (int)(p - b64c) : -1;
}

/* returns decoded length or -1 */
static int b64_dec(const char *in, size_t n, uint8_t *out)
{
	size_t o = 0;

	if (n % 4 != 0) {
		return -1;
	}
	for (size_t i = 0; i < n; i += 4) {
		int a = b64_val(in[i]), b = b64_val(in[i + 1]);
		int c = in[i + 2] == '=' ? -2 : b64_val(in[i + 2]);
		int d = in[i + 3] == '=' ? -2 : b64_val(in[i + 3]);

		if (a < 0 || b < 0 || c == -1 || d == -1) {
			return -1;
		}
		out[o++] = (a << 2) | (b >> 4);
		if (c >= 0) {
			out[o++] = ((b & 15) << 4) | (c >> 2);
			if (d >= 0) {
				out[o++] = ((c & 3) << 6) | d;
			}
		}
	}
	return (int)o;
}

/* Build SMP echo request (group 0, id 0, op write). Returns packet length. */
static size_t build_echo(uint8_t *pkt, const char *s, size_t slen, uint8_t seq)
{
	size_t o = 8;

	pkt[o++] = 0xa1;
	pkt[o++] = 0x61;
	pkt[o++] = 'd';
	if (slen < 24) {
		pkt[o++] = 0x60 + slen;
	} else if (slen < 256) {
		pkt[o++] = 0x78;
		pkt[o++] = slen;
	} else {
		pkt[o++] = 0x79;
		pkt[o++] = slen >> 8;
		pkt[o++] = slen & 0xff;
	}
	memcpy(&pkt[o], s, slen);
	o += slen;
	pkt[0] = 0x02; /* op write, version 0 */
	pkt[1] = 0;
	pkt[2] = (o - 8) >> 8;
	pkt[3] = (o - 8) & 0xff;
	pkt[4] = 0;
	pkt[5] = 0;
	pkt[6] = seq;
	pkt[7] = 0;
	return o;
}

static uint8_t enc_body[2048];
static char enc_b64[3072];

/* SMP over console encoding per smp_transport.rst; returns total bytes, fills line offsets */
static size_t console_encode(const uint8_t *pkt, size_t len, uint8_t *out, size_t *line_off,
			     size_t *nlines, const char *eol)
{
	uint16_t crc = crc16_xmodem(pkt, len);
	size_t blen, o = 0, n = 0;

	enc_body[0] = (len + 2) >> 8;
	enc_body[1] = (len + 2) & 0xff;
	memcpy(&enc_body[2], pkt, len);
	enc_body[2 + len] = crc >> 8;
	enc_body[3 + len] = crc & 0xff;
	blen = b64_enc(enc_body, len + 4, enc_b64);

	for (size_t i = 0; i < blen; i += 124) {
		size_t chunk = MIN(124, blen - i);

		line_off[n++] = o;
		out[o++] = i == 0 ? 0x06 : 0x04;
		out[o++] = i == 0 ? 0x09 : 0x14;
		memcpy(&out[o], &enc_b64[i], chunk);
		o += chunk;
		memcpy(&out[o], eol, strlen(eol));
		o += strlen(eol);
	}
	line_off[n] = o;
	*nlines = n;
	return o;
}

static uint8_t dec_body[4096];
static uint8_t dec_hdrs[4][8];
static size_t dec_lens[4];

/*
 * Decode all complete SMP-over-console packets found in tx. Returns number of valid packets;
 * *violations counts spec violations (line > 127, bad marker, bad base64, bad CRC/length).
 * Last valid packet is left in dec_body+2 with *plen.
 */
static int console_decode(const uint8_t *tx, size_t len, size_t *plen, int *violations)
{
	size_t pos = 0, body = 0;
	int pkts = 0;
	uint16_t expect = 0;

	*violations = 0;
	*plen = 0;
	while (pos < len) {
		const uint8_t *nl = memchr(&tx[pos], '\n', len - pos);
		size_t ll;
		int d;

		if (nl == NULL) {
			(*violations)++; /* unterminated frame */
			break;
		}
		ll = nl - &tx[pos] + 1;
		if (ll > 127) {
			(*violations)++;
		}
		if (ll >= 3 && tx[pos] == 0x06 && tx[pos + 1] == 0x09) {
			body = 0;
		} else if (ll >= 3 && tx[pos] == 0x04 && tx[pos + 1] == 0x14 && body > 0) {
			/* continuation */
		} else {
			(*violations)++;
			pos += ll;
			continue;
		}
		d = b64_dec(&tx[pos + 2], ll - 3, &dec_body[body]);
		if (d < 0) {
			(*violations)++;
			body = 0;
			pos += ll;
			continue;
		}
		body += d;
		if (body >= 2) {
			expect = (dec_body[0] << 8) | dec_body[1];
			if (body - 2 == expect) {
				if (expect >= 2 && crc16_xmodem(&dec_body[2], expect) == 0) {
					if (pkts < 4) {
						memcpy(dec_hdrs[pkts], &dec_body[2], 8);
						dec_lens[pkts] = expect - 2;
					}
					pkts++;
					*plen = expect - 2;
				} else {
					(*violations)++;
				}
				body = 0;
			} else if (body - 2 > expect) {
				(*violations)++;
				body = 0;
			}
		}
		pos += ll;
	}
	return pkts;
}

static uint8_t pkt[1200];
static uint8_t wire[2400];
static size_t line_off[32];
static char big[1024];

static void before(void *f)
{
	ARG_UNUSED(f);
	SETTLE();
	mock_uart_reset();
}

#if !defined(CONFIG_AUDIT_RAW)
static int send_echo_batch(size_t slen, uint8_t seq, bool isr)
{
	size_t plen, wlen, nlines, rlen;
	int viol;

	memset(big, 'k', sizeof(big));
	plen = build_echo(pkt, big, slen, seq);
	wlen = console_encode(pkt, plen, wire, line_off, &nlines, "\n");
	mock_uart_tx_clear();
	mock_uart_feed(wire, wlen);
	if (isr) {
		mock_uart_fire_isr();
	} else {
		mock_uart_fire_thread();
	}
	SETTLE();
	printk("OBS: echo slen=%u smp_pkt=%u wire=%u lines=%u ctx=%s -> tx=%u bytes\n",
	       (unsigned int)slen, (unsigned int)plen, (unsigned int)wlen, (unsigned int)nlines,
	       isr ? "isr" : "thread", (unsigned int)mock_uart_tx_len());
	return console_decode(mock_uart_tx_buf(), mock_uart_tx_len(), &rlen, &viol);
}

static int send_echo_per_line(size_t slen, uint8_t seq, const char *eol, int *viol, size_t *rlen)
{
	size_t plen, wlen, nlines;

	memset(big, 'k', sizeof(big));
	plen = build_echo(pkt, big, slen, seq);
	wlen = console_encode(pkt, plen, wire, line_off, &nlines, eol);
	mock_uart_tx_clear();
	for (size_t i = 0; i < nlines; i++) {
		mock_uart_feed(&wire[line_off[i]], line_off[i + 1] - line_off[i]);
		mock_uart_fire_isr();
		k_sleep(K_MSEC(2));
	}
	SETTLE();
	ARG_UNUSED(wlen);
	return console_decode(mock_uart_tx_buf(), mock_uart_tx_len(), rlen, viol);
}


/* T11: sweep payload sizes to exercise TX fragmentation edge cases (frame <= 127, CRC split) */
ZTEST(uart_mcumgr_smp, test_00_tx_rx_size_sweep)
{
	int bad = 0;

	for (size_t slen = 0; slen <= 420; slen++) {
		size_t rlen, exp;
		int viol;
		int n = send_echo_per_line(slen, (uint8_t)slen, "\n", &viol, &rlen);

		/* bf 61 72 <tstr hdr> <data> ff */
		exp = 8 + 4 + (slen < 24 ? 1 : (slen < 256 ? 2 : 3)) + slen;
		if (n != 1 || viol != 0 || rlen != exp) {
			bad++;
			printk("OBS: SWEEP slen=%u n=%d viol=%d rlen=%u exp=%u\n",
			       (unsigned int)slen, n, viol, (unsigned int)rlen, (unsigned int)exp);
		}
	}
	printk("OBS: SWEEP 0..420 bad=%d\n", bad);
	zassert_equal(bad, 0, "TX/RX framing failure in size sweep");
}

/* T1: single-frame request, response must be spec conformant */
ZTEST(uart_mcumgr_smp, test_01_roundtrip_single_frame)
{
	size_t rlen;
	int viol;
	int n = send_echo_per_line(5, 1, "\n", &viol, &rlen);

	printk("OBS: T1 pkts=%d viol=%d rsp_len=%u tx=%u\n", n, viol, (unsigned int)rlen,
	       (unsigned int)mock_uart_tx_len());
	zassert_equal(n, 1, "expected exactly one response packet");
	zassert_equal(viol, 0, "response violates SMP over console framing");
}

/* T1b: multi-frame request/response delivered one line per interrupt */
ZTEST(uart_mcumgr_smp, test_02_roundtrip_multi_frame_per_line)
{
	size_t rlen;
	int viol;
	int n = send_echo_per_line(700, 2, "\n", &viol, &rlen);

	printk("OBS: T2 pkts=%d viol=%d rsp_len=%u tx=%u\n", n, viol, (unsigned int)rlen,
	       (unsigned int)mock_uart_tx_len());
	zassert_equal(n, 1, "expected exactly one response packet");
	zassert_equal(viol, 0, "response violates SMP over console framing");
}

/* T2c: CRLF terminated lines */
ZTEST(uart_mcumgr_smp, test_03_crlf_lines)
{
	size_t rlen;
	int viol;
	int n = send_echo_per_line(5, 3, "\r\n", &viol, &rlen);

	printk("OBS: T3 CRLF pkts=%d viol=%d\n", n, viol);
	zassert_equal(n, 1, "CRLF terminated frame not accepted");
}

/*
 * T4: a 256 byte SMP packet (== default MCUMGR_TRANSPORT_UART_MTU, and satisfying the documented
 * relation RX_BUF_COUNT * RX_BUF_SIZE >= MTU) delivered in ONE callback invocation, as happens
 * when the "ISR" is a work item reading a USB ring buffer. Expected by the documented relation:
 * accepted.
 */
ZTEST(uart_mcumgr_smp, test_04_mtu_packet_single_batch_thread)
{
	int n = send_echo_batch(242, 4, false);

	printk("OBS: T4 rx_buf_count=%d pkts=%d\n", CONFIG_UART_MCUMGR_RX_BUF_COUNT, n);
	zassert_equal(n, 1, "MTU sized request delivered in one batch was dropped");
}

ZTEST(uart_mcumgr_smp, test_05_mtu_packet_single_batch_isr)
{
	int n = send_echo_batch(242, 5, true);

	printk("OBS: T5 rx_buf_count=%d pkts=%d\n", CONFIG_UART_MCUMGR_RX_BUF_COUNT, n);
	zassert_equal(n, 1, "MTU sized request delivered in one ISR was dropped");
}

/* T6: garbage without newline followed by a valid frame; then a retry */
ZTEST(uart_mcumgr_smp, test_06_garbage_then_frame)
{
	size_t rlen;
	int viol, n1, n2;

	memset(big, 'x', 200);
	mock_uart_feed(big, 200);
	mock_uart_fire_isr();
	n1 = send_echo_per_line(5, 6, "\n", &viol, &rlen);
	n2 = send_echo_per_line(5, 7, "\n", &viol, &rlen);
	printk("OBS: T6 first_after_garbage=%d retry=%d\n", n1, n2);
	zassert_equal(n2, 1, "retry after garbage must succeed");
	zassert_equal(n1, 1, "first frame after unterminated garbage was lost");
}

/* T7: over-long lines must not leak RX buffers */
ZTEST(uart_mcumgr_smp, test_07_overlong_lines_no_leak)
{
	size_t rlen;
	int viol, n;

	for (int i = 0; i < 10; i++) {
		memset(big, 'y', 300);
		big[300] = '\n';
		mock_uart_feed(big, 301);
		mock_uart_fire_isr();
		k_sleep(K_MSEC(2));
	}
	n = send_echo_per_line(5, 8, "\n", &viol, &rlen);
	printk("OBS: T7 pkts=%d\n", n);
	zassert_equal(n, 1, "transport dead after over-long lines");
}

/*
 * T8: poll_out that discards when its buffer is full (the documented behaviour of
 * cdc_acm_poll_out without hw flow control, modelled by tx capacity 1024 with no drain).
 */
ZTEST(uart_mcumgr_smp, test_08_tx_drop_model)
{
	size_t rlen;
	int viol, n;

	mock_uart_set_tx_capacity(1024);
	n = send_echo_per_line(900, 9, "\n", &viol, &rlen);
	printk("OBS: T8 tx_cap=1024 pkts=%d viol=%d tx=%u dropped=%u\n", n, viol,
	       (unsigned int)mock_uart_tx_len(), (unsigned int)mock_uart_stats()->tx_dropped);
	zassert_equal(mock_uart_stats()->tx_dropped, 0U,
		      "response bytes silently discarded by poll_out; uart_mcumgr_send gave no error");
}

/* T9: IRQ pending for a non-RX reason while RX FIFO is empty: ISR must return */
ZTEST(uart_mcumgr_smp, test_09_isr_non_rx_pending)
{
	mock_uart_set_non_rx_pending(true);
	mock_uart_fire_isr();
	printk("OBS: T9 is_pending_calls=%u spin_detected=%d\n",
	       mock_uart_stats()->is_pending_calls, mock_uart_stats()->spin_detected);
	mock_uart_set_non_rx_pending(false);
	zassert_false(mock_uart_stats()->spin_detected,
		      "ISR busy-looped while an IRQ was pending without RX data");
}

/* T10 (MGR-3 の再現) はこの記録には掲載しない。4.4 節の MGR-3 を参照。 */


#if defined(CONFIG_AUDIT_SHARED_LOG)
#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(audit_app, LOG_LEVEL_INF);

/*
 * T12: log backend and MCUmgr share one UART (the configuration tlsr9518adk80d gets with
 * console/log/mcumgr on uart0). poll_out takes one character time (87 us @115200).
 */
ZTEST(uart_mcumgr_smp, test_12_shared_uart_log_interleave)
{
	size_t rlen;
	int viol, n, lost = 0;

	mock_uart_set_tx_byte_time_us(87);
	for (int round = 0; round < 5; round++) {
		size_t plen, wlen, nlines;

		k_sleep(K_MSEC(300));
		mock_uart_tx_clear();
		for (int i = 0; i < 10; i++) {
			LOG_INF("audit log line %d round %d: keyboard matrix scan statistics", i,
				round);
		}
		k_sleep(K_MSEC(5)); /* log thread is now printing on the shared UART */
		plen = build_echo(pkt, "hello", 5, round);
		wlen = console_encode(pkt, plen, wire, line_off, &nlines, "\n");
		mock_uart_feed(wire, wlen);
		mock_uart_fire_isr();
		k_sleep(K_MSEC(300));
		n = console_decode(mock_uart_tx_buf(), mock_uart_tx_len(), &rlen, &viol);
		printk("OBS: T12 round=%d pkts=%d non_frame_lines=%d tx=%u\n", round, n, viol,
		       (unsigned int)mock_uart_tx_len());
		if (n != 1) {
			lost++;
		}
	}
	{
		/* show the bytes around the frame marker of the last round */
		const uint8_t *tx = mock_uart_tx_buf();
		size_t len = mock_uart_tx_len();

		for (size_t i = 0; i + 1 < len; i++) {
			if (tx[i] == 0x06 && tx[i + 1] == 0x09) {
				size_t s0 = i > 40 ? i - 40 : 0;

				printk("OBS: T12 context before marker: \"");
				for (size_t j = s0; j < i; j++) {
					printk("%c", tx[j] >= 0x20 && tx[j] < 0x7f ? tx[j] : '.');
				}
				printk("\" <06 09> ...\n");
				break;
			}
		}
	}
	zassert_equal(lost, 0, "SMP responses not recoverable line-wise when logs share the UART");
}
#endif

ZTEST_SUITE(uart_mcumgr_smp, NULL, NULL, before, NULL, NULL);

#else /* CONFIG_AUDIT_RAW */

/* Raw protocol: SMP packet sent as-is. */
ZTEST(uart_mcumgr_raw, test_01_raw_one_byte_per_irq)
{
	size_t plen = build_echo(pkt, "hello", 5, 1);

	for (size_t i = 0; i < plen; i++) {
		mock_uart_feed(&pkt[i], 1);
		mock_uart_fire_isr();
		k_sleep(K_MSEC(1));
	}
	SETTLE();
	printk("OBS: RAW1 one byte per irq -> tx=%u bytes\n", (unsigned int)mock_uart_tx_len());
	zassert_true(mock_uart_tx_len() > 8, "no raw response");
}

ZTEST(uart_mcumgr_raw, test_02_raw_whole_packet_one_irq)
{
	size_t plen = build_echo(pkt, "hello", 5, 2);

	printk("OBS: RAW2 feeding %u bytes in one IRQ with RX_BUF_COUNT=%d\n", (unsigned int)plen,
	       CONFIG_UART_MCUMGR_RX_BUF_COUNT);
	mock_uart_feed(pkt, plen);
	mock_uart_fire_isr();
	SETTLE();
	printk("OBS: RAW2 survived -> tx=%u bytes\n", (unsigned int)mock_uart_tx_len());
	zassert_true(mock_uart_tx_len() > 8, "no raw response");
}

ZTEST_SUITE(uart_mcumgr_raw, NULL, NULL, before, NULL, NULL);
#endif
```

</details>

<details>
<summary>b91/mcumgr-uart0.overlay</summary>

```dts
/ {
	chosen {
		zephyr,uart-mcumgr = &uart0;
	};
};
```

</details>

<details>
<summary>b91/A-style-overlay-serial.conf</summary>

```text
# Enable the serial MCUmgr transport.
CONFIG_BASE64=y
CONFIG_CRC=y
CONFIG_MCUMGR_TRANSPORT_UART=y
CONFIG_CONSOLE=y
```

</details>

### A.3 USB のモック UDC テスト (work/usb/mock_udc)

<details>
<summary>CMakeLists.txt</summary>

```cmake
# SPDX-License-Identifier: Apache-2.0
# 監査用の一時検証コード (out-of-tree)。Legacy USB device stack をモックUDC上で動かす。
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(b91_audit_usb_mock_udc)
zephyr_include_directories(${ZEPHYR_BASE}/subsys/usb/device)
target_sources(app PRIVATE src/mock_udc.c src/main.c)
```

</details>

<details>
<summary>prj.conf</summary>

```text
CONFIG_ZTEST=y
CONFIG_ZTEST_STACK_SIZE=8192
CONFIG_MAIN_STACK_SIZE=4096
CONFIG_IRQ_OFFLOAD=y
CONFIG_SERIAL=y
CONFIG_UART_LINE_CTRL=y
CONFIG_UART_USE_RUNTIME_CONFIGURE=y
CONFIG_USB_DEVICE_STACK=y
CONFIG_USB_NATIVE_POSIX=n
CONFIG_USB_DEVICE_HID=y
CONFIG_USB_MAX_NUM_TRANSFERS=8
CONFIG_USB_WORKQUEUE_STACK_SIZE=4096
CONFIG_LOG=y
CONFIG_LOG_MODE_IMMEDIATE=y
CONFIG_USB_DEVICE_LOG_LEVEL_WRN=y
CONFIG_USB_CDC_ACM_LOG_LEVEL_WRN=y
CONFIG_SYS_CLOCK_TICKS_PER_SEC=10000
```

</details>

<details>
<summary>slots_default.conf</summary>

```text
# USB_MAX_NUM_TRANSFERS を既定値 (4) に戻し、HID を外す
CONFIG_USB_MAX_NUM_TRANSFERS=4
CONFIG_USB_DEVICE_HID=n
```

</details>

<details>
<summary>app.overlay</summary>

```dts
/* 監査用: CDC ACM 2インスタンス (1つは hw-flow-control 付き) */
&zephyr_udc0 {
	cdc_acm_uart0: cdc_acm_uart0 {
		compatible = "zephyr,cdc-acm-uart";
	};
	cdc_acm_uart1: cdc_acm_uart1 {
		compatible = "zephyr,cdc-acm-uart";
		hw-flow-control;
	};
};
```

</details>

<details>
<summary>one_cdc.overlay</summary>

```dts
/* 監査用: キーボードFW相当の複合構成 (CDC ACM 1インスタンス + HID) */
&zephyr_udc0 {
	cdc_acm_uart0: cdc_acm_uart0 {
		compatible = "zephyr,cdc-acm-uart";
	};
};
```

</details>

<details>
<summary>three_cdc.overlay</summary>

```dts
/* 監査用: CDC ACM 3インスタンス (転送スロット数の既定値4との関係を確認) */
&zephyr_udc0 {
	cdc_acm_uart0: cdc_acm_uart0 {
		compatible = "zephyr,cdc-acm-uart";
	};
	cdc_acm_uart1: cdc_acm_uart1 {
		compatible = "zephyr,cdc-acm-uart";
		hw-flow-control;
	};
	cdc_acm_uart2: cdc_acm_uart2 {
		compatible = "zephyr,cdc-acm-uart";
	};
};
```

</details>

<details>
<summary>src/mock_udc.h</summary>

```c
/* 監査用モックUDC (legacy usb_dc API)。SPDX-License-Identifier: Apache-2.0 */
#ifndef MOCK_UDC_H_
#define MOCK_UDC_H_
#include <zephyr/kernel.h>
#include <zephyr/drivers/usb/usb_dc.h>

struct mock_stats {
	uint32_t ep_write_ok;
	uint32_t ep_write_eagain;
	uint32_t ep_write_disabled;
	uint32_t ep_enable;
	uint32_t ep_disable;
	uint32_t read_continue_disabled;
	uint32_t read_continue_fail_injected;
};
extern struct mock_stats mock_stats;
/* true: ホスト側イベント (SETUP/IN完了/OUT受信/バスイベント) を irq_offload でISR文脈から通知 */
extern bool mock_isr_mode;
/* true: usb_dc_ep_read_continue() を1回だけ -EIO で失敗させる */
extern bool mock_fail_read_continue_once;

/* ホスト: INトークン。デバイスがパケットを積んでいれば取り出し true、無ければ NAK (false) */
bool mock_host_in(uint8_t ep, uint8_t *buf, uint32_t *len);
/* ホスト: OUTパケット。受理なら true、NAK なら false */
bool mock_host_out(uint8_t ep, const uint8_t *data, uint32_t len);
/* ホスト: SETUPパケット (8バイト、リトルエンディアン生データ) */
void mock_host_setup(const uint8_t raw[8]);
/* バスイベント (RESET/SUSPEND/RESUME/DISCONNECTED...) */
void mock_bus_event(enum usb_dc_status_code code);
bool mock_ep_in_stalled(uint8_t ep);
bool mock_ep_in_pending(uint8_t ep);
bool mock_ep_enabled(uint8_t ep);
#endif
```

</details>

<details>
<summary>src/mock_udc.c</summary>

```c
/*
 * 監査用モックUDC: legacy usb_dc API を実装し、テストからホスト動作を注入する。
 * 仕様の模擬範囲:
 *  - usb_dc_ep_write は1回につき wMaxPacketSize まで受理 (rpi_pico/kinetis/mcux 型)。
 *    前パケット未回収なら -EAGAIN、無効EPなら -EINVAL。
 *  - OUT はパケット受信後 usb_dc_ep_read_continue まで NAK を保持 (usb_dc.h の契約)。
 * SPDX-License-Identifier: Apache-2.0
 */
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/irq_offload.h>
#include <zephyr/drivers/usb/usb_dc.h>
#include "mock_udc.h"

#define NUM_EP 8
#define EP_BUF 1024

struct mock_ep {
	bool enabled;
	bool stalled;
	uint16_t mps;
	uint8_t type;
	usb_dc_ep_callback cb;
	uint8_t buf[EP_BUF];
	uint32_t len;
	uint32_t off;
	bool busy; /* IN: パケット積載済み / OUT: 受信済みで NAK 保持中 */
};

static struct mock_ep in_ep[NUM_EP], out_ep[NUM_EP];
static usb_dc_status_callback status_cb;
struct mock_stats mock_stats;
bool mock_isr_mode;
bool mock_fail_read_continue_once;

static struct mock_ep *get_ep(uint8_t ep)
{
	uint8_t idx = ep & 0x7f;

	if (idx >= NUM_EP) {
		return NULL;
	}
	return (ep & 0x80) ? &in_ep[idx] : &out_ep[idx];
}

int usb_dc_attach(void) { return 0; }
int usb_dc_detach(void) { return 0; }
int usb_dc_reset(void)
{
	memset(in_ep, 0, sizeof(in_ep));
	memset(out_ep, 0, sizeof(out_ep));
	return 0;
}
int usb_dc_set_address(const uint8_t addr) { ARG_UNUSED(addr); return 0; }
void usb_dc_set_status_callback(const usb_dc_status_callback cb) { status_cb = cb; }

int usb_dc_ep_check_cap(const struct usb_dc_ep_cfg_data *const cfg)
{
	uint8_t idx = cfg->ep_addr & 0x7f;

	if (idx >= NUM_EP) {
		return -1;
	}
	if (idx == 0 && cfg->ep_type != USB_DC_EP_CONTROL) {
		return -1;
	}
	if (cfg->ep_mps > EP_BUF) {
		return -1;
	}
	return 0;
}

int usb_dc_ep_configure(const struct usb_dc_ep_cfg_data *const cfg)
{
	struct mock_ep *e = get_ep(cfg->ep_addr);

	if (!e) {
		return -EINVAL;
	}
	e->mps = cfg->ep_mps;
	e->type = cfg->ep_type;
	return 0;
}

int usb_dc_ep_set_stall(const uint8_t ep)
{
	struct mock_ep *e = get_ep(ep);

	if (!e) {
		return -EINVAL;
	}
	e->stalled = true;
	return 0;
}

int usb_dc_ep_clear_stall(const uint8_t ep)
{
	struct mock_ep *e = get_ep(ep);

	if (!e) {
		return -EINVAL;
	}
	e->stalled = false;
	return 0;
}

int usb_dc_ep_is_stalled(const uint8_t ep, uint8_t *const stalled)
{
	struct mock_ep *e = get_ep(ep);

	if (!e || !stalled) {
		return -EINVAL;
	}
	*stalled = e->stalled;
	return 0;
}

int usb_dc_ep_halt(const uint8_t ep) { return usb_dc_ep_set_stall(ep); }

int usb_dc_ep_enable(const uint8_t ep)
{
	struct mock_ep *e = get_ep(ep);

	if (!e) {
		return -EINVAL;
	}
	e->enabled = true;
	e->busy = false;
	e->len = 0;
	e->off = 0;
	mock_stats.ep_enable++;
	return 0;
}

int usb_dc_ep_disable(const uint8_t ep)
{
	struct mock_ep *e = get_ep(ep);

	if (!e) {
		return -EINVAL;
	}
	e->enabled = false;
	e->busy = false;
	e->len = 0;
	e->off = 0;
	mock_stats.ep_disable++;
	return 0;
}

int usb_dc_ep_flush(const uint8_t ep) { ARG_UNUSED(ep); return 0; }

int usb_dc_ep_write(const uint8_t ep, const uint8_t *const data,
		    const uint32_t data_len, uint32_t *const ret_bytes)
{
	struct mock_ep *e = get_ep(ep);
	unsigned int key;
	uint32_t n;

	if (!e || !(ep & 0x80)) {
		return -EINVAL;
	}
	key = irq_lock();
	if (!e->enabled) {
		mock_stats.ep_write_disabled++;
		irq_unlock(key);
		return -EINVAL;
	}
	if (e->busy) {
		mock_stats.ep_write_eagain++;
		irq_unlock(key);
		return -EAGAIN;
	}
	n = MIN(data_len, e->mps);
	if (ret_bytes == NULL && n < data_len) {
		irq_unlock(key);
		return -EINVAL;
	}
	if (n) {
		memcpy(e->buf, data, n);
	}
	e->len = n;
	e->busy = true;
	e->stalled = false;
	mock_stats.ep_write_ok++;
	if (ret_bytes) {
		*ret_bytes = n;
	}
	irq_unlock(key);
	return 0;
}

int usb_dc_ep_read_wait(uint8_t ep, uint8_t *data, uint32_t max_data_len,
			uint32_t *read_bytes)
{
	struct mock_ep *e = get_ep(ep);
	unsigned int key;
	uint32_t n;

	if (!e || (ep & 0x80)) {
		return -EINVAL;
	}
	key = irq_lock();
	if (data == NULL && max_data_len == 0) {
		if (read_bytes) {
			*read_bytes = e->len - e->off;
		}
		irq_unlock(key);
		return 0;
	}
	n = MIN(max_data_len, e->len - e->off);
	if (n) {
		memcpy(data, &e->buf[e->off], n);
	}
	e->off += n;
	if (read_bytes) {
		*read_bytes = n;
	}
	irq_unlock(key);
	return 0;
}

int usb_dc_ep_read_continue(uint8_t ep)
{
	struct mock_ep *e = get_ep(ep);

	if (!e || (ep & 0x80)) {
		return -EINVAL;
	}
	if (mock_fail_read_continue_once) {
		mock_fail_read_continue_once = false;
		mock_stats.read_continue_fail_injected++;
		return -EIO;
	}
	if (!e->enabled) {
		mock_stats.read_continue_disabled++;
		return -EINVAL;
	}
	if (e->off >= e->len) {
		e->busy = false; /* NAK 解除 */
		e->len = 0;
		e->off = 0;
	}
	return 0;
}

int usb_dc_ep_read(const uint8_t ep, uint8_t *const data,
		   const uint32_t max_data_len, uint32_t *const read_bytes)
{
	int ret = usb_dc_ep_read_wait(ep, data, max_data_len, read_bytes);

	if (ret) {
		return ret;
	}
	if (data == NULL && max_data_len == 0) {
		return 0;
	}
	return usb_dc_ep_read_continue(ep);
}

int usb_dc_ep_set_callback(const uint8_t ep, const usb_dc_ep_callback cb)
{
	struct mock_ep *e = get_ep(ep);

	if (!e) {
		return -EINVAL;
	}
	e->cb = cb;
	return 0;
}

int usb_dc_ep_mps(const uint8_t ep)
{
	struct mock_ep *e = get_ep(ep);

	return e ? e->mps : 0;
}

int usb_dc_wakeup_request(void) { return 0; }

/* ---- ホスト側 ---- */
struct host_op {
	int op; /* 0=IN 1=OUT 2=SETUP 3=BUS */
	uint8_t ep;
	const uint8_t *odata;
	uint8_t *idata;
	uint32_t len;
	uint32_t *ilen;
	enum usb_dc_status_code code;
	bool result;
};

static void do_host_op(const void *p)
{
	struct host_op *h = (struct host_op *)p;
	struct mock_ep *e;
	unsigned int key;

	switch (h->op) {
	case 0:
		e = get_ep(h->ep);
		key = irq_lock();
		if (!e || !e->busy) {
			irq_unlock(key);
			h->result = false;
			return;
		}
		if (h->idata && e->len) {
			memcpy(h->idata, e->buf, e->len);
		}
		if (h->ilen) {
			*h->ilen = e->len;
		}
		e->busy = false;
		irq_unlock(key);
		h->result = true;
		if (e->cb) {
			e->cb(h->ep, USB_DC_EP_DATA_IN);
		}
		break;
	case 1:
		e = get_ep(h->ep);
		key = irq_lock();
		if (!e || !e->enabled || e->busy || h->len > EP_BUF) {
			irq_unlock(key);
			h->result = false;
			return;
		}
		if (h->len) {
			memcpy(e->buf, h->odata, h->len);
		}
		e->len = h->len;
		e->off = 0;
		e->busy = true;
		irq_unlock(key);
		h->result = true;
		if (e->cb) {
			e->cb(h->ep, USB_DC_EP_DATA_OUT);
		}
		break;
	case 2:
		e = &out_ep[0];
		key = irq_lock();
		memcpy(e->buf, h->odata, 8);
		e->len = 8;
		e->off = 0;
		e->busy = true;
		in_ep[0].stalled = false;
		in_ep[0].busy = false;
		out_ep[0].stalled = false;
		irq_unlock(key);
		h->result = true;
		if (e->cb) {
			e->cb(0x00, USB_DC_EP_SETUP);
		}
		break;
	case 3:
		if (status_cb) {
			status_cb(h->code, NULL);
		}
		h->result = true;
		break;
	}
}

static bool run_host_op(struct host_op *h)
{
	if (mock_isr_mode && !k_is_in_isr()) {
		irq_offload(do_host_op, h);
	} else {
		do_host_op(h);
	}
	return h->result;
}

bool mock_host_in(uint8_t ep, uint8_t *buf, uint32_t *len)
{
	struct host_op h = { .op = 0, .ep = ep, .idata = buf, .ilen = len };

	return run_host_op(&h);
}

bool mock_host_out(uint8_t ep, const uint8_t *data, uint32_t len)
{
	struct host_op h = { .op = 1, .ep = ep, .odata = data, .len = len };

	return run_host_op(&h);
}

void mock_host_setup(const uint8_t raw[8])
{
	struct host_op h = { .op = 2, .odata = raw };

	run_host_op(&h);
}

void mock_bus_event(enum usb_dc_status_code code)
{
	struct host_op h = { .op = 3, .code = code };

	run_host_op(&h);
}

bool mock_ep_in_stalled(uint8_t ep) { return in_ep[ep & 0x7f].stalled; }
bool mock_ep_in_pending(uint8_t ep) { return in_ep[ep & 0x7f].busy; }
bool mock_ep_enabled(uint8_t ep)
{
	struct mock_ep *e = get_ep(ep);

	return e && e->enabled;
}
```

</details>

<details>
<summary>src/main.c</summary>

```c
/*
 * 監査用の一時検証コード: Legacy USB device stack (usb_device.c / usb_transfer.c /
 * cdc_acm.c は対象リビジョンの無改変ソース) をモックUDC上で動かし、挙動を観測する。
 * 各テストは "OBS <id>:" 行で観測値を出力する。zassert はハーネス自体の健全性にのみ使う。
 * SPDX-License-Identifier: Apache-2.0
 */
#include <string.h>
#include <zephyr/ztest.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/version.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/usb/usb_device.h>
#include <zephyr/usb/class/usb_cdc.h>
#include <zephyr/sys/byteorder.h>
#include <usb_descriptor.h>
#include "mock_udc.h"

#define HAS_CDC1 DT_NODE_EXISTS(DT_NODELABEL(cdc_acm_uart1))

static const struct device *const cdc0 = DEVICE_DT_GET(DT_NODELABEL(cdc_acm_uart0));
#if HAS_CDC1
static const struct device *const cdc1 = DEVICE_DT_GET(DT_NODELABEL(cdc_acm_uart1));
#endif

/* ---- usb_transfer API を直接試すためのテスト用ベンダ機能 (bulk OUT/IN) ---- */
struct tf_config {
	struct usb_if_descriptor if0;
	struct usb_ep_descriptor out_ep;
	struct usb_ep_descriptor in_ep;
} __packed;

USBD_CLASS_DESCR_DEFINE(primary, 9) struct tf_config tf_cfg = {
	.if0 = {
		.bLength = sizeof(struct usb_if_descriptor),
		.bDescriptorType = USB_DESC_INTERFACE,
		.bInterfaceNumber = 0,
		.bAlternateSetting = 0,
		.bNumEndpoints = 2,
		.bInterfaceClass = USB_BCC_VENDOR,
	},
	.out_ep = {
		.bLength = sizeof(struct usb_ep_descriptor),
		.bDescriptorType = USB_DESC_ENDPOINT,
		.bEndpointAddress = AUTO_EP_OUT,
		.bmAttributes = USB_DC_EP_BULK,
		.wMaxPacketSize = sys_cpu_to_le16(64),
	},
	.in_ep = {
		.bLength = sizeof(struct usb_ep_descriptor),
		.bDescriptorType = USB_DESC_ENDPOINT,
		.bEndpointAddress = AUTO_EP_IN,
		.bmAttributes = USB_DC_EP_BULK,
		.wMaxPacketSize = sys_cpu_to_le16(64),
	},
};

static struct usb_ep_cfg_data tf_ep[] = {
	{ .ep_cb = usb_transfer_ep_callback, .ep_addr = AUTO_EP_OUT },
	{ .ep_cb = usb_transfer_ep_callback, .ep_addr = AUTO_EP_IN },
};

static void tf_iface_config(struct usb_desc_header *head, uint8_t n)
{
	ARG_UNUSED(head);
	tf_cfg.if0.bInterfaceNumber = n;
}

static void tf_status_cb(struct usb_cfg_data *cfg, enum usb_dc_status_code s,
			 const uint8_t *p)
{
}

USBD_DEFINE_CFG_DATA(tf_config) = {
	.usb_device_description = NULL,
	.interface_config = tf_iface_config,
	.interface_descriptor = &tf_cfg.if0,
	.cb_usb_status = tf_status_cb,
	.num_endpoints = ARRAY_SIZE(tf_ep),
	.endpoint = tf_ep,
};

/* ---- ヘルパ ---- */
static uint8_t ep_int(const struct device *d)
{
	const struct usb_cfg_data *c = d->config;

	return c->endpoint[0].ep_addr;
}
static uint8_t ep_out(const struct device *d)
{
	const struct usb_cfg_data *c = d->config;

	return c->endpoint[1].ep_addr;
}
static uint8_t ep_in(const struct device *d)
{
	const struct usb_cfg_data *c = d->config;

	return c->endpoint[2].ep_addr;
}
static uint8_t ctrl_iface(const struct device *d)
{
	const struct usb_cfg_data *c = d->config;
	const struct usb_if_descriptor *i = c->interface_descriptor;

	return i->bInterfaceNumber;
}

static int ctrl(uint8_t bmRequestType, uint8_t bRequest, uint16_t wValue,
		uint16_t wIndex, uint16_t wLength, uint8_t *data, uint32_t *actual)
{
	uint8_t raw[8] = { bmRequestType, bRequest, wValue & 0xff, wValue >> 8,
			   wIndex & 0xff, wIndex >> 8, wLength & 0xff, wLength >> 8 };
	uint8_t pkt[64];
	uint32_t n = 0, total = 0;

	mock_host_setup(raw);
	if (bmRequestType & 0x80) {
		while (total < wLength) {
			if (!mock_host_in(0x80, pkt, &n)) {
				return mock_ep_in_stalled(0x80) ? -EPIPE : -ETIMEDOUT;
			}
			memcpy(data + total, pkt, MIN(n, wLength - total));
			total += n;
			if (n < 64) {
				break;
			}
		}
		if (actual) {
			*actual = total;
		}
		mock_host_out(0x00, NULL, 0);
		return 0;
	}
	while (total < wLength) {
		n = MIN(64, wLength - total);
		if (!mock_host_out(0x00, data + total, n)) {
			return -EIO;
		}
		total += n;
	}
	if (!mock_host_in(0x80, pkt, &n)) {
		return mock_ep_in_stalled(0x80) ? -EPIPE : -ETIMEDOUT;
	}
	return 0;
}

/* ホストが ep を idle_ms の間データが来なくなるまで読み続ける */
static uint32_t host_drain(uint8_t ep, uint8_t *buf, uint32_t cap, int idle_ms)
{
	uint8_t pkt[64];
	uint32_t n, total = 0;
	int idle = 0;

	while (idle < idle_ms) {
		if (mock_host_in(ep, pkt, &n)) {
			if (buf && total + n <= cap) {
				memcpy(buf + total, pkt, n);
			}
			total += n;
			idle = 0;
			k_sleep(K_MSEC(1));
		} else {
			k_sleep(K_MSEC(2));
			idle += 2;
		}
	}
	return total;
}

static void dummy_uart_cb(const struct device *dev, void *ud)
{
	uart_irq_update(dev);
}

static void host_enumerate(void)
{
	mock_isr_mode = false;
	/* 一般的なOSの列挙と同様にバスリセットを2回発行する (1回目でキャンセルされた転送の
	 * 完了コールバックが処理された後に2回目)。
	 */
	mock_bus_event(USB_DC_RESET);
	k_sleep(K_MSEC(5));
	mock_bus_event(USB_DC_RESET);
	k_sleep(K_MSEC(5));
	zassert_ok(ctrl(0x00, USB_SREQ_SET_CONFIGURATION, 1, 0, 0, NULL, NULL));
	k_sleep(K_MSEC(5));
}

static void quiesce(const struct device *d)
{
	unsigned char c;

	uart_irq_tx_disable(d);
	uart_irq_rx_disable(d);
	k_sleep(K_MSEC(5));
	uart_irq_callback_user_data_set(d, dummy_uart_cb, NULL);
	host_drain(ep_in(d), NULL, 0, CONFIG_CDC_ACM_TX_DELAY_MS + 60);
	while (uart_poll_in(d, &c) == 0) {
	}
}

/* 再エニュメレーションし、ホストがポートを開いて読み切った直後の状態にする */
static void fresh(void)
{
	host_enumerate();
	quiesce(cdc0);
#if HAS_CDC1
	quiesce(cdc1);
#endif
}

static void hexdump(const char *tag, const uint8_t *p, uint32_t len)
{
	printk("%s (%u bytes):", tag, len);
	for (uint32_t i = 0; i < len; i++) {
		if ((i % 16) == 0) {
			printk("\n   ");
		}
		printk("%02x ", p[i]);
	}
	printk("\n");
}

static void *suite_setup(void)
{
	int ret;

	printk("OBS env: kernel %s, USB_MAX_NUM_TRANSFERS=%d, CDC ringbuf=%d, bulk mps=%d, "
	       "cdc instances=%d\n",
	       KERNEL_VERSION_STRING, CONFIG_USB_MAX_NUM_TRANSFERS,
	       CONFIG_USB_CDC_ACM_RINGBUF_SIZE, CONFIG_CDC_ACM_BULK_EP_MPS, HAS_CDC1 ? 2 : 1);
	ret = usb_enable(NULL);
	zassert_ok(ret, "usb_enable %d", ret);
	return NULL;
}

ZTEST_SUITE(usb_audit, NULL, suite_setup, NULL, NULL, NULL);

/* ---- t01: ディスクリプタ ---- */
ZTEST(usb_audit, test_01_descriptors)
{
	static uint8_t d[512];
	uint32_t len = 0;
	uint8_t cur_if = 0xff, cur_class = 0;
	uint8_t cdc_ctrl_if = 0xff, cm_data_if = 0xff, un_ctrl = 0xff, un_sub = 0xff;

	zassert_ok(ctrl(0x80, USB_SREQ_GET_DESCRIPTOR, USB_DESC_DEVICE << 8, 0, 18, d, &len));
	hexdump("OBS t01 device descriptor", d, len);
	zassert_ok(ctrl(0x80, USB_SREQ_GET_DESCRIPTOR, USB_DESC_CONFIGURATION << 8, 0,
			sizeof(d), d, &len));
	hexdump("OBS t01 configuration descriptor", d, len);

	for (uint32_t off = 0; off + 2 <= len && d[off] != 0; off += d[off]) {
		const uint8_t *p = &d[off];

		switch (p[1]) {
		case USB_DESC_INTERFACE_ASSOC:
			printk("OBS t01: IAD first_if=%u count=%u class=%02x\n", p[2], p[3], p[4]);
			break;
		case USB_DESC_INTERFACE:
			if (cdc_ctrl_if != 0xff && p[5] != USB_BCC_CDC_CONTROL) {
				printk("OBS t01: CDC ctrl_if=%u actual_data_if=%u union(ctrl=%u,sub=%u) "
				       "CM.bDataInterface=%u => %s\n",
				       cdc_ctrl_if, p[2], un_ctrl, un_sub, cm_data_if,
				       cm_data_if == p[2] ? "consistent" : "MISMATCH");
				cdc_ctrl_if = 0xff;
			}
			cur_if = p[2];
			cur_class = p[5];
			printk("OBS t01: interface %u alt %u class %02x sub %02x neps %u\n",
			       p[2], p[3], p[5], p[6], p[4]);
			if (cur_class == USB_BCC_CDC_CONTROL) {
				cdc_ctrl_if = cur_if;
			}
			break;
		case USB_DESC_CS_INTERFACE:
			if (cur_class == USB_BCC_CDC_CONTROL) {
				if (p[2] == CALL_MANAGEMENT_FUNC_DESC) {
					cm_data_if = p[4];
				} else if (p[2] == UNION_FUNC_DESC) {
					un_ctrl = p[3];
					un_sub = p[4];
				}
			}
			break;
		case USB_DESC_ENDPOINT:
			printk("OBS t01:   endpoint %02x attr %02x mps %u\n", p[2], p[3],
			       sys_get_le16(&p[4]));
			break;
		default:
			break;
		}
	}
}

/* ---- t02: 基本送受信 (ハーネス健全性) ---- */
ZTEST(usb_audit, test_02_basic_txrx)
{
	static uint8_t rx[64];
	uint32_t n;
	unsigned char c;

	fresh();
	for (int i = 0; i < 5; i++) {
		uart_poll_out(cdc0, "hello"[i]);
	}
	n = host_drain(ep_in(cdc0), rx, sizeof(rx), 20);
	zassert_equal(n, 5, "n=%u", n);
	zassert_mem_equal(rx, "hello", 5);
	zassert_true(mock_host_out(ep_out(cdc0), "abc", 3));
	k_sleep(K_MSEC(5));
	zassert_equal(uart_poll_in(cdc0, &c), 0);
	zassert_equal(c, 'a');
	printk("OBS t02: basic TX/RX OK (harness sanity)\n");
}

/* ---- t03: 送信中領域の上書き (hw-flow-control 無し、poll_out) ---- */
ZTEST(usb_audit, test_03_tx_inflight_overwrite)
{
	static uint8_t rx[4096];
	uint32_t n, bad = 0, first_bad = UINT32_MAX;
	const int alen = 200, blen = CONFIG_USB_CDC_ACM_RINGBUF_SIZE;

	fresh();
	/* 1) 200バイト (小文字パターン) を送信要求。ホストはまだ読まない */
	for (int i = 0; i < alen; i++) {
		uart_poll_out(cdc0, 'a' + (i % 26));
	}
	k_sleep(K_MSEC(5)); /* tx_work が走り usb_transfer(200) 開始、先頭64バイトのみUDCへ */
	zassert_true(mock_ep_in_pending(ep_in(cdc0)));
	/* 2) 転送完了前に更に RINGBUF_SIZE バイト (大文字パターン) を poll_out */
	for (int i = 0; i < blen; i++) {
		uart_poll_out(cdc0, 'A' + (i % 26));
	}
	/* 3) ホストが読み出しを開始 */
	n = host_drain(ep_in(cdc0), rx, sizeof(rx), 150);
	for (uint32_t i = 0; i < MIN(n, (uint32_t)alen); i++) {
		if (rx[i] != 'a' + (i % 26)) {
			bad++;
			if (first_bad == UINT32_MAX) {
				first_bad = i;
			}
		}
	}
	printk("OBS t03: host received %u bytes (poll_out accepted-or-dropped total %d)\n", n,
	       alen + blen);
	printk("OBS t03: first %d bytes expected lowercase pattern: mismatches=%u first_bad=%d\n",
	       alen, bad, first_bad == UINT32_MAX ? -1 : (int)first_bad);
	if (bad) {
		printk("OBS t03: rx[%u..%u] = '%.16s' (expected '", first_bad, first_bad + 15,
		       &rx[first_bad]);
		for (uint32_t i = first_bad; i < first_bad + 16; i++) {
			printk("%c", 'a' + (i % 26));
		}
		printk("')\n");
		printk("OBS t03: RESULT in-flight TX data overwritten = YES\n");
	} else {
		printk("OBS t03: RESULT in-flight TX data overwritten = NO\n");
	}
}

/* ---- t04: hw-flow-control 有り (poll_out がブロックする設定) での連続送信 ---- */
#if HAS_CDC1
static uint8_t cap_buf[8192];
static uint32_t cap_len;
static uint8_t cap_ep;

static void host_poll_timer(struct k_timer *t)
{
	uint8_t pkt[64];
	uint32_t n;

	if (mock_host_in(cap_ep, pkt, &n)) {
		if (cap_len + n <= sizeof(cap_buf)) {
			memcpy(&cap_buf[cap_len], pkt, n);
		}
		cap_len += n;
	}
}
K_TIMER_DEFINE(host_timer, host_poll_timer, NULL);
#endif

ZTEST(usb_audit, test_04_tx_flowctrl_stream_integrity)
{
#if HAS_CDC1
	const uint32_t total = 5000;
	uint32_t bad = 0, first_bad = UINT32_MAX;

	fresh();
	cap_len = 0;
	cap_ep = ep_in(cdc1);
	k_timer_start(&host_timer, K_MSEC(2), K_MSEC(2)); /* ホストは2ms毎にINポーリング */
	for (uint32_t i = 0; i < total; i++) {
		uart_poll_out(cdc1, (uint8_t)(i % 251));
	}
	k_sleep(K_MSEC(1500));
	k_timer_stop(&host_timer);
	for (uint32_t i = 0; i < MIN(cap_len, total); i++) {
		if (cap_buf[i] != (uint8_t)(i % 251)) {
			bad++;
			if (first_bad == UINT32_MAX) {
				first_bad = i;
			}
		}
	}
	printk("OBS t04: flow_ctrl=on sent=%u host_received=%u mismatches=%u first_bad=%d\n",
	       total, cap_len, bad, first_bad == UINT32_MAX ? -1 : (int)first_bad);
	if (first_bad != UINT32_MAX) {
		printk("OBS t04: around first_bad: got");
		for (uint32_t i = first_bad; i < first_bad + 8 && i < cap_len; i++) {
			printk(" %u", cap_buf[i]);
		}
		printk(" / expected");
		for (uint32_t i = first_bad; i < first_bad + 8; i++) {
			printk(" %u", (uint8_t)(i % 251));
		}
		printk("\n");
	}
	printk("OBS t04: RESULT lossless stream with hw-flow-control = %s\n",
	       (cap_len == total && bad == 0) ? "YES" : "NO (corrupted)");
#else
	ztest_test_skip();
#endif
}

/* ---- t05: リセット時にIN転送(ZLP)が保留中だった場合の tx_ready と割り込み駆動TX ---- */
struct app_model {
	int cb_count;
	int remaining;
	int moved;
	bool busy;
	int last_ready;
	const uint8_t *ptr;
};

/* shell_uart の割り込みハンドラと同型 (1回のコールバックで1パス) */
static void app_uart_cb(const struct device *dev, void *ud)
{
	struct app_model *a = ud;
	int rdy;

	a->cb_count++;
	uart_irq_update(dev);
	rdy = uart_irq_tx_ready(dev);
	a->last_ready = rdy;
	if (rdy > 0) {
		if (a->remaining > 0) {
			int w = uart_fifo_fill(dev, a->ptr, a->remaining);

			a->ptr += w;
			a->remaining -= w;
			a->moved += w;
		} else {
			uart_irq_tx_disable(dev);
			a->busy = false;
		}
	}
}

static void run_t05x(int app_bytes, int mode)
{
	static uint8_t txdata[4096];
	static uint8_t rx[4096];
	static struct app_model app;
	uint32_t n;

	fresh();
	memset(txdata, 'T', sizeof(txdata));
	/* 再エニュメレーション。ホストはポートを開かない (ZLP を読まない) */
	host_enumerate();
	app = (struct app_model){ .remaining = app_bytes, .ptr = txdata, .busy = true };
	uart_irq_callback_user_data_set(cdc0, app_uart_cb, &app);
	uart_irq_tx_enable(cdc0);
	k_sleep(K_MSEC(200));
	printk("OBS t05[%d]: configured, port not opened: zlp_pending=%d cb_count=%d\n",
	       app_bytes, mock_ep_in_pending(ep_in(cdc0)), app.cb_count);
	/* mode 0: バスリセット1回 / mode 1: バスリセット2回 / mode 2: 切断→再接続時リセット */
	if (mode == 2) {
		mock_bus_event(USB_DC_DISCONNECTED);
		k_sleep(K_MSEC(300));
	}
	mock_bus_event(USB_DC_RESET);
	k_sleep(K_MSEC(300));
	if (mode == 1) {
		mock_bus_event(USB_DC_RESET);
		k_sleep(K_MSEC(300));
	}
	printk("OBS t05[%d]: event mode=%d (0=single RESET,1=double RESET,2=DISCONNECT+RESET)\n",
	       app_bytes, mode);
	printk("OBS t05[%d]: after RESET (unconfigured): cb_count=%d irq_tx_ready=%d "
	       "moved_to_fifo=%d remaining=%d\n",
	       app_bytes, app.cb_count, app.last_ready, app.moved, app.remaining);
	zassert_ok(ctrl(0x00, USB_SREQ_SET_CONFIGURATION, 1, 0, 0, NULL, NULL));
	k_sleep(K_MSEC(5));
	printk("OBS t05[%d]: after re-CONFIGURED: zlp_armed=%d\n", app_bytes,
	       mock_ep_in_pending(ep_in(cdc0)));
	n = host_drain(ep_in(cdc0), rx, sizeof(rx), 2000);
	printk("OBS t05[%d]: host polled IN for 2s: received=%u cb_count=%d remaining=%d "
	       "app_tx_busy=%d\n",
	       app_bytes, n, app.cb_count, app.remaining, app.busy);
	printk("OBS t05[%d]: RESULT irq-driven TX stalled after re-enumeration = %s\n", app_bytes,
	       (n == 0 && app.busy) ? "YES" : "NO");
	/* poll_out による救済の有無 */
	uart_poll_out(cdc0, '!');
	n = host_drain(ep_in(cdc0), rx, sizeof(rx), 300);
	printk("OBS t05[%d]: after one poll_out: received=%u cb_count=%d remaining=%d "
	       "app_tx_busy=%d\n",
	       app_bytes, n, app.cb_count, app.remaining, app.busy);
	uart_irq_tx_disable(cdc0);
}

ZTEST(usb_audit, test_05a_stale_tx_ready_partial)
{
	run_t05x(100, 0);
}

ZTEST(usb_audit, test_05b_stale_tx_ready_full)
{
	run_t05x(2000, 0);
}

ZTEST(usb_audit, test_05c_double_reset)
{
	run_t05x(100, 1);
}

ZTEST(usb_audit, test_05d_disconnect_then_reset)
{
	run_t05x(100, 2);
}

/* ---- t06: SERIAL_STATE 通知 ---- */
static uint8_t notif[8][16];
static uint32_t notif_len[8];
static int notif_cnt;
static uint8_t notif_ep;

static void notif_timer_fn(struct k_timer *t)
{
	uint8_t pkt[64];
	uint32_t n;

	if (mock_host_in(notif_ep, pkt, &n)) {
		if (notif_cnt < 8) {
			memcpy(notif[notif_cnt], pkt, MIN(n, 16U));
			notif_len[notif_cnt] = n;
		}
		notif_cnt++;
	}
}
K_TIMER_DEFINE(notif_timer, notif_timer_fn, NULL);

ZTEST(usb_audit, test_06_serial_state_notification)
{
#if HAS_CDC1
	const struct device *dev = cdc1;
#else
	const struct device *dev = cdc0;
#endif
	int64_t t0;
	int r;

	fresh();
	notif_ep = ep_int(dev);
	notif_cnt = 0;
	printk("OBS t06: device control interface number = %u\n", ctrl_iface(dev));
	k_timer_start(&notif_timer, K_MSEC(1), K_MSEC(1)); /* ホストが割り込みEPを1ms毎に読む */
	t0 = k_uptime_get();
	r = uart_line_ctrl_set(dev, UART_LINE_CTRL_DCD, 1);
	printk("OBS t06: DCD=1 ret=%d dt=%lldms\n", r, k_uptime_get() - t0);
	r = uart_line_ctrl_set(dev, UART_LINE_CTRL_DSR, 1);
	printk("OBS t06: DSR=1 ret=%d\n", r);
	r = uart_line_ctrl_set(dev, UART_LINE_CTRL_DCD, 0);
	printk("OBS t06: DCD=0 ret=%d\n", r);
	k_sleep(K_MSEC(5));
	k_timer_stop(&notif_timer);
	for (int i = 0; i < MIN(notif_cnt, 8); i++) {
		printk("OBS t06: notification[%d] len=%u: ", i, notif_len[i]);
		for (uint32_t j = 0; j < notif_len[i]; j++) {
			printk("%02x ", notif[i][j]);
		}
		printk("(wIndex=%u UART state=0x%04x)\n", sys_get_le16(&notif[i][4]),
		       sys_get_le16(&notif[i][8]));
	}
	if (notif_cnt >= 3) {
		printk("OBS t06: RESULT after DCD=0 (DSR still 1) expected state 0x0002, got "
		       "0x%04x => %s\n",
		       sys_get_le16(&notif[2][8]),
		       sys_get_le16(&notif[2][8]) == 0x0002 ? "correct" : "WRONG");
		printk("OBS t06: RESULT notification wIndex %u vs control interface %u => %s\n",
		       sys_get_le16(&notif[0][4]), ctrl_iface(dev),
		       sys_get_le16(&notif[0][4]) == ctrl_iface(dev) ? "correct" : "WRONG");
	}
	/* ホストが割り込みEPを読まない場合 (ポート未オープン/サスペンド等) の呼び出し側ブロック時間 */
	t0 = k_uptime_get();
	r = uart_line_ctrl_set(dev, UART_LINE_CTRL_DSR, 0);
	printk("OBS t06: host not polling INT EP: DSR=0 ret=%d blocked %lldms\n", r,
	       k_uptime_get() - t0);
	t0 = k_uptime_get();
	r = uart_line_ctrl_set(dev, UART_LINE_CTRL_DSR, 1);
	printk("OBS t06: host not polling INT EP (prev notification still queued): DSR=1 ret=%d "
	       "blocked %lldms\n",
	       r, k_uptime_get() - t0);
	mock_bus_event(USB_DC_RESET);
	k_sleep(K_MSEC(5));
	t0 = k_uptime_get();
	r = uart_line_ctrl_set(dev, UART_LINE_CTRL_DCD, 1);
	printk("OBS t06: unconfigured (after RESET): DCD=1 ret=%d blocked %lldms\n", r,
	       k_uptime_get() - t0);
}

/* ---- t07: usb_transfer のスロット検索 (キャンセル直後の再開始) ---- */
struct xfer_ctx {
	int calls;
	int size;
};

static void xfer_cb(uint8_t ep, int size, void *priv)
{
	struct xfer_ctx *c = priv;

	c->calls++;
	c->size = size;
}

ZTEST(usb_audit, test_07_transfer_stale_slot)
{
	static uint8_t a[10], b[10], c[10];
	static struct xfer_ctx ca, cb, cc;
	uint8_t in = tf_ep[1].ep_addr;
	uint8_t pkt[64];
	uint32_t n = 0;
	bool busy, got;
	int r;

	fresh();
	memset(a, 'a', sizeof(a));
	memset(b, 'b', sizeof(b));
	memset(c, 'c', sizeof(c));
	ca = cb = cc = (struct xfer_ctx){ 0 };

	zassert_ok(usb_transfer(in, a, sizeof(a), USB_TRANS_WRITE, xfer_cb, &ca));
	k_sleep(K_MSEC(2));
	zassert_true(mock_ep_in_pending(in), "A not loaded");
	/* キャンセル直後 (USBワークキューが完了処理を実行する前) に同一EPで次の転送を開始 */
	usb_cancel_transfer(in);
	busy = usb_transfer_is_busy(in);
	r = usb_transfer(in, b, sizeof(b), USB_TRANS_WRITE, xfer_cb, &cb);
	printk("OBS t07: after cancel(A): is_busy=%d, usb_transfer(B) ret=%d\n", busy, r);
	/* ホストがキャンセル前に積まれていたパケットを回収 */
	got = mock_host_in(in, pkt, &n);
	k_sleep(K_MSEC(5));
	printk("OBS t07: host took stale packet=%d ('%c' x%u); cbA calls=%d size=%d; cbB calls=%d; "
	       "B loaded=%d\n",
	       got, pkt[0], n, ca.calls, ca.size, cb.calls, mock_ep_in_pending(in));
	/* B のパケットをホストが回収 → IN完了通知 */
	got = mock_host_in(in, pkt, &n);
	k_sleep(K_MSEC(100));
	printk("OBS t07: host took B packet=%d ('%c' x%u); 100ms later cbB calls=%d; is_busy=%d\n",
	       got, pkt[0], n, cb.calls, usb_transfer_is_busy(in));
	printk("OBS t07: RESULT completion of B lost (callback never called) = %s\n",
	       (got && cb.calls == 0) ? "YES" : "NO");
	/* C を開始して完了させる */
	r = usb_transfer(in, c, sizeof(c), USB_TRANS_WRITE, xfer_cb, &cc);
	k_sleep(K_MSEC(2));
	got = mock_host_in(in, pkt, &n);
	k_sleep(K_MSEC(5));
	printk("OBS t07: usb_transfer(C) ret=%d host got=%d ('%c'); cbC calls=%d; "
	       "now is_busy=%d (nothing in flight, ep pending=%d)\n",
	       r, got, pkt[0], cc.calls, usb_transfer_is_busy(in), mock_ep_in_pending(in));
	r = usb_transfer(in, c, sizeof(c), USB_TRANS_WRITE, xfer_cb, &cc);
	printk("OBS t07: next usb_transfer ret=%d (%s)\n", r,
	       r == -EBUSY ? "endpoint permanently reported busy: slot leaked" : "ok");
	printk("OBS t07: RESULT endpoint stuck busy until bus reset = %s\n",
	       r == -EBUSY ? "YES" : "NO");
}

/* ---- t08: 読み出し転送の開始失敗 ---- */
ZTEST(usb_audit, test_08_read_start_failure)
{
	static uint8_t rbuf[64];
	static struct xfer_ctx cr;
	uint8_t out = tf_ep[0].ep_addr;
	bool acc;
	int r;

	fresh();
	cr = (struct xfer_ctx){ 0 };
	mock_fail_read_continue_once = true;
	r = usb_transfer(out, rbuf, sizeof(rbuf), USB_TRANS_READ, xfer_cb, &cr);
	printk("OBS t08: usb_transfer(READ) with usb_dc_ep_read_continue failing: ret=%d, "
	       "is_busy afterwards=%d\n",
	       r, usb_transfer_is_busy(out));
	acc = mock_host_out(out, "0123456789", 10);
	k_sleep(K_MSEC(5));
	printk("OBS t08: host OUT accepted=%d; callback calls=%d size=%d\n", acc, cr.calls,
	       cr.size);
	printk("OBS t08: RESULT callback invoked for a transfer whose start returned error = %s\n",
	       (r != 0 && cr.calls > 0) ? "YES" : "NO");
}

/* ---- t09: SET_CONFIGURATION(0) ---- */
ZTEST(usb_audit, test_09_set_configuration_zero)
{
	uint8_t pkt[64];
	uint8_t cfgval = 0xff;
	uint32_t n = 0, dis0, wd0, rc0;
	unsigned char c = 0;
	bool got;
	int r;

	fresh();
	dis0 = mock_stats.ep_disable;
	r = ctrl(0x00, USB_SREQ_SET_CONFIGURATION, 0, 0, 0, NULL, NULL);
	k_sleep(K_MSEC(5));
	ctrl(0x80, USB_SREQ_GET_CONFIGURATION, 0, 0, 1, &cfgval, &n);
	printk("OBS t09: SET_CONFIGURATION(0) ret=%d; GET_CONFIGURATION=%u; ep_disable calls=%u; "
	       "CDC bulk IN enabled=%d OUT enabled=%d\n",
	       r, cfgval, mock_stats.ep_disable - dis0, mock_ep_enabled(ep_in(cdc0)),
	       mock_ep_enabled(ep_out(cdc0)));
	uart_poll_out(cdc0, 'Q');
	k_sleep(K_MSEC(20));
	got = mock_host_in(ep_in(cdc0), pkt, &n);
	printk("OBS t09: in Address state (config 0) CDC still transmits: got=%d len=%u\n", got,
	       got ? n : 0);
	got = mock_host_out(ep_out(cdc0), "z", 1);
	k_sleep(K_MSEC(5));
	printk("OBS t09: in Address state CDC still receives: accepted=%d poll_in=%d\n", got,
	       uart_poll_in(cdc0, &c));

	/* 未構成状態で SET_CONFIGURATION(0) → その後 SET_CONFIGURATION(1) */
	mock_bus_event(USB_DC_RESET);
	k_sleep(K_MSEC(10));
	wd0 = mock_stats.ep_write_disabled;
	rc0 = mock_stats.read_continue_disabled;
	r = ctrl(0x00, USB_SREQ_SET_CONFIGURATION, 0, 0, 0, NULL, NULL);
	k_sleep(K_MSEC(10));
	printk("OBS t09: unconfigured + SET_CONFIGURATION(0): ret=%d; writes to disabled EP=%u; "
	       "read_continue on disabled EP=%u\n",
	       r, mock_stats.ep_write_disabled - wd0, mock_stats.read_continue_disabled - rc0);
	r = ctrl(0x00, USB_SREQ_SET_CONFIGURATION, 1, 0, 0, NULL, NULL);
	k_sleep(K_MSEC(10));
	got = mock_host_out(ep_out(cdc0), "y", 1);
	k_sleep(K_MSEC(5));
	c = 0;
	printk("OBS t09: then SET_CONFIGURATION(1) ret=%d: OUT accepted=%d poll_in=%d ('%c'); "
	       "ZLP armed on IN=%d\n",
	       r, got, uart_poll_in(cdc0, &c), c ? c : '-', mock_ep_in_pending(ep_in(cdc0)));
}

/* ---- t10: SET_LINE_CODING の wLength 検査 ---- */
ZTEST(usb_audit, test_10_set_line_coding_short)
{
	uint8_t lc[7];
	uint8_t shortlc[3] = { 0x00, 0x10, 0x0e };
	uint32_t n = 0, baud = 0;
	uint8_t ifn = ctrl_iface(cdc0);
	int r;

	fresh();
	sys_put_le32(115200, lc);
	lc[4] = 0;
	lc[5] = 0;
	lc[6] = 8;
	r = ctrl(0x21, SET_LINE_CODING, 0, ifn, 7, lc, NULL);
	uart_line_ctrl_get(cdc0, UART_LINE_CTRL_BAUD_RATE, &baud);
	printk("OBS t10: SET_LINE_CODING(wLength=7, 115200) ret=%d baud=%u\n", r, baud);
	r = ctrl(0x21, SET_LINE_CODING, 0, ifn, 3, shortlc, NULL);
	uart_line_ctrl_get(cdc0, UART_LINE_CTRL_BAUD_RATE, &baud);
	printk("OBS t10: SET_LINE_CODING(wLength=3) ret=%d (%s) baud now=%u\n", r,
	       r == -EPIPE ? "STALL" : "accepted", baud);
	memset(lc, 0xee, sizeof(lc));
	r = ctrl(0xa1, GET_LINE_CODING, 0, ifn, 7, lc, &n);
	hexdump("OBS t10 GET_LINE_CODING", lc, n);
}

/* ---- t11: 未構成時の poll_out ブロック (hw-flow-control 有り) ---- */
static K_THREAD_STACK_DEFINE(aux_stack, 4096);
static struct k_thread aux_thread;
static volatile int aux_progress;

static void pollout_thread(void *p1, void *p2, void *p3)
{
	const struct device *d = p1;
	int n = POINTER_TO_INT(p2);

	for (int i = 0; i < n; i++) {
		uart_poll_out(d, 'x');
		aux_progress = i + 1;
	}
}

static void run_t11(const struct device *d, const char *name)
{
	int r;

	aux_progress = 0;
	k_thread_create(&aux_thread, aux_stack, K_THREAD_STACK_SIZEOF(aux_stack), pollout_thread,
			(void *)d, INT_TO_POINTER(3000), NULL, K_PRIO_PREEMPT(5), 0, K_NO_WAIT);
	r = k_thread_join(&aux_thread, K_SECONDS(10));
	printk("OBS t11: %s unconfigured, 3000x poll_out: join=%d progress=%d => %s\n", name, r,
	       aux_progress, r == 0 ? "returned (data dropped)" : "BLOCKED >10s");
	k_thread_abort(&aux_thread);
}

ZTEST(usb_audit, test_11_poll_out_unconfigured)
{
	fresh();
	mock_bus_event(USB_DC_RESET);
	k_sleep(K_MSEC(10));
	run_t11(cdc0, "cdc0 (no flow control)");
#if HAS_CDC1
	run_t11(cdc1, "cdc1 (hw-flow-control)");
#endif
}

/* ---- t12: RX スロットリングとデータ完全性 (スレッド文脈/ISR文脈の両方) ---- */
static void run_t12(bool isr)
{
	static uint8_t rbuf[512];
	uint8_t pkt[64];
	uint32_t sent = 0, recv = 0, naks = 0, bad = 0;
	int n, guard = 0;

	fresh();
	mock_isr_mode = isr;
	while (sent < 6400 && guard++ < 100000) {
		for (int i = 0; i < 64; i++) {
			pkt[i] = (uint8_t)((sent + i) % 251);
		}
		if (mock_host_out(ep_out(cdc0), pkt, 64)) {
			sent += 64;
			k_sleep(K_USEC(200));
			continue;
		}
		naks++;
		n = uart_fifo_read(cdc0, rbuf, sizeof(rbuf));
		for (int i = 0; i < n; i++) {
			if (rbuf[i] != (uint8_t)((recv + i) % 251)) {
				bad++;
			}
		}
		recv += n;
		k_sleep(K_MSEC(1));
	}
	k_sleep(K_MSEC(5));
	while ((n = uart_fifo_read(cdc0, rbuf, sizeof(rbuf))) > 0) {
		for (int i = 0; i < n; i++) {
			if (rbuf[i] != (uint8_t)((recv + i) % 251)) {
				bad++;
			}
		}
		recv += n;
		k_sleep(K_MSEC(1));
	}
	mock_isr_mode = false;
	printk("OBS t12[%s]: sent=%u received=%u NAKed attempts=%u mismatches=%u => %s\n",
	       isr ? "isr" : "thread", sent, recv, naks, bad,
	       (sent == recv && bad == 0) ? "RX lossless" : "RX DATA LOSS");
}

ZTEST(usb_audit, test_12_rx_throttle)
{
	run_t12(false);
	run_t12(true);
}

/* ---- t13: 構成済みのまま SET_INTERFACE / SET_CONFIGURATION を再受信 (ISR文脈ドライバ想定) ---- */
static void run_t13x(bool use_set_interface, bool isr)
{
	static uint8_t rx[256];
	const char *tag = use_set_interface ? (isr ? "SET_INTERFACE/isr" : "SET_INTERFACE/thread") :
			  (isr ? "SET_CONFIGURATION/isr" : "SET_CONFIGURATION/thread");
	uint8_t in = ep_in(cdc0);
	uint32_t n;
	int r;

	fresh();
	for (int i = 0; i < 10; i++) {
		uart_poll_out(cdc0, 'a' + i);
	}
	k_sleep(K_MSEC(5)); /* 10バイト転送が進行中 (ホスト未回収) */
	zassert_true(mock_ep_in_pending(in));
	uart_poll_out(cdc0, 'X'); /* tx_work を 1ms 後に予約 */
	k_busy_wait(3000);       /* タイマ満了で tx_work がキュー投入済み、ワークキューは未実行 */
	mock_isr_mode = isr;
	if (use_set_interface) {
		r = ctrl(0x01, USB_SREQ_SET_INTERFACE, 0, ctrl_iface(cdc0) + 1, 0, NULL, NULL);
	} else {
		r = ctrl(0x00, USB_SREQ_SET_CONFIGURATION, 1, 0, 0, NULL, NULL);
	}
	mock_isr_mode = false;
	k_sleep(K_MSEC(20));
	memset(rx, 0, sizeof(rx));
	n = host_drain(in, rx, sizeof(rx), 100);
	printk("OBS t13[%s]: request ret=%d; host then received %u bytes '%s'\n", tag, r, n, rx);
	uart_poll_out(cdc0, 'Y');
	memset(rx, 0, sizeof(rx));
	n = host_drain(in, rx, sizeof(rx), 100);
	printk("OBS t13[%s]: poll_out('Y') -> host received %u bytes '%s'\n", tag, n, rx);
	uart_poll_out(cdc0, 'Z');
	memset(rx, 0, sizeof(rx));
	n = host_drain(in, rx, sizeof(rx), 1000);
	printk("OBS t13[%s]: poll_out('Z') -> host received %u bytes '%s' within 1s; "
	       "usb_transfer_is_busy=%d, packet loaded in UDC=%d\n",
	       tag, n, rx, usb_transfer_is_busy(in), mock_ep_in_pending(in));
	for (int i = 0; i < 20; i++) {
		uart_poll_out(cdc0, '0' + (i % 10));
	}
	memset(rx, 0, sizeof(rx));
	n = host_drain(in, rx, sizeof(rx), 1000);
	printk("OBS t13[%s]: 20 more bytes -> host received %u bytes within 1s\n", tag, n);
	printk("OBS t13[%s]: RESULT CDC ACM TX permanently stalled = %s\n", tag,
	       (n == 0 && usb_transfer_is_busy(in) && !mock_ep_in_pending(in)) ? "YES" : "NO");
}

ZTEST(usb_audit, test_13a_reconfigure_set_interface)
{
	run_t13x(true, true);
}

ZTEST(usb_audit, test_13b_reconfigure_set_configuration)
{
	run_t13x(false, true);
}

ZTEST(usb_audit, test_13c_reconfigure_set_interface_thread)
{
	run_t13x(true, false);
}

ZTEST(usb_audit, test_13d_reconfigure_set_configuration_thread)
{
	run_t13x(false, false);
}

/* ---- t14: ホストが読み続けている状態での過負荷書き込み (hw-flow-control 無し) ----
 * 送信側は優先度の低いプリエンプティブスレッド (ログスレッド相当) が poll_out を1バイト毎に
 * cost_us のCPU時間をかけて呼ぶ。ホストは host_period_us 毎に1パケット読む。
 * 仕様上許される結果は「リング満杯時の破棄」(= 受信列が送信列の部分列) のみ。
 * 受信列に重複・逆順が現れれば送信中領域の上書きである。
 */
static uint8_t gen_byte(uint32_t i)
{
	uint32_t x = i * 2654435761u;

	x ^= x >> 13;
	x *= 0x5bd1e995u;
	x ^= x >> 15;
	return (uint8_t)x;
}

static uint8_t cap14[16384];
static uint8_t seen14[1024];
static uint32_t cap14_len;
static uint8_t cap14_ep;

static void t14_host_timer(struct k_timer *t)
{
	uint8_t pkt[64];
	uint32_t n;

	if (mock_host_in(cap14_ep, pkt, &n)) {
		if (cap14_len + n <= sizeof(cap14)) {
			memcpy(&cap14[cap14_len], pkt, n);
			cap14_len += n;
		}
	}
}
K_TIMER_DEFINE(t14_timer, t14_host_timer, NULL);

struct t14_param {
	uint32_t total;
	uint32_t cost_us;
};

static void t14_writer(void *p1, void *p2, void *p3)
{
	struct t14_param *p = p1;

	for (uint32_t i = 0; i < p->total; i++) {
		uart_poll_out(cdc0, gen_byte(i));
		if (p->cost_us) {
			k_busy_wait(p->cost_us);
		}
	}
}

static bool match8(uint32_t rpos, uint32_t spos, uint32_t total)
{
	uint32_t w = MIN(8U, cap14_len - rpos);

	if (spos + w > total) {
		return false;
	}
	for (uint32_t k = 0; k < w; k++) {
		if (cap14[rpos + k] != gen_byte(spos + k)) {
			return false;
		}
	}
	return true;
}

static void run_t14(uint32_t total, uint32_t cost_us, uint32_t host_period_us)
{
	static struct t14_param prm;
	uint32_t e = 0, unique = 0, dup = 0, backward = 0, unmatched = 0, r = 0;

	fresh();
	cap14_len = 0;
	cap14_ep = ep_in(cdc0);
	prm.total = total;
	prm.cost_us = cost_us;
	k_timer_start(&t14_timer, K_USEC(host_period_us), K_USEC(host_period_us));
	k_thread_create(&aux_thread, aux_stack, K_THREAD_STACK_SIZEOF(aux_stack), t14_writer,
			&prm, NULL, NULL, K_PRIO_PREEMPT(5), 0, K_NO_WAIT);
	k_thread_join(&aux_thread, K_FOREVER);
	k_sleep(K_MSEC(500));
	k_timer_stop(&t14_timer);

	/* 受信列を送信列に対して8バイト窓で整列し、各受信バイトを送信インデックスに対応付ける。
	 * unique: 初めて届いた送信バイト数、dup: 既に届いたインデックスが再度届いた数、
	 * backward: 整列位置が後退した回数、unmatched: 送信列のどこにも対応しない受信バイト数。
	 */
	memset(seen14, 0, sizeof(seen14));
	while (r < cap14_len) {
		uint32_t j;
		bool found = false;

		if (!match8(r, e, total)) {
			for (j = e + 1; j < total && !found; j++) {
				if (match8(r, j, total)) {
					e = j;
					found = true;
				}
			}
			for (j = 0; j < e && !found; j++) {
				if (match8(r, j, total)) {
					backward++;
					e = j;
					found = true;
				}
			}
			if (!found) {
				unmatched++;
				r++;
				continue;
			}
		}
		if (seen14[e / 8] & BIT(e % 8)) {
			dup++;
		} else {
			seen14[e / 8] |= BIT(e % 8);
			unique++;
		}
		r++;
		e++;
	}
	printk("OBS t14[total=%u cost=%uus/byte host=1pkt/%uus]: host_received=%u unique=%u "
	       "never_delivered=%u duplicated=%u backward_jumps=%u unmatched=%u => %s\n",
	       total, cost_us, host_period_us, cap14_len, unique, total - unique, dup, backward,
	       unmatched,
	       (backward == 0 && unmatched == 0 && dup == 0) ?
	       (unique < total ? "drops only (allowed)" : "clean") :
	       "CORRUPTED (duplicate/out-of-order)");
}

ZTEST(usb_audit, test_14_overload_live_host)
{
	/* ホスト: 250us毎に1パケット (約256kB/s) */
	run_t14(6000, 20, 250);  /* 50kB/s: ドレイン速度未満 */
	run_t14(6000, 6, 250);   /* 167kB/s: ドレイン速度未満だがバースト的 */
	run_t14(6000, 2, 250);   /* 500kB/s: 過負荷 */
	run_t14(3000, 2, 250);   /* 3KBのバースト */
	run_t14(1500, 2, 250);   /* 1.5KBのバースト */
	run_t14(6000, 2, 1000);  /* 遅いホスト (1ms毎) */
}

/* ---- t15: CDC ACM 3インスタンスと USB_MAX_NUM_TRANSFERS 既定値 (4) ---- */
ZTEST(usb_audit, test_15_multi_instance_slots)
{
#if DT_NODE_EXISTS(DT_NODELABEL(cdc_acm_uart2))
	static const struct device *const devs[] = {
		DEVICE_DT_GET(DT_NODELABEL(cdc_acm_uart0)),
		DEVICE_DT_GET(DT_NODELABEL(cdc_acm_uart1)),
		DEVICE_DT_GET(DT_NODELABEL(cdc_acm_uart2)),
	};
	uint8_t rx[64];
	unsigned char c;
	uint32_t n;

	host_enumerate();
	for (int i = 0; i < 3; i++) {
		printk("OBS t15: cdc%d after CONFIGURED: IN ZLP armed=%d\n", i,
		       mock_ep_in_pending(ep_in(devs[i])));
	}
	for (int i = 0; i < 3; i++) {
		host_drain(ep_in(devs[i]), NULL, 0, CONFIG_CDC_ACM_TX_DELAY_MS + 60);
	}
	for (int i = 0; i < 3; i++) {
		bool acc;
		int r;

		for (int k = 0; k < 5; k++) {
			uart_poll_out(devs[i], 'a' + k);
		}
		n = host_drain(ep_in(devs[i]), rx, sizeof(rx), 50);
		acc = mock_host_out(ep_out(devs[i]), "hello", 5);
		k_sleep(K_MSEC(5));
		c = 0;
		r = uart_poll_in(devs[i], &c);
		printk("OBS t15: cdc%d TX 5 bytes -> host received %u; host OUT accepted=%d -> "
		       "poll_in ret=%d ('%c') => RX %s\n",
		       i, n, acc, r, c ? c : '-', r == 0 ? "works" : "DEAD");
	}
#else
	ztest_test_skip();
#endif
}
```

</details>

### A.4 MB-4 の native_sim モデル (work/refute2/model) と MCUboot 用オーバーレイ

<details>
<summary>b91like.overlay</summary>

```dts
/*
 * Model of the tlsr9518adk80d flash layout on the native_sim flash simulator:
 * 1 MB flash, 256 B erase units (what soc_flash_b91.c reports as page layout),
 * write-block-size 1, same partition table as boards/telink/tlsr9518adk80d.
 */
/delete-node/ &boot_partition;
/delete-node/ &slot0_partition;
/delete-node/ &slot1_partition;
/delete-node/ &scratch_partition;
/delete-node/ &storage_partition;

&flashcontroller0 {
	reg = <0x00000000 0x100000>;
};

&flash0 {
	erase-block-size = <256>;
	write-block-size = <1>;
	reg = <0x00000000 0x100000>;

	partitions {
		boot_partition: partition@0 {
			label = "mcuboot";
			reg = <0x00000000 0x10000>;
		};
		slot0_partition: partition@10000 {
			label = "image-0";
			reg = <0x10000 0x70000>;
		};
		slot1_partition: partition@80000 {
			label = "image-1";
			reg = <0x80000 0x70000>;
		};
		scratch_partition: partition@f0000 {
			label = "image-scratch";
			reg = <0xf0000 0x4000>;
		};
		storage_partition: partition@f4000 {
			label = "storage";
			reg = <0xf4000 0x0000b000>;
		};
	};
};
```

</details>

<details>
<summary>b91like-C.overlay</summary>

```dts
/*
 * Model of the tlsr9518adk80d flash layout on the native_sim flash simulator
 * (Zephyr 25a34046 devicetree style: zephyr,mapped-partition).
 */
/delete-node/ &boot_partition;
/delete-node/ &slot0_partition;
/delete-node/ &slot1_partition;
/delete-node/ &scratch_partition;
/delete-node/ &storage_partition;

&flashcontroller0 {
	reg = <0x00000000 0x100000>;
};

&flash0 {
	erase-block-size = <256>;
	write-block-size = <1>;
	reg = <0x00000000 0x100000>;
	ranges = <0x0 0x0 0x100000>;

	partitions {
		boot_partition: partition@0 {
			compatible = "zephyr,mapped-partition";
			reg = <0x00000000 0x10000>;
			label = "mcuboot";
		};

		slot0_partition: partition@10000 {
			compatible = "zephyr,mapped-partition";
			reg = <0x10000 0x70000>;
			label = "image-0";
		};

		slot1_partition: partition@80000 {
			compatible = "zephyr,mapped-partition";
			reg = <0x80000 0x70000>;
			label = "image-1";
		};

		scratch_partition: partition@f0000 {
			compatible = "zephyr,mapped-partition";
			reg = <0xf0000 0x4000>;
			label = "image-scratch";
		};

		storage_partition: partition@f4000 {
			compatible = "zephyr,mapped-partition";
			reg = <0xf4000 0x0000b000>;
			label = "storage";
		};
	};
};
```

</details>

<details>
<summary>sect128.conf</summary>

```text
# Same effective value as the B91 default build (AUTO fallback -> 128)
CONFIG_BOOT_MAX_IMG_SECTORS_AUTO=n
CONFIG_BOOT_MAX_IMG_SECTORS=128
CONFIG_FLASH_SIMULATOR_DOUBLE_WRITES=y
```

</details>

<details>
<summary>sect4096.conf</summary>

```text
# Value intended by boot/zephyr/boards/tlsr9518adk80d_tlsr9518.conf
CONFIG_BOOT_MAX_IMG_SECTORS_AUTO=n
CONFIG_BOOT_MAX_IMG_SECTORS=4096
CONFIG_FLASH_SIMULATOR_DOUBLE_WRITES=y
```

</details>

<details>
<summary>mkflash.sh</summary>

```sh
#!/bin/sh
# usage: mkflash.sh <out> <slot0.signed.bin> <slot1.signed.bin>
# 1 MB erased flash, slot0 @0x10000, slot1 @0x80000, slot1 trailer magic -> "test" upgrade pending
set -e
out=$1
tr '\0' '\377' < /dev/zero | head -c 1048576 > "$out"
dd if="$2" of="$out" bs=1 seek=$((0x10000)) conv=notrunc status=none
dd if="$3" of="$out" bs=1 seek=$((0x80000)) conv=notrunc status=none
printf '\167\302\225\363\140\322\357\177\065\122\120\017\054\266\171\200' | \
	dd of="$out" bs=1 seek=$((0x80000 + 0x70000 - 16)) conv=notrunc status=none
```

</details>

<details>
<summary>button.overlay (MCUboot のシリアルリカバリ用)</summary>

```dts
/ {
	aliases {
		mcuboot-button0 = &key_1;
		mcuboot-led0 = &led_blue;
	};
};
```

</details>

