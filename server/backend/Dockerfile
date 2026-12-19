FROM python:3.12-slim
WORKDIR /app
COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt
COPY app ./app
ENV PYTHONUNBUFFERED=1
EXPOSE 18443
CMD ["uvicorn", "app.main:app", "--host", "0.0.0.0", "--port", "18443", \
     "--ssl-keyfile", "/certs/server.key", "--ssl-certfile", "/certs/server.crt"]
