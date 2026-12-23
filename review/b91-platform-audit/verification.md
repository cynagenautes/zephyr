# 検証記録: 環境、手順、条件、結果、限界

## 1. 検証手段の区別

本監査で使った検証手段は次の4種類で、各指摘にどれを使ったかを findings.md に記載している。

| 記号 | 手段 | 内容 |
|---|---|---|
| 【静的】 | ソースの静的確認 | 対象SHAと祖先リビジョンのソース、Git履歴、doc/、HAL ソースの読解 |
| 【ビルド】 | ビルド成功の確認 | `west build` / `west twister --build-only` が成功すること |
| 【生成物】 | ビルド生成物の確認 | `.config`、`zephyr.dts`、`devicetree_generated.h`、`isr_tables.c`、map、ELF の逆アセンブル・シンボル・rodata ダンプ |
| 【ホスト実行】 | ホスト上での単体実行 | OpenThread の ACK パース関数だけをホストでコンパイルして実行 (1件のみ) |

**実施していないもの**: 実機での実行、B91 のエミュレーション (upstream にも SDK にも B91 のエミュレーションターゲットが無い)、テストスイートの実行。したがって、割り込みの到達、CSR 書き込みの効果、バス波形、RF 動作などハードウェアの挙動に依存する結論は、HAL ソースとコメント、および v3.4.0 以前の設計からの推定であり、各指摘に「ハードウェア依存の仮定」として明記した。

## 2. 検証環境

| 項目 | 対象SHA | 比較元 v3.5.0 |
|---|---|---|
| Zephyr | `25a3404639c4f7c2ac669cfb57a84a9edcf64143` (upstream の full clone、作業ツリーはクリーン) | `a6eef0ba3755f2530c5ce93524e5ac4f5be30194` (同 clone からの detached worktree) |
| hal_telink | `4226c7fc17d5a34e557d026d428fc766191a0800` | `38573af589173259801ae6c2b34b7d4c9e626746` (detached worktree) |
| SDK | Zephyr SDK 1.0.1 (`riscv64-zephyr-elf`, GCC 14.3.0) | Zephyr SDK 0.16.3 (`riscv64-zephyr-elf`, GCC 12.2.0) |
| ビルド | `uv run west build` (west 1.5.0, CMake 3.28.3, dtc 1.7.0, Python 3.12.3) | `uv run cmake -GNinja` + `uv run ninja` (`ZEPHYR_BASE` と `ZEPHYR_MODULES` を明示) |
| ホスト | Linux x86_64 (クラウドコンテナ、4 CPU) | 同左 |

fork (cynagenautes/zephyr) の作業ツリーはビルドにもソース参照にも使っていない。fork の `main` は対象SHAと同一コミットである (`git rev-parse` で確認)。

## 3. 再現手順

### 3.1 対象SHAの既定ビルド

```sh
cd /root/zephyrproject
export ZEPHYR_SDK_INSTALL_DIR=/root/zephyr-sdk-1.0.1
uv run west build -p always -b tlsr9518adk80d -d /home/user/wt/builds/hello zephyr/samples/hello_world
```

### 3.2 v3.5.0 の既定ビルド

```sh
git -C /root/zephyrproject/zephyr worktree add --detach /home/user/wt/z350 v3.5.0
git -C /root/zephyrproject/modules/hal/telink worktree add --detach /home/user/wt/hal350 38573af
cd /root/zephyrproject
export ZEPHYR_BASE=/home/user/wt/z350 ZEPHYR_SDK_INSTALL_DIR=/home/user/wt/sdk016/zephyr-sdk-0.16.3 ZEPHYR_TOOLCHAIN_VARIANT=zephyr
uv run cmake -GNinja -B /home/user/wt/builds/hello350 -S /home/user/wt/z350/samples/hello_world \
    -DBOARD=tlsr9518adk80d -DZEPHYR_MODULES=/home/user/wt/hal350
uv run ninja -C /home/user/wt/builds/hello350
```

### 3.3 生成物の確認コマンド (例)

