  let profileOrigin='settings',profileKey='',libraryKey='',confirmName='',replaceName='',bandKey='';
  const clockText=n=>String(Math.floor(n/60)).padStart(2,'0')+':'+String(n%60).padStart(2,'0');
  const clockMinutes=value=>{
    if (!/^([01]?\d|2[0-3]):[0-5]\d$/.test(value)) return -1;
    const [hours,minutes]=value.split(':').map(Number);
    return hours*60+minutes;
  };
  function clearConfirm(){
    confirmName=replaceName='';
    libraryKey='';
    caption(byId('saveProfile'),txt.save);
  }
  function renderSettings(){
    for (const id of ['keys','wheel','alerts']) byId(id).checked=!!snap[id];
    byId('keysHint').classList.toggle('failed',!!snap.keysHint);
    byId('keysHint').textContent=snap.keysHint || txt.keysHelp;
    const pick=byId('profilePick'),names=snap.profiles || [];
    const key=JSON.stringify(names);
    if (key!==profileKey) {
      profileKey=key;
      pick.replaceChildren();
      el(pick,'option','',txt.chooseProfile).value='';
      pick.firstChild.disabled=true;
      names.forEach((name,i)=>{el(pick,'option','',fmt(txt.useProfile,name)).value=String(i);});
      el(pick,'option','',txt.manageProfiles).value='manage';
      pick.value='';
    }
    for (const opt of pick.options) {
      if (opt.value && opt.value!=='manage') opt.disabled=!canChange() || locked();
    }
    const title=byId('brandTitle');
    title.textContent=snap.profile || 'KazeBar';
    title.title=fmt(txt.manageTip,title.textContent);
    if (page==='profilesPage') renderProfiles();
    if (page==='quietPage') {
      if (bandKey!==config) initQuiet();
      else validateQuiet();
    }
  }
  function renderProfiles(){
    const editable=checkIdle(),names=snap.profiles || [];
    const key=JSON.stringify([names,snap.profile,confirmName]);
    if (key!==libraryKey) {
      libraryKey=key;
      const list=byId('profileList');
      list.replaceChildren();
      for (const name of names) {
        const row=el(list,'li');
        el(row,'span',name===snap.profile?'chosen':'',name).title=name;
        const load=el(row,'button','text-btn',txt.load);
        load.setAttribute('aria-label',fmt(txt.loadProfile,name));
        load.addEventListener('click',()=>{
          clearConfirm();byId('profileName').value=name;
          send('profile',{op:'load',name});
        });
        const confirm=name===confirmName;
        const remove=el(row,'button',confirm?'text-btn confirm':'text-btn',confirm?txt.confirmDelete:txt.remove);
        remove.setAttribute('aria-label',remove.textContent+' '+name);
        remove.addEventListener('click',()=>{
          if (!confirm) {
            clearConfirm();confirmName=name;renderProfiles();
          } else {
            clearConfirm();send('profile',{op:'delete',name});
          }
        });
      }
    }
    byId('recoverCustom').hidden=!snap.canRecover;
    byId('profileCount').textContent=names.length+' / 12';
    const name=byId('profileName').value.trim();
    caption(byId('saveProfile'),replaceName && name===replaceName?txt.confirmOverwrite:txt.save);
    for (const input of byId('profilesPage').querySelectorAll('button,input')) input.disabled=!editable;
    byId('saveProfile').disabled=!editable || !name || (names.length>=12 && !names.includes(name));
    const hint=byId('profileHint');
    hint.textContent=!editable?txt.editAfterAuto:confirmName?txt.confirmRemoveHint:
      replaceName?txt.confirmReplaceHint:snap.fileHint || '';
    hint.classList.toggle('failed',!editable || (!confirmName && !replaceName && !!snap.fileFailed));
  }
  byId('profilePick').addEventListener('change',e=>{
    const selection=e.target.value;
    e.target.value='';
    if (selection==='manage') {profileOrigin='main';showPage('profilesPage');return;}
    const name=snap.profiles?.[Number(selection)];
    if (!selection || !name || locked() || !canChange()) return;
    awaiting=true;refreshButtons();renderModes();
    send('profile',{op:'enable',name});
  });
  byId('profileName').addEventListener('input',()=>{clearConfirm();renderProfiles();});
  byId('profileName').addEventListener('keydown',e=>{
    if (e.key==='Enter' && !e.isComposing) {e.preventDefault();byId('saveProfile').click();}
  });
  on('profilesBtn',()=>{profileOrigin='settings';showPage('profilesPage');});
  on('recoverCustom',()=>{clearConfirm();send('profile',{op:'recover'});});
  on('saveProfile',()=>{
    const name=byId('profileName').value.trim();
    if (!checkIdle() || !name) return;
    if (snap.profiles?.includes(name) && replaceName!==name) {
      clearConfirm(); replaceName=name;renderProfiles();return;
    }
    const op=name===replaceName?'replace':'save';
    clearConfirm();send('profile',{op,name});
  });
  for (const op of ['import','export']) on(op+'Btn',()=>{clearConfirm();send('profile',{op});});
  on('advancedBtn',()=>showPage('advancedPage'));
  for (const id of ['keys','wheel','alerts']) byId(id).addEventListener('change',e=>{
    send('toggle',{key:id,enabled:e.target.checked});
  });

  let bandInputs=[];
  function initQuiet(){
    bandKey=config;
    byId('nightEnabled').checked=!!snap.night;
    byId('nightStart').value=clockText(snap.start ?? 1320);
    byId('nightEnd').value=clockText(snap.end ?? 420);
    const list=byId('bandList');
    list.replaceChildren();
    bandInputs=snap.fans.map((fan,i)=>{
      const row=el(list,'div','bandRow');
      const fields=el(row,'div','bandFields');
      const title=fmt(txt.fanNumber,i+1);
      const label=el(fields,'label');
      const enabled=el(label,'input');
      enabled.type='checkbox';enabled.setAttribute('aria-label',fmt(txt.skipRange,title));
      el(label,'span','',title);
      const pair=snap.bands?.[i] || [0,0];
      const valid=safeFan(fan) && pair[0]>=fan.min && pair[0]<pair[1] && pair[1]<fan.max;
      enabled.checked=valid;
      for (const side of [0,1]) {
        if (side) el(fields,'span','',txt.to);
        const box=el(fields,'input','field');
        box.type='text';box.maxLength=5;box.inputMode='numeric';
        box.setAttribute('aria-label',title+(side?txt.upper:txt.lower));
        box.value=valid?pair[side]:clamp(side?3100:2800,fan.min+side,fan.max-2+side);
        box.addEventListener('input',validateQuiet);
      }
      el(fields,'span','','RPM');
      const note=el(row,'p','help');
      enabled.addEventListener('change',validateQuiet);
      return {enabled,note,inputs:fields.querySelectorAll('.field'),incompatible:!valid && !!pair[0]};
    });
    if (!snap.fans.length) el(list,'p','help',txt.noAdjustableFans);
    validateQuiet();
  }
  function validateQuiet(){
    const editable=checkIdle(),night=byId('nightEnabled');
    const inputs=[byId('nightStart'),byId('nightEnd')];
    const [start,end]=inputs.map(i=>clockMinutes(i.value));
    const invalidTime=start<0 || end<0 || start===end;
    night.disabled=!editable;
    inputs.forEach(i=>{i.disabled=!editable || !night.checked;i.setAttribute('aria-invalid',String(night.checked && invalidTime));});
    let error=night.checked && invalidTime?txt.invalidTime:'';
    const bands=bandInputs.map(({enabled,note,inputs,incompatible},i)=>{
      const f=snap.fans[i],usable=safeFan(f) && f.max-f.min>=2;
      enabled.disabled=!editable || !usable;
      const [a,b]=Array.from(inputs,i=>/^\d{1,5}$/.test(i.value)?Number(i.value):-1);
      const invalid=enabled.checked && (!usable || a<f.min || b>=f.max || a>=b);
      inputs.forEach(i=>{i.disabled=!editable || !enabled.checked;i.setAttribute('aria-invalid',String(invalid));});
      note.textContent=!usable?txt.noLimits:invalid?fmt(txt.enterRange,f.min,f.max-1):
        enabled.checked?fmt(txt.skipResult,Math.min(b+50,f.max)):
        incompatible?txt.ignoredBand:fmt(txt.speedRange,f.min,f.max);
      note.classList.toggle('failed',invalid);
      if (invalid && !error) error=txt.checkRange;
      return enabled.checked?[a,b]:[0,0];
    });
    byId('saveQuiet').disabled=!!error || !editable;
    byId('quietHint').textContent=editable?error:txt.editWhenAuto;
    byId('quietHint').classList.toggle('failed',!!error);
    return {enabled:night.checked,start:invalidTime?(snap.start ?? 1320):start,end:invalidTime?(snap.end ?? 420):end,bands};
  }
  on('quietBtn',()=>showPage('quietPage'));
  for (const id of ['nightEnabled','nightStart','nightEnd']) byId(id).addEventListener('input',validateQuiet);
  on('saveQuiet',()=>{
    const settings=validateQuiet();
    if (byId('saveQuiet').disabled) return;
    send('quiet',settings);
    showPage('rulesPage');
  });
