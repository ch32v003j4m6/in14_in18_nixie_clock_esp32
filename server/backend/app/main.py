"""Сервис управления часами: регистрация часов, их статус и телеметрия (этап 1), команды и удалённые
настройки (этап 2), веб-панель.

Часы:
  1. POST /api/v1/register  {id, secret, model, fw, key}  — по HTTPS (сертификат своего УЦ).
     Первая регистрация id запоминает secret (доверие при первом подключении); дальше этот id
     принимается только с тем же secret. Бэкенд заводит в брокере учётную запись id / secret
     с правами только на свои темы clock/<id>/#.
  2. MQTT по TLS (порт 8883): clock/<id>/status — online / offline (offline публикует брокер, если
     часы пропали), clock/<id>/telemetry — JSON раз в минуту, clock/<id>/settings — настройки (сохраняемое).
  3. Команды: clock/<id>/cmd {id, cmd, values}; ответ — clock/<id>/resp {id, ok, err}, журнал — clock/<id>/log.
  4. Веб-интерфейс часов через сервер (proxy, свой порт): запрос — clock/<id>/webreq, ответ частями — clock/<id>/web.
     У каждых часов постоянная ссылка https://<сервер>:<PROXY_PORT>/c/<web_token> — её можно передавать.
Панель: https://<сервер>:18443/ (логин admin, пароль ADMIN_PASSWORD).
"""
import asyncio
import hashlib
import hmac
import json
import logging
import os
import re
import secrets
import sqlite3
import time
import uuid
from contextlib import asynccontextmanager
from pathlib import Path

import aiomqtt
from fastapi import Depends, FastAPI, HTTPException, Request
from fastapi.responses import HTMLResponse, RedirectResponse, Response, StreamingResponse
from fastapi.security import HTTPBasic, HTTPBasicCredentials
from pydantic import BaseModel, Field

log = logging.getLogger("clocks")
logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")

DB_PATH = os.environ.get("DB_PATH", "/data/clocks.db")
MQTT_HOST = os.environ.get("MQTT_HOST", "mosquitto")
MQTT_PORT = int(os.environ.get("MQTT_PORT", "1883"))
MQTT_ADMIN_USER = os.environ.get("MQTT_ADMIN_USER", "admin")
MQTT_ADMIN_PASSWORD = os.environ["MQTT_ADMIN_PASSWORD"]
ADMIN_USER = os.environ.get("ADMIN_USER", "admin")
ADMIN_PASSWORD = os.environ["ADMIN_PASSWORD"]
REGISTRATION_KEY = os.environ.get("REGISTRATION_KEY", "")

ID_RE = re.compile(r"^[0-9a-f]{12}$")        # MAC ESP32 без разделителей
SECRET_RE = re.compile(r"^[0-9a-f]{32}$")    # 128 бит, генерирует сами часы
DYNSEC = "$CONTROL/dynamic-security/v1"

# ---------- база ----------
db = sqlite3.connect(DB_PATH, check_same_thread=False)
db.row_factory = sqlite3.Row
db.execute("""CREATE TABLE IF NOT EXISTS clocks (
  id TEXT PRIMARY KEY,
  secret_hash TEXT NOT NULL,
  model TEXT, fw TEXT, name TEXT DEFAULT '',
  created INTEGER, last_seen INTEGER, online INTEGER DEFAULT 0,
  public_ip TEXT, telemetry TEXT)""")
for col in ("settings TEXT", "settings_at INTEGER",   # этап 2
            "web_token TEXT"):                         # постоянная ссылка на веб-интерфейс часов
    try:
        db.execute("ALTER TABLE clocks ADD COLUMN " + col)
    except sqlite3.OperationalError:
        pass


def new_web_token() -> str:
    return secrets.token_urlsafe(12)   # 16 символов, 96 бит


db.execute("CREATE UNIQUE INDEX IF NOT EXISTS clocks_web_token ON clocks (web_token)")
for (cid,) in db.execute("SELECT id FROM clocks WHERE web_token IS NULL OR web_token = ''").fetchall():
    db.execute("UPDATE clocks SET web_token = ? WHERE id = ?", (new_web_token(), cid))
