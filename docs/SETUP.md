# Windows 安裝、接線及操作指南

## A. 電腦端

1. 安裝 Python 3.11（Windows 64 位）：https://www.python.org/downloads/ ，確認 `py -3.11 --version`。
2. 安裝 Ollama：https://ollama.com/download/windows 。開啟終端，執行 `ollama --version`、`ollama pull gemma4:e2b`、`ollama list`。如 Ollama 尚未啟動，執行 `ollama serve`（已啟動勿重複）。
3. 安裝 FFmpeg：https://ffmpeg.org/download.html 。把其 bin 資料夾加入 PATH；重開終端輸入 `ffmpeg -version`。
4. 解壓 GitHub ZIP，雙擊 start-test.bat。首次下載 Python 套件可能需要數分鐘。Ollama 和 Whisper Base 模型需另外網路下載。RTX 5070 可優先嘗試 Ollama GPU；Whisper 若 CUDA/PyTorch 相容性有問題，設定 WHISPER_DEVICE=cpu。
5. 網頁 http://127.0.0.1:5000 。檢查本機測試標籤及離線硬體，輸入中文指令。音訊可透過板子以外的錄音工具準備，僅用於開發測試。

PowerShell 手動安裝/執行：
```powershell
py -3.11 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
$env:DESKPILOT_MODE="test"
$env:DESKPILOT_AUDIO_MODE="auto"
.\.venv\Scripts\python.exe -m uvicorn backend.app:app --host 127.0.0.1 --port 5000
```

可調參數：OLLAMA_URL（預設 http://127.0.0.1:11434）、OLLAMA_MODEL（gemma4:e2b）、DESKPILOT_AUDIO_MODE（auto/direct/whisper）、WHISPER_DEVICE（cpu/cuda）、DESKPILOT_HISTORY（本機 log 路徑）。

## B. AI 驗收

使用真實模型而非 mock：
```powershell
.\.venv\Scripts\python.exe -m backend.probe
.\.venv\Scripts\python.exe -m backend.probe --audio sample.mp4 --mode direct --expect PLAY_MUSIC
.\.venv\Scripts\python.exe -m backend.probe --audio sample.mp4 --mode whisper --expect PLAY_MUSIC
```
sample.mp4 請用自己清楚錄下「唱一首歌給我聽」的音訊檔。比對實際逐字稿及命令，測試多段中文。若 direct API 拒絕、回傳無關文字、辨識效果差，選擇 whisper 模式。auto 只會自動判斷 API/格式錯誤，無法自行判斷轉寫是否正確。

## C. Arduino 與板子（尚未實機確認）

1. 安裝 Arduino IDE。依老師提供的 AmebaPro2 SDK 安裝方式選擇 AMB82-MINI，官方指南：https://ameba-doc-arduino-sdk.readthedocs-hosted.com/en/latest/ameba_pro2/amb82-mini/ 。安裝 ArduinoJson v7，選擇實際 COM port。
2. 先跑教授原始 RecordMP4_Audio_SDcard 範例（不同麥克風需調 AudioSetting preset）。確認 SD 卡能錄到音聲，必要時用相容格式 FAT32 的 microSD，先備份既有內容。再單獨跑教授 Ollama_sendAudio 的音量偵測段或 DeskPilot 的 Serial Monitor 觀察原始值。
3. 用官方 Examples → AmebaAnalog → PWM_BuzzerPlayMelody 確定板子正確 PWM 腳位與 SDK tone/noTone 能運作。**不可將未確認的 Arduino pin number 和板上物理腳位混用。**
4. 蜂鳴器選被動式、支援變頻。確認板子 I/O 電壓、負載電流與元件規格。依官方蜂鳴器接線圖，若低電流且與 GPIO 電壓相容，可用 PWM 訊號和 GND；若是需要較高電流或不同電壓的模組，使用適當驅動級（如電晶體及對應限流/保護）及共同 GND。不要直接將 5V 訊號送入 3.3V I/O。未確認模組類型前不要接線。
5. 麥克風依實際板子配置：MIC_PRESET 0/1 是 analog 8/16 kHz，2/3 是 PDM 8/16 kHz。一般類比音訊前端與數位 PDM 不可互換。依板卡/模組文件確認供電、訊號與接腳；不要把外部麥克風隨意接到 GPIO。若已使用板載麥克風，勿重複外接。
6. 電腦執行 ipconfig 找同 Wi-Fi 的 IPv4。備份/複製 config.h 為 config.local.h（不要提交 Wi-Fi 密碼）。修改 WIFI_SSID、WIFI_PASS、SERVER_HOST、SERVER_PORT、MIC_PRESET、TRIGGER_VOL、BUZZER_PIN。BUZZER_PIN 預設 -1；BUZZER_ACTIVE 預設 false，若是主動式蜂鳴器，改 true 但不能播放旋律，程式會回報錯誤。
7. 開啟 firmware/DeskPilot/DeskPilot.ino 編譯上傳。若 SDK 不相容，先記下錯誤行及版本。Serial Monitor 設 115200。先確認編譯，再逐步測試 Wi-Fi、音量、錄音、傳輸、PWM。
8. 電腦執行 start-hardware.bat（先結束 test server），確認 Windows 防火牆僅允許私人網路 TCP 5000，板子與電腦連同一個區域網路。Ollama 維持 localhost；不要把 11434 公開。
9. 網頁 http://127.0.0.1:5000 顯示硬體連線後，試音量，調 TRIGGER_VOL。說話時開始錄 5 秒；注意起音可能被截斷，展示時先短聲觸發後停頓再說完整指令。選用適當觸發門檻而非最大靈敏度。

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
