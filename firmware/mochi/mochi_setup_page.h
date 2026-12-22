// Mochi's Wi-Fi and AI keys page, served by the cube (kept in its own file so the Arduino IDE leaves it alone)
#pragma once
// the Wi-Fi and AI keys page (opens by itself when your phone joins "Mochi-setup")
const char SETUP_HTML[] PROGMEM = R"MOCHI(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Mochi Wi-Fi and keys</title>
<style>
:root{--bg:#0c0a08;--card:rgba(255,255,255,.055);--line:rgba(255,201,77,.16);--gold:#ffc94d;--ink:#f4eee4;--dim:#a39b8e;--red:#ff6f8f}
*{box-sizing:border-box}
body{margin:0;background:radial-gradient(900px 520px at 50% -12%,#4a3412 0,#0c0a08 62%) fixed,#0c0a08;color:var(--ink);font:16px/1.5 -apple-system,system-ui,"Segoe UI",sans-serif;padding:0 14px 40px;max-width:560px;margin:auto}
h1{font:700 40px/1.05 Georgia,"Times New Roman",serif;color:var(--gold);margin:22px 0 2px}
h2{font:700 20px/1.25 Georgia,serif;color:var(--gold);margin:0 0 10px}
.sub{color:var(--dim);font-size:14px;margin-bottom:6px}
.card{background:var(--card);border:1px solid var(--line);border-radius:20px;padding:16px;margin:12px 0;backdrop-filter:blur(14px);-webkit-backdrop-filter:blur(14px)}
button{font:inherit;color:var(--ink);background:rgba(255,255,255,.08);border:1px solid var(--line);border-radius:14px;padding:10px 14px;min-height:44px;cursor:pointer}
button.pri{background:var(--gold);color:#1a1206;border-color:var(--gold);font-weight:600}
.net{display:flex;justify-content:space-between;align-items:center;width:100%;margin:6px 0;text-align:left}
.net small{color:var(--dim)}
input[type=text],input[type=password]{font:inherit;font-size:16px;color:var(--ink);background:rgba(0,0,0,.35);border:1px solid var(--line);border-radius:12px;padding:10px 12px;min-height:44px;width:100%;margin:6px 0}
label{color:var(--dim);font-size:14px;display:flex;gap:8px;align-items:center;margin:4px 0 12px}
.row{display:flex;gap:8px;flex-wrap:wrap}
.big{font:700 26px/1.2 Georgia,serif;color:var(--gold);word-break:break-all}
.err{color:var(--red);margin:6px 0}
small,.dim{color:var(--dim)}
a{color:var(--gold)}
.hide{display:none}
label.k{display:block;color:var(--ink);font-size:15px;margin:12px 0 0}
label.k a{font-size:13px;margin-left:8px}
.ks{font-size:14px;color:var(--dim);margin:0 0 4px}
.ks.good{color:#9fe0a0}.ks.bad{color:var(--red)}
.ks a{margin-left:10px}
button:disabled{opacity:.45}
</style></head><body>
<h1>Mochi</h1><div class="sub" id="top">Let's get Mochi on your Wi-Fi.</div>

<div class="card hide" id="online"><h2>Mochi is online</h2>
 <p>On <b id="onssid"></b>. Mochi's phone app is at:</p>
 <p class="big" id="addr"></p>
 <p class="dim">Switch your phone back to that Wi-Fi first, then open the address. Mochi also shows it as a code to scan: hold the screen for the menu, then tap Phone app.</p>
 <div class="row"><button class="pri" id="copy">Copy address</button><button id="change">Change Wi-Fi</button></div>
</div>

<div class="card" id="pick"><h2>Pick your Wi-Fi</h2>
 <small>Mochi can only use 2.4 GHz Wi-Fi.</small>
 <div id="nets"><p class="dim">Looking around...</p></div>
 <div class="row"><button id="rescan">Look again</button><button id="other">Mine isn't listed</button></div>
</div>

<div class="card hide" id="form"><h2 id="ftitle">Your Wi-Fi</h2>
 <input type="text" id="ssid" placeholder="Wi-Fi name" autocomplete="off" autocapitalize="none" spellcheck="false">
 <input type="password" id="pw" placeholder="Wi-Fi password" autocomplete="current-password" autocapitalize="none" spellcheck="false">
 <label><input type="checkbox" id="show"> Show password</label>
 <div class="err" id="err"></div>
 <div class="row"><button class="pri" id="go">Connect Mochi</button><button id="back">Back</button></div>
 <p class="dim">The password stays on Mochi. It is only used to join your Wi-Fi.</p>
</div>

<div class="card hide" id="wait"><h2>Joining <span id="wname"></span>...</h2>
 <p class="dim">This takes up to 20 seconds. Your phone may drop off Mochi's Wi-Fi for a moment while Mochi switches; that's normal. Mochi's screen shows how it went too.</p>
</div>

<div class="card" id="keys"><h2>AI keys</h2>
 <p class="dim">For Mochi's camera and chat features. Keys stay on Mochi; this page only ever shows their last 4 characters.</p>
 <label class="k">Groq <a href="https://console.groq.com/keys" target="_blank" rel="noopener">get a free key</a></label>
 <input type="password" id="kg" placeholder="gsk_..." autocomplete="off" autocapitalize="none" spellcheck="false">
 <div class="ks" id="sg"></div>
 <label class="k">Gemini <a href="https://aistudio.google.com/apikey" target="_blank" rel="noopener">get a free key</a></label>
 <input type="password" id="km" placeholder="AIza..." autocomplete="off" autocapitalize="none" spellcheck="false">
 <div class="ks" id="sm"></div>
 <div class="err" id="kerr"></div>
 <div class="row"><button class="pri" id="ksave">Save keys</button><button id="kcheck">Check them</button></div>
</div>

<p class="dim" style="text-align:center"><a href="/app">Open Mochi's app</a></p>

<script>
const $=id=>document.getElementById(id);
const show=(...ids)=>{['online','pick','form','wait'].forEach(i=>$(i).classList.toggle('hide',!ids.includes(i)))};
let joining=false,joinStart=0,tries=0,picked=null,picking=false;
async function j(u,o){const r=await fetch(u,o);return r.json()}
function netRow(n){const b=document.createElement('button');b.className='net';const s=document.createElement('span');s.textContent=n.s;
 const q=document.createElement('small');q.textContent=(n.r>-60?'strong':n.r>-72?'good':'weak')+(n.l?'':'  |  open');b.append(s,q);
 b.onclick=()=>choose(n.s,n.l);return b}
function choose(name,locked){picked=name;$('ftitle').textContent=name||'Your Wi-Fi';$('ssid').value=name||'';
 $('ssid').classList.toggle('hide',!!name);$('pw').classList.toggle('hide',locked===0);$('err').textContent='';show('form');
 setTimeout(()=>(name?$('pw'):$('ssid')).focus(),50)}
async function scan(){try{const d=await j('/api/scan');
  if(d.nets.length){$('nets').replaceChildren(...d.nets.map(netRow))}
  else{$('nets').innerHTML='<p class="dim">'+(d.busy||tries<6?'Looking around...':'No Wi-Fi found. Tap Look again.')+'</p>'}
  if((d.busy||!d.nets.length)&&tries++<10)setTimeout(scan,1500)}catch(e){setTimeout(scan,2500)}}
async function state(){try{const s=await j('/api/wifi');
  if(s.state==='up'&&!s.changing){$('onssid').textContent=s.ssid;$('addr').textContent='http://'+s.ip;
   if(joining&&Date.now()-joinStart>1500){joining=false;picking=false}
   if(!joining&&!picking){show('online');$('top').textContent='All set.'}}
  else if(joining&&s.state==='setup'&&s.why&&Date.now()-joinStart>2500){joining=false;choose(picked,1);$('ssid').value=s.ssid;$('err').textContent='Couldn\'t join: '+s.why}
  else if(!joining&&s.state!=='up'&&$('online').offsetParent){show('pick')}
 }catch(e){} setTimeout(state,joining?1200:3000)}
$('rescan').onclick=()=>{tries=0;$('nets').innerHTML='<p class="dim">Looking around...</p>';scan()};
$('other').onclick=()=>choose('',1);
$('back').onclick=()=>show('pick');
$('change').onclick=()=>{picking=true;show('pick');tries=0;scan()};
$('show').onchange=e=>{$('pw').type=e.target.checked?'text':'password'};
$('copy').onclick=()=>{const t=$('addr').textContent;(navigator.clipboard?navigator.clipboard.writeText(t):Promise.reject()).then(()=>$('copy').textContent='Copied',()=>{prompt('Copy this address',t)})};
$('go').onclick=async()=>{const s=$('ssid').value.trim(),p=$('pw').value;$('err').textContent='';
 if(!s){$('err').textContent='Type the Wi-Fi name.';return}
 try{const r=await j('/api/join',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams({s,p})});
  if(!r.ok){$('err').textContent=r.err;return}
  picked=s;$('pw').value='';$('wname').textContent=s;joining=true;joinStart=Date.now();show('wait')}
 catch(e){$('err').textContent='Mochi didn\'t answer. Is your phone still on Mochi-setup?'}};
function kline(id,name,k,online){const el=$(id);el.className='ks';el.textContent='';
 if(!k.set){el.textContent='No key yet.';return}
 const st={'1':'works','-1':name+' said no: check the key','-2':'couldn\'t reach '+name+' just now','-3':'checking...'}[String(k.ok)];
 el.textContent=(k.src==='code'?'From secrets.h':'Saved')+', ends in '+k.end+'  |  '+(st||(online?'not checked yet':'Mochi checks it once it\'s online'));
 if(k.ok==1)el.classList.add('good');if(k.ok==-1)el.classList.add('bad');
 if(k.src==='phone'){const a=document.createElement('a');a.href='#';a.textContent='Remove';
  a.onclick=e=>{e.preventDefault();if(confirm('Remove the '+name+' key from Mochi?'))keyPost('/api/keys/save',{clear:name.toLowerCase()})};el.append(a)}}
let kt=null;
async function keys(){try{const d=await j('/api/keys');kline('sg','Groq',d.groq,d.online);kline('sm','Gemini',d.gemini,d.online);
  $('kcheck').disabled=!d.online||!(d.groq.set||d.gemini.set);clearTimeout(kt);if(d.busy)kt=setTimeout(keys,1500);return d}catch(e){}}
async function keyPost(u,b){$('kerr').textContent='';
 try{const d=await j(u,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(b)});
  if(d.err)$('kerr').textContent=d.err;else{$('kg').value='';$('km').value=''}
  kline('sg','Groq',d.groq,d.online);kline('sm','Gemini',d.gemini,d.online);clearTimeout(kt);kt=setTimeout(keys,1200)}
 catch(e){$('kerr').textContent='Mochi didn\'t answer.'}}
$('ksave').onclick=()=>{const g=$('kg').value.trim(),m=$('km').value.trim();
 if(!g&&!m){$('kerr').textContent='Paste a key first.';return}
 if(g&&!g.startsWith('gsk_')&&!confirm('Groq keys usually start with gsk_. Save it anyway?'))return;
 if(m&&!m.startsWith('AIza')&&!confirm('Gemini keys usually start with AIza. Save it anyway?'))return;
 keyPost('/api/keys/save',{g,m})};
$('kcheck').onclick=()=>keyPost('/api/keys/check',{});
scan();state();keys();
</script></body></html>
)MOCHI";
