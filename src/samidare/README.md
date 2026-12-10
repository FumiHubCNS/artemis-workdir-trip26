# SAMIDARE V1 ストリーミングデコード

`.bin` → 60 byte ブロック → チップ別の可変長波形 → 複数ボードのイベント →
`TSamidareMappingProcessor` → `TSamidarePulseShapeProcessor` → **`art::TCatPulseShape`**
を Artemis 内で実行する。Python / Spark / 中間 Parquet は不要。
ADC は変換せず、ベースライン差し引きやパルス抽出は行わない。
`fMaxSample` は補正前 ADC の最大値、`fMaxSampleOffset` はそのサンプル番号。
現在の `main_event.inc.yaml` は SSD (`CatID: 63`) を `at` に保存する。
recoil は60、beam上流は61、beam下流は62に切り替える。
必要なら既存の Artemis プロセッサーを後段につなぐ。

## YAML

既存の `steering/inc/samidare_event_store.inc.yaml` を使用できる。
複数ファイルは同じ run の同時収録ボードを指定する。
ファイル名末尾の `_<board_id>.bin` からボードIDを自動取得する。
`InputFiles` の glob（例：`rawdata/SSD_test_015_*.bin`）は辞書順に展開する。
一致するファイルがない場合や同じボードを重複指定した場合はエラーにする。
イベントストアと mapper に同じ `MapConfig` を指定する。
マップの16進文字列を64 bit整数として読み込み、内部 SegID を自動割り当てする。
連番分割ファイルや別 run を並べる用途ではない。
`InputBoardIDs` は旧形式 mapper 用の明示的な SegID 指定としてのみ残す。

```yaml
InputFiles: [rawdata/run_2F2C65021E.bin, rawdata/run_2F2C65023C.bin]
MapConfig: conf/mapper.conf
BuildEvents: 1
EarliestAnchor: 1         # 保留中の最小時刻をイベント基準にする
ExpectedChipMask: 15       # 各ボードに chips 0..3 が存在する場合
EventWindowBefore: 3000   # DAQ tick、例示値
EventWindowAfter: 3000    # DAQ tick、例示値
MaxWorkers: 1
ReadChunkBytes: 65536
MaxBufferedWaveforms: 4096
MaxInputFiles: 128
ReadRoundPauseMs: 0
StoreWaveforms: 0
```

### 読み込みとリソース

`catm.tmpl.yaml` と `shift.tmpl.yaml` は `EarliestAnchor: 1` を使用する。
最初に読んだ低頻度ボードの時刻が他ボードより先でも、保留中の早い時刻から
イベントを確定するので、その基準時刻を待って波形が大量に蓄積するのを防ぐ。
全チップが窓の上端を通過したこと（または EOF）を確認する条件は維持する。
プロセッサー単体の既定値は互換性のため `0`（先着波形基準）。基準の選び方が
変わるため、窓が重なる波形の組合せやイベント順は従来と異なる場合がある。
`shift_stop()` は待機中でも終了処理を再開し、読み込みの先行抑制を保って
停止要求時点のファイル末尾まで処理する。DAQ の無更新だけでは終了とは判断せず、
次 Run の出現または `shift_stop()` で残りの波形を確定する。

各ファイルを最大 `ReadChunkBytes` ずつ、YAML の順序で巡回する。
イベント確定待ちがある場合は、窓の上端まで進んでいないボードを優先して
1ファイルずつ読む。これにより先行ボードの波形だけが保留されるのを抑える。
通常の巡回では全ファイルを一巡してから次のチャンクを読む。
ファイルサイズが異なっても、終了していないファイルの読み込み回数の差は
最大 1 回になる。これは **byte 位置の進行を揃える** 方式であり、収録密度が
異なるファイルのタイムスタンプまで同じ進み方になる保証はない。

- `MaxWorkers`: 同時 read/decode 数。既定値 1。全 CPU を自動使用しない。
  worker は ROOT オブジェクトを操作せず、結果はファイル順で受け取る。
- `ReadChunkBytes`: 1 ファイル・1 巡あたりの読み込み量。既定値 65536。
  作業中チャンクのデコード結果は最大 `MaxWorkers` ファイル分。
- `MaxBufferedWaveforms`: イベント待ちのチップ波形数。既定値 4096。
  超過時はエラーで停止し、黙って捨てたり不確かなイベントを確定したりしない。
  一度のチャンクで完成する波形も含むため、超過時はチャンク量を下げるか、
  欠損チップ・イベント幅・上限値を確認する。
- `MaxInputFiles`: 開くファイル数の上限。既定値 128。
  各入力に parser の端数（最大 59 byte）と、各チップの構築中波形を保持する。
  parser の vector 容量は端数を消費した後もチャンク量に応じて確保されたままになる。
