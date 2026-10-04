# SAMIDARE の確認

処理を `binary → block → チャンネル波形 → 時刻で照合したイベント` に分ける。
`TSamidareEventStore` は波形再構成とイベントビルドの両方を行い、既定では
1エントリーに時刻で照合した各チップの波形を `waveforms` として出力する。
`BuildEvents: 0` なら従来どおり1エントリーは1チップの32チャンネル。
`segdata` は `waveforms` と同じ `TSamidareWaveform` オブジェクトを参照する。
ARTEMIS本体は変更せず、`TRawDataObject` を基底に `TRawDataFadc` と同じ
フィールド構成・操作APIを持つクラスとして実装する（`TRawDataFadc` へのキャストは不可）。
`GetTimestamp()` は64 bitを返す。旧形式のROOTファイルはバイナリ入力から再生成する。

## ビルドとロード

```sh
nix develop path:.
bash scripts/build.sh samidare
ctest --test-dir src/samidare/build --output-on-failure
```

Artemis では既存の `artemislogon.C` がロードする。通常の ROOT では先に以下を実行する。

```cpp
gSystem->AddDynamicPath("src/samidare/build");
gInterpreter->AddIncludePath("src/samidare");
gSystem->Load("libsamidare");
```

## ブロックの確認

```cpp
artemis -q 'macro/chk_parse.C("rawdata/cactus/newqinj_test0007.bin", 10);'
```

`maxBlock=-1` なら全ブロック、0なら読み出さない。

## 波形の再構成

```cpp
artemis -q 'macro/chk_waveforms.C("rawdata/cactus/newqinj_test0007.bin", "output/waveforms.root", 0);'
artemis 'macro/draw_waveform.C("output/waveforms.root", 1, 0);'
```

`chk_waveforms(input, output, boardID, printGroups=8, chunkBytes=65536)` は
`tree` というTTreeに、`w` というTClonesArrayブランチを作る。
1エントリーは1チップの32チャンネル。`draw_waveform` の第2引数はエントリー番号、
第3引数は配列インデックス。グラフの横軸は受信したサンプル番号。
出力は `RECREATE` モードで、既存ファイルを上書きする。

読み込みサイズや並列数を変えた結果は `compare_waveforms.C` で全ADC・先頭時刻・
サンプル番号・識別子・品質フラグを比較できる（ROOTファイルのバイト比較ではない）。

```cpp
.L macro/compare_waveforms.C
compare_waveforms("waveforms.root", "waveforms-other.root");
```

`TSamidareWaveform` の保存項目:

| 項目 | 内容 |
| --- | --- |
| fSegID / fGeo / fCh | ボードID（既定0）/ chip / channel。GetSegID(), GetGeo(), GetCh()で取得 |
| fADC | 受信順の10 bit ADC値。GetSample()で取得 |
| fNumSample | 保存サンプル数。GetNumSample()で取得 |
| fClock | ADCに対応する元のサンプル番号。GetClock()で取得 |
| fTimestamp | 最初に観測できたサンプルの48 bit時刻をULong64_tで保持。GetTimestamp()で取得 |
| fOffset | 0。GetOffset()で取得 |
| fPattern | 以下の品質ビットのOR。GetPattern()で取得 |

サンプルごとの時刻配列は保存しない。開始欠落時も `fTimestamp` は最初に観測できた
サンプルの時刻であり、sample=0時刻として利用できるかは `HasStart()` で判定する。

| ビット | 意味 |
| --- | --- |
| 0x01 | sample=0 がなく途中から始まった |
| 0x02 | サンプル番号の欠番・重複・順序異常 |
| 0x04 | 波形内の時刻の逆行 |
| 0x08 | EOFで閉じたため、終端を次のsample=0で確認できていない |
| 0x10 | 異常ストリームで256点の保護上限に達して分割した |

現行FWの仕様として、1トリガーは最大256点、sample=0は次トリガー開始とする。
チップごとに独立して再構成し、サンプル数やチップの交互到着順序は仮定しない。
欠落を0埋めせず、重複も削除しない。ADC配列とClock配列の同じ位置が同じ受信サンプルを表す。
次のsample=0が失われた場合は完全な境界復元はできず、品質フラグで異常を示す。
EOFフラグ自体はデータ欠落を証明するものではない。

Artemis側は `steering/samidare.tmpl.yaml` の `Waveforms: waveforms` を使用する。
`InputFiles` は独立収録ファイルとして扱い、ファイル間でフレームも波形も接続しない。
複数ファイルをまたぐバイト分割収録には現時点では対応しない。

## TSamidareEventStore で直接イベントを組む

`steering/samidare.tmpl.yaml` のプロセッサーに以下を設定する。

```yaml
BuildEvents: 1
EventWindow: 16  # DAQ tick単位。検証例なので収録に合わせて調整する
ExpectedChipMask: 0xf
MaxBufferedWaveforms: 4096
EventInfo: samidareEventInfo
```

`BuildEvents` の既定値は1、`EventWindow` の既定値は0（時刻完全一致）。
波形を完成順に確定せず、各チップで照合窓より後のsample=0を観測した段階で、
保留中の波形を開始時刻順に照合する。窓は最小開始時刻基準で、上限を含む。
同一チップを重複して入れず、重複が窓内にあれば分割した両側を曖昧と記録する。
チップ間の波形完成順序が前後しても照合できる。

EOFでは残る波形を閉じて全イベントを出力する。不足チップのあるイベントも出力する。
ファイルごとに照合状態をリセットするため、同じ時刻が再登場しても別収録とは結合しない。
sample=0欠落波形は照合から除外し、終了ログの `missing_start_groups` に数える。
これも保存して調べたい場合は `BuildEvents: 0` または `chk_waveforms.C` を使う。

