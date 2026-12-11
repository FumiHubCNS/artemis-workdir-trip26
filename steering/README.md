# steering のファイル構成

SAMIDAREの解析手順を定義するArtemis用YAMLを置く。
通常のオフライン解析とシフト中の追記監視で入口を分け、
検出器の設定・波形処理・ヒストグラム定義は `inc/` の共通部品を使う。

```text
steering/
├── catm.tmpl.yaml                 # オフライン解析の入口
├── shift.tmpl.yaml                # シフト用の追記監視解析の入口
├── inc/
│   ├── parameters.inc.yaml       # ガス特性・検出器パッド配置
│   ├── samidare_decode.inc.yaml  # オフラインの入力・デコード・イベント構築
│   ├── samidare_event.inc.yaml   # 検出器ごとの波形処理・パルス抽出
│   ├── cluster.yaml              # TPCのクラスタ化（CAT-Mのみ）
│   └── histograms.inc.yaml       # 各処理段階のヒストグラム作成
└── README.md
```

## 入口となるテンプレート

| ファイル | 用途 | 入力と出力 |
| --- | --- | --- |
| [catm.tmpl.yaml](catm.tmpl.yaml) | 収録済みデータのオフライン解析 | `rawdata/@NAME@_@NUM@_*.bin` を読み、`output/@NAME@_@NUM@.tree.root` と `.hist.root` に保存 |
| [shift.tmpl.yaml](shift.tmpl.yaml) | 同じRunへの追記を監視して逐次解析 | `macro/shift.C` が入力ディレクトリ・RunName・参加ボード・出力先を指定。Runごとに別の出力を作成 |

`catm.tmpl.yaml` は `inc/samidare_decode.inc.yaml` の
`art::TSamidareEventStore` を使う。
`shift.tmpl.yaml` は専用の `art::TSamidareShiftEventStore` を直接定義し、
オフライン用のデコードincludeは使わない。
それ以降のマッピング・波形処理・ヒストグラム作成は共通の構成になっている。

処理の流れ：

```text
parameters.inc.yaml（ガス・パッド配置）
  → EventStore（バイナリ読出し・波形再構成・時刻照合）
  → TSamidareMappingProcessor（conf/mapper.conf によるチャンネル割当て）
  → samidare_event.inc.yaml（検出器ごとの raw → sub → pulse）
  → cluster.yaml（CAT-Mのみ、recoil・beam_u・beam_d の pulse → cls）
  → histograms.inc.yaml（各段階のヒストグラム）
  → TOutputTreeProcessor（TTree保存）
```

