"""Local-only UI regression. Playwright + Edge. No calls to a device."""
from playwright.sync_api import sync_playwright
from pathlib import Path
import os,csv,io
os.chdir(Path(__file__).resolve().parents[1])
url=Path('main/www/index.html').resolve().as_uri()
with sync_playwright() as pw:
    browser=pw.chromium.launch(channel=os.getenv('BROWSER_CHANNEL','msedge'),headless=True)
    page=browser.new_page(viewport={'width':1440,'height':1000})
    errors=[]
    page.on('pageerror',lambda e: (errors.append(str(e)), print('ERROR',e)))
    page.on('console',lambda msg:print(msg.text) if msg.type=='error' else None)
    page.set_default_timeout(15000)
    page.goto(url); page.wait_for_timeout(450)
    print(page.locator('body').inner_text()[:460]);assert not errors
    assert page.evaluate("d.device_id === 'D495E-S1_20EA' && mock.settings.brightness === 80 && !cfg.self_test && cfg.saver_mode === 6 && cfg.saver_on === 0 && cfg.saver_s === 60 && cfg.dim_s === 30")
    assert page.locator('#inputKwh').text_content()=='0.3926'
    page.locator('label.inlineUnit .choice').click();page.get_by_role('option',name='度',exact=True).click()
    assert page.locator('#energyValue').text_content()=='0.3582'
    page.locator('label.inlineUnit .choice').click();page.get_by_role('option',name='自动轮换').click()
    page.locator('nav [data-go=firmware]').click()
    page.locator('#reboot').click(force=True)
    assert '关闭输出' in page.locator('#toastText').text_content() and not page.locator('#modal').is_visible()
    page.locator('nav [data-go=about]').click();page.locator('#chipBoost').click()
    assert page.evaluate('cond.quantity.value==="4" && cond.duration.value==="10" && cond.duration_unit.value==="1" && cond.threshold.value==="55" && cond.compare.value==="2" && cond.fan_percent.value==="50" && mock.tasks.condition.length===1 && mock.tasks.condition[0].enabled')
    page.evaluate('cond.domain.value="1";setQuantities();cond.quantity.value="4";cond.threshold.value="0.0025";updateCondition()')
    assert '输出电量 > 0.0025 kWh' in page.locator('#condSummary').text_content()
    assert page.locator('#energyRuleNote').is_visible() and page.evaluate('cond.threshold.checkValidity()')
    assert page.evaluate('cond.quantity.options.length===9 && quantities[0].length===5')
    page.reload();page.wait_for_timeout(450)
    for width in [1440,390,320,768,1024]:
        page.set_viewport_size({'width':width,'height':1000 if width>1000 else 844})
        for tab in ['overview','display','cooling','automation','diagnostics','settings','about','firmware']:
            page.locator(f'nav [data-go={tab}]').click();page.mouse.move(0,0); page.wait_for_timeout(190)
            if width in (1440,390) and tab in ('overview','display','about','settings','automation'):
                page.screenshot(path=f'docs/previews/{tab}-{width}.png',full_page=False)
            overflow=page.evaluate('document.body.scrollWidth-innerWidth');
            if overflow: print('Overflow',width,tab,overflow)
            assert not overflow and not errors
    assert page.evaluate('[0,42,60,3600,93784].map(duration)')==['0s','42s','1m 00s','1h 00m 00s','1d 02h 03m 04s']
    assert '本次输出时长' in page.locator('#signals').text_content()
    page.locator('nav [data-go=cooling]').click()
    page.locator('#coolForm [name=mode][value="2"]').check()
    page.wait_for_timeout(300)
    assert '49%' in page.locator('#curveEstimate').text_content()
    for width in [1440,390,320,768,1024]:
        page.set_viewport_size({'width':width,'height':1000 if width>1000 else 844})
        page.wait_for_timeout(240)
        assert not page.evaluate('document.body.scrollWidth-innerWidth') and not errors
        if width in (1440,390):page.screenshot(path=f'docs/previews/cooling-{width}.png')
    assert page.locator('[data-knot]').count()==10
    assert '芯片温度' in page.locator('#coolRows').text_content()
    assert page.evaluate('rotor.playState==="running" && coolingDraft().temp.every((v,i)=>v===(i+1)*10)')
    page.evaluate('sampleData.fan=18000;refresh()')
    page.wait_for_function('rotor.playbackRate>3.9')
    page.evaluate('sampleData.fan=0;refresh()')
    page.wait_for_function('rotor.playState==="paused"')
    page.evaluate('sampleData.fan=4250;refresh()')
    for i in (3,4,5):page.locator(f'[name=speed{i}]').fill('100')
    knot=page.locator('[data-knot="4"]').bounding_box()
    x,y=knot['x']+14,knot['y']+14
    page.mouse.move(x,y);page.mouse.down();page.mouse.move(x-100,y+85,steps=4);page.mouse.up()
    assert int(page.locator('[name=speed4]').input_value())<65
    assert page.evaluate('coolingDraft().temp[4]===50 && controls.speed3.value==="100" && controls.speed5.value==="100" && validCurve(coolingDraft())')
    page.locator('#resetCurve').click()
    assert page.locator('#coolForm [name=temp4]').count()==0
    page.locator('#coolForm button.primary').click()
    page.wait_for_function('document.querySelector("#modalTitle").textContent.includes("温控曲线")')
    page.locator('#confirm').click();page.wait_for_function('mock.settings.cooling?.mode===2 && d.fan_sent===49')
    page.locator('#coolForm [name=mode][value="1"]').check();page.locator('#coolForm [name=fixed]').fill('67')
    page.locator('#coolForm button.primary').click();page.locator('#confirm').click()
    page.wait_for_function('d.fan_sent===67')
    page.evaluate('mock.tasks.condition.length=0')
    page.locator('#addBoost').click()
    assert page.evaluate('values("condition").action===1 && values("condition").threshold===200 && values("condition").duration===0')
    page.locator('#condition button').click();page.locator('#confirm').click()
    page.wait_for_function('mock.tasks.condition[0]?.fan_percent===75 && d.fan_rule && d.fan_sent===75')
    page.evaluate('sampleData.pout=199;refresh()');page.wait_for_function('!d.fan_rule && d.fan_sent===67')
    page.evaluate('sampleData.pout=200;refresh()');page.wait_for_function('d.fan_rule && d.fan_sent===75')
    page.locator('[name=domain] + .choice').click();page.locator('#choices [role=option]').filter(has_text='温度').click()
    page.locator('[name=quantity] + .choice').click();page.locator('#choices [role=option]').filter(has_text='T3').click()
    assert page.evaluate('values("condition").quantity===3 && values("condition").domain===2')
    page.locator('[name=action] + .choice').click();page.locator('#choices [role=option]').filter(has_text='关机').click()
    assert page.locator('#conditionList button[aria-label="暂停"] svg').count()==1
    assert page.locator('#conditionList button[aria-label="删除"] svg').count()==1
    page.locator('[name=duration_unit] + .choice').click();page.get_by_role('option',name='秒',exact=True).click()
    page.locator('#condition [name=duration]').fill('8')
    assert '持续 8 秒' in page.locator('#condSummary').text_content()
    page.locator('[name=duration_unit] + .choice').click();page.get_by_role('option',name='小时',exact=True).click()
    assert '持续 8 小时' in page.locator('#condSummary').text_content()
    page.locator('[name=quantity] + .choice').click();page.locator('#choices [role=option]').filter(has_text='芯片温度').click()
    assert page.locator('#chipRuleNote').is_visible()
    assert not page.locator('#condition [name=threshold]').evaluate('e=>e.checkValidity()')
    page.locator('#condition [name=threshold]').fill('40')
    assert '芯片温度 ≥ 40 ℃' in page.locator('#condSummary').text_content()
    page.locator('[name=action] + .choice').click();page.locator('#choices [role=option]').filter(has_text='风扇联动').click()
    page.locator('#condition [name=fan_percent]').fill('85')
    page.locator('#condition button').click();page.locator('#confirm').click()
    page.wait_for_function('mock.tasks.condition[1]?.quantity===4 && d.fan_sent===85')
    assert '芯片温度 ≥ 40 ℃' in page.locator('#conditionList').text_content()
    page.locator('[name=action] + .choice').click();page.locator('#choices [role=option]').filter(has_text='关机').click()
    page.locator('#taskHistory').click();page.wait_for_selector('#journalRows .eventRow.actions')
    assert '262.4W' in page.locator('#journalRows').text_content()
    page.wait_for_function('document.querySelector("#journal").getBoundingClientRect().top < innerHeight')
    assert page.locator('#diagnostics > article:last-child').get_attribute('id')=='journal'
    def export_log(button):
        with page.expect_download() as result:
            page.locator(button).click()
        raw=result.value.path().read_bytes()
        assert raw.startswith(b'\xef\xbb\xbf')
        return list(csv.DictReader(io.StringIO(raw.decode('utf-8-sig'))))
    rows=export_log('#exportLog')
    assert len(rows)==1 and rows[0]['代码']=='A802' and rows[0]['触发值']=='262.4'
    assert rows[0]['持续时间']=='5 秒' and rows[0]['北京时间']=='2024-01-01 08:00:30'
    assert len(export_log('#exportAll'))==3
    page.mouse.move(0,0)
    page.wait_for_selector('#toast',state='hidden')
    page.locator('#journal').screenshot(path='docs/previews/journal.png')
    page.locator('#errTab').click();assert '未校时' in page.locator('#journalRows').text_content()
    rows=export_log('#exportLog')
    assert [r['代码'] for r in rows]==['E003','P203'] and rows[1]['北京时间']=='未校时'
    page.locator('#clearLog').click();page.locator('#dismiss').click();page.wait_for_selector('#modal',state='hidden')
    assert len(export_log('#exportAll'))==3
    page.locator('#clearLog').click();page.locator('#confirm').click();page.wait_for_function('journal?.errors.length===0 && journal.actions.length===1')
    assert '暂无故障' in page.locator('#journalRows').text_content()
    page.locator('nav [data-go=automation]').click()
    page.locator('#count button.primary').click()
    page.wait_for_function('d.cd_active && d.shutdown_remaining<1800 && d.shutdown_remaining>1790')
    assert '倒计时关机剩余' in page.locator('#signals').text_content()
    assert page.locator('#count button').count()==1 and page.locator('#countAction').text_content()=='取消定时'
    page.locator('#countAction').click()
    page.wait_for_function('!d.cd_active && d.shutdown_source==="none"')
    page.evaluate('sampleData.clock_ready=false;refresh()');page.wait_for_function('!timeReady()')
    assert page.locator('#period button').is_disabled() and '暂停' in page.locator('#clock').text_content()
    page.evaluate('sampleData.clock_ready=true;refresh()');page.wait_for_function('timeReady()')
    assert len(page.locator('#deviceTime').text_content())==8
    page.locator('nav [data-go=display]').click()
    assert page.locator('#styles label').count()==6
    assert '英文像素' in page.locator('#styles').text_content()
    for i in range(12):
        page.locator('#nextPreview').click()
        assert page.evaluate('previewPage.selectedIndex')==(i+1)%12
        assert page.evaluate('''all('#styles canvas').every((c,i)=>{const raw=sample(i,+previewPage.value),pixels=c.getContext('2d').getImageData(0,0,128,64).data;
            for(let y=0;y<64;y++)for(let x=0;x<128;x++)if(!!(raw[x+128*(y>>3)]&(1<<(y%8)))!==(pixels[4*(128*y+x)]>3))return false;return true;})''')
    page.locator('#prevPreview').click(); assert page.evaluate('previewPage.value')=='9'
    page.locator('[name=start_page] + .choice').click();page.locator('#choices [role=option]').filter(has_text='系统').click();page.locator('#styles label').nth(5).click()
    page.wait_for_function('mock.deck.style===5 && mock.deck.start_page===8 && sampleData.current_page===9')
    page.locator('#nextPreview').click();page.locator('#styles label').nth(5).click()
    page.wait_for_function('sampleData.current_page===0 && mock.deck.start_page===8')
    page.locator('#styles label').nth(3).click()
    page.wait_for_function('mock.deck.style===3'); assert page.evaluate('mock.deck.double_click===2 && mock.deck.triple_click===1')
    page.locator('[data-page="7"]').click();page.wait_for_function('sampleData.current_page===7')
    page.locator('[aria-label="上移输出"]').click();page.wait_for_function('mock.deck.pages[0]===7')
    page.locator('#resetOrder').click();page.wait_for_function('mock.deck.pages[0]===0')
    page.locator('nav [data-go=settings]').click()
    assert page.locator('#factoryReset').is_disabled()
    assert not page.locator('[name=self_test]').is_checked()
    assert page.locator('[name=ac_delay]').is_disabled()
    assert not page.locator('#advancedOptions').evaluate('e=>e.open')
    assert not page.locator('[name=suffix_len]').count()
    page.locator('[name=ap_ssid]').fill('Lab_1234');page.locator('#resetSSID').click()
    assert page.locator('[name=ap_ssid]').input_value()=='D495E-S1_20EA'
    page.locator('[name=boot_mode] + .choice').click();page.locator('#choices [role=option]').filter(has_text='恢复掉电前状态').click()
    page.locator('[name=fast_boot]').check();page.locator('[name=ac_recover]').check()
    assert 'Fast Boot' in page.locator('.fastBoot').text_content()
    page.locator('[name=ac_delay]').fill('0');assert '无额外延迟' in page.locator('#bootHint').text_content()
    page.locator('[name=ac_delay]').fill('7');assert '7 秒' in page.locator('#bootHint').text_content()
    page.wait_for_selector('#toast',state='hidden',timeout=6000)
    page.locator('[name=ac_delay]').blur();page.mouse.move(0,0)
    page.locator('#advanced').evaluate('el=>el.closest("article").scrollIntoView({block:"start"})')
    page.wait_for_timeout(450)
    page.locator('#settings article').first.screenshot(path='docs/previews/boot-settings.png',style='header,nav {visibility:hidden!important}')
    page.locator('#advanced button.primary').click();page.locator('#dismiss').click();page.wait_for_selector('#modal',state='hidden')
    assert page.evaluate('mock.deck.boot_mode===0')
    page.locator('#advanced button.primary').click();page.locator('#confirm').click()
    page.wait_for_function('mock.deck.boot_mode===2 && mock.deck.fast_boot===1 && mock.deck.ac_recover===1 && mock.deck.ac_delay===7')
    page.locator('#scan').click();page.locator('#choices [role=option]').filter(has_text='Studio').click();assert page.locator('[name=sta_ssid]').input_value()=='Studio Wi-Fi'
    def choose_network(key,label):
        page.locator(f'[name={key}] + .choice').click()
        page.locator('#choices [role=option]').filter(has_text=label).click()
    save_network=page.locator('#network button.primary')
    assert page.locator('#staSignal').text_content()=='-51 dBm'
    choose_network('boot_network','关闭 Wi-Fi')
    assert 'BOOT' in page.locator('#modeHint').text_content()
    save_network.click();page.locator('#dismiss').click();page.wait_for_selector('#modal',state='hidden')
    assert page.evaluate('mock.settings.ap_enabled && mock.settings.wifi_enabled')
    choose_network('tx_dbm','14 dBm');page.locator('[name=standby_eco]').uncheck()
    save_network.click();page.locator('#confirm').click()
    page.wait_for_function('!mock.settings.wifi_enabled && !mock.settings.ap_enabled && mock.settings.confirm_offline')
    assert page.evaluate('!mock.settings.standby_eco && mock.settings.tx_dbm===14')
    for label,mask in [('仅连路由器',2),('仅设备热点',1),('热点 + 路由器',7),('自动切换',3)]:
        choose_network('boot_network',label);save_network.click()
        if mask==2:page.locator('#confirm').click()
        page.wait_for_function('m=>+mock.settings.ap_enabled+2*mock.settings.wifi_enabled+4*mock.settings.keep_ap===m',arg=mask)
    assert page.locator('#source-vout').text_content()=='12.603' and page.locator('#adjust-vout').text_content()=='12.220'
    page.locator('#calFields [name=vout]').fill('0.12');assert page.locator('#adjust-vout').text_content()=='12.723'
    page.locator('#resetCal').click();assert page.locator('#adjust-vout').text_content()=='12.220'
    page.locator('#mode').click();page.wait_for_function('document.documentElement.classList.contains("dark")');page.wait_for_timeout(550);page.locator('#mode').click();page.wait_for_timeout(550)
    page.locator('nav [data-go=about]').click();assert '20.00 dBm' in page.locator('#runtime').text_content();assert page.locator('#testChip').count()==0
    page.evaluate('''Object.assign(d,{chip_temp:40,chip_min:36,chip_mean:40,chip_max:44,chip_count:500,chip_temp_seq:500});render()''')
    assert page.locator('#chipMean').text_content()=='40.0 ℃' and '500' in page.locator('#chipResult').text_content()
    page.locator('nav [data-go=overview]').click();assert '芯片温度' in page.locator('#thermal').text_content()
    page.evaluate('refresh()');page.wait_for_function('!refreshBusy')
    page.locator('nav [data-go=automation]').click();page.locator('#period button').click()
    page.locator('#condition button').click();page.locator('#periodList button').first.click();page.wait_for_function('!mock.tasks.period[0].enabled');
    page.locator('#clearTasks').click(); page.locator('#confirm').click();page.wait_for_function('!mock.tasks.period.length && !mock.tasks.condition.length');
    page.locator('nav [data-go=overview]').click();page.locator('#power').click();page.wait_for_selector('#modal[open]')
    assert page.locator('#power i path').get_attribute('d').startswith('M12 2v10')
    assert page.locator('#modal').evaluate("m=>getComputedStyle(m).transitionProperty.includes('opacity')")
    page.locator('#confirm').click();page.wait_for_function("document.querySelector('#modal').classList.contains('closing')")
    page.wait_for_function('sampleData.state==="OFF"')
    page.locator('#power').click();page.wait_for_selector('#modal[open]');assert not page.locator('#modal').evaluate('m=>m.classList.contains("danger")')
    page.locator('#confirm').click();page.wait_for_selector('#state.starting');page.wait_for_selector('#state.good')
    page.locator('#power').click();page.wait_for_selector('#modal[open]');assert page.locator('#modal').evaluate('m=>m.classList.contains("danger")')
    assert page.locator('#confirm').evaluate('b=>getComputedStyle(b).backgroundColor')=='rgb(188, 54, 71)'
    page.locator('#confirm').click();page.wait_for_function("document.querySelector('#modal').classList.contains('closing')")
    page.wait_for_selector('#state.standby')
    assert '上次输出' in page.locator('#signals').text_content()
    page.evaluate('sampleData.alarm="电源过温";sampleData.alarm_id="P201";sampleData.alarm_hint="请检查风道和风扇";sampleData.alarm_code=4;refresh()');page.wait_for_selector('#modal[open]');assert page.locator('#modalTitle').text_content()=='P201 · 电源过温'
    page.evaluate('Object.assign(sampleData,{state:"FAULT",alarm:"AC 输入异常",alarm_id:"E003",alarm_code:65539,alarm_hint:"请检查交流供电"});refresh()')
    page.wait_for_selector('#state.bad')
    assert page.locator('#state').evaluate('''el=>{const i=getComputedStyle(el,'::before');return i.width==='16px' && i.maskImage.includes('svg') && !i.content.includes('!')}''')
    page.wait_for_function('document.querySelector("#modalTitle").textContent.includes("E003")'); assert '输出已关断' in page.locator('#message').text_content();page.locator('#confirm').click();page.wait_for_selector('#diagnostics:visible');assert 'E003' in page.locator('#faultDetail').text_content()
    page.locator('#demoFault + .choice').click();page.locator('#choices [role=option]').filter(has_text='未知错误').click();page.locator('#tryAlarm').click();page.wait_for_selector('#modal[open]');assert '未知错误' in page.locator('#modalTitle').text_content();page.locator('#confirm').click()
    page.locator('#demoFault + .choice').click();page.locator('#choices [role=option]').filter(has_text='恢复正常').click();page.locator('#tryAlarm').click();page.wait_for_function('!d.alarm_code')
    page.locator('#demoFault + .choice').click();page.locator('#choices [role=option]').filter(has_text='疑似输出短路').click()
    page.locator('#tryAlarm').click();page.wait_for_selector('#modal[open]');assert 'P408' in page.locator('#modalTitle').text_content()
    assert page.locator('#power').is_disabled()
    assert not errors
    print('PASS cold start policies, AC delay, cancellation and short circuit fault display')
    print('PASS 40 layouts + curve dragging, validation, strategies, power rule, T3 and clock, 72 OLED previews, chip test, demo style, tasks, power and alarm')
    browser.close()
