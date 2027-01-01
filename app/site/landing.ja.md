# RASTERBLOOM

Rasterbloom は、M-VAVE FM-1 をビデオシンセサイザーにするファームウェアです。映像は USB カメラとしてコンピューターに送られ、ノブと鍵盤と 16 ステップのシーケンサーで演奏します。

2 枚のレイヤーに重ねられる 36 個の映像ソース、残像などのエフェクト、黒鍵のエフェクト、拍に合わせたヒット、LFO、ひとりでに育つパターン、タップテンポ、MIDI クロックへの追従、8 個のシーンがあります。

![演奏中の Rasterbloom。ピンク、水色、紫のリング状の立体が残像を引き、下には HOME ページ、16 ステップ、4 つのノブが並んでいる](../manual/img/screen-playing.png "FM-1 の画面の Rasterbloom")

これはバージョン {{VERSION}} です。保存するのは自分のシーンと設定だけで、ほかのファームウェアが保存したものは読まないので、先にバックアップしてください。インストールは自己責任です。インストーラーで M-VAVE 純正のファームウェアに戻せます。

**光の点滅について:** 一部のエフェクトやヒットは映像を点滅させます。光過敏性てんかんのある人に影響することがあります。

- [ブラウザで試す](../emu/)。FM-1 と同じコードが動くので、FM-1 がなくてもかまいません。
- FM-1 を USB でつなぎ、Chrome か Edge から[インストール](../install/)します。
- [マニュアル](../manual/ja/)では、画面、操作、シーケンサー、シーンを説明しています。
- コマンドラインのインストーラーを使うなら、[{{PKG}} をダウンロード](../firmware/{{PKG}})して、ソースの中で `python3 base/tools/fm1_install.py {{PKG}}` を実行します。
- [ソース](https://github.com/hacha/rasterbloom)は GPL-3.0 です。fm1-base と felucca-bsp の上に作られていて、どちらも Hügelton Instruments の Leo Kuroshita による Felucca に由来します。JPEG エンコーダーと USB カメラは Synthesthetic に由来します。

M-VAVE と FM-1 はそれぞれの所有者の商標です。Rasterbloom は M-VAVE とは関係ありません。
