  const profileLabels={system:txt.system,eco:txt.eco,balanced:txt.balanced,performance:txt.performance,maximum:txt.full};
  const pageNames={settings:txt.settings,rulesPage:txt.smart,curvePage:txt.curvePage,historyPage:txt.history,testPage:txt.test,
    profilesPage:txt.profilesPage,quietPage:txt.quietPage,advancedPage:txt.advancedPage,eventsPage:txt.events,previewPage:txt.previewPage};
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
    byId('reopen').textContent=prefs.visible?txt.reopen:txt.hidden;
    byId('login').checked=['on','pending'].includes(snap.login);
    byId('loginApproval').hidden=snap.login!=='pending';
    byId('loginHint').hidden=!snap.loginHint;
    byId('loginHint').textContent=snap.loginHint || '';
    for (const key of ['seconds','turbo']) document.querySelectorAll('[data-'+key+']').forEach(btn=>{
      btn.setAttribute('aria-pressed',String(Number(btn.dataset[key])===(key==='seconds'?prefs.duration:prefs.turbo)));
    });
    const fast=document.querySelector('[data-preset="maximum"]');
    caption(fast,fmt(txt.boostLabel,prefs.turbo/60));
    fast.title=fmt(txt.boostDescription,prefs.turbo/60);
  }
  function savePrefs() {
    renderPrefs(); refreshButtons(); send('preferences',prefs);
  }
  function modeTitle(){
    if (turbo()) return txt.boostMode;
    if (snap.trigger==='cooldown') return txt.cooldown;
    if (['load','rise'].includes(snap.trigger)) return txt.preCool;
    return fmt(txt.modeTitle,profileLabels[snap.effective] || txt.smartShort);
  }
  function policyStatus(){
    if (active() && hot() && snap.boostLeft && snap.sessionLeft>snap.boostLeft && snap.resumeManual)
      return txt.hotAfterBoost;
    if (active() && hot() && !turbo() && snap.percent===100)
      return txt.allMax;
    if (snap.boostLeft && snap.sessionLeft>snap.boostLeft)
      return snap.resumeManual?txt.returnManual:txt.returnSmart;
    if (turbo()) return txt.boostToSystem;
    if (snap.trigger==='night') return txt.nightActive;
    if (snap.trigger==='cooldown') return fmt(txt.cooldownRemaining,snap.coolLeft);
    if (snap.trigger==='load') return txt.loadActive;
    if (snap.trigger==='rise') return txt.riseActive;
    if (snap.matched) return fmt(txt.matchedApp,snap.matched,profileLabels[snap.effective] || txt.full);
    if (snap.trigger==='power') return snap.source===1?txt.onBattery:txt.pluggedIn;
    if (snap.phase==='armed') return txt.waiting;
    return txt.curveActive;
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
    byId('detailHeading').textContent=snap.testing?txt.testing:(active()?txt.targetSpeed:txt.systemControl);
    const values=snap.fans.map(f=>f.target>0?f.target:'—');
    const detail=active() ? values.join(' / ')+' RPM' : loads();
    byId('detailTarget').textContent=detail;
    byId('detailTarget').title=detail;
    byId('detailText').textContent=snap.testing?txt.testDetails:
      snap.phase==='authorizing'?txt.afterApproval:snap.phase==='ending'?txt.checkingControl:policyStatus();
  }
  function renderRules(msg) {
    const rules=snap.rules || [],editable=checkIdle();
    byId('rulesBtn').dataset.enabled=String(!!snap.smart);
    byId('curveEnabled').checked=!!snap.curve;
    byId('predict').checked=!!snap.predict;
    byId('powerAware').checked=!!snap.powerAware;
    byId('cooldown').value=String(snap.cooldown || 0);
    for (const key of ['curveEnabled','predict','powerAware','cooldown']) byId(key).disabled=!editable;
    byId('curveBtn').childNodes[0].nodeValue=editable?txt.editCurve:txt.viewCurve;
    const nodes=snap.nodes || defaultNodes;
    byId('curveSummary').textContent=snap.curve?
      fmt(txt.curveSummary,nodes[0][0],nodes[3][0],nodes[0][0]-4):
      txt.alternativeControls;
    byId('loadInfo').textContent=fmt(txt.loadHelpLive,loads());
    byId('powerInfo').textContent=txt.powerHelp+([txt.noBattery,txt.battery,txt.externalPower][snap.source] || '');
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
        conditions.setAttribute('aria-label',fmt(txt.condition,rule.name));
        for (const [value,title] of Object.entries({running:txt.running,front:txt.front,busy:txt.busy}))
          el(conditions,'option','',title).value=value;
        conditions.value=rule.when || 'running';
        conditions.addEventListener('change',()=>send('condition',{id:rule.id,when:conditions.value}));
        const modes=el(row,'select','ruleMode');
        modes.setAttribute('aria-label',fmt(txt.modeFor,rule.name));
        for (const mode of ['maximum','performance','balanced','system']) el(modes,'option','',profileLabels[mode]).value=mode;
        modes.value=rule.mode || 'maximum';
        modes.addEventListener('change',()=>send('ruleMode',{id:rule.id,mode:modes.value}));
        const remove=el(row,'button','text-btn',txt.remove);
        remove.setAttribute('aria-label',fmt(txt.removeApp,rule.name));
        remove.addEventListener('click',()=>send('removeRule',{id:rule.id}));
      }
    }
    for (const element of byId('ruleList').querySelectorAll('button,select')) element.disabled=!editable;
    const start=!locked() && canChange() && (snap.curve || snap.night || rules.length || (snap.powerAware && snap.source));
    const arm=byId('arm');
    arm.disabled=snap.smart?snap.phase==='ending':!start;
    caption(arm,snap.smart?(turbo()?txt.stopBoost:txt.stopSmart):txt.startSmart);
    const empty=snap.temp<=0?txt.noTemp:!start?txt.needRule:
      fmt(txt.grantTime,prefs.duration/60);
    byId('ruleStatus').textContent=msg || (snap.smart?policyStatus():snap.testing?txt.afterTest:
      active() && start?txt.keepTimer:empty);
  }
  function renderTest(){
    const run=!!snap.testing;
    const rows=snap.results || [],done=rows.length && !run;
    byId('copyProbe').hidden=!done;
    byId('machine').textContent=snap.machine ? fmt(txt.reportPrivacy,snap.machine) : '';
    const table=byId('testRows');
    table.replaceChildren();
    const cell=(tr,value)=>el(tr,'td','',Number.isFinite(value) && value>=0?value:'—');
    (rows.length?rows:snap.fans).forEach((f,i)=>{
      const row=el(table,'tr');
      const label=el(row,'th','',i+1);
      if (f.passed) {
        label.textContent+=' ✓';
        label.className='passed';
        label.setAttribute('aria-label',fmt(txt.testFanPassed,i+1));
      }
      cell(row,rows.length?f.before:f.rpm);cell(row,f.goal);cell(row,f.measured);
      const delta=f.measured>=0?f.measured-f.goal:null;
      el(row,'td','',delta===null?'—':(delta>0?'+':'')+delta);
    });
    const issue=snap.probeIssue || 'ok';
    const critical=['restore','unconfirmed'].includes(snap.issue);
    const success=done && !critical && rows.every(r=>r.passed) && snap.restored && issue==='ok';
    byId('testTitle').textContent=run?({authorizing:txt.awaitTest,starting:txt.raising,ending:txt.ending}[snap.phase] || txt.checking):
      critical && issue==='ok'?txt.unknownRestore:
      success?(checkIdle()?txt.testPassed:txt.lastTestPassed):done?(['sleep','cancelled'].includes(issue)?txt.testAborted:txt.testFailed):txt.testReady;
    byId('testTime').textContent=run && snap.remaining?fmt(txt.testTime,snap.remaining):'RPM';
    const tooHot=snap.temp>=65 || snap.thermal!==0;
    const probeMessage=issue==='hot'?txt.testTemperature:messages[issue];
    const available=canControl() && checkIdle() && snap.temp>0 && !tooHot && snap.fans.every(f=>
      f.max-Math.max(f.min,f.rpm,f.target)>=500);
    let status=txt.testDuration;
    if (run) status=snap.phase==='ending'?txt.checkingAuto:txt.canCancel;
    else if (critical) status=messages[snap.issue];
    else if (!checkIdle()) status=txt.stopFirst;
    else if (done) status=snap.restored?txt.restored:txt.restart;
    else if (probeMessage) status=probeMessage;
    else if (!available) status=messages[snap.eligible] || messages[snap.issue] ||
      (tooHot?txt.coolBeforeTest:snap.temp<=0?txt.tempUnavailable:messages.headroom);
    byId('testStatus').textContent=status;
    byId('testStatus').className=success && checkIdle()?'passed':critical || (done && !snap.restored)?'failed':'';
    byId('testHint').textContent=done && issue!=='ok'?(probeMessage || txt.incomplete):
      txt.testConditions;
    const btn=byId('startTest');
    caption(btn,run?txt.cancelTest:done?txt.repeatTest:txt.startTest);
    btn.disabled=run?snap.phase==='ending':!available;
  }
  let copyTimer;
  window.kazeCopied=success=>{
    const button=byId('copyProbe');
    caption(button,success?txt.copied:txt.copyFailed);
    clearTimeout(copyTimer);
    copyTimer=setTimeout(()=>caption(button,txt.copyResults),1800);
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
