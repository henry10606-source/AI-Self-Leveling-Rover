/*
 DeskPilot audio pipeline adapted from instructor rkuo2000:
 EdgeAI-AmebaPro2/Arduino/AMB82-mini/Ollama_sendAudio and RecordMP4_Audio_SDcard.
 Use audio-only MP4, retain SD mount, unique filename and bounded write/read.
 This integration requires verification on the selected AMB82-MINI SDK.
*/
#include <ArduinoJson.h>
#include <WiFi.h>
#include "StreamIO.h"
#include "AudioStream.h"
#include "AudioEncoder.h"
#include "MP4Recording.h"
#include "AmebaFatFS.h"
#include "config.h"

AudioSetting configA(MIC_PRESET);
Audio audio;
AAC aac;
MP4Recording mp4;
StreamIO monitor(1,1), audioToAAC(1,1), aacToMp4(1,1);
AmebaFatFS fs;
WiFiClient client;
String state="listening", statusDetail="", commandId="", clipName="";
bool monitorOn=false, sdReady=false, hasVolume=false;
int volume=0;
unsigned long counter=0, lastHeartbeat=0, lastPoll=0, lastWifi=0, nextNote=0, waitStart=0, quietUntil=0;
int noteIndex=-1;
// Traditional public-domain melody, Twinkle Twinkle Little Star.
const int notes[]={262,262,392,392,440,440,392,349,349,330,330,294,294,262,392,392,349,349,330,330,294,392,392,349,349,330,330,294,262,262,392,392,440,440,392,349,349,330,330,294,294,262};
const int lengths[]={1,1,1,1,1,1,2,1,1,1,1,1,1,2,1,1,1,1,1,1,2,1,1,1,1,1,1,2,1,1,1,1,1,1,2,1,1,1,1,1,1,2};
const int NOTE_COUNT=sizeof(notes)/sizeof(notes[0]);

