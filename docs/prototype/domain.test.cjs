const assert = require('node:assert/strict');
const { test } = require('node:test');
const domain = require('./domain.js');

const today = '2026-11-25';
const now = '2026-11-25T04:00:00.000Z';

test('发布验收显示完整的归属进度与跨计划阻塞者', () => {
  const project = domain.createProject(today);
  const { items } = domain.analyze(project, today);

  assert.equal(project.title, '产品发布');
  assert.deepEqual(project.plans.map(({ id }) => id), ['release', 'platform']);
  assert.deepEqual(items['M-RELEASE'].progress, { done: 3, total: 3 });
  assert.deepEqual(items['M-RELEASE'].blockers, ['T-SEC']);
  assert.equal(items['T-SEC'].node.owner, '王宇');
  assert.equal(items['M-RELEASE'].canConfirm, false);
  assert.equal(items['T-PACK'].status, 'done');
  assert.deepEqual(items['T-LAUNCH'].blockers, ['M-RELEASE']);
});

test('完成前置后手动确认里程碑，重开前置时重新阻塞下游', () => {
  const initial = domain.createProject(today);
  const reviewDone = domain.apply(initial, { type: 'status', id: 'T-SEC', status: 'done' }, { today, now });
  const ready = domain.analyze(reviewDone, today).items['M-RELEASE'];
  assert.equal(ready.status, 'pending');
  assert.equal(ready.canConfirm, true);

  const confirmed = domain.apply(reviewDone, { type: 'confirm', id: 'M-RELEASE' }, { today, now });
  const release = domain.analyze(confirmed, today).items;
  assert.deepEqual(release['T-LAUNCH'].blockers, []);
  assert.equal(confirmed.history.at(-1).type, 'confirm');

  const reopened = domain.apply(confirmed, { type: 'status', id: 'T-SEC', status: 'todo' }, { today, now });
  const afterReopen = domain.analyze(reopened, today).items;
  assert.equal(afterReopen['M-RELEASE'].status, 'pending');
  assert.deepEqual(afterReopen['M-RELEASE'].progress, { done: 3, total: 3 });
  assert.deepEqual(afterReopen['M-RELEASE'].blockers, ['T-SEC']);
  assert.deepEqual(afterReopen['T-LAUNCH'].blockers, ['M-RELEASE']);
  assert.equal(reopened.history.at(-1).type, 'rollback');
  assert.throws(() => domain.apply(reopened, { type: 'confirm', id: 'M-RELEASE' }, { today, now }), {
    code: 'milestone-blocked', blockers: ['T-SEC'],
  });
  assert.equal(initial.history.length, 0);
  assert.equal(domain.analyze(confirmed, today).items['M-RELEASE'].status, 'confirmed');
});

test('风险完成先要求确认，向下游显示来源并在前置补齐后解除', () => {
  const initial = domain.createProject(today);
  const finish = { type: 'status', id: 'T-LAUNCH', status: 'done' };
  assert.throws(() => domain.apply(initial, finish, { today, now }), {
    code: 'blocked', blockers: ['M-RELEASE'],
  });
  assert.equal(initial.history.length, 0);

  const forced = domain.apply(initial, { ...finish, force: true }, { today, now });
  const { items } = domain.analyze(forced, today);
  assert.equal(items['T-LAUNCH'].risk, true);
  assert.deepEqual(items['M-SIGN'].blockers, []);
  assert.deepEqual(items['M-SIGN'].riskSources, ['T-LAUNCH']);
  assert.equal(forced.history.at(-1).type, 'risk-complete');

  const reviewed = domain.apply(forced, { type: 'status', id: 'T-SEC', status: 'done' }, { today, now });
  const confirmed = domain.apply(reviewed, { type: 'confirm', id: 'M-RELEASE' }, { today, now });
  const cleared = domain.analyze(confirmed, today).items;
  assert.equal(cleared['T-LAUNCH'].risk, false);
  assert.deepEqual(cleared['M-SIGN'].riskSources, []);
  assert.equal(confirmed.history.at(-1).type, 'risk-cleared');

  const reopened = domain.apply(confirmed, { type: 'status', id: 'T-SEC', status: 'todo' }, { today, now });
  assert.equal(domain.analyze(reopened, today).items['T-LAUNCH'].risk, false);
});

