// The page served by the Wi-Fi portal.
#pragma once
static const char kPortalPage[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>EZREAD</title>
<style>
:root{--paper:#f6f3ec;--ink:#1c1b19;--soft:#6b675f;--line:#d8d2c4;--accent:#9b2c2c}
*{box-sizing:border-box}
body{margin:0;background:var(--paper);color:var(--ink);font:16px/1.5 -apple-system,"Segoe UI",Roboto,sans-serif}
main{max-width:640px;margin:0 auto;padding:28px 20px 60px}
h1{font:700 2.4rem/1 Georgia,"Times New Roman",serif;margin:0 0 4px;letter-spacing:.5px}
h2{font:700 1.2rem Georgia,serif;margin:32px 0 10px}
.sub{color:var(--soft);margin:0 0 24px}
.drop{border:2px dashed var(--line);border-radius:12px;padding:28px 16px;text-align:center;background:#fffdf8;cursor:pointer}
.drop.on{border-color:var(--accent)}
.drop b{display:block;font:700 1.1rem Georgia,serif;margin-bottom:4px}
.btn{display:inline-block;margin-top:12px;background:var(--ink);color:var(--paper);border:0;border-radius:8px;padding:10px 18px;font-size:1rem;cursor:pointer}
.btn.ghost{background:transparent;color:var(--ink);border:1px solid var(--line)}
input[type=text],input[type=password]{width:100%;padding:10px;border:1px solid var(--line);border-radius:8px;background:#fffdf8;font-size:1rem;margin:4px 0 10px}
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
<h2>Home Wi-Fi</h2>
<p class="msg">Needed for news and updates. While this page is open you can also send books through this network. Pages opened that way ask for the 4-digit code shown on the reader (user name: ezread).</p>
<form id="wifi"><input type="text" name="ssid" id="ssid" placeholder="Network name" autocomplete="off">
<input type="password" name="pass" placeholder="Password">
<button class="btn ghost" type="submit">Save</button> <span class="msg" id="wmsg"></span></form>
<h2>News from AI apps</h2>
<p class="msg">EZREAD wakes up once a day, collects your briefing over your home Wi-Fi and shows it on the sleep screen.</p>
<form id="setup">
<label class="row"><input type="radio" name="source" value="0"> Off</label>
<label class="row"><input type="radio" name="source" value="1"> From a private mailbox</label>
<div class="sub2"><p class="msg">Let ChatGPT, Grok or Claude mail the briefing to this address. The subject becomes the title.</p>
<p class="copy"><code id="mail"></code><button type="button" class="link" data-copy="mail">Copy</button></p>
<p class="msg">Apps that can call a web address can post to:</p>
<p class="copy"><code id="box"></code><button type="button" class="link" data-copy="box">Copy</button></p>
<p class="msg">The mailbox is kept by the free service ntfy.sh for 12 hours. Whoever knows the address can read it and write to it, so don't share it and leave private matters out.</p></div>
<label class="row"><input type="radio" name="source" value="2"> From my own web address</label>
<div class="sub2"><input type="text" name="url" id="url" placeholder="https://example.com/briefing.json" autocomplete="off" autocapitalize="off">
<input type="password" name="urlKey" id="urlKey" placeholder="Key, if it needs one" autocomplete="off"></div>
<label class="row">Collect it at <input type="time" id="time" required></label>
<label class="row"><input type="checkbox" id="listen"> On the charger, also take news sent straight to the reader</label>
<div class="sub2"><p class="msg">For apps on your home network. They post to http://ezread.local/api/news with this key:</p>
<p class="copy"><code id="key"></code><button type="button" class="link" data-copy="key">Copy</button></p></div>
<h2>Updates</h2>
<label class="row"><input type="checkbox" id="auto"> Look for a new version once a day and install it while EZREAD sleeps</label>
<button class="btn ghost" type="submit">Save</button> <button class="link" type="button" id="renew">New address and key</button> <span class="msg" id="smsg"></span>
</form>
<footer id="ver"></footer>
</main><script>
const $=s=>document.querySelector(s);
function size(b){return b>1048576?(b/1048576).toFixed(1)+' MB':Math.max(1,Math.round(b/1024))+' KB'}
function esc(s){const d=document.createElement('div');d.textContent=s;return d.innerHTML}
async function load(){
 try{const r=await fetch('/api/info');const j=await r.json();
 $('#space').textContent=size(j.free)+' free of '+size(j.total);
 $('#ver').textContent=j.name+' '+j.version;
 if(j.ssid&&!$('#ssid').value)$('#ssid').value=j.ssid;
 if(j.home)$('#wmsg').textContent=j.home;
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
$('#wifi').onsubmit=async e=>{e.preventDefault();const r=await fetch('/api/wifi',{method:'POST',body:new FormData(e.target)});
 $('#wmsg').textContent=r.ok?'Saved. Joining…':'Could not save.';setTimeout(load,6000)};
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
 $('#listen').checked=j.listen;$('#auto').checked=j.autoUpdate;
 return j.home?'':' Save your home Wi-Fi above too.'}
fetch('/api/setup').then(r=>r.json()).then(fill).catch(()=>{});
async function setup(renew){const [h,m]=$('#time').value.split(':');
 const r=await fetch('/api/setup',{method:'POST',body:form({source:document.querySelector('[name=source]:checked').value,minute:h*60+ +m,url:$('#url').value,
  urlKey:$('#urlKey').value,listen:$('#listen').checked?1:0,autoUpdate:$('#auto').checked?1:0,renew:renew?1:0})});
 const j=await r.json();$('#smsg').textContent=r.ok?(renew?'Done. The old address and key no longer work.':'Saved.')+fill(j):j.error}
$('#setup').onsubmit=e=>{e.preventDefault();setup(false)};
$('#renew').onclick=()=>{if(confirm('Make a new mail address and key? Apps that use the old ones stop working.'))setup(true)};
for(const b of document.querySelectorAll('[data-copy]'))b.onclick=()=>{const r=document.createRange();r.selectNodeContents($('#'+b.dataset.copy));
 const s=getSelection();s.removeAllRanges();s.addRange(r);document.execCommand('copy');b.textContent='Copied';setTimeout(()=>b.textContent='Copy',1500)};
load();
</script></body></html>)HTML";