db.commit()

COMMANDS = {"get", "set", "log", "reboot", "ntp", "weather", "clean", "clean_stop", "anim_defaults"}

# прошивка с сервера: файл из панели лежит здесь, часы скачивают его по одноразовому коду (действует FW_TTL)
FW_DIR = Path(DB_PATH).parent / "firmware"
FW_TTL = 15 * 60
FW_MAX = 1966080                      # раздел приложения min_spiffs
FW_MARK_RE = re.compile(rb"NIXIE_FW_MODEL=([A-Za-z0-9-]{1,16});")   # маркер модели в образе (cloud.h)
fw_tokens: dict[str, tuple[Path, float, str]] = {}
CMD_TIMEOUT = 10


def secret_hash(secret: str) -> str:
    return hashlib.sha256(secret.encode()).hexdigest()


def get_clock(cid: str):
    return db.execute("SELECT * FROM clocks WHERE id = ?", (cid,)).fetchone()


# ---------- брокер ----------
class Broker:
    """Одно соединение бэкенда с брокером: подписка на темы часов и команды динамической безопасности."""

    def __init__(self):
        self.client: aiomqtt.Client | None = None
        self.pending: dict[str, asyncio.Future] = {}
        self.waiting: dict[str, asyncio.Future] = {}   # ответы часов на команды: "resp:<id>", "log:<id>"
        self.web: dict[str, dict] = {}                  # ответы веб-интерфейса часов в сборке: rid -> {parts, fut}
        self.web_locks: dict[str, asyncio.Lock] = {}    # часы выполняют по одному запросу
        self.ready = asyncio.Event()

    async def run(self):
        while True:
            try:
                async with aiomqtt.Client(MQTT_HOST, MQTT_PORT, username=MQTT_ADMIN_USER,
                                          password=MQTT_ADMIN_PASSWORD, identifier="backend") as c:
                    self.client = c
                    await c.subscribe(DYNSEC + "/response")
                    reader = asyncio.create_task(self.read(c))
                    self.ready.set()
                    # admin после «dynsec init» управляет только безопасностью: дать ему темы часов
                    # (подписка на статус и телеметрию; публикация — команды этапа 2). Повторно — «уже есть», не ошибка.
                    # В первый раз брокер после смены прав роли отключает admin — переподключение через 5 с
                    await self.dynsec([
                        {"command": "addRoleACL", "rolename": "admin", "acltype": "subscribePattern",
                         "topic": "clock/#", "allow": True},
                        {"command": "addRoleACL", "rolename": "admin", "acltype": "publishClientSend",
                         "topic": "clock/#", "allow": True},
                    ])
                    await c.subscribe("clock/+/status", qos=1)
                    await c.subscribe("clock/+/telemetry")
                    await c.subscribe("clock/+/settings", qos=1)
                    await c.subscribe("clock/+/resp", qos=1)
                    await c.subscribe("clock/+/log", qos=1)
                    await c.subscribe("clock/+/web")
                    log.info("MQTT connected")
                    try:
                        await reader
                    finally:
                        reader.cancel()
            except aiomqtt.MqttError as e:
                log.warning("MQTT: %s, reconnect in 5 s", e)
            self.ready.clear()
            self.client = None
            for f in self.pending.values():
                if not f.done():
                    f.set_exception(RuntimeError("broker disconnected"))
            self.pending.clear()
            await asyncio.sleep(5)

    async def read(self, c: aiomqtt.Client):
        async for m in c.messages:
            self.on_message(str(m.topic), bytes(m.payload))

    def on_message(self, topic: str, payload: bytes):
        if topic == DYNSEC + "/response":
            try:
                for r in json.loads(payload).get("responses", []):
                    f = self.pending.pop(r.get("correlationData", ""), None)
                    if f and not f.done():
                        f.set_result(r)
            except ValueError:
                pass
            return
        parts = topic.split("/")
        if len(parts) != 3 or not ID_RE.match(parts[1]) or not get_clock(parts[1]):
            return
        cid, kind, now = parts[1], parts[2], int(time.time())
        if kind == "web":
            if len(payload) < 19:
                return
            st = self.web.get(payload[:16].decode("ascii", "replace"))
            if not st or st["cid"] != cid or st["fut"].done():
                return
            seq, flag = payload[16] << 8 | payload[17], payload[18]
            if flag == 2:
                st["fut"].set_exception(RuntimeError(payload[19:].decode("utf-8", "replace")))
                return
            st["parts"][seq] = payload[19:]
            st.setdefault("first", time.monotonic())
            if flag == 1:
                st["last"] = seq
            if st.get("last") is not None and len(st["parts"]) == st["last"] + 1:
                st["fut"].set_result(b"".join(st["parts"][i] for i in range(st["last"] + 1)))
            return
        if kind == "status":
            online = 1 if payload == b"online" else 0
            db.execute("UPDATE clocks SET online = ?, last_seen = ? WHERE id = ?", (online, now, cid))
            log.info("clock %s %s", cid, "online" if online else "offline")
        elif kind in ("resp", "log"):
            try:
                r = json.loads(payload)
            except ValueError:
                return
            f = self.waiting.pop(f"{kind}:{cid}:{r.get('id', '')}", None)
            if f and not f.done():
                f.set_result(r)
            return
        elif kind == "settings":
            if not payload:
                return
            try:
                s = json.loads(payload)
            except ValueError:
                return
            db.execute("UPDATE clocks SET settings = ?, settings_at = ? WHERE id = ?", (json.dumps(s), now, cid))
        elif kind == "telemetry":
            try:
                t = json.loads(payload)
            except ValueError:
                return
            db.execute("UPDATE clocks SET telemetry = ?, last_seen = ?, online = 1, fw = COALESCE(?, fw), "
                       "model = COALESCE(?, model) WHERE id = ?",
                       (json.dumps(t), now, t.get("fw"), t.get("model"), cid))
        db.commit()

    async def dynsec(self, commands: list[dict]) -> list[dict]:
        """Выполнить команды динамической безопасности; ответы — в том же порядке."""
        await asyncio.wait_for(self.ready.wait(), 10)
        futs = []
        for cmd in commands:
            corr = uuid.uuid4().hex
            cmd["correlationData"] = corr
            f = asyncio.get_running_loop().create_future()
            self.pending[corr] = f
            futs.append(f)
        await self.client.publish(DYNSEC, json.dumps({"commands": commands}))
        return await asyncio.wait_for(asyncio.gather(*futs), 10)

    async def allow_clock(self, cid: str, secret: str):
        """Учётная запись часов в брокере: логин = id, пароль = secret, права — только clock/<id>/#."""
        role, topic = "clock-" + cid, f"clock/{cid}/#"
        res = await self.dynsec([
            {"command": "createRole", "rolename": role},
            {"command": "addRoleACL", "rolename": role, "acltype": "publishClientSend", "topic": topic, "allow": True},
            {"command": "addRoleACL", "rolename": role, "acltype": "subscribePattern", "topic": topic, "allow": True},
            {"command": "createClient", "username": cid, "password": secret, "roles": [{"rolename": role}]},
        ])
        if res[3].get("error"):   # уже есть — обновить пароль и роль
            res2 = await self.dynsec([
                {"command": "setClientPassword", "username": cid, "password": secret},
                {"command": "addClientRole", "username": cid, "rolename": role},
            ])
            if res2[0].get("error"):
                raise RuntimeError("dynsec: " + res2[0]["error"])

    async def command(self, cid: str, cmd: str, values: dict | None = None) -> dict:
        """Отправить команду часам и дождаться ответа (для log — и самого журнала)."""
        if not self.client:
            raise HTTPException(503, "broker is not connected")
        rid = uuid.uuid4().hex[:16]
        loop = asyncio.get_running_loop()
        resp = self.waiting[f"resp:{cid}:{rid}"] = loop.create_future()
        logf = None
        if cmd == "log":
            logf = self.waiting[f"log:{cid}:{rid}"] = loop.create_future()
        msg = {"id": rid, "cmd": cmd}
        if values is not None:
            msg["values"] = values
        try:
            await self.client.publish(f"clock/{cid}/cmd", json.dumps(msg, ensure_ascii=False), qos=1)
            r = await asyncio.wait_for(resp, CMD_TIMEOUT)
            if logf and r.get("ok"):
                r["log"] = await asyncio.wait_for(logf, CMD_TIMEOUT)
            return r
        except asyncio.TimeoutError:
            raise HTTPException(504, "clock did not answer")
        finally:
            self.waiting.pop(f"resp:{cid}:{rid}", None)
            self.waiting.pop(f"log:{cid}:{rid}", None)

    async def web_request(self, cid: str, method: str, path: str, cookie: str, ctype: str, body: str) -> bytes:
        """HTTP-запрос к веб-интерфейсу часов; результат — сырой HTTP-ответ часов."""
        if not self.client:
            raise HTTPException(503, "broker is not connected")
        lock = self.web_locks.setdefault(cid, asyncio.Lock())
        async with lock:
            rid = uuid.uuid4().hex[:16]
            fut = asyncio.get_running_loop().create_future()
            self.web[rid] = {"cid": cid, "parts": {}, "fut": fut}
            try:
                msg = {"r": rid, "m": method, "p": path, "c": cookie, "t": ctype, "b": body}
                t0 = time.monotonic()
                await self.client.publish(f"clock/{cid}/webreq", json.dumps(msg, ensure_ascii=False), qos=1)
                raw = await asyncio.wait_for(fut, 25)
                st = self.web[rid]
                log.debug("web %s %s %s: %d bytes, %d parts, first part %.2f s, total %.2f s", cid, method, path[:40],
                         len(raw), len(st["parts"]), st.get("first", t0) - t0, time.monotonic() - t0)
                return raw
            except asyncio.TimeoutError:
                raise HTTPException(504, "clock did not answer")
            except RuntimeError as e:
                raise HTTPException(502, f"clock: {e}")
            finally:
                self.web.pop(rid, None)

    async def remove_clock(self, cid: str):
        await self.dynsec([{"command": "deleteClient", "username": cid},
                           {"command": "deleteRole", "rolename": "clock-" + cid}])
        # снять сохранённый статус, чтобы удалённые часы не числились онлайн
        await self.client.publish(f"clock/{cid}/status", b"", qos=1, retain=True)
        await self.client.publish(f"clock/{cid}/settings", b"", qos=1, retain=True)


