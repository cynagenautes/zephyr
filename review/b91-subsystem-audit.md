# Telink B91 サブシステム監査記録

## 0. 状態

| 項目 | 内容 |
|---|---|
| 最終更新 | 2026-12-24 (UTC)、第1版 (MCUboot領域の調査完了時点) |
| 進捗 | MCUboot: 調査完了、Critical/High 2件は独立反証の結果待ち。Flash・hal_telink、USB、MCUmgr・設定・ログ: 調査中 |
| 検証予算の使用量 | ビルド 30 / 80、テスト実行 3 / 120 (全エージェント合計、台帳は 11 章) |
| 次の作業 | (1) 残り3領域の調査結果の統合、(2) Critical/High の独立反証、(3) 判定表と最終報告の確定 |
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
| drivers/flash/soc_flash_b91.c | 調査中 | 調査中 | |
| subsys/usb/device/usb_transfer.c | 調査中 | 調査中 | |
| subsys/usb/device/class/cdc_acm.c | 調査中 | 調査中 | |
| drivers/console/uart_mcumgr.c | 調査中 | 調査中 | |
| include/zephyr/drivers/console/uart_mcumgr.h | 調査中 | 調査中 | |
| drivers/console/Kconfig | 調査中 | 調査中 | |
| subsys/logging/backends/log_backend_uart.c | 調査中 | 調査中 | |
| MCUboot boot/zephyr/main.c | 指摘あり (MB-1、MB-5、MB-6、関連 MB-3/4/7) | 指摘あり (MB-2、MB-6、関連 MB-3/4/7) | 4.6 節 |
| hal_telink tlsr9/CMakeLists.txt | 調査中 | 調査中 (MB-2 の原因の一方) | |

## 3. 指摘一覧

| ID | 重大度 | 分類 | 構成 | 概要 | 状態 |
|---|---|---|---|---|---|
| MB-1 | Critical | バージョン固有 (MCUboot) | A、B | RISC-V 用 do_boot() が固定アドレス 0xBE030000 へイメージをコピーしてジャンプする。B91 では起動不能 | 確認済み (逆アセンブル)。反証待ち |
| MB-2 | High | リポジトリ間統合 (MCUboot × hal_telink) | C | `<watchdog.h>` の同名ヘッダ衝突により tlsr9518adk80d 向け MCUboot がビルド不能 | 確認済み (ビルド失敗)。反証待ち |
| MB-3 | Medium | ハードウェア固有 (Zephyr soc/telink) | A、B、C | MCUboot 自身のリンク領域が boot_partition (64 KB) で制限されず、超過してもビルドが通る | 確認済み (79,070 B のイメージがリンク成功) |
| MB-4 | Low | リポジトリ間統合 (MCUboot × Zephyr DTS) | A、B、C | MCUboot 同梱の B91 用 conf (BOOT_MAX_IMG_SECTORS=4096) が無効化されており、128 セクタへフォールバック | 確認済み (Kconfig 警告) |
| MB-5 | Low | バージョン固有 (MCUboot) | A、B | boot_log_sem の初期値が 1 のため、遅延ログモードでログスレッドの終了を待たずにジャンプする | 確認済み (コード)。構成Cでは修正済みコードを確認 |
| MB-6 | Low | 共通 (MCUboot) | A、B、C | boot_console_init() の失敗が無視される経路がある | 確認済み (コード) |
| MB-7 | Medium | 共通 (MCUboot RISC-V経路) | A、B、C | RISC-V の制御移譲では USB 停止、タイマ停止、キャッシュ無効化が行われない | 共通実装は確認済み、B91 への影響は未確認の懸念 |

## 4. 領域別詳細

### 4.1 Flash (drivers/flash/soc_flash_b91.c)

調査中。

### 4.2 hal_telink (tlsr9/CMakeLists.txt)

調査中。

### 4.3 USB (usb_transfer.c、cdc_acm.c)

調査中。

### 4.4 MCUmgr (uart_mcumgr.c、uart_mcumgr.h)

調査中。

### 4.5 設定・ログ (drivers/console/Kconfig、log_backend_uart.c)

調査中。

### 4.6 MCUboot (boot/zephyr/main.c)

#### 前提として確認した事実