```sh
OD=/root/zephyr-sdk-1.0.1/gnu/riscv64-zephyr-elf/bin/riscv64-zephyr-elf-objdump
NM=/root/zephyr-sdk-1.0.1/gnu/riscv64-zephyr-elf/bin/riscv64-zephyr-elf-nm
E=/home/user/wt/builds/hello/zephyr

# F-01: __reset が milmb(0x7c0)/mdlmb(0x7c1) のイネーブルを落とす
$OD -d $E/zephyr.elf --disassemble=__reset
# F-03: タイマが arch_irq_enable(0x80b) を呼び、PLIC 側へ分岐する
$OD -d $E/zephyr.elf --disassemble=sys_clock_driver_init
$OD -d $E/zephyr.elf --disassemble=arch_irq_enable
$OD -d $E/zephyr.elf | grep -E 'csr.*\bmie\b'        # mie を set する経路の全数
# F-04: plic_config_0.nr_irqs (先頭から 0x14) が 0、ハンドラが無条件に z_irq_spurious を呼ぶ
$NM -S $E/zephyr.elf | grep plic_config_0
$OD -s --start-address=0x20003f88 --stop-address=0x20003fb0 $E/zephyr.elf
$OD -d $E/zephyr.elf --disassemble=plic_irq_handler
grep -E 'MAX_IRQ_PER|2ND_LVL|NUM_IRQS' $E/.config
# F-05: gpio_b91_config_1.irq_num = 0x1a0b、比較前に zext.b (8bit 切り詰め)
$OD -d $E/zephyr.elf --disassemble=gpio_b91_irq_set
# DT の IRQ 番号とレベル
grep -E 'timer_e6000000_IRQ|serial_80140080_IRQ|gpio_80140310_IRQ' $E/include/generated/zephyr/devicetree_generated.h
# F-02: ram_code の先頭アドレス (無線/ADC 構成のビルドで)
$NM -n <build>/zephyr/zephyr.elf | grep -E '_RAMCODE_|_RETENTION_DATA_'
```

v3.5.0 側は `/home/user/wt/sdk016/zephyr-sdk-0.16.3/riscv64-zephyr-elf/bin/riscv64-zephyr-elf-objdump` を使い、`/home/user/wt/builds/hello350/zephyr/zephyr.elf` に対して同じ確認を行う。

## 4. ビルド構成の一覧 (検証予算)

上限: 100 ビルド構成 / 150 テストスイート実行 / 同一条件の失敗再試行 3回。