シフト監視の起動・停止方法と追記監視の条件は
[macro/README.md](../macro/README.md#シフト中のファイル追記監視) を参照。
シフトも `treeout` / `histout` アンカーで保存先を指定し、オフラインと同じ
プロセッサーで保存する。既定の出力は `output/<RunName>.tree.root` と
`output/<RunName>.hist.root`。例えば `SSD_test_015` はオフライン解析で
`NAME=SSD_test`, `NUM=015` とした場合と同じパスになる。
同名の既存出力は上書きする。保存ディレクトリは `shift` の第2引数で変更できる。
MPI対応ArtemisではROOT出力名にrank番号が付く場合がある。

## 共通include

| ファイル | 役割 | 主な設定・生成物 |
| --- | --- | --- |
| [parameters.inc.yaml](inc/parameters.inc.yaml) | ガス特性と検出器形状の初期化 | `tpcGasProperty`、`recoil_pad`、`beam_u_pad`、`beam_d_pad`、`si_pad` |
| [samidare_decode.inc.yaml](inc/samidare_decode.inc.yaml) | 複数ボードのバイナリ入力、波形再構成、時刻照合によるイベント構築 | 入力パターン、照合窓、期待チップマスク、読出しサイズ・並列数。`segdata`、`waveforms`、`eventheader`、`samidareEventInfo` を出力 |
| [samidare_event.inc.yaml](inc/samidare_event.inc.yaml) | マッピング済みデータをパルス波形に変換し、ペデスタル減算・パルス抽出を行う | `@Name@_raw` → `@Name@_sub` → `@Name@_pulse`。閾値、パルス長、ベースライン等を設定 |
| [cluster.yaml](inc/cluster.yaml) | CAT-MでTPCのパルスをクラスタ化する。SSDには適用しない | `@Name@_pulse` → `@Name@_cls`。クラスタ半径、最小サイズ等を設定 |
| [histograms.inc.yaml](inc/histograms.inc.yaml) | `raw`・`sub`・`pulse` の各コレクションからヒストグラムを作る | [hist/pulse.yaml](../hist/pulse.yaml) を各段階に適用。`@Output@` が保存先 |

`samidare_event.inc.yaml` と `histograms.inc.yaml` は、両方の入口で以下の4系統に適用する。

| `Name` | 検出器 | `CatID` | `ReadoutPad` |
| --- | --- | --- | --- |
| `recoil` | 反跳TPC | 60 | `recoil_pad` |
| `beam_u` | 上流ビームTPC | 61 | `beam_u_pad` |
| `beam_d` | 下流ビームTPC | 62 | `beam_d_pad` |
| `si` | シリコン検出器 | 63 | `si_pad` |

## テンプレートの置換値

`@...@` は読み込み時に置換する値で、大文字・小文字を区別する。
共通includeへの値は親YAMLの `include.replace` で渡す。

| テンプレート | 置換値 | 意味 |
| --- | --- | --- |
| `catm.tmpl.yaml` / `samidare_decode.inc.yaml` | `NAME`, `NUM` | 入力ファイル名の収録名・番号。例：`NAME=SSD_test`, `NUM=015` で `SSD_test_015_*.bin` |
| `shift.tmpl.yaml` | `INPUT_DIRECTORY`, `RUN_NAME`, `EXPECTED_BOARDS`, `TREE_FILE`, `HIST_FILE` | 監視マクロから渡される入力ディレクトリ、ボードID直前までのRunName、参加ボード配列、TTree・ヒストグラム出力先 |
| `samidare_event.inc.yaml` | `Name`, `CatID`, `ReadoutPad` | 出力コレクションの接頭辞、検出器カテゴリ、パッド配置名 |
| `cluster.yaml` | `Name`, `ReadoutPad` | 入出力コレクションの接頭辞、パッド配置名 |
| `histograms.inc.yaml` | `Name`, `Output`, `MaxID`, `IDUpper` | 対象コレクションの接頭辞、保存先、ID ビン数、ID 軸上端（`MaxID - 0.5` を数値で指定） |

`shift.tmpl.yaml` の置換値は `macro/shift.C` がYAML用の引用符も含めて渡す。
`ExpectedBoards` が空配列の場合は、`MapConfig` 内の全ボードが参加対象となる。

## 設定を変更する場所

- 入出力や解析プロセッサーの構成：`catm.tmpl.yaml` / `shift.tmpl.yaml`
- オフラインの入力・イベント照合条件：`inc/samidare_decode.inc.yaml`
- シフト用の入力・イベント照合条件：`shift.tmpl.yaml` 内の `shift_input`
- ガス特性・パッド配置：`inc/parameters.inc.yaml`
- パルス抽出条件：`inc/samidare_event.inc.yaml`
- TPCのクラスタ化条件：`inc/cluster.yaml`（`catm.tmpl.yaml` から適用）
- ヒストグラムの軸・ビン数・内容：[hist/pulse.yaml](../hist/pulse.yaml)
- ボード・チャンネルと検出器の対応：[conf/mapper.conf](../conf/mapper.conf) と、そこから参照するマップファイル

共通includeの変更はオフライン解析とシフト解析の両方に反映される。
`include` の相対パスは読み込み元YAMLのディレクトリを基準とする。
`rawdata/`、`conf/`、`hist/`、`output/` 等のプロセッサー引数は
作業ディレクトリを基準とするため、このワークディレクトリのルートから実行する。
