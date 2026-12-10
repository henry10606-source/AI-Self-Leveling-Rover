"""DeskPilot: single-board local LAN server; run one worker."""
import asyncio, json, os, time, uuid
from pathlib import Path
from contextlib import asynccontextmanager
from typing import Literal
from fastapi import FastAPI, HTTPException, Request, WebSocket, WebSocketDisconnect
from starlette.requests import ClientDisconnect
from fastapi.responses import FileResponse
from pydantic import BaseModel, Field, ConfigDict
from .ai import AI, Command

ROOT=Path(__file__).resolve().parents[1]
HEARTBEAT_TTL=8
COMMAND_TTL=20
MAX_AUDIO=1024*1024
class TextInput(BaseModel):
    text: str=Field(min_length=1,max_length=500)
class Report(BaseModel):
    model_config=ConfigDict(extra="forbid")
    state: Literal["listening","recording","uploading","waiting","playing","completed","stopped","error"]
    volume: int | None=Field(default=None,ge=0,le=1000000)
    command_id: str | None=None
    detail: str=Field(default="",max_length=240)
class Scene(BaseModel):
    mode: Literal["reading","night","auto"]

class Desk:
    def __init__(self, mode=None, ai=None, history_path=None):
        self.mode=mode or os.getenv("DESKPILOT_MODE","test")
        if self.mode not in ("test","hardware"): raise ValueError("Invalid DESKPILOT_MODE")
        self.ai=ai or AI()
        self.history_path=Path(history_path or os.getenv("DESKPILOT_HISTORY",str(ROOT/"data/history.jsonl")))
        self.hardware=dict(state="offline",volume=None,detail="尚未接收硬體資料",buzzer="unknown",last_seen=None,command_id=None)
        self.virtual=dict(light=False,brightness=70,mode="reading",timer_end=None,timer_kind=None,oled="READY",temperature=24.5,humidity=62,illuminance=320)
        self.inference=dict(state="idle",transcript="",command=None,ms=None,asr=None,error=None)
        self.history=[]; self.queue=[]; self.pending={}; self.busy=False
        if self.history_path.exists():
            for line in self.history_path.read_text(encoding="utf-8").splitlines()[-100:]:
                try: self.history.append(json.loads(line))
                except ValueError: pass
    def online(self):
        return self.mode=="hardware" and self.hardware["last_seen"] is not None and time.time()-self.hardware["last_seen"]<HEARTBEAT_TTL
    def log(self, kind, detail, **extra):
        entry={"time":time.time(),"kind":kind,"detail":detail,**extra}
        self.history.append(entry); self.history=self.history[-100:]
        try:
            self.history_path.parent.mkdir(parents=True,exist_ok=True)
            with self.history_path.open("a",encoding="utf-8") as f: f.write(json.dumps(entry,ensure_ascii=False)+"\n")
        except OSError: pass
    def sweep(self):
        if self.virtual["timer_end"] and time.time()>=self.virtual["timer_end"]:
            self.virtual.update(timer_end=None,timer_kind=None,oled="TIME UP")
            self.log("virtual","虛擬計時完成")
        for cid, item in list(self.pending.items()):
            if time.time()>item["expires"] or not self.online():
                self.log("hardware","硬體指令逾時或斷線，結果未確認",command_id=cid)
                self.pending.pop(cid)
                self.queue=[x for x in self.queue if x["id"]!=cid]
    def snapshot(self):
        self.sweep()
        hw=dict(self.hardware,connected=self.online())
        if not hw["connected"]:
            hw.update(state="offline",volume=None,buzzer="unknown",detail="未連線 / 無可確認資料")
        return dict(mode=self.mode,hardware=hw,virtual=self.virtual,inference=self.inference,history=list(reversed(self.history)),server_time=time.time(),pending=list(self.pending))
    def report(self, r):
        if self.mode!="hardware": raise HTTPException(409,"test 模式不接收真實硬體")
        self.sweep()
        self.hardware.update(state=r.state,volume=r.volume,last_seen=time.time(),detail=r.detail,command_id=r.command_id)
        if r.state=="playing": self.hardware["buzzer"]="playing"
        elif r.state in ("listening","recording","uploading","waiting","completed","stopped"): self.hardware["buzzer"]="idle"
        else: self.hardware["buzzer"]="unknown"
        if r.command_id in self.pending and r.state in ("playing","completed","stopped","error"):
            item=self.pending[r.command_id]
            if r.state=="playing":
                item["expires"]=time.time()+60
                if not item.get("started"): self.log("hardware",r.detail or "硬體已回報播放",command_id=r.command_id,result=r.state); item["started"]=True
            else:
                self.pending.pop(r.command_id)
                self.log("hardware",r.detail or r.state,command_id=r.command_id,result=r.state)
        elif r.state=="error": self.log("hardware",r.detail or "硬體錯誤")
    def execute(self,c):
        name=c.command; v=self.virtual
        if name in ("PLAY_MUSIC","STOP_MUSIC"):
            if self.mode=="test":
                self.log("simulation","模擬指令：未送出至硬體",command=name)
                return "模擬模式：未執行實體蜂鳴器"
            if not self.online():
                self.log("hardware","硬體未連線，指令未送出",command=name)
                return "硬體未連線，未執行"
            cid=uuid.uuid4().hex
            # STOP has priority and cancels undelivered PLAY commands.
            if name=="STOP_MUSIC":
                for q in self.queue:
                    self.pending.pop(q["id"],None)
                    self.log("hardware","待送指令取消",command_id=q["id"])
                self.queue.clear()
            item={"id":cid,"command":name,"expires":time.time()+COMMAND_TTL}
            self.queue.append(item); self.pending[cid]=dict(item)
            self.log("hardware","指令排入佇列，等待真實硬體回報",command=name,command_id=cid)
            return "等待硬體回報"
        if name=="LIGHT_ON": v.update(light=True)
        elif name=="LIGHT_OFF": v.update(light=False)
        elif name=="SET_BRIGHTNESS": v.update(brightness=c.brightness,light=c.brightness>0)
        elif name in ("START_TIMER","START_POMODORO"):
            v.update(timer_end=time.time()+(c.seconds or 1500),timer_kind=name,oled="FOCUS" if name=="START_POMODORO" else "TIMER")
        elif name=="STOP_TIMER": v.update(timer_end=None,timer_kind=None,oled="READY")
        elif name=="QUERY_ENVIRONMENT": v.update(oled=f"SIM {v['temperature']}C / {v['humidity']}%")
        elif name=="UNKNOWN":
            self.log("ai","無法辨識，未執行",command=name)
            return "未執行"
        self.log("virtual","虛擬裝置指令已執行",command=name)
        return "虛擬執行"
    async def infer(self,text=None,data=None,suffix=".mp4"):
        start=time.perf_counter()
        self.inference.update(state="running",transcript="",command=None,ms=None,asr=None,error=None)
        try:
            if data is not None:
                text,asr=await asyncio.to_thread(self.ai.transcribe,data,suffix)
            else: asr="text-input"
            self.inference.update(transcript=text,asr=asr)
            cmd=await asyncio.to_thread(self.ai.classify,text)
            elapsed=round((time.perf_counter()-start)*1000)
            self.inference.update(state="done",command=cmd.model_dump(),ms=elapsed)
            self.log("ai",text or "(無語音)",command=cmd.command,ms=elapsed,asr=asr)
            self.execute(cmd)
        except Exception as e:
            self.inference.update(state="error",error=f"{type(e).__name__}: {str(e)[:180]}",ms=round((time.perf_counter()-start)*1000))
            self.log("error","AI 推論失敗，未執行",error=self.inference["error"])
        finally: self.busy=False

