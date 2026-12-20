FROM python:3.12-slim

# WeasyPrint needs Pango; lp talks to the host's CUPS through its mounted socket; ffmpeg turns
# the family's Telegram voice messages into WAV for the box.
RUN apt-get update \
    && apt-get install -y --no-install-recommends libpango-1.0-0 libpangoft2-1.0-0 libharfbuzz-subset0 \
       fonts-dejavu-core cups-client ffmpeg \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /opt/cubekid
COPY service/pyproject.toml service/
COPY service/cubekid_service service/cubekid_service
COPY content content
RUN pip install --no-cache-dir ./service

ENV CUBEKID_DB=/data/cubekid.sqlite3 \
    CUBEKID_CONTENT=/opt/cubekid/content \
    CUPS_SERVER=/run/cups/cups.sock
VOLUME /data
EXPOSE 8090
CMD ["uvicorn", "cubekid_service.app:create_app", "--factory", "--host", "0.0.0.0", "--port", "8090"]
