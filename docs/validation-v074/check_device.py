from pathlib import Path
import sys,re,json,time
sys.path.insert(0,'/Users/huxunxun/WorkSpace/CardputerDict/tools')
from serial_link import open_device
from device_check import command,screenshot
out=Path(__file__).resolve().parent;result={};sources=['/dictionaries/ecdict.ifo','/dictionaries/cedict.ifo','@wiki']
def check(s,query,source):
 assert f' query={query} composition= ' in s,s
 assert '\nSOURCE '+source+'\n' in s,s
 assert 'page=0 ' in s,s
 assert 'TEXT_SELECTION active=0' in s,s
 return s
with open_device('/dev/cu.usbmodem414301',timeout=.1) as p:
 def run(cmd):
  s=command(p,cmd,timeout=120);assert 'ERR ' not in s,(cmd,s);return s
 initial=run('status');assert 'CardputerDict 0.7.4' in initial and 'sd=1' in initial,initial;result['initial']=initial
 run('lookup apple');forward=[]
 for source in [sources[1],sources[2],sources[0]]:forward.append(check(run('press tab'),'apple',source))
 backward=[]
 for source in [sources[2],sources[1],sources[0]]:backward.append(check(run('press previous-dictionary'),'apple',source))
 result['forward_cycle']=forward;result['reverse_cycle']=backward
 run('press clear');run('type appl');run('press down');opened=run('press enter');word=re.search(r'LOOKUP: ([^\r\n]+)',opened)[1]
 assert word!='appl',opened
 s=run('input state');assert 'query=appl composition= ' in s,s
 result['prefix_opened']=opened;result['reader_retains_actual_headword']=check(run('press tab'),word,sources[1])
 screenshot(p,out/'actual-headword-retained.png')
 run('lookup 苹果');result['chinese_to_wiki']=check(run('press tab'),'苹果',sources[2]);screenshot(p,out/'wiki-query-retained.png')
 wiki=run('press enter');assert 'WIKI_LOOKUP: 苹果' in wiki,wiki
 result['wiki_reader_to_english']=check(run('press tab'),'苹果',sources[0])
 run('lookup apple');run('press ctrl-f');result['selection_cancelled_on_switch']=check(run('press tab'),'apple',sources[1])
 run('lookup 苹果');run('press backspace');s=run('type ping');assert 'composition=ping ' in s,s
 result['uncommitted_composition_cleared']=check(run('press tab'),'苹果',sources[2])
 run('lookup apple');run('press clear');run('type zzzzzzzznotaword')
 result['missing_query_retained']=check(run('press tab'),'zzzzzzzznotaword',sources[1])
 run('press clear');result['empty_query_stays_empty']=check(run('press tab'),'',sources[2])
 run('lookup 苹果');check(run('press tab'),'苹果',sources[2]);screenshot(p,out/'final-wiki-query.png')
 final=run('status');result['final']=final;assert 'dropped=0' in final,final
 before=(out/'status-before.txt').read_text()
 for key in ['wifi_configured','volume']:
  assert re.search(r'\b'+key+r'=(\d+)',before)[1]==re.search(r'\b'+key+r'=(\d+)',final)[1],(key,final)
 result['passed']=True
(out/'device-check.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
print('Passed: both dictionary cycles retain query, reader carries actual headword, UTF-8 Chinese/wiki retained, stale selection/IME cleared, missing/empty queries retained, WiFi/volume preserved.')
