from pathlib import Path
import subprocess,os
os.chdir(Path(__file__).resolve().parents[1])
stub=Path('build/test-includes')
for name in ['esp_mac.h','esp_event.h','esp_netif.h','esp_netif_sntp.h','esp_sntp.h','esp_wifi.h','lwip/inet.h','esp_check.h','esp_rom_sys.h','freertos/queue.h','driver/gpio.h','driver/i2c_master.h','hal/i2c_types.h','esp_log.h','esp_timer.h','freertos/FreeRTOS.h','freertos/task.h','esp_err.h','freertos/semphr.h','nvs.h','nvs_flash.h','esp_chip_info.h','esp_app_desc.h','esp_system.h','driver/temperature_sensor.h']:
    path=stub/name
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_text('/* test double defined in tests/control.c */\n')
for target in ('control','migration','poll','radio'):
    exe=f'build/{target}_test'+('.exe' if os.name=='nt' else '')
    subprocess.run([os.environ.get('ZIG','zig'),'cc','-Imain','-I'+str(stub),f'tests/{target}.c','main/telemetry.c','main/event_text.c','main/alarms.c','-o',exe],check=True)
    subprocess.run([exe],check=True)

lib=Path('components/u8g2/clib')
files=[str(f) for f in lib.glob('*.c') if f.stem!='u8g2_d_setup' and f.stem.startswith(('u8g2_', 'u8x8_')) and (not f.stem.startswith('u8x8_d_') or 'ssd1306_128x64_noname' in f.stem)]
exe='build/oled_test'+('.exe' if os.name=='nt' else '')
subprocess.run([os.environ.get('ZIG','zig'),'cc','-O1','-ffunction-sections','-fdata-sections','-DU8X8_WITH_USER_PTR','-DU8G2_16BIT','-Imain','-I'+str(stub),'-I'+str(lib),'-I'+str(lib.parent),'tests/oled.c',*files,'-o',exe],check=True)
subprocess.run([exe],check=True)
