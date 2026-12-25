"""Render the exact bundled, offline control panel in real WebKit or Chromium."""
from pathlib import Path
import os
import shutil
import sys

from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'Tools'))
from bundle import bundle  # noqa: E402
from localization import LANGUAGES  # noqa: E402

def fixture(n=2, **params):
    fans=[dict(rpm=2310 + 140*i,min=1200+50*i,max=6100+350*i,target=3100+200*i) for i in range(n)]
    base=dict(fans=fans,phase='auto',eligible='ok' if n else 'fanless',issue='ok',
              temp=48,thermal=0,remaining=828,visible=True,showRPM=False,
              duration=900,linked=True,arch='arm64',version='0.5.0',
              rules=[],curve=True,smart=False,matched='')
    return dict(base, **params)

def test(browser, name, language):
    def wording(chinese,english):return english if language=='en' else chinese
    page=browser.new_page(viewport={'width':360,'height':564}, locale='zh-CN' if language=='en' else 'en-US',reduced_motion='reduce')
    errors=[]
    page.on('pageerror',lambda e:errors.append(str(e)))
    page.on('request',lambda r:errors.append(r.url) if r.url.startswith(('http:','https:')) else None)
    page.on('console',lambda c:errors.append(c.text) if c.type=='error' else None)
    page.evaluate('''() => {
        window.sent=[];
        Object.defineProperty(window,'webkit',{value:{messageHandlers:{kaze:{postMessage:m=>sent.push(m)}}}});
    }''')
    page.set_content(bundle(language))
    assert page.locator('html').get_attribute('lang')==language
    assert page.evaluate('sent')==[{'type':'ready'}]
    def show(n=2,**overrides):
        page.evaluate('(s)=>window.kazeRender(s)',fixture(n,**overrides))
    def last():
        return page.evaluate('sent.at(-1)')
    def visible_ok(label):
        dims=page.evaluate('''()=>{
            const m=document.querySelector('main:not([hidden]),section:not([hidden])');
            const p=document.getElementById('quit').getBoundingClientRect();
            return [m.scrollWidth-m.clientWidth,m.scrollHeight-m.clientHeight,p.right,p.bottom];
        }''')
        assert dims[0]<=1 and dims[1]<=1 and dims[2]<=360 and dims[3]<=564,(label,dims)
    def get(sel):return page.locator(sel)
    def press(selector,key):get(selector).press(key)
    cases=0
    for scheme in ['light','dark']:
        page.emulate_media(color_scheme=scheme)
        for n in [0,1,2]:
            show(n)
            assert get('.dial').count()==n
            assert get('.adjust-row').count()==n
            assert get('#link').is_visible()==(n==2)
            assert get('#actions').is_visible()==(n>0)
            visible_ok((scheme,n)); cases+=1
            if n:
                state=fixture(n)
                state['fans'][0]['rpm']=0
                show(n,fans=state['fans'])
                assert get('.readout strong').first.inner_text()=='0'
                for phase in ['starting','authorizing','active','ending']:
                    show(n,phase=phase,eligible='inUse')
                    assert get('#apply').is_enabled()==(phase=='active')
                    assert get('#automatic').is_enabled()==(phase!='ending')
                    assert get('#quit').is_visible()
                    visible_ok((scheme,n,phase));cases+=1
                for issue in ['offline','inUse','hot','readOnly','invalid','stalled','disconnected','unauthorized',
                              'cancelled','sensor','restore','write','verify','unconfirmed','sleep','expired','integrity']:
                    guard=issue in {'inUse','readOnly','hot','offline'}
                    show(n,eligible=issue if guard else 'ok',issue=issue)
                    assert get('#notice').is_visible(), issue
                    if guard: assert not get('#apply').is_visible() or get('#apply').is_disabled()
                    visible_ok((scheme,n,issue));cases+=1
        for n in (3,4,6,10):
            for failure in ('ok','unconfirmed'):
                show(n,issue=failure)
                visible_ok((scheme,n,failure));cases+=1
                assert get('#rows .number').count()==n and get('#rows').evaluate('e=>e.scrollHeight>e.clientHeight')
                assert get('#actions').evaluate('e=>e.getBoundingClientRect().bottom<=document.querySelector("footer").getBoundingClientRect().top+1')
            show(n,phase='active',eligible='inUse')
            assert get('#automatic').is_enabled()
            visible_ok((scheme,n,'active'));cases+=1
        show()
        get('#options').click();visible_ok((scheme,'settings'));cases+=1
        get('#backBtn').click()
    show(1)
    assert get('#link').is_hidden()
    press('#rows .range input','Home');assert get('.number').input_value()=='1200'
    press('#rows .range input','End');assert get('.number').input_value()=='6100'
    press('#rows .range input','ArrowLeft');assert get('.number').input_value()=='6050'
    press('#rows .range input','Shift+ArrowLeft');assert get('.number').input_value()=='6040'
    get('.number').fill('2780'); show(1)
    assert get('.number').input_value()=='2780'
    press('.number','Enter')
    assert get('#rows .range input').input_value()=='2780'
    for bad in ['0','abc','6101','','-32','1e3']:
        get('.number').fill(bad)
        assert get('#apply').is_disabled(),bad
        press('.number','Enter')
        assert get('.number').input_value()=='2780'
    get('.number').fill('abc')
    press('.number','ArrowUp')
    assert get('.number').input_value()=='2830' and get('#apply').is_enabled()
    press('.number','ArrowDown');press('.number','Enter')
    assert not page.evaluate('sent.some(m=>m.type==="apply")')
    get('#apply').click()
    assert last()=={'type':'apply','rpm':[2780],'seconds':900}
    assert get('#apply').is_disabled()
    show(1,phase='authorizing')
    get('#automatic').click();assert last()=={'type':'automatic'}
    show(2)
    first=get('#rows .range input').first
    second=get('#rows .range input').last
    first.press('End')
    assert [first.input_value(),second.input_value()]==['6100','6450']
    first.press('Home')
    assert [first.input_value(),second.input_value()]==['1200','1250']
    get('#link').click()
    assert last()['linked'] is False
    first.press('End')
    assert [first.input_value(),second.input_value()]==['6100','1250']
    show(2,linked=False)
    second.press('ArrowRight')
    assert second.input_value()=='1300'
    rect=first.bounding_box()
    page.mouse.click(rect['x']+rect['width']*.4,rect['y']+rect['height']/2)
    assert 2650<int(first.input_value())<3650 and second.input_value()=='1300'
    get('#link').click()
    assert last()['linked'] is True
    assert abs((int(first.input_value())-1200)/4900-(int(second.input_value())-1250)/5200)<.001
    get('#duration').click()
    get('[data-seconds="300"]').click()
    assert last()['duration']==300
    get('#showRPM').click();assert last()['showRPM']
    get('#visible').click()
    assert not last()['visible'] and get('#showRPM').is_disabled()
    page.keyboard.press('Escape')
    assert get('#main').is_visible()
    get('#apply').click()
    assert last()['seconds']==300 and len(last()['rpm'])==2
    show(2,phase='active',eligible='inUse',duration=300,remaining=298,visible=False)
    assert get('#durationLabel').inner_text()==wording('4:58 后恢复','Auto in 4:58')
    assert get('#quit span').inner_text()==wording('恢复并退出','Restore & Quit')
    assert wording('等待响应','Adjusting') in get('#phase').inner_text()
    stable=fixture(2)['fans']
    for fan in stable:fan['rpm']=fan['target']-60
    show(2,phase='active',eligible='inUse',fans=stable)
    assert wording('已达目标','At target') in get('#phase').inner_text()
    get('#rows .range input').first.press('ArrowRight')
    assert wording('待应用','Pending') in get('#phase').inner_text()
    get('#automatic').click();assert last()=={'type':'automatic'}
    show(2,phase='ending')
    assert get('#apply').is_disabled()
    show(0,eligible='offline')
    get('#retry').click();assert last()=={'type':'retry'}
    get('#closeBtn').click();assert last()=={'type':'hide'}
    page.keyboard.press('Escape');assert last()=={'type':'hide'}
    get('#quit').click();assert last()=={'type':'quit'}
    for scheme in ['light','dark']:
        page.emulate_media(color_scheme=scheme)
        rules=[{'id':'com.example.editor','name':'视频剪辑'}, {'id':'com.example.3d','name':'建模工具'}]
        show(2,rules=rules)
        get('#rulesBtn').click()
        visible_ok((scheme,'rules'))
        get('#addRule').click();assert last()=={'type':'addRule'}
        get('#ruleList button').first.click();assert last()=={'type':'removeRule','id':'com.example.editor'}
        get('#curveEnabled').click();assert last()=={'type':'curve','enabled':False}
        get('#arm').click();assert last()=={'type':'arm'}
        show(2,phase='armed',smart=True,rules=rules)
        assert get('#addRule').is_disabled() and get('#curveEnabled').is_disabled()
        assert wording('等待','Waiting') in get('#ruleStatus').inner_text()
        get('#backBtn').click()
        assert get('#apply').is_hidden() and get('#automatic').is_enabled()
        assert wording('待命','Standby') in get('#phase').inner_text()
        show(2,phase='active',smart=True,matched='视频剪辑',eligible='inUse',rules=rules)
        get('#rulesBtn').click()
        assert '视频剪辑' in get('#ruleStatus').inner_text()
        get('#arm').click();assert last()=={'type':'automatic'}
        show(2,temp=-1)
        assert get('#arm').is_disabled()
        show(2,curve=False)
        assert get('#arm').is_disabled()
        get('#backBtn').click()
    # New controls share the live renderer. Edits must survive each sensor tick.
    for scheme in ['light','dark']:
        page.emulate_media(color_scheme=scheme)
        for n in [1,2]:
            show(n)
            for profile in ['balanced','performance','maximum']:
                get(f'[data-preset="{profile}"]').click()
                assert last()=={'type':'preset','mode':profile}
                assert get('#apply').is_disabled()
                show(n,phase='authorizing',smart=True,preset=profile)
                assert get('#adjust').is_hidden()
                visible_ok((scheme,n,profile,'authorize'));cases+=1
                show(n,phase='active',smart=True,preset=profile,effective=profile,trigger='power',
                     source=2,eligible='inUse')
                visible_ok((scheme,n,profile));cases+=1
                assert get('#automatic').is_enabled()
                assert get(f'[data-preset="{profile}"]').get_attribute('aria-pressed')=='true'
                get('[data-preset="system"]').click();assert last()=={'type':'automatic'}
                show(n)
            for trigger,label in [('rise',wording('智能预冷','Pre-cooling')),('load',wording('智能预冷','Pre-cooling')),('cooldown',wording('延时散热','Cooldown'))]:
                show(n,phase='active',smart=True,preset='balanced',effective='balanced',trigger=trigger,
                     source=1,coolLeft=26,eligible='inUse')
                assert get('#phase').inner_text()==label
                visible_ok((scheme,n,trigger));cases+=1
            show(n,temp=-1)
            assert get('[data-preset="maximum"]').is_disabled()
            show(n,issue='unconfirmed')
            assert get('[data-preset="system"]').get_attribute('aria-pressed')=='false'
            show(n)
            get('#options').click()
            get('[data-turbo="60"]').click()
            assert last()['type']=='preferences' and last()['turbo']==60
            get('#showTemp').click()
            get('#showIcon').click()
            assert last()['showTemp'] and not last()['showIcon']
            get('#showTemp').click()
            assert last()['showIcon'] and not last()['showTemp']
            get('#login').click()
            assert last()=={'type':'login','enabled':True}
            show(n,login='pending')
            assert get('#loginApproval').is_visible()
            get('#login').click()
            assert last()=={'type':'login','enabled':False}
            get('#testBtn').click()
            visible_ok((scheme,n,'probe'));cases+=1
            show(n,thermal=1);assert get('#startTest').is_disabled()
            show(n,temp=65);assert get('#startTest').is_disabled()
            show(n,eligible='readOnly');assert get('#startTest').is_disabled()
            show(n);get('#startTest').click()
            assert last()=={'type':'probe'}
            show(n,phase='active',testing=True,remaining=12,eligible='inUse')
            assert get('#testTime').inner_text()==wording('剩余 12 秒','12 s left')
            get('#startTest').click();assert last()=={'type':'automatic'}
            results=[dict(before=2000+i*200,goal=2700+i*200,measured=2690+i*200,passed=True) for i in range(n)]
            show(n,results=results,restored=True,probeIssue='ok')
            assert get('#testTitle').inner_text()==wording('自检通过','Test passed') and get('#testRows .passed').count()==n
            assert get('#testRows tr').first.locator('td').last.inner_text()=='-10'
            get('#copyProbe').click();assert last()=={'type':'copyProbe'},(last(),name,n,scheme,errors)
            page.evaluate('window.kazeCopied(true)')
            assert get('#copyProbe').inner_text()==wording('已复制','Copied')
            show(n,results=results,restored=True,probeIssue='ok',phase='active',eligible='inUse')
            assert wording('上次','Last') in get('#testTitle').inner_text() and wording('请先结束','End the current') in get('#testStatus').inner_text()
            show(n,results=results,restored=True,probeIssue='ok',issue='unconfirmed')
            assert wording('通过','passed') not in get('#testTitle').inner_text() and wording('重新启动','restart') in get('#testStatus').inner_text()
            assert get('#startTest').is_disabled()
            show(n,results=results,restored=False,issue='restore',probeIssue='restore')
            assert get('#startTest').is_disabled() and wording('无法确认','unconfirmed') in get('#testStatus').inner_text()
            assert get('#testTitle').inner_text()==wording('自检未通过','Test failed')
            results[-1]['passed']=False
            show(n,results=results,restored=True,probeIssue='stalled')
            assert get('#testTitle').inner_text()==wording('自检未通过','Test failed')
            assert get('#testRows .passed').count()==n-1
            get('#backBtn').click();assert get('#settings').is_visible()
            get('#backBtn').click()
        show(2,predict=True,powerAware=False,cooldown=30,source=2,rules=[
            dict(id='com.test.safe',name='<img src="https://invalid.invalid/">下载',mode='system')])
        get('#rulesBtn').click()
        assert get('#ruleList img').count()==0
        get('#ruleList .ruleMode').select_option('performance')
        assert last()=={'type':'ruleMode','mode':'performance','id':'com.test.safe'}
        get('#powerAware').click()
        get('#cooldown').select_option('120')
        assert last()=={'type':'policy','predict':True,'powerAware':True,'cooldown':120}
        get('#curveBtn').click()
        visible_ok((scheme,'curve'));cases+=1
        assert get('.handle').count()==4
        knob=get('.handle').first
        knob.press('ArrowLeft');knob.press('Shift+ArrowUp')
        assert get('#pointTemp').input_value()=='54' and get('#pointPct').input_value()=='35'
        rect=knob.bounding_box()
        x=rect['x']+rect['width']/2
        y=rect['y']+rect['height']/2
        page.mouse.move(x,y)
        page.mouse.down()
        page.mouse.move(x-27,y-12,steps=5)
        show(2,temp=62)
        page.mouse.move(x-33,y-15,steps=2)
        page.mouse.up()
        assert get('#pointTemp').input_value()=='49',get('#pointTemp').input_value()
        assert get('#pointPct').input_value()=='45'
        get('#nodeChoices button').nth(1).click()
        press('#pointTemp','Home')
        assert get('#pointTemp').input_value()=='52'
        get('#nodeChoices button').last.click()
        assert get('#pointPct').is_disabled()
        get('#saveCurve').click()
        assert last()=={'type':'nodes','points':[[49,45],[52,54],[71,79],[78,100]]},last()
        show(2,nodes=last()['points'])
        assert '49' in get('#curveSummary').inner_text()
        get('#curveBtn').click();get('#resetCurve').click()
        assert get('#pointTemp').input_value()=='55'
        page.keyboard.press('Escape')
        assert get('#rulesPage').is_visible()
        show(2,phase='armed',smart=True)
        get('#curveBtn').click()
        assert get('#pointTemp').is_disabled() and get('#resetCurve').is_disabled()
        get('#backBtn').click();get('#backBtn').click()
        show(2)
        get('#historyBtn').click()
        assert last()=={'type':'history','shown':True}
        assert wording('等待采样','Waiting for a reading') in get('#historyStatus').inner_text()
        start=1780000000000
        data=[[start+i*5000,46+i%24,1500+i*2,1750+i] for i in range(721)]
        data[-3]=[data[-3][0],-1]
        show(2,history=data)
        for minutes in [5,30,60]:
            get(f'[data-period="{minutes}"]').click()
            visible_ok((scheme,'history',minutes));cases+=1
            assert get('#rpmPlot .profile-line').count()==2
            assert get('#rpmPlot .profile-line').first.get_attribute('d').count('M')==2
            assert get('#tempPlot .profile-line').get_attribute('d').count('L')==minutes*12-2
        get('#plots').press('ArrowLeft')
        assert '2938' in get('#historyRPM').inner_text()
        get('#plots').press('ArrowLeft')
        assert get('#historyTemp').inner_text()=='—'
        show(2)
        assert get('#rpmPlot .profile-line').count()==2
        get('#backBtn').click();assert last()=={'type':'history','shown':False}
    show(2)
    for i in range(100):
        show(2,temp=40+i%20,thermal=0)
    assert get('.dial').count()==2 and get('.number').count()==2
    transitions=(ROOT/'Tests'/'PanelTransitions.js').read_text()
    for scheme in ['light','dark']:
        page.emulate_media(color_scheme=scheme)
        stats=page.evaluate(transitions,fixture(10))
        assert stats['blocked']>1800 and stats['applied']>10 and stats['canStop']>1000,stats
        print(f'PASS {name} {language} {scheme}: 2400 panel transitions, {stats}')
    assert not errors,errors
    page.close()
    print(f'PASS {name} {language} {browser.version}: {cases} layouts, keyboard, pointer, independent/link, privacy, presets, rules, curve drag, history, probe, 100 live refreshes')

if __name__=='__main__':
    with sync_playwright() as pw:
        for engine in sys.argv[1:] or ['webkit']:
            args={}
            system_chromium=os.environ.get('CHROMIUM') or shutil.which('chromium')
            if engine=='chromium' and system_chromium:args['executable_path']=system_chromium
            browser=getattr(pw,engine).launch(**args)
            try:
                for language in LANGUAGES:test(browser,engine,language)
            finally:browser.close()
