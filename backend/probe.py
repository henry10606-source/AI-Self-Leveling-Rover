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
]
def main():
    p=argparse.ArgumentParser()
    p.add_argument("--audio",type=Path)
    p.add_argument("--expect",help="Expected command for recording")
    p.add_argument("--mode",choices=["auto","direct","whisper"],default="auto")
    args=p.parse_args()
    ai=AI();ai.audio_mode=args.mode
    failed=0
    for text,expected,params in CASES:
        start=time.perf_counter()
        try:
            actual=ai.classify(text)
            ok=actual.command==expected and all((actual.seconds or 1500) ==value if k=="seconds" and expected=="START_POMODORO" else getattr(actual,k)==value for k,value in params.items())
            row=dict(text=text,expected=expected,actual=actual.model_dump(),ms=round((time.perf_counter()-start)*1000),passed=ok)
        except Exception as e:
            ok=False;row=dict(text=text,error=str(e),passed=False)
        print(json.dumps(row,ensure_ascii=False));failed+=not ok
    if args.audio:
        try:
            if args.audio.suffix.lower() not in (".mp4",".wav"):raise ValueError("MP4 or WAV required")
            start=time.perf_counter()
            transcript,route=ai.transcribe(args.audio.read_bytes(),args.audio.suffix.lower())
            actual=ai.classify(transcript)
            ok=args.expect is None or actual.command==args.expect
            print(json.dumps(dict(transcript=transcript,route=route,actual=actual.model_dump(),ms=round((time.perf_counter()-start)*1000),passed=ok,manual_transcript_review_required=True),ensure_ascii=False))
            failed+=not ok
        except Exception as e:print(json.dumps(dict(error=str(e),passed=False),ensure_ascii=False));failed+=1
    return int(bool(failed))
if __name__=="__main__":sys.exit(main())
