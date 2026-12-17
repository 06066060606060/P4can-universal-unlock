from pathlib import Path
from playwright.sync_api import sync_playwright
root=Path(__file__).resolve().parents[1]
with sync_playwright() as pw:
 browser=pw.chromium.launch(executable_path=r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe',headless=True)
 page=browser.new_page(viewport=dict(width=1280,height=1000));errors=[]
 page.on('pageerror',lambda e:errors.append(str(e)))
 url=(root/'dashboard_demo.html').as_uri()
 page.goto(url);page.wait_for_function('universalBootReady')
 assert not page.locator('body').evaluate("e=>e.classList.contains('setup-active')")
 page.evaluate("openPanel('panelDcas')")
 page.wait_for_function('dcasSaved!==null')
 assert page.locator('#panelDcas .card').count()==1
 assert page.locator('#dcasSettingsCard').is_visible()
 assert page.locator('#fsdMaster,#fsdDoorButton,#fsdField1,#fsdDriverProfileRead,#gpsEnabled,#gpsLatitude,#gpsLongitude').count()==0
 assert not page.evaluate("window.__t2DemoRequests.some(r=>r.path.startsWith('/api/fsd/'))")
 page.locator('#panelDcas .backbtn').click()
 page.evaluate("showPage('settings')")
 assert page.locator('#actionsMenuToggle,#actionsNavBtn').count()==0
 page.locator('[data-panel=panelBatteryPreheat]').click();assert page.locator('#panelBatteryPreheat').is_visible()
 page.locator('#panelBatteryPreheat .backbtn').click()
 for model in [1,2,3,4,5]:
  page.goto(url+'?previewModel='+str(model));page.wait_for_function('universalBootReady')
  assert page.evaluate('__p4ProfileId')==model
 for width in [360,430,1280]:
  page.set_viewport_size(dict(width=width,height=1000))
  assert page.evaluate('document.documentElement.scrollWidth<=innerWidth')
  page.evaluate("openPanel('panelDcas')");assert page.locator('#panelDcas').evaluate('e=>e.scrollWidth<=e.clientWidth')
 assert not errors,errors
 browser.close()
print('PASS: simulated boot, five models, DCAS panel, Actions and responsive controls')
