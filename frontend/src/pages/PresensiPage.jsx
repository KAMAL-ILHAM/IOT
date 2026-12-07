import { useEffect, useState } from "react";
import ResultCard from "../components/ResultCard.jsx";
import Icon from "../components/Icon.jsx";

const API_BASE = (import.meta.env.VITE_API_URL || "/api").replace(/\/$/, "");
const STATUS_POLL_MS = 600;
const STORAGE_KEY_IP = "esp32_cam_local_ip";

const IDLE_TEXT = {
  title: "Status",
  text: "Siap melakukan presensi. Dekatkan wajah ke sensor PIR pada alat ESP32-CAM.",
};

export default function PresensiPage() {
  const [iotActive, setIotActive] = useState(false);
  const [espIp, setEspIp] = useState(() => localStorage.getItem(STORAGE_KEY_IP) || "");
  const [streamError, setStreamError] = useState(false);
  const [frameTick, setFrameTick] = useState(0);
  const [result, setResult] = useState({ status: "idle" });
  const [showGuide, setShowGuide] = useState(false);

  function handleIpChange(val) {
    const clean = val.trim().replace(/^https?:\/\//, "").replace(/\/.*$/, "");
    setEspIp(clean);
    setStreamError(false);
    localStorage.setItem(STORAGE_KEY_IP, clean);
  }

  useEffect(() => {
    let cancelled = false;

    async function pollIotStatus() {
      try {
        const res = await fetch(`${API_BASE}/iot/status`, { cache: "no-store" });
        if (!res.ok || cancelled) return;
        const payload = await res.json();

        const active = Boolean(payload.active);
        setIotActive(active);

        if (active) {
          setFrameTick(payload.updated_at || Date.now());
          if (payload.status === "success" || payload.status === "already") {
            setResult({ status: payload.status, data: payload.data });
          } else if (payload.status === "error") {
            setResult({ status: "error", error: payload.error || { message: "Wajah tidak dikenali." } });
          } else if (payload.status === "loading") {
            setResult({ status: "loading" });
          }
        } else {
          setStreamError(false);
          setResult({ status: "idle" });
        }
      } catch {
        // Abaikan gangguan jaringan sesaat saat polling
      }
    }

    pollIotStatus();
    const timer = setInterval(pollIotStatus, STATUS_POLL_MS);
    return () => {
      cancelled = true;
      clearInterval(timer);
    };
  }, []);

  const scanning = result.status === "loading";
  const useLocalStream = Boolean(espIp) && !streamError;
  const videoSrc = useLocalStream
    ? `http://${espIp}:81/stream`
    : `${API_BASE}/iot/preview.jpg?t=${frameTick}`;

  return (
    <div className="kiosk-grid">
      <style>{`
        .kiosk-grid {
          width: 100%;
          display: grid;
          grid-template-columns: 1fr;
          gap: 0.85rem;
          box-sizing: border-box;
        }
        .kiosk-cam-card {
          display: flex;
          flex-direction: column;
          justify-content: space-between;
          padding: 1rem;
          margin: 0 !important;
          min-height: 0;
          border-radius: 16px;
        }
        .kiosk-cam-header {
          display: flex;
          justify-content: space-between;
          align-items: center;
          margin-bottom: 0.65rem;
          flex-shrink: 0;
        }
        .kiosk-status-pill {
          display: inline-flex;
          align-items: center;
          gap: 0.4rem;
          font-size: 0.74rem;
          font-weight: 600;
          padding: 0.22rem 0.65rem;
          border-radius: 999px;
        }
        .kiosk-dot {
          width: 7px;
          height: 7px;
          border-radius: 50%;
          background: currentColor;
        }
        .kiosk-dot.pulse {
          animation: kioskPulse 1.6s ease-in-out infinite;
        }
        @keyframes kioskPulse {
          0%, 100% { opacity: 1; transform: scale(1); }
          50% { opacity: 0.4; transform: scale(0.85); }
        }

        .kiosk-cam-stage {
          flex: 1;
          min-height: 0;
          display: flex;
          align-items: center;
          justify-content: center;
          overflow: hidden;
          border-radius: 12px;
        }
        .kiosk-cam-frame {
          position: relative;
          width: 100%;
          max-width: 460px;
          aspect-ratio: 4 / 3;
          background: #0f172a;
          border-radius: 12px;
          overflow: hidden;
          display: flex;
          align-items: center;
          justify-content: center;
        }
        .kiosk-esp-img {
          width: 100%;
          height: 100%;
          object-fit: cover;
          transform: scaleX(-1);
          display: block;
        }
        .kiosk-standby-box {
          padding: 1.5rem;
          text-align: center;
          color: #cbd5e1;
          display: flex;
          flex-direction: column;
          align-items: center;
          gap: 0.55rem;
        }
        .kiosk-standby-badge {
          font-size: 0.75rem;
          font-weight: 600;
          color: #94a3b8;
          background: rgba(255, 255, 255, 0.08);
          padding: 0.25rem 0.75rem;
          border-radius: 999px;
        }
        .kiosk-face-oval {
          position: absolute;
          width: 48%;
          height: 72%;
          border: 2px dashed rgba(255, 255, 255, 0.85);
          border-radius: 50%;
          pointer-events: none;
        }

        .kiosk-iot-bar {
          margin-top: 0.85rem;
          padding: 0.55rem 0.75rem;
          background: #f8fafc;
          border: 1px solid #e2e8f0;
          border-radius: 10px;
          font-size: 0.8rem;
          color: #475569;
          display: flex;
          flex-wrap: wrap;
          align-items: center;
          justify-content: space-between;
          gap: 0.5rem;
        }
        .kiosk-ip-input {
          padding: 0.3rem 0.55rem;
          font-size: 0.8rem;
          border: 1px solid #cbd5e1;
          border-radius: 7px;
          width: 145px;
          font-family: monospace;
          background: #ffffff;
          color: #0f172a;
        }

        .kiosk-side-col {
          display: flex;
          flex-direction: column;
          justify-content: space-between;
          gap: 0.85rem;
          min-height: 0;
        }
        .kiosk-guide-card {
          margin: 0 !important;
          padding: 1rem 1.15rem;
          background: #f8fafc;
          border: 1px solid #e2e8f0;
          border-radius: 14px;
          flex-shrink: 0;
        }
        .kiosk-guide-toggle {
          display: none;
        }
        .kiosk-guide-list {
          margin: 0;
          padding-left: 1.15rem;
          font-size: 0.84rem;
          color: #475569;
          display: flex;
          flex-direction: column;
          gap: 0.3rem;
        }

        @media (min-width: 901px) {
          .kiosk-grid {
            height: 100%;
            max-height: 740px;
            grid-template-columns: 1.15fr 0.85fr;
            gap: 1.25rem;
            min-height: 0;
          }
        }

        @media (max-width: 640px) {
          .kiosk-grid {
            gap: 0.75rem;
          }
          .kiosk-cam-card {
            padding: 0.85rem !important;
          }
          .kiosk-cam-frame {
            max-width: 340px;
            max-height: 44dvh;
          }
          .kiosk-guide-card {
            padding: 0.75rem 0.95rem !important;
          }
          .kiosk-guide-desktop-title {
            display: none;
          }
          .kiosk-guide-toggle {
            display: flex;
            align-items: center;
            justify-content: space-between;
            width: 100%;
            background: transparent;
            border: none;
            padding: 0;
            font-size: 0.86rem;
            font-weight: 600;
            color: #334155;
            cursor: pointer;
          }
          .kiosk-guide-list {
            margin-top: 0.6rem;
            font-size: 0.8rem;
          }
          .kiosk-guide-list.collapsed {
            display: none;
          }
        }

        @keyframes cleanScanSweep {
          0% { top: 12%; opacity: 0; }
          15% { opacity: 0.9; }
          85% { opacity: 0.9; }
          100% { top: 88%; opacity: 0; }
        }
        .clean-overlay {
          position: absolute;
          inset: 0;
          pointer-events: none;
          border-radius: 12px;
          overflow: hidden;
          z-index: 10;
          display: flex;
          align-items: center;
          justify-content: center;
        }
        .clean-scan-bar {
          position: absolute;
          left: 12%;
          right: 12%;
          height: 2px;
          background: linear-gradient(90deg, transparent, rgba(255, 255, 255, 0.95), transparent);
          box-shadow: 0 2px 12px rgba(255, 255, 255, 0.65);
          animation: cleanScanSweep 1.6s ease-in-out infinite;
        }
        .clean-bracket {
          position: absolute;
          width: 22px;
          height: 22px;
          border-color: rgba(255, 255, 255, 0.75);
          border-style: solid;
          transition: border-color 0.25s ease;
        }
        .clean-overlay.active .clean-bracket {
          border-color: #2563eb;
        }
        .clean-bracket.tl { top: 14px; left: 14px; border-width: 2.5px 0 0 2.5px; border-top-left-radius: 6px; }
        .clean-bracket.tr { top: 14px; right: 14px; border-width: 2.5px 2.5px 0 0; border-top-right-radius: 6px; }
        .clean-bracket.bl { bottom: 14px; left: 14px; border-width: 0 0 2.5px 2.5px; border-bottom-left-radius: 6px; }
        .clean-bracket.br { bottom: 14px; right: 14px; border-width: 0 2.5px 2.5px 0; border-bottom-right-radius: 6px; }
      `}</style>

      {/* Kolom Kiri: Pratinjau Kamera ESP32-CAM */}
      <section className="card kiosk-cam-card" aria-label="Pratinjau Kamera ESP32-CAM">
        <div className="kiosk-cam-header">
          <span style={{ fontWeight: 600, fontSize: "0.9rem" }}>Pratinjau Kamera ESP32-CAM</span>
          <span
            className="kiosk-status-pill"
            style={{
              background: iotActive ? "#dcfce7" : "#f1f5f9",
              color: iotActive ? "#166534" : "#475569",
            }}
          >
            <span className={`kiosk-dot ${iotActive ? "pulse" : ""}`} aria-hidden="true" />
            <span>{iotActive ? (useLocalStream ? "Live Stream (Smooth)" : "Kamera Aktif") : "PIR Standby"}</span>
          </span>
        </div>

        <div className="kiosk-cam-stage">
          <div className="kiosk-cam-frame">
            {iotActive ? (
              <>
                <img
                  className="kiosk-esp-img"
                  src={videoSrc}
                  alt="Tangkapan langsung ESP32-CAM"
                  onError={() => {
                    if (useLocalStream) setStreamError(true);
                  }}
                />
                <div className={`clean-overlay ${scanning ? "active" : ""}`}>
                  <div className="kiosk-face-oval" />
                  {scanning && <div className="clean-scan-bar" />}
                  <span className="clean-bracket tl" />
                  <span className="clean-bracket tr" />
                  <span className="clean-bracket bl" />
                  <span className="clean-bracket br" />
                </div>
              </>
            ) : (
              <div className="kiosk-standby-box">
                <Icon name="scan-face" />
                <div style={{ fontWeight: 600, fontSize: "0.95rem", color: "#f8fafc" }}>
                  Menunggu Gerakan di Sensor PIR
                </div>
                <div style={{ fontSize: "0.8rem", maxWidth: "260px", lineHeight: 1.4 }}>
                  Kamera ESP32-CAM otomatis menyala saat ada orang mendekat ke kotak alat.
                </div>
                <span className="kiosk-standby-badge">Mode Hemat Daya (Standby)</span>
              </div>
            )}
          </div>
        </div>

        <div className="kiosk-iot-bar">
          <label style={{ display: "flex", alignItems: "center", gap: "0.45rem", margin: 0 }}>
            <span>IP ESP32:</span>
            <input
              type="text"
              className="kiosk-ip-input"
              placeholder="cth: 172.20.10.4"
              value={espIp}
              onChange={(e) => handleIpChange(e.target.value)}
            />
          </label>
          <span style={{ fontSize: "0.75rem", color: useLocalStream ? "#16a34a" : "#64748b", fontWeight: 600 }}>
            {useLocalStream ? "Mode Lokal Smooth (Port 81)" : "Mode Cloud Fallback"}
          </span>
        </div>
      </section>

      {/* Kolom Kanan: Status & Petunjuk Penggunaan */}
      <section className="kiosk-side-col" aria-label="Status Presensi">
        <div style={{ flex: 1, minHeight: 0, overflowY: "auto" }}>
          <ResultCard result={result} idle={IDLE_TEXT} />
        </div>

        <div className="card kiosk-guide-card">
          <h2 className="kiosk-guide-desktop-title" style={{ fontSize: "0.95rem", margin: "0 0 0.45rem 0" }}>
            Petunjuk Penggunaan
          </h2>

          <button
            type="button"
            className="kiosk-guide-toggle"
            onClick={() => setShowGuide((prev) => !prev)}
            aria-expanded={showGuide}
          >
            <span>Petunjuk Penggunaan</span>
            <span style={{ fontSize: "0.78rem", color: "#2563eb" }}>{showGuide ? "Sembunyikan" : "Lihat"}</span>
          </button>

          <ul className={`kiosk-guide-list ${!showGuide ? "collapsed" : ""}`}>
            <li>Pastikan laptop & ESP32 terhubung ke WiFi/hotspot yang sama.</li>
            <li>Masukkan IP yang muncul di layar LCD alat ke kolom IP ESP32.</li>
            <li>Berdiri di depan sensor PIR dan posisikan wajah di tengah lingkaran.</li>
            <li>Pendaftaran wajah baru dilakukan melalui halaman Daftar/Admin.</li>
          </ul>
        </div>
      </section>
    </div>
  );
}