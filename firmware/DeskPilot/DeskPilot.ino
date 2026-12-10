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
#if USE_BOARD_SPEAKER
class SpeakerAudio : public Audio {
public:
  bool canPlay() const {
    if (!_p_mmf_context) return false;
    auto* codec = static_cast<audio_ctx_t*>(_p_mmf_context->priv);
    return codec && codec->audio_inited && audio_get_tx_start_status(codec->audio);
  }

  void queuePcm(int16_t* samples, size_t count) {
    mm_queue_item_t frame{};
    frame.data_addr = reinterpret_cast<uint32_t>(samples);
    frame.size = count * sizeof(*samples);
    frame.type = AV_CODEC_ID_PCM_RAW;
    _p_mmf_context->module->handle(_p_mmf_context->priv, &frame, nullptr);
  }
};
SpeakerAudio audio;
#else
Audio audio;
#endif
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

#if USE_BOARD_SPEAKER
// AmebaPro2's mono 16-bit codec uses 640-byte PCM DMA pages.
constexpr size_t PCM_SAMPLES = 320;
constexpr unsigned long BUFFERED_FRAMES = 4;
int16_t pcm[PCM_SAMPLES];
unsigned long nextFrameAt = 0, speakerTailAt = 0;
uint32_t samplesInNote = 0, phase = 0;
bool speakerActive = false;

unsigned long frameMs() { return PCM_SAMPLES * 1000UL / configA._sampleRate; }

void feedSpeaker() {
  if (!speakerActive || noteIndex >= NOTE_COUNT) return;
  const unsigned long now = millis();
  const unsigned long period = frameMs();
  // After a network stall, refill the drained queue without sending a burst of late frames.
  if (static_cast<long>(now - nextFrameAt) > static_cast<long>(period)) nextFrameAt = now;
  const unsigned long limit = now + (BUFFERED_FRAMES - 1) * period;
  while (noteIndex < NOTE_COUNT && static_cast<long>(limit - nextFrameAt) >= 0) {
    for (auto& sample : pcm) {
      sample = 0;
      if (noteIndex >= NOTE_COUNT) continue;
      const uint32_t duration = configA._sampleRate * lengths[noteIndex] * 330 / 1000;
      const uint32_t audible = configA._sampleRate * lengths[noteIndex] * 280 / 1000;
      if (samplesInNote < audible) {
        const int32_t triangle = static_cast<int32_t>(phase < 32768 ? phase : 65535 - phase);
        const uint32_t ramp = configA._sampleRate / 200;
        const uint32_t edge = min(ramp, min(samplesInNote, audible - samplesInNote));
        sample = (triangle - 16384) * 8000 / 16384 * static_cast<int32_t>(edge) / static_cast<int32_t>(ramp);
        phase = (phase + (static_cast<uint32_t>(notes[noteIndex]) << 16) / configA._sampleRate) & 0xFFFF;
      }
      if (++samplesInNote == duration) {
        ++noteIndex;
        samplesInNote = phase = 0;
      }
    }
    audio.queuePcm(pcm, PCM_SAMPLES);
    nextFrameAt += period;
    // Wait for the queued frame and the codec's DMA pages before reporting completion.
    speakerTailAt = nextFrameAt + BUFFERED_FRAMES * period;
  }
}
#endif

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
#if USE_BOARD_SPEAKER
    feedSpeaker();
#endif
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
#if USE_BOARD_SPEAKER
  audio.muteSpk(1);
  speakerActive = false;
#else
  if(BUZZER_PIN>=0){
    if(BUZZER_ACTIVE) digitalWrite(BUZZER_PIN,BUZZER_ACTIVE_HIGH?LOW:HIGH);
    else noTone(BUZZER_PIN);
  }
#endif
}
void finish(const String& result,const String& reason){
  silence(); noteIndex=-1;state=result;statusDetail=reason;quietUntil=millis()+900;report();
}
void play(const String& id){
  stopMonitor();
  commandId=id;
#if USE_BOARD_SPEAKER
  if (!audio.canPlay()) { finish("error", "Speaker codec not running"); return; }
  audio.muteMic(1);
  // Let any queued PCM from a replaced playback drain while muted.
  const long drain = speakerTailAt ? static_cast<long>(speakerTailAt - millis()) : 0;
  if (drain > 0) delay(drain);
  nextFrameAt = millis();
  samplesInNote = phase = 0;
  noteIndex = 0;
  speakerActive = true;
  feedSpeaker();
  audio.muteSpk(0);
  state = "playing";
  statusDetail = "Speaker melody started";
  report();
#else
  if(BUZZER_PIN<0||BUZZER_ACTIVE){finish("error","Set PWM pin and use passive buzzer");return;}
  audio.muteMic(1);
  state="playing";statusDetail="PWM melody started";
  noteIndex=0;nextNote=millis();
  // Start actual PWM before reporting playing.
  tone(BUZZER_PIN,notes[0],lengths[0]*280);nextNote=millis()+lengths[0]*330;noteIndex=1;report();
#endif
}
void playbackTick(){
#if USE_BOARD_SPEAKER
  feedSpeaker();
  if (speakerActive && noteIndex == NOTE_COUNT && static_cast<long>(millis() - speakerTailAt) >= 0) {
    finish("completed", "Speaker melody sequence completed");
  }
#else
  if(noteIndex<0 || (long)(millis()-nextNote)<0) return;
  if(noteIndex>=NOTE_COUNT){finish("completed","PWM melody sequence completed");return;}
  tone(BUZZER_PIN,notes[noteIndex],lengths[noteIndex]*280);
  nextNote=millis()+lengths[noteIndex]*330;noteIndex++;
#endif
}
void poll(){
  String body;
  if(!beginRequest("GET","/api/hardware/next","",0)||!response(body)){client.stop();return;}
  JsonDocument d;if(deserializeJson(d,body))return;
  if(d["command"].is<const char*>()){
    String cmd=d["command"].as<const char*>(), id=d["id"].as<const char*>();
    if(cmd=="STOP_MUSIC"){if(state=="playing"){finish("stopped","Playback interrupted");}commandId=id;finish("stopped","Audio output stopped");}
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
#if !USE_BOARD_SPEAKER
  if(BUZZER_PIN>=0){pinMode(BUZZER_PIN,OUTPUT);silence();}
#endif
  audio.configAudio(configA);audio.begin();audio.muteSpk(1);
#if USE_BOARD_SPEAKER
  audio.setSpkGain(55);
#endif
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
  delay(USE_BOARD_SPEAKER && state=="playing" ? 2 : 25);
}
