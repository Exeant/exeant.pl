import json, os, sqlite3, time, threading, urllib.request, urllib.error, csv, io
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlparse, parse_qs

ROOT = Path(__file__).resolve().parent
CFG_FILE = ROOT / "config.json"
DB_FILE = ROOT / "miner_history.sqlite3"
DEFAULT = {
  "poll_seconds": 5, "retention_days": 7, "power_price_pln_kwh": 1.15,
  "alert_hash_drop_pct": 20, "alert_asic_c": 75, "alert_vrm_c": 85, "esp32_ip": "",
  "telegram_bot_token": "", "telegram_chat_id": "",
  "miners": [
    {"name":"BITAXE GAMMA 602","ip":"192.168.1.119","enabled":True},
    {"name":"LUCKYAXE B101","ip":"192.168.1.160","enabled":True}
  ]
}
lock = threading.RLock()
latest = {}
last_alert = {}
def load_cfg():
    if not CFG_FILE.exists(): save_cfg(DEFAULT)
    try:
        data=json.loads(CFG_FILE.read_text(encoding="utf-8"))
        merged=DEFAULT.copy(); merged.update(data); return merged
    except Exception: return DEFAULT.copy()
def save_cfg(c):
    CFG_FILE.write_text(json.dumps(c,ensure_ascii=False,indent=2),encoding="utf-8")
def db():
    con=sqlite3.connect(DB_FILE,timeout=10)
    con.execute("CREATE TABLE IF NOT EXISTS samples(ts INTEGER,name TEXT,ip TEXT,hash_gh REAL,asic REAL,vrm REAL,power REAL,online INTEGER)")
    con.execute("CREATE INDEX IF NOT EXISTS idx_samples_ts ON samples(ts)")
    return con
def axeos(ip):
    req=urllib.request.Request(f"http://{ip}/api/system/info",headers={"User-Agent":"EXEANT-Miner-Monitor/2.0"})
    with urllib.request.urlopen(req,timeout=2.5) as r: d=json.loads(r.read().decode("utf-8"))
    def num(*keys):
        for k in keys:
            try:
                v=float(d.get(k))
                if v==v: return v
            except (TypeError,ValueError): pass
        return None
    return {"hash_gh":num("hashRate_10m","hashRate") or 0,"asic":num("temp"),"vrm":num("vrTemp"),"power":num("power")}
def telegram(msg,c):
    global last_alert
    token=c.get("telegram_bot_token",""); chat=c.get("telegram_chat_id","")
    if not token or not chat: return
    key=msg.split(":")[0]+":"+msg.split(":")[1].split()[0] if ":" in msg else msg[:40]
    now=int(time.time())
    if now-last_alert.get(key,0)<900: return
    last_alert[key]=now
    try:
        body=json.dumps({"chat_id":chat,"text":"EXEANT MINER MONITOR\n"+msg}).encode()
        req=urllib.request.Request(f"https://api.telegram.org/bot{token}/sendMessage",data=body,headers={"Content-Type":"application/json"})
        urllib.request.urlopen(req,timeout=5).read()
    except Exception as e: print("Telegram:",e,flush=True)
def poller():
    while True:
        c=load_cfg(); now=int(time.time()); rows=[]; active={}
        for m in c.get("miners",[]):
            if not m.get("enabled",True): continue
            name=str(m.get("name","Miner"))[:40]; ip=str(m.get("ip",""))
            item={"name":name,"ip":ip,"online":False,"hash_gh":0,"asic":None,"vrm":None,"power":None}
            try:
                item.update(axeos(ip)); item["online"]=True
            except Exception as e: item["error"]=str(e)[:100]
            rows.append(item); active[name]=item
            with lock:
                old=latest.get(name)
            if item["online"]:
                if old and old.get("online") and old.get("hash_gh",0)>0:
                    drop=(old["hash_gh"]-item["hash_gh"])/old["hash_gh"]*100
                    if drop>=float(c.get("alert_hash_drop_pct",20)): telegram(f"{name}: spadek hashrate o {drop:.0f}%",c)
                if item["asic"] is not None and item["asic"]>=float(c.get("alert_asic_c",75)): telegram(f"{name}: wysoka temperatura ASIC {item['asic']:.1f} C",c)
                if item["vrm"] is not None and item["vrm"]>=float(c.get("alert_vrm_c",85)): telegram(f"{name}: wysoka temperatura VRM {item['vrm']:.1f} C",c)
            elif old and old.get("online"): telegram(f"{name}: koparka OFFLINE",c)
            with lock: latest[name]=item
        try:
            con=db()
            for item in rows:
                con.execute("INSERT INTO samples VALUES(?,?,?,?,?,?,?,?)",(now,item["name"],item["ip"],item["hash_gh"],item["asic"],item["vrm"],item["power"],int(item["online"])))
            con.execute("DELETE FROM samples WHERE ts < ?",(now-int(c.get("retention_days",7))*86400,))
            con.commit(); con.close()
        except Exception as e: print("DB:",e,flush=True)
        time.sleep(max(2,int(c.get("poll_seconds",5))))