- `ReadRoundPauseMs`: 一巡後の待ち時間（ms）。既定値 0。例えば 10 を指定して
  CPU / I/O の平均負荷を抑えられる。

波形は 1 チップあたり 32 ch、サンプル番号は 8 bit なので最大 256 点。
構築中波形と保留波形のメモリは上記上限で抑えられる。ROOT 出力配列には
過去最大のイベント分の領域が残る。各設定はプロセス単位であり、同時実行する
全ユーザーを合算した OS の CPU / メモリ割り当て制限ではない。

### 波形とイベントの規則

各 `(board, chip)` のサンプル番号が前回以下になったら次の波形を開始する。
参照 Python の `get_raw_pulses()` と同じ境界規則だが、**サンプル数は可変**とし、
全ファイルの最大サンプル数を使う固定長フィルターは適用しない。
サンプル欠損は詰めたり補間したりせず `quality` に記録する。

イベントの基準時刻 `t0` は `EarliestAnchor: 1` なら保留された完成波形の
最小 timestamp、`0` なら最初に保留された完成波形の先頭 timestamp。
`[t0 - EventWindowBefore, t0 + EventWindowAfter]` 内の波形を両端含めて集める。
到着順が timestamp 順でなくても後から来た過去時刻を拾える。
基準は途中で動かさず、同じ `(board, chip)` の波形が複数入った場合も保持して
`ambiguous=true` とする。幅が広過ぎると別トリガーも同じイベントに入る。

各ボードの全 `ExpectedChipMask` チップが窓の上端より後の sample-zero まで
進むか、そのボードが EOF になってから確定する。後で届く波形を待つため、
通常は 1 波形以上の先読みが必要。EOF では最後の波形も出力する。
欠損チップがある場合は上限まで保留し、EOF で不完全イベントとして確定する。
`BuildEvents: 1` では事前走査で各 source の sample-zero timestamp の逆行を調べる。
走査は各ファイルの先頭 `StartupResetScanBytes` バイトまで（既定値 1048576 = 1 MiB、
正の整数）に限定する。上限内に逆行がなければリセット済みとみなし、
通常処理では先頭から読み直すため、走査したデータも捨てない。
上限で途切れたブロックは事前走査の対象外となるが、通常処理では読み込む。
走査範囲より後で初めて逆行した場合はエラーで停止する。開始時のリセットが
上限内に収まらない取得条件では、この値を増やす。
開始時に1回だけリセットがある前提で、逆行前を `resetEpoch=0`、逆行後を
`resetEpoch=1` とする。逆行のない source は最初からリセット後とみなす。
これは取得条件に基づく仮定で、timestamp だけからの同期の保証ではない。
同じ source で2回以上逆行する入力は、開始時リセットの範囲外として停止する。
リセット前の波形も捨てず、区間ごとに読み直してイベントを構築する。
区間末尾も出力し、欠けたチップを `complete=false` と欠損 mask に記録する。
区間をまたいだイベント結合は行わない。入力は処理中に変更しないこと。
先頭の事前走査に加え、逆行がなければ1回、あれば2回入力全体を読む。
別ファイルや別チップ間の時刻の前後は許される。

- 出力のイベント時刻は基準 timestamp であり、全体の昇順は保証しない。
- `EventWindow` は旧設定互換として残す。`EventWindowAfter` 省略時（-1）の
  forward 幅に使い、`EventWindowBefore` の既定値は 0。
- `BuildEvents: 0` は 1 チップ波形につき 1 entry。前後幅によるマッチは行わない。
  事前走査・区間分離も行わず、`resetEpoch=-1` とする。
- sample-zero のない波形は `BuildEvents: 1` では除外して件数を終了ログに出す。
  `BuildEvents: 0` では quality とともに出力する。

`samidareEventInfo` の `boardIds`, `boardChipMasks`, `boardMissingChipMasks`
は `InputFiles` 順。`hardwareBoardIds` に実機IDの64 bit整数値を保存する。
`boardIds` は内部 SegID。`complete` は全ボードのチップが揃ったかを示し、
波形の健全性とは別。`chipMask` は全ボードの OR、`missingChipMask` は
各ボードの欠損 mask の OR。`boardId` / `inputFileIndex` は基準波形の入力。
`quality` は含まれる波形の OR で、bit 0=先頭欠損、1=sample 不連続、
2=波形内 timestamp 逆行、3=EOF またはリセット区間末尾で終端未確認、4=安全上限。

## TCatPulseShape と timestamp

