# The caregiver dashboard on Google Cloud Run. Built by deploy.ps1, which copies in only
# basestation/__init__.py, basestation/config.yaml and basestation/dashboard/.
FROM python:3.11-slim
ENV PYTHONUNBUFFERED=1 PIP_NO_CACHE_DIR=1
WORKDIR /app
COPY basestation/dashboard/requirements.txt .
RUN pip install -r requirements.txt
COPY basestation ./basestation
# Cloud Run sets $PORT (8080). Streamlit's websocket works on Cloud Run as is.
CMD streamlit run basestation/dashboard/app.py --server.port=${PORT:-8080} --server.address=0.0.0.0 \
    --server.headless=true --browser.gatherUsageStats=false