class Handler(BaseHTTPRequestHandler):
    def log_message(self,*a): pass
    def send(self,code,obj,typ="application/json; charset=utf-8"):
        b=obj if isinstance(obj,bytes) else (json.dumps(obj,ensure_ascii=False).encode() if typ.startswith("application/json") else str(obj).encode())
        self.send_response(code); self.send_header("Content-Type",typ); self.send_header("Content-Length",str(len(b))); self.send_header("Cache-Control","no-store"); self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        p=urlparse(self.path)
        if p.path=="/": return self.send(200,(ROOT/"index.html").read_bytes(),"text/html; charset=utf-8")
        if p.path=="/api/status":
            with lock: items=list(latest.values())
            online=sum(x["online"] for x in items); h=sum(x["hash_gh"] for x in items if x["online"])/1000
            power=sum(x["power"] or 0 for x in items if x["online"])
            return self.send(200,{"miners":items,"online":online,"total":len(items),"hash_th":h,"power_w":power,"eff_j_th":(power/h if h else None),"energy_kwh_day":power*24/1000,"energy_cost_pln_day":power*24/1000*float(load_cfg().get("power_price_pln_kwh",1.15))})
        if p.path=="/api/history":
            hours=min(168,max(1,int(parse_qs(p.query).get("hours",["24"])[0])))
            con=db(); data=con.execute("SELECT ts,name,hash_gh,asic,vrm,power,online FROM samples WHERE ts>? ORDER BY ts",(int(time.time())-hours*3600,)).fetchall();con.close()
            return self.send(200,[{"ts":r[0],"name":r[1],"hash_gh":r[2],"asic":r[3],"vrm":r[4],"power":r[5],"online":bool(r[6])} for r in data])
        if p.path=="/api/config":
            c=load_cfg(); c["telegram_bot_token"]="configured" if c.get("telegram_bot_token") else ""
            return self.send(200,c)
        if p.path=="/config-backup.json":\n            return self.send(200,json.dumps(load_cfg(),ensure_ascii=False,indent=2),"application/json; charset=utf-8")\n        if p.path=="/export.csv":
            con=db(); rows=con.execute("SELECT ts,name,ip,hash_gh,asic,vrm,power,online FROM samples ORDER BY ts DESC LIMIT 100000").fetchall();con.close()
            out=io.StringIO(); w=csv.writer(out);w.writerow(["timestamp","miner","ip","hashrate_GH_s","ASIC_C","VRM_C","power_W","online"]);w.writerows(rows)
            return self.send(200,out.getvalue(),"text/csv; charset=utf-8")
        return self.send(404,{"error":"not found"})
    def do_POST(self):
        if self.path!="/api/config": return self.send(404,{"error":"not found"})
        try:
            n=int(self.headers.get("Content-Length","0")); data=json.loads(self.rfile.read(n))
            c=load_cfg()
            for k in ["poll_seconds","retention_days","power_price_pln_kwh","alert_hash_drop_pct","alert_asic_c","alert_vrm_c","esp32_ip","telegram_chat_id","miners"]:
                if k in data: c[k]=data[k]
            if data.get("telegram_bot_token") not in (None,"","configured"): c["telegram_bot_token"]=data["telegram_bot_token"]
            save_cfg(c); return self.send(200,{"ok":True})
        except Exception as e: return self.send(400,{"ok":False,"error":str(e)})
def main():
    c=load_cfg(); print("EXEANT Miner Monitor 2.0 starting",flush=True)
    threading.Thread(target=poller,daemon=True).start()
    host=os.environ.get("EXEANT_HOST","0.0.0.0"); port=int(os.environ.get("EXEANT_PORT","8787"))
    print(f"Dashboard: http://<FIREBAT-IP>:{port}",flush=True)
    ThreadingHTTPServer((host,port),Handler).serve_forever()
if __name__=="__main__": main()
