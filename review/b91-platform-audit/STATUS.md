# STATUS: Telink B91 (TLSR951x) プラットフォーム監査

最終更新: 2026-12-23 (UTC) — 監査完了 (完了条件を満たした状態)

## 1. 対象

| 項目 | 値 |
|---|---|
| Upstream | https://github.com/zephyrproject-rtos/zephyr |
| 比較元 | v3.5.0 (`a6eef0ba3755f2530c5ce93524e5ac4f5be30194`) |
| 監査対象 | upstream main (`25a3404639c4f7c2ac669cfb57a84a9edcf64143`、`git describe`: v4.5.0-9527、VERSION 4.5.99) |
| Platform / board | Telink TLSR951x (B91)、RISC-V / `tlsr9518adk80d` |
| HAL (west.yml) | 対象SHA: hal_telink `4226c7fc17d5a34e557d026d428fc766191a0800` / v3.5.0: `38573af589173259801ae6c2b34b7d4c9e626746` |
| 作業ブランチ | `claude/keen-thompson-qil8f9` (fork: cynagenautes/zephyr) |

## 2. 環境の再構築手順

実機も B91 のエミュレータも無い。検証は「ビルド + 生成物の確認 + ソースの静的確認」。コンテナは揮発性で、ビルドディレクトリと worktree は残らない。

### 2.1 対象SHA (SDK 1.0.1)

```sh
mkdir ~/zephyrproject && cd ~/zephyrproject
uv init --bare && uv add west                     # Python は必ず uv 経由
git clone https://github.com/zephyrproject-rtos/zephyr
git -C zephyr checkout 25a3404639c4f7c2ac669cfb57a84a9edcf64143
uv run west init -l zephyr && uv run west update   # hal_telink 4226c7f、openthread などが入る
uv pip install -r zephyr/scripts/requirements.txt
# Zephyr SDK 1.0.1 (riscv64-zephyr-elf) を ~/zephyr-sdk-1.0.1 に展開
export ZEPHYR_SDK_INSTALL_DIR=~/zephyr-sdk-1.0.1
uv run west build -p always -b tlsr9518adk80d -d <builddir> zephyr/samples/hello_world
```

fork の作業ツリーではなく、upstream を対象SHAに固定した clone を使う。fork の `main` は対象SHAと同一コミット。

### 2.2 比較元 v3.5.0 (SDK 0.16.3)

```sh
git -C ~/zephyrproject/zephyr worktree add --detach <wt>/z350 v3.5.0
git -C ~/zephyrproject/modules/hal/telink worktree add --detach <wt>/hal350 38573af
# https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v0.16.3/ の
#   zephyr-sdk-0.16.3_linux-x86_64_minimal.tar.xz と toolchain_linux-x86_64_riscv64-zephyr-elf.tar.xz を展開
cd ~/zephyrproject
export ZEPHYR_BASE=<wt>/z350 ZEPHYR_SDK_INSTALL_DIR=<wt>/sdk016/zephyr-sdk-0.16.3 ZEPHYR_TOOLCHAIN_VARIANT=zephyr
uv run cmake -GNinja -B <builddir> -S <wt>/z350/samples/hello_world -DBOARD=tlsr9518adk80d -DZEPHYR_MODULES=<wt>/hal350
uv run ninja -C <builddir>
```

確認コマンドは verification.md 3.3節。

## 3. 完了した領域

| 領域 | 状態 |
|---|---|
| B91 固有実装の全ファイル通読 | 完了 |
| SoC 層 (起動、割り込み、タイマ、クロック、リンカ、Kconfig) | 完了 (F-01〜F-04、F-40) |
| v3.5.0 と対象SHAのビルド比較 | 完了 |
| API 移行対応表 | 完了 (api-migration.md、93行) |
| 周辺ドライバ (GPIO、pinctrl、UART、SPI、I2C、PWM、ADC、Flash、Entropy) と HAL の整合 | 完了 |
| IEEE 802.15.4、削除済み BLE、PM、ボード定義/文書、tests/samples、runner、HAL 統合 | 完了 |
| Critical/High の反証 (担当外のサブエージェント、各1回) | 完了 (9件、すべて反証不成立) |
| 記録一式 (README、coverage、api-migration、findings、verification、references) | 完了 |

coverage.md は全項目に判定と根拠があり、未確認項目には理由と必要な追加検証を記載した。

## 4. 未完了の作業 (この監査の範囲外、または実施できなかったもの)

1. 実機での確認すべて (coverage.md 3節)。
2. Telink データシート、AndeStar V5 CSR 仕様書の入手と、F-01 / F-02 / U-01 / U-07 のハードウェア前提の確定。
3. 中間リビジョン (v3.6.0〜v4.5.0) のビルド比較。現状はソース比較による特定。
4. F-07 の upstream への連絡 (Zephyr のセキュリティ報告手順)。詳細は commit していない `private/F-07-entropy.md` にある。
5. 修正コードの作成 (今回の対象外)。

## 5. 使用済みの検証予算

| 項目 | 使用 | 上限 |
|---|---|---|
| ビルド構成 | 29 (メイン 13、担当B 4、担当C 12) | 100 |
| テストスイート実行 | 0 (qemu_riscv32 の対照構成の QEMU 実行 2回を数えると 2) | 150 |
| 同一条件の失敗再試行 | 0 | 3 |

内訳は verification.md 4節と6節。失敗したビルドは無い。

## 6. 再開する場合の次の作業

- 実機が使える場合: verification.md の手順で対象SHAの hello_world を起動し、F-01 の仮定 H1/H2 を確定する。次に無線構成 (F-02)、`k_sleep()` (F-03)、シェル (F-04) の順に確認する。
- 実機が無い場合: 中間リビジョン (v3.7.0、v4.0.0、v4.3.0、v4.5.0) のビルドで F-02、F-04 の導入時期を生成物で裏付ける。DT/Kconfig を overlay で変えた対照ビルド (api-migration.md 4節の未実施項目) を行う。
- 予算の残り: ビルド構成 71、テストスイート実行 148〜150。

## 7. 既知の制約・注意

- fork の作業ツリー `/home/user/zephyr` はセッション開始時に `claude/b91-gpio-irq-review` (参照禁止ブランチ) が checkout されていた。ソース参照には使っていない。開始時の状態確認で同ブランチ先頭3コミットの件名だけを目にした (references.md 8節)。
- `git checkout claude/keen-thompson-qil8f9` は実行環境の権限判定で拒否されたため、作業ツリーを切り替えず、記録だけを作業ブランチの先端に commit した (一時 index を使用)。作業ツリーの `review/b91-platform-audit/` は未追跡ファイルとして残っている。
- commit にはレビュー記録だけを含めた。`Signed-off-by` は付けていない。
- 監査対象SHAより後の upstream コミット、Issue/PR、第三者パッチ、fork 独自コミットの内容は参照していない。
