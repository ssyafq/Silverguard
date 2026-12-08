# Dockerfile for deploying SilverGuard wifi_server.py to Google Cloud Run or Railway.
# Build from the repository root:
#   gcloud run deploy silverguard-voice --source . --region asia-southeast1 --allow-unauthenticated --memory 2Gi
FROM python:3.11-slim

# libsndfile1 is required by soundfile; libportaudio2 is required by sounddevice on Linux
RUN apt-get update && apt-get install -y --no-install-recommends libsndfile1 libportaudio2 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt

# Put the Whisper model inside the image, so a cold start loads it from disk instead of
# downloading it (~480 MB for "small") while the person waits for a reply.
# Only config.yaml is copied first: a code change reuses this layer, a new stt_model rebuilds it.
ENV HF_HOME=/app/hf_cache
COPY basestation/config.yaml ./basestation/config.yaml
RUN python -c "import yaml; from faster_whisper import download_model; \
m = yaml.safe_load(open('basestation/config.yaml', encoding='utf-8'))['voice']['stt_model']; \
print('Downloading Whisper model:', m, '->', download_model(m))"
# At run time, use the model in the image and never contact Hugging Face.
ENV HF_HUB_OFFLINE=1

COPY basestation ./basestation
COPY Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py ./Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py

ENV PYTHONUNBUFFERED=1
EXPOSE 8080

CMD ["python", "Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py"]
