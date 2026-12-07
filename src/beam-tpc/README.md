# Beam TPC readout pads

`art::TBeamReadoutPadConditionProcessor` の `Type: 33` は
`samidare_lib.util.padinfo.get_tpc_info(0)` と同じ60パッドを基本単位にする。
20個×3段、配置ピッチ3 mm、正三角形の電極の一辺2.75 mm。
パッド配列の X/Y は物理座標の X/Z に対応する。

各モジュールに対し、IDを保ったまま中心と頂点をX反転し、その後オフセットを加える。
IDはモジュールの指定順に `0..59`, `60..119`, ... と割り当てる。
`ModuleFlipX`、`ModuleOffsetX`、`ModuleOffsetZ` は同じ要素数にする。
オフセットの単位はmm。全体を平行移動するときは各モジュールに同じ量を加える。

上流（Pythonの `marge_padinfos(get_tpc_info(0, False), get_tpc_info(10))`）:

```yaml
Type: 33
OutputName: beam_u_pad
ModuleFlipX: [1, 0]
ModuleOffsetX: [0, 0]
ModuleOffsetZ: [0, 10]
```

下流（Pythonの `get_tpc_info(0)`）:

```yaml
Type: 33
OutputName: beam_d_pad
ModuleFlipX: [0]
ModuleOffsetX: [0]
ModuleOffsetZ: [0]
```

既存のType 32（22パッド）はそのまま利用できる。
`macro/create_pad_hist.C` は新しいファイルから `hPadBeamU` と `hPadBeamD` を作る。
既存ROOTファイルのgeometryは変わらないので、新しい設定で再処理すること。

ビルド・検証は `nix develop` 内で実行する:

```sh
make -C src/beam-tpc
ctest --test-dir src/beam-tpc/build --output-on-failure
```

`tests/python-reference.txt` は `samidare-trip2026` のPython環境で
上記の `get_tpc_info` / `marge_padinfos` を実行した180パッドの参照値。
各行は upstream=0/downstream=1、ID、中心X/Z、3頂点のX/Z。
Pythonの回転定数 `0.0174533` による丸め誤差を考慮し、頂点照合は3e-6 mmを許容する。
