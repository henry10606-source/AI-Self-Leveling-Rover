"use strict";
const $=id=>document.getElementById(id);
const staticMode=location.protocol==="file:"||location.hostname.endsWith("github.io")||new URLSearchParams(location.search).get("demo")==="1";
const labels={offline:"離線",listening:"監聽中",recording:"錄音中",uploading:"傳輸中",waiting:"等待 AI",playing:"播放中",completed:"已完成",stopped:"已停止",error:"錯誤",unknown:"未確認",idle:"待機",running:"推論中",queued:"等待推論",done:"推論完成"};
let snapshot={mode:"static",hardware:{connected:false,state:"offline",buzzer:"unknown",volume:null,detail:"靜態展示不連接硬體"},inference:{state:"idle"},virtual:{light:false,brightness:70,mode:"reading",timer_end:null,oled:"READY",temperature:24.5,humidity:62,illuminance:320},history:[]};
let offset=0, live=false;
const fmt=s=>labels[s]||s||"—";
function set(id,value){$(id).textContent=value??"—";}
function render(s){
 snapshot=s;const h=s.hardware,v=s.virtual,i=s.inference;
 set("mode",staticMode?"靜態展示 · 模擬模式":s.mode==="hardware"?"正式硬體模式":"本機測試模式");
 set("connection",h.connected?"已接收硬體回報":"實體硬體未連線");set("hwstate",fmt(h.state));set("volume",h.volume??"—");
 set("lastseen",h.last_seen&&h.connected?new Date(h.last_seen*1000).toLocaleTimeString("zh-TW"):"尚無有效心跳"); $("bar").style.width=(h.volume==null?0:Math.min(100,h.volume/150))+"%";
 set("buzzer",fmt(h.buzzer));set("detail",h.detail);set("transcript",i.transcript||"尚未推論");set("command",i.command?JSON.stringify(i.command):"—");
 set("inference",fmt(i.state)+(i.ms!=null?" / "+i.ms+" ms":"")+(i.asr?" / "+i.asr:""));set("error",i.error||"");
 document.querySelectorAll("[data-step]").forEach(el=>el.classList.toggle("active",(el.dataset.step===h.state&&h.connected)||(el.dataset.step==="ai"&&["queued","running"].includes(i.state))));
 set("lightState",v.light?"ON":"OFF");set("brightnessValue",v.brightness+"%");if(document.activeElement!==$("brightness"))$("brightness").value=v.brightness;
 $("lampVisual").style.setProperty("--glow",v.light?v.brightness/100:0);set("oled",v.oled);set("sceneName",{reading:"閱讀模式",night:"夜間模式",auto:"自動模式"}[v.mode]);document.querySelectorAll("[data-scene]").forEach(b=>b.setAttribute("aria-pressed",String(b.dataset.scene===v.mode)));
 set("temp",v.temperature+" °C");set("humidity",v.humidity+" %");set("lux",v.illuminance+" lx");set("count",s.history.length);
 const hash=JSON.stringify(s.history);if($("history").dataset.hash!==hash){$("history").dataset.hash=hash;$("history").replaceChildren();for(const e of s.history.slice(0,100)){const row=document.createElement("div");row.className="event";const t=document.createElement("time");t.textContent=new Date(e.time*1000).toLocaleTimeString("zh-TW");const badge=document.createElement("span");badge.textContent=e.kind;const p=document.createElement("p");p.textContent=[e.command,e.detail,e.result,e.error].filter(Boolean).join(" · ");row.append(t,badge,p);$("history").append(row)}if(!s.history.length)$("history").textContent="尚無事件。";}
}
function message(t){set("notice",t)}
async function api(path,body,type="application/json"){
 if(!live)throw Error("本機後端未連線");
 const res=await fetch(path,{method:"POST",headers:{"Content-Type":type},body:type==="application/json"?JSON.stringify(body):body});
 if(!res.ok)throw Error("HTTP "+res.status+" "+(await res.text()).slice(0,200));
 return res.json();
}
function log(kind,detail,command){snapshot.history.unshift({time:Date.now()/1000,kind,detail,command});snapshot.history=snapshot.history.slice(0,100)}
function simulate(c){
 const v=snapshot.virtual;
 switch(c.command){
 case "PLAY_MUSIC":case "STOP_MUSIC":log("simulation","預設展示事件，未操作實體蜂鳴器",c.command);break;
 case "LIGHT_ON":v.light=true;break;case "LIGHT_OFF":v.light=false;break;
 case "SET_BRIGHTNESS":v.brightness=c.brightness;v.light=c.brightness>0;break;
 case "START_POMODORO":case "START_TIMER":v.timer_end=Date.now()/1000+(c.seconds||1500);v.oled=c.command==="START_POMODORO"?"FOCUS":"TIMER";break;
 case "STOP_TIMER":v.timer_end=null;v.oled="READY";break;
 case "QUERY_ENVIRONMENT":v.oled="SIM "+v.temperature+"C / "+v.humidity+"%";break;
 case "UNKNOWN":break;
 }
 if(!["PLAY_MUSIC","STOP_MUSIC"].includes(c.command))log("virtual","靜態虛擬事件",c.command);
 render(snapshot);
}
async function command(c){
 try{if(staticMode)simulate(c);else{const r=await api("/api/manual",c);message(r.result);}}catch(e){message(e.message)}
}
document.querySelectorAll("[data-command]").forEach(b=>b.onclick=()=>command({command:b.dataset.command}));
$("brightness").oninput=()=>set("brightnessValue",$("brightness").value+"%");
$("brightness").onchange=()=>command({command:"SET_BRIGHTNESS",brightness:Number($("brightness").value)});
$("timerForm").onsubmit=e=>{e.preventDefault();command({command:"START_TIMER",seconds:Number($("seconds").value)})};
document.querySelectorAll("[data-scene]").forEach(b=>b.onclick=async()=>{const mode=b.dataset.scene;try{if(staticMode){snapshot.virtual.mode=mode;snapshot.virtual.light=true;snapshot.virtual.brightness=mode==="reading"?85:mode==="night"?15:Math.max(10,Math.min(100,Math.round((700-snapshot.virtual.illuminance)/7)));log("virtual","靜態情境："+mode);render(snapshot)}else await api("/api/scene",{mode})}catch(e){message(e.message)}});
$("textForm").onsubmit=async e=>{e.preventDefault();try{await api("/api/text",{text:$("text").value});message("已受理，等待真實 AI 推論")}catch(e){message(e.message)}};
$("upload").onclick=async()=>{const f=$("audio").files[0];if(!f){message("請選擇錄音檔");return}try{if(f.size>1048576)throw Error("音訊超過 1 MiB");await api("/api/audio",f,f.name.toLowerCase().endsWith(".wav")?"audio/wav":"audio/mp4");message("已受理音訊，等待真實 AI 推論")}catch(e){message(e.message)}};
const fixtures=[["唱一首歌給我聽",{command:"PLAY_MUSIC"}],["我想聽點音樂",{command:"PLAY_MUSIC"}],["停止播放",{command:"STOP_MUSIC"}],["幫我開燈",{command:"LIGHT_ON"}],["燈光調整成 50%",{command:"SET_BRIGHTNESS",brightness:50}],["開始 25 分鐘番茄鐘",{command:"START_POMODORO",seconds:1500}],["無法辨識",{command:"UNKNOWN"}],["硬體斷線",null],["AI 模型無法連線",null],["音訊傳輸失敗",null]];
if(staticMode){
 document.querySelectorAll("footer a").forEach(a=>a.href="https://github.com/henry10606-source/AI-Self-Leveling-Rover/blob/main/"+a.getAttribute("href"));
 $("fixtures").hidden=false;$("textForm").hidden=true;$("upload").disabled=true;$("audio").disabled=true;
 message("GitHub Pages 靜態展示：下方 AI 範例均為預設事件；實體硬體永遠顯示未連線。");
 fixtures.forEach(([text,c])=>{const b=document.createElement("button");b.textContent=text;b.onclick=()=>{snapshot.inference={state:c?"done":"error",transcript:text,command:c,asr:"預設事件（非 AI）",ms:null,error:c?null:"模擬故障："+text};if(c){log("simulation","預設 AI 結果（非模型）",c.command);simulate(c)}else{log("simulation","模擬故障："+text);render(snapshot)}};$("fixtureButtons").append(b)});
 render(snapshot);
}else{
 function connect(){const socket=new WebSocket((location.protocol==="https:"?"wss:":"ws:")+"//"+location.host+"/ws");socket.onmessage=e=>{try{const s=JSON.parse(e.data);if(!live)message("已連接本機後端；實體狀態僅取自硬體回報。");live=true;offset=s.server_time-Date.now()/1000;render(s)}catch(err){message("狀態解析錯誤")}};socket.onclose=()=>{live=false;message("後端斷線：所有實體狀態未確認，正在重連");snapshot.hardware={connected:false,state:"offline",buzzer:"unknown",volume:null,detail:"後端斷線"};render(snapshot);setTimeout(connect,1500)};socket.onerror=()=>socket.close()}
 connect();
}
setInterval(()=>{const end=snapshot.virtual.timer_end;if(end){const left=Math.max(0,Math.ceil(end-Date.now()/1000-offset));set("clock",Math.floor(left/60).toString().padStart(2,"0")+":"+(left%60).toString().padStart(2,"0"));if(left===0&&staticMode){snapshot.virtual.timer_end=null;snapshot.virtual.oled="TIME UP";log("virtual","虛擬倒數完成");render(snapshot)}}else set("clock","00:00")},250);
