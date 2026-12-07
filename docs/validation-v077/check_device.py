from pathlib import Path
import sys,json,re,time
sys.path.insert(0,'/Users/huxunxun/WorkSpace/CardputerDict/tools')
from serial_link import open_device
from device_check import command,screenshot
root=Path(__file__).resolve().parent;results={};curve=[28,32,38,44,50,58,68,79,91,105,122,141,164,190,220,255]
def field(s,key):return int(re.search(r'\b'+key+r'=(\d+)',s)[1])
def brightness(s):return s.split('BACKLIGHT ')[-1]
with open_device('/dev/cu.usbmodem414301',timeout=.1) as p:
 def run(cmd):
  s=command(p,cmd,timeout=30);assert 'ERR ' not in s,(cmd,s);return s
 first=run('status');assert 'CardputerDict 0.7.7' in first and 'sd=1' in first,first
 assert field(brightness(first),'level')==1 and field(brightness(first),'pwm')==28,first
 results['migration_old8_to_new1']=first
 run('lookup apple');samples=[]
 for level in range(2,17):
  s=run('press brightness-up');assert field(brightness(s),'level')==level and field(brightness(s),'pwm')==curve[level-1],s
  samples.append({'level':level,'pwm':curve[level-1]})
 s=run('press brightness-up');assert field(brightness(s),'level')==16,s
 for level in range(15,0,-1):
  s=run('press brightness-down');assert field(brightness(s),'level')==level and field(brightness(s),'pwm')==curve[level-1],s
 s=run('press brightness-down');assert field(brightness(s),'level')==1 and field(brightness(s),'pwm')==28,s
 results['curve']=samples;screenshot(p,root/'new-first-level.png')
 p.reset_input_buffer();p.write(b'restart\n');p.flush();logs=bytearray();deadline=time.monotonic()+30
 while time.monotonic()<deadline:
  logs.extend(p.read(p.in_waiting or 1))
  if b'CardputerDict ready.' in logs:break
 text=logs.decode('utf-8',errors='replace');assert 'RESTARTING' in text and 'CardputerDict ready.' in text,text
 final=run('status');assert field(brightness(final),'level')==1 and field(brightness(final),'pwm')==28,final
 before=(root/'status-before.txt').read_text()
 for key in ['wifi_configured','volume']:assert field(before,key)==field(final,key),(key,final)
 assert 'dropped=0' in final,final
 run('lookup apple');run('press fn-h');time.sleep(2.6);screenshot(p,root/'help.png')
 run('press `');run('lookup apple');run('press brightness-down');screenshot(p,root/'final-first-level.png')
 results.update(restart=text,final=final,passed=True)
(root/'device-check.json').write_text(json.dumps(results,ensure_ascii=False,indent=2)+'\n')
print('Passed: old8/16 PWM28 migrates to new1/16 unchanged, all16 logarithmic levels in both directions, endpoint clamps and reboot persistence, WiFi/volume/SD preserved. Final1/16.')
