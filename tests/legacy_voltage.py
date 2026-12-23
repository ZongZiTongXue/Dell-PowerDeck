"""Compare against actual 0.6.5 functions if the sibling legacy checkout is present."""
import os,subprocess,sys
from pathlib import Path
os.chdir(Path(__file__).resolve().parents[1])
legacy = Path(sys.argv[1] if len(sys.argv)>1 else '../d495e-esp32c3/main/pmbus.c').read_text(encoding='utf8')
start=legacy.index('static uint32_t dell_hex_digits_to_u32(')
end=legacy.index('\n}',legacy.index('static int8_t vout_mode_exponent(',start))+2
Path('build').mkdir(exist_ok=True)
Path('build/legacy_compare.c').write_text('#include "telemetry.h"\n#include <stdio.h>\n'+legacy[start:end]+r'''
int main(void) {
    for(unsigned mode=0;mode<256;mode++)for(unsigned raw=0;raw<65536;raw++){
        float old=dell_vout_to_volts(raw,vout_mode_exponent(mode));
        if(old!=decode_voltage(raw,mode,PROFILE_D495))return 1;
    }
    puts("PASS actual legacy 0.6.5 vs D495 decoder: 16,777,216 combinations");
}
''', encoding='utf8')
exe='build/legacy_compare'+('.exe' if os.name=='nt' else '')
subprocess.run([os.environ.get('ZIG','zig'),'cc','-O2','-Imain','build/legacy_compare.c','main/telemetry.c','-o',exe],check=True)
subprocess.run([exe],check=True)
