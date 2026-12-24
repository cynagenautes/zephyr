# Telink B91 サブシステム監査記録

## 0. 状態

| 項目 | 内容 |
|---|---|
| 最終更新 | 2026-12-24 (UTC)、第3版 (MCUboot、Flash、hal_telink、MCUmgr、設定・ログの調査完了時点) |
| 進捗 | MCUboot: 調査完了、MB-1 と MB-2 は独立反証で支持。Flash・hal_telink: 調査完了、MB-4 (FL-X1) は独立反証で支持。MCUmgr・設定・ログ: 調査完了 (Critical/High なし)。USB: 調査中 |
| 検証予算の使用量 | ビルド 50 / 80、テスト実行 14 / 120 (全エージェント合計の概数、台帳は 11 章。最終版で確定する) |
| 次の作業 | (1) USB の調査結果の統合、(2) 残る Critical/High の独立反証、(3) 判定表と最終報告の確定 |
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
| subsys/usb/device/usb_transfer.c | 調査中 | 調査中 | |
| subsys/usb/device/class/cdc_acm.c | 調査中 | 調査中 | |
| drivers/console/uart_mcumgr.c | 指摘あり (MGR-1、2、4、5、6、7、9。呼び出し先に MGR-3) | 指摘あり (MGR-1、4、5、8、9)。MGR-2、MGR-6 は実行で解消を確認、MGR-7 は機能変更 (未実行) | 4.4 節。フレーム形式は両構成で仕様適合 |
| include/zephyr/drivers/console/uart_mcumgr.h | 指摘あり (HDR-1、Low のみ) | 指摘あり (HDR-1、Low のみ) | 4.4 節。両構成の差分は Doxygen の1行のみ |
| drivers/console/Kconfig | 指摘あり (KC-1、2、3、5) | 指摘あり (KC-1、3、5)。KC-2 は help の改訂で文書上は解消、KC-4 は移行上の注意 | 4.5 節 |
| subsys/logging/backends/log_backend_uart.c | 指摘あり (LOG-1、LOG-2 は Low、MGR-5/LOG-3 は統合問題) | 指摘あり (同左。LOG-5 は B91 非該当の未確認懸念) | 4.5 節。ポーリング経路は既存テストが両構成で pass |
| MCUboot boot/zephyr/main.c | 指摘あり (MB-1、MB-5、MB-6、関連 MB-3/4/7) | 指摘あり (MB-2、MB-6、関連 MB-3/4/7) | 4.6 節 |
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

調査中。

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

| 対象 | 結果 | 根拠 |
|---|---|---|
| MB-1 | 支持 (Critical 維持) | 条件コンパイル、RAM ロードなどの別経路、フックによる回避を検討したがいずれも成立しない。flash_area_read の範囲検査は通り、Flash ドライバが 0xBE030200 へ実際に書き込む。0xBE030000 に対応する HAL/DTS の定義はなく、RAM 容量 (256 KB) でもコピー長を収容できない。限定条件 (破損は未確認、初回起動で顕在化、upstream 無改変の構成に限る) と表現の修正 (エントリの呼び方、「存在しない」の言い方、対応ボードの位置付け) を反映した |
| MB-2 | 支持 (High 維持、影響範囲を拡大) | include 順序をコンパイルコマンドで確認。Kconfig、コマンドライン、sysbuild のいずれでも回避できない (sysbuild は反証担当が追加ビルドで確認)。環境不備の可能性は各リポジトリの HEAD と pristine ビルドで否定。アプリ側の bootutil 利用コードにも波及する点を追加した |
| MB-4 (FL-X1) | 支持 (High 維持、影響の記述を修正) | 256 B のレイアウトが実際に使われること、3構成の ELF で有効値が 128 であること、sysbuild でも変わらないことを確認。native_sim のモデルで構成A・Cを実行し、スワップされないだけでなく slot0 も起動しないことを観測した。回避値 4096 の RAM 上の副作用と、DTS だけでは直らない点を追加した |
| MB-1 の構成Cでの状態 | 支持 | ジャンプ先の計算、flash map、署名済みイメージ先頭 (オフセット 0x200 に `j start`) が一致。`CONFIG_FLASH_LOAD_OFFSET=0x20010000` はリンクと MCUboot に影響しないが、書き込みランナーへの影響 (MB-8) を追加した |

## 6. 問題間の依存関係

