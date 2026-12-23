# STATUS: Telink B91 (TLSR951x) プラットフォーム監査

最終更新: 2026-12-23 (UTC) — 中間記録 (調査継続中)

## 1. 対象

| 項目 | 値 |
|---|---|
| Upstream | https://github.com/zephyrproject-rtos/zephyr |
| 比較元 | v3.5.0 (`a6eef0ba3755f2530c5ce93524e5ac4f5be30194`) |
| 監査対象 | upstream main (`25a3404639c4f7c2ac669cfb57a84a9edcf64143`, `git describe`: v4.5.0-9527, VERSION 4.5.99) |
| Platform / board | Telink TLSR951x (B91), RISC-V / `tlsr9518adk80d` |
| HAL (west.yml) | 対象SHA: hal_telink `4226c7fc17d5a34e557d026d428fc766191a0800` / v3.5.0: `38573af589173259801ae6c2b34b7d4c9e626746` |
| 作業ブランチ | `claude/keen-thompson-qil8f9` (fork: cynagenautes/zephyr) |

## 2. 環境の再構築手順

実機もB91のエミュレータも無い。検証は「ビルド + 生成物(逆アセンブル、map、generated header)の確認 + ソースの静的確認」。

### 2.1 対象SHA (SDK 1.0.1)

```sh
# west workspace (upstream の対象SHAを固定した clone。fork の作業ツリーは使わない)
mkdir ~/zephyrproject && cd ~/zephyrproject
uv init --bare && uv add west            # Python は必ず uv 経由
git clone https://github.com/zephyrproject-rtos/zephyr && git -C zephyr checkout 25a3404639c4f7c2ac669cfb57a84a9edcf64143
uv run west init -l zephyr && uv run west update      # hal_telink 4226c7f が modules/hal/telink に入る
uv pip install -r zephyr/scripts/requirements.txt
# Zephyr SDK 1.0.1 (riscv64-zephyr-elf) を ~/zephyr-sdk-1.0.1 に展開
export ZEPHYR_SDK_INSTALL_DIR=~/zephyr-sdk-1.0.1
uv run west build -p always -b tlsr9518adk80d -d <builddir> zephyr/samples/hello_world
```

このセッションでは `/root/zephyrproject` (対象SHA、クリーン)、`/root/zephyr-sdk-1.0.1` が既に用意されていた。

### 2.2 比較元 v3.5.0 (SDK 0.16.3)

```sh
git -C ~/zephyrproject/zephyr worktree add --detach <wt>/z350 v3.5.0
git -C ~/zephyrproject/modules/hal/telink worktree add --detach <wt>/hal350 38573af
# https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v0.16.3/ から
#   zephyr-sdk-0.16.3_linux-x86_64_minimal.tar.xz と toolchain_linux-x86_64_riscv64-zephyr-elf.tar.xz を展開
cd ~/zephyrproject
export ZEPHYR_BASE=<wt>/z350 ZEPHYR_SDK_INSTALL_DIR=<wt>/sdk016/zephyr-sdk-0.16.3 ZEPHYR_TOOLCHAIN_VARIANT=zephyr
uv run cmake -GNinja -B <builddir> -S <wt>/z350/samples/hello_world -DBOARD=tlsr9518adk80d -DZEPHYR_MODULES=<wt>/hal350
uv run ninja -C <builddir>
```

### 2.3 このセッションの一時領域 (コンテナは揮発性)

- `/home/user/wt/builds/` ビルドディレクトリ (`hello` = 対象SHA、`hello350` = v3.5.0)
- `/home/user/wt/evidence/` 逆アセンブル抜粋、.config、zephyr.dts、isr_tables.c、ビルドログ
- `/home/user/wt/notes/` 作業メモ、サブエージェント報告

## 3. 完了した領域 / 進行中の領域

| 領域 | 状態 |
|---|---|
| B91固有実装の全ファイル通読 (約5000行) | 完了 |
| SoC層: 起動 (start.S, __reset)、割り込み (PLIC, 多段割り込み)、システムタイマ、リンカ配置、Kconfig | 主要部完了 (指摘は findings.md に記載予定) |
| v3.5.0 と対象SHAのビルド比較 (hello_world) | 完了 |
| API移行対応表 (api-migration.md) | サブエージェントA 調査中 |
| 周辺ドライバ (GPIO, pinctrl, UART, SPI, I2C, PWM, ADC, Flash, Entropy) と HAL の整合 | サブエージェントB 調査中 |
| IEEE 802.15.4、削除済みBLE、PM、ボード定義/ドキュメント、tests/samples メタデータ、runner、HAL統合 | サブエージェントC 調査中 |
| Critical/High の反証 (担当外エージェントによる) | 未実施 |
| 記録一式 (README, coverage, api-migration, findings, verification, references) | 未作成 (このSTATUS.mdのみ) |

