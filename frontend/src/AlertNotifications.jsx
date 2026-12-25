import { useEffect } from 'react'

function Notification({ item, onDismiss }) {
  useEffect(() => {
    const timer = setTimeout(() => onDismiss(item.id), 10000)
    return () => clearTimeout(timer)
  }, [item.id, onDismiss])

  return (
    <article className={`alert-toast toast-${item.status.toLowerCase()}`} role="status">
      <span className="toast-symbol" aria-hidden="true">{item.status === 'SAFE' ? '✓' : '!'}</span>
      <div className="toast-content">
        <strong>{item.title}</strong>
        <p>{item.description}</p>
        <time>{item.time} · Xem lại trong Lịch sử cảnh báo</time>
      </div>
      <button className="toast-dismiss" type="button" aria-label="Đóng thông báo" onClick={() => onDismiss(item.id)}>×</button>
    </article>
  )
}

export default function AlertNotifications({ items, onDismiss }) {
  return (
    <aside className="toast-stack" aria-label="Thông báo cảnh báo" aria-live="polite" aria-relevant="additions">
      {items.map(item => <Notification key={item.id} item={item} onDismiss={onDismiss} />)}
    </aside>
  )
}
