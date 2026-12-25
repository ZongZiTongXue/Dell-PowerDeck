from pathlib import Path
import subprocess,os
os.chdir(Path(__file__).resolve().parents[1])
stub=Path('build/test-includes')
for name in ['driver/gpio.h','driver/i2c_master.h','hal/i2c_types.h','esp_log.h','esp_timer.h','freertos/FreeRTOS.h','freertos/task.h','esp_err.h','freertos/semphr.h','nvs.h','nvs_flash.h','esp_chip_info.h','esp_app_desc.h','esp_system.h','driver/temperature_sensor.h']:
    path=stub/name
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_text('/* test double defined in tests/control.c */\n')
for target in ('control','migration','poll'):
    exe=f'build/{target}_test'+('.exe' if os.name=='nt' else '')
    subprocess.run([os.environ.get('ZIG','zig'),'cc','-Imain','-I'+str(stub),f'tests/{target}.c','main/telemetry.c','main/event_text.c','main/alarms.c','-o',exe],check=True)
    subprocess.run([exe],check=True)
