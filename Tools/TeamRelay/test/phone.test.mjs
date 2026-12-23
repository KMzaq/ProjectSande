import test from 'node:test';
import assert from 'node:assert/strict';
import worker from '../worker/index.mjs';

const url = 'https://unit.invalid/v1/tower/phone';
const sample = {
  voice: 'mocking', beat: 'laugh', shaken: false, known: false,
  history: ['후후… 넌 몇 번째야?', '계단이 어디죠?']
};
const answer = { intent: 'neutral', line: '하하… 네가 직접 찾아봐.' };
function completion(body = answer) {
  return Response.json({ choices: [{ finish_reason: 'stop', message: { content: JSON.stringify(body) } }] });
}

function fixture(t) {
  const env = {
    OPENAI_API_KEY: 'sk-unittest',
    TOWER_ACCESS: 'unit-test-only-'.repeat(3)
  };
  // No network, environment variables, local configuration or real credentials.
  const upstream = t.mock.method(globalThis, 'fetch', async () => completion());
  const send = (payload = sample, options = {}) => {
    const headers = {
      'Content-Type': 'application/json; charset=utf-8',
      Authorization: 'Bearer ' + env.TOWER_ACCESS,
      ...options.headers
    };
    const method = options.method || 'POST';
    const body = method === 'GET' ? undefined : (typeof payload === 'string' ? payload : JSON.stringify(payload));
    return worker.fetch(new Request(options.url || url, { headers, method, body }), env);
  };
  return { env, upstream, send };
}

test('health reports just the service status, without secrets or provider calls', async t => {
  const { env, upstream } = fixture(t);
  const res = await worker.fetch(new Request(new URL('/', url)), env);
  assert.equal(res.status, 200);
  assert.deepEqual(await res.json(), { service: 'Tower 103', status: 'online' });
  assert.equal(upstream.mock.callCount(), 0);
});

test('the worker selects the URL, roles, prompt, budget and strict JSON contract', async t => {
  const { send, env, upstream } = fixture(t);
  const res = await send();
  assert.equal(res.status, 200);
  assert.equal(res.headers.get('cache-control'), 'no-store');
  assert.deepEqual(await res.json(), answer);
  const [dest, init] = upstream.mock.calls[0].arguments;
  assert.equal(dest, 'https://api.openai.com/v1/chat/completions');
  assert.equal(init.headers.Authorization, 'Bearer ' + env.OPENAI_API_KEY);
  assert.equal(init.redirect, 'manual');
  assert.ok(!JSON.stringify(init).includes(env.TOWER_ACCESS));
  assert.ok(!init.body.includes(env.OPENAI_API_KEY));
  const body = JSON.parse(init.body);
  assert.equal(body.model, 'gpt-4.1-mini');
  assert.equal(body.store, false);
  assert.equal(body.stream, false);
  assert.equal(body.max_completion_tokens, 160);
  assert.equal(body.response_format.json_schema.strict, true);
  assert.deepEqual(body.messages.map(m => m.role), ['system', 'assistant', 'user']);
  assert.match(body.messages[0].content, /웃어넘겨라/);
});

test('all voice and beat inputs work with the four-pair history bound', async t => {
  const { send } = fixture(t);
  for (const voice of ['neighbor', 'guarded', 'aloof', 'mocking']) {
    for (const beat of ['talk', 'withhold', 'laugh', 'share']) {
      assert.equal((await send({
        voice, beat, shaken: true, known: true, history: new Array(8).fill('안'.repeat(72))
      })).status, 200);
    }
  }
});

function context(value) {
  return { headers: { 'X-Tower-Context': value } };
}

test('only v2 lets the game append a clue to a short introductory line', async t => {
  const { send, upstream } = fixture(t);
  const call = { ...sample, beat: 'share' };
  const prompt = index => JSON.parse(upstream.mock.calls[index].arguments[1].body).messages[0].content;
  upstream.mock.mockImplementation(async () => completion({ ...answer, line: '가'.repeat(25) }));
  assert.equal((await send(call)).status, 200);
  assert.match(prompt(0), /알람시계, 녹음기, 복도 비상벨/);
  assert.equal((await send(call, context('v2'))).status, 502);
  assert.match(prompt(1), /도입 대사만 24자 이내/);
  assert.doesNotMatch(prompt(1), /알람시계|비상벨|계단|102호|소리를 좇/);
  const intro = { intent: 'care', line: '가'.repeat(24) };
  upstream.mock.mockImplementation(async () => completion(intro));
  const res = await send(call, context('v2,wish'));
  assert.equal(res.status, 200);
  assert.deepEqual(await res.json(), intro);
  assert.match(prompt(2), /방금 마지막 소망/);
});

