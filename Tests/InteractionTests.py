"""Exercise new controls against the exact embedded panel, without privileges."""
import os
import shutil
import sys

from playwright.sync_api import sync_playwright
from PanelTests import fixture, bundle, LANGUAGES


def exercise(browser, scheme, n, language):
    def label(chinese,english):return english if language=='en' else chinese
    page=browser.new_page(viewport={'width':360,'height':564}, locale='zh-CN' if language=='en' else 'en-US',
                          color_scheme=scheme, reduced_motion='reduce')
    errors=[]
    page.on('pageerror',lambda error:errors.append(str(error)))
    page.on('request',lambda r:errors.append(r.url) if r.url.startswith(('http:','https:')) else None)
    page.on('console',lambda c:errors.append(c.text) if c.type=='error' else None)
    page.evaluate("""window.sent=[];Object.defineProperty(window,'webkit',
        {value:{messageHandlers:{kaze:{postMessage:m=>sent.push(m)}}}})""")
    page.set_content(bundle(language))
    assert page.locator('html').get_attribute('lang')==language
    page.set_default_timeout(4800)
    names=['游戏','办公','剪辑','夜间','<b>风栖</b>','这个方案的名字非常长会被截断']
    rules=[dict(id='example.blender',name='Blender',mode='maximum',when='busy'),
           dict(id='example.editor',name='Final Cut Pro',mode='performance',when='front')]
    def show(**fields):
        values=dict(profiles=names,profile='',rules=rules,bands=[[2800,3100],[3200,3600]][:n],keys=False,
                    night=True,start=1320,end=420,wheel=False,alerts=True,source=2,cpu=50,gpu=-1,
                    machine='MacBookPro18,4',predict=True,powerAware=False,cooldown=30,serial=45)
        values.update(fields)
        page.evaluate('(s)=>window.kazeRender(s)',fixture(n,**values))
    el=page.locator
    def click(sel):el(sel).click()
    def last():
        return page.evaluate('sent.at(-1)')
    def check(msg):
        assert last()==msg,(last(),msg,scheme,n)
    def fit(key):
        dims=page.evaluate('''()=>{
            const m=document.querySelector('main:not([hidden]),section:not([hidden])');
            const q=document.getElementById('quit').getBoundingClientRect();
            const s=m.querySelector('.scroll')||m;
            return [m.id,m.scrollHeight-m.clientHeight,m.scrollWidth-m.clientWidth,s.scrollWidth-s.clientWidth,
                    q.right,q.bottom,document.body.scrollWidth-document.body.clientWidth];
        }''')
        assert dims[0]==key and max(dims[1:4])<=1 and dims[4]<=360 and dims[5]<=564 and dims[6]<=1,dims
    show()
    check({'type':'ready'})
    # A preset change or wheel adjustment in the same grant updates all panes.
    state=dict(phase='active',smart=True,eligible='inUse',preset='balanced',effective='balanced')
    show(**state)
    click('[data-preset="performance"]');check({'type':'preset','mode':'performance'})
    show(**dict(state,preset='performance',serial=46))
    click('#manualBtn');fit('main')
    assert el('#manualCancel').is_visible()
    el('#rows .number').first.fill('3400')
    show(**dict(state,preset='performance',serial=46,temp=78))
    assert el('#rows .number').first.input_value()=='3400'
    click('#manualCancel')
    assert not el('#apply').is_visible()
    click('#manualBtn')
    el('#rows .number').first.fill('3350')
    click('#apply')
    assert last()['type']=='apply' and last()['rpm'][0]==3350,(last(),page.evaluate('sent'),errors,el('#rows .number').first.input_value())
    show(phase='active',eligible='inUse',serial=47)
    click('[data-preset="maximum"]');check({'type':'preset','mode':'maximum'})
    boost=dict(state,preset='maximum',boostLeft=150,sessionLeft=620,remaining=150,resumeManual=True,serial=48)
    show(**boost);fit('main')
    assert label('手动','manual') in el('#detailText').inner_text() and label('返回','Resume') in el('#durationLabel').inner_text()
    assert el('[data-preset="maximum"]').is_disabled()
    click('#manualBtn')
    el('#rows .number').first.fill('4000')
    show(phase='active',eligible='inUse',serial=48)
    assert el('#rows .number').first.input_value()=='3100'
    assert label('待应用','Pending') not in el('#phase').inner_text()
    show(**boost)
    click('#resume');check({'type':'resume'})
    show(phase='active',serial=49)
    assert el('#apply').is_visible() and el('#resume').is_hidden()
    show(**dict(boost,sessionLeft=150))
    assert label('交还系统','macOS takes over') in el('#detailText').inner_text()
    show(**dict(boost,sessionLeft=150,temp=91))
    assert label('交还系统','macOS takes over') in el('#detailText').inner_text() and label('恢复','Auto') in el('#durationLabel').inner_text()
    show(**dict(boost,sessionLeft=151,temp=91))
    assert label('维持全速','stay at full speed') in el('#detailText').inner_text() and label('返回','Resume') in el('#durationLabel').inner_text()
    show(phase='active',testing=True,eligible='inUse',serial=50)
    assert el('#manualBtn').is_hidden() and el('[data-preset="balanced"]').is_disabled()
    show(temp=-1);assert el('#apply').is_disabled()
    show(temp=-1,eligible='sensor')
    assert el('#apply').is_hidden() and el('#phase').inner_text()==label('仅监测','Monitoring only')
    assert label('温度','sensor') in el('#notice').inner_text()
    for status in ['sensor','inUse','offline','readOnly']:
        show(eligible=status)
        assert el('#rescan').is_visible() and el('#apply').is_hidden()
        fit('main')
        count=page.evaluate('sent.length')
        click('#rescan');check({'type':'retry'})
        assert page.evaluate('sent.length')==count+1
    show(eligible='sensor',issue='unconfirmed')
    assert el('#rescan').is_hidden() and label('重新启动','restart') in el('#notice').inner_text()
    show(thermal=-1);assert el('#apply').is_disabled()
    show(fans=[dict(min=1000,max=6200,target=3600,rpm=-1)])
    assert el('#apply').is_disabled()
    show(phase='active',eligible='readOnly',fans=[dict(min=-1,max=-1,target=-1,rpm=-1)])
    assert el('#apply').is_disabled() and el('.number').is_disabled() and el('#automatic').is_enabled()
    show(temp=84)
    before=page.evaluate('sent.length')
    # A raw click on a disabled button can blur the field on pointerdown.
    # Do not allow that blur to enable and submit an old (possibly full) RPM.
    def start_press():
        r=el('#apply').bounding_box()
        page.mouse.move(r['x']+r['width']/2,r['y']+r['height']/2)
        page.mouse.down()
    fans=[dict(min=2317,max=7826,target=v,rpm=v) for v in (4737,5111)[:n]]
    numbers=el('#rows .number')
    if n==2:
        # 2815 * 4500 / 5000 is exactly 2533.5 RPM. Dividing first
        # used to round the second fan down on both WebKit and Chromium.
        halves=[dict(min=1200,max=6200,rpm=4015,target=4015),dict(min=1200,max=5700,rpm=2400,target=2400)]
        show(fans=halves)
        numbers.first.fill('4015')
        assert numbers.last.input_value()=='3734'
        show(fans=halves,phase='active',eligible='inUse',linked=False)
        click('#link')
        assert numbers.last.input_value()=='3734'
        show(temp=84)
        show(fans=halves,temp=91,linked=True)
        assert el('#rows input[type=range]').last.get_attribute('min')=='3734'
        split=[dict(min=1200,max=6200,rpm=2700,target=2700),dict(min=1400,max=7400,rpm=5900,target=5900)]
        show(fans=split,phase='active',eligible='inUse',linked=False)
        click('#link')
        assert last()['type']=='preferences' and last()['linked']
        assert [j.input_value() for j in numbers.all()]==['4950','5900']
        assert label('待应用','Pending') in el('#phase').inner_text()
        show(fans=split,phase='active',eligible='inUse',linked=True)
        click('#apply');check(dict(type='apply',rpm=[4950,5900],seconds=900))
        # Reopening with link enabled need not imply the confirmed values
        # were aligned. An arrow must never move a peer the wrong way.
        show(fans=split,phase='active',eligible='inUse',serial=46,linked=True)
        numbers.first.press('ArrowUp')
        assert [j.input_value() for j in numbers.all()]==['2750','5960']
        numbers.last.press('ArrowDown')
        assert [j.input_value() for j in numbers.all()]==['2708','5910']
        # A shared absolute floor must not turn one 50 RPM keypress into
        # a jump of hundreds of RPM, including after the next sensor update.
        for first,second in [(6000,6500),(4737,5111),(4900,7826),(7820,5500)]:
            applied=[dict(f,target=v,rpm=v) for f,v in zip(fans,(first,second))]
            active_hot=dict(fans=applied,temp=91,phase='active',eligible='inUse',linked=True,serial=first)
            show(**active_hot)
            previous=page.evaluate('sent.length')
            numbers.first.press('ArrowUp')
            expected=[min(7826,v+50) for v in (first,second)]
            show(**active_hot)
            assert [int(j.input_value()) for j in numbers.all()]==expected
            assert page.evaluate('sent.length')==previous
            click('#apply');check(dict(type='apply',rpm=expected,seconds=900))
        show(fans=split,temp=91,phase='active',eligible='inUse',linked=True,serial=47)
        numbers.first.press('Shift+ArrowUp')
        assert [j.input_value() for j in numbers.all()]==['2710','5912']
        numbers.first.press('ArrowDown')
        assert [j.input_value() for j in numbers.all()]==['2700','5900']
        assert el('#apply').is_disabled()
        numbers.first.fill('3200')
        assert el('#apply').is_disabled()
        numbers.first.fill('5000')
        assert [j.input_value() for j in numbers.all()]==['5000','5960']
        click('#apply');check(dict(type='apply',rpm=[5000,5960],seconds=900))
    # The guard can raise a fixed target without changing the session serial.
    # Never keep showing a superseded low draft after the machine cools.
    show(fans=fans,phase='active',eligible='inUse',linked=False)
    numbers.first.fill('5900')
    assert label('待应用','Pending') in el('#phase').inner_text()
    escalated=[dict(f,target=f['max']) for f in fans]
    show(fans=escalated,phase='active',eligible='inUse',linked=False,temp=82)
    assert [j.input_value() for j in numbers.all()]==['7826']*n
    assert label('待应用','Pending') not in el('#phase').inner_text()
    show(temp=84)
    before=page.evaluate('sent.length')
    for temp in [50,91]:
        current=dict(fans=fans,temp=temp,linked=False)
        show(**current)
        for bad in ['0','','abc','99999']+(['4500'] if temp==91 else []):
            numbers.last.fill(bad)
            assert el('#apply').is_disabled() and el('#apply').inner_text()==label('请检查转速','Check Speed')
            start_press()
            page.mouse.up()
            show(**current)
            assert el('#apply').is_disabled() and numbers.last.input_value()==bad
            assert page.evaluate('sent.length')==before
            numbers.last.press('Enter')
            assert el('#apply').is_enabled()
        show(**current,phase='active',eligible='inUse')
        numbers.first.fill('0')
        start_press()
        page.mouse.up()
        assert el('#apply').is_disabled() and el('#automatic').is_enabled()
        assert el('#quit').is_enabled() and page.evaluate('sent.length')==before
        numbers.first.press('Enter')
    # The target, session or restore delay can change while a press is held.
    # Even a now-enabled full-speed action needs a new press.
    for bad,change in [('0',{'temp':95}),('6000',{'temp':95}),
                       ('6000',{'serial':48}),('6000',{'duration':300})]:
        show(fans=fans,temp=91)
        numbers.first.fill(bad)
        start_press()
        show(**{'fans':fans,'temp':91,**change})
        page.mouse.up()
        assert page.evaluate('sent.length')==before
    show(fans=fans,temp=91)
    numbers.first.fill('6000')
    el('#apply').focus()
    page.keyboard.down('Space')
    show(fans=fans,temp=95)
    page.keyboard.up('Space')
    assert page.evaluate('sent.length')==before
    el('#apply').press('Space')
    check(dict(type='apply',rpm=[7826]*n,seconds=900))
    if n==2:
        # Rounding through the second fan's span used to lose 1 RPM on fan 1.
        other=[dict(min=1426,max=8532,rpm=8187,target=6039),
               dict(min=2427,max=8535,rpm=5837,target=3463)]
        show(fans=other,temp=91)
        numbers.last.fill('8238')
        assert numbers.first.input_value()=='8187'
        click('#apply')
        check(dict(type='apply',rpm=[8187,8238],seconds=900))
    show(temp=84)
    before=page.evaluate('sent.length')
    # Replay a 91 C panel, including the old 4500 RPM draft below both fans.
    show(fans=fans,temp=50)
    bars=el('#rows input[type=range]')
    assert all(numbers.nth(i).input_value()=='4500' for i in range(n))
    show(fans=fans,temp=91);fit('main')
    assert page.evaluate('sent.length')==before
    assert el('#apply').is_enabled() and el('#apply').inner_text()==label('全速散热','Full Speed')
    assert label('只可提速','Raise speeds') in el('#notice').inner_text()
    assert all(numbers.nth(i).input_value()=='7826' and numbers.nth(i).is_enabled() for i in range(n))
    assert all(bars.nth(i).get_attribute('min')==str(fans[-1]['rpm']) for i in range(n))
    for mode in ('balanced','performance','maximum'):
        assert el(f'[data-preset={mode}]').is_enabled()
    click('#apply');check(dict(type='apply',rpm=[7826]*n,seconds=900))
    show(fans=fans,temp=91)
    click('[data-preset=maximum]');check(dict(type='preset',mode='maximum'))
    show(fans=fans,temp=91)
    numbers.first.fill('4500')
    assert numbers.first.get_attribute('aria-invalid')=='true' and el('#apply').is_disabled()
    numbers.first.fill('6000')
    assert el('#apply').is_enabled() and el('#apply').inner_text()==label('应用提速','Raise Speed')
    if n==2:
        assert numbers.last.input_value()=='6000'
        click('#link')
        assert bars.first.get_attribute('min')=='4737'
        show(fans=fans,temp=91,linked=False)
        numbers.last.fill('6500')
    click('#apply');check(dict(type='apply',rpm=[6000,6500][:n],seconds=900))
    show(fans=fans,temp=91,linked=False)
    numbers.first.fill('5300')
    rising=[dict(f,rpm=5500+i*100) for i,f in enumerate(fans)]
    show(fans=rising,temp=92,linked=False)
    assert el('#apply').is_disabled()
    numbers.first.press('Enter')
    assert numbers.first.input_value()=='5500'
    bars.first.press('ArrowLeft')
    assert numbers.first.input_value()=='5500'
    for temp,pressure in [(95,0),(96,1),(72,2),(91,2)]:
        show(fans=fans,temp=temp,thermal=pressure);fit('main')
        assert el('#apply').is_enabled() and el('#apply').inner_text()==label('全速散热','Full Speed')
        assert all(numbers.nth(i).is_disabled() and numbers.nth(i).input_value()=='7826' for i in range(n))
        click('#apply');check(dict(type='apply',rpm=[7826]*n,seconds=900))
    at_max=[dict(f,target=f['max']) for f in fans]
    show(fans=at_max,temp=91,phase='active',eligible='inUse')
    assert label('已设为全速','At full speed') in el('#notice').inner_text() and el('#automatic').is_enabled()
    if n==2:
        show(fans=[at_max[0],fans[1]],temp=91,linked=True)
        assert label('取消联动','Unlink') in el('#notice').inner_text()
        click('#link')
        show(fans=[at_max[0],fans[1]],temp=91,linked=False)
        assert numbers.first.is_disabled() and numbers.last.is_enabled()
    show(fans=fans,temp=91,thermal=3,eligible='hot')
    assert el('#apply').is_disabled() and el('[data-preset=maximum]').is_disabled()
    assert label('危急','Critical') in el('#notice').inner_text()
    show(fans=fans,temp=91,issue='restore')
    assert el('#apply').is_disabled() and label('恢复','Auto') in el('#notice').inner_text()
    actual=[6000,6500][:n]
    before=page.evaluate('sent.length')
    for delta in [-54,0,32,-3,1,0,11]:
        report=[dict(f,target=v,rpm=v+delta) for f,v in zip(fans,actual)]
        show(fans=report,temp=91,phase='active',eligible='inUse',linked=False)
        assert label('已达目标','At target') in el('#phase').inner_text()
        assert el('#apply').is_disabled()
        assert [int(numbers.nth(i).input_value()) for i in range(n)]==actual
    assert before==page.evaluate('sent.length')
    bars.first.press('ArrowLeft')
    assert numbers.first.input_value()=='6000'
    bars.first.press('ArrowRight')
    click('#apply');check(dict(type='apply',rpm=[6050,6500][:n],seconds=900))
    show(fans=fans,temp=91,phase='active',eligible='inUse')
    click('#closeBtn');check(dict(type='hide'))
    page.keyboard.press('Escape');check(dict(type='hide'))
    assert el('#automatic').is_enabled()
    click('#automatic');check(dict(type='automatic'))
    show(temp=85);assert el('#apply').is_enabled()
    click('#options');click('#testBtn')
    assert el('#startTest').is_disabled() and '65' in el('#testStatus').inner_text()
    click('#backBtn');click('#backBtn')
    show(alert='风扇 1 有散热需求但持续停转，请检查。')
    assert '停转' in el('#notice').inner_text()
    fit('main')
    show(alert='停转',issue='restore');assert label('恢复','Auto') in el('#notice').inner_text()
    show()
    click('#rulesBtn')
    assert el('#busyHelp').is_visible() and el('.condition').first.input_value()=='busy'
    el('.condition').first.select_option('front')
    check(dict(type='condition',id='example.blender',when='front'))
    click('#quietBtn');fit('quietPage')
    assert el('#nightStart').input_value()=='22:00'
    assert el('#nightEnd').input_value()=='07:00'
    assert el('.bandRow').count()==n
    for time in ['7:73','22:00','24:00','abc','33','-1:55']:
        el('#nightEnd').fill(time)
        assert el('#saveQuiet').is_disabled()
    el('#nightEnd').fill('06:45')
    val=el('.bandFields .field').nth(1)
    for bad in ['1e3','123','2700','2800','6100','7000','']:
        val.fill(bad);assert el('#saveQuiet').is_disabled(),bad
    val.fill('3250')
    show(temp=56)
    assert val.input_value()=='3250' and '3300' in el('.bandRow .help').first.inner_text()
    if n==2:el('.bandFields input[type=checkbox]').nth(1).click()
    click('#saveQuiet')
    check(dict(type='quiet',enabled=True,start=1320,end=405,bands=[[2800,3250],[0,0]][:n]))
    show(**state)
    click('#quietBtn')
    assert el('#saveQuiet').is_disabled()
    click('#backBtn')
    show()
    click('#curveBtn');el('#pointTemp').press('ArrowLeft')
    temp=el('#pointTemp').input_value()
    click('#simulate');fit('previewPage')
    assert last()['type']=='preview' and last()['points'][0][0]==int(temp)
    start=1790000000000
    data=[[start+i*5000,55+i%24]+[1800+i,2300+i,1900+i,2500+i][:n*2] for i in range(361)]
    data[-1][3]=-1
    page.evaluate('data=>window.kazePreview(data)',data)
    assert el('#previewPlot .profile-line').count()==2
    assert label('系统自动','System') in el('#previewValues').inner_text()
    el('#previewPlot').press('ArrowLeft')
    assert '2659' in el('#previewValues').inner_text()
    if n==2:
        el('#previewFan').select_option('1')
        assert '2859' in el('#previewValues').inner_text()
    else:assert el('#previewFan').is_hidden()
    click('#previewBack')
    assert el('#pointTemp').input_value()==temp
    click('#backBtn');click('#backBtn')
    show(profile=names[-1]);fit('main')
    box=el('.brand').bounding_box()
    assert box['x']+box['width']<=el('.header-actions').bounding_box()['x']-2
    assert el('#closeBtn').bounding_box()['width']>=28
    el('#profilePick').select_option('2');check(dict(type='profile',op='enable',name='剪辑'))
    show(profile='剪辑')
    el('#profilePick').select_option('manage');fit('profilesPage')
    assert el('#profileList b').count()==0
    # A profile name might contain a word from a failure message. Colors must
    # follow the native result, even when a user switches language editions.
    for hint,failed in [('已保存“无法已满”。',False),('Saved “Error”.',False),('No storage',True),('请重试',True)]:
        show(profile='剪辑',fileHint=hint,fileFailed=failed)
        assert el('#profileHint').inner_text()==hint
        assert el('#profileHint').evaluate("e=>e.classList.contains('failed')")==failed
    show(profile='剪辑')
    el('#profileName').fill('剪辑')
    click('#saveProfile')
    assert label('确认覆盖','Replace') in el('#saveProfile').inner_text()
    click('#saveProfile');check(dict(type='profile',op='replace',name='剪辑'))
    show()
    el('#profileName').fill(' 安静编译 ')
    click('#saveProfile');check(dict(type='profile',op='save',name='安静编译'))
    show()
    click('#profileList li:first-child button:first-of-type')
    check(dict(type='profile',op='load',name='游戏'))
    show()
    click('#profileList li:first-child button:last-of-type')
    assert el('#profileList .confirm').is_visible()
    click('#profileList .confirm');check(dict(type='profile',op='delete',name='游戏'))
    show(canRecover=True)
    click('#recoverCustom');check(dict(type='profile',op='recover'))
    show()
    click('#importBtn');check(dict(type='profile',op='import'))
    click('#exportBtn');check(dict(type='profile',op='export'))
    show(**state);assert el('#importBtn').is_disabled()
    click('#backBtn');fit('main')
    show()
    click('#options');click('#advancedBtn');fit('advancedPage')
    for key in ['keys','wheel','alerts']:
        click('#'+key)
        check(dict(type='toggle',key=key,enabled=key!='alerts'))
    show(keysHint='快捷键被占用')
    assert el('#keysHint').inner_text()=='快捷键被占用'
    click('#backBtn');click('#backBtn')
    click('#historyBtn')
    data=[[start+i*5000,50+i%30]+[1950+i,2000+i][:n] for i in range(721)]
    events=[[data[0][0]+1000,'较早事件'],[data[-9][0]+100,'负载升高'],[data[-4][0],'<svg onload=bad()>']]
    show(history=data,events=events)
    fit('historyPage')
    assert el('#rpmPlot .event-tick').count()==2
    click('#eventsBtn');fit('eventsPage')
    assert el('#eventsList li').count()==3 and el('#eventsList svg').count()==0
    click('#eventsList li:last-child button')
    assert el('[data-period="60"]').get_attribute('aria-pressed')=='true'
    assert '1950' in el('#historyRPM').inner_text()
    # A gap after sleep must not pair an old event with today's latest RPM.
    sparse=data[:1]+data[12:]
    event=[[start+32000,'睡眠前的提速']]
    show(history=sparse,events=event)
    click('#eventsBtn')
    click('#eventsList li:first-child button')
    assert label('没有采样','No readings near') in el('#historyStatus').inner_text()
    show(history=sparse,events=event)
    assert el('#historyRPM').inner_text()=='—',el('#historyRPM').inner_text()
    assert label('没有采样','No readings near') in el('#historyStatus').inner_text()
    show(history=data,events=event)
    assert '1956' in el('#historyRPM').inner_text(),el('#historyRPM').inner_text()
    show(history=data[12:],events=[])
    assert '睡眠前' not in el('#lastEvent').inner_text()
    click('#eventsBtn')
    show(history=data,events=[[start+1000*i,str(i)] for i in range(3600)])
    assert el('#eventsList li').count()==81
    click('#eventsList li:last-child button')
    assert el('#eventsList li').count()==161
    click('#backBtn');click('#backBtn')
    check(dict(type='history',shown=False))
    assert not errors, errors
    page.close()
    print('PASS interactions',browser.version,language,scheme,n,'fan(s): invalid drafts, held presses, hot boost, grant switch, profiles, night, bands, rules, simulated targets, events, warnings, shortcuts')


if __name__=='__main__':
    with sync_playwright() as pw:
        for engine in sys.argv[1:] or ['webkit','chromium']:
            options={}
            chromium=os.environ.get('CHROMIUM') or shutil.which('chromium')
            if engine=='chromium' and chromium:options['executable_path']=chromium
            browser=getattr(pw,engine).launch(**options)
            try:
                for language in LANGUAGES:
                    for scheme in ['dark','light']:
                        for n in [1,2]:exercise(browser,scheme,n,language)
            finally:
                browser.close()
