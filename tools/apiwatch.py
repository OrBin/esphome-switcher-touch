"""Stream entity state changes, events and switcher_mcu/touch logs from the device API."""
import asyncio, os, re, sys, time
from aioesphomeapi import APIClient

async def main():
    c = APIClient(sys.argv[1], 6053, None, noise_psk=os.environ["K"])
    await asyncio.wait_for(c.connect(login=True), 15)
    ents, _ = await c.list_entities_services()
    names = {e.key: e.name for e in ents}
    last = {}
    skip = {"Uptime", "WiFi signal", "Power raw"}
    def on_state(s):
        n = names.get(s.key, "?")
        v = getattr(s, "state", None)
        et = getattr(s, "event_type", None)
        if et: v = f"EVENT {et}"
        if n in skip or last.get(n) == v: return
        last[n] = v
        print(time.strftime("%H:%M:%S"), f"{n} = {v}", flush=True)
    c.subscribe_states(on_state)
    def on_log(m):
        t = re.sub(r"\x1b\[[0-9;]*m", "", m.message.decode(errors="replace"))
        if re.search(r"switcher_mcu|setup mode|Rebooting|Restarting", t) and not re.search(r"(?i)psk|password", t):
            print(time.strftime("%H:%M:%S"), "LOG", t.strip()[:160], flush=True)
    c.subscribe_logs(on_log, log_level=5)
    await asyncio.sleep(float(sys.argv[2]))
    await c.disconnect()

asyncio.run(main())
