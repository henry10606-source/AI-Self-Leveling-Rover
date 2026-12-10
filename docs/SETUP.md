# Windows 安裝、接線及操作指南

## A. 電腦端

1. 安裝 Python 3.11（Windows 64 位）：https://www.python.org/downloads/ ，確認 `py -3.11 --version`。
2. 安裝 Ollama：https://ollama.com/download/windows 。開啟終端，執行 `ollama --version`、`ollama pull gemma4:e2b`、`ollama list`。如 Ollama 尚未啟動，執行 `ollama serve`（已啟動勿重複）。
3. 安裝 FFmpeg：https://ffmpeg.org/download.html 。把其 bin 資料夾加入 PATH；重開終端輸入 `ffmpeg -version`。
4. 解壓 GitHub ZIP，雙擊 `start-test.bat`。首次下載 Python 套件可能需要數分鐘。Ollama 和 Whisper Base 模型另行下載。RTX 5070 可用 CUDA 版 PyTorch；本專題實測 Windows/Python 3.11 搭配 PyTorch 2.9.1+cu128。若先以 CPU 展示，設定 `WHISPER_DEVICE=cpu`。
5. 網頁 http://127.0.0.1:5000 。檢查本機測試標籤及離線硬體，輸入中文指令。音訊可透過板子以外的錄音工具準備，僅用於開發測試。

PowerShell 手動安裝/執行：
```powershell
py -3.11 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
$env:DESKPILOT_MODE="test"
$env:DESKPILOT_AUDIO_MODE="auto"
.\.venv\Scripts\python.exe -m uvicorn backend.app:app --host 127.0.0.1 --port 5000
```

RTX 5070 的 CUDA 版 PyTorch 可在已建立的虛擬環境中安裝並驗證：

```powershell
.\.venv\Scripts\python.exe -m pip install "torch==2.9.1+cu128" --index-url https://download.pytorch.org/whl/cu128
.\.venv\Scripts\python.exe -c "import torch; print(torch.__version__, torch.cuda.get_device_name()); print(torch.ones(1, device='cuda'))"
```

可調參數包括 `OLLAMA_URL`（預設 `http://127.0.0.1:11434`）、`OLLAMA_MODEL`（`gemma4:e2b`）、`DESKPILOT_AUDIO_MODE`（`auto` / `direct` / `whisper`）、`WHISPER_DEVICE`（`cpu` / `cuda`）、`WHISPER_MODEL_DIR`（自訂模型快取目錄）和 `DESKPILOT_HISTORY`（本機紀錄路徑）。Ollama 可用 `ollama ps` 檢查模型載入後的 CPU/GPU 分配。

## B. AI 驗收

使用真實模型而非 mock：
```powershell
.\.venv\Scripts\python.exe -m backend.probe
.\.venv\Scripts\python.exe -m backend.probe --audio sample.wav --audio-only --native-container --expect PLAY_MUSIC
.\.venv\Scripts\python.exe -m backend.probe --audio sample.mp4 --audio-only --native-container --expect PLAY_MUSIC
.\.venv\Scripts\python.exe -m backend.probe --audio sample.mp4 --audio-only --mode direct --expect PLAY_MUSIC
.\.venv\Scripts\python.exe -m backend.probe --audio sample.mp4 --audio-only --mode whisper --expect PLAY_MUSIC
```
使用自己清楚錄下的「唱一首歌給我聽」音訊，比對實際逐字稿及命令。第一個指令驗收全部十種意圖。`--native-container` 直接傳原始容器，供檢查 Ollama API。`direct` 會先將 MP4 轉成 WAV，再呼叫 Ollama 的 `/v1/audio/transcriptions`。`auto` 在直接轉寫出錯時改走 Whisper。若直接轉寫的中文品質不佳，可以用 `whisper` 強制使用 Whisper Base。判斷轉寫品質仍需核對原音。

## C. Arduino 與板子

