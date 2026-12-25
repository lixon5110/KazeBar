  const profileLabels={system:'系统自动',eco:'节能',balanced:'均衡',performance:'性能',maximum:'全速'};
  const pageNames={settings:'设置',rulesPage:'智能调速',curvePage:'温度曲线',historyPage:'历史记录',testPage:'风扇自检',
    profilesPage:'散热方案',quietPage:'夜间与共振',advancedPage:'快捷操作',eventsPage:'散热事件',previewPage:'曲线模拟'};
  const checkIdle=()=>snap.phase==='auto' && !locked();
  const loadLabel=value=>Number.isFinite(value) && value>=0?value+'%':'—';
  const loads=()=> 'CPU '+loadLabel(snap.cpu)+'　GPU '+loadLabel(snap.gpu);
  const turbo=()=>snap.preset==='maximum';
  function footer(){
    byId('duration').hidden=(page!=='main' && !managed()) || !snap?.fans.length;
    byId('build').hidden=!byId('duration').hidden;
  }
  function showPage(next) {
    const previous=page;
    page=next;
    const main=page==='main';
    for (const id of ['main',...Object.keys(pageNames)]) byId(id).hidden=id!==page;
    byId('backBtn').hidden=byId('pageTitle').hidden=main;
    for (const id of ['historyBtn','rulesBtn','options']) byId(id).hidden=!main;
    document.querySelector('.brand').hidden=!main;
    byId('pageTitle').textContent=pageNames[next] || '';
    footer();
    if (!main) (byId(page).querySelector('.scroll') || byId(page)).scrollTop=0;
    const historic=name=>name==='historyPage'||name==='eventsPage';
    if (historic(previous) && !historic(page)) send('history',{shown:false});
    if (page==='historyPage') {
      if (!historic(previous)) {
        historyData=[];eventData=[];historyIndex=null;shownEvent=null;
        send('history',{shown:true});
      }
      plotHistory();
    }
    if (page==='eventsPage') renderEvents();
    if (page==='curvePage') {
      if (previous!=='previewPage') startEditor();
      else syncEditor();
    }
    if (page==='quietPage') initQuiet();
    if (page==='profilesPage') { clearConfirm();renderProfiles(); }
    if (page==='advancedPage') renderSettings();
    if (page==='testPage') renderTest();
  }
  function backPage(){
    showPage(({curvePage:'rulesPage',testPage:'settings',previewPage:'curvePage',eventsPage:'historyPage',
      quietPage:'rulesPage',advancedPage:'settings',profilesPage:profileOrigin})[page] || 'main');
  }
  function renderPrefs(){
    byId('visible').checked=prefs.visible;
    for (const key of ['showIcon','showRPM','showTemp']) {
      byId(key).checked=prefs[key];
      byId(key).disabled=!prefs.visible;
    }
    byId('rpmSetting').classList.toggle('disabled',!prefs.visible);
    byId('reopen').textContent=prefs.visible?'隐藏后可从“应用程序”或聚焦搜索重新打开。':'菜单栏已隐藏。在聚焦搜索中输入 KazeBar 即可重新打开。';
    byId('login').checked=['on','pending'].includes(snap.login);
    byId('loginApproval').hidden=snap.login!=='pending';
    byId('loginHint').hidden=!snap.loginHint;
    byId('loginHint').textContent=snap.loginHint || '';
    for (const key of ['seconds','turbo']) document.querySelectorAll('[data-'+key+']').forEach(btn=>{
      btn.setAttribute('aria-pressed',String(Number(btn.dataset[key])===(key==='seconds'?prefs.duration:prefs.turbo)));
    });
    const fast=document.querySelector('[data-preset="maximum"]');
    caption(fast,'极速 '+prefs.turbo/60+'分');
    fast.title='全速运行 '+prefs.turbo/60+' 分钟。原授权尚未到期时返回之前的方案。';
  }
  function savePrefs() {
    renderPrefs(); refreshButtons(); send('preferences',prefs);
  }
  function modeTitle(){
    if (turbo()) return '极速散热';
    if (snap.trigger==='cooldown') return '延时散热';
    if (['load','rise'].includes(snap.trigger)) return '智能预冷';
    return (profileLabels[snap.effective] || '智能')+'调速';
  }
  function policyStatus(){
    if (active() && hot() && snap.boostLeft && snap.sessionLeft>snap.boostLeft && snap.resumeManual)
      return '极速结束时若仍处于高温，将维持全速。';
    if (active() && hot() && !turbo() && snap.percent===100)
      return '正在按每只风扇的最高转速散热。';
    if (snap.boostLeft && snap.sessionLeft>snap.boostLeft)
      return '到时回到'+(snap.resumeManual?'手动转速':'原智能方案')+'。';
    if (turbo()) return '每只风扇按各自的最高转速运行，到时交还系统。';
    if (snap.trigger==='night') return '夜间时段，按节能曲线运行。';
    if (snap.trigger==='cooldown') return '规则已结束，继续散热最多 '+snap.coolLeft+' 秒。';
    if (snap.trigger==='load') return '检测到较高负载，已提前提高转速。';
    if (snap.trigger==='rise') return '10 秒内升温至少 10 °C，已提前提高转速。';
    if (snap.matched) return snap.matched+' · '+(profileLabels[snap.effective] || '全速')+'规则生效';
    if (snap.trigger==='power') return snap.source===1?'电池供电，按节能曲线运行。':'已接电源，按性能曲线运行。';
    if (snap.phase==='armed') return '等待升温或指定应用运行。';
    return '正在按温度曲线调节。';
  }
  function renderModes(){
    const available=!locked() && canChange();
    for (const btn of document.querySelectorAll('[data-preset]')){
      const key=btn.dataset.preset;
      const current=snap.phase==='auto' && !['unconfirmed','restore'].includes(snap.issue) &&
        !['inUse','readOnly','offline','sensor'].includes(snap.eligible)?'system':snap.preset;
      btn.setAttribute('aria-pressed',String(key===current));
      btn.disabled=key==='system'?byId('automatic').disabled:!available || (key==='maximum' && turbo());
    }
    byId('autoDetail').hidden=!managed() || manualPreview;
    byId('resume').hidden=!snap.boostLeft || manualPreview;
    if (!managed()) return;
    byId('detailHeading').textContent=snap.testing?'自检中':(active()?'目标转速':'系统控制');
    const values=snap.fans.map(f=>f.target>0?f.target:'—');
    const detail=active() ? values.join(' / ')+' RPM' : loads();
    byId('detailTarget').textContent=detail;
    byId('detailTarget').title=detail;
    byId('detailText').textContent=snap.testing?'正在核对实测转速。在设置中打开“风扇自检”可查看详情。':
      snap.phase==='authorizing'?'授权后开始本次调速。':snap.phase==='ending'?'正在确认系统已接管风扇。':policyStatus();
  }
  function renderRules(msg) {
    const rules=snap.rules || [],editable=checkIdle();
    byId('rulesBtn').dataset.enabled=String(!!snap.smart);
    byId('curveEnabled').checked=!!snap.curve;
    byId('predict').checked=!!snap.predict;
    byId('powerAware').checked=!!snap.powerAware;
    byId('cooldown').value=String(snap.cooldown || 0);
    for (const key of ['curveEnabled','predict','powerAware','cooldown']) byId(key).disabled=!editable;
    byId('curveBtn').childNodes[0].nodeValue=editable?'编辑曲线':'查看曲线';
    const nodes=snap.nodes || defaultNodes;
    byId('curveSummary').textContent=snap.curve?
      nodes[0][0]+' °C 起调，'+nodes[3][0]+' °C 全速。降到 '+(nodes[0][0]-4)+' °C 后交还系统。':
      '可用应用规则、夜间模式或电源联动调速。';
    byId('loadInfo').textContent=loads()+'　负载或温度骤升时提前散热。';
    byId('powerInfo').textContent='接电用性能，电池用节能。'+(['未检测到电池','使用电池','已接电源'][snap.source] || '');
    byId('addRule').disabled=!editable || rules.length>=12;
    byId('noRules').hidden=!!rules.length;
    byId('busyHelp').hidden=!rules.some(r=>r.when==='busy');
    const key=JSON.stringify(rules);
    if (key!==rulesKey) {
      rulesKey=key;
      const list=byId('ruleList');
      list.replaceChildren();
      for (const rule of rules) {
        const row=el(list,'li');
        el(row,'span','',rule.name).title=rule.name;
        const conditions=el(row,'select','condition');
        conditions.setAttribute('aria-label',rule.name+' 的触发条件');
        for (const [value,title] of Object.entries({running:'运行时',front:'仅前台',busy:'高负载'}))
          el(conditions,'option','',title).value=value;
        conditions.value=rule.when || 'running';
        conditions.addEventListener('change',()=>send('condition',{id:rule.id,when:conditions.value}));
        const modes=el(row,'select','ruleMode');
        modes.setAttribute('aria-label',rule.name+' 的散热模式');
        for (const mode of ['maximum','performance','balanced','system']) el(modes,'option','',profileLabels[mode]).value=mode;
        modes.value=rule.mode || 'maximum';
        modes.addEventListener('change',()=>send('ruleMode',{id:rule.id,mode:modes.value}));
        const remove=el(row,'button','text-btn','移除');
        remove.setAttribute('aria-label','移除 '+rule.name);
        remove.addEventListener('click',()=>send('removeRule',{id:rule.id}));
      }
    }
    for (const element of byId('ruleList').querySelectorAll('button,select')) element.disabled=!editable;
    const start=!locked() && canChange() && (snap.curve || snap.night || rules.length || (snap.powerAware && snap.source));
    const arm=byId('arm');
    arm.disabled=snap.smart?snap.phase==='ending':!start;
    caption(arm,snap.smart?(turbo()?'停止极速散热':'停用智能调速'):'启用智能调速');
    const empty=snap.temp<=0?'需要可读取的温度传感器。':!start?'请启用曲线、夜间模式或添加可用规则。':
      '管理员授权后启用 '+(prefs.duration/60)+' 分钟，到时交还系统。';
    byId('ruleStatus').textContent=msg || (snap.smart?policyStatus():snap.testing?'自检结束后可启用。':
      active() && start?'可直接切换到智能调速，保留原定恢复时间。':empty);
  }
  function renderTest(){
    const run=!!snap.testing;
    const rows=snap.results || [],done=rows.length && !run;
    byId('copyProbe').hidden=!done;
    byId('machine').textContent=snap.machine ? snap.machine+' · 报告含机型标识，不含设备序列号。' : '';
    const table=byId('testRows');
    table.replaceChildren();
    const cell=(tr,value)=>el(tr,'td','',Number.isFinite(value) && value>=0?value:'—');
    (rows.length?rows:snap.fans).forEach((f,i)=>{
      const row=el(table,'tr');
      const label=el(row,'th','',i+1);
      if (f.passed) {
        label.textContent+=' ✓';
        label.className='passed';
        label.setAttribute('aria-label','风扇 '+(i+1)+' 响应通过');
      }
      cell(row,rows.length?f.before:f.rpm);cell(row,f.goal);cell(row,f.measured);
      const delta=f.measured>=0?f.measured-f.goal:null;
      el(row,'td','',delta===null?'—':(delta>0?'+':'')+delta);
    });
    const issue=snap.probeIssue || 'ok';
    const critical=['restore','unconfirmed'].includes(snap.issue);
    const success=done && !critical && rows.every(r=>r.passed) && snap.restored && issue==='ok';
    byId('testTitle').textContent=run?({authorizing:'等待授权',starting:'正在提速',ending:'正在恢复'}[snap.phase] || '正在检查响应'):
      critical && issue==='ok'?'恢复状态待确认':
      success?(checkIdle()?'自检通过':'上次自检通过'):done?(['sleep','cancelled'].includes(issue)?'自检中止':'自检未通过'):'准备自检';
    byId('testTime').textContent=run && snap.remaining?'剩余 '+snap.remaining+' 秒':'RPM';
    const tooHot=snap.temp>=65 || snap.thermal!==0;
    const probeMessage=issue==='hot'?'自检需低于 65 °C 且热状态正常。':messages[issue];
    const available=canControl() && checkIdle() && snap.temp>0 && !tooHot && snap.fans.every(f=>
      f.max-Math.max(f.min,f.rpm,f.target)>=500);
    let status='系统自动调速 · 响应检查最长 15 秒';
    if (run) status=snap.phase==='ending'?'正在核对自动调速状态。':'完成后将自动交还系统。可随时取消。';
    else if (critical) status=messages[snap.issue];
    else if (!checkIdle()) status='请先结束当前调速。';
    else if (done) status=snap.restored?'已确认恢复系统调速。':'无法确认恢复，请检查风扇并重新启动 Mac。';
    else if (probeMessage) status=probeMessage;
    else if (!available) status=messages[snap.eligible] || messages[snap.issue] ||
      (tooHot?'请等温度降至 65 °C 以下且热状态正常。':snap.temp<=0?'无法读取温度。':messages.headroom);
    byId('testStatus').textContent=status;
    byId('testStatus').className=success && checkIdle()?'passed':critical || (done && !snap.restored)?'failed':'';
    byId('testHint').textContent=done && issue!=='ok'?(probeMessage || '响应检查未完成。'):
      '请在热状态正常、温度低于 65 °C 时运行。需要本次管理员授权。';
    const btn=byId('startTest');
    caption(btn,run?'取消自检并恢复自动':done?'重新自检':'开始自检');
    btn.disabled=run?snap.phase==='ending':!available;
  }
  let copyTimer;
  window.kazeCopied=success=>{
    const button=byId('copyProbe');
    caption(button,success?'已复制':'复制失败');
    clearTimeout(copyTimer);
    copyTimer=setTimeout(()=>caption(button,'复制结果'),1800);
  };
  on('copyProbe',()=>send('copyProbe'));
  on('testBtn',()=>showPage('testPage'));
  on('curveBtn',()=>showPage('curvePage'));
  on('historyBtn',()=>showPage('historyPage'));
  on('loginApproval',()=>send('login',{enabled:true}));
  byId('login').addEventListener('change',e=>send('login',{enabled:e.target.checked}));
  for (const key of ['cooldown','predict','powerAware']) byId(key).addEventListener('change',()=>send('policy',{
    cooldown:Number(byId('cooldown').value),predict:byId('predict').checked,powerAware:byId('powerAware').checked
  }));
  document.querySelectorAll('[data-turbo]').forEach(btn=>btn.addEventListener('click',()=>{
    prefs.turbo=Number(btn.dataset.turbo);savePrefs();
  }));
  document.querySelectorAll('[data-preset]').forEach(btn=>btn.addEventListener('click',()=>{
    const mode=btn.dataset.preset;
    if (mode==='system') {send('automatic');return;}
    if (locked() || !canChange() || (mode==='maximum' && turbo())) return;
    awaiting=true;refreshButtons();renderModes();send('preset',{mode});
  }));
  on('startTest',()=>{
    if (snap.testing) {send('automatic');return;}
    if(!checkIdle()) return;
    awaiting=true; byId('startTest').disabled=true; send('probe');
  });
