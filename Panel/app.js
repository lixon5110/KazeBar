'use strict';
(() => {
  const byId = id => document.getElementById(id);
  const on = (id, fn) => byId(id).addEventListener('click', fn);
  const send = (type, fields = {}) => {
    const bridge = window.webkit?.messageHandlers?.kaze;
    if (bridge) bridge.postMessage({type, ...fields});
  };
  const messages = {
    offline: '无法读取风扇控制器，请重新检测。如果在虚拟机内运行，系统可能不会提供风扇数据。',
    fanless: '这台 Mac 报告的内置风扇数量为零，无需手动调速。',
    readOnly: '控制器没有提供完整的调速信息。当前仅显示可读取的转速。',
    inUse: '已有其他程序在控制风扇。请先在该程序中恢复自动调速。',
    invalid: '目标转速超出当前范围，请检查设置后再试。',
    hot: '温度或系统热压力过高，已暂停手动调速。',
    write: '控制器拒绝写入。请确认机型支持调速。',
    verify: '控制器回读与目标不符，已停止手动调速。',
    restore: '无法确认已恢复自动调速。请停止高负载任务，重新启动 Mac。',
    unconfirmed: '控制进程意外中断。请检查风扇状态，无法确认自动调速时请重新启动 Mac。',
    stalled: '实际转速持续偏离目标，已交还系统控制。',
    expired: '定时结束，已恢复自动调速。',
    disconnected: '控制连接中断，已停止手动调速。',
    cancelled: '已取消操作，未继续手动调速。',
    sleep: '睡眠前已停止手动调速。',
    unauthorized: '没有完成管理员授权，风扇设置未更改。',
    integrity: '调速助手缺失或校验失败。请从发布页重新下载并安装 KazeBar。',
    sensor: '监测数据缺失，已停止手动调速。请重新检测。'
  };
  const clamp = (v,a,b) => Math.max(a, Math.min(b,v));
  const safeFan = f => Number.isInteger(f.min) && Number.isInteger(f.max) &&
    f.min > 0 && f.max > f.min && f.max <= 16383;
  const fmtTime = left => Math.floor(left / 60)+':'+String(left % 60).padStart(2,'0');
  let snap, page='main', rows=[], targets=[], config='', prefs={}, editing=-1, rulesKey='';
  let awaiting=false;
  const locked = () => awaiting || ['authorizing','starting','ending'].includes(snap?.phase);
  const active = () => snap?.phase === 'active';
  const canControl = () => !snap?.smart && !!snap?.fans.length && snap.fans.every(safeFan) &&
    !['restore','unconfirmed'].includes(snap.issue) && (active() || snap.eligible === 'ok');
  const svgNS = 'http://www.w3.org/2000/svg';
  function shape(parent, tag, attrs) {
    const el=document.createElementNS(svgNS,tag);
    for (const [k,v] of Object.entries(attrs)) el.setAttribute(k,String(v));
    parent.append(el); return el;
  }
  function el(parent,tag,cls,text) {
    const node=document.createElement(tag);
    if (cls) node.className=cls;
    if (text !== undefined) node.textContent=text;
    parent.append(node); return node;
  }
  // A 264-degree sweep leaves room for the caption below the readout.
  function point(t, r=78) {
    const angle=(138 + 264*t)*Math.PI/180;
    return [95+r*Math.cos(angle), 90+r*Math.sin(angle)];
  }
  function arc(t) {
    return 'M'+point(0).join(' ')+' A78 78 0 '+(t>180/264?1:0)+' 1 '+point(t).join(' ');
  }
  function makeFan(f,i) {
    const many = snap.fans.length>1;
    const name = many ? '风扇 '+(i+1) : '风扇';
    const gauge=el(byId('gauges'),'div','dial');
    gauge.setAttribute('role','img');
    const svg=shape(gauge,'svg',{class:'face',viewBox:'0 0 190 166','aria-hidden':'true'});
    shape(svg,'path',{class:'track',d:arc(1)});
    const live=shape(svg,'path',{class:'live',d:arc(1),pathLength:100});
    let marks='';
    for(let k=0;k<=32;k++) {
      marks+='M'+point(k/32,66).join(' ')+'L'+point(k/32,k%4===0?60:63).join(' ');
    }
    shape(svg,'path',{class:'ticks',d:marks});
    const pointer=shape(svg,'circle',{class:'pointer',r:5.3});
    const value=el(gauge,'div','readout');
    const rpm=el(value,'strong');
    el(value,'small','','RPM');
    el(gauge,'span','caption',many ? name : '实时转速');
    el(gauge,'span','limit min','0');
    el(gauge,'span','limit max',f.max>0?f.max:'—');
    const row=el(byId('rows'),'div','adjust-row'+(many?' with-label':''));
    if (many) el(row,'span','row-title',i+1);
    const control=el(row,'div','range');
    const bar=el(control,'input');
    bar.type='range'; bar.step='1'; bar.min=f.min; bar.max=f.max;
    bar.setAttribute('aria-label',name+'目标转速');
    const bounds=el(control,'div','bounds');
    el(bounds,'span','',f.min); el(bounds,'span','',f.max);
    const num=el(row,'input','number');
    num.type='text'; num.inputMode='numeric'; num.maxLength=5;
    num.spellcheck=false; num.autocomplete='off';
    num.setAttribute('aria-label',name+'目标转速数值');
    num.title='输入 '+f.min+' 至 '+f.max+' RPM，或用方向键微调';
    const adjust = e => {
      const delta = {ArrowRight:1,ArrowLeft:-1,ArrowUp:1,ArrowDown:-1}[e.key];
      if (!delta || (e.target === num && ['ArrowLeft','ArrowRight'].includes(e.key))) return;
      e.preventDefault();
      const v=clamp(targets[i]+(e.shiftKey?10:50)*delta,f.min,f.max);
      num.value=v;
      setGoal(i,v);
    };
    bar.addEventListener('keydown',adjust);
    num.addEventListener('keydown',e=>{
      if(e.key==='Enter'){ e.preventDefault(); num.blur(); return; }
      adjust(e);
    });
    bar.addEventListener('input',()=>{
      const v=Number(bar.value);
      setGoal(i,v===f.max || v===f.min?v:clamp(Math.round(v/50)*50,f.min,f.max));
    });
    num.addEventListener('focus',()=>{ editing=i; num.select(); });
    num.addEventListener('input',()=>{
      const valid=/^\d{1,5}$/.test(num.value) && Number(num.value)>=f.min && Number(num.value)<=f.max;
      num.setAttribute('aria-invalid',String(!valid));
      if(valid) setGoal(i,Number(num.value)); else refreshButtons();
    });
    num.addEventListener('blur',()=>{
      editing=-1;
      if (num.getAttribute('aria-invalid')==='true') num.value=targets[i];
      num.removeAttribute('aria-invalid');
      refreshButtons();
    });
    return {gauge,name,live,pointer,rpm,bar,num};
  }
  function setGoal(index,rpm) {
    if(locked() || !canControl()) return;
    const source=snap.fans[index];
    const fraction=(rpm-source.min)/(source.max-source.min);
    targets[index]=rpm;
    if (prefs.linked) snap.fans.forEach((f,i)=>{
      if(i!==index) targets[i]=Math.round(f.min+fraction*(f.max-f.min));
    });
    renderFans();refreshButtons();
  }
  function refreshButtons() {
    const invalid=rows.some(r=>r.num.getAttribute('aria-invalid')==='true');
    if (active() && !snap.smart) {
      const dirty=snap.fans.some((f,i)=>f.target!==targets[i]);
      const synced=snap.fans.length>0 && snap.fans.every(f=>
        f.rpm>0 && f.target>0 && Math.abs(f.target-f.rpm)<=Math.max(120,.05*f.target));
      byId('phase').textContent=dirty?'手动调速 · 待应用':synced?'手动调速 · 已达目标':'手动调速 · 等待响应';
    }
    byId('apply').disabled = !canControl() || locked() || invalid;
    byId('apply').textContent = ({
      authorizing:'等待授权…', starting:'正在调节…', ending:'正在恢复…', active:'更新转速'
    })[snap.phase] || '应用转速';
    byId('apply').title=active()?'更新转速并重新计时':'需要本次调速的管理员授权';
    byId('automatic').disabled = !['active','armed','authorizing','starting'].includes(snap.phase);
    byId('automatic').textContent = ['starting','authorizing'].includes(snap.phase)?'取消':'恢复自动';
    byId('link').disabled = !canControl() || locked();
    byId('link').setAttribute('aria-pressed',String(prefs.linked));
    byId('linkIcon').setAttribute('href',prefs.linked?'#chain':'#separate');
    byId('linkText').textContent=prefs.linked?'已联动':'独立调节';
    byId('link').title=prefs.linked?'按各自范围的相同比例调节，点击取消联动':'点击联动所有风扇';
    const running=active() || snap.smart;
    byId('quit').title=running?'恢复自动并退出 (⌘Q)':'退出 KazeBar (⌘Q)';
    byId('quit').querySelector('span').textContent=running?'恢复并退出':'退出';
    byId('durationLabel').textContent=running && snap.remaining
      ? fmtTime(snap.remaining)+(snap.smart?' 后停用':' 后恢复')
      : (prefs.duration/60)+' 分钟后恢复';
  }
  function renderFans() {
    rows.forEach((r,i)=>{
      const f=snap.fans[i];
      r.rpm.textContent=f.rpm<0?'—':f.rpm;
      r.gauge.setAttribute('aria-label',r.name+(f.rpm<0?'暂无数据':('实测 '+f.rpm+' RPM')));
      const t=f.max>0 ? clamp(f.rpm/f.max,0,1) : 0;
      r.live.style.strokeDasharray=(100*t)+' 100';
      r.live.style.visibility=t>0?'visible':'hidden';
      const goal=snap.smart?f.target:targets[i];
      const p=point(clamp(goal/Math.max(1,f.max),0,1));
      r.pointer.setAttribute('cx',p[0]);r.pointer.setAttribute('cy',p[1]);
      const showTarget=safeFan(f) && goal>=f.min && (snap.smart?active():!byId('adjust').hidden);
      r.pointer.style.display=showTarget?'':'none';
      r.gauge.title='实测 '+r.rpm.textContent+' RPM'+(showTarget?' · 圆点为目标 '+goal+' RPM':'');
      if (!safeFan(f)) return;
      r.bar.value=targets[i];
      r.bar.style.setProperty('--percent',((targets[i]-f.min)/(f.max-f.min)*100)+'%');
      r.bar.setAttribute('aria-valuetext',targets[i]+' RPM');
      if(editing!==i) r.num.value=targets[i];
      r.bar.disabled=r.num.disabled=locked() || !canControl();
    });
  }
  function renderPrefs(){
    byId('visible').checked=prefs.visible;
    byId('showRPM').checked=prefs.showRPM;
    byId('showRPM').disabled=!prefs.visible;
    byId('rpmSetting').classList.toggle('disabled',!prefs.visible);
    byId('reopen').textContent=prefs.visible?'隐藏图标后，从“应用程序”或聚焦搜索重新打开 KazeBar。':'图标已隐藏。收起后，在聚焦搜索中输入 KazeBar 即可重新打开。';
    document.querySelectorAll('[data-seconds]').forEach(btn=>{
      btn.setAttribute('aria-pressed',String(Number(btn.dataset.seconds)===prefs.duration));
    });
  }
  function savePrefs() {
    renderPrefs(); refreshButtons(); send('preferences',prefs);
  }
  function showPage(next) {
    page=next;
    const main=page==='main';
    for (const id of ['main','settings','rulesPage']) byId(id).hidden=id!==page;
    byId('backBtn').hidden=byId('pageTitle').hidden=main;
    byId('options').hidden=byId('rulesBtn').hidden=document.querySelector('.brand').hidden=!main;
    byId('pageTitle').textContent=page==='rulesPage'?'智能调速':'设置';
    byId('duration').hidden=(!main && !snap?.smart) || !snap?.fans.length;
    byId('build').hidden=!byId('duration').hidden;
    if (!main) byId(page).scrollTop=0;
  }
  function renderRules(msg) {
    const rules=snap.rules || [];
    const editable=snap.phase==='auto' && !locked();
    byId('rulesBtn').dataset.enabled=String(!!snap.smart);
    byId('curveEnabled').checked=!!snap.curve;
    byId('curveEnabled').disabled=!editable;
    byId('addRule').disabled=!editable || rules.length>=12;
    byId('noRules').hidden=!!rules.length;
    const key=JSON.stringify(rules);
    if (key!==rulesKey) {
      rulesKey=key;
      const list=byId('ruleList');
      list.replaceChildren();
      for (const rule of rules) {
        const row=el(list,'li');
        el(row,'span','',rule.name).title=rule.name;
        const remove=el(row,'button','text-btn','移除');
        remove.setAttribute('aria-label','移除 '+rule.name);
        remove.addEventListener('click',()=>send('removeRule',{id:rule.id}));
      }
    }
    for (const button of byId('ruleList').querySelectorAll('button')) button.disabled=!editable;
    const canStart=editable && canControl() && snap.temp>0 && (snap.curve || rules.length);
    const arm=byId('arm');
    arm.disabled=snap.smart?snap.phase==='ending':!canStart;
    arm.textContent=snap.smart?'停用智能调速':'启用智能调速';
    const empty=snap.temp<=0?'需要可读取的温度传感器。':'在 macOS 授权后生效，本次启用 '+(prefs.duration/60)+' 分钟。';
    const status=snap.matched?snap.matched+' 正在运行 · 请求全速':
      snap.phase==='armed'?'等待升温或指定应用运行。':'正在按规则调节。';
    byId('ruleStatus').textContent=msg || (snap.smart?status:active()?'请先恢复自动，结束手动调速。':empty);
  }
  function render(state){
    const wasActive=active();
    const wasBusy=locked();
    snap=state;
    awaiting=false;
    prefs={visible:snap.visible,showRPM:snap.showRPM,linked:snap.linked,duration:snap.duration};
    const n=snap.fans.length;
    const layout=snap.fans.map(f=>f.min+':'+f.max).join('/');
    if(layout!==config || n!==rows.length) {
      editing=-1;
      config=layout;
      byId('gauges').replaceChildren(); byId('rows').replaceChildren();
      byId('gauges').className=n>2?'multi many':(n===2?'multi':'');
      rows=snap.fans.map(makeFan);
      targets=snap.fans.map(f=>clamp(Math.round((f.min+(f.max-f.min)*.4)/50)*50,f.min,f.max));
      if (prefs.linked && n>1 && safeFan(snap.fans[0])) {
        const a=snap.fans[0];
        const fraction=(targets[0]-a.min)/(a.max-a.min);
        for (let i=1;i<n;i++) {
          const f=snap.fans[i];targets[i]=Math.round(f.min+(f.max-f.min)*fraction);
        }
      }
    }
    if(active() && (!wasActive || wasBusy) && snap.fans.every(f=>f.target>=f.min && f.target<=f.max)) {
      targets=snap.fans.map(f=>f.target);
    }
    byId('monitor').hidden=!n;
    byId('empty').hidden=!!n;
    byId('build').textContent='KazeBar '+snap.version+' · '+(snap.arch==='arm64'?'Apple 芯片':'Intel');
    byId('duration').hidden=(page!=='main' && !snap.smart)||!n;
    byId('build').hidden=!byId('duration').hidden;
    const critical=['unconfirmed','restore'].includes(snap.issue);
    const issue = critical ? snap.issue :
      (snap.eligible!=='ok' && snap.phase==='auto'?snap.eligible:snap.issue);
    let msg=messages[issue] || '';
    const hasRange=snap.fans.every(safeFan);
    const showControl=(hasRange && !['readOnly','inUse','offline'].includes(snap.eligible)) || active() || locked();
    byId('adjust').hidden=snap.smart || !showControl;
    byId('apply').hidden=!!snap.smart;
    byId('actions').hidden=!snap.smart && ((!n && !active() && !locked()) || !showControl);
    byId('link').hidden=n<2;
    if (!n) {
      const key=snap.eligible;
      byId('emptyTitle').textContent=key==='fanless'?'未检测到内置风扇':key==='preparing'?'正在读取风扇':'暂时无法调速';
      byId('emptyText').textContent=messages[key] || '正在检测这台 Mac 的风扇配置。';
      byId('retry').hidden=key==='preparing';
      if (!critical) msg='';
    }
    const phaseLabels={active:snap.smart?'智能调速':'手动调速',armed:'智能待命 · 系统自动',
      authorizing:'等待系统授权',starting:'正在应用',ending:'正在恢复'};
    const idleLabel=critical?'待检查':snap.eligible==='inUse'?'其他程序控制':snap.eligible==='readOnly'?'仅监测':snap.eligible==='hot'?'温度保护':'系统自动';
    byId('phase').textContent=phaseLabels[snap.phase]||idleLabel;
    byId('mode').dataset.kind=critical?'error':locked()?'busy':active()?'manual':'idle';
    byId('degrees').textContent=snap.temp>0?snap.temp+' °C':['热状态正常','轻度热压力','热压力高','热压力严重'][snap.thermal] || '温度未知';
    if(snap.phase==='authorizing') msg='仅本次调速需要 macOS 管理员确认。不会保存密码。';
    byId('notice').hidden=!msg;
    byId('notice').className=critical?'danger':['expired','sleep','cancelled'].includes(issue)||snap.phase==='authorizing'?'info':'';
    byId('notice').querySelector('span').textContent=msg;
    document.body.classList.toggle('has-notice',!!msg);
    renderPrefs();renderFans();refreshButtons();renderRules(msg);
  }
  on('options',()=>showPage('settings'));
  on('rulesBtn',()=>showPage('rulesPage'));
  on('backBtn',()=>showPage('main'));
  on('duration',()=>showPage('settings'));
  on('addRule',()=>send('addRule'));
  byId('curveEnabled').addEventListener('change',e=>send('curve',{enabled:e.target.checked}));
  on('arm',()=>{
    if(snap.smart) send('automatic');
    else if(!locked()) {
      awaiting=true;
      byId('arm').disabled=true;
      send('arm');
    }
  });
  on('closeBtn',()=>send('hide'));
  on('quit',()=>send('quit'));
  on('retry',()=>send('retry'));
  on('link',()=>{
    prefs.linked=!prefs.linked;
    if(prefs.linked) setGoal(0,targets[0]);
    savePrefs();
  });
  for (const id of ['visible','showRPM']) byId(id).addEventListener('change',e=>{
    prefs[id]=e.target.checked; savePrefs();
  });
  document.querySelectorAll('[data-seconds]').forEach(btn=>btn.addEventListener('click',()=>{
    prefs.duration=Number(btn.dataset.seconds);savePrefs();
  }));
  on('automatic',()=>send('automatic'));
  on('apply',()=>{
    if(!canControl() || locked() || byId('apply').disabled) return;
    awaiting=true; refreshButtons();
    send('apply',{rpm:targets.slice(),seconds:prefs.duration});
  });
  document.addEventListener('keydown',e=>{
    if(e.key==='Escape') {e.preventDefault();if(page!=='main') showPage('main'); else send('hide');}
    if (e.metaKey && e.key===',') {e.preventDefault();showPage('settings');}
    if (e.metaKey && e.key.toLowerCase()==='q') {e.preventDefault();send('quit');}
  });
  document.addEventListener('contextmenu',e=>e.preventDefault());
  window.kazeRender=render;
  send('ready');
})();
