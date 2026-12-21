"""Observe DAP packets crossing the iframe boundary in browser tests."""


def observe_dap(page):
    # Share the existing VM fixture assertions with the desktop record tests.
    # Only DAP packets may carry debugger data between the player and Qt.
    page.evaluate(r"""() => {
        window.events = [];
        window.dapStops = [];
        if (window.dapObserver) return;
        window.dapObserver = true;
        const sequence = new WeakMap();
        const record = (...fields) => events.push(['@dbg', ...fields].join('\t'));
        addEventListener('message', ({origin,source,data}) => {
            if (origin !== location.origin || !source) return;
            if (data?.text?.startsWith('@dbg\t')) throw Error('Raw debugger traffic');
            const p = data?.dap;
            if (!p) return;
            if (p.seq !== (sequence.get(source) || 0) + 1) throw Error('DAP packet sequence');
            sequence.set(source,p.seq);
            if (p.type === 'response') {
                if (!p.success) throw Error(p.message);
                if (p.command === 'initialize' && p.body.bennuStudio !== 1) throw Error('Missing profile');
                return;
            }
            const b = p.body;
            if (p.event === 'output') events.push(b.output.replace(/\n$/, ''));
            if (p.event === 'bennu/telemetry') {
                for (const row of b.records) record(...row);
            }
            if (p.event !== 'stopped') return;
            dapStops.push(b);
            if (b.reason === 'exception') record('FAULT', b.text);
            if (b.reason === 'pause') record('M');
            const v = b.bennu;
            record('B',v.source.path,v.line);
            for (const t of v.threads || []) record('P',t.name,t.id,t.status);
            for (const f of v.stackFrames || []) record('F',f.name,f.id,f.source.path,f.line);
            for (const row of v.metadata || []) record(...row);
            for (const item of v.variables || []) record('V',item.scope,item.name,item.value);
            record('E');
        });
    }""")


if __name__ == "__main__":
    from playwright.sync_api import sync_playwright

    with sync_playwright() as pw:
        browser = pw.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
        page = browser.new_page()
        page.set_default_timeout(15000)
        errors = []
        page.on("pageerror", lambda e: errors.append(e.stack))
        page.goto("http://127.0.0.1:8175/bennu/dap.js")
        page.evaluate("""async () => {
          const {launch} = await import('./runner.js');
          const source = 'demo.prg';
          const code = `program demo;
import "mod_say";
global int score;
begin
 score = 1;
 score += 2;
 score *= 3;
 say(score);
end
`;
          window.messages = [];
          window.sequence = 0;
          window.session = launch({source, debug:true, run:true, files:{[source]: btoa(code)}},
            (type, data) => {
              if (type === 3 && data) messages.push(JSON.parse(data));
              else if (type === 3) window.ready = true;
              else if (type === 2) window.exitCode = data;
            });
        }""")
        page.wait_for_function("window.ready === true")

        def request(command, **arguments):
            seq = page.evaluate("""([command, args]) => {
                session.request(false, {seq:++sequence, type:'request', command, arguments:args});
                return sequence;
            }""", [command, arguments])
            page.wait_for_function("seq => messages.some(p=>p.request_seq===seq)", arg=seq)
            response = page.evaluate("seq => messages.find(p=>p.request_seq===seq)", seq)
            assert response["command"] == command and response["success"], response
            return response["body"]

        def event(name):
            page.wait_for_function("name => messages.some(p=>p.event===name)", arg=name)
            return page.evaluate("""name => messages.splice(
                messages.findIndex(p=>p.event===name),1)[0].body""", name)

        def stop(line, score):
            body = event("stopped")
            view = body["bennu"]
            assert view["source"]["path"] == "demo.prg" and view["line"] == line, view
            assert view["threads"] and view["stackFrames"]
            assert any(v["name"] == "SCORE" and v["value"] == str(score)
                       for v in view["variables"]), view
            return body

        assert request("initialize", adapterID="bennugd")["bennuStudio"] == 1
        request("launch", program="program.dcb", bennuStudio=1, stopOnEntry=True)
        event("initialized")
        request("configurationDone")
        entry = stop(5, 0)
        assert entry["reason"] == "entry"
        tid = entry["threadId"]
        request("setBreakpoints", source={"path": "demo.prg"}, breakpoints=[{"line": 7}])
        request("continue", threadId=tid)
        assert stop(7, 3)["reason"] == "breakpoint"
        request("stepBack", threadId=tid)
        stop(6, 1)
        request("setBreakpoints", source={"path": "demo.prg"}, breakpoints=[])
        request("next", threadId=tid)
        stop(7, 3)
        request("bennu/editVariable", scope="global", name="SCORE", value="5")
        stop(7, 5)
        request("bennu/toggleDataBreakpoint", scope="global", name="SCORE")
        stop(7, 5)
        request("continue", threadId=tid)
        assert stop(8, 15)["reason"] == "data breakpoint"
        request("continue", threadId=tid)
        assert event("exited")["exitCode"] == 0
        event("terminated")
        assert page.evaluate("messages.some(p=>p.event==='output' && p.body.output.trim()==='15')")
        page.evaluate("session.finish(0)")
        assert not errors, errors
        browser.close()
