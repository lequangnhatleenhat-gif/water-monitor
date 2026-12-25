import test from 'node:test'
import assert from 'node:assert/strict'
import { alertTransition, createAlertNotifier } from './alertNotifications.js'

const sample = { connected: true, status: 'SAFE', waterLevel: 74, waterThreshold: 70, tiltX: 7, tiltY: -2 }
test('initial safe state and repeated polling do not notify', () => {
  assert.equal(alertTransition(null, sample), null)
  assert.equal(alertTransition('FLOOD', { ...sample, status: 'FLOOD' }), null)
})

test('repeats an ongoing alert every 15 seconds and stops on recovery or offline', () => {
  const notifier = createAlertNotifier()
  const flood = { ...sample, status: 'FLOOD' }
  assert.equal(notifier.next(sample, 0), null)
  assert.equal(notifier.next(flood, 1000).status, 'FLOOD')
  assert.equal(notifier.next(flood, 15999), null)
  assert.equal(notifier.next(flood, 16000).reminder, true)
  assert.equal(notifier.next(flood, 16000), null)
  assert.equal(notifier.next({ ...flood, connected: false }, 31000), null)
  assert.equal(notifier.next(sample, 32000).status, 'SAFE')
  assert.equal(notifier.next(sample, 60000), null)
  assert.equal(notifier.next(flood, 61000).status, 'FLOOD')
  assert.equal(notifier.next({ ...sample, status: 'BOTH' }, 62000).status, 'BOTH')
  assert.equal(notifier.next({ ...sample, status: 'BOTH' }, 76000), null)
  assert.equal(notifier.next({ ...sample, status: 'BOTH' }, 77000).reminder, true)
})
test('active alert on opening, escalation, recovery, and offline handling', () => {
  assert.equal(alertTransition(null, { ...sample, status: 'LANDSLIDE' }).status, 'LANDSLIDE')
  assert.match(alertTransition('SAFE', { ...sample, status: 'FLOOD' }).description, /74%/)
  assert.equal(alertTransition('FLOOD', { ...sample, status: 'BOTH' }).status, 'BOTH')
  assert.equal(alertTransition('BOTH', sample).status, 'SAFE')
  assert.equal(alertTransition('BOTH', { ...sample, connected: false }), null)
  assert.equal(alertTransition('BOTH', { ...sample, waterSensorOk: false }), null)
  assert.equal(alertTransition('SAFE', { ...sample, status: 'INVALID' }), null)
})