| # | 担当 | リビジョン | アプリ | 追加設定 | 結果 | 目的 |
|---|---|---|---|---|---|---|
| 1 | main | 対象SHA | samples/hello_world | なし | 成功 | 基準生成物 |
| 2 | main | v3.5.0 | samples/hello_world | なし (SDK 0.16.3, hal 38573af) | 成功 | 比較元の生成物 |
| 3 | main | 対象SHA | samples/hello_world | `CONFIG_RISCV_CUSTOM_CSR_ANDES_PFT=y` | 成功 | SoC コンテキスト保存経路 |
| 4 | main | 対象SHA | samples/hello_world | `CONFIG_FPU=y` | 成功 | FPU 構成 |
| 5 | main | 対象SHA | samples/hello_world | `CONFIG_HW_STACK_PROTECTION=y` | 成功 (Kconfig 依存未充足の警告、値は n) | StackSafe の依存関係 |
| 6 | main | 対象SHA | samples/hello_world | `CONFIG_ASSERT=y` | 成功 | assert 有効時のビルド |
| 7 | main | 対象SHA | samples/hello_world | `CONFIG_RISCV_CUSTOM_CSR_ANDES_HSP=y`, `CONFIG_HW_STACK_PROTECTION=y` | 成功 | StackSafe |
| 8-13 | main | 対象SHA | twister `--build-only`: kernel.timer, kernel.tickless.concept, kernel.context, sample.kernel.synchronization, sample.basic.blinky, sample.basic.button | なし | 6件とも成功 | 汎用テスト/サンプルのビルド可否 |
| 14 | B | 対象SHA | samples/hello_world | FLASH, FLASH_PAGE_LAYOUT, SPI, I2C, PWM, ADC, ENTROPY_GENERATOR, GPIO, LOG=n | 成功 (警告なし) | 全周辺ドライバのコンパイル、逆アセンブル |
| 15 | B | 対象SHA | samples/hello_world | BOOTLOADER_MCUBOOT, FLASH | 成功 | mapped-partition 後のリンクアドレスと `FLASH_LOAD_OFFSET` |
| 16 | B | 対象SHA | tests/drivers/gpio/gpio_basic_api | なし (ボード overlay) | 成功 | `CONFIG_ASSERT=y` 時の GPIO 経路 |
| 17 | C | 対象SHA | samples/net/openthread/coprocessor | なし (NCP) | 成功 | OpenThread 構成 |
| 18 | C | 対象SHA | samples/net/openthread/coprocessor | `rcp.conf` | 成功 | RCP 構成 |
| 19 | C | 対象SHA | samples/net/sockets/echo_server | `802154.conf` | 成功 | ネイティブ 802.15.4 L2 |
| 20 | C | 対象SHA | samples/net/sockets/echo_server | `ot.conf` | 成功 | OpenThread FTD |
| 21 | C | 対象SHA | tests/drivers/build_all/ieee802154 | なし | 成功 | 802.15.4 build_all |
| 22 | C | 対象SHA | tests/drivers/adc/adc_api | なし | 成功 | ADC テスト (overlay) |
| 23 | C | 対象SHA | tests/drivers/spi/spi_loopback | なし | 成功 | SPI テスト (overlay) |
| 24 | C | 対象SHA | tests/drivers/gpio/gpio_basic_api | なし | 成功 | GPIO テスト (#16 と同一アプリ、別担当の重複) |
| 25 | C | 対象SHA | samples/drivers/adc/adc_dt | なし | 成功 | ADC サンプル (overlay) |
| 26 | C | 対象SHA | samples/net/sockets/echo_client | `802154.conf` | 成功 | ネイティブ 802.15.4 L2 |

反証ラウンドでの追加ビルド (#27〜#29) は 6 節に記載する。

- 失敗したビルド: 0。同一条件の再試行: 0。
- B91 向けのテストスイート実行: 0 / 150 (実行環境が無い)。
- ホスト実行: 1回 (担当C。OpenThread `123c5b2` の `mac_frame.cpp` と `frame_data.cpp` を g++ でコンパイルし、Imm-Ack を長さ 3 と 5 で `ParseFrom()` に通した)。

## 5. 主な検証結果 (生成物)

| 確認事項 | 対象SHA | v3.5.0 |
|---|---|---|
| mtimer の DT IRQ | irq=7, `IRQ_LEVEL 2` → `DT_INST_IRQN` = 0x80b | 生成ヘッダの値 2059 (0x80b) |
| タイマ初期化の `arch_irq_enable()` 引数 | 0x80b → `riscv_plic_irq_enable` へ分岐 | 0x80b → `srli 8; addi -1` → `riscv_plic_irq_enable(7)` |
| mie を set する命令 | `arch_irq_enable` のレベル1経路のみ (他は HAL の退避/復元と `csrwi mie,0`) | 同じ |
| `_sw_isr_table` | 64 エントリ、7=timer_isr, 11=plic_irq_handler, 19=UART, 25=GPIO (オフセット 0) | 同じ配置 |
| PLIC の IRQ 数 | `plic_config_0.nr_irqs` = 0。ハンドラは claim≠0 で無条件に `z_irq_spurious` | `PLIC_IRQS` = 64 の範囲検査 |
| UART の PLIC enable 引数 | 0x140b (PLIC 側が `irq_from_level_2()` で 19 に変換) | 0x140b をローカル番号として使用 (0xe4002280 を書く) |
| GPIO の IRQ 比較 | `irq_num`=0x1a0b を `zext.b` して 25/26/27 と比較 (不一致) | ソース上同じ (`uint8_t` へ代入) |
| `__reset` | mcache_ctl 設定、`csrci 0x7c0,1` (ILM)、`csrci 0x7c1,1` (DLM)、mmisc_ctl 設定、`__initialize` | `jal __initialize` のみ |
| ILM 配置 (hello_world) | retention_data 0x0-0x5b (`pmcd` がアドレス0)、ram_code 0x5c- | 同じ (0x0-0x5b, 0x5c-) |
| ram_code 先頭 (無線構成 / ADC 構成) | 0x66 / 0x5e (4バイト境界外) | 未ビルド (リンカスクリプトは同一) |
| `CONFIG_XIP` | y (`imply XIP`。defconfig の `default n` は無効) | y |
| MCUboot 構成 | ROM 0x20010000/0x70000、`CONFIG_FLASH_LOAD_OFFSET=0x20010000` | 未ビルド |

証拠ファイルは `evidence/` に保存した (構成は evidence/README.md)。

## 6. 反証ラウンドと追加の検証

Critical/High の9件について、その調査を担当していないサブエージェントに1回ずつ反証を試みさせた。割り当てと結果は findings.md 6節、全文は `appendix/refute-by-B.md` と `appendix/refute-by-C.md`。9件とも反証不成立。

反証ラウンドでの追加ビルドと実行:

| # | 担当 | ボード | アプリ | 追加設定 | 結果 | 目的 |
|---|---|---|---|---|---|---|
| 27 | B | tlsr9518adk80d | tests/drivers/build_all/ieee802154 | なし | ビルド成功 (#21 と同一構成の独立再現) | F-02: ram_code 先頭 0x66 とコピーループの初期値を確認 |
| 28 | C | qemu_riscv32 (対照) | samples/subsys/shell/shell_module | `CONFIG_MAX_IRQ_PER_AGGREGATOR=0` | ビルド成功。QEMU 実行で起動直後に `Spurious interrupt detected! cause: 11` → `FATAL ERROR 1: Unhandled interrupt` → `Halting system` | F-04: `nr_irqs`=0 の機序を同じ PLIC ドライバで再現 |
| 29 | C | qemu_riscv32 (対照) | samples/subsys/shell/shell_module | なし (既定) | ビルド成功。QEMU 実行でシェルが応答 | #28 の対照 |

#28、#29 は B91 ではない対照構成である。B91 向けの実行はしていない。

### 検証予算の最終使用量

| 項目 | 使用 | 上限 |
|---|---|---|
| ビルド構成 | 29 (メイン 13、担当B 4、担当C 12) | 100 |
| テストスイート実行 | 0 (対照構成の QEMU 実行 2回を実行として数えると 2) | 150 |
| 同一条件の失敗再試行 | 0 | 3 |
| 失敗したビルド | 0 | - |

## 7. 検証上の限界

1. **実機が無い。** 起動可否 (F-01, F-02)、タイマ割り込み (F-03)、PLIC 割り込み (F-04)、GPIO/I2C/SPI/UART/RF の実動作は確認できていない。コード経路と生成物の確認にとどまる。
2. **ハードウェア仕様の一次資料が限定的。** Telink のデータシートは公開入手できなかった (公式サイトは営業窓口への請求を案内)。ハードウェアに関する根拠は hal_telink のソースとコメント、upstream の binding 記述、v3.4.0 以前の upstream 実装の設計に依る。AndeStar V5 の CSR 仕様書本文も取得できていない。
3. **中間リビジョンのビルド比較は未実施。** v3.6.0〜v4.5.0 の各時点の挙動は `git show` によるソース比較で判断した。原因コミットの確度は、v3.5.0 と対象SHAの生成物比較があるものを除き「ソース上の因果関係から特定」である。
4. **テスト実行なし。** twister は `--build-only` のみ。ztest の合否は不明。
5. **OpenThread コアの挙動** (F-08) は、パース関数のホスト実行とソース読解による。スタック全体の実行は行っていない。
6. **移行ガイドは関連節のみ精読。** Bluetooth、個別ベンダ、Networking 本体、Boards の個別項目はキーワード検索のみ。リリースノートは通読していない。
