// =============================================================================
//  web.cpp — Server HTTP: stato, file, impostazioni JSON, OTA
// -----------------------------------------------------------------------------
//  Volutamente spartano: la usa solo Edo. Tutto in una pagina, nessuna
//  dipendenza esterna (funziona anche senza internet).
//
//  API
//    GET  /api/status                 stato del cubo (JSON)
//    GET  /api/config  POST /api/config   impostazioni (JSON)
//    GET  /api/files?dir=/scene       elenco file
//    POST /api/upload?dir=/scene      caricamento (multipart, campo "file")
//    POST /api/delete?path=/scene/x   cancellazione
//    POST /api/skip                   passa allo slot successivo
//    POST /api/message  (testo nel corpo)   prova un messaggio senza ntfy
//    POST /api/message-clear                toglie il messaggio attuale
//    POST /api/wifi-reset             dimentica il Wi-Fi (riparte col QR)
//    POST /api/reboot
//    GET/POST /update                 aggiornamento firmware (utente "admin")
// =============================================================================
#include "web.h"

#include <ESP8266HTTPUpdateServer.h>
#include <ESP8266WebServer.h>
#include <LittleFS.h>

#include "media.h"
#include "settings.h"

namespace web {

namespace {

ESP8266WebServer server(80);
ESP8266HTTPUpdateServer updater;
Hooks hooks;
File uploadFile;

const char PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="it"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Cubo</title>
<style>
  :root{--bg:#0d0d0d;--fg:#f2f2f2;--mut:#8c8c8c;--acc:#ffd66e;--card:#181818;--r:10px}
  *{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.45 system-ui,sans-serif}
  main{max-width:760px;margin:0 auto;padding:24px 16px 48px}h1{font-size:22px;margin:0 0 4px}
  h2{font-size:13px;letter-spacing:.08em;text-transform:uppercase;color:var(--acc);margin:28px 0 10px}
  .card{background:var(--card);border-radius:var(--r);padding:16px}.mut{color:var(--mut)}
  .row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
  button,input[type=file]{font:inherit}button{background:#2a2a2a;color:var(--fg);border:0;border-radius:8px;padding:8px 14px;cursor:pointer}
  button.acc{background:var(--acc);color:#111}button:hover{filter:brightness(1.15)}
  textarea{width:100%;min-height:340px;background:#0f0f0f;color:var(--fg);border:1px solid #2a2a2a;border-radius:8px;padding:10px;font:13px/1.4 ui-monospace,monospace}
  input[type=text]{flex:1;min-width:180px;background:#0f0f0f;color:var(--fg);border:1px solid #2a2a2a;border-radius:8px;padding:8px}
  table{width:100%;border-collapse:collapse}td{padding:6px 4px;border-bottom:1px solid #222}td:last-child{text-align:right}
  pre{margin:0;white-space:pre-wrap;font:13px/1.5 ui-monospace,monospace}
</style></head><body><main>
<h1>Cubo olografico</h1><div class="mut" id="ver"></div>

<h2>Stato</h2><div class="card"><pre id="status">…</pre>
<div class="row" style="margin-top:12px"><button onclick="post('/api/skip')">Avanti</button>
<button onclick="post('/api/reboot')">Riavvia</button>
<button onclick="if(confirm('Dimenticare il Wi-Fi? Il cubo ripartirà con il QR di configurazione.'))post('/api/wifi-reset')">Reset Wi-Fi</button>
<a href="/update"><button>Aggiorna firmware</button></a></div></div>

<h2>Prova un messaggio</h2><div class="card row">
<input type="text" id="msg" placeholder="es. BUSTINA STASERA?"><button class="acc" onclick="sendMsg()">Mostra</button><button onclick="clearMsg()">Cancella messaggio</button></div>

<h2>File</h2><div class="card">
<div class="row" style="margin-bottom:10px"><select id="dir" onchange="files()"><option>/scene</option><option>/scritte</option><option>/sys</option><option>/sys/boot</option></select>
<input type="file" id="up" multiple accept=".jpg,.jpeg,.gif,.mono"><button class="acc" onclick="upload()">Carica</button></div>
<table id="files"></table></div>

<h2>Impostazioni</h2><div class="card"><textarea id="cfg" spellcheck="false"></textarea>
<div class="row" style="margin-top:10px"><button class="acc" onclick="saveCfg()">Salva</button><span class="mut" id="cfgmsg"></span></div></div>
</main><script>
const $=id=>document.getElementById(id);
async function post(u,b){const r=await fetch(u,{method:'POST',body:b});return r.text()}
async function status(){try{const s=await (await fetch('/api/status')).json();$('ver').textContent='firmware '+s.version;
$('status').textContent=Object.entries(s).map(([k,v])=>k.padEnd(14)+' '+v).join('\n')}catch(e){}}
async function files(){const d=$('dir').value;const l=await (await fetch('/api/files?dir='+d)).json();
$('files').innerHTML=l.map(f=>`<tr><td>${f.name}</td><td class="mut">${(f.size/1024).toFixed(1)} KB</td><td><button onclick="del('${d}/${f.name}')">Elimina</button></td></tr>`).join('')||'<tr><td class="mut">vuota</td></tr>'}
async function del(p){if(confirm('Eliminare '+p+'?')){await post('/api/delete?path='+encodeURIComponent(p));files()}}
async function upload(){const d=$('dir').value;for(const f of $('up').files){const fd=new FormData();fd.append('file',f,f.name);
await fetch('/api/upload?dir='+d,{method:'POST',body:fd})}$('up').value='';files();status()}
async function loadCfg(){$('cfg').value=await (await fetch('/api/config')).text()}
async function saveCfg(){$('cfgmsg').textContent=await post('/api/config',$('cfg').value)}
async function clearMsg(){await post('/api/message-clear','');status()}
async function sendMsg(){await post('/api/message',$('msg').value);$('msg').value=''}
status();files();loadCfg();setInterval(status,5000);
</script></body></html>)HTML";

void sendOk(const String &msg = "ok") { server.send(200, "text/plain; charset=utf-8", msg); }

bool safePath(const String &p) {
  return p.startsWith("/") && p.indexOf("..") < 0 &&
         (p.startsWith("/scene") || p.startsWith("/scritte") || p.startsWith("/sys"));
}

void handleUpload() {
  HTTPUpload &up = server.upload();
  String dir = server.arg("dir");
  if (!safePath(dir)) return;
  if (up.status == UPLOAD_FILE_START) {
    String name = up.filename;
    int slash = name.lastIndexOf('/');
    if (slash >= 0) name = name.substring(slash + 1);
    if (name.length() > 28) name = name.substring(name.length() - 28);   // limite LittleFS
    LittleFS.mkdir(dir);
    uploadFile = LittleFS.open(dir + "/" + name, "w");
  } else if (up.status == UPLOAD_FILE_WRITE && uploadFile) {
    uploadFile.write(up.buf, up.currentSize);
  } else if (up.status == UPLOAD_FILE_END && uploadFile) {
    uploadFile.close();
  }
}

}  // namespace

void begin(const Hooks &h) {
  hooks = h;

  server.on("/", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", PAGE); });

  server.on("/api/status", HTTP_GET, [] { server.send(200, "application/json", hooks.statusJson()); });

  server.on("/api/config", HTTP_GET, [] { server.send(200, "application/json", settings::toJson()); });
  server.on("/api/config", HTTP_POST, [] {
    String err;
    if (!settings::fromJson(server.arg("plain"), err)) {
      server.send(400, "text/plain; charset=utf-8", err);
      return;
    }
    settings::save();
    if (hooks.onSettingsChanged) hooks.onSettingsChanged();
    sendOk("salvato");
  });

  server.on("/api/files", HTTP_GET, [] {
    String dir = server.arg("dir");
    if (!safePath(dir)) { server.send(400); return; }
    String json = "[";
    for (auto &p : media::list(dir.c_str())) {
      File f = LittleFS.open(p, "r");
      if (json.length() > 1) json += ",";
      json += "{\"name\":\"" + p.substring(dir.length() + 1) + "\",\"size\":" + String(f ? f.size() : 0) + "}";
      if (f) f.close();
    }
    server.send(200, "application/json", json + "]");
  });

  server.on("/api/upload", HTTP_POST, [] {
    if (hooks.onFilesChanged) hooks.onFilesChanged();
    sendOk();
  }, handleUpload);

  server.on("/api/delete", HTTP_POST, [] {
    String p = server.arg("path");
    if (!safePath(p) || p == "/sys/config.json") { server.send(400); return; }
    LittleFS.remove(p);
    if (hooks.onFilesChanged) hooks.onFilesChanged();
    sendOk();
  });

  server.on("/api/skip", HTTP_POST, [] { if (hooks.onSkip) hooks.onSkip(); sendOk(); });
  server.on("/api/message", HTTP_POST, [] {
    if (hooks.onTestMessage) hooks.onTestMessage(server.arg("plain"));
    sendOk();
  });
  server.on("/api/message-clear", HTTP_POST, [] {
    if (hooks.onClearMessage) hooks.onClearMessage();
    sendOk("messaggio cancellato");
  });
  server.on("/api/wifi-reset", HTTP_POST, [] {
    sendOk("Wi-Fi dimenticato, riavvio…");
    delay(300);
    if (hooks.onWifiReset) hooks.onWifiReset();
  });
  server.on("/api/reboot", HTTP_POST, [] {
    sendOk("riavvio…");
    delay(300);
    ESP.restart();
  });

  updater.setup(&server, "/update", "admin", gSettings.otaPassword);
  server.onNotFound([] { server.send(404, "text/plain", "non trovato"); });
  server.begin();
}

void loop() { server.handleClient(); }

}  // namespace web
