"""Compile the actual u8g2 renderer and pure core on a desktop. ZIG may point to zig.exe."""
from pathlib import Path
import subprocess,os,base64,json
from PIL import Image,ImageDraw,ImageFont
os.chdir(Path(__file__).resolve().parents[1])
lib=Path('components/u8g2/clib')
Path('build').mkdir(exist_ok=True)
exe='build/screen_test'+('.exe' if os.name=='nt' else '')
files=[str(f) for f in lib.glob('*.c') if f.stem!="u8g2_d_setup" and f.stem.startswith(('u8g2_', 'u8x8_')) and (not f.stem.startswith('u8x8_d_') or 'ssd1306_128x64_noname' in f.stem)]
subprocess.run([os.environ.get('ZIG','zig'),'cc','-O1','-ffunction-sections','-fdata-sections','-DU8X8_WITH_USER_PTR','-DU8G2_16BIT','-Imain','-I'+str(lib),'tests/host.c','main/button.c','main/telemetry.c','main/alarms.c','main/screen.c',*files,'-o',exe],check=True)
subprocess.run([exe],check=True)
styles=['split','meter','window','pixel','matrix','flow']
# Page IDs are stable across firmware releases. Display order is independent.
pages=['home','energy','thermal','status','id','net','input','output','system','about','voltage']
order=[0,7,6,10,2,1,3,5,4,8,9]
faults=['E003','E001','E002','E004','E005','W002','W001','P100','P401','P301','P500','P700','E999']
faults[0]='fault'
frames={}
for name in [s+'-'+p for s in styles for p in pages]+['warning','fault','hold','boot','waiting','hold-output','passed','reset','release','sleep0','sleep1','sleep2','sleep3','nonlinear','loaded','idle','zero','id2','offline','estimated']+faults[1:]:
    raw=Path('build/'+name+'.oled').read_bytes()
    im=Image.new('RGB',(128,64),'#03070d')
    for y in range(64):
        for x in range(128):
            if raw[x+128*(y//8)] & (1<<(y%8)):im.putpixel((x,y),(255,203,62) if y<16 else (74,195,255))
    assert len(im.getcolors())>= (2 if name.startswith('sleep') else 3), name
    frames[name]=im
assert frames['split-id'].tobytes()!=frames['id2'].tobytes()
def sheet(names,filename,cols=3,scale=3):
    w,h=128*scale+38,64*scale+56
    preview=Image.new('RGB',(cols*w,((len(names)+cols-1)//cols)*h),'#10151f')
    pen=ImageDraw.Draw(preview)
    font=ImageFont.truetype('consola.ttf',17) if os.name=='nt' else ImageFont.load_default()
    for i,name in enumerate(names):
        x,y=(i%cols)*w+19,(i//cols)*h+10
        pen.text((x,y),name.upper().replace('-',' / '),fill='#b9ccdf',font=font)
        preview.paste(frames[name].resize((128*scale,64*scale),Image.Resampling.NEAREST),(x,y+28))
    preview.save('docs/previews/'+filename+'.png')
sheet([s+'-home' for s in styles]+['window-input','window-output','window-thermal','matrix-energy','flow-voltage','meter-status','split-id','pixel-net','window-system','window-about','hold','warning','fault','estimated','offline'],'oled')
sheet([s+'-'+pages[p] for p in order for s in styles],'oled-pages',6,2)
sheet(['boot','waiting','hold-output','passed','reset','release','nonlinear','meter-voltage','window-voltage'],'startup')
sheet(['sleep0','sleep1','sleep2','sleep3'],'saver',2)
sheet(['loaded','idle','zero'],'voltage')
sheet(['meter-status','window-status','flow-status','meter-voltage','meter-home','fault'],'spacing',3,3)
sheet(faults+['warning','hold'],'alarms')
sheet(['window-'+pages[p] for p in order]+['hold'],'power-exe',3,3)
samples=[[base64.b64encode(Path('build/'+s+'-'+p+'.oled').read_bytes()).decode() for p in pages] for s in styles]
Path('main/www/samples.js').write_text('const samples='+json.dumps(samples)+';\n')
