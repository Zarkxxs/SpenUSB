#pragma once
inline constexpr char outlinePage[]=R"HTML(<!doctype html>
<meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no,viewport-fit=cover">
<meta name=referrer content=no-referrer>
<title>SpenUSB</title>
<style>
:root,body{margin:0;background:#000;color:#cbd5e1;overflow:hidden;touch-action:none;user-select:none;-webkit-user-select:none;font:16px system-ui}
body{position:fixed;inset:0;display:grid;place-items:center}
#area{position:absolute;transform:translate(-50%,-50%);box-shadow:inset 0 0 0 2px currentColor;pointer-events:none}
#area:before,#area:after{content:"";position:absolute;top:50%;left:50%;transform:translate(-50%,-50%);background:currentColor;width:21px;height:1px}
#area:after{height:21px;width:1px}
#msg{padding:1.2em;text-align:center;line-height:1.6;max-width:28em}
</style>
<div id=area hidden></div><div id=msg>Waiting for SpenUSB</div>
<script>
const area=document.getElementById('area'),msg=document.getElementById('msg');
let config,closed=false,lock=null;
const stream=new EventSource(location.pathname+'updates');
function draw(){
  area.hidden=true;msg.hidden=false;
  if(closed){msg.textContent='SpenUSB disconnected. You can close this tab.';return}
  if(!config)return;
  if(!document.fullscreenElement){msg.textContent='Tap with a finger for a fullscreen guide';return}
  const [x,y,w,h,aspect,ink]=config;
  if((innerWidth>innerHeight)!=(aspect>1)){
    msg.textContent='Rotate the tablet to match your profile.';return
  }
  if(Math.abs(innerWidth/innerHeight/aspect-1)>.045){
    msg.textContent='Use fullscreen without split screen or window borders.';return
  }
  Object.assign(area.style,{left:(x+w/2)*100+'%',top:(y+h/2)*100+'%',
    width:w*100+'%',height:h*100+'%',color:ink?'#b8a2ff':'#63e8c3'});
  msg.hidden=true;area.hidden=false;
}
async function awake(){
  if(!closed&&document.fullscreenElement&&!document.hidden&&!lock&&navigator.wakeLock){
    try{const l=await navigator.wakeLock.request('screen');
      if(closed||!document.fullscreenElement){l.release();return}
      lock=l;l.onrelease=()=>{if(lock===l)lock=null};
    }catch{}
  }
}
document.addEventListener('click',async()=>{
  if(closed||document.fullscreenElement)return;
  try{await document.documentElement.requestFullscreen({navigationUI:'hide'})}
  catch{msg.textContent='Fullscreen unavailable. Open in a fullscreen-capable browser and tap again.'}
});
document.addEventListener('contextmenu',e=>e.preventDefault());
document.addEventListener('fullscreenchange',()=>{if(!document.fullscreenElement)lock?.release();draw();awake()});
document.addEventListener('visibilitychange',awake);
addEventListener('resize',draw);
stream.onmessage=e=>{config=JSON.parse(e.data);draw()};
function finish(){closed=true;stream.close();lock?.release();draw();if(document.fullscreenElement)document.exitFullscreen().catch(()=>{})}
stream.addEventListener('end',finish);
stream.onerror=finish;
</script>)HTML";
