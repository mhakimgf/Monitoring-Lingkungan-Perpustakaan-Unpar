import React, { useState, useEffect, useRef } from 'react';
import {
  auth,
  googleProvider,
  signInWithPopup,
  signInWithEmailAndPassword,
  createUserWithEmailAndPassword,
  signOut,
  onAuthStateChanged,
  db,
  collection,
  doc,
  setDoc,
  updateDoc,
  onSnapshot,
  serverTimestamp,
  addDoc
} from './firebase';
import {
  Volume2,
  Thermometer,
  Droplets,
  Sun,
  Activity,
  LogIn,
  LogOut,
  Radio,
  MapPin,
  Send,
  Sparkles,
  AlertTriangle
} from 'lucide-react';

const INITIAL_NODES = [
  {
    id: "node-1",
    name: "Meja Belajar Mandiri A",
    zone: "Zona Sunyi (Lantai 2 Barat)",
    laeq: 38.5,
    dbInstant: 40.2,
    temp: 24.5,
    hum: 55.0,
    light: 72,
    lightStatus: "IDEAL",
    status: "HENING",
    comfort: 95,
    online: true
  },
  {
    id: "node-2",
    name: "Meja Belajar Mandiri B",
    zone: "Zona Sunyi (Lantai 2 Timur)",
    laeq: 44.0,
    dbInstant: 46.8,
    temp: 25.1,
    hum: 58.0,
    light: 72,
    lightStatus: "IDEAL",
    status: "HENING",
    comfort: 90,
    online: true
  },
  {
    id: "node-3",
    name: "Meja Diskusi Kolaboratif",
    zone: "Zona Diskusi (Lantai 1)",
    laeq: 56.5,
    dbInstant: 59.0,
    temp: 25.8,
    hum: 62.0,
    light: 72,
    lightStatus: "IDEAL",
    status: "BISING",
    comfort: 72,
    online: true
  },
  {
    id: "node-4",
    name: "Meja Layanan Sirkulasi",
    zone: "Gateway Utama (Lantai 1)",
    laeq: 49.2,
    dbInstant: 51.5,
    temp: 24.2,
    hum: 54.0,
    light: 72,
    lightStatus: "IDEAL",
    status: "PERINGATAN",
    comfort: 86,
    online: true
  }
];

const MAX_HISTORY_POINTS = 40;

function formatClock(date = new Date()) {
  return date.toLocaleTimeString('id-ID', { hour12: false });
}

