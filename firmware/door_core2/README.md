# ドア側Core2のWi‑Fi貸出申請

ドア前で学生証をかざすとCore2がFeliCa IDmを読み取り、Wi‑Fi経由で既存の [NFC申請API](../../docs/nfc-backend-api.md) に送信します。受付後はLINEを確認します。貸し手の承認以降はBackendと自転車側が処理します。

## 準備と書き込み

1. ドア用Core2にU216をPort Aで接続します。GPIO32がSDA、GPIO33がSCLです。書き込む前に本体ラベルとUSBポートを照合してください。
2. [既存Core2ファームの依存バージョン](../b003_core2/README.md#ビルド書き込み起動) と同じESP32 core 3.3.7、ArduinoJson 7.4.3、M5Unified 0.2.17、M5GFX 0.2.24、NFC関連ライブラリを用意します。
3. `cp firmware/door_core2/DoorConfig.example.h firmware/door_core2/DoorConfig.h` を実行します。Wi‑Fi設定、HTTPSの `/api/requests` 完全URL、Backendで有効化したドア端末IDとキー、およびサーバー証明書を検証する信頼済みCAのPEMを記入します。設定ファイルはGit対象外です。Wi‑FiからNTPとBackendへ到達できることを確認してください。
4. 指定リビジョンのNFC関連ライブラリ4つを置いた親フォルダを `DOOR_NFC_LIBS` に設定し、下記でビルドします。照合済みのドア用ポートを `DOOR_CORE2_PORT` に指定して書き込みます。

```sh
arduino-cli compile --fqbn esp32:esp32:m5stack_core2:DebugLevel=none \
  --library "$DOOR_NFC_LIBS/M5Unit-NFC" --library "$DOOR_NFC_LIBS/M5UnitUnified" \
  --library "$DOOR_NFC_LIBS/M5HAL" --library "$DOOR_NFC_LIBS/M5Utility" \
  --build-path /tmp/door-core2-build firmware/door_core2
arduino-cli upload --fqbn esp32:esp32:m5stack_core2 \
  --input-dir /tmp/door-core2-build --port "$DOOR_CORE2_PORT" firmware/door_core2
```

## 確認

- LCDに `Tap your student card.` が出たら登録済み試験カードを1回かざします。HTTP 201、申請1件、LINE募集1件と、LCDの `Request accepted. Check LINE.` を確認します。カードを保持したまま送信が増えないことを確認します。次の利用者はカードを外して約1秒空けてからかざします。連続7回の読取なしを離脱とみなすため、持続的な読取障害は実機で確認してください。
- 隔離環境で、Backendが受付した最初の応答を破棄します。次の試行で同じUUID・本文を再送し、HTTP 200で同じ申請が返って募集が増えないことを確認します。通信失敗、429、5xxは最大3試行で打ち切ります。保留中のデータはRAMに保持するため電源断後には再開しません。受付が不明な場合はLINEを確認してください。
- 未登録カードや無効な端末、既存の未完了申請、信頼できないCAを試し、受付成功を表示しないことを確認します。既存申請ではLINE確認を案内します。端末キーとIDmは画面やログに出力しません。
- LANとNTPが停止している間にカードをかざし、受付表示が出ないことを確認します。復旧後に再び待受になることを確認します。

機材なしのテストはリポジトリルートで実行します。

```sh
c++ -std=c++11 -Wall -Wextra -Werror tests/door_core2_request_test.cpp \
  -o /tmp/door-core2-request-test
/tmp/door-core2-request-test
```