def create_app(desk=None):
    desk=desk or Desk()
    tasks=set()
    @asynccontextmanager
    async def lifespan(app):
        yield
        if tasks:
            for task in tasks: task.cancel()
            await asyncio.gather(*tasks,return_exceptions=True)
    app=FastAPI(title="DeskPilot",lifespan=lifespan)
    app.state.desk=desk
    def start(**kw):
        if desk.busy: raise HTTPException(409,"AI 正在推論")
        desk.busy=True
        desk.inference.update(state="queued",transcript="",command=None,ms=None,asr=None,error=None)
        t=asyncio.create_task(desk.infer(**kw)); tasks.add(t); t.add_done_callback(tasks.discard)
    @app.get("/")
    async def index(): return FileResponse(ROOT/"index.html", media_type="text/html")
    @app.get("/app.js")
    async def js(): return FileResponse(ROOT/"app.js",media_type="application/javascript")
    @app.get("/style.css")
    async def css(): return FileResponse(ROOT/"style.css",media_type="text/css")
    @app.get("/README.md")
    async def readme(): return FileResponse(ROOT/"README.md",media_type="text/plain; charset=utf-8")
    @app.get("/PROPOSAL.md")
    async def proposal(): return FileResponse(ROOT/"PROPOSAL.md",media_type="text/plain; charset=utf-8")
    @app.get("/api/state")
    async def snapshot(): return desk.snapshot()
    @app.post("/api/text",status_code=202)
    async def text(body:TextInput):
        start(text=body.text); return {"accepted":True}
    @app.post("/api/audio",status_code=202)
    async def audio(request:Request):
        if desk.mode=="hardware" and not desk.online(): raise HTTPException(409,"hardware offline")
        typ=request.headers.get("content-type","").split(";")[0]
        suffix={"audio/mp4":".mp4","audio/wav":".wav","audio/x-wav":".wav"}.get(typ)
        if not suffix: raise HTTPException(415,"MP4 / WAV required")
        data=bytearray()
        try:
            async for chunk in request.stream():
                data.extend(chunk)
                if len(data)>MAX_AUDIO:
                    desk.log("error","音訊超過 1 MiB"); raise HTTPException(413,"audio too large")
        except ClientDisconnect:
            desk.log("error","音訊傳輸中斷，未執行")
            raise HTTPException(400,"upload disconnected")
        valid=len(data)>=16 and ((suffix==".mp4" and data[4:8]==b"ftyp") or (suffix==".wav" and data[:4]==b"RIFF" and data[8:12]==b"WAVE"))
        if not valid:
            desk.log("error","音訊傳輸失敗：空白或不合法格式"); raise HTTPException(400,"invalid audio")
        start(data=bytes(data),suffix=suffix); return {"accepted":True}
    @app.post("/api/hardware/report")
    async def report(body:Report):
        desk.report(body); return {"ok":True}
    @app.get("/api/hardware/next")
    async def next_command():
        if not desk.online(): raise HTTPException(409,"hardware offline")
        desk.sweep()
        return desk.queue.pop(0) if desk.queue else {"command":None,"processing":desk.busy}
    @app.post("/api/manual")
    async def manual(body:Command):
        return {"result":desk.execute(body)}
    @app.post("/api/scene")
    async def scene(body:Scene):
        desk.virtual.update(mode=body.mode,light=True,brightness={"reading":85,"night":15,"auto":max(10,min(100,round((700-desk.virtual["illuminance"])/7)))}[body.mode])
        desk.log("virtual","虛擬情境："+body.mode)
        return {"ok":True}
    @app.websocket("/ws")
    async def ws(socket:WebSocket):
        await socket.accept()
        try:
            while True:
                await socket.send_json(desk.snapshot())
                await asyncio.sleep(.5)
        except (WebSocketDisconnect, RuntimeError): pass
    return app
app=create_app()
