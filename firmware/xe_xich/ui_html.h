// TỰ SINH bởi tools/embed_ui.py từ ui/index.html — đừng sửa tay
#pragma once
#include <pgmspace.h>
const char UI_HTML[] PROGMEM = R"UIHTML(<!DOCTYPE html>
<html lang="vi"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<meta name="mobile-web-app-capable" content="yes">
<title>Xe xích</title>
<style>
*{box-sizing:border-box;margin:0;-webkit-tap-highlight-color:transparent;user-select:none;-webkit-user-select:none}
html,body{height:100%;background:#15171a;color:#e8e8e8;font:15px system-ui,sans-serif;overflow:hidden;touch-action:none}
header{display:flex;justify-content:space-between;align-items:center;padding:10px 14px}
#st{font-size:13px;padding:4px 10px;border-radius:12px;background:#5a2a2a}
#st.on{background:#24553a}
main{display:flex;height:calc(100% - 110px);align-items:center;justify-content:space-around;gap:12px;padding:0 12px}
.pad{position:relative;width:min(70vw,70vh,320px);aspect-ratio:1;border-radius:50%;background:#22262b;border:2px solid #333a42}
.knob{position:absolute;left:50%;top:50%;width:34%;aspect-ratio:1;margin:-17% 0 0 -17%;border-radius:50%;background:#4b8bd8;box-shadow:0 2px 10px #0008}
.tank{display:none;gap:20px;height:100%;align-items:center}
.slider{position:relative;width:80px;height:min(70vh,340px);border-radius:40px;background:#22262b;border:2px solid #333a42}
.slider .knob{width:68px;height:68px;margin:-34px 0 0 -34px}
footer{display:flex;gap:10px;justify-content:center;align-items:center;padding:8px}
button{font:inherit;color:#e8e8e8;background:#2a2f36;border:1px solid #3a414a;border-radius:10px;padding:10px 14px}
#stop{background:#a8322d;border-color:#c44;font-weight:700;padding:10px 22px}
label{font-size:13px;display:flex;align-items:center;gap:6px}
.mode-tank .tank{display:flex}.mode-tank .pad{display:none}
#vals{font:12px ui-monospace,monospace;opacity:.7;min-width:90px;text-align:center}
</style></head>
<body>
<header><b>Xe xích</b><span id="vals">0 / 0</span><span id="st">mất kết nối</span></header>
<main id="m">
  <div class="pad" id="pad"><div class="knob"></div></div>
  <div class="tank"><div class="slider" id="sl"><div class="knob"></div></div><div class="slider" id="sr"><div class="knob"></div></div></div>
</main>
<footer>
  <button id="mode">Chế độ: cần lái</button>
  <button id="stop">DỪNG</button>
  <label>Tốc độ <input id="spd" type="range" min="30" max="100" value="70"></label>
</footer>
<script>
const $=s=>document.querySelector(s);
let ws, L=0, R=0, tank=false;
function connect(){
  ws=new WebSocket(`ws://${location.hostname||'192.168.4.1'}:81/`);
  ws.onopen=()=>{$('#st').textContent='đã kết nối';$('#st').className='on'};
  ws.onclose=()=>{$('#st').textContent='mất kết nối';$('#st').className='';setTimeout(connect,1000)};
}
connect();
// Gửi đều 20 Hz: xe tự dừng nếu 500 ms không nhận lệnh (failsafe)
setInterval(()=>{
  const k=$('#spd').value/100, l=Math.round(L*k*100), r=Math.round(R*k*100);
  $('#vals').textContent=`${l} / ${r}`;
  if(ws&&ws.readyState===1) ws.send(`d ${l} ${r}`);
},50);

// Cần lái 1 tay: y = tiến/lùi, x = rẽ → trộn kiểu xe tăng (arcade drive)
function drag(el, onMove){
  const knob=el.querySelector('.knob');
  let id=null;
  const upd=e=>{
    const b=el.getBoundingClientRect();
    let x=(e.clientX-b.left)/b.width*2-1, y=(e.clientY-b.top)/b.height*2-1;
    onMove(x,y,knob,b);
  };
  el.addEventListener('pointerdown',e=>{id=e.pointerId;el.setPointerCapture(id);upd(e)});
  el.addEventListener('pointermove',e=>{if(e.pointerId===id)upd(e)});
  const end=e=>{if(e.pointerId!==id)return;id=null;onMove(0,0,knob,null,true)};
  el.addEventListener('pointerup',end);el.addEventListener('pointercancel',end);
}
drag($('#pad'),(x,y,knob)=>{
  const d=Math.hypot(x,y); if(d>1){x/=d;y/=d}
  knob.style.transform=`translate(${x*150}%,${y*150}%)`;
  const f=-y, t=x;
  let l=f+t, r=f-t; const m=Math.max(1,Math.abs(l),Math.abs(r));
  L=dead(l/m); R=dead(r/m);
});
// Chế độ xe tăng 2 tay: mỗi thanh trượt một bên xích
[['#sl',v=>L=v],['#sr',v=>R=v]].forEach(([s,set])=>drag($(s),(x,y,knob)=>{
  y=Math.max(-1,Math.min(1,y));
  knob.style.transform=`translateY(${y*($(s).clientHeight/2-34)}px)`;
  set(dead(-y));
}));
function dead(v){return Math.abs(v)<0.08?0:v}
$('#stop').onclick=()=>{L=R=0;if(ws&&ws.readyState===1)ws.send('s')};
$('#mode').onclick=()=>{tank=!tank;L=R=0;$('#m').classList.toggle('mode-tank',tank);$('#mode').textContent='Chế độ: '+(tank?'2 xích':'cần lái')};
document.addEventListener('visibilitychange',()=>{if(document.hidden){L=R=0}});
</script>
</body></html>
)UIHTML";
