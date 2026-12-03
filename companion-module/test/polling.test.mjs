import assert from 'node:assert/strict'
import test from 'node:test'
import ModuleInstance from '../dist/main.js'
// eslint-disable-next-line n/no-unpublished-import
import { DeFeedbackApi } from '../dist/api.js'

test('delayed host replies, command bursts and destruction keep one current poll', async (t) => {
	t.mock.timers.enable({ apis: ['setTimeout'] })
	const requests = []
	t.mock.method(DeFeedbackApi.prototype, 'getState', () => new Promise((resolve) => requests.push(resolve)))
	t.mock.method(DeFeedbackApi.prototype, 'command', async () => {})
	const client = Object.assign(Object.create(ModuleInstance.prototype), {
		updateStatus() {},
		updateDefinitions() {},
		setVariableValues() {},
		checkAllFeedbacks() {},
	})
	const state = (version) => ({ version, pluginMode: 'defeedback', lanes: [], latencyMs: 0, cpuPercent: 0 })

	await client.init({ host: 'first' })
	await client.configUpdated({ host: 'second' })
	assert.equal(requests.length, 2)
	requests[1](state('second'))
	await Promise.resolve()
	requests[0](state('first'))
	await Promise.resolve()
	assert.equal(client.latestState.version, 'second')
	t.mock.timers.tick(250)
	assert.equal(requests.length, 3)
	await client.runCommand({ type: 'resetXRuns' })
	await client.runCommand({ type: 'resetXRuns' })
	t.mock.timers.tick(500)
	assert.equal(requests.length, 3)
	requests[2](state('second'))
	await Promise.resolve()
	t.mock.timers.tick(50)
	assert.equal(requests.length, 4)

	await client.destroy()
	requests[3](state('after destroy'))
	await Promise.resolve()
	t.mock.timers.tick(1000)
	assert.equal(client.latestState.version, 'second')
	assert.equal(requests.length, 4)
})
