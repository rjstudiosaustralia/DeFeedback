#pragma once

#include <juce_core/juce_core.h>

namespace defeedback
{
inline juce::String remoteControlPageHtml()
{
    return juce::String::fromUTF8 (R"DEFEEDBACK_HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#101316">
<title>DeFeedback Live Remote</title>
<style>
:root{color-scheme:dark;--bg:#101316;--panel:#1b2025;--line:#343c44;--text:#edf2f5;--muted:#9ba8b2;--green:#47d18c;--amber:#ffb454;--red:#ff5d62;--blue:#55b6df}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:14px -apple-system,BlinkMacSystemFont,"Segoe UI",sans-serif}button,input,select{font:inherit;color:inherit}button,select,input[type=text],input[type=password]{background:#222a30;border:1px solid #52606a;border-radius:6px;min-height:38px;padding:7px 10px}button{font-weight:700;cursor:pointer}button:hover{filter:brightness(1.12)}button:disabled{cursor:not-allowed;opacity:.45}.wrap{max-width:1800px;margin:auto;padding:18px}.top{display:flex;gap:16px;align-items:center;margin-bottom:14px}.brand{font-size:25px;font-weight:850;letter-spacing:.02em}.sub{color:var(--muted)}.security{color:#aaf0cc;font-weight:750}.security.open{color:#ffc4c5}.connection{margin-left:auto;padding:6px 10px;border-radius:999px;background:#263038;color:var(--muted);font-size:12px;font-weight:750}.connection.ok{background:#173d2e;color:#aaf0cc}.connection.bad{background:#5b2528;color:#ffc4c5}.panel{background:var(--panel);border:1px solid var(--line);border-radius:9px;padding:14px;margin-bottom:12px}.setup{display:grid;grid-template-columns:minmax(220px,2.2fr) 110px 130px auto auto;gap:12px;align-items:end}.field label,.small-title{display:block;color:var(--muted);font-size:10px;font-weight:800;letter-spacing:.06em;margin:0 0 5px}.field select{width:100%}.button-row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}.engine{background:#6e4d24}.engine.start{background:#236b4b}.master{background:#672d31;min-width:190px}.master.muted{background:#b33f45}.danger{background:#7d3035}.secondary{background:#29343b}.metrics{display:flex;gap:20px;justify-content:flex-end;color:var(--muted);font-weight:750;margin-top:12px}.metrics b{color:var(--text)}.prefs{display:flex;gap:18px;margin-top:10px;color:var(--muted);font-size:12px}.prefs label{display:flex;gap:7px;align-items:center}.prefs input{accent-color:var(--green)}.notice{padding:10px 14px;border-radius:7px;text-align:center;font-weight:800;background:#173d2e;color:#aaf0cc;margin-bottom:12px}.notice.warn{background:#65421d;color:#ffddb0}.notice.error{background:#5b2528;color:#ffc4c5}.rack-head{display:flex;gap:12px;align-items:center;margin-bottom:10px}.rack-head h2{font-size:14px;margin:0}.rack-head .hint{color:var(--muted);font-size:12px}.rack-head button{margin-left:auto}.lane{display:grid;grid-template-columns:30px minmax(110px,1.05fr) minmax(145px,1.25fr) 80px minmax(190px,2fr) 70px 78px 82px 80px minmax(145px,1.25fr) 112px 42px;gap:8px;align-items:center;border:1px solid color-mix(in srgb,var(--accent) 38%,transparent);border-left:5px solid var(--accent);background:color-mix(in srgb,var(--accent) 10%,var(--bg));border-radius:7px;padding:9px 8px;margin-bottom:8px}.lane.processed{--accent:var(--green)}.lane.bypass{--accent:var(--amber)}.lane.muted,.lane.error{--accent:var(--red)}.lane.stopped,.lane.inactive{--accent:var(--muted)}.num{color:var(--muted);font-weight:800;text-align:center}.lane input[type=text],.lane select{width:100%;min-width:0}.meter{height:10px;border-radius:4px;background:#090b0c;overflow:hidden}.meter>i{display:block;width:0;height:100%;background:var(--green);border-radius:4px;transition:width .09s linear}.strength{display:grid;grid-template-columns:1fr 48px;gap:7px;align-items:center}.strength input{width:100%;accent-color:var(--blue)}.strength output{font-size:12px;font-variant-numeric:tabular-nums;text-align:right}.toggle.on{background:#8b3439;color:#fff}.toggle.enable-on{background:#236b4b;color:#fff}.toggle.bypass-on{background:#7b531f;color:#fff}.state{font-size:11px;font-weight:850;color:var(--accent)}.remove{color:var(--red);padding:6px}.labels{display:grid;grid-template-columns:30px minmax(110px,1.05fr) minmax(145px,1.25fr) 80px minmax(190px,2fr) 70px 78px 82px 80px minmax(145px,1.25fr) 112px 42px;gap:8px;padding:0 13px 6px;color:var(--muted);font-size:9px;font-weight:800;letter-spacing:.04em}.center{text-align:center}.login-shell{min-height:100vh;display:grid;place-items:center;padding:20px}.login{width:min(430px,100%);background:var(--panel);border:1px solid var(--line);border-radius:12px;padding:25px}.login h1{font-size:23px;margin:0 0 6px}.login p{color:var(--muted);line-height:1.45}.login input{width:100%;font-size:20px;text-align:center;margin:8px 0 10px}.login button{width:100%;background:#236b4b}.login .error-text{min-height:20px;color:#ffc4c5;font-size:12px}.foot{color:var(--muted);font-size:11px;line-height:1.5;margin-top:14px}.hidden{display:none!important}
.meter.stereo{height:16px;display:grid;grid-template-rows:1fr 1fr;gap:2px}
.patch.stereo-patch{grid-template-columns:minmax(80px,1fr) minmax(110px,1.2fr) 80px minmax(110px,1.5fr) minmax(110px,1.5fr) auto}.patch select{min-width:0}
@media(max-width:1400px){.setup{grid-template-columns:1fr 1fr 1fr}.setup .device{grid-column:span 2}.setup .button-row{grid-column:1/-1}.labels{display:none}.lane{grid-template-columns:30px 1fr 1fr 90px}.lane>*{min-width:0}.lane .name{grid-column:2/4}.lane .input-select{grid-column:1/3}.lane .input-meter{grid-column:3/5}.lane .strength{grid-column:1/5}.lane .enable{grid-column:1/5}.lane .mute{grid-column:1/3}.lane .bypass-button{grid-column:3/5}.lane .output-meter{grid-column:1/3}.lane .output-select{grid-column:3/5}.lane .state{grid-column:1/4}.lane .remove{grid-column:4}.metrics{justify-content:flex-start;flex-wrap:wrap}.top{align-items:flex-start;flex-wrap:wrap}.connection{margin-left:0}}
@media(max-width:800px){.patch.stereo-patch{grid-template-columns:1fr 1fr}}
@media(max-width:600px){.wrap{padding:10px}.setup{grid-template-columns:1fr 1fr}.setup .device{grid-column:1/-1}.setup .button-row{grid-column:1/-1}.button-row button{flex:1}.metrics{gap:12px}.lane{grid-template-columns:1fr 1fr}.lane .num{display:none}.lane .name{grid-column:1/3}.lane .input-select,.lane .output-select,.lane .strength{grid-column:1/3}.lane .input-meter{grid-column:1/3}.lane .enable{grid-column:1/3}.lane .mute{grid-column:1}.lane .bypass-button{grid-column:2}.lane .output-meter{grid-column:1/3}.lane .state{grid-column:1}.lane .remove{grid-column:2}.rack-head{flex-wrap:wrap}.rack-head button{margin-left:0;width:100%}}

/* Patching lives in Settings; strips reserve their width for show controls. */
.lane,.labels{grid-template-columns:30px minmax(110px,1fr) 70px minmax(220px,3fr) 65px 70px 78px 70px 112px 36px}
.settings summary{cursor:pointer;font-weight:800;padding:10px 0}.settings .mode{display:flex;gap:12px;align-items:center;margin:12px 0}.patch{display:grid;grid-template-columns:140px 180px 1fr 1fr;gap:12px;margin:8px 0}.cv-controls{display:grid;gap:8px}.cv-controls label{display:grid;grid-template-columns:75px 1fr;font-size:11px;align-items:center}.cv-modes{display:flex;gap:8px}.cv-modes select{font-size:11px}.labels .cv-only{display:none}.lane.cv .mute,.labels.cv .mute-label{display:none}.lane.cv,.labels.cv{grid-template-columns:30px minmax(110px,1fr) 70px minmax(220px,3fr) 65px 78px 70px 112px 36px}.prefs{flex-wrap:wrap}
@media(max-width:1400px){.lane,.lane.cv{grid-template-columns:30px 1fr 1fr 90px}.lane .name{grid-column:2/5}.lane .input-meter,.lane .cv-controls,.lane>.strength{grid-column:1/5}.lane .output-meter{grid-column:1/5}.patch{grid-template-columns:120px 160px 1fr 1fr}}
@media(max-width:600px){.lane,.lane.cv{grid-template-columns:1fr 1fr}.lane .name,.lane .input-meter,.lane .cv-controls,.lane>.strength,.lane .output-meter{grid-column:1/3}.patch{grid-template-columns:1fr 1fr}.patch span,.patch .lane-plugin{grid-column:1/3}.settings .mode{flex-wrap:wrap}.cv-modes{flex-wrap:wrap}.lane.cv .mute{display:none}.lane.cv .bypass-button{grid-column:1/3}}
</style>
</head>
<body>
<section id="loginShell" class="login-shell hidden">
  <form id="loginForm" class="login">
    <h1>DeFeedback Live</h1>
    <p>Enter the LAN access code configured in the Mac app. This browser will be remembered until you log out or the code changes.</p>
    <input id="code" type="password" maxlength="64" autocomplete="current-password" aria-label="Access code" required>
    <button type="submit">CONNECT</button>
    <div id="loginError" class="error-text" role="alert"></div>
    <div class="foot">Use only on a trusted private network. Keep an independent hardware or console mute available.</div>
  </form>
</section>
<main id="app" class="wrap hidden">
  <header class="top"><div><div class="brand">DEFEEDBACK LIVE</div><div class="sub">Full-control LAN remote | <span id="power">CHECKING POWER</span> | <span id="security" class="security">CHECKING ACCESS</span></div></div><div id="connection" class="connection">CONNECTING</div></header>
  <section class="panel">
    <div class="setup">
      <div class="field device"><label>CORE AUDIO DEVICE</label><select id="device"></select></div>
      <div class="field"><label>SAMPLE RATE</label><select id="rate"></select></div>
      <div class="field"><label>BUFFER</label><select id="buffer"></select></div>
      <div class="button-row"><button id="refresh" class="secondary">REFRESH DEVICES</button><button id="engine" class="engine">STOP ENGINE</button><button id="master" class="master">MUTE ALL OUTPUTS</button></div>
      <div class="button-row"><button id="reset" class="secondary">RESET XRUNS</button><button id="logout" class="secondary">LOG OUT</button></div>
    </div>
    <div class="metrics"><span>LATENCY <b id="latency">--</b></span><span>CPU <b id="cpu">--</b></span><span>XRUNS <b id="xruns">--</b></span><span>PEAK <b id="callbackPeak">--</b></span><span>LATE <b id="callbackLate">--</b></span><span>DEVICE <b id="deviceXruns">--</b></span></div>
    <details class="settings"><summary>SETTINGS - PLUGINS &amp; PATCHING</summary><div class="mode"><label for="processingMode">Plugin processing</label><select id="processingMode"><option value="parallel">Multicore</option><option value="staggered">Multicore + staggered warm-up</option><option value="serial">Serial (one audio thread)</option></select><label for="threadLimit">Thread limit</label><select id="threadLimit"><option value="0">Automatic</option></select><span id="threadCount"></span></div><div class="mode"><label for="pluginMode">Plugin for all lanes</label><select id="pluginMode"><option value="mixed" disabled>Mixed plugins</option><option value="defeedback">De-Feedback</option><option value="clearvoice">Clear Voice Live 1.1</option><option value="voiceiso">VoiceISO</option></select><button id="applyAllPlugins" class="secondary">APPLY TO ALL LANES</button></div><p class="foot">Choose a plugin for each lane below, or apply one to all lanes. Processing, plugin and patch changes stop the engine and mute outputs. Each lane remembers its plugin settings.</p><p id="modeHelp" class="foot"></p><div id="patches"></div></details>
    <div class="prefs"><label><input id="autoStart" type="checkbox"> Auto-start audio</label><label><input id="launchAtLogin" type="checkbox"> Launch at login</label></div>
  </section>
  <div id="notice" class="notice">CONNECTING TO AUDIO ENGINE</div>
  <section class="panel">
    <div class="rack-head"><div><h2>MONO PROCESSING LANES</h2><div id="hint" class="hint"></div></div><button id="add" class="secondary">+ ADD LANE</button></div>
    <div class="labels"><span>#</span><span>NAME</span><span class="center">IN</span><span id="controlLabel">STRENGTH</span><span class="center">PLUGIN</span><span class="center mute-label">MUTE</span><span class="center">BYPASS</span><span class="center">OUT</span><span>STATE</span><span></span></div>
    <div id="lanes"></div>
  </section>
  <div id="plugin" class="foot"></div>
  <div class="foot">Independent third-party host; not affiliated with or endorsed by Alpha Labs LLC, Clear Voice Live or Maizesoft. Engineering preview, supplied without warranty. Use at your own risk.</div>
</main>
<script>
(()=>{
const $=id=>document.getElementById(id);
let lastPatchSignature='';
let authenticated=false,lastLaneSignature='',lastSetupSignature='',pollTimer=0,lastState=null,connected=false;
const modeOptions=()=>'<option value="defeedback">De-Feedback</option><option value="clearvoice">Clear Voice Live 1.1</option><option value="voiceiso">VoiceISO</option>';
const esc=value=>String(value??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
async function api(path,options={}){const headers={'Content-Type':'application/json',...(options.headers||{})};const response=await fetch(path,{...options,headers,cache:'no-store',credentials:'same-origin'});const data=await response.json().catch(()=>({}));if(!response.ok){const error=new Error(data.error||'Request failed');error.status=response.status;throw error}return data}
function showLogin(message='') {authenticated=false;clearTimeout(pollTimer);$('app').classList.add('hidden');$('loginShell').classList.remove('hidden');$('loginError').textContent=message;$('code').focus()}
function showApp() {$('loginShell').classList.add('hidden');$('app').classList.remove('hidden')}
async function logout(){authenticated=false;clearTimeout(pollTimer);try{await api('/api/logout',{method:'POST',body:'{}'})}catch(error){}showLogin('Signed out on this browser.')}
$('loginForm').addEventListener('submit',async event=>{event.preventDefault();$('loginError').textContent='';try{await api('/api/login',{method:'POST',body:JSON.stringify({code:$('code').value})});authenticated=true;$('code').value='';showApp();await poll()}catch(error){$('loginError').textContent=error.message}});
$('logout').onclick=logout;
async function command(type,values={}){try{await api('/api/command',{method:'POST',body:JSON.stringify({type,...values})});setTimeout(poll,70)}catch(error){setConnection(false,error.message)}}
function setConnection(ok,message=''){connected=ok;$('connection').textContent=ok?'LIVE':(message||'DISCONNECTED');$('connection').className='connection '+(ok?'ok':'bad')}
function syncSelect(element,items,value,label){const signature=JSON.stringify(items);if(element.dataset.signature!==signature){element.innerHTML=items.map(item=>`<option value="${esc(item.value)}">${esc(item.label)}</option>`).join('');element.dataset.signature=signature}if(document.activeElement!==element)element.value=String(value);element.disabled=!items.length;element.title=label}
function laneClass(lane,state){if(!state.engineRunning)return'stopped';if(state.masterMuted)return'muted';if(!lane.pluginEnabled)return'bypass';if(lane.pluginMuted&&!lane.dry)return'muted';if(/invalid|duplicate|error/i.test(lane.status))return'error';if(lane.dry||lane.dryFallback)return'bypass';return'processed'}
function renderPatches(state){
 const signature=JSON.stringify([state.stereoAvailable,state.pluginMode,state.inputChannels,state.outputChannels,state.lanes.map(l=>[l.id,l.pluginMode,l.name,l.stereo,l.inputChannel,l.outputChannel])]);
 if(signature===lastPatchSignature||document.activeElement?.closest('#patches'))return;
 lastPatchSignature=signature;
 $('patches').innerHTML=state.lanes.map(l=>`<div class="patch ${state.stereoAvailable?'stereo-patch':''}" data-id="${l.id}"><span>${esc(l.name)}</span><select class="lane-plugin" aria-label="${esc(l.name)} plugin">${modeOptions()}</select>${state.stereoAvailable?'<select class="format" aria-label="Channel format"><option value="1">Mono</option><option value="2">Stereo</option></select>':''}<select class="input" aria-label="${esc(l.name)} input patch"></select><select class="output" aria-label="${esc(l.name)} output patch"></select>${state.stereoAvailable?'<button class="apply-patch secondary" disabled>Apply patch</button>':''}</div>`).join('');
 for(const lane of state.lanes){
  const row=$('patches').querySelector(`[data-id="${lane.id}"]`);
  const plugin=row.querySelector('.lane-plugin'),format=row.querySelector('.format'),apply=row.querySelector('.apply-patch');
  const input=row.querySelector('.input'),output=row.querySelector('.output');
  plugin.value=lane.pluginMode;
  plugin.onchange=()=>{command('setLanePluginMode',{id:lane.id,pluginMode:lane.pluginMode,value:plugin.value});plugin.blur()};
  if(format)format.value=lane.stereo?'2':'1';
  const width=()=>format?Number(format.value):1;
  function fill(select,channels,property,preferred){
   const count=width(),items=[];
   for(let start=0;start+count<=channels.length;start++){
    const occupied=state.lanes.some(other=>other.id!==lane.id&&start<other[property]+(other.stereo?2:1)&&other[property]<start+count);
    const label=count===2?`${start+1} + ${start+2} - ${channels[start]} / ${channels[start+1]}`:`${start+1} - ${channels[start]}`;
    items.push(new Option(label,String(start)));
    items[items.length-1].disabled=occupied;
   }
   select.replaceChildren(...items);
   if(preferred>=items.length){
    const unavailable=new Option(`${preferred+1} - Unavailable`,String(preferred));unavailable.disabled=true;select.add(unavailable);
   }
   select.value=String(preferred);
  }
  function refresh(inputStart,outputStart){
   fill(input,state.inputChannels,'inputChannel',inputStart);fill(output,state.outputChannels,'outputChannel',outputStart);
  }
  function updateApply(){
   if(apply)apply.disabled=!input.selectedOptions.length||input.selectedOptions[0].disabled||!output.selectedOptions.length||output.selectedOptions[0].disabled||
      ((width()===2)===!!lane.stereo&&Number(input.value)===lane.inputChannel&&Number(output.value)===lane.outputChannel);
  }
  function submit(){
   command('updateLane',{id:lane.id,pluginMode:lane.pluginMode,stereo:width()===2,inputChannel:Number(input.value),outputChannel:Number(output.value)});
   lastPatchSignature='';document.activeElement?.blur();
  }
  refresh(lane.inputChannel,lane.outputChannel);
  if(format)format.onchange=()=>{refresh(Number(input.value),Number(output.value));updateApply()};
  if(apply)apply.onclick=submit;
  input.onchange=output.onchange=apply?updateApply:submit;
 }
}
function renderLanes(state){
 document.querySelector('.labels').classList.remove('cv');$('controlLabel').textContent='PLUGIN CONTROLS';
 const meter=(l,kind)=>`<div class="meter ${kind}-meter ${l.stereo?'stereo':''}" title="${kind} level${l.stereo?' (left above right)':''}"><i></i>${l.stereo?'<i></i>':''}</div>`;
 const strength=(l,cv,scale)=>`<div class="strength"><input class="strength-range" type="range" min="0" max="${scale}" step="0.1" value="${(l.strength*scale).toFixed(1)}" ${l.strengthAvailable?'':'disabled'} aria-label="Strength"><output>${(l.strength*scale).toFixed(cv?1:0)}${cv?'':'%'}</output></div>`;
 $('lanes').innerHTML=state.lanes.map((l,i)=>{const cv=l.pluginMode==='clearvoice',iso=l.pluginMode==='voiceiso',scale=cv?10:iso?120:100;return `<div class="lane ${cv||iso?'cv ':''}${laneClass(l,state)}" data-id="${l.id}"><div class="num">${i+1}</div><input class="name" type="text" value="${esc(l.name)}" aria-label="Lane name" title="${l.stereo?'Stereo - ':''}${esc(l.pluginName)}">${meter(l,'input')}${cv?`<div class="cv-controls"><label>STRENGTH ${strength(l,cv,scale)}</label><label>DEREVERB <div class="strength"><input class="dereverb-range" type="range" min="0" max="10" step="0.1" value="${((l.dereverb||0)*10).toFixed(1)}" ${l.dereverbAvailable?'':'disabled'} aria-label="Dereverb"><output>${((l.dereverb||0)*10).toFixed(1)}</output></div></label><div class="cv-modes"><select class="cv-cpu" aria-label="CPU mode" ${!state.engineRunning&&l.cpuModeAvailable?'':'disabled'}><option value="0">CPU: LOW</option><option value="1">CPU: HIGH</option></select><select class="cv-latency" aria-label="Latency mode" ${!state.engineRunning&&l.latencyModeAvailable?'':'disabled'}><option value="0">Latency: ZERO</option><option value="1">Latency: LOW</option></select></div></div>`:strength(l,cv,scale)}<button class="toggle enable ${l.pluginEnabled?'enable-on':''}" aria-pressed="${l.pluginEnabled}">${l.pluginEnabled?'ON':'OFF'}</button><button class="toggle mute ${l.pluginMuted?'on':''}" aria-pressed="${l.pluginMuted}" ${l.pluginMuteAvailable?'':'disabled'}>MUTE</button><button class="toggle bypass-button ${l.dry?'bypass-on':''}" aria-pressed="${l.dry}">BYPASS</button>${meter(l,'output')}<div class="state" title="Plugin delay: ${l.pluginLatencySamples||0} samples">${esc(l.status)}</div><button class="remove" aria-label="Remove lane">X</button></div>`}).join('');
 state.lanes.forEach(lane=>{
  const cv=lane.pluginMode==='clearvoice',iso=lane.pluginMode==='voiceiso',scale=cv?10:iso?120:100;
  const row=document.querySelector(`.lane[data-id="${lane.id}"]`);if(!row)return;
  const send=(type,values={})=>command(type,{id:lane.id,pluginMode:lane.pluginMode,...values});
  const enable=row.querySelector('.enable'),mute=row.querySelector('.mute'),bypass=row.querySelector('.bypass-button'),name=row.querySelector('.name');
  name.onblur=()=>send('updateLane',{name:name.value});name.onkeydown=e=>{if(e.key==='Enter')name.blur()};
  const showExpectedState=(pluginEnabled,pluginMuted,dry)=>{row.className=`lane ${cv||iso?'cv ':''}${laneClass({...lane,pluginEnabled,pluginMuted,dry},state)}`;row.querySelector('.state').textContent=!state.engineRunning?'ENGINE STOPPED':state.masterMuted?'OUTPUT MUTED':!pluginEnabled?'PLUGIN OFF - DRY':dry?'BYPASSED':pluginMuted?'PLUGIN MUTED':'PROCESSED'};
  const bindSlider=(selector,divisor,type,extra={})=>{
   const slider=row.querySelector(selector);if(!slider)return;
   const output=slider.nextElementSibling;let timer=0;
   const transmit=commit=>send(type,{...extra,value:Number(slider.value)/divisor,commit});
   slider.oninput=()=>{output.value=Number(slider.value).toFixed(cv?1:0)+(cv?'':'%');clearTimeout(timer);timer=setTimeout(()=>transmit(false),100)};
   slider.onchange=()=>{clearTimeout(timer);slider.blur();transmit(true)};
  };
  bindSlider('.strength-range',scale,'setLaneStrength');
  if(cv){bindSlider('.dereverb-range',10,'setLaneClearVoiceControl',{control:'dereverb'});for(const [selector,control,current] of [['.cv-cpu','cpu',lane.highCpu],['.cv-latency','latency',lane.lowLatency]]){const select=row.querySelector(selector);select.value=current?'1':'0';select.title='Stop the engine to change CPU or latency mode.';select.onchange=()=>{send('setLaneClearVoiceControl',{control,value:Number(select.value),commit:true});select.blur()}}}
  enable.onclick=()=>{const next=!enable.classList.contains('enable-on');enable.classList.toggle('enable-on',next);enable.setAttribute('aria-pressed',String(next));enable.textContent=next?'ON':'OFF';row.querySelectorAll('input[type=range]').forEach(s=>s.disabled=!next);mute.disabled=!next||!lane.pluginMuteAvailable;showExpectedState(next,mute.classList.contains('on'),bypass.classList.contains('bypass-on'));enable.blur();send('setLanePluginEnabled',{enabled:next})};
  mute.onclick=()=>{const next=!mute.classList.contains('on');mute.classList.toggle('on',next);mute.setAttribute('aria-pressed',String(next));showExpectedState(enable.classList.contains('enable-on'),next,bypass.classList.contains('bypass-on'));mute.blur();send('setLanePluginMuted',{muted:next})};
  bypass.onclick=()=>{const next=!bypass.classList.contains('bypass-on');bypass.classList.toggle('bypass-on',next);bypass.setAttribute('aria-pressed',String(next));showExpectedState(enable.classList.contains('enable-on'),mute.classList.contains('on'),next);bypass.blur();send('updateLane',{dry:next})};
  row.querySelector('.remove').onclick=()=>{if(confirm(`Remove ${lane.name}?`))send('removeLane')};
 });
}
function updateMeters(state){
 const width=value=>(Math.sqrt(Math.min(1,Math.max(0,value||0)))*100).toFixed(1)+'%';
 for(const lane of state.lanes){
  const row=document.querySelector(`.lane[data-id="${lane.id}"]`);if(!row)continue;
  for(const kind of ['input','output']){
   const bars=row.querySelectorAll('.'+kind+'-meter i');
   bars[0].style.width=width(lane[kind+(lane.stereo?'Left':'Peak')]);
   if(bars[1])bars[1].style.width=width(lane[kind+'Right']);
  }
 }
}
function render(state){lastState=state;if(document.activeElement!==$('threadLimit'))$('threadLimit').value=String(state.maxProcessingThreads||0);$('threadLimit').disabled=!state.parallelProcessing;$('callbackPeak').textContent=(state.callbackPeakMs||0).toFixed(3)+' ms';$('callbackLate').textContent=state.callbackOverruns||0;$('deviceXruns').textContent=state.deviceXruns>=0?state.deviceXruns:'N/A';if(document.activeElement!==$('processingMode'))$('processingMode').value=state.parallelProcessing?(state.staggerPluginWarmup?'staggered':'parallel'):'serial';$('threadCount').textContent=`${state.processingThreads||1} audio thread${state.processingThreads===1?'':'s'}`;$('modeHelp').textContent=state.lanes.some(l=>l.pluginMode==='voiceiso')?'VoiceISO Strength: 0–120%. Stop the engine and open each lane’s UI on the Mac to choose Full / Lite.':'';renderPatches(state);if(!lastSetupSignature)$('pluginMode').value=state.pluginMode||'defeedback';setConnection(true);$('latency').textContent=state.latencyMs.toFixed(1)+' ms';$('cpu').textContent=state.cpuPercent.toFixed(1)+'%';$('xruns').textContent=state.xruns;$('power').textContent=state.sleepPrevented?'SCREEN & SYSTEM AWAKE':'SLEEP BLOCK FAILED';const security=$('security');security.textContent=state.accessCodeRequired?'ACCESS CODE PROTECTED':'NO ACCESS CODE';security.className='security '+(state.accessCodeRequired?'':'open');$('logout').classList.toggle('hidden',!state.accessCodeRequired);$('plugin').textContent=state.pluginDiagnostic;$('hint').textContent=`${state.lanes.length} lanes - ${state.capacity} available I/O pairs`;$('notice').textContent=state.accessCodeRequired?(state.message||'REMOTE CONNECTED'):'WARNING - ANY DEVICE ON THIS LAN HAS FULL CONTROL';$('notice').className='notice '+(!state.accessCodeRequired?'error':(state.messageError?'error':(/bypass|stopped|muted|inactive|unloaded/i.test(state.message)?'warn':'')));$('autoStart').checked=state.autoStart;$('launchAtLogin').checked=state.launchAtLogin;const engine=$('engine');engine.textContent=state.engineRunning?'STOP ENGINE':'START ENGINE';engine.className='engine '+(state.engineRunning?'':'start');const master=$('master');master.textContent=state.masterMuted?'OUTPUTS MUTED - UNMUTE':'MUTE ALL OUTPUTS';master.className='master '+(state.masterMuted?'muted':'');const setupSignature=JSON.stringify([state.devices,state.sampleRates,state.bufferSizes]);if(setupSignature!==lastSetupSignature){syncSelect($('device'),state.devices.map((name,index)=>({value:index,label:name})),state.selectedDevice,'Core Audio device');syncSelect($('rate'),state.sampleRates.map(rate=>({value:rate,label:(rate/1000).toFixed(1)+' kHz'})),state.selectedSampleRate,'Sample rate');syncSelect($('buffer'),state.bufferSizes.map(size=>({value:size,label:size+' samples'})),state.selectedBufferSize,'Buffer size');lastSetupSignature=setupSignature}else{if(document.activeElement!==$('device'))$('device').value=String(state.selectedDevice);if(document.activeElement!==$('rate'))$('rate').value=String(state.selectedSampleRate);if(document.activeElement!==$('buffer'))$('buffer').value=String(state.selectedBufferSize)}const laneSignature=JSON.stringify([state.pluginMode,state.inputChannels,state.outputChannels,state.engineRunning,state.masterMuted,state.message,state.messageError,state.lanes.map(l=>[l.id,l.pluginMode,l.name,l.stereo,l.inputChannel,l.outputChannel,l.dry,l.pluginEnabled,l.pluginMuted,Math.round(l.strength*1000),l.status,l.strengthAvailable,l.pluginMuteAvailable,l.dereverb,l.dereverbAvailable,l.highCpu,l.lowLatency,l.cpuModeAvailable,l.latencyModeAvailable,l.pluginLatencySamples])]);const active=document.activeElement,editing=active&&active.closest&&active.closest('.lane')&&(active.matches('.name')||active.matches('input[type=range]'));if(laneSignature!==lastLaneSignature&&!editing){renderLanes(state);lastLaneSignature=laneSignature}updateMeters(state)}
async function poll(){clearTimeout(pollTimer);try{const state=await api('/api/state');authenticated=true;showApp();render(state)}catch(error){if(error.status===401){showLogin('');return}setConnection(false,error.message)}finally{if(authenticated)pollTimer=setTimeout(poll,125)}}
for(let n=1;n<=64;n++)$('threadLimit').add(new Option(String(n),String(n)));
const changeProcessing=()=>command('setParallelProcessing',{enabled:$('processingMode').value!=='serial',staggerWarmup:$('processingMode').value==='staggered',maxThreads:Number($('threadLimit').value)});
$('processingMode').onchange=()=>{changeProcessing();$('processingMode').blur()};
$('threadLimit').onchange=()=>{changeProcessing();$('threadLimit').blur()};
$('applyAllPlugins').onclick=()=>{const value=$('pluginMode').value;if(value!=='mixed')command('setPluginMode',{value});$('pluginMode').blur()};
$('refresh').onclick=()=>command('refreshDevices');$('reset').onclick=()=>command('resetXRuns');$('add').onclick=()=>command('addLane');$('device').onchange=()=>command('selectDevice',{index:Number($('device').value)});$('rate').onchange=()=>command('setSampleRate',{value:Number($('rate').value)});$('buffer').onchange=()=>command('setBufferSize',{value:Number($('buffer').value)});$('autoStart').onchange=()=>command('setAutoStart',{enabled:$('autoStart').checked});$('launchAtLogin').onchange=()=>command('setLaunchAtLogin',{enabled:$('launchAtLogin').checked});$('engine').onclick=()=>{if(!lastState)return;if(lastState.engineRunning||confirm('Start the complete audio engine remotely?'))command('setEngineRunning',{running:!lastState.engineRunning})};$('master').onclick=()=>{if(!lastState)return;if(!lastState.masterMuted||confirm('Unmute every physical output now? Confirm the complete signal path is safe.'))command('setMasterMuted',{muted:!lastState.masterMuted})};
poll();
})();
</script>
</body>
</html>)DEFEEDBACK_HTML");
}
}
