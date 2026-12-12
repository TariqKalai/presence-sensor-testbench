#pragma once
#include <Arduino.h>

static const char PAGE[] PROGMEM = R"HTML(<!doctype html><html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Banc de test C6</title>
<style>
:root{--bg:#0d1117;--card:#161b22;--line:#2b333d;--tx:#e6edf3;--mut:#8b949e;--ok:#3fb950;--ko:#f85149;--acc:#58a6ff}
*{box-sizing:border-box}body{margin:0;padding:16px;background:var(--bg);color:var(--tx);font:14px system-ui,sans-serif}
header{display:flex;justify-content:space-between;flex-wrap:wrap;gap:8px;max-width:1100px;margin:0 auto 12px}h1{font-size:18px;margin:0}
main{display:grid;grid-template-columns:repeat(auto-fit,minmax(300px,1fr));gap:12px;max-width:1100px;margin:auto}
section{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:12px}
h2{font-size:14px;margin:0 0 8px;display:flex;align-items:center;gap:8px}h2 label{margin-left:auto;font-weight:400;color:var(--mut)}
.dot{width:10px;height:10px;border-radius:50%;background:var(--ko)}.dot.ok{background:var(--ok)}
.big{font:700 32px ui-monospace,monospace}.mut{color:var(--mut);font-size:12px}
canvas{display:block;width:100%;background:#05070a;border-radius:8px}
button,select,input[type=number]{background:#21262d;color:var(--tx);border:1px solid var(--line);border-radius:6px;padding:6px 9px;font:inherit}
button{cursor:pointer}.row{display:flex;gap:8px;flex-wrap:wrap;margin-top:8px;align-items:center}
.bar{height:10px;background:#05070a;border-radius:5px;overflow:hidden}.bar i{display:block;height:100%;background:var(--acc);width:0}
code{word-break:break-all;font-size:12px}
</style></head><body>
<header><h1>Banc de test ESP32-C6</h1><span class="mut" id="sys">connexion…</span></header>
<main>
<section><h2><span class="dot ok"></span>Performances</h2>
<div class="big" id="cpu">-- %</div><div class="bar"><i id="cpub"></i></div><div class="mut" id="marge">--</div>
<div id="perf" style="margin-top:8px;line-height:1.7"></div>
<table id="tasks" style="width:100%;margin-top:8px;font-size:12px;border-collapse:collapse"></table></section>
<section><h2><span class="dot" id="d-cam"></span>Caméra thermique<label><input type="checkbox" data-k="cam" checked> active</label></h2>
<canvas id="th" width="420" height="420"></canvas>
<div class="row"><b id="mm">-- / -- °C</b><span class="mut" id="cam">--</span></div>
<div class="row">Débit <select id="rate"><option value="4">8 Hz</option><option value="5">16 Hz</option><option value="6">32 Hz</option><option value="7">64 Hz</option></select>
I2C <select id="clk"><option value="400000">400 kHz</option><option value="800000">800 kHz</option><option value="1000000">1 MHz</option></select></div>
<div class="row">Rotation <input type="number" id="rot" value="-40" style="width:70px"> ε <input type="number" id="em" value="0.95" step="0.01" min="0.1" max="1" style="width:70px">
<label><input type="checkbox" id="smooth" checked> lissage</label></div></section>

<section><h2><span class="dot" id="d-uwb"></span>UWB (tracker)<label><input type="checkbox" data-k="uwb" checked> actif</label></h2>
<div class="big" id="dist">--.-- m</div><div class="mut" id="uwb">--</div><canvas id="rad" width="360" height="360"></canvas>
<div class="mut">Une seule ancre : distance connue, direction inconnue.</div>
<div class="row"><button data-c="uwbinit">Réinitialiser le BU03</button></div></section>

<section><h2><span class="dot" id="d-led"></span>LEDs du BU03</h2><div class="mut">Allume la LED seule pendant 2 s.</div>
<div class="row"><button data-c="led" data-v="1">D1 battement</button><button data-c="led" data-v="2">D2 réception</button><button data-c="led" data-v="4">D3 recherche</button><button data-c="led" data-v="7">Toutes</button></div></section>

<section><h2><span class="dot" id="d-pir"></span>PIR (GPIO2)</h2><div class="big" id="pir">--</div><div class="mut" id="pirx">--</div>
<div class="row">Confirmer après <select id="pneed"><option value="1">1 (sans filtre)</option><option value="2">2 impulsions</option><option value="3">3 impulsions</option></select>
en <select id="pwin"><option value="5">5 s</option><option value="10">10 s</option><option value="20">20 s</option><option value="30">30 s</option></select></div>
<div class="mut">Un signal continu de 4 s confirme aussi.</div></section>

<section><h2><span class="dot" id="d-mic"></span>Microphone I2S<label><input type="checkbox" data-k="mic" checked> actif</label></h2>
<div class="big" id="db">-- dBFS</div><div class="bar"><i id="dbb"></i></div><div class="mut" id="peak">--</div></section>

<section><h2><span class="dot" id="d-scd"></span>SCD40<label><input type="checkbox" data-k="scd" checked> actif</label></h2>
<div class="big" id="co2">-- ppm</div><div id="th2">--</div><div class="mut" id="age">--</div></section>

<section><h2><span class="dot" id="d-radar"></span>Radar mmWave LD2410C</h2>
<div class="big" id="radv" style="font-size:24px">--</div><div class="mut" id="radi">--</div>
<div class="mut" style="margin-top:8px">Mouvement <b id="mev">0</b> %</div><div class="bar"><i id="rme"></i></div>
<div class="mut" style="margin-top:6px">Immobile <b id="sev">0</b> %</div><div class="bar"><i id="rse" style="background:#d29922"></i></div>
<canvas id="rhist" width="360" height="110" style="margin-top:10px"></canvas><div class="mut">Distance sur les 60 dernières secondes</div>
<div id="gatebox" hidden><canvas id="rgate" width="360" height="110" style="margin-top:8px"></canvas><div class="mut">Énergie par porte : mouvement (bleu), immobile (orange)</div></div>
<code id="hex"></code>
<div class="row"><button data-c="swap">Inverser RX / TX</button><label><input type="checkbox" id="reng"> mode ingénieur</label>
Debug série <select id="rdbg"><option value="0">off</option><option value="1">résumé</option><option value="2">brut</option></select></div>
<div class="mut">Le debug s'affiche dans le moniteur série. Touche « r » pour le changer depuis le clavier.</div></section>

<section><h2><span class="dot ok"></span>Bus I2C</h2><div class="mut">Attendu : 0x33 (caméra) et 0x62 (SCD40).</div><div class="big" id="scan" style="font-size:18px">--</div>
<div class="row"><button data-c="scan">Scanner</button></div></section>
<section><h2><span class="dot ok"></span>Veille (deep sleep)<label><input type="checkbox" id="auto"> automatique</label></h2>
<div class="big" id="left" style="font-size:20px">--</div><div class="mut" id="wakes"></div>
<div class="row">Sans mouvement pendant <select id="sdelay"><option value="30">30 s</option><option value="120">2 min</option><option value="300">5 min</option></select>
<button data-c="sleep">Dormir maintenant</button></div>
<div class="mut">La page est injoignable pendant la veille. Le PIR réveille la carte.</div></section>
</main>
<script>
const $=id=>document.getElementById(id), ctl=(k,v=0)=>fetch(`/ctl?k=${k}&v=${v}`).catch(()=>{});
document.querySelectorAll('[data-k]').forEach(e=>e.onchange=()=>ctl(e.dataset.k,e.checked?1:0));
document.querySelectorAll('[data-c]').forEach(e=>e.onclick=()=>ctl(e.dataset.c,e.dataset.v||0));
$('rate').onchange=e=>ctl('rate',e.target.value); $('clk').onchange=e=>ctl('clk',e.target.value);
const dot=(id,ok)=>$('d-'+id).classList.toggle('ok',!!ok);

// ---- Caméra : températures calculées ici, pas sur l'ESP32 ----
const T=new Float32Array(768); let C=null, seen=0, dirty=false;
function compute(sp,r){
  const [kVdd,vdd25,KvP,KtP,vP25,aP,gainEE,tgc,cpKv,cpKta,res,ksTa,ksTo,cpA0,cpA1,cpO0,cpO1]=C.s;
  const em=+$('em').value||0.95, dV=(r[810]-vdd25)/kVdd, dVdd=((2**res/4)*r[810]-vdd25)/kVdd;
  const art=r[800]/(r[800]*aP+r[768])*262144, ta=(art/(1+KvP*dV)-vP25)/KtP+25, dTa=ta-25, kg=gainEE/r[778];
  const cp=r[sp?808:776]*kg-(sp?cpO1:cpO0)*(1+cpKta*dTa)*(1+cpKv*dVdd);
  const ta4=(ta+273.15)**4, tr4=(ta-8+273.15)**4, taTr=tr4-(tr4-ta4)/em;
  for(let y=0;y<24;y++) for(let x=(y&1)^sp;x<32;x+=2){
    const p=y*32+x, os=r[p]*kg-C.o[p]*(1+C.kta[p]*dTa)*(1+C.kv[p]*dVdd);
    const v=(os-tgc*cp)/em, a=(C.a[p]-tgc*(sp?cpA1:cpA0))*(1+ksTa*dTa);
    if(!(a>0)) continue;
    const sx=ksTo*Math.sqrt(Math.sqrt(Math.abs(a*a*a*v+a*a*a*a*taTr)));
    const to=Math.sqrt(Math.sqrt(Math.abs(v/(a*(1-ksTo*273.15)+sx)+taTr)))-273.15;
    T[p]=Math.max(-40,Math.min(300,to));
  }
  seen|=1<<sp; dirty=true;
}
const off=document.createElement('canvas'); off.width=32; off.height=24;
const octx=off.getContext('2d'), img=octx.createImageData(32,24), th=$('th').getContext('2d');
function draw(){
  requestAnimationFrame(draw); if(!dirty||seen!==3) return; dirty=false;
  let lo=999,hi=-999; for(const t of T){if(t<lo)lo=t;if(t>hi)hi=t}
  for(let i=0;i<768;i++){const x=Math.max(0,Math.min(1,(T[i]-lo)/Math.max(.5,hi-lo)));
    img.data.set([255*Math.min(1,1.5*x),255*Math.max(0,1.5*x-.5),255*Math.max(0,1-Math.abs(2*x-.7)),255],i*4)}
  octx.putImageData(img,0,0);
  th.clearRect(0,0,420,420); th.save(); th.translate(210,210); th.rotate((+$('rot').value||0)*Math.PI/180);
  th.imageSmoothingEnabled=$('smooth').checked; th.drawImage(off,-168,-126,336,252); th.restore();
  $('mm').textContent=`${lo.toFixed(1)} / ${hi.toFixed(1)} °C`;
}
async function stream(){
  try{
    const c=await fetch('/calib'); if(!c.ok) throw 0;
    const f=new Float32Array(await c.arrayBuffer());
    C={s:f.subarray(0,17),a:f.subarray(17,785),o:f.subarray(785,1553),kta:f.subarray(1553,2321),kv:f.subarray(2321,3089)};
    const rd=(await fetch(`http://${location.hostname}:81/`)).body.getReader();
    let buf=new Uint8Array(0);
    for(;;){
      const {value,done}=await rd.read(); if(done) break;
      const m=new Uint8Array(buf.length+value.length); m.set(buf); m.set(value,buf.length);
      let i=0; for(;m.length-i>=1668;i+=1668) compute(m[i]&1,new Int16Array(m.slice(i+4,i+1668).buffer));
      buf=m.slice(i);
    }
  }catch(e){}
  setTimeout(stream,1500);
}

// ---- UWB ----
const rg=$('rad').getContext('2d');
function radar(d){
  const max=d===null?5:[5,10,25,50,100,300].find(v=>v>=d)||300;
  rg.clearRect(0,0,360,360); rg.strokeStyle='#2b333d'; rg.fillStyle='#8b949e'; rg.lineWidth=1;
  for(let i=1;i<=5;i++){rg.beginPath();rg.arc(180,180,i*34,0,7);rg.stroke();rg.fillText(max*i/5+' m',184,178-i*34)}
  rg.fillStyle='#58a6ff'; rg.fillRect(175,175,10,10);
  if(d!==null){rg.strokeStyle='#3fb950';rg.lineWidth=4;rg.beginPath();rg.arc(180,180,Math.max(0,d)/max*170,0,7);rg.stroke()}
}

// ---- État ----
let first=true;
async function status(){
  try{
    const j=await(await fetch('/status',{signal:AbortSignal.timeout(2000)})).json(), {cam,uwb,pir,mic,scd,sys}=j;
    if(first){first=false; $('rate').value=cam.rate; document.querySelectorAll('[data-k]').forEach(e=>e.checked=!!j[e.dataset.k].on)}
    if(document.activeElement!==$('clk')) $('clk').value=cam.khz*1000;
    dot('cam',cam.ok); $('cam').textContent=cam.ok?`${cam.fps} sous-pages/s (${(cam.fps/2).toFixed(1)} images/s) · lecture ${cam.ms} ms · ${cam.khz} kHz · ${cam.err} erreurs`:'caméra non détectée';
    dot('uwb',uwb.link); dot('led',uwb.ok);
    $('dist').textContent=uwb.link?uwb.d.toFixed(2)+' m':'--.-- m';
    $('uwb').textContent=!uwb.ok?'BU03 non initialisé':(uwb.link?'ancre trouvée':'recherche de l’ancre…')+` · ${uwb.n} réussies, ${uwb.fail} échecs`;
    radar(uwb.link?uwb.d:null);
    dot('pir',pir.p); $('pir').textContent=pir.p?'PRÉSENCE':pir.v?'à confirmer…':'calme';
    $('pirx').textContent=`signal brut ${pir.v?'haut':'bas'} · ${pir.n} impulsions (dernière : ${pir.ms} ms)`+(pir.ago>=0?` il y a ${pir.ago} s`:'')+` · ${pir.false} faux réveils`;
    if(document.activeElement!==$('pneed')) $('pneed').value=pir.need; if(document.activeElement!==$('pwin')) $('pwin').value=pir.win;
    dot('mic',mic.ok&&mic.db>-89); $('db').textContent=mic.db+' dBFS'; $('dbb').style.width=Math.max(0,Math.min(100,(mic.db+75)/.75))+'%'; $('peak').textContent='crête '+mic.peak+' dBFS';
    dot('scd',scd.ok&&scd.data); $('co2').textContent=scd.data?scd.co2+' ppm':'-- ppm'; $('th2').textContent=scd.data?`${scd.t} °C · ${scd.h} % HR`:'';
    $('age').textContent=!scd.ok?'non détecté':scd.data?`mesure d’il y a ${scd.age} s`:'première mesure dans quelques secondes';
    $('scan').textContent=sys.scan||'--';
    $('sys').textContent=`RAM ${sys.heap} Ko · puce ${sys.temp} °C · actif ${sys.up} s · Wi-Fi ${sys.rssi} dBm`;
  }catch(e){$('sys').textContent='carte injoignable'}
  setTimeout(status,250);
}
async function perf(){
  try{
    const p=await(await fetch('/stats',{signal:AbortSignal.timeout(2000)})).json();
    if(p.cpu!==undefined){
      $('cpu').textContent='CPU '+p.cpu.toFixed(0)+' %';
      $('cpub').style.width=p.cpu+'%'; $('cpub').style.background=p.cpu>85?'var(--ko)':p.cpu>60?'#d29922':'var(--ok)';
      $('marge').textContent=`marge ${(100-p.cpu).toFixed(0)} % à ${p.mhz} MHz`;
      $('perf').innerHTML=`Caméra : ${p.got} / ${p.want} sous-pages/s · bus I2C occupé ${p.bus} %<br>`+
        `Flux web : ${p.sent} envois/s · ${p.kbs} Ko/s<br>UWB : ${p.uwbHz} mesures/s · échange ${p.uwbMs} ms<br>`+
        `Pire tour de boucle : ${p.loop} ms<br>RAM libre ${p.heap} Ko (min. ${p.min}, plus grand bloc ${p.block})<br>`+
        `Programme ${p.flash} / ${p.flashMax} Ko`;
      $('tasks').innerHTML='<tr class="mut"><td>Tâche</td><td>CPU</td><td>Pile libre (octets)</td></tr>'+
        p.tasks.sort((a,b)=>b[1]-a[1]).map(t=>`<tr><td>${t[0]}</td><td>${t[1]} %</td><td>${t[2]}</td></tr>`).join('');
    }
  }catch(e){}
  setTimeout(perf,1000);
}
$('pneed').onchange=e=>ctl('pirneed',e.target.value); $('pwin').onchange=e=>ctl('pirwin',e.target.value);
$('auto').onchange=e=>ctl('autosleep',e.target.checked?1:0); $('sdelay').onchange=e=>ctl('sleepdelay',e.target.value);
async function pwr(){
  try{
    const p=await(await fetch('/power',{signal:AbortSignal.timeout(2000)})).json();
    $('auto').checked=!!p.auto; if(document.activeElement!==$('sdelay')) $('sdelay').value=p.delay;
    $('left').textContent=p.left?`veille dans ${p.left} s`:'veille désactivée';
    $('wakes').textContent=`${p.wakes} réveils par le PIR`;
  }catch(e){$('left').textContent='carte endormie ou injoignable'}
  setTimeout(pwr,1000);
}

$('reng').onchange=e=>ctl('radareng',e.target.checked?1:0); $('rdbg').onchange=e=>ctl('radardbg',e.target.value);
const RS=['personne','mouvement','immobile','mouvement + immobile'], hist=[];
const hc=$('rhist').getContext('2d'), gc=$('rgate').getContext('2d');
function drawHist(){
  hc.clearRect(0,0,360,110); const vals=hist.filter(h=>h), max=Math.max(300,Math.ceil(Math.max(0,...vals.map(h=>h.d))/100)*100);
  hc.strokeStyle='#2b333d'; hc.fillStyle='#8b949e'; hc.lineWidth=1;
  for(let i=0;i<=2;i++){const y=5+i*50; hc.beginPath(); hc.moveTo(0,y); hc.lineTo(360,y); hc.stroke(); hc.fillText((max*(1-i/2)/100).toFixed(1)+' m',2,y+10)}
  hist.forEach((h,i)=>{ if(!h) return; hc.fillStyle=h.t===1?'#58a6ff':h.t===2?'#d29922':'#3fb950'; hc.fillRect(i*1.5,5+100*(1-Math.min(h.d,max)/max)-1,2,3)});
}
function drawGates(r){
  gc.clearRect(0,0,360,110);
  for(let i=0;i<9;i++){ const x=i*40+4; gc.fillStyle='#58a6ff'; gc.fillRect(x,95-r.gm[i]*0.9,15,r.gm[i]*0.9);
    gc.fillStyle='#d29922'; gc.fillRect(x+16,95-r.gs[i]*0.9,15,r.gs[i]*0.9); gc.fillStyle='#8b949e'; gc.fillText(String(i),x+12,108)}
}
async function radarPoll(){
  try{
    const r=await(await fetch('/radar',{signal:AbortSignal.timeout(2000)})).json();
    dot('radar',r.valid);
    $('radv').textContent=!r.live?'silence':!r.valid?'trames illisibles':r.pres?(RS[r.target]||'présence (maintien)'):'personne';
    $('radi').textContent=!r.live?`aucun octet reçu · ${r.swap?'RX=11 TX=10':'RX=10 TX=11'} : essaie « Inverser RX / TX »`:
      !r.valid?`${r.bytes} octets, ${r.bad} rejetés : vérifie le débit (256000) et le câblage`:
      `${r.det} cm`+(r.target?` · ${['','se rapproche','s’éloigne'][r.trend]||'stable'}`.replace(' · stable',' · stable'):'')+
      ` · mouvement ${r.move} cm, immobile ${r.still} cm · dernière cible il y a ${r.ago<0?'--':r.ago} s · ${r.frames} trames`;
    $('mev').textContent=r.me; $('rme').style.width=r.me+'%'; $('sev').textContent=r.se; $('rse').style.width=r.se+'%';
    hist.push(r.valid&&r.target?{d:r.det,t:r.target}:null); if(hist.length>240) hist.shift(); drawHist();
    $('gatebox').hidden=!r.eng; if(r.eng) drawGates(r);
    $('hex').textContent=r.hex;
    if(document.activeElement!==$('reng')) $('reng').checked=!!r.eng;
    if(document.activeElement!==$('rdbg')) $('rdbg').value=r.dbg;
  }catch(e){}
  setTimeout(radarPoll,250);
}
radar(null); draw(); stream(); status(); perf(); pwr(); radarPoll();
</script></body></html>)HTML";
