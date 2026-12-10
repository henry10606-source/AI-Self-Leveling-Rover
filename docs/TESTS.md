# 測試紀錄

2026-12-10 · Windows 11，Python 3.11.5（64 位元），FastAPI 0.166.0，Ollama 0.40.21，FFmpeg 9.1，RTX 5070／NVIDIA 617.14。

## 自動化整合測試（11 項）
執行 `python -m unittest discover -s tests -v`，11 項通過；另執行 `node --check app.js`、`python -m compileall -q backend`。注入 MockAI 預期模型回覆，驗證 API、命令分流、狀態、schema 與 WebSocket。**不能據此聲稱模型準確率或實機通過。**

| 情境 | 預期 | 本次軟體結果 |
|---|---|---|
| 唱一首歌給我聽 | PLAY_MUSIC | 通過（mock） |
| 我想聽點音樂 | PLAY_MUSIC | 通過（mock） |
| 停止播放 | STOP_MUSIC | 通過（mock） |
| 幫我開燈 | LIGHT_ON | 通過（mock） |
| 燈光調整成 50% | SET_BRIGHTNESS 50 | 通過（mock） |
| 開始 25 分鐘番茄鐘 | START_POMODORO 1500 | 通過（mock） |
| 無法辨識的指令 | UNKNOWN | 通過（mock） |
| 硬體斷線 | 8 秒後離線、無假成功 | 通過（模擬心跳逾時） |
| AI 模型無法連線 | 顯示錯誤，不執行 | 通過（注入例外） |
| 音訊傳輸失敗 | 400/413 且錯誤紀錄 | 通過（無效/過大音訊） |
| 無硬體播放 | 不宣稱真實播放 | 通過 |
| 硬體回報 | 佇列不等於播放；實體回報確認 | 通過（合成 API 回報） |
| 無效 JSON 指令 | 422/拒絕 | 通過 |
| WebSocket、靜態資產 | 快照/200 | 通過 |
| 停止佇列優先 | 取消未送 PLAY | 通過 |

## 真實模型及本機 HTTP 驗收

`python -m backend.probe` 在本機跑過 13 個文字案例，涵蓋全部十種意圖。Gemma 透過 Ollama 原生 JSON Schema 輸出，FastAPI 另用 Pydantic 驗證。Ollama 顯示 `100% GPU`（Vulkan）。暖機後 310–468 ms；初次載入與首次推論合計曾量到 71,425 ms。

| 輸入 | 實際輸出 | ms |
|---|---|---:|
| 唱一首歌給我聽 | PLAY_MUSIC | 390 |
| 我想聽點音樂 | PLAY_MUSIC | 324 |
| 停止播放 | STOP_MUSIC | 330 |
| 幫我開燈 | LIGHT_ON | 333 |
| 燈光調整成 50% | SET_BRIGHTNESS 50 | 361 |
| 開始 25 分鐘番茄鐘 | START_POMODORO 1500 | 370 |
| 量子力學的拉格朗日量是什麼 | UNKNOWN | 310 |
| 把燈熄掉，可以休息了 | LIGHT_OFF | 322 |
| 提醒我兩分半後休息 | START_TIMER 150 | 374 |
| 不用再倒數了 | STOP_TIMER | 325 |
| 桌面現在溫度和濕度是多少 | QUERY_ENVIRONMENT | 352 |
| 一邊幫我開燈，一邊放音樂 | UNKNOWN | 380 |
| 這一輪專注九分鐘，開個番茄鐘 | START_POMODORO 540 | 468 |

音訊使用 Piper Huayan 產生的合成中文語音。直接 API 為 `/v1/audio/transcriptions`，音訊處理時間包含轉寫，總時間另包含 Gemma 的意圖分類。

| 路徑 | 實際結果 | 時間 |
|---|---|---:|
| MP4 原檔 → Ollama | HTTP 400，拒絕容器 | 292 ms |
| WAV 原檔 → Ollama → Gemma | 「燈光調整成50%」→ SET_BRIGHTNESS 50 | 5,204 ms（首次音訊） |
| MP4 → FFmpeg → WAV → Gemma | 「燈光調整成50%」→ SET_BRIGHTNESS 50 | 1,341 ms |
| MP4 → FFmpeg → WAV → Gemma | 「我想听点音乐」→ PLAY_MUSIC | 872 ms |
| MP4 → FFmpeg → WAV → Gemma | 「開始25分鐘番茄鐘」→ START_POMODORO 1500 | 928 ms |
| MP4 → Whisper Base → Gemma | 「燈光調整成50%」→ SET_BRIGHTNESS 50 | 26,861 ms（獨立 Python 程序冷啟動） |
| MP4 → Whisper Base → Gemma | 「我想听点音乐」→ PLAY_MUSIC | 21,596 ms（獨立 Python 程序冷啟動） |
| MP4 → Whisper Base → Gemma | 「开始25分钟,翻起重」→ START_TIMER 1500，與番茄鐘預期不符 | 20,662 ms（獨立 Python 程序冷啟動） |

