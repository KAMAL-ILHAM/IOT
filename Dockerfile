FROM python:3.10-slim

# Instal dependensi sistem untuk kompilasi dlib dan OpenCV
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    cmake \
    git \
    libopenblas-dev \
    liblapack-dev \
    libgl1 \
    libglib2.0-0 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

# Salin requirements dari backend dan cv lalu instal
COPY backend/requirements.txt ./backend/requirements.txt
COPY cv/requirements.txt ./cv/requirements.txt

RUN pip install --no-cache-dir --upgrade pip "setuptools<70" wheel && \
    pip install --no-cache-dir -r backend/requirements.txt && \
    pip install --no-cache-dir -r cv/requirements.txt psycopg2-binary dlib face_recognition git+https://github.com/ageitgey/face_recognition_models

# Salin seluruh folder proyek (backend, cv, ml)
COPY backend ./backend
COPY cv ./cv
COPY ml ./ml

# Masuk ke folder backend dan jalankan FastAPI
WORKDIR /app/backend
EXPOSE 8000

CMD ["sh", "-c", "uvicorn main:app --host 0.0.0.0 --port ${PORT:-8000}"]