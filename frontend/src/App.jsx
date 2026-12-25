import { useCallback, useEffect, useRef, useState } from 'react'
import AlertNotifications from './AlertNotifications.jsx'
import { createAlertNotifier } from './alertNotifications.js'

const STATUS_POLL_MS = 2000
const HISTORY_POLL_MS = 5000
const REQUEST_TIMEOUT_MS = 8000
const MAX_CHART_POINTS = 24

const clockFormatter = new Intl.DateTimeFormat('en-GB', {
  timeZone: 'Asia/Ho_Chi_Minh',
  day: '2-digit',
  month: '2-digit',
  year: 'numeric',
  hour: '2-digit',
  minute: '2-digit',
  second: '2-digit',
  hour12: false
})

const timeOnlyFormatter = new Intl.DateTimeFormat('en-GB', {
  timeZone: 'Asia/Ho_Chi_Minh',
  hour: '2-digit',
  minute: '2-digit',
  second: '2-digit',
  hour12: false
})

function formatNow(fmt) {
  const p = {}
  fmt.formatToParts(new Date()).forEach((part) => {
    p[part.type] = part.value
  })
  if (fmt === clockFormatter) {
    return `${p.day}/${p.month}/${p.year} ${p.hour}:${p.minute}:${p.second}`
  }
  return `${p.hour}:${p.minute}:${p.second}`
}

function playAlertBeep() {
  try {
    const AudioCtx = window.AudioContext || window.webkitAudioContext
    if (!AudioCtx) return
    const ctx = new AudioCtx()
    const osc = ctx.createOscillator()
    const gain = ctx.createGain()
    osc.type = 'sine'
    osc.frequency.value = 880
    gain.gain.setValueAtTime(0.08, ctx.currentTime)
    gain.gain.exponentialRampToValueAtTime(0.001, ctx.currentTime + 0.25)
    osc.connect(gain)
    gain.connect(ctx.destination)
    osc.start()
    osc.stop(ctx.currentTime + 0.25)
  } catch {
    // Ignore audio errors
  }
}

function WaterChart({ points, threshold }) {
  const width = 820
  const height = 200
  const padL = 38
  const padR = 16
  const padT = 16
  const padB = 26
  const innerW = width - padL - padR
  const innerH = height - padT - padB

  const yFor = (val) => padT + innerH - (Math.max(0, Math.min(100, val)) / 100) * innerH
  const thresholdY = yFor(threshold)

  const coords = points.map((pt, i) => {
    const x = points.length <= 1 ? padL + innerW : padL + (i / (points.length - 1)) * innerW
    const y = yFor(pt.value)
    return { x, y, ...pt }
  })

  const linePath = coords.map((c, i) => `${i === 0 ? 'M' : 'L'}${c.x.toFixed(1)},${c.y.toFixed(1)}`).join(' ')
  const areaPath =
    coords.length > 0
      ? `${linePath} L${coords[coords.length - 1].x.toFixed(1)},${(padT + innerH).toFixed(1)} L${coords[0].x.toFixed(1)},${(padT + innerH).toFixed(1)} Z`
      : ''

  return (
    <div className="chart-wrap">
      <svg viewBox={`0 0 ${width} ${height}`} className="chart-svg" role="img" aria-label="Biểu đồ mực nước">
        {[0, 25, 50, 75, 100].map((tick) => {
          const y = yFor(tick)
          return (
            <g key={tick}>
              <line x1={padL} y1={y} x2={width - padR} y2={y} stroke="#e6eef5" strokeWidth="1" />
              <text x={padL - 8} y={y + 3} textAnchor="end" fontSize="11" fill="#64778d">
                {tick}%
              </text>
            </g>
          )
        })}

        <line
          x1={padL}
          y1={thresholdY}
          x2={width - padR}
          y2={thresholdY}
          stroke="#ef4444"
          strokeWidth="1.2"
          strokeDasharray="5 4"
        />

        {coords.length > 1 && <path d={areaPath} fill="rgba(22, 117, 185, 0.12)" />}
        {coords.length > 0 && (
          <path d={linePath} fill="none" stroke="#1675b9" strokeWidth="2.5" strokeLinecap="round" strokeLinejoin="round" />
        )}

        {coords.map((c, i) => (
          <circle key={i} cx={c.x} cy={c.y} r="3.5" fill="#1675b9" />
        ))}

        {coords.length === 1 && (
          <text x={coords[0].x} y={height - 6} textAnchor="end" fontSize="11" fill="#64778d">
            {coords[0].time}
          </text>
        )}

        {coords.length > 1 && (
          <>
            <text x={coords[0].x} y={height - 6} textAnchor="start" fontSize="11" fill="#64778d">
              {coords[0].time}
            </text>
            <text x={coords[coords.length - 1].x} y={height - 6} textAnchor="end" fontSize="11" fill="#64778d">
              {coords[coords.length - 1].time}
            </text>
          </>
        )}
      </svg>
    </div>
  )
}

