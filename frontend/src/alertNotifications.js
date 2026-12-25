const titles = {
  FLOOD: 'Cảnh báo ngập lụt',
  LANDSLIDE: 'Cảnh báo sạt lở',
  BOTH: 'Ngập lụt và nguy cơ sạt lở',
  SAFE: 'Hệ thống trở lại an toàn'
}

export const ALERT_REMINDER_MS = 15000

export function createAlertNotifier() {
  let previous = null
  let lastNotifiedAt = null
  return {
    next(data, now) {
      if (!data.connected || !titles[data.status]) return null
      if (data.status === 'SAFE' && (data.waterSensorOk === false || data.tiltSensorOk === false)) return null
      let notification = alertTransition(previous, data)
      if (!notification && data.status !== 'SAFE' && lastNotifiedAt !== null && now - lastNotifiedAt >= ALERT_REMINDER_MS) {
        notification = alertTransition(null, data)
        notification = { ...notification, title: 'Nhắc lại: ' + notification.title, reminder: true }
      }
      previous = data.status
      if (notification) lastNotifiedAt = now
      return notification
    }
  }
}

export function alertTransition(previous, data) {
  if (!data.connected || !titles[data.status] || previous === data.status) return null
  if (data.status === 'SAFE' && previous == null) return null
  if (data.status === 'SAFE' && (data.waterSensorOk === false || data.tiltSensorOk === false)) return null
  const level = Math.round(Number(data.waterLevel) || 0)
  const descriptions = {
    FLOOD: `Mực nước ${level}%, ngưỡng cảnh báo ${data.waterThreshold}%.`,
    LANDSLIDE: `Góc nghiêng X: ${Number(data.tiltX || 0).toFixed(1)}°, Y: ${Number(data.tiltY || 0).toFixed(1)}°.`,
    BOTH: `Mực nước ${level}% và góc nghiêng vượt ngưỡng. Kiểm tra thiết bị.`,
    SAFE: 'Mực nước và góc nghiêng đã trở về dưới ngưỡng cảnh báo.'
  }
  return { status: data.status, title: titles[data.status], description: descriptions[data.status] }
}