broker = Broker()


@asynccontextmanager
async def lifespan(app: FastAPI):
    task = asyncio.create_task(broker.run())
    yield
    task.cancel()


app = FastAPI(lifespan=lifespan, docs_url=None, redoc_url=None, openapi_url=None)

# ---------- регистрация часов ----------
class RegisterReq(BaseModel):
    id: str
    secret: str
    model: str = Field("", max_length=16)
    fw: str = Field("", max_length=40)
    key: str = Field("", max_length=64)


@app.post("/api/v1/register")
async def register(req: RegisterReq, request: Request):
    if not ID_RE.match(req.id) or not SECRET_RE.match(req.secret):
        raise HTTPException(400, "bad id or secret")
    if REGISTRATION_KEY and not hmac.compare_digest(req.key.encode(), REGISTRATION_KEY.encode()):
        log.warning("register %s from %s: wrong key", req.id, request.client.host)
        await asyncio.sleep(1)
        raise HTTPException(403, "wrong key")
    h = secret_hash(req.secret)
    row = get_clock(req.id)
    if row and not hmac.compare_digest(row["secret_hash"], h):
        log.warning("register %s from %s: secret mismatch", req.id, request.client.host)
        raise HTTPException(409, "id is bound to another secret")
    await broker.allow_clock(req.id, req.secret)
    now, ip = int(time.time()), request.client.host
    if row:
        db.execute("UPDATE clocks SET model = ?, fw = ?, public_ip = ?, last_seen = ? WHERE id = ?",
                   (req.model, req.fw, ip, now, req.id))
    else:
        db.execute("INSERT INTO clocks (id, secret_hash, model, fw, created, last_seen, public_ip, web_token) "
                   "VALUES (?, ?, ?, ?, ?, ?, ?, ?)", (req.id, h, req.model, req.fw, now, now, ip, new_web_token()))
        log.info("new clock %s (%s %s) from %s", req.id, req.model, req.fw, ip)
    db.commit()
    return {"ok": True, "mqtt_port": 8883}


