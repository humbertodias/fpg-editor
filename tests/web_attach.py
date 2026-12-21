"""Pair a stdio DAP client to a running Qt WebAssembly game in Chrome."""
import json
import subprocess
import sys
import threading
from pathlib import Path
from playwright.sync_api import sync_playwright
from web_dap import observe_dap

bridge = Path(sys.argv[1] if len(sys.argv)>1 else '../BennuGD64/tools/vscode/web-attach.js')
source = b"""program demo;
global int score; int items[3];
begin
    score = 1;
    loop
        score += 1;
        score += 2;
        score += 3;
        frame;
    end
end
"""


class Client:
    def __enter__(self):
        self.proc = subprocess.Popen(['node',bridge], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=subprocess.PIPE)
        self.timeout = threading.Timer(35, self.proc.kill)
        self.timeout.start()
        self.seq = 0
        self.events = []
        return self

    def __exit__(self, *args):
        self.timeout.cancel()
        self.proc.kill()
        self.proc.wait()

    def send(self, command, **args):
        self.seq += 1
        data = json.dumps(dict(type='request',seq=self.seq,command=command,arguments=args)).encode()
        self.proc.stdin.write(f'Content-Length: {len(data)}\r\n\r\n'.encode() + data)
        self.proc.stdin.flush()

    def receive(self):
        header = self.proc.stdout.readline()
        assert header.startswith(b'Content-Length:'), self.proc.stderr.read()
        assert self.proc.stdout.readline() == b'\r\n'
        return json.loads(self.proc.stdout.read(int(header.split(b':')[1])))

    def response(self, expected=True):
        while True:
            p = self.receive()
            if p['type'] == 'event':
                self.events.append(p)
                continue
            assert p['request_seq'] == self.seq and p['success'] == expected, p
            return p['body']

    def request(self, command, **args):
        self.send(command, **args)
        return self.response()

    def event(self, name):
        while True:
            p = self.events.pop(0) if self.events else self.receive()
            if p.get('event') == name:
                return p['body']
            assert p.get('event') in ['continued','output'], p


