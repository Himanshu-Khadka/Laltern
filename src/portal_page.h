// The page served by the Wi-Fi portal.
#pragma once
static const char kPortalPage[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Laltern</title>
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
footer{margin-top:40px;color:var(--soft);font-size:.85rem}
</style></head><body><main>
<h1>Laltern</h1>
<p class="sub">Send EPUB or TXT books to your reader.</p>
<label class="drop" id="drop"><b>Choose books</b>or drop them here
<input id="pick" type="file" accept=".epub,.txt" multiple hidden></label>
<ul class="q" id="queue"></ul>
<h2>On the reader</h2>
<p class="msg" id="space"></p>
<ul id="books"><li class="msg">Loading…</li></ul>
<h2>Home Wi-Fi</h2>
<p class="msg">Optional. Laltern also joins this network while the portal is open, so you can send books without switching networks. Pages opened that way ask for the 4-digit code shown on the reader (user name: laltern).</p>
<form id="wifi"><input type="text" name="ssid" id="ssid" placeholder="Network name" autocomplete="off">
<input type="password" name="pass" placeholder="Password">
<button class="btn ghost" type="submit">Save</button> <span class="msg" id="wmsg"></span></form>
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
load();
</script></body></html>)HTML";
