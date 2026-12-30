"""Exercise the normal web client against intercepted API calls, including a real build as OTA payload."""
from pathlib import Path
from playwright.sync_api import sync_playwright
from urllib.parse import urlparse
import os
os.chdir(Path(__file__).resolve().parents[1])
image=Path('build/dell_powerdeck.bin').read_bytes()
version=image[48:80].split(b'\0')[0].decode()
assert image[80:112].split(b'\0')[0]==b'dell_powerdeck' and len(image)<0x1e0000
calls=[]
broken=False
signed_in=False
state={'boot_id':111,'slot':'ota_0','state':'OFF','fw':'1.9.9','slot_size':0x1e0000,'style':0,'ac_ok':True,'pmbus_online':True,'pout':None,'vout':None,'oled':True,'uptime':42,'alarm_code':0,'energy':100.25,'energy_ah':8.25}
config={'style':0,'start_page':0,'cycle_s':0,'dim_s':120,'saver_mode':1,'saver_s':300,'max_minutes':0,'hold_ms':2000,'click':0,'double_click':2,'triple_click':1,'suffix_len':4,'pages':[0,7,6,11,10,2,1,3,5,4,8,9],'scroll_speed':24,'address':88,'profile':1,'rated_w':0,'extended':0,'self_test':0,'linear_offset':0,'temp3_offset':0}
settings={'ap_enabled':True,'ap_ssid':'Deck','brightness':75,'auto_power_on':False,'sta_pass_set':'yes'}
cal={k:0 for k in ['vout','iout','vin','iin','pout','pin','temp1','temp2']}
responses={'trend':{'points':[{'age_ms':a,'pin':9,'pout':1} for a in (16000,11900,1200)]},'power':{},'cooling':{},'fan':{},'status':state,'deck':config,'settings':settings,'cal':cal,'tasks':{'period':[],'condition':[]}}
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from threading import Thread
import mimetypes,json
class Mock(BaseHTTPRequestHandler):
    def log_message(self,*a):pass
    def reply(self, body,mime='application/json',code=200):
        self.send_response(code)
        self.send_header('Content-Type',mime)
        self.send_header('Content-Length',str(len(body)))
        self.end_headers();self.wfile.write(body)
    def do_GET(self):
        if self.path=='/' and not signed_in:return self.reply(Path('main/www/login.html').read_bytes(),'text/html')
        if self.path in ['/', '/app.js', '/style.css','/samples.js','/saver.js']:
            name=self.path[1:] or 'index.html'
            return self.reply((Path('main/www')/name).read_bytes(),mimetypes.guess_type(name)[0])
        key=self.path.split('/')[-1]
        if broken and key=='status':return self.reply(b'{}',code=503)
        if key=='screen':return self.reply(Path('build/split.oled').read_bytes(),'application/octet-stream')
        if key not in responses:return self.reply(b'{}',code=404)
        return self.reply(json.dumps(responses[key]).encode())
    def do_POST(self):
        global signed_in
        assert self.headers['X-PowerDeck']=='1'
        key=self.path.split('/')[-1]
        raw=self.rfile.read(int(self.headers['content-length']))
        if key=='login':
            assert json.loads(raw)=={'password':'demo-login'}
            signed_in=True
        elif key=='factory-reset':
            assert state['state']=='OFF' and json.loads(raw)=={'confirm':'RESET'}
            calls.append((key,1))
        elif key=='reboot':
            calls.append(('reboot',1));state.update(boot_id=222,uptime=1)
            self.close_connection=True
            return
        elif key=='ota':
            assert raw==image
            state.update(fw=version,uptime=1,slot='ota_1');calls.append(('ota',len(image)))
        else:
            data=json.loads(raw);calls.append((key,data));responses[key].update(data)
            if key=='fan':state.update(fan_standby=data.get('standby',False),fan_sent=data['percent'])
            state['style']=config['style']
        self.reply(b'{"ok":true}')
