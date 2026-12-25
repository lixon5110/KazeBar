'use strict';
(() => {
  const byId = id => document.getElementById(id);
  const on = (id, fn) => byId(id).addEventListener('click', fn);
  // In WebKit, replacing the pressed button's text node during a blur or
  // sensor refresh can swallow the click between mousedown and mouseup.
  function caption(node,value) {
    if (node.textContent===value) return;
    if (node.childNodes.length===1 && node.firstChild.nodeType===Node.TEXT_NODE)
      node.firstChild.data=value;
    else node.textContent=value;
  }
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
    hot: '系统热压力已达危急级别，风扇交由 macOS 控制。',
    headroom: '可用转速余量不足 500 RPM，请等风扇降速后再试。',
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
    sensor: '缺少可靠的温度或转速读数，暂时只能监测。请重新检测。'
  };
  const clamp = (v,a,b) => Math.max(a, Math.min(b,v));
  const safeFan = f => Number.isInteger(f.min) && Number.isInteger(f.max) &&
    f.min > 0 && f.max > f.min && f.max <= 16383;
  const fmtTime = left => Math.floor(left / 60)+':'+String(left % 60).padStart(2,'0');
  let snap, page='main', rows=[], targets=[], floors=[], config='', prefs={}, editing=-1, rulesKey='';
  let awaiting=false,manualPreview=false,relativeDraft=false,individualFloors=[];
  const locked = () => awaiting || ['authorizing','starting','ending'].includes(snap?.phase);
  const active = () => snap?.phase === 'active';
  const managed = () => !!(snap?.smart || snap?.testing);
  const fullOnly = () => snap?.thermal===2 || snap?.temp>=(snap?.fullAt ?? 95);
  const hot = () => fullOnly() || snap?.temp>=(snap?.raiseAt ?? 85);
  const canChange = () => !snap?.testing && !!snap?.fans.length && snap.fans.every(safeFan) &&
    !['restore','unconfirmed'].includes(snap.issue) && Number.isInteger(snap.temp) && snap.temp>0 &&
    snap.temp<=(snap.maxTemp ?? 127) && Number.isInteger(snap.thermal) && snap.thermal>=0 && snap.thermal<3 &&
    snap.fans.every(f=>Number.isInteger(f.rpm) && f.rpm>=0 && f.rpm<=16383 &&
      Number.isInteger(f.target) && f.target>=0 && f.target<=16383) &&
    (snap.eligible==='ok' || (active() && snap.eligible==='inUse'));
  const canControl = () => (!managed() || manualPreview) && canChange();
  function mappedRPM(rpm,source,dest) {
    // The numerator is an exact integer for every valid fan range. Dividing
    // first can put a half-RPM tie just below the rounding threshold.
    return dest.min+Math.round((rpm-source.min)*(dest.max-dest.min)/(source.max-source.min));
  }
  function linkUp(values) {
    const ratios=snap.fans.map((f,i)=>(values[i]-f.min)/(f.max-f.min));
    const lead=ratios.indexOf(Math.max(...ratios));
    return snap.fans.map((f,i)=>Math.max(values[i],mappedRPM(values[lead],snap.fans[lead],f)));
  }
  function updateFloors() {
    const limited=hot() && canChange();
    individualFloors=snap.fans.map(f=>!limited?f.min:fullOnly()?f.max:
      clamp(Math.max(f.rpm,f.target),f.min,f.max));
    floors=limited && prefs.linked && snap.fans.length>1?linkUp(individualFloors):individualFloors;
  }
  // Already-applied targets may differ even when the panel reopens linked.
  // An arrow is a step from each target. Absolute edits share one ratio.
  function editFloors(relative) {
    return relative && active() && !managed()?individualFloors:floors;
  }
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
    const lower=el(bounds,'span','',f.min);
    el(bounds,'span','',f.max);
    const num=el(row,'input','number');
    num.type='text'; num.inputMode='numeric'; num.maxLength=5;
    num.spellcheck=false; num.autocomplete='off';
    num.setAttribute('aria-label',name+'目标转速数值');
    const adjust = e => {
      const delta = {ArrowRight:1,ArrowLeft:-1,ArrowUp:1,ArrowDown:-1}[e.key];
      if (!delta || (e.target === num && ['ArrowLeft','ArrowRight'].includes(e.key))) return;
      e.preventDefault();
      if (locked() || !canControl() || (delta<0 && targets[i]<=editFloors(true)[i])) return;
      setGoal(i,targets[i]+(e.shiftKey?10:50)*delta,true);
      num.value=targets[i];
    };
    bar.addEventListener('keydown',adjust);
    num.addEventListener('keydown',e=>{
      if(e.key==='Enter'){
        e.preventDefault();
        // Explicitly discard an invalid draft. A passive blur must never
        // reactivate Apply during the same mouse press.
        if (num.getAttribute('aria-invalid')==='true') {
          num.value=targets[i];num.removeAttribute('aria-invalid');
          refreshButtons();
        }
        num.blur();return;
      }
      adjust(e);
    });
    bar.addEventListener('input',()=>{
      const v=Number(bar.value);
      setGoal(i,v===f.max || v===floors[i]?v:clamp(Math.round(v/50)*50,floors[i],f.max));
    });
    num.addEventListener('focus',()=>{ editing=i; num.select(); });
    num.addEventListener('input',()=>{
      const valid=/^\d{1,5}$/.test(num.value) && Number(num.value)>=floors[i] && Number(num.value)<=f.max;
      num.setAttribute('aria-invalid',String(!valid));
      if(valid) setGoal(i,Number(num.value)); else refreshButtons();
    });
    num.addEventListener('blur',()=>{editing=-1;});
    return {gauge,name,live,pointer,rpm,bar,num,lower,row};
  }
  function setGoal(index,rpm,relative=false) {
    if(locked() || !canControl()) return;
    const source=snap.fans[index],low=editFloors(relative);
    const previous=targets[index];
    relativeDraft=relative;
    targets[index]=clamp(rpm,low[index],source.max);
    rows[index].num.removeAttribute('aria-invalid');
    if (prefs.linked) snap.fans.forEach((f,i)=>{
      if (i===index) return;
      // Scale the requested step before clamping. A peer at its limit
      // must neither magnify the step nor prevent another fan moving.
      let value=mappedRPM(relative?rpm:targets[index],source,f);
      if (relative) {
        if (rpm<previous && targets[i]<=low[i]) return;
        const step=value-mappedRPM(previous,source,f);
        value=targets[i]+(step || Math.sign(rpm-previous));
      }
      targets[i]=clamp(value,low[i],f.max);
      rows[i].num.removeAttribute('aria-invalid');
    });
    renderFans();refreshButtons();
  }
  function refreshButtons() {
    const invalid=rows.some(r=>r.num.getAttribute('aria-invalid')==='true');
    const dirty=snap.fans.some((f,i)=>f.target!==targets[i]);
    if (active() && !managed()) {
      const synced=snap.fans.length>0 && snap.fans.every(f=>
        f.rpm>0 && f.target>0 && Math.abs(f.target-f.rpm)<=Math.max(120,.05*f.target));
      byId('phase').textContent=dirty?'手动调速 · 待应用':synced?'手动调速 · 已达目标':'手动调速 · 等待响应';
    }
    const raising=hot() && canControl() && !locked();
    const maximum=raising && snap.fans.every((f,i)=>targets[i]===f.max);
    const applied=raising && active() && !managed() && !dirty;
    byId('apply').disabled = !canControl() || locked() || invalid || applied;
    caption(byId('apply'),invalid?'请检查转速':applied?(maximum?'已设全速':'已应用'):maximum?'全速散热':raising?'应用提速':manualPreview?'应用手动转速':({
      authorizing:'等待授权…', starting:'正在调节…', ending:'正在恢复…', active:'更新转速'
    })[snap.phase] || '应用转速');
    byId('apply').title=invalid?'修改红框里的数值，或在输入框按回车还原':active() || snap.phase==='armed'?'保留原定恢复时间':'需要本次调速的管理员授权';
    byId('manualBtn').disabled=locked() || !canChange();
    byId('resume').disabled=locked() || !canChange();
    byId('automatic').disabled = !['active','armed','authorizing','starting'].includes(snap.phase);
    caption(byId('automatic'),['starting','authorizing'].includes(snap.phase)?'取消':'恢复自动');
    byId('link').disabled = !canControl() || locked() || invalid;
    byId('link').setAttribute('aria-pressed',String(prefs.linked));
    const link=prefs.linked?'#chain':'#separate';
    if (byId('linkIcon').getAttribute('href')!==link) byId('linkIcon').setAttribute('href',link);
    caption(byId('linkText'),prefs.linked?'已联动':'独立调节');
    byId('link').title=prefs.linked?'按各自范围的相同比例调节，点击取消联动':'按较高的转速比例联动，点击应用后更新转速';
    const running=active() || managed();
    byId('quit').title=running?'恢复自动并退出 (⌘Q)':'退出 KazeBar (⌘Q)';
    caption(byId('quit').querySelector('span'),running?'恢复并退出':'退出');
    caption(byId('durationLabel'),running && snap.remaining
      ? fmtTime(snap.remaining)+(snap.boostLeft && snap.sessionLeft>snap.boostLeft?' 后返回':snap.smart && snap.preset!=='maximum'?' 后停用':' 后恢复')
      : (prefs.duration/60)+' 分钟后恢复');
  }
  function renderFans() {
    rows.forEach((r,i)=>{
      const f=snap.fans[i];
      r.rpm.textContent=f.rpm<0?'—':f.rpm;
      r.gauge.setAttribute('aria-label',r.name+(f.rpm<0?'暂无数据':('实测 '+f.rpm+' RPM')));
      const t=f.max>0 ? clamp(f.rpm/f.max,0,1) : 0;
      r.live.style.strokeDasharray=(100*t)+' 100';
      r.live.style.visibility=t>0?'visible':'hidden';
      const goal=managed() && !manualPreview ? f.target : targets[i];
      const p=point(clamp(goal/Math.max(1,f.max),0,1));
      r.pointer.setAttribute('cx',p[0]);r.pointer.setAttribute('cy',p[1]);
      const showTarget=safeFan(f) && goal>=f.min && (managed() && !manualPreview?active():!byId('adjust').hidden);
      r.pointer.style.display=showTarget?'':'none';
      r.gauge.title='实测 '+r.rpm.textContent+' RPM'+(showTarget?' · 圆点为目标 '+goal+' RPM':'');
      if (!safeFan(f)) {
        r.bar.disabled=r.num.disabled=true;
        r.num.value='';
        return;
      }
      const low=Math.min(editFloors(relativeDraft)[i],targets[i]),fixed=low===f.max;
      r.row.classList.toggle('fixed',fixed);
      r.lower.textContent=fixed?'全速':low;
      r.num.title=fixed?'当前仅可全速散热':'输入 '+floors[i]+' 至 '+f.max+' RPM，或用方向键微调';
      r.bar.min=fixed?f.min:low;
      r.bar.value=targets[i];
      r.bar.style.setProperty('--percent',(fixed?100:(targets[i]-low)/(f.max-low)*100)+'%');
      r.bar.setAttribute('aria-valuetext',targets[i]+' RPM');
      if (fixed || !canControl() || locked()) r.num.removeAttribute('aria-invalid');
      if (editing!==i && r.num.getAttribute('aria-invalid')!=='true') r.num.value=targets[i];
      r.bar.disabled=r.num.disabled=fixed || locked() || !canControl();
    });
  }
  // @controls
  // @curve
  // @history
  // @settings
  // @preview
  function render(state){
    const wasActive=active(),wasManaged=managed(),wasBoost=!!snap?.boostLeft;
    const wasBusy=locked(),serial=snap?.serial,wasHot=hot() && canChange();
    const newGoal=wasActive && !wasManaged && state.fans.some((f,i)=>f.target!==snap.fans[i]?.target);
    snap=state;
    if (!snap.smart || wasBoost!==!!snap.boostLeft || snap.serial!==serial || !['active','armed'].includes(snap.phase)) manualPreview=false;
    awaiting=false;
    prefs={visible:snap.visible,showRPM:snap.showRPM,showTemp:!!snap.showTemp,showIcon:snap.showIcon!==false,
      linked:snap.linked,duration:snap.duration,turbo:snap.turbo || 180};
    if (state.history) historyData=state.history;
    if (state.events) eventData=state.events;
    const n=snap.fans.length;
    const layout=snap.fans.map(f=>f.min+':'+f.max).join('/');
    const newLayout=layout!==config || n!==rows.length;
    if(newLayout) {
      editing=-1;
      config=layout;
      byId('gauges').replaceChildren(); byId('rows').replaceChildren();
      byId('gauges').className=n>2?'multi many':(n===2?'multi':'');
      rows=snap.fans.map(makeFan);
      targets=snap.fans.map(f=>clamp(Math.round((f.min+(f.max-f.min)*.4)/50)*50,f.min,f.max));
      if (prefs.linked && n>1 && snap.fans.every(safeFan)) {
        targets=snap.fans.map(f=>mappedRPM(targets[0],snap.fans[0],f));
      }
    }
    // A boost can expire or the guard can escalate an old manual target
    // without a new serial. A stale draft must not undo that change.
    if(active() && !managed() && (newLayout || !wasActive || wasManaged || wasBusy || newGoal || serial!==snap.serial) &&
       snap.fans.every(f=>f.target>=f.min && f.target<=f.max)) {
      if (editing>=0) rows[editing]?.num.blur();
      rows.forEach(r=>r.num.removeAttribute('aria-invalid'));
      relativeDraft=true;
      targets=snap.fans.map(f=>f.target);
    }
    if (!active() || managed()) relativeDraft=false;
    updateFloors();
    // Only prepare a draft. Receiving telemetry never requests a fan write.
    if (hot() && canChange()) {
      const suggestFull=snap.phase==='auto' && (newLayout || !wasHot || wasActive || wasManaged);
      // RPM can briefly overshoot a confirmed target. Only constrain new
      // edits. A telemetry refresh alone must not create an unsaved change.
      const preserve=active() && !managed() && !fullOnly();
      const low=editFloors(relativeDraft);
      targets=snap.fans.map((f,i)=>suggestFull?f.max:
        preserve && targets[i]===f.target?f.target:clamp(targets[i],low[i],f.max));
      if (editing>=0) {
        const num=rows[editing].num;
        if (suggestFull || low[editing]===snap.fans[editing].max) {
          num.value=targets[editing];num.removeAttribute('aria-invalid');num.blur();
        } else if (Number(num.value)<low[editing]) num.setAttribute('aria-invalid','true');
      }
    }
    byId('monitor').hidden=!n;
    byId('empty').hidden=!!n;
    byId('build').textContent='KazeBar '+snap.version+' · '+(snap.arch==='arm64'?'Apple 芯片':'Intel');
    footer();
    const critical=['unconfirmed','restore'].includes(snap.issue);
    const issue = critical ? snap.issue :
      (snap.eligible!=='ok' && snap.phase==='auto'?snap.eligible:snap.issue);
    let msg=messages[issue] || '';
    const hasRange=snap.fans.every(safeFan);
    const showControl=(hasRange && !['readOnly','inUse','offline','sensor'].includes(snap.eligible)) || active() || locked();
    byId('adjust').hidden=(managed() && !manualPreview) || !showControl;
    byId('apply').hidden=managed() && !manualPreview;
    byId('manualBtn').hidden=!n || !showControl || !snap.smart || !!snap.testing || manualPreview || (!active() && snap.phase!=='armed');
    byId('manualCancel').hidden=!manualPreview;
    byId('actions').hidden=!managed() && ((!n && !active() && !locked()) || !showControl);
    byId('link').hidden=n<2;
    if (!n) {
      const key=snap.eligible;
      byId('emptyTitle').textContent=key==='fanless'?'未检测到内置风扇':key==='preparing'?'正在读取风扇':'暂时无法调速';
      byId('emptyText').textContent=messages[key] || '正在检测这台 Mac 的风扇配置。';
      byId('retry').hidden=key==='preparing';
      if (!critical) msg='';
    }
    const phaseLabels={active:snap.testing?'风扇自检':snap.smart?modeTitle():'手动调速',armed:'智能待命 · 系统自动',
      authorizing:'等待系统授权',starting:'正在应用',ending:'正在恢复'};
    const idleLabel=critical?'待检查':snap.eligible==='inUse'?'其他程序控制':['readOnly','sensor'].includes(snap.eligible)?'仅监测':snap.eligible==='hot'?'热压力危急':hot() && canChange()?'系统自动 · 可提速':'系统自动';
    byId('phase').textContent=phaseLabels[snap.phase]||idleLabel;
    byId('mode').dataset.kind=critical?'error':locked()?'busy':active()?'manual':'idle';
    byId('degrees').textContent=snap.temp>0?snap.temp+' °C':['热状态正常','轻度热压力','热压力高','热压力严重'][snap.thermal] || '温度未知';
    if(snap.phase==='authorizing') msg='仅本次调速需要 macOS 管理员确认。不会保存密码。';
    if (issue==='hot' && snap.thermal!==3 && snap.eligible!=='hot')
      msg=snap.probeIssue==='hot'?'自检需低于 65 °C 且热状态正常。':'上次调速因系统热压力危急而结束。';
    if (!msg && active() && snap.thermal===3) msg='热压力危急，正在尝试交还系统控制。';
    if (!msg && snap.alert) msg=snap.alert;
    const hint=!msg && hot() && canControl() && !locked();
    if (hint) {
      const atMax=snap.fans.every(f=>f.target>=f.max);
      const linkedMax=prefs.linked && n>1 && snap.fans.some(f=>Math.max(f.rpm,f.target)>=f.max);
      if (atMax && active()) msg='已设为全速，可随时恢复自动。';
      else if (atMax) msg='系统目标已达上限，可保持自动或限时全速。';
      else if (fullOnly()) msg='当前仅可全速散热或交还系统。';
      else if (linkedMax) msg='联动已达上限，可取消联动单独提速。';
      else msg='高温时只可提速，可拖动调节或直接全速。';
    }
    byId('rescan').hidden=!n || critical || !checkIdle() ||
      !['readOnly','offline','sensor','inUse'].includes(issue);
    byId('notice').hidden=!msg;
    byId('notice').className=critical?'danger':hint || ['expired','sleep','cancelled'].includes(issue)||snap.phase==='authorizing'?'info':'';
    byId('notice').querySelector('span').textContent=msg;
    document.body.classList.toggle('has-notice',!!msg);
    renderPrefs();renderFans();refreshButtons();renderRules(msg);renderModes();renderTest();
    renderSettings();
    if (page==='historyPage' && state.history) plotHistory();
    if (page==='eventsPage' && state.events) renderEvents();
    if (page==='curvePage') syncEditor();
  }
  on('manualBtn',()=>{
    if (locked() || !canChange()) return;
    manualPreview=true;
    targets=snap.fans.map(f=>clamp(Math.max(f.target,f.rpm),f.min,f.max));
    if (prefs.linked) targets=linkUp(targets);
    render(snap);
  });
  on('manualCancel',()=>{manualPreview=false;render(snap);});
  on('resume',()=>{if(!locked() && snap.boostLeft) {awaiting=true;refreshButtons();send('resume');}});
  on('options',()=>showPage('settings'));
  on('rulesBtn',()=>showPage('rulesPage'));
  on('backBtn',backPage);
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
  on('rescan',()=>send('retry'));
  on('link',()=>{
    prefs.linked=!prefs.linked;
    relativeDraft=false;
    updateFloors();
    if (editing>=0) rows[editing].num.blur();
    if (prefs.linked) targets=linkUp(targets.map((v,i)=>Math.max(v,floors[i])));
    renderFans();
    savePrefs();
  });
  for (const id of ['visible','showRPM','showTemp','showIcon']) byId(id).addEventListener('change',e=>{
    prefs[id]=e.target.checked;
    if (!prefs.showIcon && !prefs.showRPM && !prefs.showTemp) prefs.showIcon=true;
    savePrefs();
  });
  document.querySelectorAll('[data-seconds]').forEach(btn=>btn.addEventListener('click',()=>{
    prefs.duration=Number(btn.dataset.seconds);savePrefs();
  }));
  on('automatic',()=>send('automatic'));
  // WebKit can dispatch click after a disabled button gained focus and
  // became enabled between pointerdown and pointerup. Commit only the same
  // valid proposal the user pressed, never a replacement from a new sample.
  const apply=byId('apply');
  let pressed=null,spaceKey=null;
  function proposal() {
    if (page!=='main' || !canControl() || locked() || apply.hidden || apply.disabled ||
        rows.some((r,i)=>r.num.getAttribute('aria-invalid')==='true' ||
          !/^\d{1,5}$/.test(r.num.value) || Number(r.num.value)!==targets[i])) return null;
    return JSON.stringify([snap.serial,snap.phase,snap.preset,!!snap.boostLeft,prefs.duration,targets]);
  }
  apply.addEventListener('pointerdown',()=>{ pressed=proposal(); });
  apply.addEventListener('pointercancel',()=>{ pressed=null; });
  apply.addEventListener('keydown',e=>{
    if (e.key!==' ' && e.key!=='Enter') return;
    if (e.repeat) { e.preventDefault();return; }
    if (e.key===' ') spaceKey=proposal();
  });
  apply.addEventListener('keyup',e=>{
    if (e.key!==' ') return;
    if (!spaceKey || spaceKey!==proposal()) e.preventDefault();
    spaceKey=null;
  });
  apply.addEventListener('blur',()=>{ spaceKey=null; });
  on('apply',e=>{
    const current=proposal(),start=pressed;
    pressed=null;
    if (!current || (e.detail>0 && current!==start)) return;
    awaiting=true; refreshButtons();
    send('apply',{rpm:targets.slice(),seconds:prefs.duration});
  });
  document.addEventListener('keydown',e=>{
    if(e.key==='Escape') {e.preventDefault();if(page!=='main') backPage(); else if(manualPreview) {manualPreview=false;render(snap);} else send('hide');}
    if (e.metaKey && e.key===',') {e.preventDefault();showPage('settings');}
    if (e.metaKey && e.key.toLowerCase()==='q') {e.preventDefault();send('quit');}
  });
  document.addEventListener('contextmenu',e=>e.preventDefault());
  window.kazeRender=render;
  send('ready');
})();
