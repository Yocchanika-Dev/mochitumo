# ドア前のWi-Fi申請端末

## 機材・起動

1. Core2の **Port A** に Grove ケーブルで **M5Stack Unit NFC U216** を接続する。FeliCa対応の学生証を使う。Core2のUSB-Cに5 Vモバイルバッテリーをつなぐ。書き込みとシリアル診断時はMacのUSBにつなぎ替える。
2. Macで既存Backendを起動し、Core2から到達できるHTTPS入口を用意する。Core2とMacを相互通信できるネットワークにつなぎ、NTPへも到達できることを確認する。Backendに端末と試験カードを登録する。HTTPは隔離試験LAN・ダミー認証情報限定で、下記の明示設定が必要。
3. Arduino IDEで `firmware/door_core2/door_core2.ino` を開き、ボードを **M5Core2**（`esp32:esp32:m5stack_core2`）に設定する。ArduinoJson 7.4.3、M5Unified 0.2.17、M5Unit-NFC 0.2.0のほか、M5UnitUnified 0.6.5、M5Utility 0.3.1、M5HAL 0.1.4を用意する。ESP32ボードパッケージは3.3.7。
4. ローカル設定は `DoorConfig.example.h → DoorConfig.h` または `secrets.example.h → secrets.h` のどちらか1つを使う（両方置くとビルドを停止）。main由来のDoorConfig.hはそのまま使える。secrets.hではSSID・パスワード・HTTPSのAPI_URL・DEVICE_ID・DEVICE_KEYと `TERMINAL_CA_CERT_PEM` に信頼済みCA証明書のPEM文字列を設定する。後者はWi-Fi予備接続先も設定可能。端末認証は既存のX-Device-Id・X-Device-Keyを維持。設定ファイル・実IDm・認証情報はGitへ追加しない。
5. USBで書き込んだらMacから外し、モバイルバッテリーで起動する。画面に「学生証をリーダーにかざす」と表示されたらカードを1枚かざす。USBリーダーやMacの入力ブリッジの起動は不要。解錠は貸し手のLINE承認後に別のCore2で行う。

カードを置いたままでも再申請しない。次に使うときはカードを約0.5秒以上離してからかざす。通信失敗時は保存済みの本文を自動再送し、結果未確定の場合は画面の「同じ申請を再送」が使える。Wi-Fi切断中の新規カード提示は受け付けない。復旧後にカードを離してかざし直す。

### mainとPRの統合後の動作

- mainのHTTPS証明書検証・NTP同期を維持。未同期時は新規申請/HTTP送信を行わず、待機だけでは再送回数を消費しない。setInsecureは使わない。
- PRの日本語画面、U216直結、カード保持抑止、Wi-Fi切替、NVS保存、電源断後の同一UUID・本文の手動再送を維持。
- 通信失敗・429・5xxは同じ本文で自動再送（初回+追加2回）。通常の4xx/確定業務エラーは自動再送しない。
- secrets.hの旧HTTP設定は暗黙許可しない。隔離試験LAN・ダミー認証情報でだけ `TERMINAL_ALLOW_INSECURE_HTTP=1` を明示し、BackendもALLOW_INSECURE_NFC_HTTP=trueで起動する。通常は0でHTTPSを使う。
- 旧Macカード入力ブリッジはTERMINAL_USE_CARD_BRIDGEで明示したときだけ有効。ブリッジの平文HTTPも隔離試験限定。通常はU216直結を使う。
- 旧NVSデータのAPI URL/端末IDが新設定と異なる場合は自動送信を止める。未確定申請を照合せずNVSを消去しない。

### ビルドと機材なしの回帰

