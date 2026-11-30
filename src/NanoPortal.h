// The setup page the board shows on its own "Nano-XXXX" hotspot (http://192.168.4.1).
// The app opens it with ?code=…&cloud=…&ssid=… so normally only the Wi-Fi password is typed here.
#pragma once
#include <Arduino.h>

static const char NANO_PORTAL_HTML[] PROGMEM = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Nano setup</title>
<style>
:root{--b:#4c7deb;--bg:#f6f8fc;--s:#fff;--l:#e2e7f0;--i:#111827;--m:#647084;--g:#22aa6e;--r:#dc4a5a}
@media(prefers-color-scheme:dark){:root{--bg:#0b0d12;--s:#15181f;--l:#282d3a;--i:#e7eaf0;--m:#8a93a3}}
*{box-sizing:border-box}body{margin:0;font:16px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--i);padding:24px 16px}
main{max-width:420px;margin:0 auto}h1{font-size:24px;margin:8px 0 4px}p{color:var(--m);margin:0 0 18px}
.card{background:var(--s);border:1px solid var(--l);border-radius:18px;padding:18px;display:grid;gap:14px}
label{font-size:14px;color:var(--m);display:grid;gap:6px}input,select{font:inherit;font-size:16px;color:var(--i);background:var(--s);border:1px solid var(--l);border-radius:12px;min-height:48px;padding:0 14px;width:100%}
.pw{position:relative}.pw button{position:absolute;right:6px;top:6px;height:36px;border:0;background:none;color:var(--b);font-weight:700}
.go{min-height:52px;border:0;border-radius:14px;background:var(--b);color:#fff;font:inherit;font-weight:700;font-size:16px}
.st{display:none;text-align:center;padding:10px;border-radius:12px}.ok{background:#22aa6e1f;color:var(--g)}.bad{background:#dc4a5a1f;color:var(--r)}.wait{background:#4c7deb1a;color:var(--b)}
.logo{width:44px;height:44px;border-radius:12px;background:linear-gradient(135deg,#4c7deb,#8b6cef);display:grid;place-items:center;color:#fff;font-weight:800;font-size:22px}
small{color:var(--m)}
</style></head><body><main>
<div class="logo">N</div><h1>Connect to your Wi-Fi</h1><p>This board will join your network and link itself to Nano Cloud.</p>
<form class="card" id="f">
<label>Wi-Fi network<select id="ssid"><option>Looking for networks…</option></select></label>
<label id="otherl" style="display:none">Network name<input id="other" autocomplete="off"></label>
<label>Password<span class="pw"><input id="pass" type="password" autocomplete="off" autocapitalize="none"><button type="button" id="eye">Show</button></span></label>
<label id="codel">Setup code (from the app)<input id="code" maxlength="12" autocapitalize="characters" style="letter-spacing:.15em;font-weight:700"></label>
<button class="go" id="go">Connect</button>
<div class="st" id="st"></div>
<small>Only 2.4 GHz networks work with this board.</small>
</form></main>
<script>
var q=new URLSearchParams(location.search),$=function(i){return document.getElementById(i)};
if(q.get('code')){$('code').value=q.get('code');$('codel').style.display='none'}
var want=q.get('ssid')||'';
function scan(){fetch('/scan').then(function(r){return r.json()}).then(function(l){
 if(!l.length&&!want){setTimeout(scan,2000);return}
 var s=$('ssid');s.innerHTML='';var seen={};
 l.forEach(function(n){if(seen[n.ssid])return;seen[n.ssid]=1;var o=document.createElement('option');o.value=n.ssid;o.textContent=n.ssid+(n.secure?' 🔒':'');s.appendChild(o)});
 if(want&&!seen[want]){var o=document.createElement('option');o.value=want;o.textContent=want+' (not in range?)';s.insertBefore(o,s.firstChild)}
 var x=document.createElement('option');x.value='__other';x.textContent='Other…';s.appendChild(x);
 if(want)s.value=want;$('pass').focus()}).catch(function(){setTimeout(scan,2000)})}
scan();
$('ssid').onchange=function(){$('otherl').style.display=this.value=='__other'?'grid':'none'};
$('eye').onclick=function(){var p=$('pass');p.type=p.type=='password'?'text':'password';this.textContent=p.type=='password'?'Show':'Hide'};
function show(c,t){var s=$('st');s.className='st '+c;s.style.display='block';s.textContent=t}
var MSG={wifi_password:"That Wi-Fi password didn't work. Check it (capital letters matter) and try again.",
 wifi_not_found:"The board can't see that network. Move it closer to the router, and make sure it's a 2.4 GHz network.",
 no_internet:"Joined your Wi-Fi but couldn't reach the internet.",cloud_unreachable:"Couldn't reach Nano Cloud from this network.",
 bad_code:"That setup code isn't valid any more. Start again in the app.",code_expired:"The setup code ran out of time. Start again in the app."};
function poll(){fetch('/state').then(function(r){return r.json()}).then(function(s){
 if(s.stage=='done'){show('ok','✓ Connected! Switch your phone back to your home Wi-Fi; the app will show your device.');return}
 if(s.stage=='failed'){show('bad',MSG[s.detail]||'Something went wrong. Try again.');$('go').disabled=false;return}
 show('wait',s.stage=='cloud'?'On your Wi-Fi ✓ Talking to Nano Cloud…':'Connecting to your Wi-Fi…');setTimeout(poll,1000)}).catch(function(){setTimeout(poll,1500)})}
$('f').onsubmit=function(e){e.preventDefault();var ss=$('ssid').value=='__other'?$('other').value:$('ssid').value;
 if(!ss||!$('code').value){show('bad','Pick a network and enter the setup code.');return}
 $('go').disabled=true;show('wait','Connecting to your Wi-Fi…');
 var b=new URLSearchParams();b.set('ssid',ss);b.set('pass',$('pass').value);b.set('code',$('code').value.toUpperCase());b.set('cloud',q.get('cloud')||'');
 fetch('/connect',{method:'POST',body:b}).then(function(){setTimeout(poll,1200)}).catch(function(){setTimeout(poll,1500)})};
</script></body></html>)HTML";
