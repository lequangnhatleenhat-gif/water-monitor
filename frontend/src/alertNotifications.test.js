import test from 'node:test'
import assert from 'node:assert/strict'
import { alertTransition } from './alertNotifications.js'

const sample = { connected: true, status: 'SAFE', waterLevel: 74, waterThreshold: 70, tiltX: 7, tiltY: -2 }
test('initial safe state and repeated polling do not notify', () => {
  assert.equal(alertTransition(null, sample), null)
  assert.equal(alertTransition('FLOOD', { ...sample, status: 'FLOOD' }), null)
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
