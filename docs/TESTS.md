# 測試紀錄

2026-12-10 · 開發環境 Python 3.12 / FastAPI 0.141.1；未安裝 Ollama、Whisper 及 AMB82 Arduino 工具鏈。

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

## 實測驗收待完成（請在實際電腦及板子填寫）
| 測試 | 結果 |
|---|---|
| Ollama gemma4:e2b 真實文字推論與時間 | 未執行 |
| direct MP4 / WAV input_audio | 未執行 |
| 中文 Whisper Base 辨識與 Gemma 分類 | 未執行 |
| Arduino 編譯、燒錄、SDK 版本 | 未執行 |
| 實體麥克風 preset 及觸發音量 | 未執行 |
| SD 卡完整 AAC 音訊 | 未執行 |
| 硬體上傳、指令回傳及蜂鳴器播放 | 未執行 |
| 播放不自觸發；網頁及文字停止 | 未執行 |
| 實際 Wi-Fi 斷線重連及模型停機 | 未執行 |

使用 `python -m backend.probe` 取得真實模型結果，再依 SETUP 操作板子。記下完整實際逐字稿、預期/實際指令、推論 ms、硬體執行結果及錯誤；不要預填成功。
