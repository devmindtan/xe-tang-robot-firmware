// TỰ SINH bởi tools/embed_ui.py từ ui/index.html — đừng sửa tay
#pragma once
#include <pgmspace.h>
const char UI_HTML[] PROGMEM = R"UIHTML(<!DOCTYPE html>
<html lang="vi"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no,viewport-fit=cover">
<meta name="mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="theme-color" content="#15171a">
<title>Xe xích</title>
<style>
*{box-sizing:border-box;margin:0;-webkit-tap-highlight-color:transparent;user-select:none;-webkit-user-select:none;-webkit-touch-callout:none}
html,body{height:100%;background:#15171a;color:#e8e8e8;font:15px system-ui,sans-serif;overflow:hidden;touch-action:none;overscroll-behavior:none}
body{display:flex;flex-direction:column;padding:env(safe-area-inset-top) env(safe-area-inset-right) env(safe-area-inset-bottom) env(safe-area-inset-left)}
header{display:flex;gap:8px;align-items:center;padding:8px 12px}
header b{flex:1}
#st{font-size:12px;padding:4px 10px;border-radius:12px;background:#5a2a2a;white-space:nowrap}
#st.on{background:#24553a}
button{font:inherit;color:#e8e8e8;background:#2a2f36;border:1px solid #3a414a;border-radius:10px;padding:8px 12px}
button.on{background:#2f4f78;border-color:#4b8bd8}
main{flex:1;display:flex;align-items:stretch;justify-content:space-between;gap:10px;padding:6px 14px 14px;min-height:0}
/* Cần điều khiển rời: mỗi bên một thanh dọc, tay trái lái xích trái, tay phải lái xích phải */
.side{display:flex;flex-direction:column;align-items:center;gap:6px;width:110px}
.side .lbl{font-size:12px;opacity:.7}
.side .val{font:600 18px ui-monospace,monospace;min-width:4ch;text-align:center}
.slider{position:relative;flex:1;width:96px;border-radius:48px;background:#22262b;border:2px solid #333a42;min-height:120px}
.slider::before{content:"";position:absolute;left:12px;right:12px;top:50%;border-top:2px dashed #3a414a}
.slider .knob{position:absolute;left:50%;top:50%;width:80px;height:80px;margin:-40px 0 0 -40px;border-radius:50%;background:#4b8bd8;box-shadow:0 2px 10px #0008;transition:transform .12s}
.slider.active .knob{transition:none;background:#6aa6ef}
.mid{flex:1;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:12px;min-width:0}
#stop{background:#a8322d;border-color:#c44;font-weight:700;font-size:18px;padding:16px 26px;border-radius:14px}
.row{display:flex;gap:8px;align-items:center;font-size:13px}
.row input{width:130px}
.hint{font-size:12px;opacity:.55;text-align:center}
@media (orientation:portrait){.hint::after{content:" · Xoay ngang để dễ lái hơn"}
 .side{width:84px}.slider{width:76px}.slider .knob{width:64px;height:64px;margin:-32px 0 0 -32px}
 .row{flex-direction:column;gap:2px}.row input{width:100%}.mid{gap:16px}main{gap:8px;padding:6px 8px 10px}}
</style></head>
<body>
<header>
  <b>Xe xích</b>
  <span id="st">mất kết nối</span>
  <button id="fs">⛶ Toàn màn hình</button>
</header>
<main>
  <div class="side"><span class="lbl">XÍCH TRÁI</span><div class="slider" id="sl"><div class="knob"></div></div><span class="val" id="vl">0</span></div>
  <div class="mid">
    <button id="stop">DỪNG</button>
    <div class="row">Tốc độ tối đa <input id="spd" type="range" min="30" max="100" value="70"><span id="spdv">70%</span></div>
    <div class="row">Bù lệch <input id="trim" type="range" min="-20" max="20" value="0"><span id="trimv">0</span></div>
    <button id="link">Liên kết 2 bên: tắt</button>
    <div class="hint">Thả tay → xích về 0</div>
  </div>
  <div class="side"><span class="lbl">XÍCH PHẢI</span><div class="slider" id="sr"><div class="knob"></div></div><span class="val" id="vr">0</span></div>
</main>
<script>
const $=s=>document.querySelector(s);
let ws, L=0, R=0, linked=false;
const store={get:(k,d)=>{try{return localStorage.getItem(k)??d}catch(e){return d}},set:(k,v)=>{try{localStorage.setItem(k,v)}catch(e){}}};
$('#spd').value=store.get('spd',70); $('#trim').value=store.get('trim',0);

function connect(){
  ws=new WebSocket(`ws://${location.hostname||'192.168.4.1'}:81/`);
  ws.onopen=()=>{$('#st').textContent='đã kết nối';$('#st').className='on'};
  ws.onclose=()=>{$('#st').textContent='mất kết nối';$('#st').className='';setTimeout(connect,1000)};
}
connect();

// Bù lệch: trim > 0 → giảm bên phải (xe đang lệch về trái thì kéo sang phải), trim < 0 → giảm bên trái.
// Motor TT không có encoder nên 2 bên quay không đều; chỉnh trim tới khi đẩy 2 thanh bằng nhau xe đi thẳng.
function out(){
  const k=$('#spd').value/100, t=$('#trim').value/100;
  const l=L*k*(t<0?1+t:1), r=R*k*(t>0?1-t:1);
  return [Math.round(l*100),Math.round(r*100)];
}
setInterval(()=>{
  const [l,r]=out();
  $('#vl').textContent=l; $('#vr').textContent=r;
  if(ws&&ws.readyState===1) ws.send(`d ${l} ${r}`);
},50);   // 20 Hz; xe tự dừng nếu 500 ms không nhận lệnh

// Mỗi thanh nhận 1 ngón riêng (đa điểm chạm) → 2 tay điều khiển 2 xích cùng lúc
function slider(el,set){
  const knob=el.querySelector('.knob'); let id=null;
  const upd=e=>{
    const b=el.getBoundingClientRect(), half=b.height/2-knob.offsetHeight/2;
    let y=Math.max(-1,Math.min(1,(e.clientY-b.top-b.height/2)/half));
    if(Math.abs(y)<0.08) y=0;          // vùng chết giữa
    knob.style.transform=`translateY(${y*half}px)`;
    set(-y);
  };
  el.addEventListener('pointerdown',e=>{id=e.pointerId;el.setPointerCapture(id);el.classList.add('active');upd(e)});
  el.addEventListener('pointermove',e=>{if(e.pointerId===id)upd(e)});
  const end=e=>{if(e.pointerId!==id)return;id=null;el.classList.remove('active');knob.style.transform='';set(0)};
  el.addEventListener('pointerup',end); el.addEventListener('pointercancel',end); el.addEventListener('lostpointercapture',end);
}
// Liên kết: kéo 1 thanh thì 2 xích chạy bằng nhau (đi thẳng 1 tay)
slider($('#sl'),v=>{L=v;if(linked)R=v});
slider($('#sr'),v=>{R=v;if(linked)L=v});

$('#stop').onclick=()=>{L=R=0;if(ws&&ws.readyState===1)ws.send('s')};
$('#link').onclick=()=>{linked=!linked;$('#link').classList.toggle('on',linked);$('#link').textContent='Liên kết 2 bên: '+(linked?'bật':'tắt')};
const showRange=()=>{$('#spdv').textContent=$('#spd').value+'%';$('#trimv').textContent=($('#trim').value>0?'+':'')+$('#trim').value};
$('#spd').oninput=()=>{store.set('spd',$('#spd').value);showRange()};
$('#trim').oninput=()=>{store.set('trim',$('#trim').value);showRange()};
$('#trim').ondblclick=()=>{$('#trim').value=0;$('#trim').oninput()};
showRange();

// Toàn màn hình + khoá xoay ngang (Android Chrome). iPhone Safari không cho web toàn màn hình:
// dùng "Thêm vào MH chính" để mở như app không thanh địa chỉ.
const fsEl=document.documentElement;
const isFs=()=>document.fullscreenElement||document.webkitFullscreenElement;
$('#fs').onclick=async()=>{
  try{
    if(isFs()){(document.exitFullscreen||document.webkitExitFullscreen).call(document);return}
    const req=fsEl.requestFullscreen||fsEl.webkitRequestFullscreen;
    if(!req){alert('Trình duyệt này không hỗ trợ toàn màn hình. Trên iPhone: Chia sẻ → Thêm vào MH chính.');return}
    await req.call(fsEl,{navigationUI:'hide'});
    if(screen.orientation&&screen.orientation.lock) screen.orientation.lock('landscape').catch(()=>{});
  }catch(e){}
};
const fsUpd=()=>{$('#fs').classList.toggle('on',!!isFs());$('#fs').textContent=isFs()?'⛶ Thoát':'⛶ Toàn màn hình'};
document.addEventListener('fullscreenchange',fsUpd); document.addEventListener('webkitfullscreenchange',fsUpd);

document.addEventListener('visibilitychange',()=>{if(document.hidden){L=R=0}});
document.addEventListener('contextmenu',e=>e.preventDefault());
</script>
</body></html>
)UIHTML";
