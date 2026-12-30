// Portal web. Sin dependencias ni nada de fuera: el móvil está en la WiFi del ordenador de buceo, sin internet.
// El aspecto es el de openHealth: la interfaz en tinta y un color para cada medida (--d-…).
#pragma once

static const char PAGE_HTML[] PROGMEM = R"HTMLEND(<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0b0d12" media="(prefers-color-scheme: dark)">
<meta name="theme-color" content="#f3f4f8" media="(prefers-color-scheme: light)">
<title>OpenDive</title>
<style>
:root{--bg:#0b0d12;--bg-el:#11141b;--surface:#171a21;--surface-2:#222732;--surface-3:#313746;--label:#f4f6fb;
--label-2:rgba(226,232,245,.66);--label-3:rgba(226,232,245,.36);--label-4:rgba(226,232,245,.16);--sep:rgba(148,160,190,.2);
--green:#30d158;--red:#ff5650;--orange:#ff9f2e;--acc:#eef1f8;--on-acc:#12151c;--acc-soft:rgba(226,232,245,.1);--thumb:#48506a;
--d-depth:#4f8dff;--d-gas:#c0e63c;--d-fly:#64d2ff;--d-n2:#a78bfa;--d-temp:#ff8636;--d-nav:#2fd9bd;--d-sys:#a3b1c6;
--ease:cubic-bezier(.32,.72,0,1);--fast:140ms;--mid:220ms;--slow:420ms;color-scheme:dark}
@media (prefers-color-scheme:light){:root{--bg:#f3f4f8;--bg-el:#f8f9fc;--surface:#fff;--surface-2:#eceef3;--surface-3:#dfe2ea;--label:#12151c;
--label-2:rgba(38,46,66,.74);--label-3:rgba(38,46,66,.42);--label-4:rgba(38,46,66,.15);--sep:rgba(38,46,66,.16);
--green:#1f9d48;--red:#dc2f26;--orange:#c96a00;--acc:#1b2130;--on-acc:#fff;--acc-soft:rgba(38,46,66,.08);--thumb:#fff;
--d-depth:#2467ea;--d-gas:#7c9400;--d-fly:#0a8bd0;--d-n2:#7c4fe0;--d-temp:#e06410;--d-nav:#0c9484;--d-sys:#64748b;color-scheme:light}}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{margin:0;background:var(--bg);color:var(--label);font:17px/1.3 -apple-system,BlinkMacSystemFont,"SF Pro Text",Roboto,"Segoe UI",system-ui,sans-serif}
body{min-height:100dvh;-webkit-font-smoothing:antialiased}
button,input{font:inherit;color:inherit}
a{color:inherit;text-decoration:none}
svg{display:block}
.i{width:24px;height:24px;fill:none;stroke:currentColor;stroke-width:2;stroke-linecap:round;stroke-linejoin:round}
.num,.value,.last{font-variant-numeric:tabular-nums}
:focus-visible{outline:2px solid var(--label);outline-offset:2px}
.screen{max-width:720px;margin:0 auto;padding:0 16px calc(96px + env(safe-area-inset-bottom))}
.bar{position:sticky;top:0;z-index:10;height:calc(48px + env(safe-area-inset-top));padding:env(safe-area-inset-top) 8px 0;margin:0 -16px;display:flex;
align-items:center;justify-content:space-between;transition:background var(--mid) var(--ease)}
.bar.solid{background:color-mix(in srgb,var(--bg-el) 94%,transparent);backdrop-filter:blur(20px);box-shadow:0 .5px 0 var(--sep)}
.bar b{position:absolute;left:64px;right:64px;text-align:center;font-weight:600;opacity:0;transition:opacity var(--mid);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.bar.solid b{opacity:1}
.bar .side{position:relative;z-index:1;display:flex;gap:8px;min-width:36px}
.head{padding:4px 0 14px}
.head h1{margin:0;font-size:32px;font-weight:700;letter-spacing:-.02em;line-height:1.15;overflow-wrap:anywhere}
.head p{margin:3px 0 0;color:var(--label-2);font-size:15px}
.head p::first-letter{text-transform:uppercase}
.nav .cards>*,.nav .group,.nav .head{animation:appear var(--slow) var(--ease) both}
@keyframes appear{from{opacity:0;transform:translateY(10px)}}
.cards{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}
.lit{background:radial-gradient(130% 120% at 100% 0,color-mix(in srgb,var(--c) 18%,transparent),transparent 62%),var(--surface)}
.card{position:relative;display:flex;flex-direction:column;align-items:stretch;width:100%;min-width:0;min-height:164px;padding:14px 16px;border:0;border-radius:18px;overflow:hidden;text-align:left;
transition:transform var(--fast) var(--ease)}
.card.wide{grid-column:1/-1;min-height:0;padding-bottom:16px}
a.card:active,button.card:active{transform:scale(.985)}
button{cursor:pointer}
.top{display:flex;align-items:center;gap:10px;min-height:32px}
.halo{flex:none;width:32px;height:32px;border-radius:50%;display:grid;place-items:center;color:var(--c);background:color-mix(in srgb,var(--c) 17%,transparent)}
.halo .i{width:18px;height:18px}
.name{font-size:15px;font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.top+.name{margin-top:8px;font-size:14px}
.at{margin-left:auto;display:flex;align-items:center;gap:2px;font-size:13px;color:var(--label-2);white-space:nowrap}
.at .i{width:16px;height:16px;color:var(--label-3)}
.value{font-size:34px;font-weight:700;letter-spacing:-.025em;line-height:1.12}
.value small{margin-left:4px;font-size:15px;font-weight:400;letter-spacing:0;color:var(--label-2)}
.wide>.value,.split{margin-top:10px}
.line{font-size:14px;line-height:1.4}
.line.dim,.dim{color:var(--label-2)}
.split{display:flex;align-items:center;justify-content:space-between;gap:16px}
.mix{display:flex;gap:2px;height:9px;margin-top:14px;border-radius:5px;overflow:hidden}
.mix i{background:var(--c);transition:flex var(--slow) var(--ease)}
.mix i+i{background:var(--surface-3)}
.legend{display:flex;flex-wrap:wrap;gap:4px 14px;margin-top:9px;font-size:13px;color:var(--label-2)}
.legend b{font-weight:500;color:var(--label)}
.legend i{display:inline-block;width:9px;height:9px;margin-right:6px;border-radius:3px;background:var(--c)}
.ring{position:relative;flex:none;width:84px;height:84px;display:grid;place-items:center;color:var(--c)}
.ring>svg:first-child{position:absolute;inset:0;transform:rotate(-90deg)}
.ring circle{fill:none;stroke-width:8;stroke-linecap:round;stroke:color-mix(in srgb,var(--c) 18%,transparent)}
.ring circle+circle{stroke:var(--c);transition:stroke-dashoffset var(--slow) var(--ease)}
.ring .i{width:30px;height:30px}
.tis{display:flex;align-items:flex-end;gap:3px;height:44px;margin-top:auto}
.tis i{flex:1;height:100%;border-radius:3px;display:flex;align-items:flex-end;background:color-mix(in srgb,var(--c) 13%,transparent);overflow:hidden}
.tis i::after{content:"";width:100%;height:var(--h);min-height:2px;border-radius:3px;background:var(--c)}
.wide .tis{height:56px;margin-top:14px}
.prof{position:relative;margin:12px -16px -16px;height:76px}
.prof svg{width:100%;height:100%}
.trio{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:10px;grid-column:1/-1}
.duo{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px;grid-column:1/-1}
.tile{background:var(--surface);border-radius:14px;padding:11px 12px;min-width:0}
.tile span{display:block;font-size:13px;color:var(--label-2)}
.tile b{display:block;margin-top:2px;font-size:21px;font-weight:700;letter-spacing:-.01em;white-space:nowrap;font-variant-numeric:tabular-nums}
.tile b small{margin-left:3px;font-size:14px;font-weight:400;color:var(--label-2)}
.note{grid-column:1/-1;display:flex;align-items:center;gap:12px;padding:12px 14px;border-radius:18px;background:color-mix(in srgb,var(--c) 14%,var(--surface));font-size:15px;font-weight:500}
.note .i{flex:none;color:var(--c);width:22px;height:22px}
.note span{flex:1}
.note .btn{flex:none}
.group-title{margin:18px 4px 8px;font-size:15px;font-weight:600}
.group-title::first-letter{text-transform:uppercase}
.group-title:first-child{margin-top:2px}
.group{background:var(--surface);border-radius:18px;overflow:hidden}
.row{display:flex;align-items:center;gap:12px;width:100%;min-height:58px;padding:9px 14px;position:relative;border:0;background:none;text-align:left}
.row+.row::before{content:"";position:absolute;top:0;right:0;left:60px;height:.5px;background:var(--sep)}
.row.dv+.row::before{left:86px}
a.row:active,button.row:active{background:var(--surface-2)}
.main{flex:1;min-width:0}
.title{white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.sub{display:flex;align-items:center;flex-wrap:wrap;gap:2px 6px;margin-top:1px;font-size:13px;color:var(--label-2)}
.last{flex:none;font-size:19px;font-weight:700;letter-spacing:-.01em}
.last small{margin-left:3px;font-size:13px;font-weight:400;color:var(--label-2)}
.val{flex:none;font-size:15px;color:var(--label-2)}
.val.bad{color:var(--red)}.val.warn{color:var(--orange)}
.chev{flex:none;width:18px;height:18px;color:var(--label-3)}
.sq{flex:none;width:34px;height:34px;border-radius:11px;display:grid;place-items:center;color:var(--c);background:color-mix(in srgb,var(--c) 17%,transparent)}
.sq .i{width:19px;height:19px}
.thumb{flex:none;width:60px;height:38px;border-radius:10px;overflow:hidden;background:color-mix(in srgb,var(--c) 11%,transparent)}
.thumb svg{width:100%;height:100%}
.tag{display:inline-flex;align-items:center;height:19px;padding:0 7px;border-radius:99px;background:color-mix(in srgb,var(--c) 18%,transparent);color:var(--label);font-size:11.5px;font-weight:600}
.btn{display:inline-flex;align-items:center;justify-content:center;gap:8px;width:100%;height:50px;padding:0 20px;border:0;border-radius:14px;background:var(--acc);color:var(--on-acc);
font-weight:600;transition:transform var(--fast) var(--ease),opacity var(--fast)}
.btn:active{transform:scale(.97)}
.btn:disabled{opacity:.4;cursor:default;transform:none}
.btn .i{width:20px;height:20px}
.btn.second{background:var(--surface);color:var(--label)}
.sheet .btn.second,.card .btn.second{background:var(--surface-2)}
.btn.danger{background:var(--surface-2);color:var(--red)}
.btn.small{width:auto;height:38px;padding:0 14px;border-radius:99px;font-size:14px}
.link{display:block;width:100%;padding:12px;border:0;background:none;text-align:center;font-size:15px;font-weight:600;color:var(--label-2)}
.ib{width:36px;height:36px;border:0;border-radius:50%;display:grid;place-items:center;background:var(--surface);transition:transform var(--fast) var(--ease)}
.ib:active{transform:scale(.92)}
.ib .i{width:20px;height:20px}
.ib.plain{background:none}
.seg{position:relative;display:grid;grid-auto-flow:column;grid-auto-columns:1fr;height:36px;padding:2px;border-radius:11px;background:var(--surface-2)}
.seg button{position:relative;z-index:1;border:0;border-radius:9px;background:none;font-size:14px;font-weight:500}
.seg i{position:absolute;top:2px;bottom:2px;left:2px;width:calc(50% - 2px);border-radius:9px;background:var(--thumb);box-shadow:0 1px 3px rgba(0,0,0,.2);transition:transform var(--mid) var(--ease)}
.seg.b i{transform:translateX(100%)}
.tabs{position:fixed;left:0;right:0;bottom:0;z-index:20;display:flex;justify-content:center;background:color-mix(in srgb,var(--bg-el) 94%,transparent);backdrop-filter:blur(20px);
box-shadow:0 -.5px 0 var(--sep);padding-bottom:env(safe-area-inset-bottom)}
.tabs nav{display:grid;grid-template-columns:repeat(3,1fr);width:100%;max-width:560px}
.tabs a{display:flex;flex-direction:column;align-items:center;gap:3px;padding:7px 0;font-size:12px;font-weight:500;color:var(--label-2)}
.tabs span{display:grid;place-items:center;width:60px;height:30px;border-radius:15px;transition:background var(--mid) var(--ease)}
.tabs .i{width:23px;height:23px}
.tabs .on{color:var(--label);font-weight:600}
.tabs .on span{background:var(--acc-soft)}
.back{position:fixed;inset:0;z-index:60;background:rgba(0,0,0,.45);display:flex;align-items:flex-end;justify-content:center;animation:fade var(--mid)}
@keyframes fade{from{opacity:0}}
.sheet{width:100%;max-width:560px;max-height:92dvh;overflow-y:auto;background:var(--bg-el);border-radius:24px 24px 0 0;padding:18px 16px calc(18px + env(safe-area-inset-bottom));
display:flex;flex-direction:column;gap:14px;animation:up var(--slow) var(--ease)}
@keyframes up{from{transform:translateY(100%)}}
.sheet h2{margin:2px 4px;font-size:20px;text-align:center}
.sheet p{margin:0 4px;font-size:15px;color:var(--label-2);text-align:center}
.pick{display:flex;align-items:center;justify-content:space-between;padding:4px 6px}
.pick .value{font-size:56px}
.pick .value small{font-size:24px}
.pick .ib{width:52px;height:52px;background:var(--surface-2)}
.pick .ib .i{width:24px;height:24px}
.pick .ib:disabled{opacity:.3}
.check{flex:none;width:28px;height:28px;border-radius:50%;border:2px solid var(--label-3);display:grid;place-items:center;color:var(--on-acc);transition:background var(--mid)}
.check .i{width:16px;height:16px;stroke-width:3;opacity:0}
.on .check{background:var(--acc);border-color:var(--acc)}
.on .check .i{opacity:1}
.sheet .group,.sheet .tile{background:var(--surface)}
.field{display:flex;flex-direction:column;gap:6px;font-size:13px;color:var(--label-2)}
.field input{height:46px;width:100%;padding:0 12px;border:0;border-radius:12px;background:var(--surface);font-size:17px;color:var(--label);outline:none}
.field input:focus{box-shadow:0 0 0 2px var(--acc)}
.toast{position:fixed;left:50%;bottom:calc(90px + env(safe-area-inset-bottom));z-index:70;transform:translateX(-50%);padding:11px 18px;border-radius:99px;background:var(--surface-3);
font-size:15px;font-weight:500;white-space:nowrap;animation:appear var(--mid) var(--ease)}
.empty{text-align:center;padding:36px 24px}
.empty .halo{width:64px;height:64px;margin:0 auto 12px}
.empty .halo .i{width:32px;height:32px}
.empty h3{margin:0;font-size:20px}
.ghost{animation:ghost 1.4s ease-in-out infinite alternate;background:var(--surface)}
@keyframes ghost{to{opacity:.45}}
.plot{position:relative;margin:12px -6px 0;touch-action:pan-y;user-select:none;-webkit-user-select:none}
.plot svg{width:100%;overflow:visible}
.plot text{font-size:11px;fill:var(--label-2);font-variant-numeric:tabular-nums}
.plot .g{stroke:var(--sep);stroke-width:1}
.read{min-height:20px;margin-top:2px;font-size:14px;color:var(--label-2);font-variant-numeric:tabular-nums}
.read b{color:var(--label);font-weight:600}
.dial{width:min(260px,72vw);margin:6px auto 0}
.dial text{font-size:15px;font-weight:600;fill:var(--label-2)}
@media (min-width:700px){.back{align-items:center}.sheet{border-radius:24px}}
@media (prefers-reduced-motion:reduce){*{animation:none!important;transition:none!important}}
</style>
</head>
<body>
<main class="screen" id="app"></main>
<div class="tabs"><nav id="tabs"></nav></div>
<div id="over"></div>
<script>
'use strict';
const $=q=>document.querySelector(q);
const esc=t=>String(t==null?'':t).replace(/[&<>"']/g,c=>'&#'+c.charCodeAt(0)+';');
const S={st:null,dives:null,off:0,cal:null,seg:0};
const ICON={
home:'<path d="M3 10.5 12 3l9 7.5"/><path d="M5 9v11h5v-6h4v6h5V9"/>',
dive:'<path d="M3 6c2-2 4-2 6 0s4 2 6 0 4-2 6 0M12 10v10M8 16l4 4 4-4"/>',
gear:'<rect x="6" y="6" width="12" height="12" rx="4"/><path d="M8.5 6l.8-4h5.4l.8 4M8.5 18l.8 4h5.4l.8-4M12 10v2.5l1.5 1"/>',
tank:'<path d="M7.5 11a4.5 4.5 0 0 1 9 0v8a2 2 0 0 1-2 2h-5a2 2 0 0 1-2-2zM12 6.500V3M9 3h6M7.5 14.500h9"/>',
plane:'<path d="M12 2.500c1 0 1.6 1 1.6 2.200V9l7.4 4.600v2.100l-7.4-2.200v4.300l2.6 2v1.700L12 20.300l-4.200 1.200v-1.700l2.6-2v-4.300L3 15.700v-2.100L10.4 9V4.700c0-1.200.6-2.200 1.6-2.200z"/>',
n2:'<circle cx="8" cy="14.5" r="4.5"/><circle cx="16.5" cy="8" r="3.5"/><circle cx="17.5" cy="17.5" r="1.5"/>',
o2:'<circle cx="12" cy="12" r="9"/><path d="M12 7v5l3 2"/>',
temp:'<path d="M14 14V5a2 2 0 0 0-4 0v9a4 4 0 1 0 4 0zM12 9v8"/>',
nav:'<circle cx="12" cy="12" r="9"/><path d="M15.5 8.500l-2 5-5 2 2-5z"/>',
gauge:'<path d="M4.5 17a8.5 8.5 0 1 1 15 0"/><path d="M12 13l4-4"/>',
card:'<path d="M6 3h8l5 5v11a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V4a1 1 0 0 1 1-1zM9 7v3M12.5 7v3"/>',
bat:'<rect x="2.5" y="7" width="16" height="10" rx="3"/><path d="M21.5 10.500v3M6 10.500v3M9.5 10.500v3"/>',
clock:'<circle cx="12" cy="12" r="9"/><path d="M12 7v5l3 2"/>',
drop:'<path d="M12 3s6 6.5 6 11a6 6 0 0 1-12 0c0-4.5 6-11 6-11z"/>',
warn:'<path d="M12 4 2.5 20h19zM12 10v4M12 17h.01"/>',
back:'<path d="M15 5l-7 7 7 7"/>',go:'<path d="M9 5l7 7-7 7"/>',check:'<path d="M5 12.500l4.5 4.500L19 7.5"/>',
plus:'<path d="M12 5v14M5 12h14"/>',minus:'<path d="M5 12h14"/>',
edit:'<path d="M4 20h4L19 9l-4-4L4 16v4z"/><path d="M13.5 6.500l4 4"/>',
share:'<path d="M12 15V3M7.5 7.5 12 3l4.5 4.5"/><path d="M5 12v7a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2v-7"/>',
zero:'<path d="M4 12a8 8 0 1 0 2.5-5.800M4 4v4.500h4.5"/>',
flip:'<rect x="3" y="7" width="18" height="10" rx="3"/><path d="M9 3h6l-2-1.500M15 21H9l2 1.500"/>',
tap:'<path d="M9 13V6a2 2 0 0 1 4 0v5l4.500 1a2.500 2.500 0 0 1 2 3l-.8 3.500a3 3 0 0 1-3 2.500h-3.500a3 3 0 0 1-2.400-1.200L6 14.500a1.700 1.700 0 0 1 3-1.500"/><path d="M6 6a5 5 0 0 1 10 0"/>'};
const ic=(n,c)=>`<svg class="i ${c||''}" viewBox="0 0 24 24" aria-hidden="true">${ICON[n]}</svg>`;
const C=n=>`style="--c:var(--d-${n})"`;

// ── textos y números ──
const n1=v=>Number(v||0).toLocaleString('es-ES',{minimumFractionDigits:1,maximumFractionDigits:1});
const n0=v=>Math.round(v||0).toLocaleString('es-ES');
const dur=m=>{m=Math.round(m);return m<60?m+'<small>min</small>':Math.floor(m/60)+'<small>h</small> '+String(m%60).padStart(2,'0');};
const durT=m=>{m=Math.round(m);return m<60?m+' min':Math.floor(m/60)+' h '+String(m%60).padStart(2,'0');};
const day=(d,o)=>d.toLocaleDateString('es-ES',o||{day:'numeric',month:'short'});
const hour=d=>d.toLocaleTimeString('es-ES',{hour:'2-digit',minute:'2-digit'});
const gasName=o=>o?'EAN'+o:'Aire';
const site=d=>d.location||'Inmersión '+d.id;
function when(d){
  const t=new Date(),k=Math.round((new Date(d.getFullYear(),d.getMonth(),d.getDate())-new Date(t.getFullYear(),t.getMonth(),t.getDate()))/864e5);
  return (k===0?'hoy':k===1?'mañana':k===-1?'ayer':day(d,{weekday:'long'}))+' a las '+hour(d);
}
function tags(d){
  return (d.sim?`<span class="tag" ${C('sys')}>Simulada</span>`:'')+(d.o2?`<span class="tag" ${C('gas')}>EAN${d.o2}</span>`:'')+
    (d.hasDeco?'<span class="tag" style="--c:var(--red)">Deco</span>':'');
}

// ── dibujos ──
// Perfil: la superficie arriba, relleno hasta la profundidad
function profile(m,w,h,line){
  if(!m||m.length<2)return '';
  const top=Math.max(4,...m),y=d=>(3+d/top*(h-7)).toFixed(1),x=i=>(i/(m.length-1)*w).toFixed(1);
  const p=m.map((d,i)=>x(i)+' '+y(d)).join('L');
  return `<svg viewBox="0 0 ${w} ${h}" preserveAspectRatio="none" aria-hidden="true"><path d="M0 0L${p}L${w} 0Z" fill="var(--c)" opacity=".2"/>`+
    `<path d="M${p}" fill="none" stroke="var(--c)" stroke-width="${line}" stroke-linejoin="round" stroke-linecap="round" vector-effect="non-scaling-stroke"/></svg>`;
}
function ring(p,icon){
  const L=2*Math.PI*38;
  return `<div class="ring"><svg viewBox="0 0 84 84"><circle cx="42" cy="42" r="38"/><circle cx="42" cy="42" r="38" stroke-dasharray="${L}" stroke-dashoffset="${L*(1-Math.max(.01,Math.min(1,p)))}"/></svg>${ic(icon)}</div>`;
}
const nice=(max,n)=>{for(const s of [1,2,3,5,10,15,20,30,60])if(max/s<=n)return s;return 60;};
// Gráfica con el tiempo abajo. o: {k: campo, h, min, max, flip: la superficie arriba, unit}
function plot(id,s,o){
  const el=document.getElementById(id);if(!el||!s.length)return;
  const W=el.clientWidth,H=o.h,L=30,R=10,T=8,B=20,end=s[s.length-1].t||1;
  const x=t=>L+t/end*(W-L-R),y=v=>{const f=(v-o.min)/(o.max-o.min);return T+(o.flip?f:1-f)*(H-T-B);};
  let g='';
  const st=nice(o.max-o.min,4);
  for(let v=Math.ceil(o.min/st)*st;v<=o.max;v+=st)g+=`<path class="g" d="M${L} ${y(v)}H${W-R}"/><text x="${L-7}" y="${y(v)+4}" text-anchor="end">${v}</text>`;
  const tt=nice(end,5);
  for(let t=0;t<=end;t+=tt)g+=`<text x="${x(t)}" y="${H-4}" text-anchor="${t?'middle':'start'}">${t}${t+tt>end?' min':''}</text>`;
  const P=s.map(p=>x(p.t).toFixed(1)+' '+y(p[o.k]).toFixed(1)).join('L'),base=o.flip?T:H-B;
  let deco='';
  if(o.ceil&&s.some(p=>p.ceiling>0)){
    deco=`<path d="M${L} ${T}L${s.map(p=>x(p.t).toFixed(1)+' '+y(p.ceiling).toFixed(1)).join('L')}L${x(end)} ${T}Z" fill="var(--red)" opacity=".55"/>`;
    const a=s.reduce((m,p)=>p.ceiling>m.ceiling?p:m,s[0]);
    deco+=`<text x="${Math.min(W-R-4,x(a.t))}" y="${y(a.ceiling)+14}" text-anchor="middle" style="fill:var(--label)">Techo</text>`;
  }
  const mk=o.k==='depth'?s.reduce((m,p)=>p.depth>m.depth?p:m,s[0]):null;
  el.innerHTML=`<svg height="${H}" viewBox="0 0 ${W} ${H}" role="img" aria-label="${o.name}"><defs><linearGradient id="${id}g" x1="0" y1="${o.flip?0:1}" x2="0" y2="${o.flip?1:0}">`+
    `<stop offset="0" stop-color="var(--c)" stop-opacity=".05"/><stop offset="1" stop-color="var(--c)" stop-opacity=".38"/></linearGradient></defs>${g}`+
    `<path d="M${L} ${base}L${P}L${x(end)} ${base}Z" fill="url(#${id}g)"/>${deco}`+
    `<path d="M${P}" fill="none" stroke="var(--c)" stroke-width="2.2" stroke-linejoin="round" stroke-linecap="round"/>`+
    (mk?`<circle cx="${x(mk.t)}" cy="${y(mk.depth)}" r="4.5" fill="var(--c)" stroke="var(--surface)" stroke-width="2"/>`:'')+
    `<g class="cur" visibility="hidden"><path stroke="var(--label-3)" stroke-width="1.5"/><circle r="5" fill="var(--c)" stroke="var(--surface)" stroke-width="2"/></g></svg>`;
  const cur=el.querySelector('.cur'),out=document.getElementById(id+'r');
  const idle=out.innerHTML;
  const move=e=>{
    const t=(e.clientX-el.getBoundingClientRect().left-L)/(W-L-R)*end;
    let a=0,b=s.length-1;while(a<b){const m=(a+b)>>1;if(s[m].t<t)a=m+1;else b=m;}
    const p=s[a];cur.setAttribute('visibility','visible');
    cur.firstChild.setAttribute('d',`M${x(p.t)} ${T}V${H-B}`);
    cur.lastChild.setAttribute('cx',x(p.t));cur.lastChild.setAttribute('cy',y(p[o.k]));
    out.innerHTML=o.say(p);
  };
  el.onpointerdown=el.onpointermove=move;
  el.onpointerleave=el.onpointerup=el.onpointercancel=()=>{cur.setAttribute('visibility','hidden');out.innerHTML=idle;};
}
const mmss=m=>{const s=Math.round(m*60);return Math.floor(s/60)+':'+String(s%60).padStart(2,'0');};
const polar=(r,a)=>[100+r*Math.sin(a*Math.PI/180),100-r*Math.cos(a*Math.PI/180)].map(v=>v.toFixed(1)).join(' ');
const dial=inner=>`<svg class="dial" viewBox="0 0 200 200" role="img">${inner}`+
  ['N','E','S','O'].map((t,i)=>{const p=polar(90,i*90).split(' ');return `<text x="${p[0]}" y="${+p[1]+5}" text-anchor="middle"${i?'':' style="fill:var(--label)"'}>${t}</text>`;}).join('')+'</svg>';
const wedge=(a,r0,r1)=>`M${polar(r0,a+1)}L${polar(r1,a+1)}A${r1} ${r1} 0 0 1 ${polar(r1,a+14)}L${polar(r0,a+14)}A${r0} ${r0} 0 0 0 ${polar(r0,a+1)}Z`;
// Cuánto tiempo se fue hacia cada lado
function rose(s){
  const b=new Array(24).fill(0);s.forEach(p=>b[Math.floor(p.heading/15)%24]++);
  const top=Math.max(...b);
  return dial('<circle cx="100" cy="100" r="76" fill="none" stroke="var(--sep)"/><circle cx="100" cy="100" r="46" fill="none" stroke="var(--sep)"/>'+
    b.map((n,i)=>n?`<path d="${wedge(i*15,14,14+Math.max(3,62*Math.sqrt(n/top)))}" fill="var(--c)" opacity="${(.4+.6*n/top).toFixed(2)}"/>`:'').join(''));
}
// Ruta con el rumbo y velocidad constante: solo la forma
function route(s){
  let x=0,y=0;const P=[[0,0]];
  for(let i=1;i<s.length;i++){const d=s[i].t-s[i-1].t,a=s[i].heading*Math.PI/180;x+=d*Math.sin(a);y-=d*Math.cos(a);P.push([x,y]);}
  const X=P.map(p=>p[0]),Y=P.map(p=>p[1]),x0=Math.min(...X),y0=Math.min(...Y),w=Math.max(...X)-x0,h=Math.max(...Y)-y0,k=136/Math.max(w,h,.1);
  const Q=P.map(p=>(100+(p[0]-x0-w/2)*k).toFixed(1)+' '+(100+(p[1]-y0-h/2)*k).toFixed(1));
  const dot=(q,c)=>`<circle cx="${q.split(' ')[0]}" cy="${q.split(' ')[1]}" r="6" fill="${c}" stroke="var(--surface)" stroke-width="2"/>`;
  return `<svg class="dial" viewBox="0 0 200 200" role="img"><path d="M${Q.join('L')}" fill="none" stroke="var(--c)" stroke-width="3" stroke-linejoin="round" stroke-linecap="round"/>`+
    dot(Q[0],'var(--label)')+dot(Q[Q.length-1],'var(--c)')+'<path d="M186 26V8M181 13l5-5 5 5" fill="none" stroke="var(--label-2)" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/><text x="186" y="42" text-anchor="middle">N</text></svg>'+
    `<div class="legend" style="justify-content:center"><span><i style="--c:var(--label);border-radius:50%"></i>Entrada</span><span><i style="border-radius:50%"></i>Salida</span></div>`;
}

// ── piezas ──
const bar=(t,back,side)=>`<div class="bar" id="bar"><div class="side">${back?`<a class="ib plain" href="${back}" aria-label="Atrás">${ic('back')}</a>`:''}</div><b>${esc(t)}</b><div class="side">${side||''}</div></div>`;
const head=(t,p)=>`<div class="head"><h1>${esc(t)}</h1>${p?`<p>${p}</p>`:''}</div>`;
const note=(c,i,t,b)=>`<div class="note" style="--c:var(--${c})">${ic(i)}<span>${t}</span>${b||''}</div>`;
const tile=(l,v)=>`<div class="tile"><span>${l}</span><b>${v}</b></div>`;
const row=(c,i,t,v,o)=>{o=o||{};const g=o.href?'a':o.act?'button':'div';
  return `<${g} class="row"${o.href?` href="${o.href}"`:''}${o.act?` data-do="${o.act}"`:''}><div class="sq" ${C(c)}>${ic(i)}</div><div class="main"><div class="title">${t}</div>${o.sub?`<div class="sub">${o.sub}</div>`:''}</div>`+
    `<div class="val ${o.cls||''}">${v}</div>${g!=='div'?ic('go','chev'):''}</${g}>`;};
const again=`<button class="btn small second" data-do="clean">Hace más de 48 h</button>`;

function notes(t){
  let h='';
  if(S.off>1)h+=note('red','warn','Sin conexión con el ordenador');
  if(!t)return h;
  if(t.sim)h+=note('orange','warn','Simulación: no hay sensor de presión');
  else if(!t.sensor)h+=note('red','warn','El sensor de presión no responde');
  if(t.leak)h+=note('red','drop','Agua dentro de la carcasa');
  if(t.board===4&&!t.rtc)h+=note('orange','clock','El reloj no responde: perderá la hora al apagarlo');
  if(!t.sd)h+=note('orange','card','Sin tarjeta: no se guardan las inmersiones');
  if(t.battery>=0&&t.battery<=15)h+=note('orange','bat','Batería al '+t.battery+' %');
  if(t.gapUnknown)h+=note('orange','clock','No sé cuándo fue la última inmersión',again);
  return h;
}

// ── pantallas ──
function home(){
  const t=S.st,now=new Date(),h=now.getHours();
  let c=notes(t);
  if(t){
    const o=t.o2||21;
    c+=`<button class="card wide lit" ${C('gas')} data-do="gas"><div class="top"><div class="halo">${ic('tank')}</div><div class="name">Gas</div><div class="at">Cambiar${ic('go')}</div></div>`+
      `<div class="split"><div class="value">${gasName(t.o2)}</div>${t.o2?`<div class="line dim" style="text-align:right">Máximo<div class="value" style="font-size:24px;color:var(--label)">${Math.floor(t.mod)}<small>m</small></div></div>`:''}</div>`+
      `<div class="mix"><i style="flex:${o}"></i><i style="flex:${100-o}"></i></div><div class="legend"><span><i></i>Oxígeno <b>${o} %</b></span><span><i style="background:var(--surface-3)"></i>Nitrógeno <b>${100-o} %</b></span></div></button>`;
    const max=Math.max(0,...t.tissues),half=[];
    if(t.fly>0){
      const total=[24,12,18,24][t.flyWhy]*3600,m=Math.ceil(t.fly/60);
      c+=`<div class="card wide lit" ${C('fly')}><div class="top"><div class="halo">${ic('plane')}</div><div class="name">Volar</div><div class="at">${['','una inmersión','varias inmersiones','con descompresión'][t.flyWhy]}</div></div>`+
        `<div class="split"><div><div class="value">${dur(m)}</div><div class="line">${when(new Date(Date.now()+t.fly*1000)).replace(/^./,a=>a.toUpperCase())}</div></div>${ring(1-t.fly/total,'plane')}</div></div>`;
    }else half.push(`<div class="card lit" ${C('fly')}><div class="top"><div class="halo">${ic('plane')}</div></div><div class="name">Volar</div><div class="value">Ya</div><div class="line dim">Sin espera</div></div>`);
    half.push(`<div class="card lit" ${C('n2')}><div class="top"><div class="halo">${ic('n2')}</div></div><div class="name">Nitrógeno</div><div class="value">${n0(max)}<small>%</small></div>`+
      `<div class="tis" role="img" aria-label="Carga de los 16 tejidos">${t.tissues.map(v=>`<i style="--h:${Math.min(100,v)}%"></i>`).join('')}</div></div>`);
    if(t.cns>=1)half.push(`<div class="card lit" ${C('gas')}><div class="top"><div class="halo">${ic('o2')}</div></div><div class="name">Oxígeno acumulado</div><div class="value">${n0(t.cns)}<small>%</small></div>`+
      `<div class="mix" style="margin-top:auto;margin-bottom:6px"><i style="flex:${Math.min(100,t.cns)}"></i><i style="flex:${Math.max(0,100-t.cns)}"></i></div></div>`);
    if(half.length%2)half[0]=half[0].replace('card lit','card wide lit');
    c+=half.join('');
  }else if(S.off<2)c+='<div class="card wide ghost"></div>'.repeat(3);
  const d=(S.dives||[]).filter(x=>!x.sim),l=d[d.length-1];
  if(l){
    c+=`<a class="card wide lit" ${C('depth')} href="#/inmersion/${l.id}"><div class="top"><div class="halo">${ic('dive')}</div><div class="name">Última inmersión</div><div class="at">${l.startTime?day(new Date(l.startTime)):''}${ic('go')}</div></div>`+
      `<div class="split"><div><div class="value">${n1(l.maxDepth)}<small>m</small></div><div class="line dim">${durT(l.durationMin)}${l.location?' · '+esc(l.location):''}</div></div></div><div class="prof">${profile(l.mini,360,76,2.4)}</div></a>`+
      `<div class="trio">${tile('Inmersiones',d.length)}${tile('Bajo el agua',dur(d.reduce((a,x)=>a+x.durationMin,0)))}${tile('Más honda',n1(Math.max(...d.map(x=>x.maxDepth)))+'<small>m</small>')}</div>`;
  }
  const hi=h<6?'Buenas noches':h<13?'Buenos días':h<21?'Buenas tardes':'Buenas noches';
  return bar(hi)+head(hi,day(now,{weekday:'long',day:'numeric',month:'long'}))+`<div class="cards">${c}</div>`;
}

function list(){
  const all=S.dives||[],dated=all.filter(d=>!d.sim&&d.startTime).length;
  const side=dated?`<a class="ib" href="/api/uddf" aria-label="Exportar las que tienen fecha">${ic('share')}</a>`:'';
  let h=bar('Inmersiones','',side)+head('Inmersiones',all.length?(all.length===1?'1 inmersión':all.length+' inmersiones'):'');
  if(!S.dives)return h+'<div class="group ghost" style="height:240px"></div>';
  if(!all.length)return h+`<div class="empty" ${C('depth')}><div class="halo">${ic('dive')}</div><h3>Todavía no hay ninguna</h3></div>`;
  let last=null;
  const order=all.slice().sort((a,b)=>(b.startTime||'').localeCompare(a.startTime||'')||b.id-a.id);
  for(const d of order){
    const t=d.startTime&&new Date(d.startTime),k=t?day(t,{month:'long',year:'numeric'}):'Sin fecha';
    if(k!==last){h+=(last===null?'':'</div>')+`<div class="group-title">${k}</div><div class="group">`;last=k;}
    h+=`<a class="row dv" ${C('depth')} href="#/inmersion/${d.id}"><div class="thumb">${profile(d.mini,60,38,1.8)}</div><div class="main"><div class="title">${esc(site(d))}</div>`+
      `<div class="sub">${t?day(t)+' · ':''}${durT(d.durationMin)}${tags(d)}</div></div><div class="last">${n1(d.maxDepth)}<small>m</small></div>${ic('go','chev')}</a>`;
  }
  return h+'</div>';
}

function detail(id){
  const d=(S.dives||[]).find(x=>x.id===id);
  if(!d)return bar('','#/inmersiones')+(S.dives?head('No está'):'<div class="card wide ghost" style="height:240px"></div>');
  if(!d.samples)samples(d);
  const t=d.startTime&&new Date(d.startTime),s=d.samples,nav=s&&s.some(p=>p.heading>=0);
  let c=`<div class="card wide lit" ${C('depth')}><div class="top"><div class="halo">${ic('dive')}</div><div class="name">Profundidad</div></div><div class="value">${n1(d.maxDepth)}<small>m</small></div>`+
    `<div class="read" id="pdr">Media ${n1(d.avgDepth)} m</div><div class="plot" id="pd" style="height:210px"></div></div>`+
    `<div class="trio">${tile('Duración',dur(d.durationMin))}${tile('Gas',gasName(d.o2))}${tile('Oxígeno',d.cns<0?'—':d.cns+'<small>%</small>')}</div>`+
    `<div class="duo">${tile('Subida más rápida',n0(d.maxAscent)+'<small>m/min</small>')}${tile('Parada de seguridad',d.safetyStop===null?'—':d.safetyStop?'Hecha':'Sin acabar')}</div>`;
  if(!s||s.some(p=>p.temp))c+=`<div class="card wide lit" ${C('temp')}><div class="top"><div class="halo">${ic('temp')}</div><div class="name">Temperatura</div></div><div class="value">${n1(d.tempMin)}<small>°C</small></div>`+
    `<div class="read" id="ptr">Máxima ${n1(d.tempMax)} °C</div><div class="plot" id="pt" style="height:120px"></div></div>`;
  if(nav){const p=s.filter(q=>q.heading>=0);
    c+=`<div class="card wide lit" ${C('nav')}><div class="top"><div class="halo">${ic('nav')}</div><div class="name">Rumbo</div></div>`+
      `<div class="seg ${S.seg?'b':''}" style="margin-top:12px"><i></i><button data-do="seg0">Direcciones</button><button data-do="seg1">Ruta aproximada</button></div>${S.seg?route(p):rose(p)}</div>`;}
  c+=`<div style="grid-column:1/-1">${d.startTime?`<a class="btn second" href="/api/uddf?id=${id}">${ic('share')}Exportar (UDDF)</a>`:`<button class="btn second" data-do="edit">${ic('edit')}Pon la fecha para exportar</button>`}`+
    `<a class="link" href="/data?id=${id}" download="buceo-${id}.csv">Datos (CSV)</a></div>`;
  return bar(site(d),'#/inmersiones',`<button class="ib" data-do="edit" aria-label="Editar">${ic('edit')}</button>`)+
    head(site(d),(t?day(t,{weekday:'long',day:'numeric',month:'long',year:'numeric'})+' · '+hour(t):'Sin fecha')+(tags(d)?`<span style="display:flex;gap:6px;margin-top:8px">${tags(d)}</span>`:''))+`<div class="cards">${c}</div>`;
}
function draw(id){
  const d=(S.dives||[]).find(x=>x.id===id),s=d&&d.samples;if(!s||!s.length)return;
  const lim=p=>p.ceiling>0?'techo '+n1(p.ceiling)+' m':p.ndl>99?'':'límite '+n0(p.ndl)+' min';
  plot('pd',s,{k:'depth',name:'Profundidad',h:210,min:0,max:Math.max(6,d.maxDepth*1.06),flip:true,ceil:true,say:p=>`<b>${n1(p.depth)} m</b> · ${mmss(p.t)} · ${n1(p.temp)} °C${lim(p)?' · '+lim(p):''}`});
  const T=s.map(p=>p.temp),a=Math.min(...T),b=Math.max(...T),pad=Math.max(1,(4-(b-a))/2);
  plot('pt',s,{k:'temp',name:'Temperatura',h:120,min:a-pad,max:b+pad,say:p=>`<b>${n1(p.temp)} °C</b> · ${mmss(p.t)} · ${n1(p.depth)} m`});
}

function gear(){
  const t=S.st;let h=bar('Equipo')+head('Equipo');
  if(!t)return h+`<div class="cards">${notes(t)}</div>`+(S.off<2?'<div class="group ghost" style="height:300px"></div>':'');
  const cal=t.offset.some(v=>v!==0);
  const no=notes(t);
  return h+(no?`<div class="cards" style="margin-bottom:12px">${no}</div>`:'')+'<div class="group">'+
    row('depth','gauge','Sensor de presión',t.sim?'No está':t.sensor?n0(t.surface*1000)+' mbar':'No responde',{cls:t.sensor?'':t.sim?'warn':'bad'})+
    row('nav','nav','Brújula',t.heading<0?'No está':cal?n0(t.heading)+'°':'Sin calibrar',{href:'#/brujula',cls:t.heading<0||!cal?'warn':''})+
    row('sys','card','Tarjeta',t.sd?'Lista':'No está',{cls:t.sd?'':'warn'})+
    (t.battery>=0?row('sys','bat','Batería',t.battery+' %',{cls:t.battery<=15?'bad':''}):'')+
    row('sys','clock','Hora',t.clock?hour(new Date()):'Sin hora',{cls:t.clock?'':'warn'})+
    row('temp','temp','Temperatura',n1(t.temp)+' °C')+
    (t.board===4?row('sys','tap','Dos golpecitos',t.taps?'Funcionan':'Sin probar',{cls:t.taps?'':'warn'}):'')+
    row('sys','flip','Girar la pantalla','',{act:'flip'})+'</div>'+
    (t.residual||t.fly>0||t.cns>=1?`<div class="group" style="margin-top:12px">${row('n2','zero','Empezar de cero','',{act:'zero',sub:'Nitrógeno, oxígeno y espera para volar'})}</div>`:'');
}

function compass(){
  const t=S.st,k=S.cal,cal=t&&t.offset.some(v=>v!==0),none=t&&t.heading<0;
  let c;
  if(none)c=note('orange','warn','La brújula no está conectada');
  else c=`<div class="card wide lit" ${C('nav')} style="align-items:center"><div id="dial" style="width:100%">${calDial()}</div>`+
    (k?`<div class="line dim" style="text-align:center;margin:10px 0 14px">Gíralo en todas las direcciones, dibujando un ocho</div><button class="btn second" data-do="calstop">Cancelar</button>`
      :`<div style="height:14px"></div><button class="btn" data-do="calgo">${cal?'Calibrar otra vez':'Calibrar'}</button>${cal?'<button class="link" data-do="calzero">Quitar la calibración</button>':''}`)+'</div>';
  return bar('Brújula','#/equipo')+head('Brújula',none?'':k?'Calibrando':cal?'Calibrada':'Sin calibrar')+`<div class="cards">${c}</div>`;
}
function calDial(){
  const k=S.cal,hd=k?k.h:S.st?Math.max(0,S.st.heading):0;
  let g='';
  for(let i=0;i<24;i++){const f=k?k.c[i]>=3:false;g+=`<path d="${wedge(i*15,66,76)}" fill="var(--c)" opacity="${k?(f?1:.18):.18}"/>`;}
  if(!k)g+=`<path d="M100 100L${polar(58,hd)}" stroke="var(--c)" stroke-width="3" stroke-linecap="round"/><circle cx="100" cy="100" r="5" fill="var(--c)"/>`;
  else g+=`<text x="100" y="112" text-anchor="middle" style="font-size:36px;font-weight:700;fill:var(--label)">${Math.round(k.c.filter(v=>v>=3).length/24*100)} %</text>`;
  return dial(g);
}

// ── navegación ──
const path=()=>location.hash.replace(/^#\/?/,'').split('/');
function render(nav){
  const [p,id]=path(),app=$('#app');
  app.innerHTML=p==='inmersiones'?list():p==='inmersion'?detail(+id):p==='equipo'?gear():p==='brujula'?compass():home();
  app.classList.toggle('nav',!!nav);
  const on=p==='inmersiones'||p==='inmersion'?1:p==='equipo'||p==='brujula'?2:0;
  $('#tabs').innerHTML=[['','home','Resumen'],['inmersiones','dive','Inmersiones'],['equipo','gear','Equipo']].map((t,i)=>
    `<a href="#/${t[0]}" class="${i===on?'on':''}"><span>${ic(t[1])}</span>${t[2]}</a>`).join('');
  if(p==='inmersion')draw(+id);
  solid();
}
const solid=()=>{const b=$('#bar');if(b)b.classList.toggle('solid',scrollY>40);};
const pos={};let was=location.hash;
addEventListener('scroll',solid,{passive:true});
addEventListener('resize',()=>{if(path()[0]==='inmersion')render();});
addEventListener('hashchange',()=>{
  if(S.cal&&path()[0]!=='brujula')calEnd(false);
  pos[was]=lastY;was=location.hash;close();render(true);
  scrollTo(0,path()[0]==='inmersion'?0:pos[was]||0);
});
let lastY=0;addEventListener('scroll',()=>{lastY=scrollY;},{passive:true});

// ── hojas ──
let sheet=null;
function open(h){$('#over').innerHTML=`<div class="back" data-do="shut"><div class="sheet" role="dialog" aria-modal="true">${h}</div></div>`;}
function close(){sheet=null;$('#over').innerHTML='';}
let tt;
function toast(m){const o=$('.toast');if(o)o.remove();const e=document.createElement('div');e.className='toast';e.setAttribute('role','status');e.textContent=m;document.body.append(e);clearTimeout(tt);tt=setTimeout(()=>e.remove(),2600);}

function gasSheet(first){
  const g=sheet,mod=Math.floor((1.4/(g.o2/100)-S.st.surface)/.1005182);
  const h=`<h2>Próxima inmersión</h2><div class="seg ${g.nx?'b':''}"><i></i><button data-do="air">Aire</button><button data-do="nx">Nitrox</button></div>`+
    (g.nx?`<div class="pick"><button class="ib" data-do="less" aria-label="Menos" ${g.o2<=22?'disabled':''}>${ic('minus')}</button><div class="value">${g.o2}<small>% O₂</small></div><button class="ib" data-do="more" aria-label="Más" ${g.o2>=40?'disabled':''}>${ic('plus')}</button></div>`:'')+
    (g.nx?`${tile('Profundidad máxima',mod+'<small>m</small>')}<div class="group"><button class="row ${g.ok?'on':''}" data-do="ok" role="checkbox" aria-checked="${g.ok}"><div class="main"><div class="title">He analizado la botella</div></div><div class="check">${ic('check')}</div></button></div>`:'')+
    `<button class="btn" data-do="setgas" ${g.nx&&!g.ok?'disabled':''}>Usar ${g.nx?'EAN'+g.o2:'aire'}</button>`;
  if(first)open(h);else $('.sheet').innerHTML=h;
}
function editSheet(){
  const d=S.dives.find(x=>x.id===+path()[1]);sheet={id:d.id};
  open(`<h2>Editar</h2><label class="field">Lugar<input id="ed-loc" maxlength="60" placeholder="La Herradura" value="${esc(d.location)}"></label>`+
    `<label class="field">Entrada al agua<input id="ed-time" type="datetime-local" value="${esc(d.startTime)}"></label><button class="btn" data-do="save">Guardar</button>`);
}
const ask=(t,p,b,a)=>{sheet={};open(`<h2>${t}</h2><p>${p}</p><button class="btn danger" data-do="${a}">${b}</button><button class="btn second" data-do="shut">Cancelar</button>`);};

// ── aparato ──
const post=u=>fetch(u,{method:'POST'}).then(r=>r.json()).then(r=>{if(!r.ok)throw 0;return r;});
const get=u=>fetch(u).then(r=>r.json());
const quiet=()=>!S.cal&&['','equipo','brujula'].includes(path()[0]);
function status(){
  return get('/status').then(t=>{S.st=t;S.off=0;}).catch(()=>{S.off++;}).then(()=>{if(quiet())render();});
}
function dives(){return get('/api/dives').then(r=>{S.dives=(r.dives||[]).sort((a,b)=>a.id-b.id);}).catch(()=>{S.dives=S.dives||[];}).then(()=>{if(!S.cal)render();});}
function samples(d){
  if(d.busy)return;d.busy=true;
  get('/api/dive?id='+d.id).then(r=>{d.samples=r.samples||[];},()=>{d.samples=[];}).then(()=>{if(+path()[1]===d.id)render();});
}
// La hora se la da el móvil cada vez que se abre esta página; solo la placa v4 la guarda al apagarse
function clock(){const n=new Date();return fetch(`/api/hora?utc=${Math.floor(n/1000)}&tz=${-n.getTimezoneOffset()}`,{method:'POST'}).catch(()=>{});}

function calPoll(){
  get('/status').then(t=>{
    const k=S.cal;if(!k)return;S.st=t;k.h=t.heading;
    if(t.heading>=0)k.c[Math.floor(t.heading/15)%24]++;
    const e=$('#dial');if(e)e.innerHTML=calDial();
    if(k.c.filter(v=>v>=3).length>=22)calEnd(true);
  }).catch(()=>{});
}
function calEnd(done){
  if(!S.cal)return;clearInterval(S.cal.t);S.cal=null;
  fetch(done?'/stop':'/stop?cancel=1').catch(()=>{}).then(status).then(()=>{if(done)toast('Brújula calibrada');});
}

const DO={
  gas(){if(S.st.diving)return toast('No se puede cambiar buceando');sheet={nx:S.st.o2>0,o2:S.st.o2||32,ok:false};gasSheet(true);},
  air(){sheet.nx=false;gasSheet();},nx(){sheet.nx=true;gasSheet();},
  less(){sheet.o2--;sheet.ok=false;gasSheet();},more(){sheet.o2++;sheet.ok=false;gasSheet();},ok(){sheet.ok=!sheet.ok;gasSheet();},
  setgas(){const v=sheet.nx?sheet.o2:0;post('/api/gas?o2='+v).then(()=>{close();toast(v?'EAN'+v+' puesto':'Aire puesto');return status();}).catch(()=>toast('No se ha podido cambiar'));},
  edit:editSheet,
  save(b){
    const d=S.dives.find(x=>x.id===sheet.id),l=$('#ed-loc').value.trim(),t=$('#ed-time').value;b.disabled=true;
    post(`/api/meta?id=${d.id}&location=${encodeURIComponent(l)}&starttime=${encodeURIComponent(t)}`).then(()=>{d.location=l;d.startTime=t;close();render();toast('Guardado');}).catch(()=>{b.disabled=false;toast('No se ha podido guardar');});
  },
  clean(){ask('¿Seguro que hace más de 48 h?','Se olvidan el nitrógeno, el oxígeno y la espera para volar.','Sí, empezar de cero','dozero');},
  zero(){ask('¿Olvidar las inmersiones anteriores?','Solo si hace más de 48 h que no buceas. El registro no se borra.','Empezar de cero','dozero');},
  dozero(){post('/api/nitrogeno').then(()=>{close();toast('Empezado de cero');setTimeout(status,400);}).catch(()=>toast('No se ha podido'));},
  seg0(){S.seg=0;render();},seg1(){S.seg=1;render();},
  calgo(){fetch('/start').then(()=>{S.cal={c:new Array(24).fill(0),h:0,t:setInterval(calPoll,300)};render();}).catch(()=>toast('Sin conexión'));},
  calstop(){calEnd(false);},
  flip(){post('/api/pantalla?giro='+(S.st.flip?0:1)).then(status).catch(()=>toast('No se ha podido'));},
  calzero(){fetch('/reset').catch(()=>{}).then(status);},
  shut:close
};
document.addEventListener('click',e=>{
  const b=e.target.closest('[data-do]');if(!b||b.disabled)return;
  if(b.dataset.do==='shut'&&b.classList.contains('back')&&e.target!==b)return;
  DO[b.dataset.do](b);
});
addEventListener('keydown',e=>{if(e.key==='Escape')close();});

render(true);
clock().then(()=>{status();dives();});
setInterval(()=>{if(!document.hidden&&!S.cal)status();},5000);
document.addEventListener('visibilitychange',()=>{if(!document.hidden)clock().then(dives);});
</script>
</body>
</html>
)HTMLEND";
