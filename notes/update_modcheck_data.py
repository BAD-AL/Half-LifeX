"""Refreshes the data block of modcheck.html from the sources: the Windows functions the XBE replaces
(Engine/common/pe_loader.c), the weapon events and user messages the built-in client knows (Client/client).
Run from anywhere:  python notes/update_modcheck_data.py"""
import re, os, json, datetime

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
page = os.path.join(root, "notes", "modcheck.html")

def read(p):
    return open(p, encoding="latin1").read()

shims = sorted(set(re.findall(r"SHIM_ENTRY\(\s*(\w+)\s*\)", read(os.path.join(root, "Engine", "common", "pe_loader.c")))) - {"name"})
events, messages = set(), set()
for d, _, names in os.walk(os.path.join(root, "Client", "client")):
    for n in names:
        if not n.endswith((".cpp", ".h")):
            continue
        t = read(os.path.join(d, n))
        events.update(re.findall(r'pfnHookEvent\(\s*"(events/[^"]+)"', t))
        messages.update(re.findall(r"HOOK_MESSAGE\(\s*(\w+)\s*\)", t))

messages.update(["ScreenShake", "ScreenFade", "SelAmmo"])
# ScreenShake and ScreenFade are handled inside the engine (cl_parse.c); SelAmmo is sent but unused by the stock client
data = {"shims": shims, "events": sorted(events), "messages": sorted(messages), "built": datetime.date.today().isoformat()}
block = "/*DATA-BEGIN*/" + chr(10) + "const OURS = " + json.dumps(data) + ";" + chr(10) + "/*DATA-END*/"
html = open(page, encoding="utf-8", newline="").read()
new = re.sub(r"/\*DATA-BEGIN\*/.*?/\*DATA-END\*/", lambda m: block.replace(chr(10), chr(13) + chr(10)), html, flags=re.S)
open(page, "w", encoding="utf-8", newline="").write(new)
print("shims %d, events %d, messages %d" % (len(shims), len(events), len(messages)))