- B91 のアプリは XIP。`CONFIG_BOOTLOADER_MCUBOOT=y` の hello_world は構成A・Cとも `__rom_region_start=0x20010000`、`entry=0x20010200` にリンクされる (slot0 = Flash 0x10000、ヘッダ 0x200)。
- アプリ先頭は soc/telink/tlsr/tlsr951x/start.S の `entry` (`j start`)。`start` は AES 領域のゼロ化、retention_data と ram_code の Flash から ILM へのコピーを行い `__start` へ進む。
- アプリ側は `CONFIG_RISCV_SOC_INTERRUPT_INIT=y` (soc/telink/tlsr/tlsr951x/Kconfig.defconfig) により z_prep_c で mie/mip をクリアし、PLIC ドライバの初期化で全割り込みを無効化する。したがって、ブートローダが `mstatus.MIE=0` で正しいエントリへジャンプすれば、割り込み状態の引き継ぎはアプリ側で再初期化される。
- 構成Cでは start.S からキャッシュ有効化と mmisc_ctl 設定が削除され、arch/riscv/custom/andes/reset.S (77-112、157-159 行) に移っている。機能は維持されている。

#### MB-1: RISC-V 用 do_boot() が B91 に存在しない固定SRAMアドレスへコピーしてジャンプする

- 重大度: Critical。署名検証に成功してもアプリへ制御を移せず、起動不能になる。
- 分類: バージョン固有 (MCUboot v2.2.0 および 346f7374)。
- リポジトリ・リビジョン: zephyrproject-rtos/mcuboot (mcu-tools/mcuboot)、2d61c318 (構成A)、346f7374 (構成B)。
- ファイルと行: boot/zephyr/main.c。構成A: 263 行 (`#elif defined(CONFIG_XTENSA) || defined(CONFIG_RISCV)`)、267 行 (`#define SRAM_BASE_ADDRESS 0xBE030000`)、269-293 行 (copy_img_to_SRAM)、299-321 行 (do_boot、315 行でコピー、318-319 行でジャンプ)。構成B: 270、274、276-300、306-328 行 (322、325-326 行)。
- 発生条件: tlsr9518adk80d (CONFIG_RISCV=y、ESP32 以外) 向けに upstream の MCUboot をそのままビルドして使用する場合。構成に依存せず常に該当する。
- 影響: do_boot() は slot0 の `fa_size - ih_hdr_size` バイト (既定パーティションでは約 458 KB) を `0xBE030000 + ih_hdr_size` へ flash_area_read() で読み出し、その番地へジャンプする。B91 のメモリマップは ILM 0x00000000、DLM 0x00080000、Flash 0x20000000、周辺 0x80000000 台、SRAM バスミラー 0xC0000000/0xC0200000 (hal_telink tlsr9/drivers/B91/sys.h 102-112 行)、PLIC 0xE4000000、mtimer 0xE6000000 であり、0xBE030000 はどの領域にも属さない。XIP でリンクされたアプリ (entry=0x20010200) へは到達しない。
- 根本原因: Intel ADSP (Xtensa) 向けの RAM ロード処理が `CONFIG_RISCV` 全体に適用されている。RISC-V の XIP ターゲット向け経路が存在しない。
- 仕様上の根拠: Zephyr のメモリ配置 (boards/telink/tlsr9518adk80d/tlsr9518adk80d.dts の flash/partitions、dts/riscv/telink/telink_b91.dtsi の ram_ilm/ram_dlm/flash)、MCUboot の設計 (docs/design.md: 既定の起動方式は primary slot からの XIP 実行)。MCUboot は boot/zephyr/boards/tlsr9518adk80d_tlsr9518.conf を同梱しており、B91 を対象ボードとして扱っている。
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
- 修正提案先: mcu-tools/mcuboot。該当コードは MCUboot の Zephyr ポート内にあり、リリース済みの v2.2.0 系列に対する修正 (またはサポート対象外であることの明記) は MCUboot 側の責務。現行 main では経路が分離済みのため、v2.2.0 を使い続ける場合は新しい版への更新が現実的な対応となる。
- 反証担当へ渡した主張: 「構成A・Bの MCUboot を無改変で tlsr9518adk80d に使うと、do_boot() は 0xBE030000 へコピーしてジャンプし、アプリ (0x20010200) を起動できない」。

#### MB-2: `<watchdog.h>` の同名ヘッダ衝突で構成Cの MCUboot がビルドできない

