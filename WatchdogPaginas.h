#ifndef WATCHDOG_PAGINAS_H
#define WATCHDOG_PAGINAS_H
// Páginas fijas (van en la flash). Los datos los piden ellas mismas en JSON.
#include <Arduino.h>

#define CABECERA_HTML "<!DOCTYPE html><html lang='es'><head><meta charset='UTF-8'><meta name='viewport' content='width=device-width,initial-scale=1'><link rel='stylesheet' href='/estilo.css?v2'>"
#define MENU_HTML "<nav class='nav'><a href='/'>🏠 Panel</a><a href='/dispositivos'>📡 Aparatos</a><a href='/log'>📋 Registro</a><a href='/configWiFi'>📶 WiFi</a><a href='/config'>⚙️ Config</a><a href='/update'>⬆️ Actualizar</a><a href='/ayuda'>📖 Ayuda</a></nav>"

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
.ap.ok{border-left-color:#22c55e}.ap.mal{border-left-color:#ef4444}.ap.med{border-left-color:#f59e0b}
.ap b.n{font-size:1.08rem;overflow-wrap:anywhere}.ap .e{font-weight:bold;margin:6px 0}.ok .e{color:#4ade80}.mal .e{color:#f87171}.med .e{color:#fbbf24}
.ap dl{display:grid;grid-template-columns:auto 1fr;gap:2px 12px;font-size:.84rem;margin-bottom:10px}.ap dt{color:#94a3b8}.ap dd{overflow-wrap:anywhere}
details{border:1px solid #334155;border-radius:10px;padding:10px 14px;margin-bottom:10px;background:#1e293b}summary{cursor:pointer;font-weight:600;overflow-wrap:anywhere}
.tbl{overflow-x:auto}table{width:100%;border-collapse:collapse;font-size:.88rem}th{color:#38bdf8;text-align:left;padding:7px}td{padding:7px;border-top:1px solid #334155;vertical-align:top}
.malo{color:#f87171}
.mover{float:right;display:inline-flex;gap:4px;margin-left:8px}.mover button{padding:4px 9px;font-size:.8rem}
.asa{background:#334155;border-radius:8px;padding:4px 12px;cursor:grab;touch-action:none;user-select:none;-webkit-user-select:none}
.llevando{outline:2px solid #38bdf8;opacity:.85}
)css";

// Compara las IP como números (.9 antes que .10); los nombres van detrás y los vacíos al final
#define JS_POR_IP R"js(const claveIP=s=>/^\d+(\.\d+){3}$/.test(s)?'1'+s.split('.').map(n=>n.padStart(3,'0')).join('.'):s?'2'+s:'3';
const porIP=(a,b)=>claveIP(a.ip)<claveIP(b.ip)?-1:claveIP(a.ip)>claveIP(b.ip)?1:0;
)js"

static const char PAG_PANEL[] PROGMEM = CABECERA_HTML R"html(<title>🐕 Watchdog</title></head><body>
<h1>🐕 Watchdog ESP32</h1>)html" MENU_HTML R"html(
<div class="ip-bar" id="barra">Cargando...</div><div id="avisos"></div>
<div class="card fila"><b id="pausaTxt" style="flex:1 1 260px"></b>
<button onclick="pausa(-1,15)">⏸️ Pausar 15 min</button><button onclick="pausa(-1,60)">⏸️ Pausar 1 h</button><button class="btn-green" onclick="pausa(-1,0)">▶️ Reanudar</button>
<small style="flex-basis:100%">Pausa la vigilancia antes de grabar el programa de una cámara o de desenchufar algo, para que no se le corte la corriente a medias.</small></div>
<label class="chk" style="margin:0 4px 12px"><input type="checkbox" id="porip"><span>🔢 Ordenar por IP <small>(sin marcar: en el orden que coloques en 📡 Aparatos)</small></span></label>
<div class="rejilla" id="aps"></div>
<p style="text-align:center;margin-top:14px"><a class="btn btn-green" style="text-decoration:none;display:inline-block" href="/dispositivos#nuevo">➕ Añadir aparato</a></p>
<details style="margin-top:14px"><summary>🧪 Mandar una orden suelta (para pruebas)</summary>
<div class="form2"><form action="/testESP" method="POST"><label>Código ESP-NOW (botón × 2 − 1 = ON, botón × 2 = OFF)<input type="number" name="codigo" min="1" max="510" required placeholder="9 = botón 5 ON"></label><br><button class="btn-blue">📡 Enviar ESP-NOW</button></form>
<form action="/testRF" method="POST"><label>Código RF 433 MHz<input type="number" name="codigoRF" min="1" max="16777215" required placeholder="12345678"></label><br><button class="btn-orange">📻 Enviar RF</button></form></div></details>
<script>
)html" JS_POR_IP R"html(const $=i=>document.getElementById(i),E=(t,c,x)=>{const e=document.createElement(t);if(c)e.className=c;if(x!=null)e.textContent=x;return e};
const NOTA={ok:['✅ Funciona','ok'],inactivo:['— Sin vigilar',''],apagado:['⏳ Apagado, ahora vuelve','med'],gracia:['🛡️ Arrancando','med'],pausa:['⏸️ En pausa','med'],esperando:['🔎 Sin comprobar todavía',''],medias:['⚠️ Responde al ping, pero no su página','med'],caido:['❌ No responde','mal'],sinip:['❓ Falta la IP','med']};
async function mandar(d){await fetch('/accion',{method:'POST',body:new URLSearchParams(d)});ver()}
function pausa(i,m){mandar({a:'pausa',i:i,min:m})}
function reiniciar(i,n){if(confirm('¿Cortar la corriente a «'+n+'» y volver a encenderlo?'))mandar({a:'reiniciar',i:i})}
$('porip').onchange=e=>mandar({a:'porip',v:e.target.checked?1:0});
let html='';
async function ver(){let d;try{const r=await fetch('/estado',{cache:'no-store'});if(!r.ok)throw 0;d=await r.json()}catch(e){$('barra').textContent='📴 El Watchdog no contesta. Reintentando...';return}
$('barra').innerHTML='';[['IP ',d.ip],['  ·  WiFi ',d.ssid+' ('+d.rssi+' dBm)'],['  ·  Canal ',d.canal],['  ·  Encendido ',d.uptime],['  ·  ',d.ver]].forEach(p=>{$('barra').append(p[0],E('span','',p[1]))});
$('avisos').innerHTML='';const av=[];if(d.clave1234)av.push('⚠️ Sigues con la contraseña de fábrica 1234. Cámbiala en ⚙️ Config.');
if(d.red==1)av.push('🌐 El router no contesta: no se reinicia nada hasta que vuelva.');if(d.red==2)av.push('🌐 Han caído varios aparatos a la vez: parece un fallo de la red. Se espera un rato antes de reiniciar nada.');
if(d.arranque>0)av.push('🛡️ Recién encendido: no se reinicia nada hasta dentro de '+d.arranque+' s.');av.forEach(t=>$('avisos').append(E('div','aviso',t)));
$('pausaTxt').textContent=d.pausa>0?'⏸️ Todo en pausa: quedan '+Math.ceil(d.pausa/60)+' min':'🟢 Vigilando';
$('porip').checked=d.porip;if(d.porip)d.aps.sort(porIP);const s=JSON.stringify(d.aps);if(s==html)return;html=s;$('aps').innerHTML='';
if(!d.aps.length)$('aps').append(E('p','nota','Todavía no hay aparatos. Pulsa ➕ Añadir aparato.'));
d.aps.forEach(a=>{const n=NOTA[a.est]||['?',''],c=E('div','ap '+n[1]);c.append(E('b','n',a.nombre||a.ip||'Aparato '+(a.i+1)));
c.append(E('div','e',n[0]+(a.fallos?' ('+a.fallos+' de '+a.lim+' fallos)':'')));const l=E('dl');const f=(k,v)=>{l.append(E('dt','',k),E('dd','',v))};
f('IP',a.ip||'—');if(a.ms)f('Tarda',a.ms+' ms');if(a.disp>=0)f('Contesta',a.disp+' % de las veces');f('Última vez bien',a.uok);f('Reinicios',a.tot+(a.fecha?' (último: '+a.fecha+')':''));
if(a.enchufe)f('Enchufe',a.enchufe==1?'✅ confirmó la última orden':'⚠️ no confirmó la última orden');c.append(l);
const z=E('div','fila');if(a.metodo){const b=E('button','btn-orange','🔄 Reiniciar');b.disabled=a.est=='apagado';b.onclick=()=>reiniciar(a.i,a.nombre||a.ip);z.append(b)}else z.append(E('small','malo','Sin ESP-NOW ni RF: no se puede reiniciar'));
if(a.est!='inactivo'){const p=E('button','',a.pausa>0?'▶️ Reanudar ('+Math.ceil(a.pausa/60)+' min)':'⏸️ Pausar 30 min');p.onclick=()=>pausa(a.i,a.pausa>0?0:30);z.append(p)}
c.append(z);$('aps').append(c)})}
ver();setInterval(ver,3000);
</script></body></html>)html";

static const char PAG_APARATOS[] PROGMEM = CABECERA_HTML R"html(<title>📡 Aparatos</title></head><body>
<h1>📡 Aparatos vigilados</h1>)html" MENU_HTML R"html(
<div id="msg" class="sub" role="status">Cargando...</div><div class="fila" style="justify-content:center;margin-bottom:12px"><button id="poripya">🔢 Ordenar por IP</button><small>Para colocarlos a mano, arrastra ☰ o usa ▲ ▼. El orden se guarda solo.</small></div>
<div id="lista"></div>
<p style="text-align:center;margin:4px 0 10px"><button class="btn-blue" id="nuevo">➕ Añadir aparato</button> <small id="libres"></small></p>
<div class="fila" style="justify-content:center;position:sticky;bottom:0;background:#0f172a;padding:12px"><button class="btn-green" id="guardar">💾 Guardar cambios</button></div>
<script>
)html" JS_POR_IP R"html(const $=i=>document.getElementById(i);let D=[];
const C=[['nom','Nombre','text','maxlength=32'],['ip','IP','text','maxlength=64 placeholder=192.168.1.100'],['tipo','Cómo se comprueba','sel',[['0','Página web (cámaras, tableros)'],['1','Ping (cualquier aparato)'],['2','Puerto abierto']]],['pto','Puerto (80 si no sabes)','number','min=1 max=65535'],
['uESP','📡 Reiniciar por ESP-NOW','chk'],['bot','Nº de botón / ID del enchufe','number','min=1 max=255'],['est','El relé, con el aparato funcionando, está','sel',[['1','ENCENDIDO (ON)'],['0','APAGADO (OFF)']]],
['uRF','📻 Reiniciar por RF 433 MHz','chk'],['rf','Código RF de apagar','number','min=0 max=16777215'],['rfon','Código RF de encender (0 = el mismo)','number','min=0 max=16777215'],
['mFal','Fallos seguidos para actuar','number','min=1 max=10'],['tAp','Segundos apagado','number','min=1 max=60'],['tGr','Segundos que tarda en arrancar','number','min=10 max=300'],['mac','MAC (solo para apuntarla)','text','maxlength=17']];
const fichas=()=>[...$('lista').children],visibles=()=>fichas().filter(t=>!t.hidden),num=t=>+t.id.slice(1);
function pinta(){$('lista').innerHTML='';D.map((d,i)=>i).sort((a,b)=>vacio(D[a])-vacio(D[b])||D[a].pos-D[b].pos).forEach(i=>{const d=D[i];const t=document.createElement('details');t.id='a'+i;t.open=false;const s=document.createElement('summary');s.innerHTML='<span class="mover"><button title="Subir" aria-label="Subir">▲</button><button title="Bajar" aria-label="Bajar">▼</button><span class="asa" title="Arrastra para moverlo">☰</span></span><span class="tit"></span>';const [su,ba]=s.querySelectorAll('button'),asa=s.querySelector('.asa');su.onclick=e=>{e.preventDefault();if(mueve(t,-1))guardaOrden()};ba.onclick=e=>{e.preventDefault();if(mueve(t,1))guardaOrden()};asa.onclick=e=>e.preventDefault();asa.onpointerdown=e=>arrastra(e,t);t.append(s);
const act=document.createElement('label');act.className='chk';act.innerHTML='<input type="checkbox" data-c="act"><span><b>Vigilar este aparato</b></span>';act.firstChild.checked=d.act;t.append(act);
const g=document.createElement('div');g.className='form2';C.forEach(c=>{const l=document.createElement('label');if(c[2]=='chk'){l.className='chk';l.innerHTML='<input type="checkbox" data-c="'+c[0]+'"><span></span>';l.lastChild.textContent=c[1];l.firstChild.checked=d[c[0]]}
else if(c[2]=='sel'){l.textContent=c[1];const x=document.createElement('select');x.dataset.c=c[0];c[3].forEach(o=>x.add(new Option(o[1],o[0])));x.value=d[c[0]];l.append(x)}
else{l.textContent=c[1];l.insertAdjacentHTML('beforeend','<input type="'+c[2]+'" data-c="'+c[0]+'" '+c[3]+'>');l.lastChild.value=d[c[0]]}g.append(l)});t.append(g);
const av=document.createElement('p');av.className='malo';t.append(av);const q=document.createElement('button');q.className='btn-red';q.style.marginTop='10px';q.textContent='🗑️ Quitar este aparato';q.onclick=()=>quitar(i);t.append(q);t.hidden=vacio(d);t.addEventListener('input',()=>rev(i));$('lista').append(t)});numera();libres()}
function numera(){fichas().forEach(t=>rev(num(t)))}
// Se mueve el vecino y no la ficha cogida: así el dedo o el ratón no la sueltan
function mueve(t,d){const v=visibles(),o=v[v.indexOf(t)+d];if(!o)return false;if(d<0)t.after(o);else t.before(o);numera();return true}
function arrastra(e,t){if(e.button)return;e.preventDefault();const id=e.pointerId,antes=fichas().map(num).join();let y=e.clientY;t.classList.add('llevando');
const paso=()=>{for(let k=0;k<D.length;k++){const v=visibles(),i=v.indexOf(t),a=v[i-1]&&v[i-1].getBoundingClientRect(),b=v[i+1]&&v[i+1].getBoundingClientRect();if(a&&y<a.top+a.height/2)mueve(t,-1);else if(b&&y>b.top+b.height/2)mueve(t,1);else break}};
const reloj=setInterval(()=>{if(y<70)scrollBy(0,-12);else if(y>innerHeight-110)scrollBy(0,12);else return;paso()},30);
const mov=e=>{if(e.pointerId==id){y=e.clientY;paso()}},fin=e=>{if(e.pointerId!=id)return;clearInterval(reloj);t.classList.remove('llevando');removeEventListener('pointermove',mov);removeEventListener('pointerup',fin);removeEventListener('pointercancel',fin);if(fichas().map(num).join()!=antes)guardaOrden()};
addEventListener('pointermove',mov);addEventListener('pointerup',fin);addEventListener('pointercancel',fin)}
async function mandaOrden(){const r=await fetch('/accion',{method:'POST',body:new URLSearchParams({a:'orden',v:fichas().map(num).join()})});if(!r.ok)throw 0}
let cola=Promise.resolve();function guardaOrden(){cola=cola.then(mandaOrden).then(()=>$('msg').textContent='✅ Orden guardado').catch(()=>$('msg').textContent='❌ No se pudo guardar el orden')}
$('poripya').onclick=()=>{if(!confirm('¿Colocar todos por IP? Se pierde el orden que hayas puesto a mano.'))return;const l=visibles().map(t=>({t,ip:val(num(t),'ip')})).sort(porIP),h=fichas().find(t=>t.hidden)||null;l.forEach(x=>$('lista').insertBefore(x.t,h));numera();guardaOrden()};
const vacio=d=>!d.nom&&!d.ip;
function libres(){const n=D.filter((_,i)=>$('a'+i).hidden).length;$('nuevo').disabled=!n;$('libres').textContent=n?'Quedan '+n+' de '+D.length:'No queda sitio: ya tienes '+D.length+'. Quita alguno para añadir otro.'}
function nuevo(){const t=fichas().find(t=>t.hidden);if(!t)return;const i=num(t);t.hidden=false;t.open=true;t.querySelector('[data-c=act]').checked=true;rev(i);libres();$('msg').textContent='Rellena los datos del aparato nuevo y pulsa 💾 Guardar cambios.';t.scrollIntoView();t.querySelector('[data-c=nom]').focus({preventScroll:true})}
$('nuevo').onclick=nuevo;
function quitar(i){if(!confirm('¿Quitar «'+(val(i,'nom')||val(i,'ip')||'este aparato')+'» de la lista?'))return;const t=$('a'+i);Object.entries({nom:'',ip:'',tipo:0,pto:80,bot:1,est:1,rf:0,rfon:0,mFal:3,tAp:5,tGr:60,mac:'00:00:00:00:00:00'}).forEach(([c,v])=>t.querySelector('[data-c='+c+']').value=v);['act','uESP','uRF'].forEach(c=>t.querySelector('[data-c='+c+']').checked=false);t.hidden=true;$('lista').append(t);numera();libres();$('msg').textContent='Quitado. Pulsa 💾 Guardar cambios para confirmarlo.'}
const val=(i,c)=>{const e=$('a'+i).querySelector('[data-c='+c+']');return e.type=='checkbox'?e.checked:e.value.trim()};
const IPOK=s=>/^(\d{1,3})(\.\d{1,3}){3}$/.test(s)?s.split('.').every(n=>n<256):/^[a-z0-9-]*[a-z][a-z0-9.-]*$/i.test(s);
function cambiado(i){return ['act',...C.map(c=>c[0])].some(c=>String(val(i,c))!=String(D[i][c]))}
function rev(i){const t=$('a'+i),a=[],act=val(i,'act'),ip=val(i,'ip');t.querySelector('.tit').textContent=(act?'🟢 ':'⚪ ')+(visibles().indexOf(t)+1)+'. '+(val(i,'nom')||'(vacío)')+(ip?' · '+ip:'')+(cambiado(i)?' ✏️':'');
if(ip&&!IPOK(ip))a.push('La IP no parece correcta.');if(act&&!ip)a.push('Falta la IP.');if(act&&!val(i,'uESP')&&!(val(i,'uRF')&&+val(i,'rf')))a.push('Sin ESP-NOW ni RF solo avisará: no podrá reiniciarlo.');
if(ip)D.forEach((_,j)=>{if(j!=i&&$('a'+j)&&val(j,'ip')==ip)a.push('«'+(val(j,'nom')||'Otro aparato')+'» tiene la misma IP.')});
if(val(i,'uRF')&&+val(i,'rf')&&!+val(i,'rfon'))a.push('Con un solo código RF no se sabe si queda encendido o apagado. Si tu enchufe tiene dos (ON y OFF), pon los dos.');
t.querySelector('p.malo').textContent=a.length?'⚠️ '+a.join(' '):''}
async function cargar(){D=await(await fetch('/api/dispositivos',{cache:'no-store'})).json();pinta()}
cargar().then(()=>$('msg').textContent='Toca un aparato para abrirlo. Los cambiados llevan ✏️ hasta que guardes.').then(()=>{if(location.hash=='#nuevo'){history.replaceState(0,'','/dispositivos');nuevo()}}).catch(()=>$('msg').textContent='❌ No se pudo leer la lista');
$('guardar').onclick=async()=>{const lotes=[];let n=0,p;D.forEach((_,i)=>{if(!cambiado(i))return;if(n++%8==0)lotes.push(p=new URLSearchParams());['act',...C.map(c=>c[0])].forEach(c=>{const v=val(i,c);if(v!==false)p.set('d'+i+'_'+c,v===true?1:v)})});
if(!n){$('msg').textContent='No hay cambios que guardar.';return}$('guardar').disabled=true;try{for(const l of lotes){const r=await fetch('/guardarDispositivos',{method:'POST',body:l});if(!r.ok)throw 0}await cola;await mandaOrden();await cargar();$('msg').textContent='✅ Guardado ('+n+')';}catch(e){$('msg').textContent='❌ No se pudo guardar todo. Vuelve a abrir esta página y mira qué falta.'}$('guardar').disabled=false};
window.onbeforeunload=e=>{if(D.some((_,i)=>$('a'+i)&&cambiado(i)))e.preventDefault()};
</script></body></html>)html";

static const char PAG_UPDATE[] PROGMEM = CABECERA_HTML R"html(<title>⬆️ Actualizar</title></head><body>
<h1>⬆️ Actualizar el programa</h1>)html" MENU_HTML R"html(
<div class="card" style="max-width:640px;margin:auto"><p>Versión instalada: <b>)html" VERSION_WD " (" FECHA_WD R"html()</b></p>
<ol style="padding-left:20px;margin:12px 0"><li>En Arduino: <b>Programa → Exportar binario compilado</b>.</li><li>Elige aquí el fichero que acaba en <code>watchdog32.ino.bin</code> (ni el «bootloader», ni el «partitions», ni el «merged»).</li><li>Pulsa Actualizar y no cierres la página.</li></ol>
<input type="file" id="f" accept=".bin"><br><br><button class="btn-green" id="b">⬆️ Actualizar</button>
<progress id="p" max="100" value="0" style="width:100%;margin-top:14px;display:none"></progress><p id="m" role="status" style="margin-top:10px"></p>
<p class="nota">Solo admite el programa del Watchdog: si eliges por error el de una cámara, lo rechaza. La configuración se conserva.</p></div>
<script>
const $=i=>document.getElementById(i);
$('b').onclick=()=>{const f=$('f').files[0];if(!f){$('m').textContent='Elige primero el fichero .bin';return}
$('b').disabled=true;$('p').style.display='block';const x=new XMLHttpRequest(),d=new FormData();d.append('programa',f);
x.upload.onprogress=e=>{const n=Math.round(e.loaded*100/e.total);$('p').value=n;$('m').textContent=n<100?'Subiendo... '+n+' %':'Comprobando...'};
x.onload=()=>{$('m').textContent=x.responseText;if(x.status==200)setTimeout(()=>location.href='/',15000);else $('b').disabled=false};
x.onerror=()=>{$('m').textContent='❌ Se cortó la conexión. Sigue el programa de antes: vuelve a intentarlo.';$('b').disabled=false};
x.open('POST','/update');x.send(d)};
</script></body></html>)html";

static const char PAG_AYUDA[] PROGMEM = CABECERA_HTML R"html(<title>📖 Ayuda</title></head><body>
<h1>📖 Ayuda del Watchdog</h1>)html" MENU_HTML R"html(
<div class="card"><h2>🐕 Qué hace</h2><p>Comprueba cada poco que tus cámaras y tableros contestan. Si uno se queda colgado, manda a su enchufe la orden de cortar la corriente, espera unos segundos y se la devuelve.</p></div>
<div class="card"><h2>🔎 Cómo evita equivocarse</h2><ul style="padding-left:20px">
<li><b>Repite antes de dar un fallo:</b> si no contesta, espera 1,5 s, prueba otra vez y además le hace un ping.</li>
<li><b>Distingue «apagado» de «ocupado»:</b> si contesta al ping pero no su página, le da el doble de margen.</li>
<li><b>Mira si la culpa es de la red:</b> si no contesta el router, no reinicia nada. Si caen varios a la vez, espera 10 minutos.</li>
<li><b>De uno en uno:</b> nunca apaga dos aparatos a la vez.</li>
<li><b>Tras un apagón</b> espera 2 minutos, porque los demás también están arrancando.</li></ul></div>
<div class="card"><h2>🔄 Un reinicio, paso a paso</h2><ol style="padding-left:20px">
<li>Llega a los fallos seguidos que has puesto (3 de fábrica).</li><li>Manda APAGAR y espera a que el enchufe confirme. Si no, repite hasta 3 veces.</li>
<li>Espera los segundos de apagado. El 2.º intento dura el doble y el 3.º el triple.</li><li>Manda ENCENDER. Si el enchufe no confirma, lo repite 3 veces más.</li>
<li>Le deja tiempo para arrancar y vuelve a vigilarlo.</li><li>Tras 3 reinicios sin éxito descansa 30 min, luego 1 h, 2 h... hasta 6 h.</li></ol>
<p style="margin-top:8px">Si se va la luz justo con un aparato apagado, al volver le devuelve la corriente.</p></div>
<div class="card"><h2>📡 ESP-NOW y 📻 RF</h2><p><b>ESP-NOW es lo más seguro:</b> la orden dice «enciende» o «apaga» y el enchufe contesta. El enchufe tiene que estar en el <b>mismo canal</b> que el WiFi del Watchdog (sale arriba en el panel).</p>
<p style="margin-top:8px"><b>RF 433 MHz</b> no contesta nunca. Si tu enchufe tiene un código para ON y otro para OFF, pon los dos. Con uno solo, si se pierde una orden puede quedarse al revés.</p></div>
<div class="card"><h2>🧪 Pruébalo antes de fiarte</h2><p>En el panel pulsa <b>🔄 Reiniciar</b> en cada aparato con el aparato funcionando. Si el enchufe no corta la corriente, el Watchdog se da cuenta y lo dice en el registro.</p></div>
<div class="card"><h2>❓ Problemas</h2><div class="tbl"><table><tr><th>Lo que ves</th><th>Qué mirar</th></tr>
<tr><td>El enchufe no confirma</td><td>Canal, nº de botón o receptor antiguo (confirman desde su v2.3)</td></tr>
<tr><td>«El enchufe NO ha cortado»</td><td>Nº de botón equivocado, o ON/OFF al revés</td></tr>
<tr><td>«Responde al ping, pero no su página»</td><td>La cámara está medio colgada o muy ocupada. Si es un aparato sin página web, ponlo en «Ping»</td></tr>
<tr><td>Se reinicia dos veces seguidas</td><td>Sube los «segundos que tarda en arrancar»</td></tr>
<tr><td>No entras en la web</td><td>Busca con el móvil la WiFi <code>Watchdog32-Config</code> y entra en <code>http://192.168.4.1</code></td></tr></table></div></div>
</body></html>)html";
#endif
