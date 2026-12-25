  let historyData=[],historyIndex=null,period=5,series=[];
  let eventData=[],graphEnd=0,shownEvent=null;
  const plotX=ms=>41+272*(1-(graphEnd-ms)/(period*60000));
  function timeLabel(timestamp,full=false) {
    const d=new Date(timestamp);
    return [d.getHours(),d.getMinutes(),...(full?[d.getSeconds()]:[])].map(v=>String(v).padStart(2,'0')).join(':');
  }
  const validMetric=(value,key)=>Number.isFinite(value) && value>=(key===1?1:0);
  function graph(svg,keys,bottom,top,points=series,xAt=plotX,events=[]) {
    svg.replaceChildren();
    const y=v=>108-99*(v-bottom)/(top-bottom);
    for (let i=0;i<=2;i++) {
      const value=bottom+(top-bottom)*i/2;
      shape(svg,'path',{class:'grid',d:'M41 '+y(value)+'H313'});
      chartText(svg,34,y(value)+4,Math.round(value));
    }
    let lastX=-20;
    for (const [at,label] of events) {
      const x=xAt(at);
      if (x<41 || x>313 || x-lastX<2) continue;
      const marker=shape(svg,'path',{class:'event-tick',d:'M'+x.toFixed(1)+' 8V109'});
      shape(marker,'title',{}).textContent=timeLabel(at,true)+' '+label;
      lastX=x;
    }
    let found=false;
    keys.forEach((key,j)=>{
      let path='',last=null;
      const color=j%2?'second-line':'';
      for (const point of points) {
        if (!validMetric(point[key],key)) {last=null;continue;}
        found=true;
        const start=!last || point[0]-last>12000;
        const x=xAt(point[0]),v=y(point[key]);
        path+=(start?'M':'L')+x.toFixed(1)+' '+v.toFixed(1);
        if (start) shape(svg,'circle',{cx:x,cy:v,r:1.7,class:'sample '+color});
        last=point[0];
      }
      if (path) shape(svg,'path',{class:'profile-line '+color,d:path});
    });
    if (!found) chartText(svg,177,61,txt.noReadings,'middle');
    const cursor=shape(svg,'g',{class:'cursor'});
    shape(cursor,'path',{d:'M0 7V110'});
    keys.forEach((key,j)=>shape(cursor,'circle',{r:3.3,class:'sample '+(j%2?'second-line':'')}));
    svg.mark=point=>{
      cursor.style.display=point?'':'none';
      if (!point) return;
      cursor.setAttribute('transform','translate('+xAt(point[0])+',0)');
      keys.forEach((key,j)=>{
        const marker=cursor.children[j+1];
        marker.style.display=validMetric(point[key],key)?'':'none';
        if (validMetric(point[key],key)) marker.setAttribute('cy',y(point[key]));
      });
    };
  }
  function plotHistory(){
    const end=Math.max(historyData.at(-1)?.[0] || 0,eventData.at(-1)?.[0] || 0) || Date.now();
    graphEnd=end;
    const prior=series[historyIndex]?.[0];
    series=historyData.filter(p=>p[0]>=end-period*60000 && p[0]<=end);
    document.querySelectorAll('[data-period]').forEach(btn=>btn.setAttribute('aria-pressed',String(+btn.dataset.period===period)));
    const times=byId('historyTimes').children;
    for (let i=0;i<3;i++) times[i].textContent=timeLabel(end-(2-i)*period*30000);
    let min=100,max=0,peak=0,count=0;
    for (const p of series) {
      if (p[1]>0) {min=Math.min(min,p[1]);max=Math.max(max,p[1]);}
      count=Math.max(count,p.length-2);
      for (const value of p.slice(2)) if(value>peak) peak=value;
    }
    const floor=max?Math.max(0,Math.floor((min-3)/10)*10):30;
    const ceiling=Math.max(floor+20,Math.ceil((max+3)/10)*10);
    graph(byId('tempPlot'),[1],floor,ceiling,series,plotX,eventData);
    const keys=Array.from({length:count},(_,i)=>i+2);
    graph(byId('rpmPlot'),keys,0,Math.max(1000,Math.ceil(peak/1000)*1000),series,plotX,eventData);
    // Keep the selected event tied to this part of the graph on every refresh.
    // Sleep or missing sensors can leave a hole around an otherwise valid event.
    if (shownEvent && (shownEvent[0]<end-period*60000 ||
        !eventData.some(e=>e[0]===shownEvent[0] && e[1]===shownEvent[1]))) {
      shownEvent=null;
      historyIndex=null;
    } else if (shownEvent) {
      let distance=12001;
      historyIndex=null;
      series.forEach((point,i)=>{
        const delta=Math.abs(point[0]-shownEvent[0]);
        if (delta<distance) {distance=delta;historyIndex=i;}
      });
    } else if (prior) {
      const idx=series.findIndex(point=>point[0]===prior);
      historyIndex=idx>=0?idx:null;
    } else historyIndex=null;
    showSample();
  }
  function showSample(){
    const missing=shownEvent && historyIndex===null;
    const row=missing?null:series[historyIndex ?? series.length-1];
    const t=row?.[1];
    const latest=shownEvent || (historyIndex===null ? eventData.at(-1) : eventData.filter(e=>e[0]<=(row?.[0] || 0)).at(-1));
    const current=latest?timeLabel(latest[0],true)+'  '+latest[1]:'';
    byId('lastEvent').textContent=current || txt.showEvents;
    byId('lastEvent').title=current || txt.showEvents;
    byId('historyTemp').textContent=t>0?t+' °C':'—';
    const value=byId('historyRPM');
    value.replaceChildren();
    if (row?.length>2) {
      row.slice(2).forEach((rpm,i)=>{
        const name=el(value,'span',i%2?'rpm-other':'rpm-primary',rpm>=0?rpm:'—');
        name.title=fmt(txt.fanNumber,i+1);
      });
      el(value,'span','','RPM');
    } else value.textContent='—';
    for (const id of ['tempPlot','rpmPlot']) byId(id).mark(row);
    byId('historyStatus').textContent=missing?txt.noSample:!row?txt.waitingSample:series.length===1?txt.firstSample:
      timeLabel(row[0],true)+(historyIndex===null?txt.hoverHistory:txt.browseHistory);
  }
  function hoverHistory(e) {
    if (series.length<2) return;
    const svg=byId('tempPlot'),matrix=svg.getScreenCTM();
    if (!matrix) return;
    const x=new DOMPoint(e.clientX,e.clientY).matrixTransform(matrix.inverse()).x;
    let nearest=0;
    for(let i=1;i<series.length;i++) {
      if(Math.abs(x-plotX(series[i][0]))<Math.abs(x-plotX(series[nearest][0]))) nearest=i;
    }
    historyIndex=nearest;shownEvent=null;showSample();
  }
  byId('plots').addEventListener('pointermove',hoverHistory);
  byId('plots').addEventListener('pointerleave',()=>{historyIndex=null;shownEvent=null;showSample();});
  byId('plots').addEventListener('keydown',e=>{
    if(!series.length || !['ArrowLeft','ArrowRight'].includes(e.key)) return;
    e.preventDefault();
    shownEvent=null;historyIndex=clamp((historyIndex ?? series.length-1)+(e.key==='ArrowLeft'?-1:1),0,series.length-1);
    showSample();
  });
  document.querySelectorAll('[data-period]').forEach(btn=>btn.addEventListener('click',()=>{
    period=Number(btn.dataset.period);historyIndex=null;shownEvent=null;plotHistory();
  }));
  let renderedEvents='',eventLimit=80;
  function renderEvents(){
    const events=byId('eventsList');
    const key=JSON.stringify([eventLimit,eventData.slice(-eventLimit-1)]);
    if (key===renderedEvents) return;
    renderedEvents=key;
    events.replaceChildren();
    byId('noEvents').hidden=!!eventData.length;
    for (const [at,title] of eventData.slice(-eventLimit).reverse()) {
      const row=el(events,'li');
      const button=el(row,'button');
      el(button,'time','',timeLabel(at,true));
      el(button,'span','',title);
      button.addEventListener('click',()=>{
        const last=Math.max(historyData.at(-1)?.[0] || 0,eventData.at(-1)?.[0] || 0);
        if (at<last-period*60000) period=60;
        shownEvent=[at,title];
        showPage('historyPage');
        byId('plots').focus({preventScroll:true});
      });
    }
    if (eventData.length>eventLimit) {
      const more=el(el(events,'li'),'button','',txt.earlierEvents);
      more.addEventListener('click',()=>{eventLimit+=80;renderEvents();});
    }
  }
  on('eventsBtn',()=>{eventLimit=80;showPage('eventsPage');});
