from pathlib import Path
import sys,json,re,time
sys.path.insert(0,'/Users/huxunxun/WorkSpace/CardputerDict/tools')
from serial_link import open_device
from device_check import command,screenshot
from check_pronunciation import wait_idle
root=Path(__file__).resolve().parent;results={}
def field(text,key):return int(re.search(r'\b'+key+r'=(\d+)',text)[1])
def light(text):return field(text.split('BACKLIGHT ')[-1],'level')
with open_device('/dev/cu.usbmodem414301',timeout=.1) as p:
 def run(cmd):
  s=command(p,cmd,timeout=90);assert 'ERR ' not in s,(cmd,s)
  print(cmd+' '+(' | '.join(l for l in s.splitlines() if l.startswith(('BACKLIGHT ','AUDIO ','STATE ')))),flush=True)
  return s
 def status():return run('status')
 first=status();assert 'CardputerDict 0.7.6' in first and 'sd=1' in first,first
 original_light=light(first);original_volume=field(first,'volume')
 assert original_light==16 and field(first.split('BACKLIGHT ')[1],'pwm')==255,first
 (root/'status-before-final-test.txt').write_text(first)
 results['initial']=first
 run('lookup apple');s=run('press brightness-down');assert light(s)==max(1,original_light-1),s;screenshot(p,root/'brightness-notice.png')
 run('press ctrl-f');run('press ctrl-right');before=run('input state');s=run('press brightness-up');assert light(s)==min(16,max(1,original_light-1)+1) and 'TEXT_SELECTION active=1' in s,s
 assert next(l for l in before.splitlines() if l.startswith('TEXT_SELECTION '))==next(l for l in s.splitlines() if l.startswith('TEXT_SELECTION ')),s
 results['selection_preserved']=s
 run('press ctrl-f');run('wifi');before=run('wifi state');s=run('press brightness-down');assert light(s)>=1,s
 assert run('wifi state')==before;run('press `');results['wifi_editor_preserved']=before
 for _ in range(20):run('press brightness-down')
 minimum=status();assert light(minimum)==1 and field(minimum.split('BACKLIGHT ')[1],'pwm')==4,minimum
 results['minimum']=minimum
 curve=[4,5,7,9,12,16,21,28,37,48,64,84,111,147,193,255]
 samples=[]
 for index in range(20):
  trace=run('press brightness-up');level=min(16,index+2)
  assert light(trace)==level and field(trace,'pwm')==curve[level-1],trace
  samples.append({'level':level,'pwm':field(trace,'pwm')})
 results['log_curve']=samples
 maximum=status();assert light(maximum)==16 and field(maximum.split('BACKLIGHT ')[1],'pwm')==255,maximum
 results['maximum']=maximum
 run('press volume-down');s=status();assert light(s)==16 and field(s,'volume')==max(0,original_volume-16),s
 run('press volume-up');assert field(status(),'volume')==original_volume
 # Set to level8/16, reboot and require a real restart before the persistence check.
 for _ in range(8):run('press brightness-down')
 assert light(status())==8
 p.reset_input_buffer();p.write(b'restart\n');p.flush();logs=bytearray();deadline=time.monotonic()+30
 while time.monotonic()<deadline:
  logs.extend(p.read(p.in_waiting or 1))
  if b'CardputerDict ready.' in logs:break
 text=logs.decode('utf-8',errors='replace');assert 'RESTARTING' in text and 'CardputerDict ready.' in text,text
 restored=status();assert light(restored)==8 and field(restored.split('BACKLIGHT ')[1],'pwm')==28,restored
 results['restart']=text;results['restored']=restored
 # The same shortcut is handled during playback, without changing volume.
 start=run('speaklocal apple');assert 'AUDIO start' in start,start
 changed=run('press brightness-up');assert light(changed)==9,changed
 done=wait_idle(p);assert field(done,'frames')>1000 and field(done,'volume')==original_volume,done
 results['audio_shortcut']={'start':start,'change':changed,'done':done}
 run('lookup 苹果');s=run('press tab');assert 'query=苹果 composition= ' in s and 'SOURCE @wiki' in s,s
 run('press enter');s=run('press brightness-down');assert light(s)==8,s;results['wiki']=s
 run('lookup apple');run('press fn-h');time.sleep(2.7);screenshot(p,root/'help.png')
 run('press `');run('lookup apple')
 for _ in range(abs(original_light-8)):run('press brightness-up' if original_light>8 else 'press brightness-down')
 assert light(status())==original_light
 screenshot(p,root/'final-notice.png');time.sleep(2.7);screenshot(p,root/'final-reading.png')
 final=status();before=first
 assert 'dropped=0' in final,final
 for key in ['wifi_configured','volume']:assert field(before,key)==field(final,key),(key,final)
 results['final']=final;results['passed']=True
(root/'log-levels-check.json').write_text(json.dumps(results,ensure_ascii=False,indent=2)+'\n')
print('Backlight passed:16 log-spaced levels,1–16 bounds, driver PWM4–255, saved8/16 restored after restart, selection/WiFi/wiki/audio contexts preserved, volume isolated, original brightness/WiFi/volume/SD preserved.')
