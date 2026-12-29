#ifndef WATCHDOG_PAGINAS_H
#define WATCHDOG_PAGINAS_H
// Páginas fijas. Los datos los piden ellas mismas en JSON.
// ⚠️ ESTE ES EL ORIGINAL. El programa usa WatchdogPaginas.h, que sale de aquí comprimido:
// después de cambiar algo, ejecuta  python paginas/comprimir.py
#include <Arduino.h>

#define CABECERA_HTML "<!DOCTYPE html><html lang='es'><head><meta charset='UTF-8'><meta name='viewport' content='width=device-width,initial-scale=1'><link rel='stylesheet' href='/estilo.css?v5'>"
#define MENU_HTML "<nav class='nav'><a href='/'>🏠 Panel</a><a href='/dispositivos'>📡 Aparatos</a><a href='/botones'>🎛️ Botones</a><a href='/vigilar'>👁️ Qué se vigila</a><a href='/perifericos'>🧩 Periféricos</a><a href='/log'>📋 Registro</a><a href='/configWiFi'>📶 WiFi</a><a href='/config'>⚙️ Config</a><a href='/update'>⬆️ Actualizar</a><a href='/ayuda'>📖 Ayuda</a></nav>"

static const char CSS_FICHERO[] PROGMEM = R"css(
*{box-sizing:border-box;margin:0;padding:0}
body{font-family:'Segoe UI',system-ui,sans-serif;background:#0f172a;color:#e2e8f0;padding:12px;line-height:1.45;max-width:1200px;margin:auto}
h1{color:#38bdf8;text-align:center;font-size:1.45rem;margin:4px 0 10px}
h2{color:#fbbf24;font-size:1.05rem;margin:4px 0 12px;padding-bottom:8px;border-bottom:1px solid #334155}
a{color:#38bdf8}code{background:#0f172a;border:1px solid #334155;border-radius:4px;padding:1px 6px;color:#38bdf8;overflow-wrap:anywhere}
.sub{text-align:center;color:#94a3b8;font-size:.85rem;margin-bottom:12px}
.card{background:#1e293b;border:1px solid #334155;border-radius:14px;padding:16px;margin-bottom:14px}
.nav{display:flex;gap:8px;justify-content:center;flex-wrap:wrap;margin-bottom:14px}
.nav a{background:#1e293b;border:1px solid #334155;border-radius:10px;padding:9px 14px;color:#e2e8f0;text-decoration:none;font-size:.88rem;font-weight:600}
.nav a:hover{border-color:#38bdf8}
.btn,button{padding:10px 16px;border:0;border-radius:10px;font-weight:bold;cursor:pointer;font-size:.88rem;background:#475569;color:#fff}
button:disabled{opacity:.5;cursor:default}
.btn-blue{background:#0284c7}.btn-green{background:#15803d}.btn-gray{background:#475569}.btn-orange{background:#c2410c}.btn-red{background:#b91c1c}
.fila{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
.ip-bar{text-align:center;background:#1e293b;border:1px solid #334155;border-radius:10px;padding:9px;margin-bottom:12px;font-size:.85rem}
.ip-bar span{color:#4ade80;font-weight:bold}
.aviso,.ok-msg{padding:11px;border-radius:10px;text-align:center;margin-bottom:12px;font-size:.9rem}
.aviso{background:#451a03;border:1px solid #f97316;color:#fdba74}.ok-msg{background:#052e16;border:1px solid #22c55e;color:#4ade80}
label{display:block;font-size:.82rem;color:#94a3b8;margin:10px 0 0}
input,select{width:100%;padding:10px;margin-top:4px;background:#0f172a;border:1px solid #475569;border-radius:8px;color:#e2e8f0;font-size:.95rem}
input:focus,select:focus{outline:2px solid #38bdf8}
input[type=checkbox]{width:20px;height:20px;margin:0;accent-color:#38bdf8;flex:none}
.chk{display:flex;gap:10px;align-items:center;color:#e2e8f0;font-size:.92rem}
.form2{display:grid;grid-template-columns:repeat(auto-fit,minmax(290px,1fr));gap:4px 14px}
small,.nota{color:#94a3b8;font-size:.8rem}
.rejilla{display:grid;grid-template-columns:repeat(auto-fill,minmax(290px,1fr));gap:12px}
.ap{background:#1e293b;border:1px solid #334155;border-left:6px solid #64748b;border-radius:12px;padding:14px}
.ap.ok{border-left-color:#22c55e}.ap.azul{border-left-color:#38bdf8}.azul .e{color:#38bdf8}.gordo{flex:1;padding:14px}.ap.mal{border-left-color:#ef4444}.ap.med{border-left-color:#f59e0b}
.ap b.n{font-size:1.08rem;overflow-wrap:anywhere}.ap .e{font-weight:bold;margin:6px 0}.ap.duda{border-left:4px dashed #cbd5e1}.ap.duda .e{color:#e2e8f0}.ok .e{color:#4ade80}.mal .e{color:#f87171}.med .e{color:#fbbf24}
.ap dl{display:grid;grid-template-columns:auto 1fr;gap:2px 12px;font-size:.84rem;margin-bottom:10px}.ap dt{color:#94a3b8}.ap dd{overflow-wrap:anywhere}
details{border:1px solid #334155;border-radius:10px;padding:10px 14px;margin-bottom:10px;background:#1e293b}summary{cursor:pointer;font-weight:600;overflow-wrap:anywhere}
.tbl{overflow-x:auto}table{width:100%;border-collapse:collapse;font-size:.88rem}th{color:#38bdf8;text-align:left;padding:7px}td{padding:7px;border-top:1px solid #334155;vertical-align:top}
.malo{color:#f87171}
.mover{float:right;display:inline-flex;gap:4px;margin-left:8px}.mover button{padding:4px 9px;font-size:.8rem}
.asa{background:#334155;border-radius:8px;padding:4px 12px;cursor:grab;touch-action:none;user-select:none;-webkit-user-select:none}
.llevando{outline:2px dashed #38bdf8;opacity:.4}
.fantasma{position:fixed!important;z-index:9;pointer-events:none;margin:0!important;opacity:.95;box-shadow:0 12px 30px #000c;outline:2px solid #38bdf8}
.movible{cursor:grab;user-select:none;-webkit-user-select:none;-webkit-touch-callout:none}
.grupo{grid-column:1/-1;color:#fbbf24;font-size:1.1rem;font-weight:bold;border-bottom:2px solid #475569;padding:8px 4px;overflow-wrap:anywhere}
.grupo.ficha{border:1px solid #475569;background:#33290f;border-radius:10px;padding:8px 14px;margin-bottom:10px}.grupo.ficha input{width:auto;flex:1 1 130px;min-width:0;margin:0;font-weight:bold;color:#fbbf24}
.cab{display:flex;align-items:center;justify-content:center;gap:14px;margin-bottom:10px}.cab h1{margin:0}
#foto{width:2cm;height:2cm;object-fit:cover;border-radius:10px;border:1px solid #475569;cursor:zoom-in;flex:none}
#grande{position:fixed;inset:0;background:#000c;display:flex;align-items:center;justify-content:center;z-index:10}#grande img{width:min(90vw,90vh,480px);border-radius:14px}
[hidden]{display:none!important}
@media(max-width:600px){#foto{width:1.4cm;height:1.4cm}}
)css";

// Compara las IP como números (.9 antes que .10); los nombres van detrás y los vacíos al final
#define JS_POR_IP R"js(const claveIP=s=>/^\d+(\.\d+){3}$/.test(s)?'1'+s.split('.').map(n=>n.padStart(3,'0')).join('.'):s?'2'+s:'3';
const porIP=(a,b)=>claveIP(a.ip)<claveIP(b.ip)?-1:claveIP(a.ip)>claveIP(b.ip)?1:0;
)js"

// Ordena por IP dentro de cada grupo (los títulos, que tienen «g», no se mueven)
#define JS_GRUPOS R"js(function porGrupos(l){let r=[],t=[];const suelta=()=>{r.push(...t.sort(porIP));t=[]};l.forEach(x=>{if(x.g!=null){suelta();r.push(x)}else t.push(x)});suelta();return r}
)js"

// Arrastrar tarjetas: con el ratón desde cualquier parte; con el dedo, manteniéndolo
// pulsado (o al momento desde ☰). Se recolocan las vecinas y no la cogida: si se quitara
// de su sitio en la página, el dedo la soltaría.
#define JS_ARRASTRAR R"js(let llevando=false;
function movible(caja,t,puede,alAcabar){let mano=0;
const ver=()=>[...caja.children].filter(e=>!e.hidden);
const lleva=o=>{const v=ver(),i=v.indexOf(t),j=v.indexOf(o);if(j>i)for(let k=i+1;k<=j;k++)t.before(v[k]);else for(let k=i-1;k>=j;k--)t.after(v[k])};
t.addEventListener('touchmove',e=>{if(mano)e.preventDefault()},{passive:false});
t.addEventListener('contextmenu',e=>{if(mano)e.preventDefault()});
t.addEventListener('pointerdown',e=>{if(e.button||llevando||!puede())return;const asa=e.target.closest('.asa');const n=e.target.closest('button,input,select,a,label,.form2');if(!asa&&n&&!(n.type=='text'&&t.contains(n)&&t.classList.contains('grupo')&&n!=document.activeElement))return;
const id=e.pointerId,raton=e.pointerType=='mouse',x0=e.clientX,y0=e.clientY;let x=x0,y=y0,f=null,ult=null,reloj,dx,dy,antes;
const coge=()=>{if(t.open)t.open=false;mano=1;llevando=true;if(t.contains(document.activeElement))document.activeElement.blur();antes=ver();const c=t.getBoundingClientRect();dx=Math.min(x0-c.left,c.width);dy=Math.min(Math.max(y0-c.top,0),c.height);f=t.cloneNode(true);f.removeAttribute('id');f.classList.add('fantasma');f.style.width=c.width+'px';document.body.append(f);t.classList.add('llevando');if(navigator.vibrate&&!raton)navigator.vibrate(30);reloj=setInterval(()=>{const m=y<70?-12:y>innerHeight-90?12:0;if(m){scrollBy(0,m);paso()}},30);paso()};
const paso=()=>{f.style.left=x-dx+'px';f.style.top=y-dy+'px';const v=ver(),i=v.indexOf(t),ancho=caja.clientWidth*.7;const o=v.find(e=>{const c=e.getBoundingClientRect();return x>=c.left&&x<=c.right&&y>=c.top&&y<=c.bottom});
if(!o||o==t){ult=null;const c=v[0].getBoundingClientRect(),z=v[v.length-1].getBoundingClientRect();if(y<c.top&&i)lleva(v[0]);else if(y>z.bottom&&i<v.length-1)lleva(v[v.length-1]);return}
const c=o.getBoundingClientRect(),m=c.top+c.height/2,baja=v.indexOf(o)>i;if(c.width>ancho?(baja?y>m:y<m):o!=ult){ult=o;lleva(o)}};
const espera=raton||asa?0:setTimeout(coge,350);if(asa){e.preventDefault();coge()}
const mov=e=>{if(e.pointerId!=id)return;x=e.clientX;y=e.clientY;if(f)paso();else if(Math.hypot(x-x0,y-y0)>(raton?6:10)){if(raton)coge();else fin(e)}};
const fin=e=>{if(e.pointerId!=id)return;clearTimeout(espera);clearInterval(reloj);removeEventListener('pointermove',mov);removeEventListener('pointerup',fin);removeEventListener('pointercancel',fin);if(!f)return;f.remove();t.classList.remove('llevando');mano=0;llevando=false;
const no=e=>{e.preventDefault();e.stopPropagation()};addEventListener('click',no,true);setTimeout(()=>removeEventListener('click',no,true),50);if(ver().some((e,i)=>e!=antes[i]))alAcabar()};
addEventListener('pointermove',mov);addEventListener('pointerup',fin);addEventListener('pointercancel',fin)})}
)js"

static const char PAG_PANEL[] PROGMEM = CABECERA_HTML R"html(<title>🐕 Watchdog</title></head><body>
<div class="cab"><img id="foto" alt="Foto del panel" title="Pulsa para verla grande" hidden><h1>🐕 Watchdog ESP32</h1></div>)html" MENU_HTML R"html(
<div class="ip-bar" id="barra">Cargando...</div><div id="avisos"></div>
<div class="card fila"><b id="pausaTxt" style="flex:1 1 260px"></b>
<button onclick="pausa(-1,15)">⏸️ Pausar 15 min</button><button onclick="pausa(-1,60)">⏸️ Pausar 1 h</button><button class="btn-green" onclick="pausa(-1,0)">▶️ Reanudar</button>
<small style="flex-basis:100%">Pausa la vigilancia antes de grabar el programa de una cámara o de desenchufar algo, para que no se le corte la corriente a medias.</small></div>
<label class="chk" style="margin:0 4px 12px"><input type="checkbox" id="porip"><span>🔢 Ordenar por IP <small>(sin marcar: en tu orden, y puedes arrastrar los aparatos aquí mismo; en el móvil, mantenlos pulsados)</small></span></label>
<div class="rejilla" id="aps"></div><div class="rejilla" id="luces" style="margin-top:12px"></div>
<p style="text-align:center;margin-top:14px"><a class="btn btn-green" style="text-decoration:none;display:inline-block" href="/dispositivos#nuevo">➕ Añadir aparato</a></p>
<div class="fila" style="justify-content:center;margin-top:10px"><button id="pon">📷 Poner una foto</button><button id="quita" hidden>🗑️ Quitar foto</button><input type="file" id="fich" accept="image/*" hidden><small id="fotoMsg" role="status"></small></div>
<details style="margin-top:14px"><summary>🧪 Mandar una orden suelta (para pruebas)</summary>
<div class="form2"><form action="/testESP" method="POST"><label>Código ESP-NOW (botón × 2 − 1 = ON, botón × 2 = OFF)<input type="number" name="codigo" min="1" max="510" required placeholder="9 = botón 5 ON"></label><br><button class="btn-blue">📡 Enviar ESP-NOW</button></form>
<form action="/testRF" method="POST"><label>Código RF 433 MHz<input type="number" name="codigoRF" min="1" max="16777215" required placeholder="12345678"></label><br><button class="btn-orange">📻 Enviar RF</button></form></div></details>
<script>
)html" JS_POR_IP JS_GRUPOS JS_ARRASTRAR R"html(const $=i=>document.getElementById(i),E=(t,c,x)=>{const e=document.createElement(t);if(c)e.className=c;if(x!=null)e.textContent=x;return e};
const NOTA={ok:['✅ Funciona','ok'],inactivo:['— Sin vigilar',''],apagado:['⏳ Apagado, ahora vuelve','med'],gracia:['🛡️ Arrancando','med'],pausa:['⏸️ En pausa','med'],esperando:['🔎 Sin comprobar todavía',''],medias:['⚠️ Responde al ping, pero no su página','med'],caido:['❌ No responde','mal'],enred:['🟡 Está en la red, pero no contesta','med'],adrede:['🎛️ Apagado a propósito: no se vigila','med'],sinip:['❓ Falta la IP','med']};
async function mandar(d){await fetch('/accion',{method:'POST',body:new URLSearchParams(d)});ver()}
function pausa(i,m){mandar({a:'pausa',i:i,min:m})}
function reiniciar(i,n){if(confirm('¿Cortar la corriente a «'+n+'» y volver a encenderlo?'))mandar({a:'reiniciar',i:i})}
$('porip').onchange=e=>mandar({a:'porip',v:e.target.checked?1:0});
let mirando=false,html='',IP=true,foto=-1;
function ponFoto(h){if(h===foto)return;foto=h;$('foto').hidden=$('quita').hidden=!h;if(h)$('foto').src='/foto?v='+h;$('pon').textContent=h?'📷 Cambiar foto':'📷 Poner una foto'}
$('foto').onclick=()=>{const g=E('div');g.id='grande';const m=E('img');m.src=$('foto').src;g.append(m);g.onclick=()=>g.remove();document.body.append(g)};
$('pon').onclick=()=>$('fich').click();$('quita').onclick=()=>{if(confirm('¿Quitar la foto?'))mandar({a:'quitarfoto'})};
$('fich').onchange=async e=>{const a=e.target.files[0];e.target.value='';if(!a)return;$('fotoMsg').textContent='Subiendo...';const u=URL.createObjectURL(a);try{const m=new Image();m.src=u;try{await m.decode()}catch(_){throw Error('No se puede abrir esa imagen. Prueba con una JPG o PNG.')}
const l=Math.min(m.naturalWidth,m.naturalHeight);let b;for(const [t,q] of [[480,.85],[480,.7],[400,.65],[320,.6],[240,.5]]){const c=E('canvas');c.width=c.height=t;const x=c.getContext('2d');x.fillStyle='#fff';x.fillRect(0,0,t,t);x.drawImage(m,(m.naturalWidth-l)/2,(m.naturalHeight-l)/2,l,l,0,0,t,t);b=await new Promise(s=>c.toBlob(s,'image/jpeg',q));if(b.size<40000)break}
const f=new FormData();f.append('foto',b,'foto.jpg');const r=await fetch('/foto',{method:'POST',body:f});if(!r.ok)throw Error(await r.text());$('fotoMsg').textContent='✅ Foto guardada';ver()}catch(x){$('fotoMsg').textContent='❌ '+(x.message||'No se pudo subir')}URL.revokeObjectURL(u)};
async function luz(a,i,n,v){const r=await fetch('/accion',{method:'POST',body:new URLSearchParams({a,i,n,v})}).catch(()=>0);if(!r||!r.ok)alert(r?(await r.json().catch(()=>({}))).error||'No se ha podido':'El Watchdog no contesta');html='';ver()}
function interruptor(on,f){const b=E('button','gordo '+(on?'btn-red':'btn-green'),on?'Apagar':'Encender');b.onclick=()=>{b.disabled=true;b.textContent='📡 Mandando...';f(on?0:1)};return b}
async function mirar(b,i,n){b.disabled=true;b.textContent='🔎 Comprobando...';const pide=a=>fetch('/accion',{method:'POST',body:new URLSearchParams({a,i})});let t='';mirando=true;try{const r=await pide('mirar');if(!r.ok)t=await r.text();for(let k=0;!t&&k<50;k++){await new Promise(s=>setTimeout(s,900));t=await(await pide('mirado')).text()}}catch(e){t='El Watchdog no contesta'}mirando=false;alert(n+'\n\n'+(t||'No ha dado tiempo. Vuelve a probar.'));html='';ver()}
async function colocado(){const r=await fetch('/accion',{method:'POST',body:new URLSearchParams({a:'orden',v:[...$('aps').children].map(e=>e.dataset.i).join()})}).catch(()=>0);if(!r||!r.ok)alert('No se pudo guardar el orden');html='';ver()}
async function ver(){if(llevando||mirando)return;let d;try{const r=await fetch('/estado',{cache:'no-store'});if(!r.ok)throw 0;d=await r.json();if(llevando||mirando)return}catch(e){$('barra').textContent='📴 El Watchdog no contesta. Reintentando...';return}
$('barra').innerHTML='';[['IP ',d.ip],['  ·  WiFi ',d.ssid+' ('+d.rssi+' dBm)'],['  ·  Canal ',d.canal],['  ·  Encendido ',d.uptime],['  ·  ',d.ver],...(d.temp?[['  ·  🌡️ ',d.temp.length?d.temp[0].toFixed(1).replace('.',',')+' °C, humedad '+d.temp[1]+' %':'sin lectura']]:[])].forEach(p=>{$('barra').append(p[0],E('span','',p[1]))});
$('avisos').innerHTML='';const av=[];if(d.clave1234)av.push('⚠️ Sigues con la contraseña de fábrica 1234. Cámbiala en ⚙️ Config.');
if(d.red==1)av.push('🌐 El router no contesta: no se reinicia nada hasta que vuelva.');if(d.red==2)av.push('🌐 Han caído varios aparatos a la vez: parece un fallo de la red. Se espera un rato antes de reiniciar nada.');
if(d.arranque>0)av.push('🛡️ Recién encendido: no se reinicia nada hasta dentro de '+d.arranque+' s.');av.forEach(t=>$('avisos').append(E('div','aviso',t)));
$('pausaTxt').textContent=d.pausa>0?'⏸️ Todo en pausa: quedan '+Math.ceil(d.pausa/60)+' min':'🟢 Vigilando';
ponFoto(d.foto);IP=d.porip;$('porip').checked=IP;if(IP)d.aps=porGrupos(d.aps);const s=JSON.stringify([IP,d.aps,d.bot]);if(s==html)return;html=s;$('aps').innerHTML=$('luces').innerHTML='';if(d.bot.length)$('luces').append(E('div','grupo','🎛️ Encendido desde los botones'));d.bot.forEach(b=>{const c=E('div','ap azul'),z=E('div','fila');c.append(E('b','n',b.n),E('div','e','🔵 Encendido'));z.append(interruptor(1,v=>luz('boton',b.i,b.n,v)));c.append(z);$('luces').append(c)});
if(!d.aps.length)$('aps').append(E('p','nota','Todavía no hay aparatos. Pulsa ➕ Añadir aparato.'));
d.aps.forEach(a=>{if(a.g!=null){const t=E('div','grupo',a.g);t.dataset.i=a.i;$('aps').append(t);return}const n=a.uno?['🔁 Cambia cada vez que lo pulsas','']:a.est=='solo'?[['❔ No se sabe cómo está',''],['⚪ Apagado',''],['🔵 Encendido','azul']][a.enc]:NOTA[a.est]||['?',''],c=E('div','ap '+n[1]+(a.dud&&a.est!='solo'?' duda':''));c.append(E('b','n',a.nombre||a.ip||'Aparato '+(a.i+1)));
c.append(E('div','e',(a.dud&&a.est!='solo'?'❔ '+({ok:'Funcionaba',caido:'Puede que esté apagado'}[a.est]||n[0].replace(/^\S+ /,'')):n[0]+(a.dud?' (sin confirmar)':''))+(a.fallos?' ('+a.fallos+' de '+a.lim+' fallos)':'')));const l=E('dl');const f=(k,v)=>{l.append(E('dt','',k),E('dd','',v))};
if(a.est=='solo')f('Enchufe',[a.t==3?'botón '+a.num+' del tablero':'ESP-NOW nº '+a.num+(a.t==5?' y radiofrecuencia':''),'radiofrecuencia'][+[1,4].includes(a.t)]+' · sin IP, no se vigila');else{f('IP',a.ip||'—');if(a.enc)f('Corriente',a.enc==2?'🔵 dada':'⚪ cortada');if(a.ms)f('Tarda',a.ms+' ms');if(a.disp>=0)f('Contesta',a.disp+' % de las veces');f('Última vez bien',a.uok);if(a.mir>=0)f('Comprobado','hace '+(a.mir<60?a.mir+' s':Math.round(a.mir/60)+' min'));f('Reinicios',a.tot+(a.fecha?' (último: '+a.fecha+')':''))}
if(a.est=='solo'&&a.enc||/^(ok|medias|caido|enred)$/.test(a.est))f('¿Es seguro?',a.dud?'❔ No del todo: '+a.dud:'✅ Sí');if(a.enchufe)f('Enchufe',a.enchufe==1?'✅ confirmó la última orden':'⚠️ no confirmó la última orden');c.append(l);
const z=E('div','fila');if(a.uno){const b=E('button','btn-blue','🔁 Pulsar');b.onclick=()=>{b.disabled=true;luz('corriente',a.i,a.nombre,1)};z.append(b)}else if(a.est=='solo')z.append(interruptor(a.enc==2,v=>luz('corriente',a.i,a.nombre,v)));else if(a.metodo){const b=E('button','btn-orange','🔄 Reiniciar');b.disabled=a.est=='apagado';b.onclick=()=>reiniciar(a.i,a.nombre||a.ip);z.append(b)}else z.append(E('small','malo','Sin ESP-NOW ni RF: no se puede reiniciar'));
if(a.est!='inactivo'&&a.est!='solo'){const p=E('button','',a.pausa>0?'▶️ Reanudar ('+Math.ceil(a.pausa/60)+' min)':'⏸️ Pausar 30 min');p.onclick=()=>pausa(a.i,a.pausa>0?0:30);z.append(p)}
if(a.ip){const m=E('button','','🔎 Comprobar ahora');m.onclick=()=>mirar(m,a.i,a.nombre||a.ip);z.append(m)}c.append(z);c.dataset.i=a.i;if(!IP){c.classList.add('movible');movible($('aps'),c,()=>!IP,colocado)}$('aps').append(c)})}
ver();setInterval(ver,3000);
</script></body></html>)html";

static const char PAG_APARATOS[] PROGMEM = CABECERA_HTML R"html(<title>📡 Aparatos</title></head><body>
<h1>📡 Aparatos</h1>)html" MENU_HTML R"html(
<p class="nota" style="text-align:center;margin-bottom:8px">La ficha de cada cosa que tienes en casa: su IP, su enchufe y si se vigila. <a href="/ayuda#dibujo" style="color:#38bdf8">Ver el dibujo</a></p><div id="msg" class="sub" role="status">Cargando...</div><div class="fila" style="justify-content:center;margin-bottom:12px"><button id="poripya">🔢 Ordenar por IP</button><button id="nuevoG">🏷️ Añadir título de grupo</button><small style="flex-basis:100%;text-align:center">Arrastra cada aparato a su sitio (en el móvil, mantenlo pulsado o cógelo por ☰). La bolita dice cómo está ahora: 🟢 encendido, 🔴 no contesta, 🟡 a medias, 🔵 encendido sin IP, ⚪ sin vigilar o apagado, ❔ no es seguro (y dice por qué). Cada título manda sobre lo que tiene debajo. El orden se guarda solo.</small></div>
<div id="lista"></div>
<p style="text-align:center;margin:4px 0 10px"><button class="btn-blue" id="nuevo">➕ Añadir aparato</button> <small id="libres"></small></p>
<div class="fila" style="justify-content:center;position:sticky;bottom:0;background:#0f172a;padding:12px"><button class="btn-green" id="guardar">💾 Guardar cambios</button></div>
<script>
)html" JS_POR_IP JS_GRUPOS JS_ARRASTRAR R"html(const $=i=>document.getElementById(i);let D=[],G=[],V={},BT=[];
const VIVO={ok:['🟢','Encendido'],caido:['🔴','No contesta'],enred:['🟡','En la red, pero no contesta'],medias:['🟡','Contesta a medias'],apagado:['🟡','Reiniciándose'],gracia:['🟡','Arrancando'],pausa:['⏸️','En pausa'],adrede:['⚪','Apagado a propósito'],inactivo:['⚪','Sin vigilar'],sinip:['⚪','Sin IP'],esperando:['❔','Sin comprobar']};
async function vivos(){try{const d=await(await fetch('/estado',{cache:'no-store'})).json();V={};d.aps.forEach(a=>{if(a.g==null){const v=a.uno?['🔁','Cambia cada vez']:a.est=='solo'?[['❔','No se sabe'],['⚪','Apagado'],['🔵','Encendido']][a.enc]:VIVO[a.est]||['❔','?'];V[a.i]=!a.dud?v:a.est=='solo'?[v[0],v[1]+' (sin confirmar)']:['❔',v[1]+', pero no es seguro ('+a.dud+')']}})}catch(e){V={}}D.forEach((_,i)=>{if($('a'+i))rev(i)})}
const C=[['nom','Nombre','text','maxlength=32'],['ip','IP (vacía si no tiene)','text','maxlength=64 placeholder=192.168.1.100'],['tipo','Cómo se comprueba','sel',[['0','Página web (cámaras, tableros)'],['1','Ping (cualquier aparato)'],['2','Puerto abierto'],['3','Que esté en la red (ordenadores, móviles, teles)']]],['pto','Puerto (80 si no sabes)','number','min=1 max=65535'],
['uESP','📡 Reiniciar por ESP-NOW','chk'],['bot','Nº de botón / ID del enchufe','number','min=1 max=255'],['est','El relé, con el aparato funcionando, está','sel',[['1','ENCENDIDO (ON)'],['0','APAGADO (OFF)']]],
['uRF','📻 Reiniciar por RF 433 MHz','chk'],['rf','Código RF de apagar','number','min=0 max=16777215'],['rfon','Código RF de encender (0 = el mismo)','number','min=0 max=16777215'],
['mFal','Fallos seguidos para actuar','number','min=1 max=10'],['tAp','Segundos apagado','number','min=1 max=60'],['tGr','Segundos que tarda en arrancar','number','min=10 max=300'],['mac','MAC (solo para apuntarla)','text','maxlength=17']];
const fichas=()=>[...$('lista').children],visibles=()=>fichas().filter(t=>!t.hidden),num=t=>+t.id.slice(1);
const MOVER='<span class="mover"><button title="Subir" aria-label="Subir">▲</button><button title="Bajar" aria-label="Bajar">▼</button><span class="asa" title="Arrastra para moverlo">☰</span></span>';
function ponMover(t,s){const [su,ba]=s.querySelectorAll('.mover button');su.onclick=e=>{e.preventDefault();if(mueve(t,-1))guardaOrden()};ba.onclick=e=>{e.preventDefault();if(mueve(t,1))guardaOrden()};s.querySelector('.asa').onclick=e=>e.preventDefault();movible($('lista'),t,()=>true,()=>{numera();guardaOrden()})}
function fichaG(g,txt){const t=document.createElement('div');t.id='a'+(D.length+g);t.className='grupo ficha movible';t.innerHTML=MOVER+'<div class="fila"><span>🏷️</span><input maxlength="24" aria-label="Título del grupo"><button class="btn-red" title="Quitar este título" aria-label="Quitar este título">🗑️</button></div>';
const n=t.querySelector('input');n.value=txt;n.onchange=()=>{n.value=n.value.replace(/\|/g,' ').trim()||'Grupo';guardaOrden()};n.onkeydown=e=>{if(e.key=='Enter')n.blur()};t.querySelector('.btn-red').onclick=()=>{if(!confirm('¿Quitar el título «'+n.value+'»? Los aparatos no se borran.'))return;t.remove();numera();guardaOrden()};ponMover(t,t);return t}
$('nuevoG').onclick=()=>{const g=G.findIndex((_,g)=>!$('a'+(D.length+g)));if(g<0){$('msg').textContent='Ya tienes '+G.length+' títulos, que es el máximo.';return}const t=fichaG(g,'Grupo nuevo');$('lista').prepend(t);numera();guardaOrden();const n=t.querySelector('input');n.focus();n.select()};
function pinta(){$('lista').innerHTML='';const todo=D.map((d,i)=>({i,pos:d.pos,z:vacio(d)}));G.forEach((g,k)=>{if(g.t)todo.push({i:D.length+k,pos:g.pos,z:false,t:g.t})});todo.sort((a,b)=>a.z-b.z||a.pos-b.pos).forEach(({i,t:titulo})=>{if(titulo){$('lista').append(fichaG(i-D.length,titulo));return}const d=D[i];const t=document.createElement('details');t.id='a'+i;t.open=false;const s=document.createElement('summary');s.className='movible';s.innerHTML=MOVER+'<span class="tit"></span>';ponMover(t,s);t.append(s);
const act=document.createElement('label');act.className='chk';act.innerHTML='<input type="checkbox" data-c="act"><span><b>Vigilar este aparato</b></span>';act.firstChild.checked=d.act;t.append(act);
const g=document.createElement('div');g.className='form2';C.forEach(c=>{const l=document.createElement('label');if(c[2]=='chk'){l.className='chk';l.innerHTML='<input type="checkbox" data-c="'+c[0]+'"><span></span>';l.lastChild.textContent=c[1];l.firstChild.checked=d[c[0]]}
else if(c[2]=='sel'){l.textContent=c[1];const x=document.createElement('select');x.dataset.c=c[0];c[3].forEach(o=>x.add(new Option(o[1],o[0])));x.value=d[c[0]];l.append(x)}
else{l.textContent=c[1];l.insertAdjacentHTML('beforeend','<input type="'+c[2]+'" data-c="'+c[0]+'" '+c[3]+'>');l.lastChild.value=d[c[0]]}g.append(l)});t.append(g);
const av=document.createElement('p');av.className='malo';t.append(av);const q=document.createElement('button');q.className='btn-red';q.style.marginTop='10px';q.textContent='🗑️ Quitar este aparato';q.onclick=()=>quitar(i);t.append(q);t.hidden=vacio(d);t.addEventListener('input',()=>rev(i));$('lista').append(t)});numera();libres()}
function numera(){fichas().forEach(t=>{if(num(t)<D.length)rev(num(t))})}
// Se mueve el vecino y no la ficha cogida: así el dedo o el ratón no la sueltan
function mueve(t,d){const v=visibles(),o=v[v.indexOf(t)+d];if(!o)return false;if(d<0)t.after(o);else t.before(o);numera();return true}
async function mandaOrden(){const r=await fetch('/accion',{method:'POST',body:new URLSearchParams({a:'orden',v:fichas().map(num).join(),t:G.map((_,g)=>{const t=$('a'+(D.length+g));return t?t.querySelector('input').value.replace(/\|/g,' ').trim()||'Grupo':''}).join('|')})});if(!r.ok)throw 0}
let cola=Promise.resolve();function guardaOrden(){cola=cola.then(mandaOrden).then(()=>$('msg').textContent='✅ Orden guardado').catch(()=>$('msg').textContent='❌ No se pudo guardar el orden')}
$('poripya').onclick=()=>{if(!confirm('¿Colocarlos por IP? Los grupos se respetan, pero se pierde el orden a mano dentro de cada uno.'))return;const l=porGrupos(visibles().map(t=>num(t)<D.length?{t,ip:val(num(t),'ip')}:{t,g:1})),h=fichas().find(t=>t.hidden)||null;l.forEach(x=>$('lista').insertBefore(x.t,h));numera();guardaOrden()};
const vacio=d=>!d.nom&&!d.ip;
function libres(){const n=D.filter((_,i)=>$('a'+i).hidden).length;$('nuevo').disabled=!n;$('libres').textContent=n?'Quedan '+n+' de '+D.length:'No queda sitio: ya tienes '+D.length+'. Quita alguno para añadir otro.'}
const enchufe=i=>val(i,'uESP')?'e'+val(i,'bot'):val(i,'uRF')&&+val(i,'rf')?'r'+val(i,'rf'):'';
const repe=i=>{const e=!val(i,'ip')&&val(i,'nom')&&enchufe(i);if(!e)return'';const j=D.findIndex((_,j)=>j!=i&&$('a'+j)&&!val(j,'ip')&&val(j,'nom')&&enchufe(j)==e);return j<0?'':val(j,'nom')};
const suBoton=i=>{const l=val(i,'uESP')?BT.filter(b=>b.id&&b.id==+val(i,'bot')):val(i,'uRF')&&+val(i,'rf')?BT.filter(b=>[1,4,5].includes(b.t)&&(b.off||b.on)==+val(i,'rf')):[];return l.find(b=>b.t!=3)||l[0]};
function nuevo(){const t=fichas().find(t=>t.hidden);if(!t)return;const i=num(t);t.hidden=false;t.open=true;t.querySelector('[data-c=act]').checked=true;rev(i);libres();$('msg').textContent='Rellena los datos del aparato nuevo y pulsa 💾 Guardar cambios.';t.scrollIntoView();t.querySelector('[data-c=nom]').focus({preventScroll:true})}
$('nuevo').onclick=nuevo;
function quitar(i){if(!confirm('¿Quitar «'+(val(i,'nom')||val(i,'ip')||'este aparato')+'»? Su botón también se quita, si se llama igual o si el aparato no tiene IP.'))return;const t=$('a'+i);Object.entries({nom:'',ip:'',tipo:0,pto:80,bot:1,est:1,rf:0,rfon:0,mFal:3,tAp:5,tGr:60,mac:'00:00:00:00:00:00'}).forEach(([c,v])=>t.querySelector('[data-c='+c+']').value=v);['act','uESP','uRF'].forEach(c=>t.querySelector('[data-c='+c+']').checked=false);t.hidden=true;$('lista').append(t);numera();libres();$('msg').textContent='Quitado. Pulsa 💾 Guardar cambios para confirmarlo.'}
const val=(i,c)=>{const e=$('a'+i).querySelector('[data-c='+c+']');return e.type=='checkbox'?e.checked:e.value.trim()};
const IPOK=s=>/^(\d{1,3})(\.\d{1,3}){3}$/.test(s)?s.split('.').every(n=>n<256):/^[a-z0-9-]*[a-z][a-z0-9.-]*$/i.test(s);
function cambiado(i){return ['act',...C.map(c=>c[0])].some(c=>String(val(i,c))!=String(D[i][c]))}
function rev(i){const t=$('a'+i),a=[],act=val(i,'act'),ip=val(i,'ip');t.querySelector('.tit').textContent=(V[i]?V[i][0]:act?'❔':'⚪')+' '+(visibles().filter(x=>num(x)<D.length).indexOf(t)+1)+'. '+(val(i,'nom')||'(vacío)')+(ip?' · '+ip:'')+(V[i]?' · '+V[i][1]:'')+(cambiado(i)?' ✏️':'');
if(ip&&!IPOK(ip))a.push('La IP no parece correcta.');if(!ip&&val(i,'nom'))a.push(val(i,'uESP')||val(i,'uRF')&&+val(i,'rf')?'Sin IP no se puede vigilar, pero sale en el panel con su luz azul y su botón.':'Falta la IP.');if(act&&!val(i,'uESP')&&!(val(i,'uRF')&&+val(i,'rf')))a.push('Sin ESP-NOW ni RF solo avisará: no podrá reiniciarlo.');
if(ip)D.forEach((_,j)=>{if(j!=i&&$('a'+j)&&val(j,'ip')==ip)a.push('«'+(val(j,'nom')||'Otro aparato')+'» tiene la misma IP.')});
const rp=repe(i);if(rp)a.push('Este enchufe ya está creado: es «'+rp+'». No hace falta repetirlo.');if(act&&ip&&ip==location.hostname)a.push('Es la IP del propio Watchdog: no puede vigilarse a sí mismo. Desmarca «Vigilar este aparato».');const sb=suBoton(i);if(ip&&sb&&sb.n!=val(i,'nom'))a.push('Su enchufe es el del botón «'+sb.n+'». Si no es el suyo, cambia el número: se cortaría la corriente a otra cosa.');if(ip&&sb&&sb.t==3)a.push('Para reiniciarlo se manda ESP-NOW nº '+sb.id+' directo: si en el tablero ese botón va por radiofrecuencia, no le llegará.');
if(val(i,'uRF')&&+val(i,'rf')&&!+val(i,'rfon'))a.push('Con un solo código RF no se sabe si queda encendido o apagado. Si tu enchufe tiene dos (ON y OFF), pon los dos.');
t.querySelector('p.malo').textContent=a.length?'⚠️ '+a.join(' '):''}
async function cargar(){const j=await(await fetch('/api/dispositivos',{cache:'no-store'})).json();D=j.aps;G=j.grupos;BT=j.bots;pinta();vivos()}
setInterval(vivos,5000);
cargar().then(()=>$('msg').textContent='Toca un aparato para abrirlo. Los cambiados llevan ✏️ hasta que guardes.').then(()=>{if(location.hash=='#nuevo'){history.replaceState(0,'','/dispositivos');nuevo()}}).catch(()=>$('msg').textContent='❌ No se pudo leer la lista');
$('guardar').onclick=async()=>{const r=D.findIndex((_,i)=>cambiado(i)&&repe(i));if(r>=0){$('msg').textContent='⚠️ «'+val(r,'nom')+'» usa el mismo enchufe que «'+repe(r)+'», que ya está creado. Cambia el número o quita uno de los dos.';$('a'+r).open=true;$('msg').scrollIntoView({block:'center'});return}const lotes=[];let n=0,p;D.forEach((_,i)=>{if(!cambiado(i))return;if(n++%8==0)lotes.push(p=new URLSearchParams());['act',...C.map(c=>c[0])].forEach(c=>{const v=val(i,c);if(v!==false)p.set('d'+i+'_'+c,v===true?1:v)})});
if(!n){$('msg').textContent='No hay cambios que guardar.';return}lotes[lotes.length-1].set('fin',1);$('guardar').disabled=true;try{for(const l of lotes){const r=await fetch('/guardarDispositivos',{method:'POST',body:l});if(!r.ok)throw 0}await cola;await mandaOrden();await cargar();$('msg').textContent='✅ Guardado ('+n+')';}catch(e){$('msg').textContent='❌ No se pudo guardar todo. Vuelve a abrir esta página y mira qué falta.'}$('guardar').disabled=false};
window.onbeforeunload=e=>{if(D.some((_,i)=>$('a'+i)&&cambiado(i)))e.preventDefault()};
</script></body></html>)html";

static const char PAG_BOTONES[] PROGMEM = CABECERA_HTML R"html(<title>🎛️ Botones</title></head><body>
<h1>🎛️ Botones</h1>)html" MENU_HTML R"html(
<p class="nota" style="text-align:center;margin-bottom:8px">Los mandos de tus enchufes, cada tablero en su pestaña. <a href="/ayuda#dibujo" style="color:#38bdf8">Ver el dibujo</a></p>
<div class="fila" id="tabs" role="tablist" style="justify-content:center;margin-bottom:12px"></div>
<div class="card" id="copia"><b id="tit"></b><p class="nota" id="ref" role="status" style="margin:8px 0"></p><div class="fila"><button class="btn-blue" id="leer">📥 Leer los botones de este tablero</button><button id="olvida" hidden>🗑️ Olvidar</button></div></div>
<div id="msg" class="sub" role="status">Cargando...</div>
<div class="rejilla" id="bs"></div><p class="nota" id="tab" style="text-align:center;margin-top:12px"></p>
<div class="fila" style="justify-content:center;position:sticky;bottom:0;background:#0f172a;padding:12px"><button id="edita" hidden>✏️ Crear y cambiar botones</button><button class="btn-blue" id="mas" hidden>➕ Añadir botón</button><button class="btn-green" id="guarda" hidden>💾 Guardar</button><button id="deja" hidden>Cancelar</button></div>
<script>
)html" JS_ARRASTRAR R"html(const $=i=>document.getElementById(i),E=(t,c,x)=>{const e=document.createElement(t);if(c)e.className=c;if(x!=null)e.textContent=x;return e};
let SEL='',T=null,D={},vista=0,B=[],MAX=30,RFP=false,html='',ed=false,ocup=false;const di=t=>$('msg').textContent=t;const hex=v=>v?v.toString(16).toUpperCase().padStart(6,'0'):'',nhex=s=>parseInt(s.replace(/^0x/i,'').replace(/[^0-9a-f]/gi,''),16)||0;
const EST=['❔ No se sabe cómo está','⚪ Apagado (sin confirmar)','🟢 Encendido (sin confirmar)','⚪ Apagado (confirmado)','🟢 Encendido (confirmado)'];
const limpia=s=>s.replace(/[|;]/g,' ').trim();
async function pulsa(b,n,v){const i=b.i;if(ocup)return;ocup=true;document.querySelectorAll('#bs button').forEach(b=>b.disabled=true);di('📡 Mandando la orden a «'+n+'»...');try{const r=await fetch('/accion',{method:'POST',body:new URLSearchParams({a:'boton',i,n,v})});const d=await r.json();if(!r.ok)throw Error(d.error);const que=['','📻 «'+n+'»: código RF enviado (la RF nunca contesta).','📺 «'+n+'»: infrarrojo enviado (nunca contesta).','✅ «'+n+'»: hecho.','📻 «'+n+'»: código RF enviado (la RF nunca contesta).',d.conf?'':'✅ «'+n+'»: orden enviada.'][b.t]||(d.conf?'✅ «'+n+'»: el enchufe ha confirmado.':'⚠️ «'+n+'»: orden enviada, pero el enchufe no ha contestado.');di(que+(d.aviso?' '+d.aviso+'.':''))}catch(x){di('❌ '+(x.message||'El Watchdog no contesta'))}ocup=false;html='';lee()}
const texto=l=>l.map(b=>[limpia(b.n),b.t,b.id||0,b.on||0,b.off||0,b.tab||0,b.de??-1].join('|')).join(';');
async function manda(l){const r=await fetch('/botones',{method:'POST',body:new URLSearchParams({b:texto(l),n:D.n})});if(!r.ok)throw Error(await r.text())}
async function movido(){ocup=true;try{await manda([...$('bs').children].map(e=>({...B[e.dataset.i],de:B[e.dataset.i].i})));di('✅ Orden guardado')}catch(x){di('❌ '+x.message)}ocup=false;html='';lee()}
async function lee(){if(ed||ocup||llevando)return;const pide=SEL+(T?T.s:'');let d;try{const r=await fetch('/api/botones?s='+(SEL=='m'?'m':T&&T.s>=0?T.s:9),{cache:'no-store'});if(!r.ok)throw 0;d=await r.json()}catch(e){di('📴 El Watchdog no contesta. Reintentando...');html='';return}
if(ed||ocup||llevando||(pide&&pide!=SEL+(T?T.s:'')))return;D=d;elige(d);if(pide!=SEL+(T?T.s:'')){html='';lee();return}$('tab').textContent=d.tab>=0&&d.tab<150?'🔄 Hay un tablero encendido: las luces de los enchufes que comparten van a la vez.':'🔄 No se oye ningún tablero (o su programa es anterior al 29/12/2026). Lo que cambies se guarda y se le pasa al primero que se encienda.';const s=JSON.stringify(d.b);if(s==html){pinta(d);return}if(!html&&/^(Carg|📴)/.test($('msg').textContent))di(SEL=='m'?'Enciende y apaga. Arrástralos para cambiarlos de sitio.':'Enciende y apaga: las órdenes las manda este tablero.');html=s;B=d.b;MAX=Math.max(d.max,d.mano);pinta(d);RFP=d.rf;$('bs').innerHTML='';
if(!B.length)$('bs').append(E('p','nota',SEL=='m'?'Aquí van los enchufes que no están en ningún tablero. Pulsa ✏️ Crear y cambiar botones.':'Todavía no has leído este tablero.'));
B.forEach((b,i)=>{const uno=!b.tab&&(b.t==1||b.t==2||b.t==4)&&!b.id&&(!b.on||!b.off||b.on==b.off),c=E('div','ap'+(b.tab?'':' movible')+(b.e==2||b.e==4?' ok':''));c.dataset.i=i;c.append(E('b','n',b.n),E('div','e',uno?'🔁 Un solo código: cambia cada vez':EST[b.e]),E('small','',b.tab?'B'+b.tab+' · '+['📡 ESP-NOW nº '+b.id,'📻 Radiofrecuencia','📺 Infrarrojos','🎛️ Lo que tenga puesto en el tablero','📻','📡📻 ESP-NOW nº '+b.id+' y radiofrecuencia'][b.t]:['📡 El Watchdog manda ESP-NOW nº '+b.id,'📻 Un tablero emite el código'+(b.id?' (su botón '+b.id+')':''),'📺 El Watchdog emite infrarrojos','🎛️ Un tablero pulsa su botón '+b.id,'📻 El Watchdog emite el código','📡📻 ESP-NOW nº '+b.id+' y radiofrecuencia'][b.t]));if(b.ap)c.append(E('div','nota','🔗 Es el enchufe de «'+b.ap+'», que se vigila'));const z=E('div','fila');
if(uno){const p=E('button','btn-blue','🔁 Pulsar');p.onclick=()=>pulsa(b,b.n,1);z.append(p)}else{const on=b.e==2||b.e==4,e=E('button','gordo '+(on?'btn-red':'btn-green'),on?'Apagar':'Encender');e.onclick=()=>pulsa(b,b.n,on?0:1);z.append(e)}
z.style.marginTop='8px';c.append(z);if(!b.tab)movible($('bs'),c,()=>!ed&&!ocup,movido);$('bs').append(c)})}
const corto=t=>t.n+(t.n.includes(t.ip)?'':' (.'+t.ip.split('.').pop()+')');
function elige(d){if(!SEL)SEL=location.hash.slice(1);T=d.tabs.find(t=>t.ip==SEL);if(!T&&SEL!='m'){T=d.tabs.find(t=>t.s>=0)||d.tabs[0];SEL=T?T.ip:'m'}}
function ir(v){if(ocup||ed)return;SEL=v;history.replaceState(null,'','#'+v);elige(D);html='';vista=0;$('bs').innerHTML='';di('Cargando...');lee().then(mira)}
let ts='';function pinta(d){$('edita').hidden=ed||SEL!='m';const s=JSON.stringify([d.tabs,d.mano,SEL,vista]);if(s==ts)return;ts=s;const l=$('tabs');l.innerHTML='';const pon=(x,v)=>{const b=E('button',v==SEL?'btn-green':'',x);b.setAttribute('role','tab');b.setAttribute('aria-selected',v==SEL);b.onclick=()=>ir(v);l.append(b)};d.tabs.forEach((t,i)=>pon((i<4?(i+1)+'. ':'')+corto(t),t.ip));pon('✋ Hechos a mano ('+d.mano+')','m');
$('leer').hidden=!T||T.i<0;$('olvida').hidden=!T||T.s<0;$('tit').textContent=T?'🎛️ '+corto(T):'✋ Hechos a mano';
$('ref').textContent=!T?'Enchufes que no están en ningún tablero. Las órdenes las manda el Watchdog.'+(d.tabs.length?'':' Para copiar los de tus tableros, ponlos antes en 🧩 Periféricos.'):T.i<0?'Este tablero ya no está en 🧩 Periféricos. Vuelve a ponerlo ahí, o pulsa Olvidar.':T.s<0?'Todavía no has leído este tablero. Se copian el nombre, el número y los códigos de sus 36 botones.':'Leído'+(T.f?' el '+T.f:'')+'. '+['Estos botones los pulsa este tablero, que es el que está cerca de los enchufes. Si cambias algo en él, vuelve a leerlo.','✅ El tablero contesta y todo está igual que en él.','⚠️ En el tablero ha cambiado algo: vuelve a leerlo.','📴 Ahora no contesta. Si pulsas un botón, se prueba con otro tablero que tenga ese enchufe y con el Watchdog.'][vista]}
async function mira(){if(!T||T.s<0||T.i<0||ocup||ed||document.hidden)return;const de=SEL;try{const r=await fetch('/accion',{method:'POST',body:new URLSearchParams({a:'miratab',s:T.s})}),v=await r.text();if(r.ok&&de==SEL){vista=v=='1'?1:v=='2'?2:3;pinta(D)}}catch(e){}}
$('leer').onclick=()=>copia(T.i,T);
$('olvida').onclick=async()=>{if(ocup||!confirm('¿Quitar de aquí los botones de «'+T.n+'»? En el tablero no se toca nada.'))return;ocup=true;try{const r=await fetch('/accion',{method:'POST',body:new URLSearchParams({a:'olvidatab',s:T.s,ip:T.ip})});if(!r.ok)throw Error(await r.text());di('✅ Olvidado')}catch(e){di('❌ '+(e.message||'El Watchdog no contesta'))}ocup=false;html='';vista=0;lee()};
async function copia(i,t){if(ocup||ed)return;ocup=true;const bs=[...$('tabs').children,$('leer'),$('olvida')];bs.forEach(b=>b.disabled=true);di('📥 Preguntando a '+t.n+'...');const pide=async h=>{const r=await fetch('/accion',{method:'POST',body:new URLSearchParams({a:'leertab',i,ip:t.ip,hacer:h})}),x=await r.text();if(!r.ok)throw Error(x);return x};try{const x=await pide(0);if(confirm(x+'\n\n¿Copiarlos aquí? Los aparatos con IP no se borran.')){await pide(1);di('✅ Copiados los 36 botones de '+t.n)}else di('Sin cambios.')}catch(e){di('❌ '+(e.message||'El Watchdog no contesta'))}bs.forEach(b=>b.disabled=false);ocup=false;vista=0;html='';lee()}
function modo(v){$('copia').hidden=$('tabs').hidden=v;ed=v;$('edita').hidden=v;['mas','guarda','deja'].forEach(i=>$(i).hidden=!v);html='';if(v){$('bs').innerHTML='';B.forEach(ficha);if(!B.length)ficha()}else lee()}
function campo(f,t,c,v,x){const l=E('label',c,t),n=E('input');n.type=c=='nom'||c[0]=='h'?'text':'number';n.dataset.c=c;Object.assign(n,x);n.value=v;l.append(n);f.append(l);return l}
function ficha(b,de){if($('bs').children.length>=MAX){di('Ya tienes '+MAX+' botones, que es el máximo.');return}b=b||{n:'',t:0,id:'',on:0,off:0};const f=E('div','ap');f.dataset.de=b.n?b.i:-1;campo(f,'Nombre','nom',b.n,{maxLength:24,placeholder:'Luz del despacho'});const l=E('label','','¿Quién manda la orden y cómo?'),s=E('select'),nota=E('small');s.dataset.c='t';[['📡 El WATCHDOG manda ESP-NOW',0],['🎛️ Un TABLERO pulsa su botón',3],['📻 Un TABLERO emite radiofrecuencia',1],['📻 El WATCHDOG emite radiofrecuencia',4],['📺 El WATCHDOG emite infrarrojos',2],['📡📻 ESP-NOW y radiofrecuencia a la vez',5]].forEach(o=>s.add(new Option(...o)));s.value=b.t;l.append(s,nota);f.append(l);
const e=campo(f,'Número','id',b.t==1||b.t==4?'':b.id||'',{min:1,max:255}),o=campo(f,'Código RF de encender','on',[1,4,5].includes(b.t)?b.on:0,{min:0,max:16777215}),a=campo(f,'Código RF de apagar (0 = el mismo)','off',[1,4,5].includes(b.t)?b.off:0,{min:0,max:16777215}),ho=campo(f,'Código IR de encender','hon',b.t==2?hex(b.on):'',{maxLength:10,placeholder:'FF02FD'}),ha=campo(f,'Código IR de apagar (vacío = el mismo)','hoff',b.t==2?hex(b.off):'',{maxLength:10});[ho,ha].forEach(l=>{const g=E('button','','📥 Coger del mando');g.style.marginTop='6px';g.onclick=e=>{e.preventDefault();aprende(l.querySelector('input'))};l.append(g)});
const v=()=>{nota.textContent=['Watchdog → enchufe. Para tus receptores de 4 y 8 relés. No hace falta ningún tablero y el enchufe contesta: es lo más seguro.','Watchdog → tablero → enchufe. El Watchdog le pasa el código al tablero, y el tablero lo emite por su antena. Para enchufes de mando de 433 MHz. No contestan nunca.','Watchdog → aparato. Como el mando de la tele. Hace falta un emisor de infrarrojos en el Watchdog (🧩 Periféricos).','Watchdog → tablero → enchufe. Es igual que si tocaras ese botón en el tablero: manda lo que el tablero tenga puesto en él, sea ESP-NOW o radiofrecuencia, y su luz cambia.','Watchdog → enchufe, por su propia antena, sin tableros. '+(RFP?'✅ Tienes el emisor marcado en 🧩 Periféricos.':'⚠️ Ahora mismo el Watchdog NO tiene emisor de radiofrecuencia: no funcionará. Elige «Un TABLERO emite radiofrecuencia».'),'Watchdog → tablero → enchufe. El tablero manda las dos cosas. Si no hay ningún tablero encendido, el Watchdog manda solo el ESP-NOW.'][s.value];e.firstChild.textContent=s.value==3?'Botón del tablero (1 a 36)':'Número (ID) del enchufe (1 a 255)';e.hidden=![0,3,5].includes(+s.value);o.hidden=a.hidden=![1,4,5].includes(+s.value);ho.hidden=ha.hidden=s.value!=2};s.onchange=v;v();const q=E('button','btn-red','🗑️ Quitar');q.style.marginTop='12px';q.onclick=()=>f.remove();f.append(q);$('bs').append(f);f.b=b;f.era=clave(f);return f}
const leeF=f=>{const v=c=>f.querySelector('[data-c='+c+']').value,ir=v('t')==2;return{de:f.dataset.de,n:v('nom'),t:+v('t'),id:+v('id'),on:ir?nhex(v('hon')):+v('on'),off:ir?nhex(v('hoff')):+v('off')}},clave=f=>{const{t,id,on,off}=leeF(f);return[t,id,on,off].join()};
async function aprende(n){const lee=async()=>(await fetch('/api/perifericos',{cache:'no-store'})).json();try{const a=await lee();if(!a.p[3]){di('Primero marca el receptor de infrarrojos en 🧩 Periféricos.');return}di('📥 Apunta el mando al receptor y pulsa la tecla...');for(let k=0;k<20;k++){await new Promise(r=>setTimeout(r,500));const d=await lee();if(d.irn!=a.irn){if(d.ir){n.value=hex(d.ir);di('✅ Código recibido: '+hex(d.ir))}else di('⚠️ Ese mando usa otro sistema (no es NEC) y no se puede copiar.');return}}di('⏱️ No ha llegado nada. Vuelve a probar más cerca.')}catch(e){di('❌ El Watchdog no contesta')}}
$('edita').onclick=()=>{if(!ocup){modo(true);di('Pon el nombre y el número de cada botón y pulsa 💾 Guardar. Lo que cambies aquí cambia también en 📡 Aparatos.')}};$('deja').onclick=()=>{di('Sin cambios.');modo(false)};$('mas').onclick=()=>{const f=ficha();if(f){f.scrollIntoView({block:'center'});f.querySelector('input').focus({preventScroll:true})}};
$('guarda').onclick=async()=>{const l=[...$('bs').children].map(f=>clave(f)==f.era&&f.b.n?{...f.b,n:leeF(f).n,de:f.dataset.de}:leeF(f));if(l.some(b=>!limpia(b.n))){di('⚠️ Hay un botón sin nombre.');return}try{await manda(l);di('✅ Botones guardados');modo(false)}catch(x){di('❌ '+(x.message||'No se pudo guardar'))}};
lee().then(mira);setInterval(lee,3000);setInterval(mira,20000);
</script></body></html>)html";

static const char PAG_VIGILAR[] PROGMEM = CABECERA_HTML R"html(<title>👁️ Qué se vigila</title><style>.vg{display:grid;grid-template-columns:auto minmax(140px,1fr) 150px 190px 150px;gap:6px 12px;align-items:center;padding:9px 12px;border-bottom:1px solid #334155}.vg input,.vg select{margin:0}.vg.si{background:#052e16}.vg b{overflow-wrap:anywhere}@media(max-width:760px){.vg{grid-template-columns:auto 1fr 1fr}.vg b{grid-column:2/4}.vg small{grid-column:2/4}.vg input[type=text]{grid-column:2}}</style></head><body>
<h1>👁️ Qué se vigila</h1>)html" MENU_HTML R"html(
<div id="msg" class="sub" role="status">Cargando...</div>
<p class="nota" style="text-align:center;margin-bottom:10px">Marca lo que quieres que el Watchdog compruebe y reinicie si se cuelga. Para vigilar algo hace falta su <b>IP</b>: es a quien pregunta. Una lámpara no tiene IP, así que no se puede vigilar, pero sí encender y apagar.</p>
<div class="fila" style="justify-content:center;margin-bottom:12px"><button id="si">☑️ Marcar todos los que tienen IP</button><button id="no">⬜ Quitar todos</button></div>
<div class="card" id="l" style="padding:0"></div>
<div class="fila" style="justify-content:center;position:sticky;bottom:0;background:#0f172a;padding:12px"><button class="btn-green" id="guarda">💾 Guardar</button></div>
<script>
const $=i=>document.getElementById(i),E=(t,c,x)=>{const e=document.createElement(t);if(c)e.className=c;if(x!=null)e.textContent=x;return e};let D=[],F=[];const di=t=>$('msg').textContent=t;
const IPOK=s=>/^\d+(\.\d+){3}$/.test(s)?s.split('.').every(n=>n<256):/^[a-z0-9-]*[a-z][a-z0-9.-]*$/i.test(s);
const cambia=f=>f.c.checked!=f.d.act||f.ip.value.trim()!=f.d.ip||f.t.value!=f.d.tipo;
function rev(){let n=0;F.forEach(f=>{const ip=f.ip.value.trim();f.c.disabled=!ip;if(!ip)f.c.checked=false;f.t.disabled=!ip;f.e.classList.toggle('si',f.c.checked);n+=f.c.checked;const yo=ip&&ip==location.hostname,dos=ip&&F.find(x=>x!=f&&x.ip.value.trim()==ip);f.s.className=yo||dos?'malo':'';f.s.textContent=yo?'Es el propio Watchdog: no puede vigilarse':dos?'Misma IP que «'+dos.d.nom+'»':!ip?'Sin IP: solo encender y apagar':f.d.uESP||f.d.uRF&&f.d.rf?'🔄 Se puede reiniciar':'🔔 Solo avisa: no tiene enchufe'});const k=F.filter(cambia).length;$('guarda').textContent='💾 Guardar'+(k?' ('+k+' cambiados)':'');return n}
function pinta(){$('l').innerHTML='';F=[];const L=D.aps.map((d,i)=>({d,i,pos:d.pos})).filter(x=>x.d.nom||x.d.ip);D.grupos.forEach(g=>{if(g.t)L.push(g)});L.sort((a,b)=>a.pos-b.pos).forEach(x=>{if(x.t){$('l').append(E('div','grupo',x.t));return}const d=x.d,e=E('div','vg'),c=E('input');c.type='checkbox';c.checked=d.act&&!!d.ip;c.setAttribute('aria-label','Vigilar '+d.nom);const n=E('b','',d.nom||d.ip);n.onclick=()=>c.click();const ip=E('input');ip.type='text';ip.value=d.ip;ip.maxLength=64;ip.placeholder='sin IP';ip.setAttribute('aria-label','IP de '+d.nom);const t=E('select');[['Página web',0],['Ping',1],['Puerto',2],['Que esté en la red',3]].forEach(o=>t.add(new Option(...o)));t.value=d.tipo;t.setAttribute('aria-label','Cómo se comprueba '+d.nom);const s=E('small');e.append(c,n,ip,t,s);e.oninput=()=>di('Hay '+rev()+' marcados. Pulsa 💾 Guardar para que valga.');$('l').append(e);F.push({e,c,ip,t,s,d,i:x.i})});if(!F.length)$('l').append(E('p','nota','Todavía no hay aparatos.'));const n=rev();return 'Se vigilan '+n+' de '+F.length+'.'}
async function lee(){D=await(await fetch('/api/dispositivos',{cache:'no-store'})).json();return pinta()}
$('si').onclick=()=>{F.forEach(f=>{const ip=f.ip.value.trim();if(ip&&ip!=location.hostname)f.c.checked=true});di('Hay '+rev()+' marcados. Pulsa 💾 Guardar para que valga.')};$('no').onclick=()=>{F.forEach(f=>f.c.checked=false);rev();di('No hay ninguno marcado. Pulsa 💾 Guardar para que valga.')};
$('guarda').onclick=async()=>{const l=F.filter(cambia);if(!l.length){di('No hay cambios que guardar.');return}const m=l.find(f=>{const ip=f.ip.value.trim();return ip&&(!IPOK(ip)||ip!=f.d.ip&&F.some(x=>x!=f&&x.ip.value.trim()==ip)||f.c.checked&&ip==location.hostname)});if(m){di('⚠️ Mira la IP de «'+m.d.nom+'»: no es correcta, está repetida o es la del Watchdog.');m.e.scrollIntoView({block:'center'});return}
$('guarda').disabled=true;try{for(let k=0;k<l.length;k+=8){const p=new URLSearchParams();l.slice(k,k+8).forEach(f=>{const d={...f.d,act:f.c.checked,ip:f.ip.value.trim(),tipo:f.t.value};['nom','ip','mac','bot','est','rf','rfon','tipo','pto','mFal','tAp','tGr'].forEach(c=>p.set('d'+f.i+'_'+c,d[c]));['uESP','uRF','act'].forEach(c=>{if(d[c])p.set('d'+f.i+'_'+c,1)})});if(k+8>=l.length)p.set('fin',1);if(!(await fetch('/guardarDispositivos',{method:'POST',body:p})).ok)throw 0}di('✅ Guardado. '+await lee())}catch(e){di('❌ No se pudo guardar todo. Vuelve a abrir esta página y mira qué falta.')}$('guarda').disabled=false};
lee().then(di).catch(()=>di('❌ No se pudo leer la lista'));window.onbeforeunload=e=>{if(F.some(cambia))e.preventDefault()};
</script></body></html>)html";

static const char PAG_PERIFERICOS[] PROGMEM = CABECERA_HTML R"html(<title>🧩 Periféricos</title></head><body>
<h1>🧩 Periféricos</h1>)html" MENU_HTML R"html(
<div id="msg" class="sub" role="status">Cargando...</div>
<div class="card"><h2>🔌 Qué tiene conectado este Watchdog</h2><p class="nota">Marca solo lo que hayas puesto. Lo que no esté marcado, ni se mira.</p>
<label class="chk"><input type="checkbox" id="rf"><span><b>📻 Emisor de radiofrecuencia (433 MHz)</b> <small id="rfe"></small></span></label>
<label id="rfl">Modelo<select id="mod"><option value="0">Detectarlo solo (si no contesta un CC1101, será un FS1000A)</option><option value="1">FS1000A</option><option value="2">CC1101</option></select></label>
<label class="chk"><input type="checkbox" id="tx"><span><b>📺 Emisor de infrarrojos</b></span></label>
<label class="chk"><input type="checkbox" id="rx"><span><b>📥 Receptor de infrarrojos</b> (para copiar mandos) <small id="ire"></small></span></label>
<label class="chk"><input type="checkbox" id="te"><span><b>🌡️ Sensor de temperatura</b> <small id="tee"></small></span></label>
<label id="tel">Modelo<select id="dht"><option value="0">DHT22 / AM2302 (blanco)</option><option value="1">DHT11 (azul)</option></select></label></div>
<div class="card"><h2>🎛️ Tableros que emiten la radiofrecuencia</h2><p class="nota" style="margin-bottom:10px">Si este Watchdog no tiene emisor, se lo pide al primero de la lista. Si no contesta, al siguiente. Arrástralos para cambiar la prioridad. La contraseña es la de la web de cada tablero.</p>
<div id="tabs"></div><button class="btn-blue" id="mas">➕ Añadir tablero</button></div>
<div class="fila" style="justify-content:center;position:sticky;bottom:0;background:#0f172a;padding:12px"><button class="btn-green" id="guarda">💾 Guardar</button></div>
<div class="card"><h2>📌 Dónde se conecta cada cosa</h2><div class="tbl"><table><tr><th>Pieza</th><th>Patas del ESP32</th><th>Alimentación</th></tr>
<tr><td>FS1000A</td><td>DATA → GPIO 4</td><td>5 V</td></tr>
<tr><td>CC1101</td><td>GDO0 → 4 · CSN → 5 · SCK → 18 · MISO (SO) → 19 · MOSI (SI) → 23</td><td><b>3,3 V. ¡Nunca 5 V!</b></td></tr>
<tr><td>Emisor IR</td><td>DATA → GPIO 27</td><td>Módulo con transistor: 5 V o 3,3 V, según el módulo</td></tr>
<tr><td>Receptor IR (VS1838B)</td><td>OUT → GPIO 26</td><td><b>3,3 V</b></td></tr>
<tr><td>DHT22 / DHT11</td><td>DATA → GPIO 25</td><td><b>3,3 V</b> (sin placa: resistencia de 10 kΩ entre DATA y 3,3 V)</td></tr></table></div>
<p class="nota" style="margin-top:8px">Todos los GND van juntos. Pon el FS1000A o el CC1101, no los dos: usan la misma pata.</p></div>
<script>
)html" JS_ARRASTRAR R"html(const $=i=>document.getElementById(i),E=(t,c,x)=>{const e=document.createElement(t);if(c)e.className=c;if(x!=null)e.textContent=x;return e};
const di=t=>$('msg').textContent=t,pide=async()=>{const r=await fetch('/api/perifericos',{cache:'no-store'});if(!r.ok)throw 0;return r.json()};let MAX=8,sucio=false;
const cl=s=>s.replace(/%/g,'%25').replace(/\|/g,'%7C').replace(/;/g,'%3B'),li=s=>s.replace(/[|;]/g,' ').trim(),hex=v=>v.toString(16).toUpperCase().padStart(6,'0');
const ve=()=>{$('rfl').hidden=!$('rf').checked;$('tel').hidden=!$('te').checked};
function vivo(d){$('rfe').textContent=d.p[0]?(d.rf?'— usando '+d.rf:'— ❌ el CC1101 no contesta: se pide a los tableros'):'';$('tee').textContent=d.p[4]?(d.temp.length?'— '+d.temp[0].toFixed(1).replace('.',',')+' °C, humedad '+d.temp[1]+' %':'— sin lectura todavía'):'';$('ire').textContent=d.p[3]?(d.irn?(d.ir?'— último código: '+hex(d.ir):'— último: mando que no es NEC'):'— pulsa una tecla del mando para probar'):''}
function ficha(t,i){if($('tabs').children.length>=MAX){di('Caben '+MAX+' tableros como mucho.');return}const f=E('div','ap movible');f.style.marginBottom='10px';f.innerHTML='<div class="fila"><span class="asa" title="Arrastra para moverlo">☰</span><label class="chk" style="margin:0;flex:1"><input type="checkbox" data-c="a"><b>Lo tengo y puede emitir</b></label><button class="btn-red" title="Quitar" aria-label="Quitar">🗑️</button></div><div class="form2"><label>Nombre<input data-c="n" maxlength="24"></label><label>IP<input data-c="ip" maxlength="15" placeholder="192.168.1.222"></label><label>Contraseña de su web<input data-c="c" type="password" maxlength="64" autocomplete="new-password"></label></div><div class="fila" style="margin-top:8px"><button>🔎 Comprobar</button><small></small></div>';
const q=c=>f.querySelector('[data-c='+c+']');q('a').checked=t.a;q('n').value=t.n;q('ip').value=t.ip;q('c').placeholder=t.c?'•••• guardada (vacío = no cambiarla)':'sin poner';const [x,p]=f.querySelectorAll('button');x.onclick=()=>{f.remove();sucio=true;di('Quitado. Pulsa 💾 Guardar para confirmarlo.')};
p.onclick=async()=>{const s=p.nextElementSibling;if(sucio||i==null){s.textContent='Pulsa antes 💾 Guardar.';return}s.textContent='Comprobando...';try{s.textContent=await(await fetch('/accion',{method:'POST',body:new URLSearchParams({a:'probartab',i:[...$('tabs').children].indexOf(f)})})).text()}catch(e){s.textContent='❌ El Watchdog no contesta'}};
movible($('tabs'),f,()=>true,()=>{sucio=true;di('Prioridad cambiada. Pulsa 💾 Guardar.')});$('tabs').append(f);return f}
async function carga(){const d=await pide();MAX=d.max;$('rf').checked=d.p[0];$('mod').value=d.p[1];$('tx').checked=d.p[2];$('rx').checked=d.p[3];$('te').checked=d.p[4];$('dht').value=d.p[5];ve();vivo(d);$('tabs').innerHTML='';d.t.forEach(ficha);sucio=false}
document.addEventListener('input',()=>{sucio=true;ve()});$('mas').onclick=()=>{const f=ficha({n:'',ip:'',c:false,a:true});if(f){sucio=true;f.querySelector('[data-c=n]').focus()}};
$('guarda').onclick=async()=>{const b=i=>$(i).checked?1:0,t=[...$('tabs').children].map(f=>{const q=c=>f.querySelector('[data-c='+c+']');return [li(q('n').value),li(q('ip').value),cl(q('c').value),q('a').checked?1:0].join('|')}).join(';');
try{const r=await fetch('/perifericos',{method:'POST',body:new URLSearchParams({p:[b('rf'),$('mod').value,b('tx'),b('rx'),b('te'),$('dht').value].join('|'),t})});if(!r.ok)throw Error(await r.text());await carga();di('✅ Guardado')}catch(e){di('❌ '+(e.message||'No se pudo guardar'))}};
carga().then(()=>di('Marca lo que tengas y pulsa 💾 Guardar.')).catch(()=>di('❌ No se pudo leer la configuración'));setInterval(()=>{if(!sucio)pide().then(d=>{if(!sucio)vivo(d)}).catch(()=>0)},3000);
window.onbeforeunload=e=>{if(sucio)e.preventDefault()};
</script></body></html>)html";

static const char PAG_UPDATE[] PROGMEM = CABECERA_HTML R"html(<title>⬆️ Actualizar</title></head><body>
<h1>⬆️ Actualizar el programa</h1>)html" MENU_HTML R"html(
<div class="card" style="max-width:640px;margin:auto"><p>Versión instalada: <b id="v"></b></p>
<ol style="padding-left:20px;margin:12px 0"><li>En Arduino: <b>Programa → Exportar binario compilado</b>.</li><li>Elige aquí el fichero que acaba en <code>watchdog32.ino.bin</code> (ni el «bootloader», ni el «partitions», ni el «merged»).</li><li>Pulsa Actualizar y no cierres la página.</li></ol>
<input type="file" id="f" accept=".bin"><br><br><button class="btn-green" id="b">⬆️ Actualizar</button>
<progress id="p" max="100" value="0" style="width:100%;margin-top:14px;display:none"></progress><p id="m" role="status" style="margin-top:10px"></p>
<p class="nota">Solo admite el programa del Watchdog: si eliges por error el de una cámara, lo rechaza. La configuración se conserva.</p></div>
<script>
const $=i=>document.getElementById(i);
fetch('/estado').then(r=>r.json()).then(d=>$('v').textContent=d.ver).catch(()=>0);
$('b').onclick=()=>{const f=$('f').files[0];if(!f){$('m').textContent='Elige primero el fichero .bin';return}
$('b').disabled=true;$('p').style.display='block';const x=new XMLHttpRequest(),d=new FormData();d.append('programa',f);
x.upload.onprogress=e=>{const n=Math.round(e.loaded*100/e.total);$('p').value=n;$('m').textContent=n<100?'Subiendo... '+n+' %':'Comprobando...'};
x.onload=()=>{$('m').textContent=x.responseText;if(x.status==200)setTimeout(()=>location.href='/',15000);else $('b').disabled=false};
x.onerror=()=>{$('m').textContent='❌ Se cortó la conexión. Sigue el programa de antes: vuelve a intentarlo.';$('b').disabled=false};
x.open('POST','/update');x.send(d)};
</script></body></html>)html";

static const char PAG_AYUDA[] PROGMEM = CABECERA_HTML R"html(<title>📖 Ayuda</title><style>details p,details ul,details ol,details .tbl{margin-top:8px}details ul,details ol{padding-left:20px}#bloqueo{border:2px solid #e53935}</style></head><body>
<h1>📖 Ayuda del Watchdog</h1>)html" MENU_HTML R"html(
<p class="sub">Toca un apartado para abrirlo, o escribe lo que buscas.</p>
<div class="fila" style="margin-bottom:12px"><input id="busca" type="search" placeholder="🔎 Buscar: radiofrecuencia, contraseña, luz azul..." aria-label="Buscar en la ayuda" style="flex:1;min-width:220px;margin:0"><button id="todo">Abrir todo</button></div>
<div id="temas">
<details id="empezar"><summary><span class="tit">🚀 Empezar: qué es cada pestaña</span></summary><p>El Watchdog comprueba cada poco que tus cámaras y tableros contestan. Si uno se queda colgado, manda a su enchufe cortar la corriente, espera unos segundos y se la devuelve. También enciende y apaga cosas a mano.</p><div class="tbl"><table><tr><th>Pestaña</th><th>Para qué sirve</th></tr>
<tr><td>🏠 Panel</td><td>Ver cómo está todo, encender, apagar, reiniciar y pausar</td></tr>
<tr><td>📡 Aparatos</td><td>Decir qué se vigila, cuál es su enchufe y en qué orden sale</td></tr>
<tr><td>🎛️ Botones</td><td>Encender y apagar a mano, y copiar los de cada tablero</td></tr>
<tr><td>👁️ Qué se vigila</td><td>Marcar de una vez todo lo que se vigila</td></tr>
<tr><td>🧩 Periféricos</td><td>Marcar lo que lleva conectado el Watchdog y poner los tableros que emiten radiofrecuencia</td></tr>
<tr><td>📋 Registro</td><td>Todo lo que ha pasado, con su hora</td></tr>
<tr><td>📶 WiFi</td><td>Las redes guardadas</td></tr>
<tr><td>⚙️ Config</td><td>Contraseña, IP, Telegram y copia de seguridad</td></tr>
<tr><td>⬆️ Actualizar</td><td>Poner una versión nueva sin cable</td></tr></table></div></details>
<details id="dibujo"><summary><span class="tit">🗺️ El dibujo: Panel, Aparatos, Botones y Tablero</span></summary><svg viewBox="0 0 760 690" role="img" aria-label="Dibujo: el tablero pasa sus botones a Botones, que comparte los enchufes con Aparatos; el Panel lo enseña todo" style="width:100%;max-width:760px;display:block;margin:10px auto" font-family="system-ui,sans-serif" font-size="15" fill="#e2e8f0" text-anchor="middle"><defs><marker id="fl" viewBox="0 0 10 10" refX="8" refY="5" markerWidth="7" markerHeight="7" orient="auto-start-reverse"><path d="M0 0L10 5L0 10z" fill="#fbbf24"/></marker></defs>
<rect x="400" y="8" width="340" height="76" rx="12" fill="#33290f" stroke="#fbbf24" stroke-width="2"/><text x="570" y="38" font-size="19" font-weight="bold" fill="#fbbf24">🖥️ TABLEROS (los que mandan)</text><text x="570" y="64">cada uno, sus 36 botones</text>
<path d="M570 86V146" stroke="#fbbf24" stroke-width="4" marker-end="url(#fl)"/><text x="556" y="122" text-anchor="end" fill="#fbbf24">📥 Leer (cuando tú lo pulsas)</text>
<ellipse cx="260" cy="310" rx="245" ry="158" fill="#22c55e" fill-opacity=".16" stroke="#22c55e" stroke-width="3"/><ellipse cx="500" cy="310" rx="245" ry="158" fill="#38bdf8" fill-opacity=".16" stroke="#38bdf8" stroke-width="3"/>
<text x="190" y="206" font-size="19" font-weight="bold" fill="#4ade80">📡 APARATOS</text><text x="570" y="206" font-size="19" font-weight="bold" fill="#38bdf8">🎛️ BOTONES</text>
<text x="136" y="268" font-weight="bold">Solo aparatos</text><text x="136" y="294">Router</text><text x="136" y="317">Repetidor</text><text x="136" y="340">Decodificador</text><text x="136" y="372" font-size="13" fill="#94a3b8">no tienen enchufe</text>
<text x="380" y="256" font-weight="bold">En los dos</text><text x="380" y="282">Cámaras</text><text x="380" y="305">Lámparas</text><text x="380" y="328">Hub, cargador...</text><text x="380" y="360" font-size="13" fill="#94a3b8">tienen enchufe:</text><text x="380" y="378" font-size="13" fill="#94a3b8">es la misma cosa</text>
<text x="626" y="268" font-weight="bold">Solo botones</text><text x="626" y="294">Infrarrojos</text><text x="626" y="317">«Botón 7»</text><text x="626" y="340">sin estrenar</text>
<path d="M190 468V540" stroke="#fbbf24" stroke-width="4" marker-end="url(#fl)"/><path d="M570 540V468" stroke="#fbbf24" stroke-width="4" marker-end="url(#fl)" marker-start="url(#fl)"/><text x="204" y="510" text-anchor="start" fill="#fbbf24">qué hay y cómo está</text><text x="556" y="510" text-anchor="end" fill="#fbbf24">encender y apagar</text>
<rect x="20" y="546" width="720" height="130" rx="14" fill="#1e293b" stroke="#e2e8f0" stroke-width="2"/><text x="380" y="578" font-size="19" font-weight="bold">🏠 PANEL: la pantalla</text><text x="380" y="606">No guarda nada suyo. Enseña todos los aparatos y sus luces,</text><text x="380" y="628">y desde él enciendes, apagas o reinicias.</text><text x="380" y="656" font-size="13" fill="#94a3b8">Un botón que no está en Aparatos solo sale aquí mientras está encendido.</text></svg><ul><li><b>📡 Aparatos</b> es la lista de lo que tienes en casa. Cada ficha dice su IP, su enchufe y si se vigila.</li><li><b>🎛️ Botones</b> son los mandos de los enchufes. Los de cada tablero, en su pestaña, y los hechos a mano en otra.</li><li><b>En medio</b> está lo que tiene enchufe: sale en los dos sitios, pero es una sola cosa. Si cambias su nombre en uno, cambia en el otro. Solo los que tienen IP pueden llevar otro nombre que su botón.</li><li><b>🏠 Panel</b> es solo la pantalla: junta los dos para mirar y mandar.</li><li><b>👁️ Qué se vigila</b> son las casillas de «Vigilar» de todos los aparatos, juntas.</li></ul></details>
<details id="copiar"><summary><span class="tit">📥 Los botones de cada tablero</span></summary><p>Cada tablero está en una parte de la casa y llega a unos enchufes sí y a otros no. Por eso en <b>🎛️ Botones</b> cada uno tiene su pestaña, con sus 36 botones. Caben 4 tableros.</p><ol><li>Abre la pestaña del tablero y pulsa <b>📥 Leer</b>. Salen los que tengas en 🧩 Periféricos, en ese orden.</li><li>Te dice cuántos son nuevos, cuáles cambian y cuáles se quitan. Todavía no ha tocado nada.</li><li>Acepta, y se copian los 36: del B1 al B18 (Tablero 1) y del B19 al B36 (Tablero 2). Los de los otros tableros no se tocan.</li></ol><ul><li><b>Al pulsar un botón, lo hace su tablero</b>, que es el que está cerca: ESP-NOW, radiofrecuencia o infrarrojos, lo que tenga puesto.</li><li><b>Si ese tablero está apagado</b>, se prueba con otro que tenga el mismo enchufe. Si es ESP-NOW, también con el Watchdog. Te dice quién lo ha mandado.</li><li><b>Manda el tablero:</b> si cambias algo en él, vuelve a leerlo. La pestaña avisa si ha cambiado algo.</li><li><b>✋ Hechos a mano:</b> los enchufes que no están en ningún tablero. Solo estos se crean, se cambian y se arrastran aquí. Leer un tablero no los borra. Los «Botón 7» sin estrenar sí se quitan.</li><li><b>El mismo enchufe en dos tableros</b> es una sola cosa en 📡 Aparatos.</li><li><b>Si no caben todos en 📡 Aparatos</b> (caben 64), se dejan 10 huecos para lo que pongas tú. Los demás se usan igual desde 🎛️ Botones.</li><li><b>🗑️ Olvidar</b> quita de aquí los de un tablero. En el tablero no se toca nada.</li><li>El tablero necesita su programa del 29/12/2026 o más nuevo.</li></ul></details>
<details id="colores"><summary><span class="tit">🚦 Qué significa cada color y cada estado</span></summary><div class="tbl"><table><tr><th>En el panel</th><th>Qué quiere decir</th></tr>
<tr><td>✅ Funciona</td><td>Ha contestado el propio aparato. Es el dato más seguro</td></tr>
<tr><td>❌ No responde</td><td>No contesta ni a su página ni al ping. Puede estar apagado, colgado o sin WiFi</td></tr>
<tr><td>⚠️ Responde al ping, pero no su página</td><td>Está encendido, pero ocupado o medio colgado. Tiene el doble de margen antes de reiniciarlo</td></tr>
<tr><td>🟡 Está en la red, pero no contesta</td><td>Hay algo encendido con esa IP, pero no responde</td></tr>
<tr><td>⏳ Apagado, ahora vuelve</td><td>El Watchdog lo está reiniciando</td></tr>
<tr><td>🛡️ Arrancando</td><td>Acaba de volver la corriente: se le deja tiempo</td></tr>
<tr><td>⏸️ En pausa</td><td>Has parado su vigilancia un rato</td></tr>
<tr><td>🎛️ Apagado a propósito</td><td>Lo has apagado tú: no se vigila ni se vuelve a encender solo</td></tr>
<tr><td>— Sin vigilar</td><td>Está en la lista, pero sin marcar «Vigilar este aparato»</td></tr>
<tr><td>🔵 Encendido / ⚪ Apagado</td><td>Aparato sin IP: es lo que se sabe por su enchufe</td></tr>
<tr><td>🔁 Cambia cada vez que lo pulsas</td><td>Radiofrecuencia con un solo código: no se puede saber cómo queda</td></tr>
<tr><td>❔</td><td>No es seguro. Al lado dice por qué</td></tr></table></div></details>
<details id="fiable"><summary><span class="tit">🎯 ¿Me puedo fiar de lo que dice?</span></summary><p>Cada aparato tiene la línea <b>«¿Es seguro?»</b>. Si hay dudas sale ❔ con el motivo, por ejemplo «va y viene» o «el router no contesta».</p><ul><li><b>Con IP</b> es lo más fiable: contesta el propio aparato.</li><li><b>Sin IP y con ESP-NOW:</b> se sabe que el relé se ha movido, no que el aparato funcione.</li><li><b>Con radiofrecuencia o infrarrojos</b> no hay confirmación: solo se sabe lo último que se mandó.</li><li><b>🔎 Comprobar ahora</b> prueba el ping, la página y si está en la red, y te da su MAC para compararla.</li></ul></details>
<details id="vigilar"><summary><span class="tit">🔎 Cómo evita equivocarse al vigilar</span></summary><ul><li><b>Repite antes de dar un fallo:</b> si no contesta, espera 1,5 s, prueba otra vez y además le hace un ping.</li><li><b>Mira si la culpa es de la red:</b> si no contesta el router, no reinicia nada. Si caen varios a la vez, espera 10 minutos.</li><li><b>De uno en uno:</b> nunca apaga dos aparatos a la vez.</li><li><b>Tras un apagón</b> espera 2 minutos, porque los demás también están arrancando.</li></ul></details>
<details id="reinicio"><summary><span class="tit">🔄 Un reinicio, paso a paso</span></summary><ol><li>Llega a los fallos seguidos que has puesto (3 de fábrica).</li><li>Manda APAGAR y espera a que el enchufe confirme. Si no, repite hasta 3 veces.</li><li>Espera los segundos de apagado. El 2.º intento dura el doble y el 3.º el triple.</li><li>Manda ENCENDER. Si el enchufe no confirma, lo repite 3 veces más.</li><li>Si el enchufe no contesta al Watchdog, se lo pide también a los tableros que lo tengan en un botón.</li><li>Le deja tiempo para arrancar y vuelve a vigilarlo.</li><li>Tras 3 reinicios sin éxito descansa 30 min, luego 1 h, 2 h... hasta 6 h.</li></ol><p>Si se va la luz justo con un aparato apagado, al volver le devuelve la corriente.</p><p><b>⏸️ Pausa la vigilancia antes de actualizar una cámara</b>, para que no le corte la corriente a medias.</p></details>
<details id="aparatos"><summary><span class="tit">📡 Añadir un aparato y rellenar su ficha</span></summary><ol><li>En 📡 Aparatos pulsa <b>➕ Añadir aparato</b>.</li><li>Rellena la ficha y pulsa <b>💾 Guardar cambios</b>.</li><li>En el panel pulsa <b>🔄 Reiniciar</b>, con el aparato funcionando, para ver que su enchufe es el bueno.</li></ol><div class="tbl"><table><tr><th>Casilla</th><th>Qué poner</th></tr>
<tr><td>Vigilar este aparato</td><td>Marcada si quieres que lo compruebe y lo reinicie</td></tr>
<tr><td>IP</td><td>La del aparato. Vacía si no tiene: entonces solo se enciende y se apaga</td></tr>
<tr><td>Cómo se comprueba</td><td><b>Página web:</b> cámaras y tableros. <b>Ping:</b> casi cualquier cosa. <b>Puerto:</b> un servicio concreto. <b>Que esté en la red:</b> ordenadores, móviles y teles, que a menudo no contestan al ping</td></tr>
<tr><td>Reiniciar por ESP-NOW y nº</td><td>El número de su enchufe, el mismo que en el tablero</td></tr>
<tr><td>El relé, con el aparato funcionando, está</td><td>Casi siempre ENCENDIDO. APAGADO solo si el cable va al contacto «normalmente cerrado» (NC)</td></tr>
<tr><td>Reiniciar por RF</td><td>Para enchufes de mando de 433 MHz. Pon el código de apagar y el de encender</td></tr>
<tr><td>Fallos seguidos</td><td>3 va bien. Súbelo si tiene mala cobertura</td></tr>
<tr><td>Segundos apagado</td><td>5 va bien</td></tr>
<tr><td>Segundos que tarda en arrancar</td><td>60 va bien. Súbelo si se reinicia dos veces seguidas</td></tr></table></div><p>Caben 64 aparatos y 50 botones. Para quitar uno: <b>🗑️ Quitar este aparato</b> y luego Guardar.</p></details>
<details id="unidos"><summary><span class="tit">🔗 Cada cosa se crea una sola vez</span></summary><p>Los aparatos y los botones están unidos por su enchufe (el nº o el código RF). Lo que crees, cambies o quites en 🎛️ Botones se hace también en 📡 Aparatos, y al revés. Todo sale en el panel.</p><ul><li><b>Botón nuevo:</b> aparece solo en Aparatos, sin IP. Si quieres que se vigile, ponle su IP en 👁️ Qué se vigila.</li><li><b>Aparato nuevo con enchufe:</b> su botón se crea solo.</li><li><b>Aparato con IP:</b> su nombre y el de su botón pueden ser distintos. Si lo son, la ficha te avisa, por si el número es de otra cosa. Si es el suyo, no pasa nada.</li><li><b>Un mismo enchufe</b> no se puede crear dos veces.</li><li><b>Al quitar</b> un aparato sin IP se quita su botón. El botón de un aparato vigilado no se puede quitar sin quitarle antes el enchufe en Aparatos.</li><li>Los «Botón 7» sin estrenar no salen en Aparatos hasta que les pones nombre. Los de infrarrojos solo están en Botones.</li></ul></details>
<details id="botones"><summary><span class="tit">🎛️ Botones: qué opción elijo</span></summary><p>En <b>✏️ Crear y cambiar botones</b>, cada botón tiene la pregunta <b>«¿Quién manda la orden y cómo?»</b>:</p><div class="tbl"><table><tr><th>Opción</th><th>Cuándo</th></tr>
<tr><td>📡 El WATCHDOG manda ESP-NOW</td><td>Receptores de 4 y 8 relés. Contestan. No necesita ningún tablero</td></tr>
<tr><td>🎛️ Un TABLERO pulsa su botón</td><td>El botón ya está hecho en el tablero. Manda lo que tenga puesto: ESP-NOW o radiofrecuencia</td></tr>
<tr><td>📻 Un TABLERO emite radiofrecuencia</td><td>Enchufes de mando de 433 MHz. Aquí pones el código y lo emite el tablero</td></tr>
<tr><td>📻 El WATCHDOG emite radiofrecuencia</td><td>Solo si le pones un emisor al Watchdog</td></tr>
<tr><td>📡📻 ESP-NOW y radiofrecuencia a la vez</td><td>Enchufes que tienen puestas las dos cosas en el tablero. Lo manda el tablero</td></tr>
<tr><td>📺 El WATCHDOG emite infrarrojos</td><td>Teles y aparatos con mando. Solo si le pones un emisor de infrarrojos</td></tr></table></div><p><b>Si apagas un aparato vigilado con su botón</b>, el Watchdog deja de vigilarlo y no lo vuelve a encender. Al encenderlo, sigue vigilándolo solo. Lo mismo si lo apagas desde un tablero o con la Alexa, siempre que su enchufe confirme.</p><p>Los números 64 y 127 no se pueden usar: son de los tableros. Dos enchufes con el mismo número se encienden y se apagan a la vez.</p></details>
<details id="rf"><summary><span class="tit">📻 Radiofrecuencia: ¿qué tablero la emite?</span></summary><p><b>Emite un solo tablero, aunque haya varios encendidos.</b> Primero se lo pide al tablero que tiene ese código en uno de sus botones. Si no lo tiene ninguno, o está apagado, sigue el orden de la lista de 🧩 Periféricos:</p><ol><li>Se lo pide al <b>primero</b> que tenga marcado «Lo tengo y puede emitir».</li><li>Si contesta «hecho», ahí se acaba. A los demás no les pide nada.</li><li>Pasa al siguiente si ese está apagado, tiene mal la contraseña o lleva un programa antiguo.</li><li>Si recibe la orden pero no contesta a tiempo, <b>no</b> prueba con otro, para que no salga dos veces, y te avisa de que no sabe si se hizo.</li></ol><ul><li><b>Pon primero el tablero más cercano a los enchufes.</b> Arrástralos para cambiar el orden y pulsa 💾 Guardar.</li><li><b>Los tableros necesitan</b> el programa del 28/12/2026 o más nuevo (V_31_14_2, o V_31_5_13_2-223).</li><li><b>Si el código es de un botón del tablero</b>, cambia también su luz, y el Watchdog aprende si está encendido o apagado.</li><li><b>La radiofrecuencia no contesta nunca</b> y a veces se pierde. Si no hace nada, vuelve a pulsar.</li><li><b>Con dos códigos</b> (encender y apagar), pon los dos. Con uno solo, si se pierde una orden puede quedarse al revés.</li><li><b>Si un tablero lleva receptor</b> de radiofrecuencia, puede oír el código de otro y creer que han pulsado un mando: no lo repite, pero su luz podría quedar al revés. Con solo emisor no pasa.</li></ul></details>
<details id="tableros"><summary><span class="tit">🔁 Qué comparten el Watchdog y los tableros</span></summary><ul><li><b>La luz va con el enchufe, no con el número del botón.</b> Si el B1 de un tablero y el B14 de otro mandan el mismo ESP-NOW (o el mismo código RF), se encienden los dos, y aquí también. Si el B1 de cada uno manda una cosa distinta, no se tocan.</li><li><b>Si un tablero no tiene ese enchufe</b>, no se le enciende nada.</li><li><b>Vale para los 36 botones</b> y va por el WiFi de casa: da igual que el tablero esté lejos.</li><li><b>Solo se cuentan las luces.</b> Nunca se repite la orden al enchufe.</li><li><b>Sin ningún tablero encendido</b>, los cambios se guardan aquí, aunque el Watchdog se reinicie. Se le pasan al primero que se encienda.</li><li><b>Gana el último cambio.</b></li><li><b>Hace falta</b> que los tableros lleven la V_31_14_4 o la V_31_5_13_4-223 (29/12/2026), o más nueva, y el Watchdog la v3.3. Los más antiguos no entienden estos mensajes.</li><li><b>Los infrarrojos no se comparten:</b> el mando no dice a qué aparato va.</li><li><b>El ACK</b> es el «hecho» que contesta el enchufe. Si un tablero no lo oye porque está lejos, se lo cuentan los demás. Confirman los receptores desde su v2.3.</li><li><b>El canal</b> sale arriba en el panel. Las órdenes ESP-NOW solo llegan si el enchufe y quien las manda están en el mismo.</li></ul></details>
<details id="perif"><summary><span class="tit">🧩 Periféricos: qué puedo conectar y dónde</span></summary><p>Marca solo lo que hayas puesto. Lo que no esté marcado, ni se mira.</p><div class="tbl"><table><tr><th>Pieza</th><th>Patas del ESP32</th><th>Alimentación</th></tr>
<tr><td>FS1000A (emisor RF)</td><td>DATA → 4</td><td>5 V</td></tr>
<tr><td>CC1101 (emisor RF)</td><td>GDO0 → 4 · CSN → 5 · SCK → 18 · MISO → 19 · MOSI → 23</td><td><b>3,3 V. ¡Nunca 5 V!</b></td></tr>
<tr><td>Emisor de infrarrojos</td><td>27</td><td>Según el módulo</td></tr>
<tr><td>Receptor de infrarrojos</td><td>26</td><td>3,3 V</td></tr>
<tr><td>DHT22 o DHT11 (temperatura)</td><td>25</td><td>3,3 V</td></tr></table></div><ul><li>FS1000A o CC1101, no los dos. El CC1101 se detecta solo; el FS1000A no se puede detectar.</li><li>El receptor de infrarrojos copia mandos de tipo NEC, no todos.</li><li>La temperatura sale arriba en el panel.</li></ul></details>
<details id="orden"><summary><span class="tit">🏷️ Orden, grupos y foto</span></summary><ul><li><b>Panel, casilla «Ordenar por IP»:</b> marcada, salen por IP; sin marcar, en tu orden. Tu orden no se pierde.</li><li><b>Arrastrar:</b> en el PC, coge el aparato por cualquier parte. En el móvil, mantenlo pulsado un momento. En 📡 Aparatos también valen ☰ y ▲ ▼. Se guarda solo.</li><li><b>Botón «Ordenar por IP» de Aparatos:</b> ese sí borra el orden puesto a mano dentro de cada grupo.</li><li><b>Añadir título de grupo</b> y arrastra debajo sus aparatos. Caben 12.</li><li><b>La foto</b> se pone abajo del todo en el panel. No va en la copia de seguridad.</li></ul></details>
<details id="copia"><summary><span class="tit">💾 Copia de seguridad, contraseña y Telegram</span></summary><ul><li><b>Antes de actualizar</b>, en ⚙️ Config pulsa <b>Descargar config.json</b>. Para recuperarla: <b>Importar y reiniciar</b>.</li><li><b>⚠️ Ese fichero lleva tus contraseñas:</b> no lo subas a GitHub ni se lo mandes a nadie.</li><li><b>Cambia la contraseña de fábrica</b> (1234) en ⚙️ Config. El usuario es siempre <code>admin</code>.</li><li><b>Telegram:</b> pon el token del bot y el Chat ID, guarda y pulsa el mensaje de prueba. Avisa cuando reinicia algo, cuando vuelve y cuando no hay manera.</li></ul></details>
<details id="actualizar"><summary><span class="tit">⬆️ Poner una versión nueva</span></summary><ol><li>Haz la copia de seguridad.</li><li>En GitHub Desktop, repositorio <b>watchdog32</b>: <b>Fetch origin</b> y elige la rama con el número más alto, o la que te hayan dicho.</li><li>Cierra y vuelve a abrir el IDE de Arduino, y abre <code>watchdog32.ino</code>.</li><li>En <b>Herramientas → Partition Scheme</b> tiene que estar <b>Minimal SPIFFS (1.9MB APP with OTA/128KB SPIFFS)</b>. Si no, no compila y te lo dice.</li><li>Programa → <b>Exportar binario compilado</b>.</li><li>En ⬆️ Actualizar, elige <code>watchdog32.ino.bin</code> (ni «bootloader», ni «partitions», ni «merged»).</li><li>Mira arriba en el panel que ponga la versión nueva.</li></ol><p>La configuración se conserva. Si se corta a medias, sigue el programa de antes. El número de la rama y el de la versión son distintos: la rama 14 es la v3.2.</p><p><b>Para pasar de la v3.0 o anterior a la v3.2 hace falta el cable USB, una sola vez:</b> cambia el reparto de la memoria, y eso no se puede hacer por WiFi. La configuración se queda. El registro y la foto del panel se pierden.</p></details>
<details id="bloqueo"><summary><span class="tit">🔒 Bloquear la placa: no tiene vuelta atrás</span></summary>
<p><b>Este programa no lleva bloqueo.</b> Tu placa se puede volver a grabar siempre que quieras. El bloqueo está aparte, en el repositorio WATCHDOG_VS (VS Code).</p>
<p style="margin-top:8px"><b>⚠️ Una placa bloqueada se queda bloqueada para siempre.</b> Al bloquearla se queman unos fusibles dentro del chip. El programa se puede cambiar por otro; los fusibles, no.</p>
<div class="tbl" style="margin-top:8px"><table><tr><th>¿Qué se puede hacer?</th><th>Placa normal</th><th>Bloqueo de pruebas</th><th>Bloqueo definitivo (aún sin hacer)</th></tr>
<tr><td>Copiar el programa leyendo el chip</td><td>Sí</td><td>Solo se leen datos revueltos, pero aún no protege del todo</td><td>No</td></tr>
<tr><td>Grabar otro programa por USB</td><td>Sí</td><td>Sí, con una orden especial</td><td>No</td></tr>
<tr><td>Actualizar en <code>/update</code></td><td>Sí</td><td>Solo programas firmados con tu clave</td><td>Solo programas firmados con tu clave</td></tr>
<tr><td>Volver a dejarla como nueva</td><td>Sí</td><td><b>No</b></td><td><b>No</b></td></tr></table></div>
<ul style="padding-left:20px;margin-top:8px"><li>Pruébalo antes en una placa suelta que no te importe perder.</li><li>Guarda <b>dos copias</b> de tu clave de firma (<code>clave_firma.pem</code>). Si la pierdes, no podrás volver a actualizar esa placa por <code>/update</code>.</li><li>No la desenchufes mientras se bloquea (el primer minuto y medio): puede quedar inservible.</li></ul></details>
<details id="problemas"><summary><span class="tit">❓ Problemas y mensajes</span></summary><div class="tbl"><table><tr><th>Lo que ves</th><th>Qué mirar</th></tr>
<tr><td>El enchufe no confirma</td><td>Canal, nº de botón o receptor antiguo (confirman desde su v2.3)</td></tr>
<tr><td>«El enchufe NO ha cortado»</td><td>Nº de botón equivocado, o el relé puesto al revés en su ficha</td></tr>
<tr><td>Se enciende cuando debería apagarse</td><td>Cambia «El relé, con el aparato funcionando, está» en su ficha</td></tr>
<tr><td>«Su enchufe es el del botón…»</td><td>Puede que el número sea el de otra cosa. Compruébalo en 🎛️ Botones antes de fiarte</td></tr>
<tr><td>«Hay que actualizar su programa»</td><td>Ese tablero lleva una versión antigua y no sabe emitir lo que le piden</td></tr>
<tr><td>«Contraseña incorrecta» en un tablero</td><td>Pon en 🧩 Periféricos la contraseña de la web de ese tablero</td></tr>
<tr><td>«No ha contestado a tiempo»</td><td>El tablero puede haberlo hecho o no: míralo antes de repetir</td></tr>
<tr><td>«Lo ha mandado», pero no pasa nada</td><td>La radiofrecuencia se ha perdido: repite. Si sigue igual, pruébalo desde el propio tablero o pon primero otro más cercano</td></tr>
<tr><td>«Responde al ping, pero no su página»</td><td>La cámara está medio colgada o muy ocupada. Si es un aparato sin página web, ponlo en «Ping»</td></tr>
<tr><td>Mi ordenador sale apagado y está encendido</td><td>Pon «Que esté en la red» en «Cómo se comprueba»</td></tr>
<tr><td>«Habría que reiniciarlo… pero no tiene marcado ni ESP-NOW ni RF»</td><td>Es solo un aviso: no contestaba, y no tiene enchufe para reiniciarlo. Si suele estar apagado, desmarca «Vigilar este aparato»</td></tr>
<tr><td>Se reinicia dos veces seguidas</td><td>Sube los «segundos que tarda en arrancar»</td></tr>
<tr><td>La luz del tablero se enciende y a los 4 segundos se apaga</td><td>El tablero no ha oído la confirmación del enchufe. Mira la cobertura y el canal</td></tr>
<tr><td>No entras en la web</td><td>Busca con el móvil la WiFi <code>Watchdog32-Config</code> (clave <code>watchdog32</code>) y entra en <code>http://192.168.4.1</code>. Sale cuando no puede conectarse a la tuya</td></tr></table></div></details>
</div><p class="nota" id="nada" hidden>No sale nada con eso. Prueba con una sola palabra.</p>
<script>
const $=i=>document.getElementById(i),T=[...document.querySelectorAll('#temas>details')],N=s=>s.toLowerCase().normalize('NFD').replace(/[\u0300-\u036f]/g,'');
$('busca').oninput=()=>{const q=N($('busca').value).split(/\s+/).filter(Boolean);let n=0;T.forEach(t=>{const x=N(t.textContent),v=q.every(p=>x.includes(p));t.hidden=!v;t.open=v&&q.length>0;n+=v});$('nada').hidden=n>0};
$('todo').onclick=()=>{const a=T.some(t=>!t.open);T.forEach(t=>t.open=a);$('todo').textContent=a?'Cerrar todo':'Abrir todo'};
const ir=()=>{const t=location.hash&&$(location.hash.slice(1));if(t&&t.open===false){t.open=true;t.scrollIntoView()}};onhashchange=ir;ir();
</script></body></html>)html";
#endif
