// Run inside the offline control panel. Vary hardware and session state
// between edits, and record all traffic over the stubbed native bridge.
(base) => {
  let seed=2900318, blocked=0, applied=0, canStop=0;
  const choose=values=>{
    seed=(Math.imul(1664525,seed)+1013904223)>>>0;
    return values[seed%values.length];
  };
  const id=name=>document.getElementById(name);
  const phases=['auto','active','armed','authorizing','starting','ending','auto','active'];
  for (let i=0;i<2400;i++) {
    const count=choose([0,1,1,2,2,2,3,4,6,10,1]);
    const phase=choose(phases);
    const smart=phase==='armed' || (phase!=='auto' && !!choose([0,1,1]));
    const testing=!smart && phase!=='auto' && !!choose([0,0,0,0,1]);
    const issue=phase==='auto' ? choose(['restore','ok','ok','ok','unconfirmed','cancelled',
      'hot','expired','ok','sleep','ok']) : 'ok';
    const state={...base,serial:Math.floor(i/3),phase,smart,issue,testing,
      fans:base.fans.slice(0,count).map(f=>({...f,
        rpm:choose([0,1250,2300,4800,-1,2800,2700,2000,3200]),target:f.target+50*(i%6)})),
      eligible:count?choose(['ok','ok','ok','ok','ok','sensor','readOnly','inUse','hot','inUse','ok']):
        choose(['offline','preparing','fanless']),
      temp:choose([-1,39,56,77,84,85,91,94,95,105,128,64,65]),thermal:choose([-1,0,0,0,0,1,2,3,0]),
      linked:!!(i%2),preset:smart?choose(['rules','balanced','maximum','performance','balanced']):'',
      boostLeft:0,remaining:i%400};
    if (state.preset==='maximum') state.boostLeft=70;
    const check=(ok,reason)=>{
      if (!ok) throw Error(reason+' at step '+i+' '+JSON.stringify(state));
    };
    const before=window.sent.length;
    const input=document.querySelector('#rows .number:enabled');
    if (i%2 && input) {
      input.focus();
      input.value=choose(['','1234','7000','3000','99999','-100','abc']);
      input.dispatchEvent(new Event('input'));
    }
    window.kazeRender(state);
    check(window.sent.length===before,'Unexpected command');
    check(document.querySelectorAll('.dial').length===count,'Dial count');
    check(document.querySelectorAll('#rows .number').length===count,'Input count');
    if (!count || testing || ['starting','authorizing','ending'].includes(phase) ||
        state.thermal<0 || state.thermal>=3 || state.temp>127 || state.temp<=0 ||
        state.fans.some(f=>f.rpm<0) || ['restore','unconfirmed'].includes(issue) ||
        !(state.eligible==='ok' || (phase==='active' && state.eligible==='inUse'))) {
      check(id('apply').disabled && id('manualBtn').disabled &&
            (testing || id('startTest').disabled),'Unsafe activation');
      blocked++;
    }
    if (['active','armed','starting','authorizing'].includes(phase)) {
      check(!id('automatic').disabled && !id('actions').hidden,'Restore hidden');
      canStop++;
    }
    if (!id('apply').disabled && i%5===0) {
      id('apply').click();
      check(window.sent.length===before+1 && window.sent.at(-1).type==='apply','Manual request');
      const rpm=window.sent.at(-1).rpm;
      check(rpm.length===count && rpm.every((v,j)=>Number.isInteger(v) &&
        v>=state.fans[j].min && v<=state.fans[j].max),'RPM bounds');
      if (state.thermal===2 || state.temp>=95)
        check(rpm.every((v,j)=>v===state.fans[j].max),'Full cooling required');
      else if (state.temp>=85)
        check(rpm.every((v,j)=>v>=Math.max(state.fans[j].rpm,state.fans[j].target) ||
          (phase==='active' && !smart && v===state.fans[j].target)),'Hot downshift');
      id('apply').click();
      check(window.sent.length===before+1,'Duplicate request');
      applied++;
    }
    if (i%30===0 && count<=2) {
      const m=id('main');
      check(m.scrollHeight<=m.clientHeight+1,'Vertical overflow');
      check(id('quit').getBoundingClientRect().bottom<=564,'Lost quit');
    }
  }
  return {blocked,applied,canStop};
}
