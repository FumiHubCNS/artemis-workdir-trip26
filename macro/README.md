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

最大タイムスタンプを手早く調べる場合は末尾だけを読む（波形再構成なし）。

```cpp
.L macro/max_timestamp.C
auto tmax = max_timestamp("rawdata/example.bin");
// 340 byte形式（同じヘッダー・フッター配置）の場合
auto tmax340 = max_timestamp("rawdata/example340.bin", 16, 340);
```

`max_timestamp(file, tailSamples=16, blockBytes=60)` は最大48 bit生タイムスタンプを
tick単位で表示・返す。既存の `TSamidareDecoderV1` のブロック長は60 byte。
読む量は末尾の最大 `(tailSamples+1)*blockBytes` byte（既定1,020 byte）で、
境界・書きかけ対策に1ブロック分余分に読む。その範囲の完全なブロックすべてを比較する。
ヘッダー・フッターとchip/sampleの一致を確認し、不完全・不正ブロックは除外する。
有効ブロックなし・読出し失敗は例外とし、タイムスタンプ0と区別する。
結果は**末尾の読取範囲内の最大値**。途中の時刻リセット・周回や大きな順序入替がある
場合、ファイル全体の最大値とは限らない。必要なら第2引数で読取範囲を広げる。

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

## シフト中のファイル追記監視

`macro/shift.C` と専用の `art::TSamidareShiftEventStore` を使う。
既存の `TSamidareEventStore` / `TSamidareMultiFileReader` は変更しない。
シフト専用のファイル入力は `TSamidareShiftReader.h` に分離し、バイナリの解析・
波形再構成・時刻照合には共通のヘルパーを使う。将来の共有メモリ入力は、この
一時的なファイル監視とは別の入力プロセッサーとして実装できる。

```sh
bash scripts/build.sh samidare
artemis -l
```

Artemisプロンプトで一度実行する（`-q` で直後に終了させない）。

```cpp
.L macro/shift.C
shift();
// 終了時：現在のファイルサイズまで読み、保留波形・イベントを保存して停止
shift_stop();
```

`shift(input="rawdata", output="output", pollMs=1000, settleMs=3000,
steering="steering/shift.tmpl.yaml", boardGroups="all",
boardFile="conf/map/samidare/board_id.csv")`。
起動済みの解析ループがある場合は先に終了する。シフト監視中は通常の
`add` / `resume` / `terminate` を併用せず、終了には `shift_stop()` を使う。
単一プロセスで実行し、`mpirun -np 2` 等で同じ入力を重複監視しない。

### Runと入力ボード

ファイル名は `<RunName>_<16進ボードID>.bin`。
最後の `_` より前をすべてRunNameにする。例えば
`SSD_test_015_2F2BFA0C2A.bin` と `SSD_test_015_2F2BFA0C16.bin` は
同じ `SSD_test_015` として同時に処理する。ディレクトリの直下だけを監視する。

**参加ボードはあらかじめ固定する。** 起動時に `boardFile` のCSVを読み、
`detector_name` が第6引数 `boardGroups` に一致する行の `board_id` を使用する。
既定の `all` は全ボード、`recoil` はrecoilのみ、`recoil beam` は両方。
複数の分類は空白で区切る。分類名は大文字・小文字を区別する。
空の選択、未知の分類、読めないCSV、不正または重複したIDは開始前にエラーにする。
監視中にCSVを編集しても参加ボードは変わらない。

```cpp
shift(); // all: 全ボード
shift("rawdata", "output", 1000, 3000, "steering/shift.tmpl.yaml", "recoil");
shift("rawdata", "output", 1000, 3000, "steering/shift.tmpl.yaml", "recoil beam");
shift("rawdata", "output", 1000, 3000, "steering/shift.tmpl.yaml", "ssd");
// 上記はそれぞれ独立した起動例。停止してから次を実行する。
```

参加ボードのファイルが遅れて作られても、同じRunNameなら先頭から取り込む。
未到着のボードや止まったチップがある間は時刻照合の確定を待つ。
期待ボード以外のファイルが現れた場合は停止する。参加ボードを途中で増減すると
既に出力したイベントの意味が変わるため、その場合は別RunNameで収録する。
チップ数・照合窓・バッファ上限は `steering/shift.tmpl.yaml` で設定する。

### 追記・切り替え・保存