# ---------- панель ----------
security = HTTPBasic()


async def admin(cred: HTTPBasicCredentials = Depends(security)):
    ok_user = hmac.compare_digest(cred.username.encode(), ADMIN_USER.encode())
    ok_pass = hmac.compare_digest(cred.password.encode(), ADMIN_PASSWORD.encode())
    if not (ok_user and ok_pass):
        await asyncio.sleep(1)   # замедлить перебор
        raise HTTPException(401, "unauthorized", headers={"WWW-Authenticate": "Basic"})


@app.get("/", response_class=HTMLResponse, dependencies=[Depends(admin)])
async def panel():
    return (Path(__file__).parent / "panel.html").read_text(encoding="utf-8")


@app.get("/api/v1/clocks", dependencies=[Depends(admin)])
async def clocks():
    out = []
    for r in db.execute("SELECT * FROM clocks ORDER BY created"):
        d = dict(r)
        d.pop("secret_hash")
        d["telemetry"] = json.loads(d["telemetry"]) if d["telemetry"] else {}
        d["settings"] = json.loads(d["settings"]) if d["settings"] else None
        out.append(d)
    return {"now": int(time.time()), "clocks": out}


class NameReq(BaseModel):
    name: str = Field("", max_length=40)


@app.post("/api/v1/clocks/{cid}/name", dependencies=[Depends(admin)])
async def set_name(cid: str, req: NameReq):
    if not get_clock(cid):
        raise HTTPException(404)
    db.execute("UPDATE clocks SET name = ? WHERE id = ?", (req.name.strip(), cid))
    db.commit()
    return {"ok": True}