bool writeAll(const uint8_t* ptr,size_t size){
  unsigned long progress=millis();
  while(size){
    if(!client.connected() || millis()-progress>4000) return false;
    size_t n=client.write(ptr,size>1024?1024:size);
    if(n){ptr+=n;size-=n;progress=millis();} else delay(1);
  }
  return true;
}
bool beginRequest(const char* method,const char* path,const char* type,size_t size){
  client.stop();
  if(WiFi.status()!=WL_CONNECTED || !client.connect(SERVER_HOST,SERVER_PORT)) return false;
  client.print(String(method)+" "+path+" HTTP/1.0\r\nHost: "+SERVER_HOST+":"+SERVER_PORT+"\r\nConnection: close\r\n");
  if(String(method)=="POST") client.print(String("Content-Type: ")+type+"\r\nContent-Length: "+size+"\r\n");
  client.print("\r\n");return true;
}
bool response(String& body){
  String line; bool headers=true, first=true; int status=0;
  unsigned long start=millis();
  while(client.connected()||client.available()){
    if(millis()-start>4000){client.stop();return false;}
    if(!client.available()){delay(2);continue;}
    char c=client.read();
    if(headers){
      if(c=='\n'){
        if(first){status=line.substring(line.indexOf(' ')+1).toInt();first=false;}
        else if(!line.length()) headers=false;
        line="";
      } else if(c!='\r'){if(line.length()>1024){client.stop();return false;}line+=c;}
    }else{if(body.length()>4096){client.stop();return false;}body+=c;}
  }
  client.stop(); return status>=200 && status<300;
}
bool report(){
  JsonDocument d;
  d["state"]=state; d["detail"]=statusDetail;
  if(hasVolume)d["volume"]=volume;
  if(commandId.length())d["command_id"]=commandId;
  String payload,body;serializeJson(d,payload);
  bool ok=beginRequest("POST","/api/hardware/report","application/json",payload.length())&&writeAll((const uint8_t*)payload.c_str(),payload.length())&&response(body);
  client.stop();lastHeartbeat=millis();
  Serial.println(state+" "+statusDetail+(ok?" [reported]":" [report unavailable]"));return ok;
}
void stopMonitor(){
  if(monitorOn){monitor.end();monitorOn=false;}
  hasVolume=false;
}
bool startMonitor(){
  if(!monitorOn){
    audio.muteMic(0);
    monitorOn=monitor.begin()==0;
  }
  return monitorOn;
}
void silence(){
  if(BUZZER_PIN>=0){
    if(BUZZER_ACTIVE) digitalWrite(BUZZER_PIN,BUZZER_ACTIVE_HIGH?LOW:HIGH);
    else noTone(BUZZER_PIN);
  }
}
void finish(const String& result,const String& reason){
  silence(); noteIndex=-1;state=result;statusDetail=reason;quietUntil=millis()+900;report();
}
void play(const String& id){
  stopMonitor();
  commandId=id;
  if(BUZZER_PIN<0||BUZZER_ACTIVE){finish("error","Set PWM pin and use passive buzzer");return;}
  audio.muteMic(1);
  state="playing";statusDetail="PWM melody started";
  noteIndex=0;nextNote=millis();
  // Start actual PWM before reporting playing.
  tone(BUZZER_PIN,notes[0],lengths[0]*280);nextNote=millis()+lengths[0]*330;noteIndex=1;report();
}
void playbackTick(){
  if(noteIndex<0 || (long)(millis()-nextNote)<0) return;
  if(noteIndex>=NOTE_COUNT){finish("completed","PWM melody sequence completed");return;}
  tone(BUZZER_PIN,notes[noteIndex],lengths[noteIndex]*280);
  nextNote=millis()+lengths[noteIndex]*330;noteIndex++;
}
void poll(){
  String body;
  if(!beginRequest("GET","/api/hardware/next","",0)||!response(body)){client.stop();return;}
  JsonDocument d;if(deserializeJson(d,body))return;
  if(d["command"].is<const char*>()){
    String cmd=d["command"].as<const char*>(), id=d["id"].as<const char*>();
    if(cmd=="STOP_MUSIC"){if(state=="playing"){finish("stopped","PWM playback interrupted");}commandId=id;finish("stopped","PWM output stopped");}
    else if(cmd=="PLAY_MUSIC"){
      if(state=="playing"){finish("stopped","Replaced by new play command");}
      play(id);
    }
  }else if(state=="waiting" && !d["processing"].as<bool>()){
    state="listening";statusDetail="AI response received; no physical command";commandId="";report();
  }
}
void errorState(const String& message){stopMonitor();finish("error",message);}
bool capture(){
  stopMonitor();state="recording";statusDetail="Recording audio-only AAC/MP4";report();
  if(!sdReady){sdReady=fs.begin();if(!sdReady){errorState("SD mount failed");return false;}}
  do{clipName="DP"+String(++counter);}while(fs.exists(String(fs.getRootPath())+clipName+".mp4"));
  mp4.setRecordingFileName(clipName.c_str());
  aac.begin();
  bool a=audioToAAC.begin()==0;bool b=a&&aacToMp4.begin()==0;
  if(b)mp4.begin();
  unsigned long started=millis();
  while(b&&!mp4.getRecordingState()&&millis()-started<2000)delay(10);
  bool began=b&&mp4.getRecordingState()!=0;
  while(began&&mp4.getRecordingState()&&millis()-started<(RECORD_SECONDS+8UL)*1000UL){
    if(millis()-lastHeartbeat>1500)report();
    delay(20);
  }
  bool done=began&&!mp4.getRecordingState();
  if(b)mp4.end();if(b)aacToMp4.end();if(a)audioToAAC.end();aac.end();
  if(!done){errorState("Recording failed or timed out");return false;}
  return true;
}
bool upload(){
  state="uploading";statusDetail="Uploading recorded MP4";report();
  String path=String(fs.getRootPath())+clipName+".mp4";
  File file=fs.open(path);
  size_t size=file?file.size():0;
  if(!size||size>1024UL*1024){file.close();errorState("Invalid SD recording size");return false;}
  bool ok=beginRequest("POST","/api/audio","audio/mp4",size);
  char chunk[1024];size_t remaining=size;
  while(ok&&remaining){int n=file.read(chunk,remaining>sizeof(chunk)?sizeof(chunk):remaining);if(n<=0){ok=false;break;}ok=writeAll((uint8_t*)chunk,n);remaining-=n;}
  file.close();String body;
  ok=ok&&remaining==0&&response(body);client.stop();
  if(!ok){errorState("Audio upload failed; clip retained");return false;}
  fs.remove(path); // keep FS mounted, as instructor warns
  state="waiting";statusDetail="Server accepted audio; AI pending";waitStart=millis();report();return true;
}
void setup(){
  Serial.begin(115200);
  if(BUZZER_PIN>=0){pinMode(BUZZER_PIN,OUTPUT);silence();}
  audio.configAudio(configA);audio.begin();audio.muteSpk(1);
  aac.configAudio(configA);mp4.configAudio(configA,CODEC_AAC);
  mp4.setRecordingDuration(RECORD_SECONDS);mp4.setRecordingFileCount(1);
  mp4.setRecordingFileName("DP");mp4.setRecordingDataType(STORAGE_AUDIO);
  monitor.registerInput(audio);monitor.registerOutput(audio);
  audioToAAC.registerInput(audio);audioToAAC.registerOutput(aac);
  aacToMp4.registerInput(aac);aacToMp4.registerOutput(mp4);
  WiFi.begin(WIFI_SSID,WIFI_PASS);
}
void loop(){
  if(WiFi.status()!=WL_CONNECTED){
    if(state=="playing"){silence();noteIndex=-1;state="error";statusDetail="WiFi disconnected, playback stopped";}
    stopMonitor();
    if(millis()-lastWifi>5000){lastWifi=millis();WiFi.begin(WIFI_SSID,WIFI_PASS);}delay(40);return;
  }
  playbackTick();
  if(millis()-lastHeartbeat>1200)report();
  if(millis()-lastPoll>500){lastPoll=millis();poll();}
  if(state=="waiting" && millis()-waitStart>240000)errorState("AI wait timed out");
  if(state=="completed"||state=="stopped"||state=="error"){
    if((long)(millis()-quietUntil)>=0 && report()){state="listening";commandId="";statusDetail="";report();}
  }
  if(state=="listening"){
    if(!startMonitor()){errorState("Mic monitor failed");delay(500);return;}
    volume=audio.micLevel();
    hasVolume=volume>=0;
    if(volume>TRIGGER_VOL){if(capture())upload();}
  }
  delay(25);
}