NFC関連ライブラリの固定リビジョンは[自転車側の依存一覧](../b003_core2/README.md#ビルド書き込み起動)を参照。親ディレクトリをDOOR_NFC_LIBSへ設定する。

```sh
arduino-cli compile --fqbn esp32:esp32:m5stack_core2:DebugLevel=none \
  --library "$DOOR_NFC_LIBS/M5Unit-NFC" --library "$DOOR_NFC_LIBS/M5UnitUnified" \
  --library "$DOOR_NFC_LIBS/M5HAL" --library "$DOOR_NFC_LIBS/M5Utility" \
  --build-path /tmp/door-core2-build firmware/door_core2
```

ArduinoJson 7.4.3のsrcをARDUINOJSON_INCLUDEに指定して、下記を実行する。これらは実通信・実カード・実機の代わりではない。

```sh
c++ -std=c++11 -Wall -Wextra -Werror tests/door_core2_request_test.cpp -o /tmp/door-core2-policy-test
/tmp/door-core2-policy-test
c++ -std=c++11 -Wall -Wextra -Werror tests/door_transport_test.cpp -o /tmp/door-transport-test
/tmp/door-transport-test
c++ -std=c++11 -Wall -Wextra -Werror -I firmware/door_core2 tests/card_presentation_test.cpp -o /tmp/door-card-test
/tmp/door-card-test
c++ -std=c++11 -Wall -Wextra -Werror -I "$ARDUINOJSON_INCLUDE" -I firmware/door_core2 tests/door_core2_screen_test.cpp -o /tmp/door-screen-test
/tmp/door-screen-test
c++ -std=c++11 -Wall -Wextra -Werror -I "$ARDUINOJSON_INCLUDE" -I firmware/door_core2 tests/door_request_merge_test.cpp -o /tmp/door-merge-test
/tmp/door-merge-test
```

## ソフトウェア検証

2026-12-09の競合解消では、mainのHTTPS/CA・NTP・429/5xx再送と、PRのUI/NVS/保持抑止を統合した。隔離環境でBackend 88テスト、Python 7テスト、上記C++回帰5プログラムと設定互換2プログラムが成功。ESP32 core 3.3.7・M5Core2・固定依存でコンパイル成功（約2.54 MB）。この統合版の実機書き込み・実カード・実HTTP/LINEの結合試験は未実施。以降はPR作成者による統合前の確認記録。

M5Core2向けビルドとUSB書き込みが成功。旧ワークスペースの71テスト、共有リポジトリのBackend 88テストが成功。ローカルのHTTP試験で、初回201・同じ本文の再送200、応答喪失後の再送、NVSからの復旧を確認した。追加のC++テストで、起動時から置いたカード、かざし続けたカード、瞬間的な読取抜けによる重複を抑止し、カードを離した後に次の提示を受け付けることを確認した。

## 実カード試験

| 項目 | 確認方法 | 今回の結果 |
|---|---|---|
| 受付・保持 | USBデータ接続を外し、モバイルバッテリーで起動。登録済み試験カードを10秒かざし続け、HTTP 201が1回、画面に「申請を受け付けました」と表示されることを確認。Backend側で申請が1件であることも確認する。 | USB給電試験で受付表示を確認。モバイルバッテリー単独でも初回201・申請1件を確認。 |
| 応答喪失・再送 | 試験用Backend手前で初回の成功応答だけを破棄し、Core2の再送を待つ。同じ `client_request_id` と同一バイト列の本文、HTTP 200、同じ `request_id`、申請1件を確認する。 | モバイルバッテリー単独で初回201、自動再送2回と画面からの再送がすべて200。UUID・本文・申請IDが一致。 |
| 通信失敗表示 | Wi-Fi接続を維持したまま試験用Backendへの通信を遮断してカードをかざす。再送上限後に「通信に失敗しました」を確認。遮断解除後に画面から再送する。 | 自動再送上限と画面からの再送を実機で確認。失敗文言と再送ボタンはC++テストで確認。 |

Backend担当と試験用カード・申請環境を合わせる。記録するのはHTTP結果、本文の一致有無、申請件数、画面表示。実IDm・秘密設定・生ログは共有差分に含めない。

2026-12-09にU216直結・実学生証で試験した。USB給電の試験では初回201の応答を破棄し、自動再送200と「申請を受け付けました」の表示を確認した。

モバイルバッテリー単独の試験では、MacからCore2のUSBを外した。隔離したメモリDBを使い、初回201と自動再送2回の200を端末に返す前に破棄した。画面からの再送には200が返り、4送信の本文はバイト単位で一致し、DBの申請は1件だった。その後、カードを離して再提示した別UUIDの申請は409 `ACTIVE_REQUEST_EXISTS` となり、画面に「進行中の申請があります」と表示された。

試験ファームは一時接続先と試験用NVS領域を使用した。運用時は登録済みの端末認証情報とMac側BackendのURLを `secrets.h` に設定して書き込む。

- [U216公式仕様](https://docs.m5stack.com/en/unit/Unit_NFC)
- [M5Unit-NFC公式ライブラリ](https://github.com/m5stack/M5Unit-NFC)
