"""Запуск бэкенда: порт для часов (сертификат своего УЦ) и, если задан PANEL_CERT, ещё два порта для
браузера с обычным сертификатом (например, Let's Encrypt): панель (PANEL_PORT) и веб-интерфейс часов через
сервер (PROXY_PORT). Один процесс: соединение с брокером и база общие."""
import asyncio
import os

import uvicorn

from app.main import app, proxy


async def main():
    servers = [uvicorn.Server(uvicorn.Config(
        app, host="0.0.0.0", port=int(os.environ.get("API_PORT", "18443")),
        ssl_certfile=os.environ["API_CERT"], ssl_keyfile=os.environ["API_KEY"]))]
    if os.environ.get("PANEL_CERT"):
        for a, port in ((app, os.environ.get("PANEL_PORT", "18444")), (proxy, os.environ.get("PROXY_PORT", "18445"))):
            servers.append(uvicorn.Server(uvicorn.Config(
                a, host="0.0.0.0", port=int(port),
                ssl_certfile=os.environ["PANEL_CERT"], ssl_keyfile=os.environ["PANEL_KEY"],
                lifespan="off")))   # фоновая задача брокера — одна, её запускает первый сервер
    await asyncio.gather(*(s.serve() for s in servers))


if __name__ == "__main__":
    asyncio.run(main())