test('新增依赖或调整归属形成循环时报告路径并保留原项目', () => {
  const project = domain.createProject(today);
  const cases = [
    [{ type: 'addDependency', from: 'M-RELEASE', to: 'T-CHECK' }, ['M-RELEASE', 'T-CHECK', 'M-RELEASE']],
    [{ type: 'addDependency', from: 'T-LAUNCH', to: 'T-CHECK' }, ['T-LAUNCH', 'T-CHECK', 'M-RELEASE', 'T-LAUNCH']],
    [{ type: 'edit', id: 'T-LAUNCH', changes: { milestoneId: 'M-RELEASE' } }, ['T-LAUNCH', 'M-RELEASE', 'T-LAUNCH']],
    [{ type: 'addDependency', from: 'T-PACK', to: 'T-CHECK' }, ['T-PACK', 'T-CHECK', 'T-PACK']],
  ];

  for (const [command, path] of cases) {
    assert.throws(() => domain.apply(project, command, { today, now }), { code: 'cycle', path });
  }
  assert.deepEqual(project, domain.createProject(today));
});

test('近期跟进列全命中原因，记录跟进后仍保留截止逾期', () => {
  const initial = domain.createProject(today);
  const followUps = project => domain.followUps(project, domain.analyze(project, today), 'platform', today);
  assert.deepEqual(followUps(initial), [{
    id: 'T-SEC', group: '已逾期', reasons: ['截止逾期', '漏跟进'], date: '2026-11-24',
  }]);

  const command = { type: 'followUp', id: 'T-SEC', result: '评审问题已提交复核', nextDate: '2026-11-26' };
  const submitted = domain.apply(initial, command, { today, now });
  assert.deepEqual(followUps(submitted), [{
    id: 'T-SEC', group: '已逾期', reasons: ['截止逾期', '即将跟进'], date: '2026-11-24',
  }]);
  assert.ok(submitted.history.some(event => event.message.includes(command.result)));

  const unscheduled = domain.apply(submitted, { ...command, nextDate: null }, { today, now });
  assert.deepEqual(followUps(unscheduled)[0].reasons, ['截止逾期']);
});

test('当前统计按范围统计叶子任务，按实际发生日汇总本周投入', () => {
  const project = domain.createProject(today);
  const metrics = (current, scope) => domain.metrics(current, domain.analyze(current, today), scope, today);
  const expected = [
    ['release', { done: 3, total: 4 }, { done: 0, total: 3 }],
    ['platform', { done: 1, total: 2 }, { done: 1, total: 2 }],
    ['all', { done: 4, total: 6 }, { done: 1, total: 5 }],
    ['M-SIGN', { done: 0, total: 0 }, { done: 0, total: 0 }],
  ];
  for (const [scope, completion, late] of expected) {
    assert.deepEqual(metrics(project, scope), {
      completion, late, effort: 0, periodStart: '2026-11-19', periodEnd: today, weekStart: '2026-11-23',
    });
  }

  const log = { type: 'followUp', id: 'T-SEC', result: '补记评审投入', nextDate: null };
  assert.throws(() => domain.apply(project, { ...log, effort: 0.25, effortDate: today }, { today, now }), {
    code: 'invalid-effort',
  });
  const lastWeek = domain.apply(project, { ...log, effort: 1, effortDate: '2026-11-22' }, { today, now });
  const thisWeek = domain.apply(lastWeek, { ...log, effort: 0.5, effortDate: '2026-11-23' }, { today, now });
  assert.match(thisWeek.history.at(-1).message, /0\.5 天（2026-11-23）/);
  assert.equal(metrics(thisWeek, 'platform').effort, 0.5);
  assert.equal(metrics(thisWeek, 'release').effort, 0);

  const complete = domain.apply(thisWeek, { type: 'status', id: 'T-SEC', status: 'done' }, { today, now });
  assert.deepEqual(metrics(complete, 'all').completion, { done: 5, total: 6 });
  assert.deepEqual(metrics(complete, 'platform').late, { done: 1, total: 2 });
});