@app.delete("/api/v1/clocks/{cid}", dependencies=[Depends(admin)])
async def delete_clock(cid: str):
    """Удалить часы: учётная запись в брокере снимается, id можно зарегистрировать заново."""
    if not get_clock(cid):
        raise HTTPException(404)
    await broker.remove_clock(cid)
    db.execute("DELETE FROM clocks WHERE id = ?", (cid,))
    db.commit()
    log.info("clock %s deleted", cid)
    return {"ok": True}


class CmdReq(BaseModel):
    cmd: str
    values: dict | None = None


@app.post("/api/v1/clocks/{cid}/cmd", dependencies=[Depends(admin)])
async def clock_cmd(cid: str, req: CmdReq):
    """Команда часам: get, set {values}, log, reboot, ntp, weather, clean, clean_stop, anim_defaults.
    Ответ часов: {ok, err?, applied?}; для log — ещё log: {now, lines: [[мс, уровень, текст], ...]}."""
    row = get_clock(cid)
    if not row:
        raise HTTPException(404)
    if req.cmd not in COMMANDS:
        raise HTTPException(400, "unknown command")
    if req.cmd == "set" and not req.values:
        raise HTTPException(400, "values required")
    if not row["online"]:
        raise HTTPException(409, "clock is offline")
    r = await broker.command(cid, req.cmd, req.values if req.cmd == "set" else None)
    log.info("clock %s: %s -> %s", cid, req.cmd, "ok" if r.get("ok") else r.get("err"))
    return r


# ---------- прошивка с сервера ----------
def fw_cleanup():
    now = time.time()
    for tok, (path, exp, _cid) in list(fw_tokens.items()):
        if exp < now:
            fw_tokens.pop(tok, None)
            path.unlink(missing_ok=True)
    if FW_DIR.exists():   # файлы прошлых запусков сервера
        live = {p for p, _e, _c in fw_tokens.values()}
        for p in FW_DIR.glob("*.bin"):
            if p not in live and p.stat().st_mtime < now - FW_TTL:
                p.unlink(missing_ok=True)