server=ThreadingHTTPServer(('127.0.0.1',0),Mock)
Thread(target=server.serve_forever,daemon=True).start()
with sync_playwright() as pw:
    browser=pw.chromium.launch(channel=os.getenv('BROWSER_CHANNEL','msedge'),headless=True)
    page=browser.new_page();page.set_default_timeout(15000)
    errors=[];page.on('pageerror',lambda e:errors.append(str(e)))
    page.goto(f'http://127.0.0.1:{server.server_port}/')
    page.locator('input[autocomplete=current-password]').fill('demo-login');page.locator('button').click()
    page.wait_for_function('typeof online!=="undefined" && online');assert signed_in and not errors
    page.wait_for_function('trendLoaded')
    assert page.evaluate('''() => {const c=$('trend').getContext('2d'), prev=c.createLinearGradient;
        let count=0;c.createLinearGradient=function(...args){count++;return prev.apply(c,args)};
        chart();c.createLinearGradient=prev;return count}''')==2
    assert page.locator('.watts b').text_content()=='—'
    assert page.locator('[data-value=vout]').first.text_content()=='—'
    page.locator('label.inlineUnit .choice').click();page.get_by_role('option',name='Ah').click();page.wait_for_function("document.querySelector('#energyUnit').textContent==='Ah'")
    assert page.locator('#energyValue').text_content()=='8.25'
    page.locator('label.inlineUnit .choice').click();page.get_by_role('option',name='Wh').click();page.wait_for_function("document.querySelector('#energyUnit').textContent==='Wh'")
    assert page.locator('#energyValue').text_content()=='100.25'
    # Let the regular status timer update the card, including a real zero and missing T3.
    page.set_viewport_size({'width':390,'height':844})
    from io import BytesIO
    from PIL import Image
    cards=[]
    state.update(vout=0,iout=0,pout=0,load=0,rating=495,t1=32,t2=36,t3=None,chip_temp=54)
    for key,label,color,green in [('OFF','待机中','rgb(216, 223, 232)',False),('STARTING','启动中','rgb(255, 220, 118)',False),('ON','运行中','rgb(106, 240, 206)',True),('FAULT','故障','rgb(255, 173, 181)',False)]:
        state.update(state=key,pwr_ok=green,vout=12.23 if green else 0,iout=20.24 if green else 0,pout=247.5 if green else 0,load=50 if green else 0)
        page.wait_for_function('(key)=>d.state===key && d.rating===495',arg=key)
        badge=page.locator('#state');assert badge.text_content()==label
        assert badge.evaluate('el=>getComputedStyle(el).color')==color
        assert page.locator('#ledRed').get_attribute('fill')=='#ff4e54'
        assert page.locator('#led').get_attribute('fill')==('#55fca3' if green else '#3e5164')
        assert page.locator('#avgTemp').text_content()=='34.0'
        page.wait_for_function('liveValues.size===0',timeout=1500)
        assert page.locator('[data-value=load]').text_content()==('50.0' if green else '0.0')
        assert page.locator('[data-value=vout]').all_text_contents()==(['12.23']*2 if green else ['0.00']*2)
        page.wait_for_timeout(550)
        cards.append(Image.open(BytesIO(page.locator('.hero').screenshot())).convert('RGB'))
    state.update(state='ON',pwr_ok=True,pout=.2,iout=.02,vout=12.22,load=.2/495*100)
    page.wait_for_function("d.pout===.2 && liveValues.size===0",timeout=2000)
    assert page.locator('[data-value=load]').text_content()=='0.04'
    page.wait_for_timeout(550);page.locator('.hero').screenshot(path='docs/previews/low-load.png')
    w,h=cards[0].size
    sheet=Image.new('RGB',(2*w+36,2*h+36),'#f3f6fb')
    for i,card in enumerate(cards):sheet.paste(card,(12+i%2*(w+12),12+i//2*(h+12)))
    sheet.save('docs/previews/states.png')
    page.set_viewport_size({'width':1280,'height':800})
    state.update(state='OFF')
    state.update(state='OFF',pwr_ok=False,fan_mode='d495',fan_config=None,fan=3500)
    page.wait_for_function("d.fan_mode==='d495'")
    page.locator('#fanForm input[type=number]').fill('30')
    page.locator('#fanWrite').click();page.wait_for_selector('#modal[open]');assert '温控' in page.locator('#message').text_content()
    page.locator('#confirm').click();page.wait_for_function('d.fan_standby===true')
    assert calls[-1]==('fan',{'percent':30,'standby':True})
    state.update(state='ON',pwr_ok=True,fan_standby=False,fan_sent=None);page.wait_for_function("d.state==='ON'")
    assert not config['extended'] and 'D495E-S1' in page.locator('#fanNote').text_content()
    page.locator('#fanForm input[type=number]').fill('72');page.wait_for_function("document.querySelector('#fanSlider').value==='72'");assert page.locator('#fanSlider').input_value()=='72'
    page.locator('#fanWrite').click();page.wait_for_selector('#modal[open]');assert '72%' in page.locator('#modalTitle').text_content()
    page.locator('#confirm').click();page.wait_for_function("document.querySelector('#fanTarget').textContent.includes('已发送 72%')")
    assert calls[-1]==('fan',{'percent':72}) and '3500 RPM' in page.locator('#fanSpeed').text_content()
    page.wait_for_selector('#toast',state='hidden')
    page.locator('.fan-panel').screenshot(path='docs/previews/fan.png')
    state.update(output_seconds=93784,clock_ready=True,sta_connected=True,time=1704067200)
    page.wait_for_function('d.output_seconds===93784')
    assert '1d 02h 03m 04s' in page.locator('#signals').text_content()
    assert page.locator('#deviceTime').text_content()=='08:00:00'
    state.update(sta_connected=False,time=1704067201)
    page.wait_for_function("$('deviceTime').textContent==='08:00:01'")
    assert '离线走时' in page.locator('#clock').text_content() and page.evaluate('timeReady()')
    page.locator('nav [data-go=cooling]').click();page.locator('#coolForm [name=mode][value="2"]').check()
    page.locator('#coolForm button.primary').click();page.locator('#confirm').click()
    page.wait_for_function('net.cooling?.mode===2')
    assert calls[-1]==('cooling',{'mode':2,'source':0,'fixed':60,'temp':[10,20,30,40,50,60,70,80,90,100],'speed':[35,35,35,45,60,80,100,100,100,100]})
    page.locator('nav [data-go=overview]').click()
    state.update(fan_mode='rpm');page.wait_for_function("d.fan_mode==='rpm'");page.locator('#fanWrite').click()
    assert 'RPM' in page.locator('#message').text_content();page.locator('#confirm').click();assert len([k for k,_ in calls if k=='fan'])==2
    state.update(state='OFF',pwr_ok=False)
    state.update(vout=12.22,raw_vout=6276,vout_estimated=True,vout_note='推测 D495',chip_temp_seq=1,chip_temp=44.6)
    page.evaluate('refresh()');page.wait_for_function('d.vout===12.22 && d.vout_estimated')
    assert page.locator('[data-value=vout]').first.text_content()=='~12.22' and '推测 D495' in page.locator('#bus').text_content()
    state.update(vout_estimated=False,vout_note='D495 校准值');page.evaluate('refresh()');page.wait_for_function('!d.vout_estimated')
    assert page.locator('[data-value=vout]').first.text_content()=='12.22'
    page.locator('nav [data-go=about]').click();assert page.locator('#testChip').count()==0
    page.locator('nav [data-go=display]').click();page.wait_for_function('document.querySelector("#mirrorNote").innerText.includes("实时")')
    page.locator('#nextPreview').click();page.locator('#styles label').nth(2).click()
    page.wait_for_function('cfg.style===2');assert config['style']==2 and config['page']==7 and config['start_page']==0
    page.locator('nav [data-go=settings]').click();page.locator('#saveNetwork').click();page.wait_for_function('!document.querySelector("#network button").disabled');assert not any('sta_pass' in data or 'ap_pass' in data for name,data in calls if name=='settings')
    state.update(rating=None,load=None,max_pout=495,rating_source='conflict')
    page.wait_for_function("d.rating_source==='conflict'")
    assert '不符' in page.locator('#rating').text_content() and '铭牌' in page.locator('#ratingNow').text_content()
    assert page.locator('[data-value=load]').text_content()=='—'
    page.locator('#advancedOptions summary').click()
    page.locator('#ratingOptions button[value="750"]').click()
    assert page.locator('#ratedWatts').input_value()=='750' and not config['rated_w']
    page.locator('[name=extended]').check();page.locator('#advanced button.primary').click()
    page.wait_for_function('cfg.extended===1 && cfg.rated_w===750');assert config['extended']==1 and config['rated_w']==750
    state.update(rating=750,load=50,rating_source='manual')
    page.wait_for_function("d.rating===750")
    assert page.locator('#rating').text_content()=='额定 750 W'
    page.locator('#ratedWatts').fill('1600')
    assert not page.locator('#ratingOptions [aria-pressed=true]').count()
    page.locator('#advanced button.primary').click();page.wait_for_function('cfg.rated_w===1600')
    page.locator('#ratingOptions button[value="0"]').click()
    page.locator('#advanced button.primary').click();page.wait_for_function('cfg.rated_w===0')
    state.update(rating=1100,load=50,max_pout=1100,rating_source='pmbus')
    page.wait_for_function("d.rating===1100")
    assert page.locator('#rating').text_content()=='电源上报 1100 W'
    state.update(state='FAULT',ac_ok=False,alarm_code=65539,alarm='AC 输入异常',alarm_id='E003',alarm_hint='请检查交流供电')
    page.wait_for_selector('#modal[open]',timeout=1800)
    assert 'E003' in page.locator('#modalTitle').text_content() and page.locator('#power').is_disabled()
    assert page.locator('#ledRed').get_attribute('fill')=='#3e5164'
    page.locator('#dismiss').click();page.wait_for_timeout(650);assert not page.locator('#modal').is_visible()
    state.update(state='OFF',ac_ok=True,alarm_code=0,alarm='',alarm_id='',alarm_hint='')
    page.wait_for_function('!d.alarm_code')
    state.update(state='FAULT',ac_ok=True,alarm_code=65539,alarm_id='E003',alarm='AC 输入异常',recovery_seconds=5)
    page.wait_for_selector('#modal[open]');assert '5秒后尝试恢复' in page.locator('#message').text_content()
    state.update(recovery_seconds=3);page.wait_for_function('d.recovery_seconds===3')
    assert '3秒后尝试恢复' in page.locator('#message').text_content() and '取消恢复' in page.locator('#power').text_content()
    page.locator('#confirm').click();page.wait_for_selector('#modal',state='hidden');page.wait_for_timeout(250)
    assert calls[-1]==('power',{'on':False})
    state.update(state='OFF',ac_ok=True,alarm_code=0,alarm='',alarm_id='',alarm_hint='',recovery_seconds=-1)
    page.wait_for_function('!d.alarm_code')
    broken=True;page.evaluate('refresh()');page.wait_for_selector('#modal[open]')
    assert page.locator('#power').is_disabled() and page.locator('#modal').get_attribute('data-reason')=='disconnect'
    responses['trend']={'points':[{'age_ms':4200,'pin':31,'pout':13}]}
    broken=False;page.wait_for_function('online');page.wait_for_selector('#modal',state='hidden')
    page.wait_for_function('historyData.some(p=>p[1]===31 && p[2]===13)')
    assert '自动采样' in page.locator('#chipResult').text_content()
    page.locator('nav [data-go=firmware]').click()
    page.locator('#reboot').click();page.locator('#confirm').click()
    page.wait_for_function('!rebooting && d.boot_id===222',timeout=10000)
    assert calls.count(('reboot',1))==1 and not page.locator('#modal').is_visible()
    wrong=bytearray(image[:70000]);wrong[80]=0
    page.set_input_files('#file',{'name':'wrong.bin','mimeType':'application/octet-stream','buffer':bytes(wrong)})
    page.locator('#install').click();page.wait_for_selector('#modal[open]');assert 'ESP32-C3' in page.locator('#message').text_content();page.locator('#confirm').click();assert not any(k=='ota' for k,v in calls)
    page.evaluate('window.oldConsole = true')
    filename=f'Dell-PowerDeck-v{version}.bin'
    page.set_input_files('#file',{'name':filename,'mimeType':'application/octet-stream','buffer':image})
    assert page.locator('#fileName').text_content()==filename
    page.locator('#install').click();page.wait_for_selector('#modal[open]');assert version in page.locator('#modalTitle').text_content();page.locator('#confirm').click();page.wait_for_function('!window.oldConsole && typeof d!=="undefined" && !updating && d.fw==="'+version+'"',timeout=20000)
    assert page.url.endswith('#firmware') and page.locator('#install').is_disabled()
    assert calls[-1]==('ota',len(image)) and not errors
    page.locator('nav [data-go=settings]').click()
    reset=page.locator('#factoryReset')
    field=page.locator('#factoryForm input')
    field.fill('wrong');reset.click();assert not page.locator('#modal').is_visible()
    field.fill('RESET');reset.click();page.wait_for_selector('#modal[open]')
    page.locator('#dismiss').click();page.wait_for_selector('#modal',state='hidden')
    assert not field.input_value() and not any(k=='factory-reset' for k,v in calls)
    field.fill('RESET');reset.click();page.locator('#confirm').click()
    page.wait_for_function('document.querySelector("#modalTitle").textContent==="已恢复出厂设置"')
    assert calls.count(('factory-reset',1))==1 and not errors
    print('PASS HTTP mock: factory reset invalid input, cancellation and confirmation')
    print('PASS HTTP mock: login, state labels, LEDs, 0 V, load, fan, alarms, mirror, settings, offline, OTA validation and reconnect',version,len(image))
    browser.close()

server.shutdown()
server.server_close()