export default function App() {
  const [clock, setClock] = useState(() => formatNow(clockFormatter))
  const [soundOn, setSoundOn] = useState(false)
  const [darkMode, setDarkMode] = useState(() => localStorage.getItem('wm_dark') === '1')
  const [mobileTab, setMobileTab] = useState('overview')
  const [statusData, setStatusData] = useState({
    connected: false,
    status: 'SAFE',
    waterLevel: 0,
    waterSensorOk: false,
    tiltSensorOk: false,
    pumpRunning: false,
    tiltX: 0,
    tiltY: 0,
    pumpMode: 'AUTO',
    waterThreshold: 70,
    tiltThreshold: 5
  })
  const [lastUpdated, setLastUpdated] = useState('--:--:--')
  const [history, setHistory] = useState([])
  const [filter, setFilter] = useState('ALL')
  const [chartPoints, setChartPoints] = useState([])
  const [waterInput, setWaterInput] = useState(70)
  const [tiltInput, setTiltInput] = useState(5)
  const [saving, setSaving] = useState(false)
  const [serverReady, setServerReady] = useState(false)
  const [controlMessage, setControlMessage] = useState('')
  const [notifications, setNotifications] = useState([])
  const alertNotifier = useRef(null)
  if (!alertNotifier.current) alertNotifier.current = createAlertNotifier()
  const notificationId = useRef(0)
  const dismissNotification = useCallback(id => {
    setNotifications(items => items.filter(item => item.id !== id))
  }, [])
  const inputsDirty = useRef(false)
  const pollBusy = useRef(false)
  useEffect(() => { sessionStorage.removeItem('wm_admin_key') }, [])
  const soundRef = useRef(soundOn)
  soundRef.current = soundOn

  useEffect(() => {
    localStorage.setItem('wm_dark', darkMode ? '1' : '0')
    document.body.classList.toggle('dark', darkMode)
  }, [darkMode])

  useEffect(() => {
    const id = setInterval(() => setClock(formatNow(clockFormatter)), 1000)
    return () => clearInterval(id)
  }, [])

  useEffect(() => {
    let active = true
    let latestAlert = null

    function notify(data) {
      if (document.visibilityState !== 'visible') return
      const notification = alertNotifier.current.next(data, Date.now())
      if (!notification) return
      const item = { ...notification, id: ++notificationId.current, time: formatNow(timeOnlyFormatter) }
      setNotifications(items => [item, ...items].slice(0, 4))
      if (soundRef.current && data.status !== 'SAFE') playAlertBeep()
    }

    async function fetchHistory() {
      try {
        const res = await fetch('/api/history', { cache: 'no-store' })
        if (!res.ok) return
        const data = await res.json()
        if (active && Array.isArray(data)) {
          setHistory(data)
        }
      } catch {
        // Ignore transient errors
      }
    }

    async function pollStatus() {
      if (pollBusy.current) return
      pollBusy.current = true
      const controller = new AbortController()
      const timer = setTimeout(() => controller.abort(), REQUEST_TIMEOUT_MS)
      try {
        const res = await fetch('/api/status', { cache: 'no-store', signal: controller.signal })
        if (!res.ok) throw new Error('HTTP error')
        const data = await res.json()
        if (!active) return

        if (data) {
          setStatusData(data)
          setServerReady(true)
          latestAlert = data.connected ? { data, receivedAt: Date.now() } : null
          if (!inputsDirty.current) {
            setWaterInput(data.waterThreshold)
            setTiltInput(data.tiltThreshold)
          }
          if (data.connected === true) {
            const nowStr = formatNow(timeOnlyFormatter)
            notify(data)
            setLastUpdated(nowStr)
            if (data.waterSensorOk) {
              const level = Math.max(0, Math.min(100, Math.round(Number(data.waterLevel) || 0)))
              setChartPoints((prev) => [...prev.slice(-(MAX_CHART_POINTS - 1)), { time: nowStr, value: level }])
            }
          }
        }
      } catch {
        if (active) {
          latestAlert = null
          setStatusData((prev) => ({ ...prev, connected: false }))
          setServerReady(false)
        }
      } finally {
        clearTimeout(timer)
        pollBusy.current = false
      }
    }

    pollStatus()
    fetchHistory()
    const statusTimer = setInterval(pollStatus, STATUS_POLL_MS)
    const historyTimer = setInterval(fetchHistory, HISTORY_POLL_MS)
    const reminderTimer = setInterval(() => {
      if (latestAlert && Date.now() - latestAlert.receivedAt < REQUEST_TIMEOUT_MS) notify(latestAlert.data)
    }, 1000)

    return () => {
      active = false
      clearInterval(statusTimer)
      clearInterval(historyTimer)
      clearInterval(reminderTimer)
    }
  }, [])

  async function sendControl(payload) {
    if (!serverReady || saving) return
    setSaving(true)
    setControlMessage('Đang gửi lệnh…')
    const abort = new AbortController()
    const timeout = setTimeout(() => abort.abort(), 10000)
    try {
      const res = await fetch('/api/control', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(payload),
        signal: abort.signal
      })
      if (!res.ok) throw new Error(res.status === 409 ? 'ESP32 chưa online hoặc cảm biến nước chưa sẵn sàng.' : 'Không lưu được lệnh (' + res.status + ').')
      const updated = await res.json()
      inputsDirty.current = false
      setWaterInput(updated.waterThreshold)
      setTiltInput(updated.tiltThreshold)
      setStatusData(prev => ({ ...prev, ...updated, controlPending: true }))
      setControlMessage('Đã lưu lệnh. Chờ ESP32 xác nhận.')
    } catch (error) {
      setControlMessage(error.name === 'AbortError' ? 'Hết thời gian chờ; kiểm tra trạng thái trước khi thử lại.' : error.message)
    } finally {
      clearTimeout(timeout)
      setSaving(false)
    }
  }

  function handleSaveThresholds(e) {
    e.preventDefault()
    sendControl({
      waterThreshold: Number(waterInput),
      tiltThreshold: Number(tiltInput)
    })
  }

  const connected = statusData.connected
  const st = String(statusData.status || 'SAFE').toUpperCase()
  const isFlood = st === 'FLOOD' || st === 'BOTH'
  const isLandslide = st === 'LANDSLIDE' || st === 'BOTH'
  const waterPct =
    connected && statusData.waterSensorOk
      ? Math.max(0, Math.min(100, Math.round(Number(statusData.waterLevel) || 0)))
      : null
  const isEarlyWarning = connected && statusData.waterSensorOk && !isFlood && waterPct >= 50 && waterPct < statusData.waterThreshold

  const gaugeStyle = { '--level': `${(waterPct ?? 0) * 0.78}%` }
  const dotStyle = { transform: `rotate(${220 + (waterPct ?? 0) * 2.8}deg)` }

  function handleExportCsv() {
    const rows = [['Thoi gian', 'Trang thai', 'Chi tiet'], ...filteredHistory.map((ev) => [ev.time, ev.status, ev.message])]
    const csv = '\uFEFF' + rows.map((r) => r.map((v) => `"${String(v).replace(/"/g, '""')}"`).join(',')).join('\n')
    const blob = new Blob([csv], { type: 'text/csv;charset=utf-8;' })
    const url = URL.createObjectURL(blob)
    const a = document.createElement('a')
    a.href = url
    a.download = `water-monitor-history.csv`
    a.click()
    URL.revokeObjectURL(url)
  }

  const maxWater = chartPoints.length > 0 ? Math.max(...chartPoints.map((p) => p.value)) : waterPct ?? 0
  const alertCount = history.filter((h) => h.status !== 'SAFE').length
  const filteredHistory = filter === 'ALL' ? history : history.filter((h) => h.status === filter)

  return (
    <div className={connected ? 'app' : 'app offline'}>
      <AlertNotifications items={notifications} onDismiss={dismissNotification} />
      <header className="topbar">
        <div className="topbar-inner">
          <div className="brand">
            <div className="brand-title">
              WATER MONITOR
              <svg className="brand-drop" viewBox="0 0 24 24" aria-hidden="true">
                <defs>
                  <linearGradient id="dropGrad" x1="0" y1="0" x2="0" y2="1">
                    <stop offset="0" stopColor="#5fd0ff" />
                    <stop offset="1" stopColor="#1b86d6" />
                  </linearGradient>
                </defs>
                <path d="M12 2C9 7 5 10.6 5 15a7 7 0 0 0 14 0c0-4.4-4-8-7-13Z" fill="url(#dropGrad)" />
                <path d="M8.2 14.5c.3 2.2 1.7 3.6 3.8 3.9" fill="none" stroke="#fff" strokeWidth="1.6" strokeLinecap="round" opacity=".85" />
              </svg>
            </div>
            <div className="brand-meta">Cập nhật: {lastUpdated}</div>
          </div>

          <div className="header-tools">
            <span className="current-time">{clock}</span>
            <button
              type="button"
              className={`sound-btn ${darkMode ? 'active' : ''}`}
              onClick={() => setDarkMode((v) => !v)}
            >
              <span>{darkMode ? 'Tối' : 'Sáng'}</span>
            </button>
            <button
              type="button"
              className={`sound-btn ${soundOn ? 'active' : ''}`}
              onClick={() => setSoundOn((v) => !v)}
            >
              <svg viewBox="0 0 24 24" aria-hidden="true">
                <path d="M11 5 6 9H2v6h4l5 4V5Z" />
                {soundOn ? (
                  <path d="M15.5 8.5a5 5 0 0 1 0 7M18.5 5.5a9 9 0 0 1 0 13" />
                ) : (
                  <path d="m16 9 6 6M22 9l-6 6" />
                )}
              </svg>
              <span>{soundOn ? 'Âm web: BẬT' : 'Âm web: TẮT'}</span>
            </button>
          </div>
        </div>
      </header>

      {!connected && (
        <div className="conn-banner" role="status">
          <span className="conn-dot" />
          <span>{serverReady ? 'Chưa kết nối với ESP32' : 'Đang kết nối máy chủ… Dữ liệu trực tiếp sẽ hiện khi kết nối sẵn sàng.'}</span>
        </div>
      )}

      {connected && st !== 'SAFE' && (
        <div className={`alert-banner ${st === 'BOTH' ? 'critical' : st === 'FLOOD' ? 'flood' : 'slide'}`} role="alert">
          <div className="alert-banner-left">
            <span className="alert-pulse" />
            <strong>
              {st === 'BOTH'
                ? 'NGUY HIỂM KHẨN CẤP: PHÁT HIỆN NGẬP LỤT VÀ SẠT LỞ!'
                : st === 'FLOOD'
                  ? `CẢNH BÁO KHẨN CẤP: NGẬP LỤT (${waterPct ?? 0}%)`
                  : 'CẢNH BÁO KHẨN CẤP: PHÁT HIỆN NGUY CƠ SẠT LỞ!'}
            </strong>
          </div>
          {!statusData.pumpRunning && (isFlood || st === 'BOTH') && (
            <button
              type="button"
              className="alert-action-btn"
              disabled={saving || !statusData.waterSensorOk}
              onClick={() => sendControl({ pumpMode: 'ON' })}
            >
              Bật bơm ngay
            </button>
          )}
        </div>
      )}

      <main className="container" id="sec-overview">
        {/* HÀNG 1: 4 THẺ KPI TOÀN CẢNH */}
        <section className="kpi-grid">
          <article className="card water-card">
            <div className="card-content">
              <h3>MỰC NƯỚC</h3>
              <div className="water-value">{waterPct !== null ? `${waterPct}%` : '--'}</div>
            </div>
            <div className="gauge" style={gaugeStyle}>
              {waterPct !== null && <span className="gauge-dot" style={dotStyle} />}
              <div className="gauge-inner">
                <span>{waterPct !== null ? `${waterPct}%` : '--'}</span>
              </div>
            </div>
          </article>

          <article className="card">
            <div className="card-content">
              <h3>NGẬP LỤT</h3>
              {!connected || !statusData.waterSensorOk ? (
                <span className="status-text offline">KHÔNG CÓ DỮ LIỆU</span>
              ) : isFlood ? (
                <span className="status-text flood">NGẬP LỤT</span>
              ) : isEarlyWarning ? (
                <span className="status-text early">CẢNH BÁO</span>
              ) : (
                <span className="status-text safe">AN TOÀN</span>
              )}
            </div>
            <div className="card-icon flood-icon" aria-hidden="true">
              <svg viewBox="0 0 24 24">
                <path d="M2 14c2-1.5 4-1.5 6 0s4 1.5 6 0 4-1.5 6 0M2 19c2-1.5 4-1.5 6 0s4 1.5 6 0 4-1.5 6 0" />
              </svg>
            </div>
          </article>

          <article className="card">
            <div className="card-content">
              <h3>SẠT LỞ</h3>
              {!connected || !statusData.tiltSensorOk ? (
                <span className="status-text offline">KHÔNG CÓ DỮ LIỆU</span>
              ) : isLandslide ? (
                <span className="status-text warning">SẠT LỞ</span>
              ) : (
                <span className="status-text safe">AN TOÀN</span>
              )}
              {connected && statusData.tiltSensorOk && (
                <div className="tilt-meta">
                  X: {Number(statusData.tiltX || 0).toFixed(1)}° · Y: {Number(statusData.tiltY || 0).toFixed(1)}°
                </div>
              )}
            </div>
            <div className="card-icon landslide-icon" aria-hidden="true">
              <svg viewBox="0 0 24 24">
                <path d="M3 20 10 6l4 7 2-3 5 10Z" />
              </svg>
            </div>
          </article>

          <article className="card devices-compact">
            <h3>THIẾT BỊ</h3>
            <div className="device-list">
              <div className="device-row">
                <span>ESP32</span>
                <span className={`device-pill ${connected ? 'info' : 'err'}`}>
                  <i className="dot" /> {connected ? 'ONLINE' : 'OFFLINE'}
                </span>
              </div>
              <div className="device-row">
                <span>HC-SR04</span>
                <span className={`device-pill ${connected && statusData.waterSensorOk ? 'ok' : 'err'}`}>
                  <i className="dot" /> {!connected ? 'OFFLINE' : statusData.waterSensorOk ? 'OK' : 'LỖI'}
                </span>
              </div>
              <div className="device-row">
                <span>MPU6050</span>
                <span className={`device-pill ${connected && statusData.tiltSensorOk ? 'ok' : 'err'}`}>
                  <i className="dot" /> {!connected ? 'OFFLINE' : statusData.tiltSensorOk ? 'OK' : 'LỖI'}
                </span>
              </div>
            </div>
          </article>
        </section>

        {/* HÀNG 2: BENTO 2 CỘT (TRÁI: BIỂU ĐỒ + LỊCH SỬ | PHẢI: ĐIỀU KHIỂN + NGƯỠNG + THỐNG KÊ) */}
        <section className="bento-main">
          <div className="bento-left">
            <article className="card panel-card" id="sec-chart">
              <div className="panel-head">
                <h3>BIỂU ĐỒ MỰC NƯỚC</h3>
                <div className="chart-legend">
                  <span className="legend-item"><i className="legend-line" /> Mực nước</span>
                  <span className="legend-item"><i className="legend-thresh" /> Ngưỡng: {statusData.waterThreshold}%</span>
                </div>
              </div>
              {chartPoints.length === 0 ? (
                <div className="chart-empty">Chưa có dữ liệu biểu đồ</div>
              ) : (
                <WaterChart points={chartPoints} threshold={statusData.waterThreshold} />
              )}
            </article>

            <article className="card panel-card" id="sec-history">
              <div className="panel-head">
                <h3>LỊCH SỬ CẢNH BÁO</h3>
                <div className="filter-pills">
                  {[
                    { key: 'ALL', label: 'Tất cả' },
                    { key: 'FLOOD', label: 'Ngập' },
                    { key: 'LANDSLIDE', label: 'Sạt lở' },
                    { key: 'SAFE', label: 'An toàn' }
                  ].map((f) => (
                    <button
                      key={f.key}
                      type="button"
                      className={`pill-btn ${filter === f.key ? 'active' : ''}`}
                      onClick={() => setFilter(f.key)}
                    >
                      {f.label}
                    </button>
                  ))}
                  <button type="button" className="pill-btn export-btn" onClick={handleExportCsv}>
                    Xuất CSV
                  </button>
                </div>
              </div>

              <div className="history-table-wrapper">
                <table className="history-table">
                  <thead>
                    <tr>
                      <th scope="col">Thời gian</th>
                      <th scope="col">Trạng thái</th>
                      <th scope="col">Chi tiết</th>
                    </tr>
                  </thead>
                  <tbody>
                    {filteredHistory.length === 0 ? (
                      <tr>
                        <td colSpan="3" className="history-empty">
                          Chưa có dữ liệu cảnh báo
                        </td>
                      </tr>
                    ) : (
                      filteredHistory.map((ev, idx) => (
                        <tr key={`${ev.time}-${idx}`}>
                          <td className="history-time">{ev.time}</td>
                          <td>{ev.status}</td>
                          <td>
                            <span className={`status-badge status-${String(ev.status).toLowerCase()}`}>
                              {ev.message}
                            </span>
                          </td>
                        </tr>
                      ))
                    )}
                  </tbody>
                </table>
              </div>
            </article>
          </div>

          <div className="bento-right" id="sec-control">
            <article className="card control-card">
              <div className="control-head">
                <h3>CÒI ESP32</h3>
                <span className="threshold-now">
                  {!connected || statusData.actualBuzzerEnabled == null ? 'CHƯA XÁC NHẬN' : statusData.actualBuzzerEnabled ? 'ĐANG BẬT' : 'ĐANG TẮT'}
                </span>
              </div>
              <p className="control-note" role="status">
                {!serverReady ? 'Đang chờ kết nối máy chủ.' : !connected ? 'ESP32 chưa kết nối.' : statusData.actualBuzzerEnabled == null ? 'Cần nạp firmware mới cho ESP32 để điều khiển còi.' : statusData.controlPending || statusData.actualBuzzerEnabled !== statusData.buzzerEnabled ? 'Chờ ESP32 xác nhận thay đổi.' : 'Đã xác nhận từ ESP32.'}
              </p>
              <p className="control-note">Tắt còi sẽ tắt âm báo tại thiết bị; đèn, cảnh báo trên web và điều khiển bơm vẫn hoạt động.</p>
              <div className="mode-group">
                {[true, false].map(enabled => (
                  <button key={String(enabled)} type="button"
                    disabled={!serverReady || !connected || saving || statusData.actualBuzzerEnabled == null}
                    className={`mode-btn ${statusData.buzzerEnabled === enabled ? 'active' : ''}`}
                    onClick={() => sendControl({ buzzerEnabled: enabled })}>
                    {enabled ? 'Bật còi' : 'Tắt còi'}
                  </button>
                ))}
              </div>
              {controlMessage && <p className="control-note" role="status">{controlMessage}</p>}
            </article>
            <article className="card control-card">
              <div className="control-head">
                <h3>ĐIỀU KHIỂN MÁY BƠM</h3>
                <span className={`status-text ${statusData.pumpRunning ? 'flood' : 'offline'}`}>
                  {!connected || statusData.pumpRunning == null ? 'CHƯA XÁC NHẬN' : statusData.pumpRunning ? 'RELAY ĐANG BẬT' : 'RELAY ĐANG TẮT'}
                </span>
              </div>
              <p className="control-note">Bật/tắt tay tối đa 2 phút; mất kết nối sẽ trở về tự động. Trạng thái relay do ESP32 báo, chưa xác nhận dòng nước thực tế.</p>
              <p className="control-note" role="status">{!serverReady ? 'Đang chờ kết nối máy chủ' : !connected ? 'Chưa có xác nhận từ ESP32' : statusData.controlPending ? 'Chờ ESP32 nhận cấu hình' : 'ESP32 đã nhận cấu hình'}{controlMessage ? ' · ' + controlMessage : ''}</p>
              <div className="mode-group">
                {['AUTO', 'ON', 'OFF'].map((mode) => (
                  <button
                    key={mode}
                    type="button"
                    disabled={!serverReady || saving || (mode === 'ON' && (!connected || !statusData.waterSensorOk))}
                    className={`mode-btn ${statusData.pumpMode === mode ? 'active' : ''}`}
                    onClick={() => sendControl({ pumpMode: mode })}
                  >
                    {mode === 'AUTO' ? 'Tự động' : mode === 'ON' ? 'Bật' : 'Tắt'}
                  </button>
                ))}
              </div>
            </article>

            <form className="card control-card" onSubmit={handleSaveThresholds}>
              <div className="control-head">
                <h3>NGƯỠNG CẢNH BÁO</h3>
                <span className="threshold-now">
                  {statusData.waterThreshold}% / {statusData.tiltThreshold}°
                </span>
              </div>
              <div className="threshold-row">
                <label>
                  <span>Mực nước (%)</span>
                  <input
                    type="number"
                    min="10"
                    max="95"
                    value={waterInput}
                    onChange={(e) => { inputsDirty.current = true; setWaterInput(e.target.value) }}
                  />
                </label>
                <label>
                  <span>Góc nghiêng (°)</span>
                  <input
                    type="number"
                    min="1"
                    max="45"
                    value={tiltInput}
                    onChange={(e) => { inputsDirty.current = true; setTiltInput(e.target.value) }}
                  />
                </label>
                <button type="submit" className="save-btn" disabled={!serverReady || saving}>
                  Lưu
                </button>
              </div>
            </form>

            <article className="card stats-card">
              <h3>THỐNG KÊ NHANH</h3>
              <div className="stats-grid">
                <div className="stat-box">
                  <span className="stat-label">Mực nước cao nhất</span>
                  <strong className="stat-val">{maxWater}%</strong>
                </div>
                <div className="stat-box">
                  <span className="stat-label">Số lần cảnh báo</span>
                  <strong className="stat-val">{alertCount}</strong>
                </div>
              </div>
            </article>
          </div>
        </section>
      </main>

      <nav className="mobile-nav" aria-label="Điều hướng ứng dụng">
        {[
          { id: 'overview', label: 'Tổng quan', target: 'sec-overview' },
          { id: 'control', label: 'Điều khiển', target: 'sec-control' },
          { id: 'history', label: 'Lịch sử', target: 'sec-history' }
        ].map((tab) => (
          <button
            key={tab.id}
            type="button"
            className={`mobile-nav-btn ${mobileTab === tab.id ? 'active' : ''}`}
            onClick={() => {
              setMobileTab(tab.id)
              document.getElementById(tab.target)?.scrollIntoView({ behavior: 'smooth', block: 'start' })
            }}
          >
            {tab.label}
          </button>
        ))}
      </nav>
    </div>
  )
}