function SensorChart({
  title,
  icon,
  unit,
  latestValue,
  secondaryLabel,
  series,
  secondarySeries,
  minY,
  maxY,
  stepY,
  color,
  fillColor,
  thresholds = []
}) {
  const canvasRef = useRef(null);

  useEffect(() => {
    const canvas = canvasRef.current;
    if (!canvas) return;
    const ctx = canvas.getContext('2d');
    const w = canvas.width;
    const h = canvas.height;
    const padLeft = 40;
    const padTop = 10;
    const padBottom = 12;
    const plotH = h - padTop - padBottom;

    const toY = (val) => {
      const clamped = Math.max(minY, Math.min(val, maxY));
      return padTop + plotH - ((clamped - minY) / (maxY - minY)) * plotH;
    };

    ctx.clearRect(0, 0, w, h);

    // 1. Grid Horisontal
    ctx.strokeStyle = '#1e293b';
    ctx.lineWidth = 1;
    for (let v = minY; v <= maxY; v += stepY) {
      const py = toY(v);
      ctx.beginPath();
      ctx.moveTo(padLeft, py);
      ctx.lineTo(w, py);
      ctx.stroke();

      ctx.fillStyle = '#64748b';
      ctx.font = '10px sans-serif';
      ctx.fillText(String(v), 4, py + 3);
    }

    // 2. Garis Threshold Referensi
    ctx.setLineDash([4, 4]);
    thresholds.forEach((t) => {
      const ty = toY(t.value);
      ctx.strokeStyle = t.color;
      ctx.beginPath();
      ctx.moveTo(padLeft, ty);
      ctx.lineTo(w, ty);
      ctx.stroke();
    });
    ctx.setLineDash([]);

    const points = series && series.length > 0 ? series : [minY];
    const count = Math.max(points.length, 2);
    const stepX = (w - padLeft - 8) / (count - 1);

    // 3. Secondary Series (misal dB Sesaat)
    if (secondarySeries && secondarySeries.length > 0) {
      ctx.beginPath();
      secondarySeries.forEach((val, idx) => {
        const px = padLeft + idx * stepX;
        const py = toY(val);
        if (idx === 0) ctx.moveTo(px, py);
        else ctx.lineTo(px, py);
      });
      ctx.strokeStyle = 'rgba(148, 163, 184, 0.45)';
      ctx.lineWidth = 1.3;
      ctx.stroke();
    }

    // 4. Area Fill Bawah Garis Utama
    if (points.length >= 2) {
      ctx.beginPath();
      ctx.moveTo(padLeft, padTop + plotH);
      points.forEach((val, idx) => {
        ctx.lineTo(padLeft + idx * stepX, toY(val));
      });
      ctx.lineTo(padLeft + (points.length - 1) * stepX, padTop + plotH);
      ctx.closePath();
      ctx.fillStyle = fillColor;
      ctx.fill();
    }

    // 5. Garis Utama
    ctx.beginPath();
    points.forEach((val, idx) => {
      const px = padLeft + idx * stepX;
      const py = toY(val);
      if (idx === 0) ctx.moveTo(px, py);
      else ctx.lineTo(px, py);
    });
    ctx.strokeStyle = color;
    ctx.lineWidth = 2.5;
    ctx.stroke();

    // 6. Titik Data Terakhir
    const lastIdx = points.length - 1;
    const lastX = padLeft + lastIdx * stepX;
    const lastY = toY(points[lastIdx]);
    ctx.beginPath();
    ctx.arc(lastX, lastY, 4.5, 0, Math.PI * 2);
    ctx.fillStyle = color;
    ctx.fill();
  }, [series, secondarySeries, minY, maxY, stepY, color, fillColor, thresholds]);

  return (
    <div className="chart-mini-card">
      <div className="chart-mini-header">
        <div className="chart-mini-title">
          {icon}
          <span>{title}</span>
        </div>
        <div style={{ textAlign: 'right' }}>
          <div className="chart-mini-value" style={{ color }}>
            {latestValue} <span style={{ fontSize: '0.75rem', color: '#94a3b8', fontWeight: 500 }}>{unit}</span>
          </div>
          {secondaryLabel && (
            <div style={{ fontSize: '0.7rem', color: '#94a3b8' }}>{secondaryLabel}</div>
          )}
        </div>
      </div>
      <canvas ref={canvasRef} width={440} height={155} style={{ width: '100%', height: '155px', display: 'block', background: '#070d19', borderRadius: '8px' }} />
      {thresholds.length > 0 && (
        <div style={{ display: 'flex', gap: '12px', marginTop: '8px', fontSize: '0.7rem', color: '#94a3b8', flexWrap: 'wrap' }}>
          {thresholds.map((t) => (
            <span key={t.label} style={{ color: t.labelColor || '#94a3b8' }}>- - {t.label}</span>
          ))}
        </div>
      )}
    </div>
  );
}