test('保存有效依赖、改名和修改归属后，沿用稳定 ID 并重算归属进度', () => {
  const project = domain.createProject(today);
  const edge = { from: 'T-ROLL', to: 'T-LAUNCH' };
  const linked = domain.apply(project, { type: 'addDependency', ...edge }, { today, now });
  const moved = domain.apply(linked, {
    type: 'edit', id: 'T-NOTE', changes: { title: '发布说明终稿', milestoneId: 'M-SIGN' },
  }, { today, now });

  const { items } = domain.analyze(moved, today);
  assert.ok(moved.edges.some(({ from, to }) => from === edge.from && to === edge.to));
  assert.equal(items['T-NOTE'].node.title, '发布说明终稿');
  assert.deepEqual(items['M-RELEASE'].progress, { done: 2, total: 2 });
  assert.deepEqual(items['M-SIGN'].members, ['T-NOTE']);
  assert.deepEqual(items['M-SIGN'].progress, { done: 1, total: 1 });
  assert.deepEqual(items['M-SIGN'].blockers, ['T-LAUNCH']);
  assert.ok(moved.history.some(event => event.nodeId === 'T-LAUNCH' && event.type === 'dependency'));
  assert.ok(moved.history.some(event => event.nodeId === 'T-NOTE' && event.field === 'milestoneId'));
});

test('空归属里程碑可手动确认，之后迁入已完成任务也会回退', () => {
  let project = domain.createProject(today);
  const send = command => { project = domain.apply(project, command, { today, now }); };
  send({ type: 'status', id: 'T-SEC', status: 'done' });
  send({ type: 'confirm', id: 'M-RELEASE' });
  send({ type: 'status', id: 'T-LAUNCH', status: 'done' });
  send({ type: 'confirm', id: 'M-SIGN' });
  assert.equal(domain.analyze(project, today).items['M-SIGN'].status, 'confirmed');

  send({ type: 'edit', id: 'T-NOTE', changes: { milestoneId: 'M-SIGN' } });
  const { items } = domain.analyze(project, today);
  assert.equal(items['M-RELEASE'].status, 'confirmed');
  assert.equal(items['M-SIGN'].status, 'pending');
  assert.equal(items['M-SIGN'].canConfirm, true);
  assert.deepEqual(items['M-SIGN'].progress, { done: 1, total: 1 });
  assert.equal(project.history.at(-1).type, 'rollback');
});

test('当前日期冲突仅在前置晚于后续时标记，编辑不移动后续日期', () => {
  const project = domain.createProject(today);
  const event = { type: 'edit', id: 'T-SEC', changes: { due: '2026-11-27' } };
  const moved = domain.apply(project, event, { today, now });
  const { items, conflicts } = domain.analyze(moved, today);
  assert.deepEqual(conflicts, [{ from: 'T-SEC', to: 'M-RELEASE' }]);
  assert.equal(items['T-SEC'].node.originalDue, '2026-11-23');
  assert.equal(items['M-RELEASE'].node.due, '2026-11-26');
  assert.equal(items['M-RELEASE'].dateConflict, true);
  assert.match(moved.history.at(-1).message, /2026-11-24 → 2026-11-27/);

  const sameDay = domain.apply(moved, { ...event, changes: { due: '2026-11-26' } }, { today, now });
  assert.deepEqual(domain.analyze(sameDay, today).conflicts, []);
});

test('子任务汇总完成的父任务如仍有前置阻塞，则标记派生风险完成', () => {
  const project = domain.createProject(today);
  const parentBlocked = domain.apply(project, { type: 'addDependency', from: 'T-SEC', to: 'T-PACK' }, { today, now });
  const linked = domain.apply(parentBlocked, { type: 'addDependency', from: 'T-PACK', to: 'M-RELEASE' }, { today, now });
  const { items } = domain.analyze(linked, today);
  assert.equal(items['T-PACK'].status, 'done');
  assert.equal(items['T-PACK'].risk, true);
  assert.deepEqual(items['M-RELEASE'].riskSources, ['T-PACK']);
  assert.match(parentBlocked.history.at(-1).message, /风险完成（派生）/);
});