`eventheader` は最小開始時刻と0始まりのイベント番号を持つ。番号は入力ファイルを
またいで連続する。`samidareEventInfo` に以下を保存する。

| 項目 | 内容 |
| --- | --- |
| eventNumber / timestamp | イベント番号 / 最小開始時刻 |
| inputFileIndex / boardId | InputFilesの0始まりインデックス / ボードID |
| chipMask / missingChipMask | 含まれるチップ / 期待しているが不足したチップ |
| complete | 期待チップが全て揃ったか（波形品質とは別） |
| quality | 各波形の品質フラグのOR |
| ambiguous | 時間窓内で同じチップが重複したか |
| built | イベントビルドモードなら真 |

チップごとのsample=0時刻が逆行した場合、期待マスクに含まれないチップが現れた場合、
保留波形数の上限を超えた場合はエラーで停止する。時刻リセットはファイルを分けて扱う。
ある期待チップが一度も来ない／途中から止まると、EOFまで確定を待つことがある。
その場合は配線・収録チップと `ExpectedChipMask` を確認する。
ファイル内の単一ボードを対象とし、リアルタイムソケット入力は扱わない。

確認例（ArtemisのTTree名は通常 `tree`）:

```cpp
.L macro/chk_built_events.C
chk_built_events("run.tree.root");
.L macro/draw_waveform.C
draw_waveform("run.tree.root", 0, 0, "tree");
```

MPI版Artemisでは出力ファイル名にrank番号が付く場合があるので実際の名前を指定する。
このEventStore自体はrank間分配をしない。MPIで複数rankから同じ入力を処理しないこと。

## 保存した波形からオフラインでイベントを組む

```cpp
artemis -q 'macro/chk_events.C("output/waveforms.root", "output/events.root", 3000);'
draw_waveform("events.root", 0, 0, "tree");
```

`chk_events(input, output, window=0, treeName="tree", expectedChipMask=0xf)`。
Artemisの **BuildEvents: 0 で保存した出力** を使う場合は第4引数にそのTTree名を指定する。
例えば `chk_events("run.tree.root", "events.root", 16, "tree")`。
MPI版Artemisでは出力ファイル名にrank番号が付く場合があるので、実際の名前を指定する。
**1収録・1タイムスタンプepochの入力**を使う。時刻リセットや48 bit周回がある入力は
先に分割する。チップごとの開始時刻が逆行した場合はエラーにする。

開始時刻のインデックスだけをソートし、ADCはイベント出力時に再読出しする。
窓はイベント中の最小開始時刻を基準に `差 <= window`（DAQ時刻のtick単位）。
隣接波形同士を連鎖的につなげない。sample=0を持たない波形は照合対象から除外し、
件数を表示する。元の波形ファイルには残る。

同一board/chipを1イベントに複数入れない。窓内で重複した場合はイベントを分け、
両側に `ambiguous=true` を付ける。この場合や近接トリガーでは照合は一意と限らない。
トリガーIDがないため、広すぎる窓では別トリガーを誤結合する可能性がある。

出力 `tree` TTreeには `waveforms`, `eventNumber`（0始まり）, `timestamp`,
`chipMask`, `quality`, `complete`, `ambiguous` を保存する。
`complete` は1ボードの期待チップ集合が揃ったことだけを示す。
波形が無欠損であることは意味せず、`quality` も確認する。
既定の期待チップは0..3（mask=0xf）。不完全なイベントも捨てずに出力する。
多ボードの同期・時刻オフセット補正はここには含めない。

直接ビルドとオフラインビルドを比較する場合は、異なるTTree名を指定できる。

```cpp
.L macro/compare_waveforms.C
compare_waveforms("run.tree.root", "events.root", "tree", "tree");
```

実データ `newqinj_test0007.bin` での確認値:

- 340,233ブロック、5,319組のチップ波形。
- 先頭の開始欠落1組、末尾EOFの4組。
- パーサーの不正候補1,322、捨てたバイト52,672（原因はこの実装では断定しない）。
- 4,096 / 65,536 byteの読み込みで全波形の内容が一致。
- 最初の4チップの開始時刻は633, 635, 639, 645。
- window=16では2,431イベント、うち2,203がチップ不足。16は検証例であり推奨値ではない。
- EventStore内の直接ビルド（window=16）とオフラインビルドで、全2,431イベントの波形内容が一致。

時刻差は収録中にも変わるため、DAQの時刻仕様とデータを確認して窓を選ぶ。

## OpenMPI

独立した収録ファイル単位で波形再構成を分散する。
各rankが別ファイルを読み、別ROOTファイルを出力する。

```sh
cmake -S src/samidare -B src/samidare/build -DSAMIDARE_BUILD_MPI_TOOLS=ON
cmake --build src/samidare/build -j4
mkdir -p waveform-output
mpirun -np 2 src/samidare/build/samidare-reconstruct-mpi \
  waveform-output 0 capture-a.bin capture-b.bin
```

出力は `0-capture-a.bin.root`, `1-capture-b.bin.root`。
ボードIDはこの呼出しの全ファイル共通。失敗があればMPIジョブは非ゼロ終了する。
同じ収録をrankごとに重複処理せず、ROOTファイルの同時書込みも行わない。
Artemis本体のMPI有無に依存しない任意ビルドのツールで、MPI無しの通常ビルドも可能。
1個の収録ファイルは1rankで処理するので、単一ファイルでは高速化しない。
独立収録の出力を混ぜて時刻だけでイベントビルドしないこと。
2ファイル・2rankの合成データでシリアル処理との一致を確認済み。
EOFをまたぐ分割データの並列化や、単一ストリームのMPI分散は未実装。
