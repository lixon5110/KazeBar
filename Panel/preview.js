  let simulation=[],previewIndex=0;
  const previewPlot=byId('previewPlot');
  const simX=at=>41+272*(1-((simulation.at(-1)?.[0] || 0)-at)/1800000);
  function plotPreview(){
    const first=2+Number(byId('previewFan').value || 0)*2;
    const end=simulation.at(-1)?.[0] || Date.now();
    const times=byId('previewTimes').children;
    for (let i=0;i<3;i++) times[i].textContent=timeLabel(end-(2-i)*900000);
    let peak=0,targets=0;
    for (const sample of simulation) {
      peak=Math.max(peak,sample[first],sample[first+1]);
      if (sample[first+1]>0) targets++;
    }
    graph(previewPlot,[first,first+1],0,Math.max(1000,Math.ceil(peak/1000)*1000),simulation,simX);
    byId('previewHint').textContent=!simulation.length?'暂无可用采样或风扇范围。':
      '共 '+simulation.length+' 次采样，其中 '+targets+' 次会请求调速。移动指针或按方向键查看。';
    showPreviewPoint();
  }
  function showPreviewPoint(){
    const first=2+Number(byId('previewFan').value || 0)*2;
    const p=simulation[previewIndex];
    previewPlot.mark(p);
    byId('previewAt').textContent=p?timeLabel(p[0],true):'等待采样';
    byId('previewTemp').textContent=p?.[1]>0?p[1]+' °C':'—';
    const actual=p?.[first]>=0?p[first]+' RPM':'—';
    const target=p?.[first+1]>0?p[first+1]+' RPM':p?.[1]>=85?'温度保护':p?.[1]>0?'系统自动':'—';
    byId('previewValues').textContent='实测 '+actual+'　模拟 '+target;
  }
  window.kazePreview=points=>{
    if (page!=='previewPage') return;
    simulation=points;
    previewIndex=Math.max(0,simulation.length-1);
    const select=byId('previewFan');
    select.replaceChildren();
    const count=points.length ? Math.floor((points[0].length-2)/2) : snap.fans.length;
    for (let i=0;i<count;i++) el(select,'option','','风扇 '+(i+1)).value=String(i);
    select.hidden=count<2;
    plotPreview();
  };
  byId('previewFan').addEventListener('change',plotPreview);
  previewPlot.addEventListener('pointermove',e=>{
    if (!simulation.length || !previewPlot.getScreenCTM()) return;
    const x=new DOMPoint(e.clientX,e.clientY).matrixTransform(previewPlot.getScreenCTM().inverse()).x;
    let nearest=0;
    for(let i=1;i<simulation.length;i++) {
      if(Math.abs(x-simX(simulation[i][0]))<Math.abs(x-simX(simulation[nearest][0]))) nearest=i;
    }
    previewIndex=nearest;showPreviewPoint();
  });
  previewPlot.addEventListener('keydown',e=>{
    if (!simulation.length || !['ArrowLeft','ArrowRight'].includes(e.key)) return;
    e.preventDefault();
    previewIndex=clamp(previewIndex+(e.key==='ArrowLeft'?-1:1),0,simulation.length-1);
    showPreviewPoint();
  });
  on('simulate',()=>{
    showPage('previewPage');
    window.kazePreview([]);
    send('preview',{points:copyPoints(draft)});
  });
  on('previewBack',backPage);