with sync_playwright() as pw:
    browser = pw.chromium.launch(channel='chrome', args=['--enable-unsafe-swiftshader'])
    page = browser.new_page(viewport={'width':1280,'height':800})
    page.set_default_timeout(12000)
    errors = []
    page.on('pageerror',lambda err:errors.append(err.stack))
    page.add_init_script('delete window.showOpenFilePicker')
    page.goto('http://127.0.0.1:8175/editor.html')
    page.wait_for_timeout(3200)
    with page.expect_file_chooser() as picker:
        page.mouse.click(38,50)
        page.wait_for_timeout(200)
        page.mouse.click(126,84)
    picker.value.set_files({'name':'demo.prg','mimeType':'text/plain','buffer':source})
    page.wait_for_timeout(800)
    observe_dap(page)
    page.keyboard.press('F5')
    page.wait_for_function('dapStops.length===1')
    page.keyboard.press('F5')
    page.wait_for_timeout(500)
    page.mouse.click(353,220)
    for attempt in range(2):
        with Client() as client:
            capabilities = client.request('initialize',adapterID='bennugd')
            for feature in ('SetVariable','ConditionalBreakpoints','HitConditionalBreakpoints',
                            'LogPoints','DataBreakpoints','StepBack'):
                assert capabilities['supports'+feature]
            client.send('attach', webRoot=str(Path.cwd()))
            code = client.proc.stderr.readline().decode().strip().split()[-1]
            if not attempt:
                assert page.evaluate("""code => new Promise(resolve=>{
                    const ws=new WebSocket('ws://127.0.0.1:'+code.split('.')[0]+'/dap','div-wrong');
                    ws.onopen=()=>resolve(false);
                    ws.onerror=()=>resolve(true);
                })""",code)
            page.once('dialog',lambda dialog:dialog.accept(code))
            page.keyboard.press('Alt+Shift+d')
            page.wait_for_function('fpgBennu.stop.external.connected()')
            client.response()
            client.event('initialized')
            bp = client.request('setBreakpoints',source={'path':str(Path.cwd()/'demo.prg')},
                                breakpoints=[{'line':6}])
            assert bp['breakpoints'][0]['verified']
            assert client.request('setDataBreakpoints',breakpoints=[])['breakpoints']==[]
            client.request('configurationDone')
            stop = client.event('stopped')
            pid = stop['threadId']
            assert client.request('threads')['threads']
            client.request('continue',threadId=pid)
            assert client.event('stopped')['reason'] == 'breakpoint'
            top = client.request('stackTrace',threadId=pid)['stackFrames'][0]
            assert top['line']==6 and Path(top['source']['path']) == Path.cwd()/'demo.prg'
            scopes = client.request('scopes',frameId=top['id'])['scopes']
            ref = next(s['variablesReference'] for s in scopes if s['name']=='global')
            values = client.request('variables',variablesReference=ref)['variables']
            score = next(v['value'] for v in values if v['name']=='SCORE')
            assert client.request('evaluate',expression='score',frameId=top['id'])['result']==score
            if not attempt:
                def global_scope():
                    top = client.request('stackTrace',threadId=pid)['stackFrames'][0]
                    groups = client.request('scopes',frameId=top['id'])['scopes']
                    return next(s['variablesReference'] for s in groups if s['name']=='global')

                def evaluate(expression):
                    return client.request('evaluate',expression=expression,context='watch')['result']

                def edit(name, value):
                    result = client.request('setVariable',variablesReference=ref,name=name,value=value)
                    assert result['value'] == value, result

                edit('SCORE','10')
                edit('ITEMS[2]','5')
                client.send('setVariable',variablesReference=ref,name='SCORE',value='not-a-number')
                client.response(False)
                assert evaluate('score') == '10'
                client.send('evaluate',expression='score / 0')
                client.response(False)
                assert evaluate('global.items[score % 4] * (score + 2)') == '60'
                assert evaluate('score > 9 && score < 20') == '1'
                location = dict(source={'path':str(Path.cwd()/'demo.prg')})
                rules = client.request('setBreakpoints',**location,breakpoints=[
                    {'line':6,'logMessage':'score={score}, double={score * 2}'},
                    {'line':6,'condition':'score == 16','hitCondition':'==1'},
                    {'line':7,'condition':'score < 0'},
                    {'line':8,'logMessage':'passing {score}','hitCondition':'%2'},
                    {'line':8,'hitCondition':'bad'}])['breakpoints']
                assert not rules[-1]['verified']
                client.request('continue',threadId=pid)
                assert client.event('output')['output'].strip() == 'score=16, double=32'
                assert client.event('stopped')['hitBreakpointIds'] == [rules[1]['id']]
                ref = global_scope()
                info = client.request('dataBreakpointInfo',variablesReference=ref,name='SCORE')
                assert info['accessTypes'] == ['write'] and info['dataId']
                data = client.request('setDataBreakpoints',breakpoints=[
                    {'dataId':info['dataId'],'condition':'score >= 22','accessType':'write'}
                ])['breakpoints'][0]
                assert data['verified'], data
                client.request('continue',threadId=pid)
                assert client.event('output')['output'].strip() == 'passing 19'
                hit = client.event('stopped')
                assert hit['reason']=='data breakpoint' and hit['hitBreakpointIds']==[data['id']], hit
                assert evaluate('score') == '22'
                client.request('setDataBreakpoints',breakpoints=[])
                client.request('stepBack',threadId=pid)
                assert client.event('stopped')['reason']=='step'
                assert evaluate('score') == '19'
                client.request('reverseContinue',threadId=pid)
                hit = client.event('stopped')
                assert hit['hitBreakpointIds'] == [rules[1]['id']], hit
                assert evaluate('score') == '16'
                client.request('setBreakpoints',**location,breakpoints=[])
            client.request('next',threadId=pid)
            assert client.event('stopped')['reason']=='step'
            client.request('disconnect',terminateDebuggee=False)
            assert client.proc.wait(timeout=5)==0
            page.wait_for_function('!fpgBennu.stop.external.connected()')
            assert page.locator('iframe[title=BennuGD]').count()==1
    before = page.evaluate('dapStops.length')
    page.keyboard.press('F8')
    page.wait_for_function('n=>dapStops.length>n',arg=before)
    assert not errors, errors
    browser.close()
    print('Attach, remote edits, watches, source/data rules, logpoints, reverse and reattach passed')
