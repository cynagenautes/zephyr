# 証拠ファイル

監査セッション中のビルド生成物から抜き出したもの。ビルドディレクトリ自体は保存していない (再現手順は ../verification.md)。
大きなビルドログと `.config` 全文の大半、および F-07 (非公開扱い) に関するファイルは含めていない。

| ディレクトリ | 内容 |
|---|---|
| `main/` | 対象SHA (`target_hello_*`) と v3.5.0 (`v350_hello_*`) の hello_world: 逆アセンブル抜粋 (`sys_clock_driver_init`、`arch_irq_enable`、`__reset`、`__start`、mie への書き込みの全数)、`.config`、`zephyr.dts`、`isr_tables.c`、DT の IRQ マクロ。twister build-only の結果 (`tw-kernel.twister.json`)。api-migration.md の引用コミットの収録タグ一覧 (`api-migration-commits.txt`) |
| `drivers/` | 担当B: 全周辺ドライバ有効ビルド (`allperiph-*`)、MCUboot 構成 (`mcuboot-*`)、gpio_basic_api (`gpiotest-*`)、hello_world の GPIO/PLIC/UART (`hello-*`) の逆アセンブルと設定抜粋。反証ラウンド分 (`refute-r1-*`、`refute-r3-*`、`r2-radio-startup.txt`) |
| `radio-board/` | 担当C: OpenThread / ネイティブ 802.15.4 構成の ISR 逆アセンブル、シンボル、設定抜粋、ram_code の配置一覧 (`ramcode-alignment-all-builds.txt`)、OpenThread ACK パースのホスト実行 (`ot-host-ack-parse*`)、radio API ヘッダの v3.5.0 との差分、PLIC 対照実行 (`ctl-zero-run.txt`、`ctl-default-run.txt`、qemu_riscv32) |