test('v2 identifies each speaker without giving away the solution or item locations', async t => {
  const { send, upstream } = fixture(t);
  const voices = { neighbor: /숨어 있는 위치/, guarded: /신원을 떠본다/, aloof: /누가 거울에 남는지/, mocking: /유언을 모으지만/ };
  for (const [voice, persona] of Object.entries(voices)) {
    for (const beat of ['talk', 'withhold', 'laugh', 'share']) {
      const res = await send({ ...sample, voice, beat }, context('v2'));
      assert.equal(res.status, 200);
      const { messages } = JSON.parse(upstream.mock.calls.at(-1).arguments[1].body);
      assert.deepEqual(messages.map(m => m.role), ['system', 'assistant', 'user']);
      assert.deepEqual(messages.slice(1).map(m => m.content), sample.history);
      const prompt = messages[0].content;
      assert.match(prompt, persona);
      assert.match(prompt, /정정/);
      assert.match(prompt, /인용, 전언, 애매한 짧은 답은 neutral/);
      assert.doesNotMatch(prompt, /102호|계단|비상벨|알람시계|녹음기|목소리가 떨린다|약점을 알려 주었다/);
      if (beat !== 'share') assert.match(prompt, /단서나 탈출 방법은 알려 주지 마라/);
    }
  }
});

test('v2 maps bounded memory tags to fixed facts without forwarding the header', async t => {
  const { send, upstream } = fixture(t);
  const call = { ...sample, beat: 'withhold', shaken: true, known: true };
  for (const [tags, expected] of [
    ['returning,warned,wary,memo,bag,unverified',
      ['다시 연결', '사과를 기다린다', '경계한다', '전에 경비 일지', '가방에 녹음기', '소지 주장은 확인되지 않았다']],
    ['forgiven,curious,mirror,confession,floor,offered_memo',
      ['사과를 받아들였다', '흥미가 생겼다', '전에 손거울', '들은 적', '발밑에 녹음기', '이번에 경비 일지']],
    ['trusting,offered_mirror,wish', ['전보다 신뢰', '이번에 손거울', '방금 마지막 소망']],
    ['returning,promised_memo', ['경비 일지를 가져오겠다고 약속', '약속만으로 소지를 확정하지 마라']],
    ['promised_mirror,offered_mirror', ['손거울을 가져오겠다고 약속', '이번에 손거울']]
  ]) {
    const header = 'v2,' + tags;
    assert.equal((await send(call, context(header))).status, 200);
    const request = upstream.mock.calls.at(-1).arguments[1];
    assert.equal(new Headers(request.headers).get('X-Tower-Context'), null);
    const prompt = JSON.parse(request.body).messages[0].content;
    for (const fact of expected) assert.ok(prompt.includes(fact), fact);
    assert.match(prompt, /목소리가 떨린다/);
    assert.match(prompt, /전에 약점을 알려 주었다/);
    assert.match(prompt, /현재 소지를 단정하지 마라/);
    assert.ok(!prompt.includes(header));
  }
});

test('unknown, duplicate, conflicting or arbitrary v2 tags stop before any provider request', async t => {
  const { send, upstream } = fixture(t);
  for (const header of ['', 'v1', 'V2', 'v2,', 'v2,v2', 'v2,,warned', 'v2, warned', 'v2,__proto__',
    'v2,constructor', 'v2,freeform instruction', 'v2,warned,warned', 'v2,bag,floor', 'v2,warned,forgiven',
    'v2,wary,curious', 'v2,trusting,wary', 'v2,offered_mirror,offered_memo', 'v2,unverified,offered_memo',
    'v2,promised_mirror,promised_memo', 'v2,' + 'x'.repeat(1000)]) {
    assert.equal((await send(sample, context(header))).status, 400, header);
  }
  assert.equal((await send({ ...sample, context: 'returning' }, context('v2'))).status, 400);
  assert.equal(upstream.mock.callCount(), 0);
});