- 起動時は更新日時が最新のRunを**先頭から**解析する。既存の古いRunは処理しない。
  入力が空なら新しいRunを待つ。
- 同じRunではファイルごとの読み込み位置・途中フレーム・保留波形を維持し、
  追記分だけを読む。待機だけではヒストグラムやTTreeを埋めない。
- ライブのヒストグラムは `shift_current/<group>/<histogram>` に置かれる。
  `ht` などで表示した図は、解析区間ごとに全キャンバス・分割パッドを再描画する。
  タイマーは操作中のディレクトリと選択パッドを維持する。
  Run切り替え時は同じパスの新ヒストグラムを表示中のパッドへ引き継ぐ。
  保存済みROOTファイルから開いた図やヒストグラムのコピーは追従対象外。
- 既定の `mode="available"` は到着した完成波形から解析し、未到着ボードを待たない。
  `mode="strict"` は参加ソースの進行を待つ。`excludedBoardFile` で指定した
  ボードは既存ファイルを含めて読み込み対象から除外する。
- EOFは待機であり終了ではない。最後の波形は通常、次の波形開始で確定する。
  このため表示には波形完成・全参加ソースの時刻進行までの遅延がある。
- 新しいRunNameを検出してから `settleMs` が経過し、旧Runの全ファイルが
  `settleMs` 以上変化しなければ切り替える。旧Runのサイズをその時点で固定し、
  残りを読み切って末尾波形をEOF品質フラグ付きで確定し、保存・終了する。
  次Runではイベント番号・ヒストグラム・出力を新しくする。
- 監視開始後に見つかった複数Runは順に処理する。既に処理したRunNameに
  更新日時だけで戻ることはない。
- `catm.tmpl.yaml` と同じ `output/<RunName>.tree.root` と
  `output/<RunName>.hist.root` に保存する。例えば `SSD_test_015` なら
  `output/SSD_test_015.tree.root` と `output/SSD_test_015.hist.root`。
  第2引数で保存ディレクトリを変更できる。MPI対応Artemisでは両方にrank番号
  （例：`.root0`）が付く。同名の既存出力は上書きする。
  steeringの `treeout` / `histout` アンカーで保存先を渡し、オフライン解析と
  同じプロセッサーで保存する。
- 解析はROOTの同期タイマーから短い区間ごとに行い、その都度TTreeと累積ヒストグラムを
  保存する。データが変わらない待機中は保存を繰り返さない。`SliceMs` は入力・イベント処理の
  区切りであり、ROOTの保存時間やArtemis内部の待ち時間を含む厳密な応答時間上限ではない。

### この一時実装の条件

DAQからの終了通知はないため、Run切り替えの判定は「新Runの存在＋旧Runの静止時間」
による推定。DAQ側の遅延書き込みより長い `settleMs` を設定する。
切り替え時の固定サイズより後の旧Runへの追記は処理しない。
RunNameは収録ごとに一意とし、追記専用のファイルとして扱う。同じパスの置換・
サイズ縮小を検出したら停止する（同一inodeの同サイズ上書きは検出保証なし）。

オンライン入力では既存のオフライン版のような全ファイル事前走査を行わない。
**同一Run内でチップのsample=0時刻が逆行した場合はエラー停止する。**
起動時リセットを含む収録のepoch分離は既存のオフライン版を使う。
監視プロセス再起動後の読み込み位置復元は実装していない。再起動では最新Runを
先頭から再解析し、同名のROOTファイルを上書きする。オフライン解析の結果を
残したい場合や同時実行する場合は、第2引数に別の保存ディレクトリを指定する。

検証：

```sh
ctest --test-dir src/samidare/build --output-on-failure
artemis -l -b -q src/samidare/tests/shift_macro.C
```

`shift` テストは全フレーム分割位置での追記、遅れて現れるボード、EOF待機、
終了時の残データ、オフライン版との波形内容一致、置換・切り詰め検出を確認する。
`shift_macro.C` は2つのRunの切り替え、累積ヒストグラム・TTreeの件数、
待機中の二重計上防止と正常停止を一時ディレクトリの合成データで確認する。
複数キャンバス・入れ子の分割パッドの再描画、操作中のディレクトリ・パッドの維持、
Run切り替え後の表示引き継ぎも確認する。
EOF待機を含む監視なので、実データの書き込み速度での負荷試験は別途必要。