PyTorch 2.9.1+cu128 已在 RTX 5070（CUDA capability 12.0）執行 CUDA 張量及 Whisper Base。Whisper Base 同一程序內的三段 CPU 轉寫耗時 935／500／527 ms，CUDA 首段 14,879 ms、後兩段 135／171 ms。

實際啟動 FastAPI 後，文字及 WAV／MP4 音訊上傳均將虛擬桌燈設為 50%（397／785／728 ms）。WebSocket 回傳狀態，事件寫入本機歷史。無效指令回 422，無效容器回 400，建立真實 HTTP 連線後提早切斷的上傳亦留下錯誤。Ollama API 未啟動時，實際測得本機連線拒絕、前端可取得推論錯誤，虛擬裝置維持原狀。未取得板子心跳時，硬體保持離線，沒有音量或蜂鳴器成功狀態。

另用 3.49 秒真人 AAC 錄音驗收「燈光調整成百分之五十」。本機 FFmpeg 轉成 WAV、MP4 後，兩次透過 FastAPI 都回 HTTP 202，WebSocket 都收到 `SET_BRIGHTNESS 50` 與虛擬亮度 50%，分別耗時 1,226／680 ms。Whisper Base 在另一個 CUDA 程序轉寫同一段音訊為「燈光調整成50%」，再交給 Gemma，結果同樣為 `SET_BRIGHTNESS 50`，冷啟動總計 20,711 ms。原始錄音與轉檔保留在本機。

## 靜態展示

以 Node 執行原本網頁的十個靜態按鈕事件，全部符合預期，硬體始終離線。GitHub Pages 回 HTTP 200。

## AMB82-MINI 實機／韌體

| 測試 | 目前結果 |
|---|---|
| USB／CH340 | Windows 安裝驅動後列為 COM3 |
| Arduino CLI 1.6.0、Arduino IDE 2.3.11、ArduinoJson 7.4.3 | 已下載或安裝於本機開發環境 |
| AmebaPro2 4.1.0 與 4.1.1-build20260813 | 兩版的 Windows 前置工具在目前終端皆出現 `Illegal System DLL Relocation`，未進入草稿編譯。4.1.0 標頭也缺少 `Audio::micLevel()`，預覽版標頭含此 API |
| 電腦上傳真人語音 | WAV、MP4 與 Whisper 備援皆通過 |
| Windows 桌面上的 Arduino CLI，AmebaPro2 4.1.1-build20261207 | 教授的錄音範例在 V1／V2 都產生映像，分別為 4,788,224／4,763,648 位元組。修正 ArduinoJson 的 `detail` 名稱衝突後，DeskPilot 的 V1 Wi-Fi 版和 V2 編譯均通過 |
| 韌體燒錄 | V1 DeskPilot Wi-Fi 版在 COM3 上傳成功 |
| 板載麥克風、錄音與 Wi-Fi 上傳 | 16 kHz 並以板端音量觸發，microSD AAC／MP4 自動上傳，本機 AI 控制虛擬桌燈通過 |
| 實體喇叭播放及停止 | AMB82-MINI V1 實機通過，使用既有擴大器與喇叭 |
| 播放期間防自觸發 | 本次播放至停止之間未出現新的語音事件。長時間與完整播畢仍待驗證 |
| 實際 Wi-Fi 斷線重連 | 待驗證 |

### Windows 本機 Wi-Fi 實機驗收

- 16 kHz 診斷版本在 microSD 產生 15.296 秒的單聲道 AAC／MP4。用板上的 USB Mass Storage 模式讀出檔案後，使用者確認說的是 15%。單次語句送入本機 API，Gemma 辨識 `SET_BRIGHTNESS 15`，虛擬桌燈實際更新為 15%（668 ms）。
- 在 COM3 成功燒錄 DeskPilot V1 Wi-Fi 版本，使用板載類比麥克風、16 kHz 與 microSD。板子加入區網並回報實際心跳，網頁由離線切到監聽中。
- 2026-12-10 22:19（臺灣時間），使用者在板子前說「喂，幫我開燈」。板子音量觸發錄音，透過 Wi-Fi POST MP4 到本機 FastAPI（HTTP 202）。Gemma 轉寫為「喂,幫我開燈。」，回傳 `LIGHT_ON`（10,898 ms），虛擬桌燈由關閉切換為開啟，板子隨後恢復監聽。
- 2026-12-10，喇叭整合版以 AmebaPro2 4.1.1-build20261207 編譯 AMB82-MINI V1，透過 CH340 燒錄成功。RESET 後恢復 Wi-Fi 心跳。現場說「我想聽點音樂」，Gemma 回傳 `PLAY_MUSIC`（9,461 ms）。板子在指令入列後約 454 ms 回報 `playing`，現場聽到〈小星星〉。播放途中按網頁「停止蜂鳴器」，板子在停止指令入列後約 486 ms 回報 `stopped`，現場確認聲音停止。
- 喇叭測試使用板載音訊輸出。被動式 PWM 蜂鳴器及主動切斷 Wi-Fi 的斷線重連測試待驗證。
使用 `python -m backend.probe` 取得真實模型結果，再依 SETUP 操作板子。記下完整實際逐字稿、預期/實際指令、推論 ms、硬體執行結果及錯誤；不要預填成功。