- MB-1、MB-2、MB-4: 構成A・Bは MB-1 により起動できず、MB-1 が解消された構成Cは MB-2 によりビルドできない。どちらを解消しても、次に MB-4 により既定構成の MCUboot はイメージを起動しない。upstream の指定リビジョンの組み合わせには、無改変かつ既定設定で B91 のアプリを MCUboot から起動できる構成がない。
- MB-2 は hal_telink の include 公開方法 (4.2 節 HAL-1) と同じ根本原因を持つ。
- MB-4 は FL-6 (256 B のページレイアウト) と FL-7 (DT に erase-block-size がない) に依存する。FL-6 の方針 (4 KB へ統一するか 256 B を維持するか) が決まらないと、MB-4 の DT 側の修正値が決まらない。
- FL-4 (失敗を検出できない) は FL-6 の未確認事項 (0x81 非対応品での消去失敗) を隠す。
- MGR-1 と MGR-4 は、Legacy CDC-ACM の実行文脈 (受信コールバックが USB ワークキュー上で動く) と poll_out の破棄動作に依存する (4.3 節)。
- MGR-5 は KC-3 と LOG-3 を同じ根本原因 (同一 UART の共有を検出する仕組みがない) としてまとめたもの。構成Aでは MGR-2 が同じ共有条件でハングに至る。
- MB-2 により、構成Cでは tlsr9518adk80d 向け smp_svr がリンクできず、構成Cの B91 向け MCUmgr の確認は .config までにとどまる。共通実装は native_sim で確認した。
- FL-5 (Flash 操作中の割り込み禁止) の間は UART の受信 FIFO があふれ得る。SMP は要求と応答が交互に進むため通常は重ならないと推測するが、未確認。

(残りの領域の統合後に追記する。)

## 7. 修正提案先と優先順位

(全領域の統合後に確定する。)

## 8. 再現手順と最小検証コード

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

## 9. 参照資料

- 各リビジョンのソースと doc/ (Zephyr 7823374e、25a34046。MCUboot 2d61c318、346f7374、40b6c74e。hal_telink 4226c7fc)
- MCUboot docs/design.md、docs/readme-zephyr.md (各リビジョン同梱)
- hal_telink tlsr9/drivers/B91/sys.h (RAM のバスアドレス変換の説明)

(残りの領域の統合後に追記する。)

## 10. 未確認事項と実機で確認すべき項目

- MB-1: 構成A・Bの MCUboot が 0xBE030000 へ書き込んだときの実際の挙動 (例外の種類、リセットループの有無)。
- MB-1 (構成C): MCUboot からアプリへの実際の起動。逆アセンブル上は正しいが実行していない。
- MB-7: sys_init()/clock_init() をブートローダとアプリで2回実行した場合の挙動、USB を有効にしたままの制御移譲。
- B91 のブートROMが Flash 上の複数オフセットで起動イメージを探索する場合の、slot1 (0x80000) の内容との関係。MCUboot ヘッダ (0x200) により `TLNK` 識別子は 0x80220 に位置するため誤検出は起きないと推測するが、ROM の仕様は確認していない。

## 11. 検証予算の台帳

上限: ビルド 80、テスト実行 120、同一条件の再試行 3。数え方: west build または twister による1構成のビルドを1件 (設定や一時コードを変えた再ビルドも1件)、twister の1シナリオ実行・エミュレータ実行・ホスト用モデルの1回実行をテスト1件とする。ホスト gcc による小さなモデルのコンパイルと静的解析は数えない。

| 担当 | ビルド | テスト | 備考 |
|---|---|---|---|
| main (環境、MCUboot) | 集計中 | 0 | 環境要因・設定誤りによる失敗も計上 |
| flash | 集計中 | 集計中 | |
| usb | 集計中 | 集計中 | |
| mcumgr | 集計中 | 集計中 | |
| 反証 | 集計中 | 集計中 | |
| 合計 | 50 | 14 | 第2版時点の概数 |

## 12. 制約と代替環境

- 実機なし。B91 のエミュレータもないため、B91 固有の実行時挙動は逆アセンブル、リンク結果、モデルによる検証にとどまる。
- SDK は各リビジョンの指定版 (0.17.0、1.0.1) を使用した。代替環境は使っていない。
- Python は 3.13 の単一 venv を両構成で共用した。
- 構成Cの MCUboot は MB-2 のためそのままではビルドできず、実行時経路の確認には include 名だけを変えた検証用コピーを使った。対象ツリーは変更していない。
