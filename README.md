# DeskPilot AIoT 智慧桌面助理

國立臺灣海洋大學｜人工智慧與物聯網裝置設計期末專題

**實體：AMB82-MINI 麥克風 + 被動式蜂鳴器。AI：電腦端 Gemma 4 E2B / Ollama，必要時 Whisper Base。**

- [GitHub Pages 靜態展示](https://henry10606-source.github.io/AI-Self-Leveling-Rover/)
- [完整專題提案](PROPOSAL.md) · [系統架構](docs/ARCHITECTURE.md) · [測試紀錄](docs/TESTS.md)
- [安裝與硬體操作教學](docs/SETUP.md)

## 三種模式

| 模式 | 位置 | AI | 實體硬體 |
|---|---|---|---|
| 靜態展示 | GitHub Pages 或本機 index.html | 預設測試事件，非 AI | 永遠離線 |
| 本機測試 | start-test.bat | 真實 Ollama、錄音檔測試 | 不接板子；不宣稱播放 |
| 正式硬體 | start-hardware.bat | 真實模型 | 心跳、音量、錄音、傳輸及播放由板子回報 |

## 快速開始（Windows）

1. 安裝 Python 3.11、Ollama、FFmpeg（確認 PATH 能執行 ffmpeg）。
2. 在終端機執行 `ollama pull gemma4:e2b`。Ollama 必須執行於本機 11434 port。
3. 下載 Repository ZIP、解壓縮，執行 `start-test.bat`；第一次會安裝套件。
4. 開啟 http://127.0.0.1:5000 ，輸入「唱一首歌給我聽」等中文指令；可上傳 MP4/WAV（≤1 MiB）。
5. 正式硬體請先閱讀 [SETUP](docs/SETUP.md) 再燒錄。GPIO 預設未設定，不能假定可直接接腳。

預設 `auto` 先使用 Ollama 語音轉文字 API，MP4 會由 FFmpeg 轉成 WAV，失敗時使用 Whisper Base。可在 PowerShell 設定 `$env:DESKPILOT_AUDIO_MODE="whisper"` 強制使用 Whisper。Whisper Base 初次啟動會下載模型，可使用 GPU 或 CPU。請以錄音核對中文轉寫品質。

## 主要檔案

- `firmware/DeskPilot/DeskPilot.ino`：錄音、上傳、狀態與非阻塞旋律。
- `firmware/DeskPilot/config.h`：Wi-Fi、伺服器、麥克風、GPIO、蜂鳴器型態。
- `backend/ai.py`：Gemma 語音/文字 API、Whisper 備援、嚴格 JSON 指令驗證。
- `backend/app.py`：FastAPI、心跳/佇列、WebSocket、歷史紀錄、虛擬助理。
- `index.html` / `style.css` / `app.js`：共用本機監測與靜態展示介面。
- `backend/probe.py`：真正模型驗收工具。
- `tests/test_deskpilot.py`：軟體整合測試（注入 mock AI，不代表辨識準確率）。
- `archive/rover/`：舊專題提案及頁面，保留原始版本。

## 參考原始碼（教授提供）

- [EdgeAI-AmebaPro2](https://github.com/rkuo2000/EdgeAI-AmebaPro2)
  - Ollama_sendAudio.ino：音量觸發、Audio/AAC/MP4、SD 掛載與 HTTP 寫入。
  - RecordMP4_Audio_SDcard.ino：純音訊錄製。
  - AmebaPro2_Whisper_LLM_server.py：FastAPI 接音訊、Whisper 及 LLM 管線。
- [AI-exercise](https://github.com/rkuo2000/AI-exercise)
  - ollama_audio.py、ollama_chat.py、asr_whisper.py：模型介接。
  - Gemma4-E2B_SFT_Audio.ipynb：德文 ASR 微調教學，非本專題必要訓練。
  - Ollama.md：Ollama 安裝、模型管理。
- [Ameba PWM 蜂鳴器範例](https://ameba-doc-arduino-sdk.readthedocs-hosted.com/en/latest/ameba_pro2/amb82-mini/Example_Guides/PWM/Buzzer%20Play%20Melody.html)：tone/noTone API。
- [Ollama API compatibility](https://docs.ollama.com/api/openai-compatibility)

已參考並沿用上述 API 與管線；新增 DeskPilot 自有分流/執行邏輯，未複製教授的網路密碼及 API key。蜂鳴器播放公共領域旋律「小星星」。

## 限制及驗證狀態

- Windows 本機已驗證 Gemma 4 E2B 的 13 個中文文字案例，以及合成語音的 WAV 和 MP4 上傳。Whisper Base 已驗證 CPU 和 RTX 5070，轉寫表現依語句而異。詳細數據見 [測試紀錄](docs/TESTS.md)。
- AMB82-MINI 已辨識為 CH340 序列裝置。DeskPilot 已用 AmebaPro2 4.1.1-build20261207 通過 V2 編譯，燒錄與板上音訊流程待實機驗收。
- 本機服務設計為單板、單一使用者、信任的區域網路。不要開放網際網路連線。沒有音訊或感測資料上傳至雲端的必要。
- 音量是板子 micLevel() 原始值，不是校準 dB；進度顯示 PWM 程式回報，不代表有獨立聲音感測驗證。
- 播放時停用麥克風監聽，防止自觸發；停止播放由網頁按鈕或電腦端文字指令完成。若要播放時仍能用板子語音停止，需另外實測回音消除或實作按鍵，不宣稱現階段支援。
- 歷史記錄保存在本機 data/history.jsonl；含辨識文字。不要散布敏感語音記錄。