@app.post("/api/v1/clocks/{cid}/firmware", dependencies=[Depends(admin)])
async def clock_firmware(cid: str, request: Request):
    """Прошить часы: тело запроса — файл firmware.bin. Проверка образа и модели, затем команда ota:
    часы сами скачают файл по одноразовому коду (GET /api/v1/fw/<код>) и перезагрузятся."""
    row = get_clock(cid)
    if not row:
        raise HTTPException(404)
    if not row["online"]:
        raise HTTPException(409, "clock is offline")
    data = await request.body()
    if not 65536 <= len(data) <= FW_MAX:
        raise HTTPException(400, f"неверный размер файла: {len(data)} байт")
    if data[0] != 0xE9:
        raise HTTPException(400, "это не файл прошивки ESP32 (firmware.bin)")
    marks = {m.decode() for m in FW_MARK_RE.findall(data)}
    model = row["model"] or ""
    if not marks:
        raise HTTPException(400, "в файле нет метки модели: прошивка старее прошивки с сервера или не от этих часов")
    if marks != {model}:
        raise HTTPException(400, f"прошивка для {', '.join(sorted(marks))}, а часы — {model}")
    fw_cleanup()
    tok = secrets.token_urlsafe(24)
    FW_DIR.mkdir(parents=True, exist_ok=True)
    path = FW_DIR / (tok + ".bin")
    path.write_bytes(data)
    fw_tokens[tok] = (path, time.time() + FW_TTL, cid)
    md5 = hashlib.md5(data).hexdigest()
    log.info("clock %s: firmware %d bytes md5 %s", cid, len(data), md5)
    try:
        r = await broker.command(cid, "ota", {"token": tok, "size": len(data), "md5": md5})
    except HTTPException:
        fw_tokens.pop(tok, None)
        path.unlink(missing_ok=True)
        raise
    if not r.get("ok"):
        fw_tokens.pop(tok, None)
        path.unlink(missing_ok=True)
    return r


@app.get("/api/v1/fw/{tok}")
async def fw_download(tok: str):
    """Файл прошивки для часов. Без пароля: код случайный, одноразовый и действует FW_TTL."""
    t = fw_tokens.get(tok)
    if not t or t[1] < time.time() or not t[0].exists():
        raise HTTPException(404)
    data = t[0].read_bytes()
    fw_tokens.pop(tok, None)
    t[0].unlink(missing_ok=True)
    cid = t[2]

    # частями, в темпе приёма: целиком (Response) файл сразу уходит в буфер соединения, и закрытие TLS ждёт
    # его отправки не дольше 30 с (ssl_shutdown_timeout asyncio) — на медленном канале до часов (~30 КБ/с)
    # передача обрывалась на ~80 %
    async def chunks():
        for i in range(0, len(data), 8192):
            yield data[i:i + 8192]
        log.info("clock %s: firmware sent", cid)

    log.info("clock %s: firmware download started", cid)
    return StreamingResponse(chunks(), media_type="application/octet-stream",
                             headers={"Content-Length": str(len(data))})


# ---------- веб-интерфейс часов через сервер (свой порт, PROXY_PORT) ----------
# Ссылки и запросы страниц часов — от корня (/GP_click, /info…), поэтому у прокси своё происхождение (порт).
# Вход без второго пароля: панель (владелец уже вошёл) выдаёт ссылку /_clock/<id>?t=<токен>, действующую
# 60 с, прокси меняет её на cookie сеанса (подпись HMAC, 12 ч) — дальше все пути уходят этим часам.
# Постоянная ссылка /c/<web_token> (своя у каждых часов, хранится в базе) — её можно передать другому
# человеку: открывает веб-интерфейс часов без пароля. Страницы часов идут под /c/<web_token>/… (в адресной
# строке остаётся полная ссылка); запросы скриптов страниц от корня относятся к часам по Referer, без него — по
# cookie сеанса (30 дней). «Новая ссылка» в панели меняет
# web_token: старая ссылка и все открытые сеансы этих часов (подпись сеанса включает web_token) перестают действовать.
# Сами часы запросы с сервера пускают без своего пароля (web_server.h, адрес 127.0.0.1).
proxy = FastAPI(docs_url=None, redoc_url=None, openapi_url=None)
PROXY_COOKIE = "nc_session"
PROXY_KEY = hashlib.sha256(b"nixie-proxy:" + MQTT_ADMIN_PASSWORD.encode()).digest()
PROXY_LINK_TTL = 60
PROXY_SESSION_TTL = 12 * 3600
PROXY_SHARE_TTL = 30 * 24 * 3600
WEB_TOKEN_RE = re.compile(r"^[A-Za-z0-9_-]{16}$")


