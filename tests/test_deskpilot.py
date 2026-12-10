"""Local integration tests: mocked AI, real validation, FastAPI, state transitions.
They are NOT a measured model accuracy or hardware test."""
import tempfile, time, unittest
from pathlib import Path
from fastapi.testclient import TestClient
from pydantic import ValidationError
from unittest.mock import patch
import httpx
from backend.ai import AI, Command
from backend.app import Desk, create_app

CASES={
 "唱一首歌給我聽": {"command":"PLAY_MUSIC"},
 "我想聽點音樂": {"command":"PLAY_MUSIC"},
 "停止播放": {"command":"STOP_MUSIC"},
 "幫我開燈": {"command":"LIGHT_ON"},
 "燈光調整成 50%": {"command":"SET_BRIGHTNESS","brightness":50},
 "開始 25 分鐘番茄鐘": {"command":"START_POMODORO","seconds":1500},
 "無法辨識的指令": {"command":"UNKNOWN"},
}
class MockAI:
    def classify(self,text):
        if text=="模型故障": raise ConnectionError("Ollama unavailable")
        return Command.model_validate(CASES[text])
    def transcribe(self,data,suffix):
        return "唱一首歌給我聽","mock-test-asr"

class DeskTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.desk=Desk(mode="test",ai=MockAI(),history_path=Path(self.tmp.name)/"history.jsonl")
        self.client=TestClient(create_app(self.desk))
        self.client.__enter__();self.addCleanup(self.client.__exit__,None,None,None)
    def switch_hardware(self):
        self.client.__exit__(None,None,None)
        self.desk.mode="hardware"
        self.client.__enter__()
    def wait(self):
        for _ in range(200):
            s=self.client.get("/api/state").json()
            if s["inference"]["state"] in ("done","error"):return s
            time.sleep(.01)
        self.fail("AI did not finish")
    def report(self,state,**kw):
        return self.client.post("/api/hardware/report",json={"state":state,"volume":1234,**kw})
    def test_seven_phrases(self):
        for text,expected in CASES.items():
            self.assertEqual(self.client.post("/api/text",json={"text":text}).status_code,202)
            s=self.wait()
            self.assertEqual(s["inference"]["command"]["command"],expected["command"])
            self.assertFalse(s["hardware"]["connected"])
            self.assertEqual(s["hardware"]["buzzer"],"unknown")
            if "brightness" in expected:self.assertEqual(s["virtual"]["brightness"],50)
            if "seconds" in expected:self.assertGreater(s["virtual"]["timer_end"]-time.time(),1490)
        self.assertTrue(any(e["kind"]=="simulation" for e in s["history"]))
    def test_ai_offline(self):
        self.client.post("/api/text",json={"text":"模型故障"})
        s=self.wait()
        self.assertEqual(s["inference"]["state"],"error")
        self.assertIsNone(s["inference"]["command"])
        self.assertEqual(s["pending"],[])
    def test_audio_failure(self):
        self.assertEqual(self.client.post("/api/audio",content=b"bad",headers={"Content-Type":"audio/mp4"}).status_code,400)
        self.assertEqual(self.client.post("/api/audio",content=b"0"*(1048577),headers={"Content-Type":"audio/mp4"}).status_code,413)
        self.assertTrue(any(e["kind"]=="error" for e in self.client.get("/api/state").json()["history"]))
    def test_audio_valid_fixture(self):
        # Container signature only; mock ASR does not decode.
        data=b"\0\0\0\x18ftyp"+"dummy audio".encode()
        self.assertEqual(self.client.post("/api/audio",content=data,headers={"Content-Type":"audio/mp4"}).status_code,202)
        self.assertEqual(self.wait()["inference"]["asr"],"mock-test-asr")
    def test_hardware_requires_real_ack(self):
        self.desk.mode="hardware"
        self.assertEqual(self.report("listening").status_code,200)
        self.client.post("/api/manual",json={"command":"PLAY_MUSIC"})
        s=self.client.get("/api/state").json()
        self.assertEqual(s["hardware"]["buzzer"],"idle")
        cmd=self.client.get("/api/hardware/next").json()
        self.assertEqual(cmd["command"],"PLAY_MUSIC")
        self.report("playing",command_id=cmd["id"])
        self.assertEqual(self.client.get("/api/state").json()["hardware"]["buzzer"],"playing")
        completed = self.client.post("/api/hardware/report", json={
            "state": "completed", "command_id": cmd["id"],
        })
        self.assertEqual(completed.status_code, 200)
        self.assertEqual(self.client.get("/api/state").json()["pending"],[])
        self.assertEqual(self.client.get("/api/state").json()["hardware"]["state"],"completed")
        self.assertIsNone(self.client.get("/api/state").json()["hardware"]["volume"])
    def test_disconnect(self):
        self.desk.mode="hardware";self.report("listening")
        self.client.post("/api/manual",json={"command":"PLAY_MUSIC"})
        self.desk.hardware["last_seen"]=time.time()-10
        s=self.client.get("/api/state").json()
        self.assertFalse(s["hardware"]["connected"]);self.assertIsNone(s["hardware"]["volume"]);self.assertEqual(s["pending"],[])
        self.assertEqual(self.client.get("/api/hardware/next").status_code,409)
    def test_invalid_command(self):
        for c in [{"command":"SET_BRIGHTNESS","brightness":101},{"command":"START_TIMER"},{"command":"PLAY_MUSIC","seconds":3},{"command":"EXECUTE"},{"command":"LIGHT_ON","x":1}]:
            self.assertEqual(self.client.post("/api/manual",json=c).status_code,422)
    def test_stop_priority(self):
        self.desk.mode="hardware";self.report("listening")
        self.client.post("/api/manual",json={"command":"PLAY_MUSIC"})
        self.client.post("/api/manual",json={"command":"STOP_MUSIC"})
        self.assertEqual(self.client.get("/api/hardware/next").json()["command"],"STOP_MUSIC")
        self.assertIsNone(self.client.get("/api/hardware/next").json()["command"])
    def test_scene_timer(self):
        self.assertEqual(self.client.post("/api/scene",json={"mode":"night"}).status_code,200)
        self.assertEqual(self.client.get("/api/state").json()["virtual"]["brightness"],15)
        self.client.post("/api/manual",json={"command":"START_TIMER","seconds":1})
        self.desk.virtual["timer_end"]=time.time()-1
        self.assertEqual(self.client.get("/api/state").json()["virtual"]["oled"],"TIME UP")
    def test_websocket_and_assets(self):
        for path in ("/","/app.js","/style.css"):self.assertEqual(self.client.get(path).status_code,200)
        with self.client.websocket_connect("/ws") as ws:
            self.assertIn("hardware",ws.receive_json())
    def test_real_ai_adapter_validation(self):
        ai=AI()
        with patch.object(ai,"chat",return_value='{"command":"SET_BRIGHTNESS","brightness":50}') as chat:
            self.assertEqual(ai.classify("調暗一點到五成").brightness,50)
            self.assertIn("調暗一點",chat.call_args.args[0][1]["content"])
        with patch.object(ai,"chat",return_value='{"command":"SET_BRIGHTNESS","brightness":500}'):
            with self.assertRaises(ValidationError):ai.classify("開燈")
        with patch.object(ai,"chat",side_effect=httpx.ConnectError("offline")):
            with self.assertRaises(httpx.ConnectError):ai.classify("開燈")
if __name__=="__main__":unittest.main()
