  const defaultNodes=[[55,30],[63,54],[71,79],[78,100]];
  const curvePlot=byId('curvePlot');
  const curveX=t=>42+6.6*(t-40);
  const curveY=p=>138-1.5*(p-20);
  const copyPoints=nodes=>nodes.map(p=>p.slice());
  let draft=[],selected=0,drag=null,curvePath,handles=[];
  function chartText(svg,x,y,value,anchor='end'){
    shape(svg,'text',{x,y,'text-anchor':anchor,class:'plot-label'}).textContent=value;
  }
  function initEditor(){
    for (let p=20;p<=100;p+=20) {
      const y=curveY(p);
      shape(curvePlot,'path',{class:'grid',d:'M42 '+y+'H306'});
      chartText(curvePlot,33,y+3,p+'%');
    }
    for (let t=40;t<=80;t+=10) chartText(curvePlot,curveX(t),158,t+'°','middle');
    curvePath=shape(curvePlot,'path',{class:'profile-line'});
    for (let i=0;i<4;i++) {
      const node=shape(curvePlot,'g',{class:'handle',tabindex:0,role:'slider','aria-label':fmt(txt.curveNode,i+1)});
      shape(node,'circle',{r:13,class:'hitbox'});
      shape(node,'circle',{r:5.5,class:'knot'});
      handles.push(node);
      node.addEventListener('focus',()=>{selected=i;syncEditor();});
      node.addEventListener('pointerdown',e=>{
        selected=i;syncEditor();
        if (!checkIdle() || e.button!==0 || drag!==null) return;
        e.preventDefault();drag=e.pointerId;
        curvePlot.setPointerCapture(e.pointerId);
        curvePlot.classList.add('dragging');
      });
      node.addEventListener('keydown',e=>{
        if (!checkIdle()) return;
        const dx={ArrowLeft:-1,ArrowRight:1}[e.key] || 0;
        const dy={ArrowDown:-1,ArrowUp:1}[e.key] || 0;
        if (!dx && !dy) return;
        e.preventDefault();selected=i;
        moveNode(draft[i][0]+dx,draft[i][1]+dy*(e.shiftKey?5:1));
      });
      const button=el(byId('nodeChoices'),'button');
      el(button,'strong');el(button,'span');
      button.addEventListener('click',()=>{selected=i;syncEditor();});
    }
  }
  function limits(i){
    return [i===0?40:draft[i-1][0]+3,i===3?80:Math.min(i===0?65:80,draft[i+1][0]-3),
            i===3?100:i===0?20:draft[i-1][1],i===3?100:draft[i+1][1]];
  }
  function moveNode(t,p){
    if(!checkIdle()) return;
    const [lo,hi,min,max]=limits(selected);
    draft[selected]=[clamp(Math.round(t),lo,hi),clamp(Math.round(p),min,max)];
    syncEditor();
  }
  function positionNode(e){
    if (drag!==e.pointerId || page!=='curvePage') return;
    const matrix=curvePlot.getScreenCTM();
    if (!matrix) return;
    const pt=new DOMPoint(e.clientX,e.clientY).matrixTransform(matrix.inverse());
    moveNode(40+(pt.x-42)/6.6,20+(138-pt.y)/1.5);
  }
  function stopDrag(){
    drag=null;curvePlot.classList.remove('dragging');
  }
  curvePlot.addEventListener('pointermove',positionNode);
  for (const name of ['pointerup','pointercancel','lostpointercapture']) curvePlot.addEventListener(name,stopDrag);
  window.addEventListener('blur',stopDrag);
  function startEditor(){
    if (!curvePath) initEditor();
    selected=0;stopDrag();
    draft=copyPoints(snap.nodes || defaultNodes);syncEditor();
  }
  function syncEditor(){
    const editable=checkIdle();
    const line=draft.map(([t,p])=>curveX(t)+','+curveY(p));
    curvePath.setAttribute('d','M'+line.join('L')+'H306');
    for (let i=0;i<4;i++) {
      const [t,p]=draft[i],node=handles[i],btn=byId('nodeChoices').children[i];
      node.setAttribute('transform','translate('+line[i]+')');
      node.classList.toggle('selected',i===selected);
      const [min,max]=limits(i);
      node.setAttribute('aria-valuenow',t);node.setAttribute('aria-valuemin',min);node.setAttribute('aria-valuemax',max);
      node.setAttribute('aria-valuetext',fmt(txt.pointValue,t,p));
      node.setAttribute('aria-disabled',String(!editable));
      btn.setAttribute('aria-pressed',String(i===selected));
      btn.firstChild.textContent=t+' °C';
      btn.lastChild.textContent=p+'%';
    }
    const [t,p]=draft[selected];
    const [lo,hi,min,max]=limits(selected);
    const slider=(id,v,a,b)=>{
      const input=byId(id);
      input.min=a;input.max=b;input.value=v;
      input.disabled=!editable || a===b;
      input.style.setProperty('--percent', (a===b?100:(v-a)*100/(b-a))+'%');
    };
    slider('pointTemp',t,lo,hi);
    slider('pointPct',p,min,max);
    byId('tempValue').textContent=t+' °C';
    byId('pctValue').textContent=p+'%';
    const rpms=snap.fans.filter(safeFan).map(f=>f.min+Math.floor((f.max-f.min)*p/100));
    byId('curveRPM').textContent=rpms.length?fmt(txt.estimatedRPM,rpms.join(' / ')):txt.curveUnavailable;
    byId('resetCurve').disabled=!editable;
    caption(byId('saveCurve'),editable?txt.saveCurve:txt.backSmart);
    byId('curveHint').textContent=editable?txt.curveEditHelp:txt.curveReadOnly;
  }
  byId('pointTemp').addEventListener('input',e=>moveNode(+e.target.value,draft[selected][1]));
  byId('pointPct').addEventListener('input',e=>moveNode(draft[selected][0],+e.target.value));
  on('resetCurve',()=>{
    draft=copyPoints(snap.defaults || defaultNodes);selected=0;syncEditor();
  });
  on('saveCurve',()=>{
    if(checkIdle()) send('nodes',{points:copyPoints(draft)});
    showPage('rulesPage');
  });
