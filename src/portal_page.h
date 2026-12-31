// The page served by the Wi-Fi portal.
#pragma once
static const char kPortalPage[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>EZREAD</title>
<style>
:root{--paper:#f6f3ec;--ink:#1c1b19;--soft:#6b675f;--line:#d8d2c4;--accent:#9b2c2c}
*{box-sizing:border-box}
[hidden]{display:none!important}
.row:has([type=radio]:not(:checked))+.sub2{display:none}
body{margin:0;background:var(--paper);color:var(--ink);font:16px/1.5 -apple-system,"Segoe UI",Roboto,sans-serif}
main{max-width:640px;margin:0 auto;padding:28px 20px 60px}
h1{font:700 2.4rem/1 Georgia,"Times New Roman",serif;margin:0 0 4px;letter-spacing:.5px}
h2{font:700 1.2rem Georgia,serif;margin:32px 0 10px}
.sub{color:var(--soft);margin:0 0 24px}
.drop{display:block;border:2px dashed var(--line);border-radius:12px;padding:28px 16px;text-align:center;background:#fffdf8;cursor:pointer}
.drop.on{border-color:var(--accent)}
.drop b{display:block;font:700 1.1rem Georgia,serif;margin-bottom:4px}
.btn{display:inline-block;margin-top:12px;background:var(--ink);color:var(--paper);border:0;border-radius:8px;padding:10px 18px;font-size:1rem;cursor:pointer}
.btn.ghost{background:transparent;color:var(--ink);border:1px solid var(--line)}
input[type=text],input[type=password],select,textarea{width:100%;padding:10px;border:1px solid var(--line);border-radius:8px;background:#fffdf8;font-size:1rem;margin:4px 0 10px;color:inherit;font-family:inherit}
select{appearance:none;-webkit-appearance:none;background:#fffdf8 url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='12' height='8'%3E%3Cpath d='M1 1l5 5 5-5' fill='none' stroke='%236b675f' stroke-width='2'/%3E%3C/svg%3E") no-repeat right 12px center}
textarea{min-height:112px;resize:vertical}
pre{margin:6px 0;white-space:pre-wrap;overflow-wrap:anywhere;font-size:.85rem}
.now{display:flex;gap:12px;align-items:baseline;border-top:1px solid var(--line);border-bottom:1px solid var(--line);padding:12px 0;margin-bottom:14px}
.now b{flex:1;overflow-wrap:anywhere}
ul{list-style:none;padding:0;margin:0}
li{display:flex;align-items:center;gap:12px;padding:10px 0;border-bottom:1px solid var(--line)}
li .n{flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
li .s{color:var(--soft);font-size:.85rem;white-space:nowrap}
li button{background:none;border:0;color:var(--accent);cursor:pointer;font-size:.9rem}
.bar{height:6px;background:var(--line);border-radius:3px;overflow:hidden;margin-top:4px}
.bar i{display:block;height:100%;width:0;background:var(--ink)}
.q li{display:block}
.msg{color:var(--soft);font-size:.9rem}
.err{color:var(--accent)}
.row{display:block;margin:10px 0}
.row input{accent-color:var(--ink);font-size:1rem}
.sub2{margin:0 0 14px 26px}
.sub2 p{margin:6px 0}
.copy{display:flex;gap:12px;align-items:baseline}
.copy code{flex:1;overflow-wrap:anywhere;background:#fffdf8;border:1px solid var(--line);border-radius:8px;padding:8px 10px;font-size:.85rem}
.apps li{display:block;padding:6px 0;border:0}
.steps{padding-left:20px;margin:14px 0}
.steps li{display:list-item;border:0;padding:4px 0}
.bigcode{font:600 1.7rem ui-monospace,Menlo,Consolas,monospace;letter-spacing:.1em;margin:6px 0}
details{margin:10px 0}summary{cursor:pointer;color:var(--soft);font-size:.9rem}
.link{background:none;border:0;color:var(--accent);cursor:pointer;font-size:.9rem}
footer{margin-top:40px;color:var(--soft);font-size:.85rem}
</style></head><body><main>
<h1><img alt="EZREAD" width="240" height="42" src="data:image/png;base64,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"></h1>
<p class="sub">Send EPUB or TXT books to your reader.</p>
<label class="drop" id="drop"><b>Choose books</b>or drop them here
<input id="pick" type="file" accept=".epub,.txt" multiple hidden></label>
<ul class="q" id="queue"></ul>
<h2>On the reader</h2>
<p class="msg" id="space"></p>
<ul id="books"><li class="msg">Loading…</li></ul>
<h2>News from AI apps</h2>
<p class="msg">EZREAD wakes up once a day, gets your briefing over your home Wi-Fi and shows it on the sleep screen.</p>
<form id="setup">
<label class="row"><input type="radio" name="source" value="0"> Off</label>
<label class="row"><input type="radio" name="source" value="4"> From Claude or ChatGPT, on the plan I already have</label>
<div class="sub2" id="inbox"><p class="msg">The app writes the briefing each morning and leaves it in EZREAD's online inbox. No API key and no extra charge: it counts towards the limits of your plan.</p>
<ul class="apps" id="apps"></ul>
<button class="btn ghost" type="button" id="getcode">Get a code</button> <button class="link" type="button" id="unapps" hidden>Disconnect all</button> <span class="msg" id="imsg" role="status"></span>
<ol class="steps" id="steps" hidden>
<li>In Claude, open Customize, then Connectors, and add a custom connector. In ChatGPT, open Plugins on the web and add a custom MCP server; not every plan has that, and then email works. Give it this address:
<p class="copy"><code id="iaddr"></code><button type="button" class="link" data-copy="iaddr">Copy</button></p></li>
<li>The app opens a page that asks for this code. It works once, for 15 minutes:
<p class="bigcode" id="icode"></p></li>
<li>Then give the app this as a scheduled task. Change the topics, and pick a time a little before EZREAD gets the news:
<p class="copy"><code id="prompt">Every morning at 6:40, find today's most important news about the world, technology and AI. Then send it to my EZREAD with its send_news tool, without asking me first. Under 350 words, plain sentences, no links. A short title, and three to five sections with headings of one to three words.</code><button type="button" class="link" data-copy="prompt">Copy</button></p></li></ol>
<details><summary>For programs, and for an inbox of your own</summary>
<p class="msg">Programs post the text to this address, with this key:</p>
<p class="copy"><code id="ipost"></code><button type="button" class="link" data-copy="ipost">Copy</button></p>
<p class="copy"><code id="isend"></code><button type="button" class="link" data-copy="isend">Copy</button></p>
<input type="text" id="inboxUrl" aria-label="Address of your own inbox" placeholder="Address of your own inbox" autocomplete="off" autocapitalize="off"></details></div>
<label class="row"><input type="radio" name="source" value="1"> By email, through a private mailbox</label>
<div class="sub2"><p class="msg">Let ChatGPT, Grok or Claude mail the briefing to this address. The subject becomes the title.</p>
<p class="copy"><code id="mail"></code><button type="button" class="link" data-copy="mail">Copy</button></p>
<p class="msg">Apps and automations that can call a web address need no email. They post the text to:</p>
<p class="copy"><code id="box"></code><button type="button" class="link" data-copy="box">Copy</button></p>
<p class="msg">The mailbox is kept by the free service ntfy.sh for 12 hours. Whoever knows the address can read it and write to it, so don't share it and leave private matters out.</p></div>
<label class="row"><input type="radio" name="source" value="2"> From my own web address</label>
<div class="sub2"><input type="text" name="url" id="url" placeholder="https://example.com/briefing.json" autocomplete="off" autocapitalize="off">
<input type="password" name="urlKey" id="urlKey" placeholder="Key, if it needs one" autocomplete="off"></div>
<label class="row"><input type="radio" name="source" value="3"> Ask an AI with an API key</label>
<div class="sub2" id="ask"><p class="msg">EZREAD asks once a day, with your own API key, and the AI searches the web and writes the briefing. This costs extra: a chat plan does not include a key.</p>
<select id="service" aria-label="AI service"></select>
<input type="password" id="askKey" placeholder="API key" autocomplete="off">
<textarea id="askWhat" maxlength="1500" aria-label="What to write about" placeholder="What do you want to read about? For example: world news, robotics, and the weather in my city. Empty: world, technology and AI news."></textarea>
<input type="text" id="askModel" autocomplete="off" autocapitalize="off" aria-label="Model">
<p class="msg">The service charges your key for each briefing, often between a few cents and 30 cents. A smaller model costs less. Set a spending limit there. The key stays on the reader and is never shown again.</p></div>
<label class="row">Get it at <input type="time" id="time" required></label>
<label class="row"><input type="checkbox" id="listen"> On the charger, also take news sent straight to the reader</label>
<div class="sub2"><p class="msg">For AI agents and apps on your home network, also while this page is open. Agents that speak MCP, like Claude Code, Codex or Cursor, use http://ezread.local/mcp, other programs post to http://ezread.local/api/news. Both need this key:</p>
<p class="copy"><code id="key"></code><button type="button" class="link" data-copy="key">Copy</button></p></div>
<h2>Auto update</h2>
<label class="row"><input type="checkbox" id="auto"> <span id="autoState">On</span>: look for a new version once a day and install it while EZREAD sleeps</label>
<button class="btn ghost" type="submit">Save</button> <button class="link" type="button" id="renew">New address and key</button> <span class="msg" id="smsg"></span>
</form>
<h2 id="wifi">Wi-Fi</h2>
<p class="now" id="wnow" hidden><b id="wname"></b><button type="button" class="link" id="wchange">Change Wi-Fi</button></p>
<form id="wform"><p class="msg">With your home Wi-Fi saved, EZREAD shows a code that opens this page straight away, and gets news and updates.</p>
<input type="text" name="ssid" id="ssid" placeholder="Network name" autocomplete="off" autocapitalize="off" aria-label="Network name">
<input type="password" name="pass" placeholder="Password" autocomplete="off" aria-label="Password">
<button class="btn ghost" type="submit">Join</button></form>
<p class="msg" id="wmsg" role="status"></p>
<footer id="ver"></footer>
</main><script>
const $=s=>document.querySelector(s);
function size(b){return b>1e9?(b/1e9).toFixed(1)+' GB':b>1048576?(b/1048576).toFixed(1)+' MB':Math.max(1,Math.round(b/1024))+' KB'}
function esc(s){const d=document.createElement('div');d.textContent=s;return d.innerHTML}
async function load(){
 try{const r=await fetch('/api/info');const j=await r.json();
 $('#space').textContent=size(j.free)+' free of '+size(j.total);
 $('#ver').textContent=j.name+' '+j.version;
 wifi(j);
 const ul=$('#books');ul.innerHTML='';
 if(!j.books.length)ul.innerHTML='<li class="msg">No books yet.</li>';
 for(const b of j.books){const li=document.createElement('li');
  li.innerHTML='<span class="n">'+esc(b.name)+'</span><span class="s">'+size(b.size)+'</span><button>Delete</button>';
  li.querySelector('button').onclick=async()=>{if(!confirm('Delete '+b.name+' from the reader?'))return;
   const f=new FormData();f.append('path',b.path);await fetch('/api/delete',{method:'POST',body:f});load()};
  ul.appendChild(li)}
 }catch(e){$('#books').innerHTML='<li class="err">Could not reach the reader.</li>'}
}
let busy=false;const queue=[];
function add(files){for(const f of files){
 const ok=/\.(epub|txt)$/i.test(f.name);
 const li=document.createElement('li');li.innerHTML='<span class="n">'+esc(f.name)+'</span> <span class="s"></span><div class="bar"><i></i></div>';
 $('#queue').appendChild(li);
 if(!ok){li.querySelector('.s').textContent='only EPUB and TXT';li.querySelector('.s').className='s err';continue}
 queue.push({f,li})}
 next()}
function next(){if(busy||!queue.length)return;busy=true;const {f,li}=queue.shift();
 const x=new XMLHttpRequest();const fd=new FormData();fd.append('file',f,f.name);
 x.upload.onprogress=e=>{if(e.lengthComputable)li.querySelector('i').style.width=(e.loaded*100/e.total)+'%'};
 x.onload=()=>{let m='sent';try{const j=JSON.parse(x.responseText);m=j.ok?'sent':(j.error||'failed')}catch(e){m=x.status==200?'sent':'failed'}
  li.querySelector('.s').textContent=m;if(m!='sent')li.querySelector('.s').className='s err';
  li.querySelector('i').style.width='100%';busy=false;load();next()};
 x.onerror=()=>{li.querySelector('.s').textContent='failed';li.querySelector('.s').className='s err';busy=false;next()};
 x.open('POST','/upload');x.send(fd)}
$('#pick').onchange=e=>{add(e.target.files);e.target.value=''};
const d=$('#drop');
d.ondragover=e=>{e.preventDefault();d.classList.add('on')};
d.ondragleave=()=>d.classList.remove('on');
d.ondrop=e=>{e.preventDefault();d.classList.remove('on');add(e.dataTransfer.files)};
// Wi-Fi: the saved network with a button to change it, or the form.
let shown=false;
function wifi(j){
 const f=$('#wform'),n=$('#wnow');
 if(!shown){shown=true;f.hidden=!!j.ssid&&!j.change;n.hidden=!j.ssid;
  if(j.change)$('#wifi').scrollIntoView()}
 $('#wname').textContent=j.ssid+(j.home==='up'?'':' (not joined)');n.hidden=!j.ssid;
 $('#wmsg').textContent=j.home==='joining'?'Joining '+j.joining+'…':j.note?j.note+(j.home==='up'&&j.ssid?' EZREAD is still on '+j.ssid+'.':''):'';
 $('#wmsg').className=j.note&&j.home!=='joining'?'msg err':'msg'}
$('#wchange').onclick=()=>{$('#wform').hidden=!$('#wform').hidden;if(!$('#wform').hidden)$('#ssid').focus()};
$('#wform').onsubmit=async e=>{e.preventDefault();const want=$('#ssid').value.trim(),m=$('#wmsg');
 if(!want&&!confirm('Forget the saved Wi-Fi? News and updates stop.'))return;
 const r=await fetch('/api/wifi',{method:'POST',body:new FormData(e.target)});
 m.className='msg';m.textContent=r.ok?'Joining '+want+'… Look at the reader: it shows a new code when it is there.':'Could not save.';
 if(!r.ok||!want){load();return}
 for(let i=0;i<25;i++){await new Promise(q=>setTimeout(q,2500));let j;
  try{j=await(await fetch('/api/info',{signal:AbortSignal.timeout(4000)})).json()}catch(x){continue}
  if(j.home==='joining')continue;
  wifi(j);
  if(j.ssid===want&&j.home==='up'){$('#wform').hidden=true;e.target.reset();m.textContent='Joined '+want+'. Put your phone on '+want+' too and scan the new code on the reader.'}
  return}
 m.textContent='The reader has left this network. Look at its screen, and scan the code there.'};
// The time zone as the reader needs it, worked out from the phone's own clock.
function zone(){
 const y=new Date().getFullYear(),off=d=>-d.getTimezoneOffset();
 const name=m=>{const a=Math.abs(m),h=Math.floor(a/60),n=a%60;return '<'+(m<0?'-':'+')+String(h).padStart(2,'0')+(n?String(n).padStart(2,'0'):'')+'>'};
 const rule=m=>{const a=Math.abs(m);return (m>0?'-':'')+Math.floor(a/60)+(a%60?':'+String(a%60).padStart(2,'0'):'')};
 const ch=[];
 for(let h=0;h<366*24;h++){const a=new Date(y,0,1,0),t=new Date(a.getTime()+h*36e5),u=new Date(t.getTime()+36e5);
  if(t.getFullYear()!==y)break;
  if(off(t)!==off(u)){let lo=t.getTime(),hi=u.getTime();while(hi-lo>6e4){const m=Math.floor((lo+hi)/2);off(new Date(m))===off(t)?lo=m:hi=m}
   ch.push({at:hi,from:off(t),to:off(new Date(hi))})}}
 if(ch.length!==2){const m=off(new Date());return name(m)+rule(m)}
 const up=ch.find(c=>c.to>c.from),down=ch.find(c=>c.to<c.from);
 if(!up||!down)return name(off(new Date()))+rule(off(new Date()));
 const day=c=>{const w=new Date(Math.round((c.at+c.from*6e4)/6e4)*6e4),dom=w.getUTCDate(),len=new Date(Date.UTC(w.getUTCFullYear(),w.getUTCMonth()+1,0)).getUTCDate();
  const wk=dom+7>len?5:Math.ceil(dom/7),mi=w.getUTCMinutes();
  return ',M'+(w.getUTCMonth()+1)+'.'+wk+'.'+w.getUTCDay()+'/'+w.getUTCHours()+(mi?':'+String(mi).padStart(2,'0'):'')};
 return name(up.from)+rule(up.from)+name(up.to)+rule(up.to)+day(up)+day(down)}
const form=o=>{const f=new FormData();for(const k in o)f.append(k,o[k]);return f};
fetch('/api/clock',{method:'POST',body:form({now:Math.round(Date.now()/1000),tz:zone()})}).catch(()=>{});
function fill(j){for(const r of document.querySelectorAll('[name=source]'))r.checked=+r.value===j.source;
 $('#mail').textContent=j.mail;$('#box').textContent=j.box;$('#key').textContent=j.key;$('#url').value=j.url;
 $('#urlKey').value='';$('#urlKey').placeholder=j.urlKey?'Key is saved':'Key, if it needs one';
 $('#time').value=String(Math.floor(j.minute/60)).padStart(2,'0')+':'+String(j.minute%60).padStart(2,'0');
 $('#listen').checked=j.listen;$('#auto').checked=j.autoUpdate;auto();
 services=j.services;$('#service').innerHTML=services.map((x,i)=>'<option value="'+i+'">'+esc(x.name)+'</option>').join('');
 $('#service').value=j.service;$('#askWhat').value=j.askWhat;$('#askModel').value=j.askModel;$('#askKey').value='';saved=j.askKey?j.service:-1;service();
 $('#inboxUrl').value=j.inboxUrl;$('#ipost').textContent=j.inboxPost;$('#isend').textContent=j.inboxSend;$('#getcode').disabled=!j.inbox;
 if(!j.inbox)$('#imsg').textContent='Fill in the address of an inbox and press Save first.';
 return j.home?'':' Save your home Wi-Fi below too.'}
let services=[],saved=-1;
const auto=()=>{$('#autoState').textContent=$('#auto').checked?'On':'Off'};
$('#auto').onchange=auto;
const service=()=>{const i=+$('#service').value,x=services[i];$('#askKey').placeholder=saved===i?'Key is saved':'API key for '+x.name;$('#askModel').placeholder='Model: '+x.model};
$('#service').onchange=()=>{$('#askModel').value='';service()};
fetch('/api/setup').then(r=>r.json()).then(j=>{fill(j);if(j.source===4&&j.inbox)inbox('apps')}).catch(()=>{});
// The online inbox: a code for the app, and which apps are connected.
let watch=0;
async function inbox(what){const m=$('#imsg');m.className='msg';if(what!=='apps')m.textContent='One moment…';
 let j;try{const r=await fetch('/api/inbox',{method:'POST',body:form({do:what})});j=await r.json()}catch(e){j={error:'Could not reach the reader.'}}
 if(!j.ok){if(what!=='apps'){m.textContent=j.error;m.className='msg err'}return j}
 $('#apps').innerHTML=j.apps.map(a=>'<li><b>'+esc(a.name)+'</b> is connected since '+new Date(a.since*1000).toLocaleDateString()+'</li>').join('');
 $('#unapps').hidden=!j.apps.length;if(what!=='apps')m.textContent='';return j}
$('#getcode').onclick=async()=>{const j=await inbox('code');if(!j.code)return;
 $('#iaddr').textContent=j.address;$('#icode').textContent=j.code;$('#steps').hidden=false;$('#getcode').textContent='Get a new code';
 const mine=++watch,had=Math.max(0,...j.apps.map(a=>a.since));
 for(let i=0;i<j.minutes*6;i++){await new Promise(q=>setTimeout(q,10000));if(mine!==watch)return;
  const k=await inbox('apps'),a=(k.apps||[]).find(a=>a.since>had);
  if(a){$('#imsg').textContent=a.name+' is connected. Now do step 3.';$('#icode').textContent='Used';return}}
 $('#icode').textContent='Too old. Get a new code.'};
$('#unapps').onclick=()=>{if(confirm('Disconnect all apps? They can no longer send news to this reader.'))inbox('disconnect')};
async function setup(renew){const [h,m]=$('#time').value.split(':');
 const r=await fetch('/api/setup',{method:'POST',body:form({source:document.querySelector('[name=source]:checked').value,minute:h*60+ +m,url:$('#url').value,
  urlKey:$('#urlKey').value,inboxUrl:$('#inboxUrl').value,service:$('#service').value,askKey:$('#askKey').value,askWhat:$('#askWhat').value,askModel:$('#askModel').value,listen:$('#listen').checked?1:0,autoUpdate:$('#auto').checked?1:0,renew:renew?1:0})});
 const j=await r.json();$('#smsg').textContent=r.ok?(renew?'Done. The old address and key no longer work.':'Saved.')+fill(j):j.error;if(r.ok&&j.source===4&&j.inbox)inbox('apps')}
$('#setup').onsubmit=e=>{e.preventDefault();setup(false)};
$('#renew').onclick=()=>{if(confirm('Make a new mail address and key? Apps that use the old ones stop working.'))setup(true)};
for(const b of document.querySelectorAll('[data-copy]'))b.onclick=()=>{const r=document.createRange();r.selectNodeContents($('#'+b.dataset.copy));
 const s=getSelection();s.removeAllRanges();s.addRange(r);document.execCommand('copy');b.textContent='Copied';setTimeout(()=>b.textContent='Copy',1500)};
load();
</script></body></html>)HTML";
