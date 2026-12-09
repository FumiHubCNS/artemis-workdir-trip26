# trip2026 の SAMIDARE マップ

`/home/fendo/Projects/develop/samidare-trip2026/map/*-tmpl.csv` から生成する。
`board_id` の16進文字列と `pad_id` を保持する。

| ファイル | CatID | チャンネル数 |
| --- | ---: | ---: |
| recoil-tpc.map | 60 | 4048 |
| beam-tpc-up.map | 61 | 120 |
| beam-tpc-down.map | 62 | 60 |
| ssd.map | 63 | 96 |

下流 beam TPC のプレースホルダー `YYYYYYYYYY` は、従来どおり
`2F2C65023C`（192.168.2.120）に置き換える。

## 読み込み

各行は SAMIDARE 専用の5列。標準 RIDF mapper では読めない。

```text
catid pad_id board_id chip channel
63    0      2F2BFA0C2A 1 20
```

`TSamidareMap` が board_id を16進数として64 bit整数へ変換する。
例：`2F2BFA0C2A` → `202601270314`。数字だけのIDも16進数として扱う。
40 bit の実機IDは Artemis の SegID に収まらないため、読み込んだ全ボードを
数値順に並べて1から内部 SegID を自動割り当てする。入力順には依存しない。

`TSamidareEventStore` は入力ファイル名の `_<board_id>.bin` を同様に解析する。
`InputBoardIDs` の指定は不要。イベントストアと `TSamidareMappingProcessor` に
同じ `MapConfig: conf/mapper.conf` を指定する。
設定内の各行は `conf/map/samidare/ssd.map 1` の形式で、パスは作業ディレクトリ基準。
未知のボード、不正な16進文字列、重複するボード入力・チャンネル・pad はエラーにする。

`samidareEventInfo.hardwareBoardIds` に実機IDの整数値を入力ファイル順で保存する。
`boardIds` と `boardId` は内部 SegID。マップ内のボード集合が変わると内部 SegID は
変わり得るので、実機の識別には `hardwareBoardIds` を使う。
`board_id.csv` は実機ID・IP・検出器の参照表。`shift()` はこの表を起動時に読み、
`detector_name`（`recoil`、`beam`、`ssd`）で参加ボードを固定する。

旧 `samidare.standalone.map` は標準 RIDF mapper 用。新形式と混在させない。

## 再生成

```sh
python3 conf/map/samidare/generate_maps.py \
  /home/fendo/Projects/develop/samidare-trip2026/map
```

変換時にボード、チップ・チャネル範囲、重複を検証する。
各 map の冒頭に元 CSV の SHA256 を記録する。
