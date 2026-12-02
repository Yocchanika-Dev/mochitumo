# B003 Core2とSG90の単体試験

`Core2 + U216 + SG90` をMacのBackendへ直接USB接続する。BackendはUSB v1を使用し、試験DBのB003に `device_id=BIKE03`、`relay_id=RELAY01` を登録する。Backendコードの変更は不要。Backendの `SERIAL_PORT` はこのCore2の実ポートに切り替える。同じ試験のモックを止めてから接続する。

**錠から外した位置制御型SG90専用。** `unlock_success`／`lock_success` は、対応するPWMを出して設定時間経過したことを表す試験結果。実際のサーボ位置・錠の状態は検知しない。物理成功の証明には使わない。

## 配線

| 用途 | 接続 |
| --- | --- |
| U216 | M5Stack NFC Universal Unit、ST25R3916-AQWT、I²C 0x50。Core2の赤いPort AにGroveケーブルで接続。黄 SDA=GPIO32、白 SCL=GPIO33、赤 5V、黒 GND |
| SG90制御 | Core2のM-Bus GPIO26（ピン10）からPWM信号へ。実機のピン表とサーボのピン表示を照合する。GPIO・角度・待機・パルス幅は `BenchConfig.h` |
| SG90電源 | SG90は別電源。TowerProの位置制御型SG90は公称4.8V。使用個体の電圧・ピーク電流に対応する安定化電源を使い、SG90電源のGNDとCore2 GNDを共通化。SG90の電源線をCore2のGPIOや5V出力につながない。3.3V制御信号の適合も個体仕様で確認する |
| Mac | データ通信対応USBケーブルでCore2に接続。115200 baud、8N1、フロー制御なし |

[U216メーカー仕様](https://docs.m5stack.com/en/unit/Unit_NFC)・[Core2ピン表](https://docs.m5stack.com/en/core/Core2)・[Core2 v1.1ピン表](https://docs.m5stack.com/en/core/Core2_v1.1)・[SG90メーカー仕様](https://towerpro.com.tw/product/sg90-analog/)

## ビルド・書き込み・起動

1. **書き込み前にCore2本体ラベルと購入品番を照合し、M5Stackの該当リビジョンのピン表を確認する。** 申請用Core2への上書きを避ける。Macでポートの抜き差しを照合し、Arduino IDEのシリアルモニターとBackendを閉じる。
2. Arduino ESP32 core 3.3.7、ArduinoJson 7.4.3、M5Unified 0.2.17、M5GFX 0.2.24を用意する。NFC関連は下表の公式リポジトリを指定リビジョンに固定する。IDEではM5Stack-Core2、Core Debug LevelはNone。CLIでビルドし、実機型番とポートを確認できた場合だけアップロードする。NVSを消去するオプションは使わない。

   書き込み前に `B003_PORT` に照合済みのポート名を設定する。

   ```sh
   arduino-cli compile --fqbn esp32:esp32:m5stack_core2:DebugLevel=none \
     --build-path /tmp/b003-core2-build firmware/b003_core2
   arduino-cli upload --fqbn esp32:esp32:m5stack_core2 \
     --input-dir /tmp/b003-core2-build --port "$B003_PORT" firmware/b003_core2
   ```

3. LCDの `B003 ready. Remove card, press A` を確認し、Backendの隔離環境を `SERIAL_MODE=usb`、`SERIAL_PORT=<Core2実ポート>`、`SERIAL_BAUD_RATE=115200`、`SERIAL_RELAY_ID=RELAY01` で起動する。アプリのUSB出力はUTF-8 JSON Lines。ESP32 ROMの起動出力が出る場合、最初の改行までの非JSONはBackendが破棄する。運用診断はLCDに表示し、rawフレームと実カードIDmをログに残さない。

| ライブラリ | ビルドに使用したリビジョン |
| --- | --- |
| [M5Unit-NFC 0.2.0](https://github.com/m5stack/M5Unit-NFC) | `733f4b76339767ec60a6283d919eb9c757e77b19` |
| [M5UnitUnified 0.6.5](https://github.com/m5stack/M5UnitUnified) | `e4a76019f83702320101b5989cee9d1600a35b3b` |
| [M5Utility 0.3.1](https://github.com/m5stack/M5Utility) | `336195d0f9466332552b337b94cab72f83c8d2ca` |
| [M5HAL 0.1.4](https://github.com/m5stack/M5HAL) | `e3a84320f21bb48062f8101301020e946182a71d` |

CLIではArduinoのライブラリディレクトリに配置するか、各チェックアウトを `--library <パス>` で明示する。旧ライブラリが重複した場合は選択されたパスをコンパイル出力で確認する。

## 確認手順

- カードを外してCore2画面下のAを押し、学生証を1枚だけ提示する。IDmを画面・ログに出さずBackend受付を確認する。カードを置いたまま、または一時的な読取エラーを挟んでも新規操作が増えないことを確認する。NFCライブラリは読取不能とカード不在を区別できないため、次の受付は返信完了後にカードを外してAを押す。返信待ち中にAを押すと再受付手順が画面に表示される。対応する `card_tap_result` を省略し、同じUUIDで最大3回送ることも確認する。タッチフレームはRAM内のみ保持する。
- 隔離試験の承認済み申請で、Backendの解錠命令と返却後の施錠命令が `ack` → `result` になること、SG90単体が仮設定の90°・0°へ動くことを確認する。宛先違い・タッチ受付返信では駆動しないことも確認する。
- 同一命令を再送し、さらにCore2再起動後に再送して、同じ結果を返すことと再駆動ゼロを確認する。別の試験命令でACK直後に電源を切り、PWM完了が未記録なら再送時に操作別の失敗・再駆動ゼロを確認する。保存領域が満杯などで書込に失敗したら新規駆動を停止する。読み出せる保存済み結果は再送する。再配信の可能性がある間はNVSを消去しない。
- 機材なしの既存モックは従来どおり利用できる。実機ファーム・申請端末は独立している。

## 試験状況

- ESP32 Arduino core 3.3.7、`esp32:esp32:m5stack_core2:DebugLevel=none` でコンパイル成功。
- 既存のPythonモック試験5件成功。
- 実機Core2の型番は未確認。書き込み、学生証読取・カード保持判定、実USB、SG90駆動、フラッシュへの保存と電断復旧は未実施。