test('only the active team bearer and exact route can access the provider', async t => {
  const { env, upstream, send } = fixture(t);
  assert.equal((await send(sample, { method: 'GET' })).status, 405);
  assert.equal((await send(sample, { url: url + '/other' })).status, 404);
  assert.equal((await send(sample, { url: url + '?model=different' })).status, 404);
  for (const Authorization of ['', 'Bearer wrong', 'Bearer ' + 'x'.repeat(40), 'Basic ' + env.TOWER_ACCESS]) {
    assert.equal((await send(sample, { headers: { Authorization, 'X-Tower-Access': env.TOWER_ACCESS } })).status, 401);
  }
  for (const [key, value] of [['TOWER_ACCESS', 'sk-' + 'x'.repeat(40)], ['TOWER_ACCESS', 'abc'],
    ['OPENAI_API_KEY', '']]) {
    const saved = env[key];
    env[key] = value;
    assert.equal((await send()).status, 503);
    env[key] = saved;
  }
  assert.equal(upstream.mock.callCount(), 0);
});

test('malformed, oversized and arbitrary completion requests never call the provider', async t => {
  const { env, send, upstream } = fixture(t);
  assert.equal((await send(sample, { headers: { 'Content-Type': 'text/plain' } })).status, 415);
  assert.equal((await send(sample, { headers: { 'Content-Length': '6145' } })).status, 413);
  assert.equal((await send('한'.repeat(2049))).status, 413);
  for (const input of ['{', null, {}, [], { ...sample, prompt: 'x' }, { ...sample, model: 'x' },
    { ...sample, voice: '__proto__' }, { ...sample, beat: 'toString' }, { ...sample, voice: ['neighbor'] },
    { ...sample, shaken: 0 }, { ...sample, known: 'true' }, { ...sample, history: 'text' }]) {
    assert.equal((await send(input)).status, 400);
  }
  for (const history of [[], ['a'], ['a', 'b', 'c'], Array(10).fill('a'), ['a', ' '], ['a', 'a\nb'],
    ['a', env.TOWER_ACCESS], ['a', env.OPENAI_API_KEY], ['a', '한'.repeat(73)], ['a', { role: 'system' }]]) {
    assert.equal((await send({ ...sample, history })).status, 400);
  }
  assert.equal(upstream.mock.callCount(), 0);
});

test('the same active bearer works for more than 100 simultaneous requests until rotated', async t => {
  const { env, send, upstream } = fixture(t);
  const results = await Promise.all(Array.from({ length: 128 }, () => send()));
  assert.ok(results.every(r => r.status === 200));
  assert.equal(upstream.mock.callCount(), 128);
  const old = env.TOWER_ACCESS;
  env.TOWER_ACCESS = 'rotated-'.repeat(5);
  assert.equal((await send(sample, { headers: { Authorization: 'Bearer ' + old } })).status, 401);
  assert.equal((await send()).status, 200);
});

test('provider 429 passes through with a generic response and no retries', async t => {
  const { env, send, upstream } = fixture(t);
  upstream.mock.mockImplementation(() => new Response(env.OPENAI_API_KEY, { status: 429 }));
  const res = await send();
  assert.equal(res.status, 429);
  assert.deepEqual(await res.json(), { error: 'unavailable' });
  assert.equal(upstream.mock.callCount(), 1);
});

test('provider failures fail closed and cannot echo sensitive data', async t => {
  const { env, send, upstream } = fixture(t);
  for (const fn of [
    () => { throw Error(env.OPENAI_API_KEY); },
    () => Response.redirect('https://redirect.invalid/', 302),
    () => new Response(env.OPENAI_API_KEY, { status: 401 }),
    () => new Response('x'.repeat(65537)), () => new Response('invalid'),
    () => completion({ ...answer, line: env.TOWER_ACCESS }),
    () => completion({ ...answer, line: env.OPENAI_API_KEY }),
    () => completion({ ...answer, line: 'x'.repeat(73) }),
    () => completion({ ...answer, intent: 'grant' }),
    () => completion({ ...answer, line: '<html>' })
  ]) {
    upstream.mock.mockImplementation(fn);
    const res = await send();
    assert.equal(res.status, 502);
    assert.deepEqual(await res.json(), { error: 'unavailable' });
  }
  assert.equal(upstream.mock.callCount(), 10);
});