`TSamidarePulseShapeProcessor` の `ReadoutPad` に condition collection 名を
指定すると、map の検出器IDからパッドを引いて位置を設定する。
TPC (`TCatReadoutPad`) は従来の `TCatAtMappingProcessor` と同じく
`SetXZ(pad.X(), pad.Y())`、SSD (`TCatCribSSDPad`) は元のXYZを設定する。
bad pad は波形を保持し、`kInvalid | kBadPad` を付ける。
省略または空文字列では従来どおり座標を設定しない。
指定した collection が存在しない場合、またはヒットのIDに対応するパッドが
ない場合はエラーとする。`SelectIf`、`BeamRegion`、`MaxDetID` による選別は追加しない。

`steering/catm.tmpl.yaml` では recoil に `ReadoutPadTpc`、beam_u/beam_d に
`ReadoutPadMini`、si に `ReadoutPadSSD` を指定している。

V1 の timestamp は 16 bit × 3 の **48 bit**。
`TCatPulseShape::fTime` は `Double_t` で、整数は 2^53 まで厳密に表現できる。
したがって最初のサンプルの **生 DAQ tick** を `SetTime(timestamp)` で保持する。
秒や ns には変換しない。`GetTime()` / `GetTiming()` で取得でき、通常の
`TCatPulseShape::Copy()` や ROOT 保存でも 48 bit は失われない。
将来 2^53 を超える形式を入力した場合は、pulse processor がエラーで停止する。

- `fSample`: 元の 10 bit ADC（Float_t でも厳密）。
- `fClock`: 元の sample 番号。大きな絶対 timestamp を Float_t に格納しない。
  Python の `time_raw` に相当するサンプルごとの絶対時刻配列は出力しない。
- `fGeo` / `fCh`: chip / channel、`fID`: mapper の detector ID。
- `fTime` は取得時刻用。後段が `SetTime()` / `SetTiming()` を呼んで値を
  書き換える場合、その枝の取得時刻は保持されないので raw pulse 枝も残す。

32 bit の `TRawDataFadc` を経由する mapper 用の内部データだけは
`TSamidareRawDataFadc` を使い、pulse へ変換するまで timestamp を保持する。
`StoreWaveforms: 0`（既定値）でこの中間枝は保存しない。
`TSamidarePulseShape` の辞書は旧ファイル互換のため残すが、新規 pulse 出力は
派生クラスではなく `TCatPulseShape`。単なる基底へのポインタの cast は情報を
削除しないが、基底クラスへの Copy では派生メンバーが引き継がれない問題を避ける。

## ビルド・検証

ROOT と `artemis-config` が使える環境で実行する。Artemis 本体の変更は不要。
SSDパッドの座標参照に `libSSD` を使うため、初回は先に `make -C src/glast-si` を実行する。

```sh
cmake -U ARTEMIS_CONFIG -S src/samidare -B src/samidare/build
cmake --build src/samidare/build -j2
ctest --test-dir src/samidare/build --output-on-failure
```

テストは V1 の ADC / timestamp、壊れた入力・分割チャンク、可変長波形、
巡回順と worker 数による一致、前後窓の境界・EOF・重複・バッファ上限、
YAML 経由の複数ファイル処理、plain TCatPulseShape への変換・Copy・TTree 保存、
既存派生クラスの 64 bit 保存互換を確認する。

### SSD_test_015 の実データ照合

```sh
src/samidare/build/audit_capture conf/mapper.conf validation/ssd-test-015 \
  rawdata/SSD_test_015_*.bin
python scripts/validate_ssd_capture.py \
  /home/fendo/Projects/develop/samidare-trip2026 validation/ssd-test-015 rawdata
```

比較スクリプトは numpy / pyarrow / matplotlib が必要。
参照プロジェクトは読み取りのみ。出力は `validation/ssd-test-015/` に置く。
生バイト列を独立に展開した全912,800フレームとC++デコーダーを照合し、
ADC、timestamp、chip、sampleの一致を検証する。
イベント構築の有無によるSSD波形の一致、ROOT読み戻し後の波高選別、
保存Parquetとmarimoの16枚のADC分布・SSD分布も検証する。
`comparison.json` に数値と入力ファイルのSHA256、`comparison.png` に比較図を出力する。

2026-12-07の確認では、全データは5,705構築イベント、SSD波形157,936本。
未補正最大ADC `>400` は2,995本、`>=400` は3,044本。
保存Parquetは入力ファイルの先頭部分であり、同じ範囲では44,448本、
`>400` は785本、`>=400` は798本。
marimo保存図の58,120 entriesは `>280` の1,453波形×40サンプルに一致する。
波形数・構築イベント数・サンプル数を区別して比較すること。

このrunでは、ボードごとの読み込み進度の差によりイベント待機波形が4,096を超える。
steering の `MaxBufferedWaveforms` は32,768に設定して全入力を処理済み。
上限超過時は途中停止するため、入力の終端ログも確認する。
EOFでの `decoded=912800 rejected=0 dropped_bytes=0 entries=5705` が確認値。
EOFの波形数・ADCはイベント構築なしの場合とも完全一致する。