## 4. 中間時点の主な発見 (反証前、詳細は findings.md に移す)

1. 対象SHAでは Andes 共通 `__reset` (`arch/riscv/custom/andes/reset.S`) が、DTに `andestech,ilm`/`andestech,dlm` ノードが無い場合に ILM/DLM を無効化する。B91 の RAM は ILM(0x0)/DLM(0x80000) であり、DTには当該ノードが無い。逆アセンブルで `csrci milmb,1` / `csrci mdlmb,1` を確認。実機では起動直後に破綻する可能性が高い (ハードウェア挙動は未確認)。導入: `e1dfe8e7fb2` (v4.5.0より後、未リリース)、前提: `7ee9fd978c0` (v4.3.0)。
2. システムタイマ割り込みが有効化されない。mtimer の DT 割り込みが PLIC 経由 (`<&plic0 7 0>`) のため IRQ 番号が多段エンコード値 0x80b となり、`arch_irq_enable()` が PLIC ソース7を有効化するだけで `mie.MTIE` が立たない。v3.5.0 でも同じ (起源 `5b9f82668b4`, v3.5.0-rc1)。
3. PLIC ドライバの `nr_irqs` が 0 になる (`CONFIG_MAX_IRQ_PER_AGGREGATOR` 未設定)。あらゆるPLIC外部割り込みで `z_irq_spurious()` に入る。導入 `c710f8892be` (v4.0.0)。
4. v3.5.0 では UART/802.15.4 ドライバの `riscv_plic_irq_enable(DT_INST_IRQN(n))` が範囲外書き込みだった (対象SHAではPLIC側がエンコード値を受けるため整合)。
5. GPIO割り込み番号の8bit切り詰め、SPIの NULL 参照 (アドレス0が有効RAM)、UART `fifo_fill` の判定など、ドライバ側の候補はサブエージェントBが検証中。

## 5. 使用済みの検証予算

上限: 100 ビルド構成 / 150 テストスイート実行 / 同一条件の失敗再試行 3回。

| # | 担当 | リビジョン | 構成 | 結果 |
|---|---|---|---|---|
| 1 | main | 対象SHA | hello_world (既定) | 成功 |
| 2 | main | v3.5.0 | hello_world (既定, SDK 0.16.3, hal 38573af) | 成功 |
| 3 | main | 対象SHA | hello_world + `CONFIG_RISCV_CUSTOM_CSR_ANDES_PFT=y` | 成功 |
| 4 | main | 対象SHA | hello_world + `CONFIG_FPU=y` | 成功 |
| 5 | main | 対象SHA | hello_world + `CONFIG_HW_STACK_PROTECTION=y` (依存未充足で無効のまま) | 成功 |
| 6 | main | 対象SHA | hello_world + `CONFIG_ASSERT=y` | 成功 |
| 7 | main | 対象SHA | hello_world + `CONFIG_RISCV_CUSTOM_CSR_ANDES_HSP=y` + `CONFIG_HW_STACK_PROTECTION=y` | 成功 |

- main 使用: 7 ビルド構成
- サブエージェント割当: B=10, C=12 (実績は報告後に反映)
- テストスイート実行: 0 (実行環境が無いため。build-only は ビルド構成として数える)

## 6. 次の作業

1. サブエージェントA/B/Cの報告を受領し、内容を抜き取り検証して findings.md / api-migration.md / coverage.md に統合する。
2. Critical/High の各指摘を、担当外のサブエージェントに1回反証させ、結果を findings.md に記録する。
3. MCUboot 構成 (`CONFIG_BOOTLOADER_MCUBOOT=y`) での `FLASH_LOAD_OFFSET` とリンクアドレス、twister `--build-only` によるB91対象テスト/サンプルのビルド状況を確認する。
4. README.md, coverage.md, verification.md, references.md を作成し、最終報告をまとめる。
5. 不要になったビルドディレクトリと worktree (`/home/user/wt/z350`, `/home/user/wt/hal350`) を整理する。

## 7. 既知の制約・注意

- fork の作業ツリー `/home/user/zephyr` はセッション開始時に `claude/b91-gpio-irq-review` (参照禁止ブランチ) が checkout されていた。ソース参照には使っていない。開始時の状態確認 (`git log --oneline -3`) で同ブランチ先頭3コミットの件名だけを目にした (references.md に記録する)。
- `git checkout claude/keen-thompson-qil8f9` は実行環境の権限判定で拒否されたため、作業ツリーを切り替えずに記録だけを作業ブランチへ commit する。
- 監査対象SHAより後の upstream コミット、Issue/PR、第三者パッチ、fork は参照していない。