1. 安裝 Arduino IDE 2.x 和 ArduinoJson v7，依 [Realtek 官方指南](https://ameba-doc-arduino-sdk.readthedocs-hosted.com/en/latest/ameba_pro2/amb82-mini/Getting_Started/Getting%20Started%20with%20Ameba.html) 選擇板卡。AmebaPro2 4.1.1-build20261207 的 CLI 目標為 `realtek:AmebaPro2:Ameba_AMB82-MINI-V1` 或 `realtek:AmebaPro2:Ameba_AMB82-MINI-V2`，舊版 SDK 使用 `realtek:AmebaPro2:Ameba_AMB82-MINI`。DeskPilot 與教授的音量觸發範例需要含 `Audio::micLevel()` 的 SDK。穩定版 4.1.0 的標頭缺少這個 API，可從 [官方預覽索引](https://raw.githubusercontent.com/Ameba-AIoT/ameba-arduino-pro2/dev/Arduino_package/package_realtek_amebapro2_early_index.json) 安裝相容版本。Windows 上建議把 SDK、草稿與暫存建構目錄放在短路徑。先接 `CH340` USB 孔並確認實際序列埠。若顯示 USB Serial／Code 28，安裝 [WCH 的 CH341SER 驅動](https://github.com/WCH-IC/download/releases)。
2. 先跑教授原始 RecordMP4_Audio_SDcard 範例（不同麥克風需調 AudioSetting preset）。確認 SD 卡能錄到音聲，必要時用相容格式 FAT32 的 microSD，先備份既有內容。再單獨跑教授 Ollama_sendAudio 的音量偵測段或 DeskPilot 的 Serial Monitor 觀察原始值。
3. 用官方 Examples → AmebaAnalog → PWM_BuzzerPlayMelody 確定板子正確 PWM 腳位與 SDK tone/noTone 能運作。**不可將未確認的 Arduino pin number 和板上物理腳位混用。**
4. 蜂鳴器選被動式、支援變頻。確認板子 I/O 電壓、負載電流與元件規格。依官方蜂鳴器接線圖，若低電流且與 GPIO 電壓相容，可用 PWM 訊號和 GND；若是需要較高電流或不同電壓的模組，使用適當驅動級（如電晶體及對應限流/保護）及共同 GND。不要直接將 5V 訊號送入 3.3V I/O。未確認模組類型前不要接線。
5. 麥克風依實際板子配置：MIC_PRESET 0/1 是 analog 8/16 kHz，2/3 是 PDM 8/16 kHz。一般類比音訊前端與數位 PDM 不可互換。依板卡/模組文件確認供電、訊號與接腳；不要把外部麥克風隨意接到 GPIO。若已使用板載麥克風，勿重複外接。
6. 電腦執行 `ipconfig` 找到與板子同區網的 IPv4。在 `firmware/DeskPilot/config.local.h` 填入下方設定。此檔已由 Git 忽略。尚未確認 PWM 腳位時保留 `BUZZER_PIN -1`；若只拿到主動式蜂鳴器，韌體會回報無法播放旋律。
7. 在 Arduino IDE 開啟 `firmware/DeskPilot/DeskPilot.ino`，選擇 AMB82-MINI 和實際 COM，先按「驗證」。如需保留板上既有程式，先備妥原專案或可重新燒錄的映像。要上傳時關閉序列監視器，按住板上 `UART_DOWNLOAD`，按一下並放開 `RESET`，再放開 `UART_DOWNLOAD`，然後按 IDE「上傳」。保持 Erase Flash 為 Disable。上傳成功後按 `RESET` 正常開機，序列監視器設 115200。先觀察 Wi-Fi，再驗證音量、錄音、上傳與 PWM。
8. 電腦執行 start-hardware.bat（先結束 test server），確認 Windows 防火牆僅允許私人網路 TCP 5000，板子與電腦連同一個區域網路。Ollama 維持 localhost；不要把 11434 公開。
9. 網頁 http://127.0.0.1:5000 顯示硬體連線後，試音量，調 TRIGGER_VOL。說話時開始錄 5 秒；注意起音可能被截斷，展示時先短聲觸發後停頓再說完整指令。選用適當觸發門檻而非最大靈敏度。

```cpp
#pragma once
#define WIFI_SSID "YOUR_2.4GHz_SSID"
#define WIFI_PASS "YOUR_WIFI_PASSWORD"
#define SERVER_HOST "YOUR_PC_LAN_IPV4"
#define SERVER_PORT 5000
#define MIC_PRESET 0
#define TRIGGER_VOL 7000
#define RECORD_SECONDS 5
#define BUZZER_PIN -1
#define BUZZER_ACTIVE false
#define BUZZER_ACTIVE_HIGH true
// 已確認板載音訊輸出接至外接擴大器時，設為 1。
#define USE_BOARD_SPEAKER 0
```

裸喇叭與外接擴大器須個別按元件文件確認供電、訊號及阻抗，勿依蜂鳴器接法接到 GPIO。實機順序為教授的錄音範例、麥克風門檻、SD 上的 AAC/MP4 回放、獨立 PWM、Wi-Fi 心跳、音訊上傳、指令回傳、播放／停止回報。原有接線若占用腳位，先記錄接線與元件型號再選輸出。

### 使用板載音訊輸出與喇叭

1. 對照 [教授的 AMB82-MINI＋PAM8403 組裝照片](https://github.com/rkuo2000/EdgeAI-AmebaPro2/blob/main/assets/AMB82-mini_PAM8403.jpg) 和 [Realtek 音訊輸出圖](https://ameba-doc-arduino-sdk.readthedocs-hosted.com/en/latest/ameba_pro2/amb82-mini/Example_Guides/Multimedia/Play%20MP3%20with%20SD%20card.html)，辨識板上音訊輸出、擴大板的訊號輸入與喇叭輸出。已有課堂驗證過的接線可原樣沿用。新接線前先斷電，按實際元件資料確認供電極性、電流容量與喇叭阻抗。把板端音訊輸出和訊號地接到擴大器輸入，喇叭接同一聲道的 `OUT+`、`OUT-`，避免把 `OUT-` 當成訊號地。
2. 用 [教授的 SDCardPlayMP3 範例](https://github.com/rkuo2000/EdgeAI-AmebaPro2/blob/main/Arduino/AMB82-mini/SDCardPlayMP3/SDCardPlayMP3.ino) 以低音量播放短音檔，確認出聲。DeskPilot 的〈小星星〉由韌體產生，microSD 繼續用於語音錄製。
3. 在 `config.local.h` 設定 `USE_BOARD_SPEAKER 1`，選擇實際板卡與 CH340 對應的 COM 埠，依上方步驟編譯及燒錄。播放時暫停麥克風偵測，網頁上原有的「停止蜂鳴器」按鈕會向同一台板子送出 `STOP_MUSIC`。

## D. 展示及排錯
- 說「唱一首歌給我聽」或「我想聽點音樂」，待 AI 輸出 PLAY_MUSIC 後觀察播放回報。要停止請使用網頁停止按鈕或文字輸入「停止播放」。播放時麥克風監聽關閉；本版不支援播放時板載麥克風辨識停止命令。
- 音量無變化：檢查麥克風配置、preset、Serial。
- SD 失敗：先測教授純音訊範例，確認 SD 卡、檔案及 AAC/MP4 pipeline。
- AI 不通：檢查 Ollama 服務/model 名稱、使用 probe；失敗不執行。
- HTTP 失敗：確認電腦 IPv4、5000、防火牆及同網段。錄音失敗或上傳失敗會留檔並回報錯誤（網路斷線期間只能待恢復回報）；定期清理 SD 失敗錄音。
- 蜂鳴器無聲：確認被動式、PWM 腳、供電與官方 tone 範例。完成回報只代表 MCU 執行 PWM 序列，不是獨立的聲學驗證。
- GitHub Pages 不會連接本機伺服器，請開本機網頁作正式展示。

## E. 開發測試
```powershell
.\.venv\Scripts\python.exe -m unittest discover -s tests -v
```
