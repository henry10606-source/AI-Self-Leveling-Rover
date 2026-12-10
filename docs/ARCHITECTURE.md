# 系統架構

```mermaid
flowchart TD
  U[使用者中文語音] --> M[AMB82-MINI 麥克風]
  M --> A[音量觸發 / AAC / 純音訊 MP4]
  A -->|HTTP POST audio/mp4| F[電腦 FastAPI]
  F --> D{直接音訊 API 可用?}
  D -->|是| G[Gemma 音訊轉寫]
  D -->|否或品質不佳| W[Whisper Base]
  G --> L[Gemma 4 E2B 語意分類]
  W --> L
  L --> V[JSON Schema 驗證]
  V -->|PLAY / STOP MUSIC| Q[指令佇列]
  Q -->|HTTP poll| B[AMB82-MINI PWM 蜂鳴器]
  B -->|狀態回報| F
  V -->|其餘合法功能| T[虛擬裝置]
  V -->|UNKNOWN| N[不執行]
  F -->|WebSocket 快照| UI[本機監測網頁]
  T --> UI
  P[GitHub Pages] --> S[固定模擬事件 / 無硬體 / 無模型]
```

## HTTP 協定

| Method | Path | 格式 |
|---|---|---|
| POST | /api/audio | audio/mp4 或 audio/wav 原始 binary，≤1 MiB，202=受理而非成功 |
| POST | /api/text | {"text":"唱一首歌給我聽"} |
| POST | /api/hardware/report | {"state":"listening","volume":3000,"detail":"...","command_id":"可省略"} |
| GET | /api/hardware/next | {"id":"...","command":"PLAY_MUSIC","expires":...}，無指令時 command:null 和 processing |
| POST | /api/manual | {"command":"SET_BRIGHTNESS","brightness":50} |
| POST | /api/scene | {"mode":"reading"} / night / auto |
| GET | /api/state | 伺服器即時資料快照 |
| WS | /ws | 每 0.5 秒一次完整快照 |

實體狀態：listening → recording → uploading → waiting → playing → completed / stopped / error → listening。遇到音訊或 AI 故障不執行指令。硬體回報與 AI 推論是不同狀態欄。

Ollama 的直接語音路徑使用 `/v1/audio/transcriptions`。後端在呼叫之前用 FFmpeg 將 MP4 轉為 WAV。意圖分類使用 `/api/chat` 的 `format` JSON Schema，分類後再次驗證參數。板端回報可省略未量測的音量，網頁會顯示空值。

指令排入佇列不是成功；開始/完成由板子含 command_id 的回報確認。8 秒未回報則離線。佇列指令 20 秒逾期；播放中回報延長至 60 秒。Wi-Fi 斷線板子停止 PWM。單板室內 LAN 使用。

## 指令格式

```json
{"command":"SET_BRIGHTNESS","brightness":50}
```

所有指令：PLAY_MUSIC、STOP_MUSIC、LIGHT_ON、LIGHT_OFF、SET_BRIGHTNESS、START_TIMER、STOP_TIMER、START_POMODORO、QUERY_ENVIRONMENT、UNKNOWN。START_TIMER 必須含 seconds；START_POMODORO 可省略 seconds，預設 1500。參數僅許可對應指令，禁止額外欄位。
