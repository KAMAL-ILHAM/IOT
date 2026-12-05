"""POST /register, POST /recognize, dan relay pratinjau kamera ESP32-CAM."""
import json
import re
import time
from typing import List

from fastapi import APIRouter, Depends, File, Form, UploadFile
from fastapi.responses import Response
from sqlalchemy.orm import Session

import face_service
import settings_service
from attendance_service import mark_today
from database import get_db
from errors import AppError
from models import Admin, Student
from schemas import ApiResponse, ok, student_out
from security import require_admin
from utils import read_image

router = APIRouter(tags=["Wajah"])

MAX_PHOTOS = 10  # batas foto per pendaftaran

# Menyimpan frame & hasil status terakhir dari alat ESP32-CAM di memori
_iot_state = {
    "image": None,
    "updated_at": 0.0,
    "status": "standby",  # standby | preview | loading | success | already | error
    "data": None,
    "error": None,
}

IOT_ACTIVE_TTL = 6.0  # otomatis kembali standby jika tidak ada aktivitas PIR > 6 detik


@router.post("/iot/preview")
async def upload_iot_preview(foto: UploadFile = File(...)):
    """Menerima frame pratinjau ringan dari ESP32-CAM saat sensor PIR mendeteksi gerakan."""
    raw = await foto.read()
    if raw:
        _iot_state["image"] = raw
        _iot_state["updated_at"] = time.time()
        if _iot_state["status"] == "standby":
            _iot_state["status"] = "preview"
            _iot_state["error"] = None
    return {"success": True}


@router.get("/iot/preview.jpg")
def get_iot_preview():
    """Mengembalikan gambar JPEG terbaru dari ESP32-CAM untuk ditampilkan di web."""
    if not _iot_state["image"] or (time.time() - _iot_state["updated_at"]) > IOT_ACTIVE_TTL:
        return Response(status_code=204)
    return Response(
        content=_iot_state["image"],
        media_type="image/jpeg",
        headers={"Cache-Control": "no-store, no-cache, must-revalidate"},
    )


@router.get("/iot/status")
def get_iot_status():
    """Status sensor PIR & hasil presensi terbaru dari ESP32-CAM untuk frontend."""
    aktif = (time.time() - _iot_state["updated_at"]) <= IOT_ACTIVE_TTL
    if not aktif:
        return {
            "active": False,
            "updated_at": _iot_state["updated_at"],
            "status": "standby",
            "data": None,
            "error": None,
        }
    return {
        "active": True,
        "updated_at": _iot_state["updated_at"],
        "status": _iot_state["status"],
        "data": _iot_state["data"],
        "error": _iot_state["error"],
    }


@router.post("/register", response_model=ApiResponse, status_code=201)
async def register(
    nama: str = Form(...),
    nim: str = Form(...),
    foto: List[UploadFile] = File(..., description="Satu atau beberapa foto (kirim field 'foto' berulang)"),
    db: Session = Depends(get_db),
):
    """Daftarkan mahasiswa dengan 1-10 foto. Tiap foto diubah jadi satu encoding, foto tidak disimpan."""
    nama, nim = nama.strip(), nim.strip()
    if not nama:
        raise AppError(422, "INVALID_INPUT", "Nama tidak boleh kosong.")
    if not re.fullmatch(r"\d{5,20}", nim):
        raise AppError(422, "INVALID_INPUT", "NIM harus berupa angka (5-20 digit).")
    if len(foto) > MAX_PHOTOS:
        raise AppError(422, "TOO_MANY_PHOTOS", f"Maksimal {MAX_PHOTOS} foto per pendaftaran.")
    if db.query(Student).filter(Student.nim == nim).first():
        raise AppError(409, "NIM_ALREADY_REGISTERED", "NIM sudah terdaftar.")

    encodings = []
    for i, file in enumerate(foto, start=1):
        try:
            image = await read_image(file)
            encodings.append(face_service.get_encoding(image))
        except AppError as e:
            raise AppError(e.status_code, e.error_code, f"Foto ke-{i}: {e.message}")

    student = Student(nama=nama, nim=nim, encoding=json.dumps(encodings))
    db.add(student)
    db.commit()
    db.refresh(student)
    return ok(f"Pendaftaran berhasil ({len(encodings)} foto)", student_out(student))


@router.post("/recognize", response_model=ApiResponse)
async def recognize(
    foto: UploadFile = File(...),
    db: Session = Depends(get_db),
):
    """Kenali wajah lalu catat kehadiran (mode kiosk presensi). Satu mahasiswa hanya tercatat sekali per hari."""
    raw = await foto.read()
    await foto.seek(0)

    if raw:
        _iot_state["image"] = raw
        _iot_state["updated_at"] = time.time()
        _iot_state["status"] = "loading"
        _iot_state["error"] = None

    try:
        image = await read_image(foto)
        encoding = face_service.get_encoding(image)

        match = face_service.match_face(encoding)
        if match is None:
            raise AppError(404, "FACE_NOT_RECOGNIZED", "Wajah tidak dikenali.")

        student = db.query(Student).filter(Student.nim == match["nim"]).first()
        if student is None:
            raise AppError(404, "STUDENT_NOT_FOUND", "Data mahasiswa tidak ditemukan di database.")

        record, already = mark_today(db, student)
        result = {
            "nama": student.nama,
            "nim": student.nim,
            "distance": match["distance"],
            "threshold": settings_service.get_threshold(),
            "already_recorded": already,
            "timestamp": record.timestamp,
            "status": record.status,
        }

        _iot_state["updated_at"] = time.time()
        _iot_state["status"] = "already" if already else "success"
        _iot_state["data"] = result
        _iot_state["error"] = None

        if already:
            return ok(f"{student.nama} sudah tercatat hari ini", result)
        return ok(f"Kehadiran {student.nama} berhasil dicatat", result)
    except AppError as e:
        _iot_state["updated_at"] = time.time()
        _iot_state["status"] = "error"
        _iot_state["data"] = None
        _iot_state["error"] = {"message": e.message, "error_code": e.error_code}
        raise