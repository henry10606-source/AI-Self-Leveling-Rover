"""Real model acceptance probe; requires the user's Ollama and optional recording."""
import argparse, json, sys, time
from pathlib import Path
from .ai import AI
CASES=[
 ("唱一首歌給我聽","PLAY_MUSIC",{}),
 ("我想聽點音樂","PLAY_MUSIC",{}),
 ("停止播放","STOP_MUSIC",{}),
 ("幫我開燈","LIGHT_ON",{}),
 ("燈光調整成 50%","SET_BRIGHTNESS",{"brightness":50}),
 ("開始 25 分鐘番茄鐘","START_POMODORO",{"seconds":1500}),
 ("量子力學的拉格朗日量是什麼","UNKNOWN",{}),
 ("把燈熄掉，可以休息了","LIGHT_OFF",{}),
 ("提醒我兩分半後休息","START_TIMER",{"seconds":150}),
 ("不用再倒數了","STOP_TIMER",{}),
 ("桌面現在溫度和濕度是多少","QUERY_ENVIRONMENT",{}),
 ("一邊幫我開燈，一邊放音樂","UNKNOWN",{}),
 ("這一輪專注九分鐘，開個番茄鐘","START_POMODORO",{"seconds":540}),
]
def main():
    p=argparse.ArgumentParser()
    p.add_argument("--audio",type=Path)
    p.add_argument("--expect",help="Expected command for recording")
    p.add_argument("--mode",choices=["auto","direct","whisper"],default="auto")
    p.add_argument("--audio-only", action="store_true", help="Skip the text cases")
    p.add_argument("--native-container", action="store_true",
                   help="Send the original WAV or MP4 directly to Ollama without conversion")
    args=p.parse_args()
    if (args.audio_only or args.native_container) and not args.audio:
        p.error("--audio-only and --native-container require --audio")
    ai=AI();ai.audio_mode=args.mode
    failed=0
    for text,expected,params in (() if args.audio_only else CASES):
        start=time.perf_counter()
        try:
            actual=ai.classify(text)
            ok=actual.command==expected and all((actual.seconds or 1500) ==value if k=="seconds" and expected=="START_POMODORO" else getattr(actual,k)==value for k,value in params.items())
            row=dict(text=text,expected=expected,actual=actual.model_dump(),ms=round((time.perf_counter()-start)*1000),passed=ok)
        except Exception as e:
            ok=False;row=dict(text=text,expected=expected,error=str(e),ms=round((time.perf_counter()-start)*1000),passed=False)
        print(json.dumps(row,ensure_ascii=False));failed+=not ok
    if args.audio:
        start = time.perf_counter()
        row = {}
        try:
            if args.audio.suffix.lower() not in (".mp4",".wav"):raise ValueError("MP4 or WAV required")
            data, suffix = args.audio.read_bytes(), args.audio.suffix.lower()
            if args.native_container:
                transcript, route = ai.direct_transcribe(data, suffix), "gemma-direct-native"
            else:
                transcript, route = ai.transcribe(data, suffix)
            row.update(transcript=transcript, route=route,
                       asr_ms=round((time.perf_counter() - start) * 1000),
                       manual_transcript_review_required=True)
            actual=ai.classify(transcript)
            row.update(actual=actual.model_dump(), passed=args.expect is None or actual.command==args.expect)
        except Exception as e:
            row.update(error=str(e), passed=False)
            if hasattr(e, "response"):
                row["response"] = e.response.text[:400]
        row["ms"] = round((time.perf_counter() - start) * 1000)
        print(json.dumps(row, ensure_ascii=False))
        failed += not row["passed"]
    return int(bool(failed))
if __name__=="__main__":sys.exit(main())
