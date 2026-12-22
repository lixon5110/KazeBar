"""Render the exact bundled, offline control panel in real WebKit or Chromium."""
from pathlib import Path
import os
import shutil
import sys

from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'Tools'))
from bundle import bundle  # noqa: E402

def fixture(n=2, **params):
    fans=[dict(rpm=2310 + 140*i,min=1200+50*i,max=6100+350*i,target=3100+200*i) for i in range(n)]
    base=dict(fans=fans,phase='auto',eligible='ok' if n else 'fanless',issue='ok',
              temp=48,thermal=0,remaining=828,visible=True,showRPM=False,
              duration=900,linked=True,arch='arm64',version='0.3.0',
              rules=[],curve=True,smart=False,matched='')
    return dict(base, **params)

def test(browser, name):
    page=browser.new_page(viewport={'width':360,'height':564}, locale='zh-CN',reduced_motion='reduce')
    errors=[]
    page.on('pageerror',lambda e:errors.append(str(e)))
    page.on('request',lambda r:errors.append(r.url) if r.url.startswith(('http:','https:')) else None)
    page.on('console',lambda c:errors.append(c.text) if c.type=='error' else None)
    page.evaluate('''() => {
        window.sent=[];
        Object.defineProperty(window,'webkit',{value:{messageHandlers:{kaze:{postMessage:m=>sent.push(m)}}}});
    }''')
    page.set_content(bundle())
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
    assert get('#durationLabel').inner_text()=='4:58 后恢复'
    assert get('#quit span').inner_text()=='恢复并退出'
    assert '等待响应' in get('#phase').inner_text()
    stable=fixture(2)['fans']
    for fan in stable:fan['rpm']=fan['target']-60
    show(2,phase='active',eligible='inUse',fans=stable)
    assert '已达目标' in get('#phase').inner_text()
    get('#rows .range input').first.press('ArrowRight')
    assert '待应用' in get('#phase').inner_text()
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
        assert '等待' in get('#ruleStatus').inner_text()
        get('#backBtn').click()
        assert get('#apply').is_hidden() and get('#automatic').is_enabled()
        assert '待命' in get('#phase').inner_text()
        show(2,phase='active',smart=True,matched='视频剪辑',eligible='inUse',rules=rules)
        get('#rulesBtn').click()
        assert '视频剪辑' in get('#ruleStatus').inner_text()
        get('#arm').click();assert last()=={'type':'automatic'}
        show(2,temp=-1)
        assert get('#arm').is_disabled()
        show(2,curve=False)
        assert get('#arm').is_disabled()
        get('#backBtn').click()
    show(2)
    for i in range(100):
        show(2,temp=40+i%20,thermal=0)
    assert get('.dial').count()==2 and get('.number').count()==2
    assert not errors,errors
    page.close()
    print(f'PASS {name} {browser.version}: {cases} layouts, keyboard, pointer, independent/link, privacy, 100 live refreshes')

if __name__=='__main__':
    with sync_playwright() as pw:
        for engine in sys.argv[1:] or ['webkit']:
            args={}
            system_chromium=os.environ.get('CHROMIUM') or shutil.which('chromium')
            if engine=='chromium' and system_chromium:args['executable_path']=system_chromium
            browser=getattr(pw,engine).launch(**args)
            try:test(browser,engine)
            finally:browser.close()
