from playwright.sync_api import sync_playwright
from pathlib import Path
import base64, os, sys
os.chdir(Path(__file__).resolve().parents[1])
# Run tests/render.py first for the reference SSD1306 buffers.
preview = Path(sys.argv[1] if len(sys.argv)>1 else 'main/www/index.html')
with sync_playwright() as pw:
    browser=pw.chromium.launch(**({'executable_path':os.environ['BROWSER_PATH']} if 'BROWSER_PATH' in os.environ else {'channel':os.getenv('BROWSER_CHANNEL','msedge')}),headless=True)
    page=browser.new_page(viewport={'width':1440,'height':940});page.set_default_timeout(5000)
    errors=[];page.on('pageerror',lambda e: errors.append(str(e)))
    if preview.name=='PowerDeck-demo.html':
        page.on('request',lambda r: errors.append('External dependency '+r.url) if r.resource_type in ('script','stylesheet') else None)
    page.goto(preview.resolve().as_uri());page.wait_for_timeout(450)
    page.locator('nav [data-go=display]').click()
    card=page.locator('.idleLayout').locator('..')
    card.scroll_into_view_if_needed();page.wait_for_function('window.saverFrames?.cat.length===30')
    for i in [3,4,5]:
        images=page.evaluate('mode=>saverFrames.cat.map((x,i)=>btoa(String.fromCharCode(...catPreview(idleFrame(saverFrames.cat,i),mode,i*60))))',i)
        for k,img in enumerate(images):
            assert base64.b64decode(img)==Path('build/salary-cat-%d-%d.oled'%(i,k)).read_bytes(),(i,k)
    print('PASS 90 cat frames match C OLED renderer')
    def mode(i,k):
        page.locator('#idleFields .choice').nth(i).click();page.locator('#choices [role=option]').nth(k).click();page.wait_for_timeout(280)
    for name,mode_id,prefix in [('faces',1,'sleep'),('zzz',7,'zzz')]:
        mode(0,mode_id)
        frames=page.evaluate('name=>saverFrames[name].map((x,i)=>btoa(String.fromCharCode(...idleFrame(saverFrames[name],i))))',name)
        assert len(frames)==(90 if mode_id==1 else 72)
        for i,frame in enumerate(frames):
            assert base64.b64decode(frame)==Path(f'build/{prefix}-step{i}.oled').read_bytes()
    page.locator('.moreSettings summary').first.click()
    for index in [1,2,0]:
        page.locator('#panelColor .choice').click();page.locator('#choices [role=option]').nth(index).click()
        page.wait_for_function('i=>mock.deck.oled_color===i',arg=index)
        assert page.evaluate('i=>{const c=document.createElement("canvas");drawOLED(c,new Uint8Array(1024).fill(255));const p=c.getContext("2d");return p.getImageData(0,0,1,1).data[0]===[255,74,255][i] && p.getImageData(0,20,1,1).data[0]===[74,74,255][i]}',index)
    print('PASS 162 face / zzZ frames, three panel colors')
    mode(0,5); mode(1,2)
    assert page.locator('#idleCaption').text_content()=='关闭屏幕'
    page.locator('[data-idle=saver_mode]').click();page.wait_for_timeout(300)
    before=page.evaluate('idleCanvas.toDataURL()');page.wait_for_timeout(460);assert before!=page.evaluate('idleCanvas.toDataURL()')
    mode(1,0);page.locator('[data-idle=saver_mode]').click()
    for w in [1440,390,320]:
        page.set_viewport_size({'width':w,'height':940});page.wait_for_timeout(350)
        card.scroll_into_view_if_needed();page.mouse.move(0,0);page.wait_for_timeout(250)
        card.screenshot(path=f'build/saver-{w}.png',style='header,aside,#toast {visibility:hidden!important}')
        assert page.evaluate('document.body.scrollWidth <= innerWidth')
    page.set_viewport_size({'width':1440,'height':1050});page.locator('nav [data-go=settings]').click();page.wait_for_timeout(250)
    net=page.locator('#network').locator('..')
    page.locator('#scan').click();page.locator('#choices [role=option]').filter(has_text='Home').click()
    page.locator('[name=sta_pass]').fill('demo-pass');page.locator('#network button.primary').click();page.wait_for_function('net.routers?.length===2')
    assert page.evaluate('!JSON.stringify(net).includes("demo-pass")')
    page.locator('#routers > button').click();page.locator('[name=sta_ssid]').fill('Guest');page.locator('#network button.primary').click();page.wait_for_function('net.routers?.length===3')
    for w in [1440,390,320]:
        page.set_viewport_size({'width':w,'height':1120});page.wait_for_timeout(320)
        assert page.evaluate('document.body.scrollWidth <= innerWidth')
        net.screenshot(path=f'build/routers-{w}.png',style='header,aside,#toast {visibility:hidden!important}')
    page.locator('[aria-label="移除 Studio Wi-Fi"]').click();page.locator('#confirm').click();page.wait_for_function('net.routers?.length===2')
    assert page.evaluate('net.routers[0].name==="Home 2.4G" && net.routers[0].locked && !net.routers[1].locked')
    assert not errors,errors
    print('PASS preview, switch, animation, add secured/open SSIDs, remove selected SSID, desktop/mobile')
    browser.close()