def proxy_sign(kind: str, cid: str, exp: int, gen: str = "") -> str:
    sig = hmac.new(PROXY_KEY, f"{kind}:{cid}:{exp}:{gen}".encode(), hashlib.sha256).hexdigest()[:32]
    return f"{cid}.{exp}.{sig}"


def proxy_check(kind: str, token: str, gen_of=lambda cid: "") -> str | None:
    """id часов из действующего токена, иначе None; gen_of(cid) — то, что входило в подпись (web_token)."""
    try:
        cid, exp, _ = token.split(".")
        if not ID_RE.match(cid) or int(exp) < time.time():
            return None
    except ValueError:
        return None
    gen = gen_of(cid)
    if gen is None:
        return None
    return cid if hmac.compare_digest(token, proxy_sign(kind, cid, int(exp), gen)) else None


def clock_gen(cid: str) -> str | None:
    row = get_clock(cid)
    return (row["web_token"] or "") if row else None


def set_session_cookie(r: Response, row, ttl: int):
    r.set_cookie(PROXY_COOKIE, proxy_sign("session", row["id"], int(time.time()) + ttl, row["web_token"] or ""),
                 max_age=ttl, httponly=True, secure=True, samesite="lax")


def proxy_session(row, ttl: int) -> Response:
    """Cookie сеанса этих часов и переход на их главную страницу под постоянной ссылкой (/c/<код>/)."""
    r = RedirectResponse(f"/c/{row['web_token']}/" if row["web_token"] else "/", 303)
    set_session_cookie(r, row, ttl)
    return r


@app.post("/api/v1/clocks/{cid}/weblink", dependencies=[Depends(admin)])
async def web_link(cid: str):
    """Ссылка на веб-интерфейс часов на 60 с (путь на порту прокси)."""
    if not get_clock(cid):
        raise HTTPException(404)
    return {"path": "/_clock/" + cid + "?t=" + proxy_sign("link", cid, int(time.time()) + PROXY_LINK_TTL)}


@app.post("/api/v1/clocks/{cid}/webtoken", dependencies=[Depends(admin)])
async def new_web_link(cid: str):
    """Новая постоянная ссылка: старая и открытые по ней сеансы перестают действовать."""
    if not get_clock(cid):
        raise HTTPException(404)
    token = new_web_token()
    db.execute("UPDATE clocks SET web_token = ? WHERE id = ?", (token, cid))
    db.commit()
    log.info("clock %s: new web link", cid)
    return {"web_token": token}
PASS_HEADERS = {"content-type", "set-cookie", "location", "cache-control", "content-encoding", "content-disposition"}


NO_SESSION = "Ссылка устарела или сеанс закончился: откройте часы по их ссылке или из панели (кнопка «Веб-интерфейс часов»)."
BAD_SHARE = "Ссылка недействительна: её заменили на новую или часы удалены из сервиса."


@proxy.get("/_clock/{cid}")
async def proxy_select(cid: str, request: Request, t: str = ""):
    if proxy_check("link", t) != cid:
        await asyncio.sleep(1)   # замедлить перебор
        return HTMLResponse(NO_SESSION, 403)
    if not get_clock(cid):
        raise HTTPException(404, "no such clock")
    log.info("web UI of %s opened from %s", cid, request.client.host)
    return proxy_session(get_clock(cid), PROXY_SESSION_TTL)


def share_row(token: str):
    """Часы по коду постоянной ссылки, иначе None."""
    if not WEB_TOKEN_RE.match(token or ""):
        return None
    return db.execute("SELECT * FROM clocks WHERE web_token = ?", (token,)).fetchone()


