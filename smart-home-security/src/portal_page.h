#pragma once
#include <pgmspace.h>
// Phone-style Wi-Fi settings page (served by the ESP32). Light/dark aware.
static const char PORTAL_HTML[] PROGMEM = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>Wi-Fi · Smart Home</title>
<style>
:root{--bg:#f2f2f7;--card:#fff;--tx:#000;--sub:#8e8e93;--line:#e5e5ea;--blue:#007aff;--red:#ff3b30;--green:#34c759;--amber:#ff9f0a}
@media(prefers-color-scheme:dark){:root{--bg:#000;--card:#1c1c1e;--tx:#fff;--sub:#98989f;--line:#38383a;--blue:#0a84ff;--red:#ff453a;--green:#30d158;--amber:#ff9f0a}}
[hidden]{display:none!important}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0;background:var(--bg);color:var(--tx);font:16px -apple-system,system-ui,"Segoe UI",Roboto,sans-serif;padding:env(safe-area-inset-top) 0 48px}
main{max-width:480px;margin:0 auto;padding:0 16px}
h1{font-size:34px;margin:28px 0 2px;letter-spacing:-.5px}
.sub{margin:0 0 8px;color:var(--sub);font-size:14px}
h2{font-size:13px;text-transform:uppercase;color:var(--sub);font-weight:500;margin:22px 16px 6px;display:flex;align-items:center;gap:10px}
h2 a{margin-left:auto;color:var(--blue);text-transform:none;font-size:15px;cursor:pointer}
.card{background:var(--card);border-radius:12px;overflow:hidden}
.row{display:flex;align-items:center;gap:10px;padding:13px 16px;border-top:1px solid var(--line);min-height:48px;width:100%;background:none;border-left:0;border-right:0;border-bottom:0;color:inherit;font:inherit;text-align:left}
.row:first-child{border-top:0}
.tap{cursor:pointer}.tap:active,button.row:active{background:var(--line)}
.grow{flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.val{margin-left:auto;color:var(--sub);display:flex;align-items:center}
.dot{width:9px;height:9px;border-radius:50%;display:inline-block;margin-right:8px;background:var(--sub)}
.dot.ok{background:var(--green)}.dot.warn{background:var(--amber)}.dot.bad{background:var(--red)}
.chk{color:var(--blue);font-weight:700;width:18px}
.bars{display:inline-flex;align-items:flex-end;gap:2px;height:16px}
.bars i{width:4px;background:var(--line);border-radius:1px}.bars i.on{background:var(--tx)}
.red{color:var(--red);justify-content:center;cursor:pointer}
.spin{width:14px;height:14px;border:2px solid var(--line);border-top-color:var(--sub);border-radius:50%;animation:s 1s linear infinite}
@keyframes s{to{transform:rotate(360deg)}}
.foot{color:var(--sub);font-size:13px;margin:10px 16px}
.empty{padding:16px;color:var(--sub);text-align:center}
.sheet{position:fixed;inset:0;background:rgba(0,0,0,.4);display:flex;align-items:flex-end;justify-content:center;z-index:9}
.panel{background:var(--bg);width:100%;max-width:480px;border-radius:16px 16px 0 0;padding:18px 16px calc(18px + env(safe-area-inset-bottom))}
.panel h3{margin:0 0 12px;text-align:center;font-size:17px}
.panel input{width:100%;border:0;background:var(--card);color:var(--tx);font:inherit;padding:13px 16px;border-top:1px solid var(--line);outline:0}
.panel input:first-of-type{border-top:0}
.msg{min-height:20px;margin:8px 4px;font-size:14px;color:var(--sub);text-align:center}
.btns{display:flex;gap:10px}
.btns button{flex:1;border:0;border-radius:12px;padding:14px;font:inherit;font-weight:600;cursor:pointer}
#go{background:var(--blue);color:#fff}#go:disabled{opacity:.5}
#cancel{background:var(--card);color:var(--tx)}
.toast{position:fixed;left:50%;bottom:30px;transform:translate(-50%,20px);background:#333;color:#fff;padding:10px 16px;border-radius:20px;font-size:14px;opacity:0;transition:.25s;pointer-events:none;max-width:90%;z-index:10}
.toast.show{opacity:1;transform:translate(-50%,0)}
</style></head><body><main>
<h1>Wi‑Fi</h1><p class="sub">Smart Home Security · Setup</p>

<h2>Status</h2>
<div class="card">
 <div class="row"><span>Wi‑Fi</span><span class="val"><i id="d1" class="dot"></i><b id="v1">…</b></span></div>
 <div class="row"><span>Cloud (Firebase)</span><span class="val"><i id="d2" class="dot"></i><b id="v2">…</b></span></div>
 <div class="row"><span>Signal</span><span class="val" id="v3">—</span></div>
 <div class="row"><span>IP address</span><span class="val" id="v4">—</span></div>
</div>

<div id="curWrap" hidden>
 <h2>My Network</h2>
 <div class="card">
  <div class="row tap" id="cur"><span class="chk">✓</span><span class="grow" id="curName"></span><span id="curBars"></span><span class="chk">›</span></div>
  <button class="row red" id="forget">Forget Network &amp; Password</button>
 </div>
</div>

<h2>Choose a Network <span class="spin" id="spin"></span><a id="rescan">Rescan</a></h2>
<div class="card" id="list"><div class="empty">Scanning…</div></div>
<p class="foot" id="foot"></p>
</main>

<div class="sheet" id="sheet" hidden><div class="panel">
 <h3 id="shTitle"></h3>
 <div class="card"><input id="ssidIn" placeholder="Network name" autocapitalize="none" autocomplete="off">
 <input id="pw" type="password" placeholder="Password" autocomplete="off"></div>
 <div class="msg" id="hint"></div><div class="msg" id="msg"></div>
 <div class="btns"><button id="cancel">Cancel</button><button id="go">Join</button></div>
</div></div>
<div class="toast" id="toast"></div>

<script>
const $=id=>document.getElementById(id);
let S={},target=null,joining=null,joinAt=0,lastErr='';
const j=async(u,o)=>(await fetch(u,o)).json();
function bars(r){const n=r>-55?4:r>-65?3:r>-75?2:1,w=document.createElement('span');w.className='bars';
 for(let i=1;i<=4;i++){const b=document.createElement('i');b.style.height=(4+i*3)+'px';if(i<=n)b.className='on';w.appendChild(b)}return w}
function toast(m){const t=$('toast');t.textContent=m;t.className='toast show';clearTimeout(toast.t);toast.t=setTimeout(()=>t.className='toast',3500)}
function dot(id,c){$(id).className='dot '+c}

function status(s){
 S=s;const on=s.state==='connected',cn=s.state==='connecting';
 $('v1').textContent=on?'Connected':cn?'Connecting…':'Not connected';dot('d1',on?'ok':cn?'warn':'bad');
 $('v2').textContent=s.cloud?'Online':'Offline';dot('d2',s.cloud?'ok':'bad');
 $('v3').textContent=on?s.rssi+' dBm':'—';$('v4').textContent=on?s.ip:'—';
 const name=s.ssid||s.saved;$('curWrap').hidden=!name;
 if(name){$('curName').textContent=name+(cn?' (connecting…)':'');const c=$('curBars');c.replaceChildren();if(on)c.appendChild(bars(s.rssi));$('forget').hidden=!s.saved}
 $('foot').textContent=s.ap?('Setup hotspot "'+s.apSsid+'" is on. It closes about a minute after Wi‑Fi connects. This page stays available at http://'+s.host+'.local')
  :'Tip: hold the BOOT button for 3 s to forget Wi‑Fi and reopen the hotspot.';
 if(s.error&&s.error!==lastErr){lastErr=s.error;toast(s.error)}if(!s.error)lastErr='';
 if(joining&&Date.now()-joinAt>1500&&!cn){
  if(on&&s.ssid===joining){toast('Connected to '+joining);closeSheet();joining=null;scan(true)}
  else if(s.error){$('msg').textContent=s.error;$('go').disabled=false;joining=null}
 }
}
async function poll(){
 try{status(await j('/api/status'))}
 catch(e){if(joining)$('msg').textContent='Device is switching networks… rejoin the hotspot if this page stops responding.'}
 setTimeout(poll,2000)}

function render(list){
 const box=$('list');box.replaceChildren();
 list.forEach(n=>{
  const r=document.createElement('div');r.className='row tap';
  const t=document.createElement('span');t.className='grow';t.textContent=n.ssid;
  const mark=document.createElement('span');mark.className='chk';mark.textContent=(S.state==='connected'&&S.ssid===n.ssid)?'✓':'';
  r.append(mark,t);if(n.secure){const l=document.createElement('span');l.textContent='🔒';r.appendChild(l)}
  r.appendChild(bars(n.rssi));r.onclick=()=>openSheet(n.ssid,n.secure,false);box.appendChild(r)});
 const o=document.createElement('div');o.className='row tap';o.innerHTML='<span class="chk"></span><span class="grow">Other…</span>';
 o.onclick=()=>openSheet('',true,true);box.appendChild(o);
 if(!list.length){const e=document.createElement('div');e.className='empty';e.textContent='No networks found';box.prepend(e)}}
async function scan(refresh){
 $('spin').hidden=false;
 try{const r=await j('/api/scan'+(refresh?'?refresh=1':''));render(r.networks||[]);if(r.scanning){setTimeout(()=>scan(false),1500);return}}catch(e){}
 $('spin').hidden=true}
$('rescan').onclick=()=>scan(true);
$('cur').onclick=()=>openSheet(S.ssid||S.saved,true,false);

function openSheet(ssid,secure,other){
 target={ssid,secure,other};$('shTitle').textContent=other?'Other Network':ssid;$('hint').textContent=(!other&&ssid===(S.saved||''))?'Forgot the password? Enter the new one and tap Join.':'';
 $('ssidIn').hidden=!other;$('ssidIn').value='';$('pw').value='';$('pw').hidden=!secure;
 $('msg').textContent='';$('go').disabled=false;$('sheet').hidden=false;(other?$('ssidIn'):$('pw')).focus()}
function closeSheet(){$('sheet').hidden=true}
$('cancel').onclick=closeSheet;
$('go').onclick=async()=>{
 const ssid=target.other?$('ssidIn').value.trim():target.ssid;
 if(!ssid){$('msg').textContent='Enter a network name';return}
 $('go').disabled=true;$('msg').textContent='Connecting…';joining=ssid;joinAt=Date.now();
 try{await j('/api/connect',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams({ssid,pass:$('pw').value})})}catch(e){}};

$('forget').onclick=async()=>{
 const b=$('forget');
 if(!b.dataset.arm){b.dataset.arm=1;b.textContent='Tap again to confirm';setTimeout(()=>{delete b.dataset.arm;b.textContent='Forget Network & Password'},3000);return}
 delete b.dataset.arm;b.textContent='Forget Network & Password';
 try{await j('/api/forget',{method:'POST'});toast('Network forgotten')}catch(e){}
 scan(true)};

poll();scan(true);
</script></body></html>)HTML";