- 重大度: High。構成Cでは tlsr9518adk80d 向け MCUboot が既定構成でコンパイルできず、ブートローダを利用できない。ビルド時に検出されるため破損には至らない。
- 分類: リポジトリ間の統合問題 (MCUboot × hal_telink)。
- リポジトリ・リビジョン: zephyrproject-rtos/mcuboot 40b6c74e、zephyrproject-rtos/hal_telink 4226c7fc、Zephyr 25a34046。
- ファイルと行: MCUboot boot/zephyr/include/mcuboot_config/mcuboot_config.h 14 行 (`#include <watchdog.h>`)、boot/zephyr/include/watchdog.h (MCUBOOT_WATCHDOG_SETUP/FEED を定義)、boot/zephyr/watchdog.c 9 行、boot/zephyr/main.c 234-235 行 (マクロの使用箇所)。hal_telink tlsr9/CMakeLists.txt 12 行 (`zephyr_include_directories(drivers/B91)`)、tlsr9/drivers/B91/watchdog.h 82 行。
- 発生条件: 構成Cで `west build -b tlsr9518adk80d bootloader/mcuboot/boot/zephyr` を実行する。追加の設定は不要。
- 影響: コンパイルエラーで MCUboot をビルドできない。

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

#### MB-4: B91 用 MCUboot ボード設定が無効で、セクタ数が 128 にフォールバックする

- 重大度: Low。既定のパーティション (slot 0x70000 = 112 セクタ) では 128 以内に収まり動作に影響しない。スロットを 512 KB より大きくした場合に、起動時のセクタ読み出しが失敗する。
- 分類: リポジトリ間の統合問題 (MCUboot のボード設定 × Zephyr の DTS)。
- ファイルと行: MCUboot boot/zephyr/boards/tlsr9518adk80d_tlsr9518.conf 4 行 (`CONFIG_BOOT_MAX_IMG_SECTORS=4096`)、boot/zephyr/Kconfig の BOOT_MAX_IMG_SECTORS_AUTO (構成A: 621-635 行、構成C: 921-935 行)。Zephyr dts/riscv/telink/telink_b91.dtsi の flash ノード (構成A: 64-67 行、構成C: 102-105 行、`erase-block-size` なし)。
- 根本原因: BOOT_MAX_IMG_SECTORS_AUTO が既定で y のため BOOT_MAX_IMG_SECTORS の代入が無視される。さらに Flash ノードに erase-block-size がないため自動計算も失敗する。
- 検証結果: 構成A・B・Cのすべてのビルドで Kconfig 警告 (`BOOT_MAX_IMG_SECTORS ... was assigned the value '4096' but got the value ''`) と CMake 警告 (`Unable to determine erase size of slot0 partition`、`falling back to 128 sector default`) を確認した。
- 修正提案先: Zephyr (telink_b91.dtsi に erase-block-size を追加) と mcu-tools/mcuboot (ボード conf の更新) の両方。DTS 側を直せば自動計算が働く。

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

#### 参考: 既定のスワップ方式の不一致

アプリ側の既定は構成Aが `CONFIG_MCUBOOT_BOOTLOADER_MODE_SWAP_USING_MOVE`、構成Cが `CONFIG_MCUBOOT_BOOTLOADER_MODE_SWAP_USING_OFFSET`、MCUboot 側の既定は構成A・Cとも `CONFIG_BOOT_SWAP_USING_SCRATCH` である。sysbuild を使わずに個別にビルドする場合は利用者が一致させる必要がある。B91 固有ではなく、指摘には数えない。

## 5. 独立反証の結果

| 対象 | 結果 | 根拠 |
|---|---|---|
| MB-1 | 実施中 | |
| MB-2 | 実施中 | |

## 6. 問題間の依存関係

- MB-1 と MB-2: 構成A・Bは MB-1 により起動できず、MB-1 が解消された構成Cは MB-2 によりビルドできない。upstream の指定リビジョンの組み合わせには、無改変で B91 のアプリを MCUboot から起動できる構成がない。
- MB-2 は hal_telink の include 公開方法 (4.2 節で評価) と同じ根本原因を持つ。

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
| 合計 | 30 | 3 | 第1版時点 |

## 12. 制約と代替環境

- 実機なし。B91 のエミュレータもないため、B91 固有の実行時挙動は逆アセンブル、リンク結果、モデルによる検証にとどまる。
- SDK は各リビジョンの指定版 (0.17.0、1.0.1) を使用した。代替環境は使っていない。
- Python は 3.13 の単一 venv を両構成で共用した。
- 構成Cの MCUboot は MB-2 のためそのままではビルドできず、実行時経路の確認には include 名だけを変えた検証用コピーを使った。対象ツリーは変更していない。