# Адрес страницы, с которой пришёл запрос: /c/<код>/... — запросы скриптов страницы (/GP_update, /GP_click…)
# идут от корня, по нему видно, к каким часам они относятся (даже если в браузере открыто несколько часов).
REFERER_RE = re.compile(r"^https?://[^/]+/c/([A-Za-z0-9_-]{16})(?:[/?#]|$)")


def is_navigation(request: Request) -> bool:
    """Переход страницы в браузере (ссылка, адресная строка), а не запрос скрипта."""
    dest = request.headers.get("sec-fetch-dest")
    if dest:
        return dest == "document"
    return "text/html" in request.headers.get("accept", "")


@proxy.get("/c/{token}")
async def proxy_share(token: str, request: Request):
    row = share_row(token)
    if not row:
        await asyncio.sleep(1)   # замедлить перебор
        return HTMLResponse(BAD_SHARE, 403)
    log.info("web UI of %s opened by its link from %s", row["id"], request.client.host)
    return proxy_session(row, PROXY_SHARE_TTL)


@proxy.api_route("/c/{token}/{path:path}", methods=["GET", "POST"])
async def proxy_share_pass(token: str, path: str, request: Request):
    """Страницы часов под их постоянной ссылкой: в адресной строке остаётся /c/<код>/…"""
    row = share_row(token)
    if not row:
        await asyncio.sleep(1)
        return HTMLResponse(BAD_SHARE, 403)
    resp = await forward(row, path, request)
    if not proxy_check("session", request.cookies.get(PROXY_COOKIE, ""), clock_gen):
        set_session_cookie(resp, row, PROXY_SHARE_TTL)   # запасной путь для запросов без Referer
    return resp


@proxy.api_route("/{path:path}", methods=["GET", "POST"])
async def proxy_pass(path: str, request: Request):
    m = REFERER_RE.match(request.headers.get("referer", ""))
    row = share_row(m.group(1)) if m else None
    if not row:
        cid = proxy_check("session", request.cookies.get(PROXY_COOKIE, ""), clock_gen)
        row = get_clock(cid) if cid else None
    if not row:
        return HTMLResponse(NO_SESSION, 403)
    if request.method == "GET" and row["web_token"] and is_navigation(request):
        # переход по ссылке страницы (/info, /settings…) — на тот же путь под постоянной ссылкой часов
        q = ("?" + request.url.query) if request.url.query else ""
        return RedirectResponse(f"/c/{row['web_token']}/{path}{q}", 303)
    return await forward(row, path, request)


async def forward(row, path: str, request: Request) -> Response:
    """Запрос — часам через брокер, их ответ — браузеру."""
    cid = row["id"]
    if not row["online"]:
        return HTMLResponse("Часы не в сети.", 503)
    body = await request.body()
    if len(body) > 1200:
        return HTMLResponse("Слишком большой запрос: через сервер нельзя загружать файлы и прошивку.", 413)
    url = "/" + path + (("?" + request.url.query) if request.url.query else "")
    cookie = "; ".join(f"{k}={v}" for k, v in request.cookies.items() if k not in (PROXY_COOKIE, "nc_clock"))
    try:
        raw = await broker.web_request(cid, request.method, url, cookie,
                                       request.headers.get("content-type", ""), body.decode("utf-8", "replace"))
    except HTTPException as e:
        return HTMLResponse(f"Часы не ответили ({e.detail}).", e.status_code)
    head, _, content = raw.partition(b"\r\n\r\n")
    lines = head.decode("latin-1").split("\r\n")
    try:
        status = int(lines[0].split()[1])
    except (IndexError, ValueError):
        return HTMLResponse("Неверный ответ часов.", 502)
    resp = Response(content, status)
    for ln in lines[1:]:
        k, _, v = ln.partition(":")
        k, v = k.strip().lower(), v.strip()
        if k not in PASS_HEADERS:
            continue
        if k == "location":
            v = re.sub(r"^https?://[^/]+", "", v) or "/"
            if v.startswith("/") and not v.startswith("/c/") and row["web_token"]:
                v = f"/c/{row['web_token']}{v}"
        if k == "set-cookie":
            resp.raw_headers.append((b"set-cookie", v.encode("latin-1")))
        else:
            resp.headers[k] = v
    return resp
