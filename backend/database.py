"""Koneksi database (mendukung PostgreSQL/Neon lewat env DATABASE_URL dan SQLite lokal)."""
import os
from pathlib import Path

from sqlalchemy import create_engine, inspect, text
from sqlalchemy.orm import declarative_base, sessionmaker

BASE_DIR = Path(__file__).resolve().parent
DB_PATH = Path(os.getenv("DATABASE_PATH", BASE_DIR / "data" / "presensi.db")).resolve()

# Ambil DATABASE_URL dari environment (Neon PostgreSQL), atau fallback ke SQLite lokal
RAW_DB_URL = os.getenv("DATABASE_URL", "").strip()

if RAW_DB_URL:
    # SQLAlchemy 2.x mewajibkan prefix 'postgresql://' (bukan 'postgres://')
    if RAW_DB_URL.startswith("postgres://"):
        RAW_DB_URL = RAW_DB_URL.replace("postgres://", "postgresql://", 1)
    DATABASE_URL = RAW_DB_URL
    engine = create_engine(DATABASE_URL, pool_pre_ping=True)
else:
    DB_PATH.parent.mkdir(parents=True, exist_ok=True)
    DATABASE_URL = f"sqlite:///{DB_PATH.as_posix()}"
    engine = create_engine(DATABASE_URL, connect_args={"check_same_thread": False})

SessionLocal = sessionmaker(bind=engine, autoflush=False)
Base = declarative_base()


def get_db():
    """Dependency FastAPI: buka sesi DB per request, tutup setelah selesai."""
    db = SessionLocal()
    try:
        yield db
    finally:
        db.close()


def migrate():
    """Migrasi ringan untuk menambahkan kolom created_at jika belum ada."""
    insp = inspect(engine)
    if "students" in insp.get_table_names():
        cols = {c["name"] for c in insp.get_columns("students")}
        if "created_at" not in cols:
            col_type = "TIMESTAMP" if DATABASE_URL.startswith("postgresql") else "DATETIME"
            with engine.begin() as conn:
                conn.execute(text(f"ALTER TABLE students ADD COLUMN created_at {col_type}"))
                conn.execute(text("UPDATE students SET created_at = '1970-01-01 00:00:00'"))