export default function App() {
  const [user, setUser] = useState(null);
  const [nodes, setNodes] = useState([]);
  const [selectedNodeId, setSelectedNodeId] = useState("node-2");
  const [historyByNode, setHistoryByNode] = useState({});
  const [lastSeenByNode, setLastSeenByNode] = useState({});
  const [firestoreError, setFirestoreError] = useState("");
  const [showAuthModal, setShowAuthModal] = useState(false);
  const [authMode, setAuthMode] = useState("signin");
  const [email, setEmail] = useState("");
  const [password, setPassword] = useState("");
  const [authError, setAuthError] = useState("");

  // Simulator Test State
  const [simNode, setSimNode] = useState("node-2");
  const [simLaeq, setSimLaeq] = useState(45);
  const [simTemp, setSimTemp] = useState(25);
  const [simHum, setSimHum] = useState(60);
  const [simLight, setSimLight] = useState(70);

  // 1. Listen to Firebase Auth state
  useEffect(() => {
    const unsubscribe = onAuthStateChanged(auth, (currentUser) => {
      setUser(currentUser);
    });
    return () => unsubscribe();
  }, []);

  // 2. Real-time Firestore Listener for 4 Sensor Nodes + Per-Unit History Buffer
  useEffect(() => {
    const nodesCollection = collection(db, "nodes");
    const unsubscribe = onSnapshot(
      nodesCollection,
      (snapshot) => {
        setFirestoreError("");
        if (snapshot.empty) {
          INITIAL_NODES.forEach(async (item) => {
            await setDoc(doc(db, "nodes", item.id), {
              ...item,
              lastUpdate: serverTimestamp()
            });
          });
          return;
        }

        const loadedNodes = snapshot.docs.map((d) => ({ id: d.id, ...d.data() }));
        loadedNodes.sort((a, b) => a.id.localeCompare(b.id));
        setNodes(loadedNodes);

        const changes = snapshot.docChanges();
        if (changes.length > 0) {
          const nowStr = formatClock();
          setHistoryByNode((prev) => {
            const next = { ...prev };
            changes.forEach((change) => {
              if (change.type === "added" || change.type === "modified") {
                const data = change.doc.data();
                const id = change.doc.id;
                const curr = next[id] || { laeq: [], dbInstant: [], temp: [], hum: [], light: [], timestamps: [] };
                next[id] = {
                  laeq: [...curr.laeq, Number(data.laeq ?? 35)].slice(-MAX_HISTORY_POINTS),
                  dbInstant: [...curr.dbInstant, Number(data.dbInstant ?? data.laeq ?? 35)].slice(-MAX_HISTORY_POINTS),
                  temp: [...curr.temp, Number(data.temp ?? 25)].slice(-MAX_HISTORY_POINTS),
                  hum: [...curr.hum, Number(data.hum ?? 55)].slice(-MAX_HISTORY_POINTS),
                  light: [...curr.light, Number(data.light ?? 70)].slice(-MAX_HISTORY_POINTS),
                  timestamps: [...curr.timestamps, nowStr].slice(-MAX_HISTORY_POINTS)
                };
              }
            });
            return next;
          });

          setLastSeenByNode((prev) => {
            const next = { ...prev };
            changes.forEach((change) => {
              if (change.type === "added" || change.type === "modified") {
                next[change.doc.id] = {
                  time: nowStr,
                  live: change.type === "modified"
                };
              }
            });
            return next;
          });
        }
      },
      (err) => {
        setFirestoreError(err.message);
      }
    );

    return () => unsubscribe();
  }, []);

  // Auth Handlers
  const handleGoogleLogin = async () => {
    try {
      setAuthError("");
      await signInWithPopup(auth, googleProvider);
      setShowAuthModal(false);
    } catch (err) {
      setAuthError(err.message);
    }
  };

  const handleEmailAuth = async (e) => {
    e.preventDefault();
    setAuthError("");
    try {
      if (authMode === "signup") {
        await createUserWithEmailAndPassword(auth, email, password);
      } else {
        await signInWithEmailAndPassword(auth, email, password);
      }
      setShowAuthModal(false);
      setEmail("");
      setPassword("");
    } catch (err) {
      setAuthError(err.message);
    }
  };

  const handleLogout = async () => {
    await signOut(auth);
  };

  // Simulator Ingest Dispatcher
  const handlePushData = async () => {
    const laeqVal = parseFloat(simLaeq);
    const tempVal = parseFloat(simTemp);
    const humVal = parseFloat(simHum);
    const lightVal = parseInt(simLight, 10);

    let status = "HENING";
    let comfort = 95;
    if (laeqVal >= 55) {
      status = "BISING";
      comfort = 65;
    } else if (laeqVal >= 48) {
      status = "PERINGATAN";
      comfort = 82;
    }
    if (lightVal < 30) comfort = Math.max(0, comfort - 15);
    else if (lightVal < 55) comfort = Math.max(0, comfort - 8);

    const lightStatus =
      lightVal < 30 ? "GELAP" :
      lightVal < 55 ? "REDUP" :
      lightVal <= 85 ? "IDEAL" : "TERANG";

    try {
      const nodeRef = doc(db, "nodes", simNode);
      await updateDoc(nodeRef, {
        laeq: laeqVal,
        dbInstant: Number((laeqVal + (Math.random() * 3 - 1.5)).toFixed(1)),
        temp: tempVal,
        hum: humVal,
        light: lightVal,
        lightStatus,
        status,
        comfort,
        online: true,
        lastUpdate: serverTimestamp()
      });

      if (status === "BISING") {
        const targetNode = nodes.find((n) => n.id === simNode);
        await addDoc(collection(db, "alerts"), {
          nodeId: simNode,
          nodeName: targetNode ? targetNode.name : simNode,
          laeq: laeqVal,
          timestamp: serverTimestamp(),
          type: "NOISE_EXCEEDED"
        });
      }
    } catch (err) {
      alert("Gagal kirim ke Firestore: " + err.message);
    }
  };

  const displayNodes = nodes.length > 0 ? nodes : INITIAL_NODES;
  const selectedNode = displayNodes.find((n) => n.id === selectedNodeId) || displayNodes[0];
  const selectedHistory = historyByNode[selectedNode.id] || {
    laeq: [Number(selectedNode.laeq ?? 35)],
    dbInstant: [Number(selectedNode.dbInstant ?? 35)],
    temp: [Number(selectedNode.temp ?? 25)],
    hum: [Number(selectedNode.hum ?? 55)],
    light: [Number(selectedNode.light ?? 70)],
    timestamps: []
  };

  const soundColor =
    selectedNode.status === 'BISING' ? '#f87171' :
    selectedNode.status === 'PERINGATAN' ? '#fbbf24' : '#4ade80';
  const soundFill =
    selectedNode.status === 'BISING' ? 'rgba(248, 113, 113, 0.22)' :
    selectedNode.status === 'PERINGATAN' ? 'rgba(251, 191, 36, 0.18)' : 'rgba(74, 222, 128, 0.16)';

  return (
    <div className="app-container">
      {/* 1. Header & Navbar */}
      <nav className="navbar">
        <div className="brand-section">
          <div className="brand-icon">
            <Radio size={24} />
          </div>
          <div>
            <div className="brand-title">Sistem Pemantauan Lingkungan Perpustakaan UNPAR</div>
            <div className="brand-subtitle">
              4-Node WSN Telemetry • Terintegrasi Google Cloud Firestore &amp; Firebase Auth
            </div>
          </div>
        </div>

        <div className="auth-actions">
          {user ? (
            <div style={{ display: 'flex', alignItems: 'center', gap: '12px' }}>
              <div className="user-profile">
                {user.photoURL ? (
                  <img src={user.photoURL} alt="User" className="user-avatar" />
                ) : (
                  <div className="user-avatar" style={{ background: '#38bdf8', display: 'flex', alignItems: 'center', justifyContent: 'center', color: '#000', fontWeight: 'bold' }}>
                    {user.email ? user.email[0].toUpperCase() : 'U'}
                  </div>
                )}
                <div className="user-info">
                  <div className="user-name">{user.displayName || user.email.split('@')[0]}</div>
                  <div className="user-role">Staf Pustakawan</div>
                </div>
              </div>
              <button className="btn btn-secondary" onClick={handleLogout}>
                <LogOut size={16} /> Keluar
              </button>
            </div>
          ) : (
            <button className="btn btn-primary" onClick={() => setShowAuthModal(true)}>
              <LogIn size={16} /> Masuk Akun Staf
            </button>
          )}
        </div>
      </nav>

      {firestoreError && (
        <div style={{ background: 'rgba(239,68,68,0.18)', border: '1px solid #ef4444', color: '#fca5a5', padding: '12px 16px', borderRadius: '12px', marginBottom: '18px', display: 'flex', alignItems: 'center', gap: '10px', fontSize: '0.88rem' }}>
          <AlertTriangle size={18} />
          <span>Koneksi Firestore bermasalah: {firestoreError}</span>
        </div>
      )}

      {/* 2. Grid 4 Sensor Nodes Overview */}
      <div style={{ marginBottom: '12px', display: 'flex', justifyContent: 'space-between', alignItems: 'center' }}>
        <h2 style={{ fontSize: '1.15rem', color: '#e2e8f0', display: 'flex', alignItems: 'center', gap: '8px' }}>
          <Activity size={20} color="#38bdf8" /> Status 4 Titik Pantau (Live WSN)
        </h2>
        <span style={{ fontSize: '0.8rem', color: '#4ade80', display: 'flex', alignItems: 'center', gap: '6px' }}>
          <span className="live-dot"></span>
          Firestore Realtime Sync
        </span>
      </div>

      <div className="nodes-grid">
        {displayNodes.map((item) => {
          const isSelected = item.id === selectedNode.id;
          const statusClass =
            item.status === 'HENING' ? 'status-hening' :
            item.status === 'PERINGATAN' ? 'status-peringatan' : 'status-bising';
          const syncInfo = lastSeenByNode[item.id];

          return (
            <div
              key={item.id}
              className={`node-card ${isSelected ? 'selected' : ''}`}
              onClick={() => setSelectedNodeId(item.id)}
              style={{ cursor: 'pointer' }}
            >
              <div className="node-header">
                <div>
                  <div className="node-name">{item.name}</div>
                  <div className="node-location">
                    <MapPin size={12} /> {item.zone}
                  </div>
                </div>
                <span className={`status-pill ${statusClass}`}>{item.status}</span>
              </div>

              {/* Nilai Utama LAeq */}
              <div className="metric-box">
                <div>
                  <span style={{ fontSize: '0.72rem', color: '#94a3b8', textTransform: 'uppercase' }}>
                    Tingkat Suara LAeq
                  </span>
                  <div className="metric-primary">
                    {item.laeq !== undefined ? Number(item.laeq).toFixed(1) : '--'} <span className="metric-unit">dBA</span>
                  </div>
                </div>
                <Volume2 size={32} color={item.status === 'BISING' ? '#f87171' : item.status === 'PERINGATAN' ? '#fbbf24' : '#38bdf8'} />
              </div>

              {/* Sub-metrik Suhu, Kelembapan & Cahaya */}
              <div className="sub-metrics-grid">
                <div className="sub-metric-item">
                  <div className="sub-metric-label">Suhu</div>
                  <div className="sub-metric-val" style={{ display: 'flex', alignItems: 'center', justifyContent: 'center', gap: '4px' }}>
                    <Thermometer size={14} color="#f97316" />
                    {item.temp !== undefined ? Number(item.temp).toFixed(1) : '--'} °C
                  </div>
                </div>
                <div className="sub-metric-item">
                  <div className="sub-metric-label">Kelembapan</div>
                  <div className="sub-metric-val" style={{ display: 'flex', alignItems: 'center', justifyContent: 'center', gap: '4px' }}>
                    <Droplets size={14} color="#38bdf8" />
                    {item.hum !== undefined ? Number(item.hum).toFixed(1) : '--'} %
                  </div>
                </div>
                <div className="sub-metric-item">
                  <div className="sub-metric-label">Cahaya</div>
                  <div className="sub-metric-val" style={{ display: 'flex', alignItems: 'center', justifyContent: 'center', gap: '4px' }}>
                    <Sun size={14} color="#facc15" />
                    {item.light !== undefined ? `${item.light}%` : '--'}
                  </div>
                  {item.lightStatus && (
                    <div style={{ fontSize: '0.68rem', color: '#94a3b8', marginTop: '2px' }}>{item.lightStatus}</div>
                  )}
                </div>
              </div>

              {/* Comfort Index Bar */}
              <div style={{ marginTop: '12px' }}>
                <div style={{ display: 'flex', justifyContent: 'space-between', fontSize: '0.72rem', color: '#94a3b8' }}>
                  <span>Kenyamanan Ruang (IEQ)</span>
                  <span style={{ color: item.comfort >= 85 ? '#4ade80' : item.comfort >= 70 ? '#fbbf24' : '#f87171', fontWeight: 'bold' }}>
                    {item.comfort ?? 85}%
                  </span>
                </div>
                <div className="comfort-bar-bg">
                  <div
                    className="comfort-bar-fill"
                    style={{
                      width: `${item.comfort ?? 85}%`,
                      background: item.comfort >= 85 ? 'linear-gradient(90deg, #22c55e, #38bdf8)' : item.comfort >= 70 ? '#f59e0b' : '#ef4444'
                    }}
                  ></div>
                </div>
              </div>

              <div className="sync-footer">
                <span>ID: {item.id}</span>
                <span style={{ display: 'flex', alignItems: 'center', gap: '5px', color: syncInfo?.live ? '#4ade80' : '#94a3b8' }}>
                  {syncInfo?.live && <span className="live-dot" style={{ width: 6, height: 6 }}></span>}
                  {syncInfo ? `Sync: ${syncInfo.time}` : 'Menunggu sync...'}
                </span>
              </div>
            </div>
          );
        })}
      </div>

      {/* 3. Detail Selected Node: 4 Dedicated Realtime Unit Sensor Charts */}
      <div className="panel-card">
        <div className="panel-header" style={{ flexWrap: 'wrap', gap: '12px' }}>
          <div className="panel-title">
            <Activity size={20} color="#38bdf8" />
            Grafik Realtime Semua Unit Sensor — {selectedNode.name}
          </div>
          <div className="node-switcher">
            {displayNodes.map((n) => (
              <button
                key={n.id}
                className={`node-pill ${n.id === selectedNode.id ? 'active' : ''}`}
                onClick={() => setSelectedNodeId(n.id)}
              >
                {n.id.toUpperCase()}
              </button>
            ))}
          </div>
        </div>

        <div className="charts-grid">
          <SensorChart
            title="Suara — LAeq (3 Detik) & dB Sesaat"
            icon={<Volume2 size={16} color={soundColor} />}
            unit="dBA"
            latestValue={Number(selectedNode.laeq ?? 35).toFixed(1)}
            secondaryLabel={`Sesaat: ${Number(selectedNode.dbInstant ?? 35).toFixed(1)} dBA`}
            series={selectedHistory.laeq}
            secondarySeries={selectedHistory.dbInstant}
            minY={30}
            maxY={75}
            stepY={10}
            color={soundColor}
            fillColor={soundFill}
            thresholds={[
              { value: 48, color: 'rgba(250, 204, 21, 0.7)', label: 'Peringatan (48 dBA)', labelColor: '#facc15' },
              { value: 55, color: 'rgba(239, 68, 68, 0.8)', label: 'Bising (55 dBA)', labelColor: '#f87171' }
            ]}
          />

          <SensorChart
            title="Suhu Ruangan (DHT11)"
            icon={<Thermometer size={16} color="#f97316" />}
            unit="°C"
            latestValue={Number(selectedNode.temp ?? 25).toFixed(1)}
            secondaryLabel="Ideal Perpus: 23°C – 26.5°C"
            series={selectedHistory.temp}
            minY={15}
            maxY={40}
            stepY={5}
            color="#f97316"
            fillColor="rgba(249, 115, 22, 0.16)"
            thresholds={[
              { value: 23, color: 'rgba(56, 189, 248, 0.65)', label: 'Batas Bawah (23°C)', labelColor: '#38bdf8' },
              { value: 26.5, color: 'rgba(239, 68, 68, 0.75)', label: 'Batas Atas (26.5°C)', labelColor: '#f87171' }
            ]}
          />

          <SensorChart
            title="Kelembapan Udara (DHT11)"
            icon={<Droplets size={16} color="#38bdf8" />}
            unit="% RH"
            latestValue={Number(selectedNode.hum ?? 55).toFixed(1)}
            secondaryLabel="Ideal: 45% – 65% RH"
            series={selectedHistory.hum}
            minY={20}
            maxY={100}
            stepY={20}
            color="#38bdf8"
            fillColor="rgba(56, 189, 248, 0.16)"
            thresholds={[
              { value: 45, color: 'rgba(250, 204, 21, 0.65)', label: 'Min Ideal (45%)', labelColor: '#facc15' },
              { value: 65, color: 'rgba(56, 189, 248, 0.75)', label: 'Maks Ideal (65%)', labelColor: '#38bdf8' }
            ]}
          />

          <SensorChart
            title="Intensitas Cahaya (LM393)"
            icon={<Sun size={16} color="#facc15" />}
            unit="%"
            latestValue={String(selectedNode.light ?? 70)}
            secondaryLabel={`Status: ${selectedNode.lightStatus || 'IDEAL'}`}
            series={selectedHistory.light}
            minY={0}
            maxY={100}
            stepY={25}
            color="#facc15"
            fillColor="rgba(250, 204, 21, 0.16)"
            thresholds={[
              { value: 30, color: 'rgba(239, 68, 68, 0.75)', label: 'Gelap (< 30%)', labelColor: '#f87171' },
              { value: 55, color: 'rgba(34, 197, 94, 0.75)', label: 'Ideal Baca (≥ 55%)', labelColor: '#4ade80' }
            ]}
          />
        </div>
      </div>

      {/* 4. Panel Ingestion Data Telemetri (Simulator & Uji Aliran Firestore) */}
      <div className="panel-card">
        <div className="panel-header">
          <div className="panel-title">
            <Sparkles size={20} color="#38bdf8" />
            Simulator &amp; Ingest Test Data (Kirim Telemetri ke Firestore)
          </div>
          <span style={{ fontSize: '0.78rem', color: '#94a3b8' }}>
            Gunakan panel ini untuk menguji aliran data masuk sebelum node fisik ditancapkan
          </span>
        </div>

        <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(190px, 1fr))', gap: '16px', alignItems: 'end' }}>
          <div>
            <label style={{ fontSize: '0.75rem', color: '#94a3b8', display: 'block', marginBottom: '4px' }}>PILIH TARGET NODE</label>
            <select
              className="input-field"
              style={{ marginBottom: 0 }}
              value={simNode}
              onChange={(e) => setSimNode(e.target.value)}
            >
              <option value="node-1">Node 1: Meja Mandiri A (Zona Sunyi)</option>
              <option value="node-2">Node 2: Meja Mandiri B (Zona Sunyi)</option>
              <option value="node-3">Node 3: Meja Diskusi Kolaboratif</option>
              <option value="node-4">Node 4: Meja Layanan Sirkulasi</option>
            </select>
          </div>

          <div>
            <label style={{ fontSize: '0.75rem', color: '#94a3b8', display: 'block', marginBottom: '4px' }}>
              TINGKAT SUARA LAEQ: {simLaeq} dBA
            </label>
            <input
              type="range"
              min="30"
              max="75"
              value={simLaeq}
              onChange={(e) => setSimLaeq(e.target.value)}
              style={{ width: '100%', accentColor: '#38bdf8' }}
            />
          </div>

          <div>
            <label style={{ fontSize: '0.75rem', color: '#94a3b8', display: 'block', marginBottom: '4px' }}>
              CAHAYA: {simLight}%
            </label>
            <input
              type="range"
              min="0"
              max="100"
              value={simLight}
              onChange={(e) => setSimLight(e.target.value)}
              style={{ width: '100%', accentColor: '#facc15' }}
            />
          </div>

          <div>
            <label style={{ fontSize: '0.75rem', color: '#94a3b8', display: 'block', marginBottom: '4px' }}>
              SUHU: {simTemp} °C | KELEMBAPAN: {simHum}%
            </label>
            <div style={{ display: 'flex', gap: '8px' }}>
              <input
                type="number"
                className="input-field"
                style={{ marginBottom: 0 }}
                value={simTemp}
                onChange={(e) => setSimTemp(e.target.value)}
                placeholder="Suhu °C"
              />
              <input
                type="number"
                className="input-field"
                style={{ marginBottom: 0 }}
                value={simHum}
                onChange={(e) => setSimHum(e.target.value)}
                placeholder="Kelembapan %"
              />
            </div>
          </div>

          <div>
            <button className="btn btn-primary" style={{ width: '100%', height: '44px' }} onClick={handlePushData}>
              <Send size={16} /> Kirim ke Firestore
            </button>
          </div>
        </div>
      </div>

      {/* 5. Modal Autentikasi */}
      {showAuthModal && (
        <div className="modal-overlay" onClick={() => setShowAuthModal(false)}>
          <div className="modal-content" onClick={(e) => e.stopPropagation()}>
            <h3 style={{ fontSize: '1.25rem', color: '#fff', marginBottom: '8px' }}>
              {authMode === 'signup' ? 'Daftar Akun Staf' : 'Masuk Portal Pustakawan'}
            </h3>
            <p style={{ fontSize: '0.82rem', color: '#94a3b8', marginBottom: '20px' }}>
              Akses pemantauan dan pengelolaan konfigurasi sensor perpustakaan UNPAR
            </p>

            {authError && (
              <div style={{ background: 'rgba(239, 68, 68, 0.2)', color: '#f87171', border: '1px solid #ef4444', padding: '10px', borderRadius: '10px', fontSize: '0.8rem', marginBottom: '16px' }}>
                {authError}
              </div>
            )}

            <button className="btn btn-google" style={{ width: '100%', justifyContent: 'center', marginBottom: '16px', padding: '10px' }} onClick={handleGoogleLogin}>
              <svg width="18" height="18" viewBox="0 0 24 24">
                <path fill="#4285F4" d="M22.56 12.25c0-.78-.07-1.53-.2-2.25H12v4.26h5.92c-.26 1.37-1.04 2.53-2.21 3.31v2.77h3.57c2.08-1.92 3.28-4.74 3.28-8.09z"/>
                <path fill="#34A853" d="M12 23c2.97 0 5.46-.98 7.28-2.66l-3.57-2.77c-.98.66-2.23 1.06-3.71 1.06-2.86 0-5.29-1.93-6.16-4.53H2.18v2.84C3.99 20.53 7.7 23 12 23z"/>
                <path fill="#FBBC05" d="M5.84 14.09c-.22-.66-.35-1.36-.35-2.09s.13-1.43.35-2.09V7.06H2.18C1.43 8.55 1 10.22 1 12s.43 3.45 1.18 4.94l2.85-2.22.81-.63z"/>
                <path fill="#EA4335" d="M12 5.38c1.62 0 3.06.56 4.21 1.64l3.15-3.15C17.45 2.09 14.97 1 12 1 7.7 1 3.99 3.47 2.18 7.06l3.66 2.84c.87-2.6 3.3-4.52 6.16-4.52z"/>
              </svg>
              Masuk dengan Akun Google
            </button>

            <div style={{ display: 'flex', alignItems: 'center', margin: '16px 0', color: '#64748b', fontSize: '0.78rem' }}>
              <div style={{ flex: 1, height: '1px', background: '#334155' }}></div>
              <span style={{ padding: '0 8px' }}>ATAU EMAIL &amp; PASSWORD</span>
              <div style={{ flex: 1, height: '1px', background: '#334155' }}></div>
            </div>

            <form onSubmit={handleEmailAuth}>
              <input
                type="email"
                className="input-field"
                placeholder="Alamat Email (misal: pustakawan@unpar.ac.id)"
                value={email}
                onChange={(e) => setEmail(e.target.value)}
                required
              />
              <input
                type="password"
                className="input-field"
                placeholder="Kata Sandi (minimal 6 karakter)"
                value={password}
                onChange={(e) => setPassword(e.target.value)}
                required
              />
              <button type="submit" className="btn btn-primary" style={{ width: '100%', justifyContent: 'center', padding: '10px', marginTop: '6px' }}>
                {authMode === 'signup' ? 'Daftar Sekarang' : 'Masuk'}
              </button>
            </form>

            <div style={{ marginTop: '16px', fontSize: '0.8rem', color: '#94a3b8' }}>
              {authMode === 'signup' ? (
                <span>Sudah punya akun? <a href="#" style={{ color: '#38bdf8' }} onClick={() => setAuthMode('signin')}>Masuk di sini</a></span>
              ) : (
                <span>Belum punya akun? <a href="#" style={{ color: '#38bdf8' }} onClick={() => setAuthMode('signup')}>Daftar di sini</a></span>
              )}
            </div>
          </div>
        </div>
      )}
    </div>
  );
}
