(function () {
  'use strict';

  function dateKey(date = new Date()) {
    const year = String(date.getFullYear()).padStart(4, '0');
    const month = String(date.getMonth() + 1).padStart(2, '0');
    const day = String(date.getDate()).padStart(2, '0');
    return `${year}-${month}-${day}`;
  }

  function addDays(key, days) {
    const date = new Date(`${key}T00:00:00Z`);
    date.setUTCDate(date.getUTCDate() + days);
    return date.toISOString().slice(0, 10);
  }

  function createProject(today = dateKey()) {
    const plans = [
      { id: 'release', name: '发布计划' },
      { id: 'platform', name: '平台计划' },
    ];
    const task = (id, planId, title, owner, dueOffset, fields = {}) => {
      const due = dueOffset === null ? null : addDays(today, dueOffset);
      return {
        id, planId, title, owner, kind: 'task', status: 'todo', due, originalDue: due,
        parentId: null, milestoneId: null, followUp: null, completedOn: null,
        notes: '', archived: false, ...fields,
      };
    };
    const releaseMember = (id, title, owner, dueOffset, completedOffset) =>
      task(id, 'release', title, owner, dueOffset, {
        parentId: 'T-PACK', milestoneId: 'M-RELEASE', status: 'done',
        completedOn: addDays(today, completedOffset),
      });
    const milestone = (id, title, dueOffset) => task(id, 'release', title, '周岚', dueOffset, {
      kind: 'milestone', status: 'pending',
    });

    return {
      title: '产品发布', plans,
      nodes: [
        task('T-PACK', 'release', '发布准备', '陈晨', null),
        releaseMember('T-CHECK', '核对交付清单', '陈晨', -3, -4),
        releaseMember('T-ROLL', '验证回滚步骤', '李明', -2, -2),
        releaseMember('T-NOTE', '整理发布说明', '周岚', -1, -1),
        milestone('M-RELEASE', '发布验收', 1),
        task('T-LAUNCH', 'release', '上线准备', '李明', 2),
        milestone('M-SIGN', '客户签收', 4),
        task('T-MATERIAL', 'platform', '提交评审材料', '王宇', -3, {
          status: 'done', completedOn: addDays(today, -3),
        }),
        task('T-SEC', 'platform', '安全评审', '王宇', -1, {
          status: 'doing', originalDue: addDays(today, -2), followUp: addDays(today, -1),
        }),
      ],
      edges: [
        { from: 'T-MATERIAL', to: 'T-SEC' },
        { from: 'T-SEC', to: 'M-RELEASE' },
        { from: 'M-RELEASE', to: 'T-LAUNCH' },
        { from: 'T-LAUNCH', to: 'M-SIGN' },
      ],
      history: [], efforts: [],
    };
  }

  function complete(status) {
    return status === 'done' || status === 'confirmed';
  }

  function mapRelations(project) {
    const items = Object.create(null);
    const incoming = Object.create(null);
    for (const node of project.nodes) {
      items[node.id] = { node, children: [], members: [] };
      incoming[node.id] = [];
    }
    for (const { node } of Object.values(items)) {
      const parent = items[node.parentId];
      if (!node.archived && parent) parent.children.push(node.id);
    }
    for (const { node, children } of Object.values(items)) {
      const milestone = items[node.milestoneId];
      if (!node.archived && node.kind === 'task' && children.length === 0 && milestone) {
        milestone.members.push(node.id);
      }
    }
    const activeEdges = project.edges.filter(({ from, to }) => {
      return items[from] && items[to] && !items[from].node.archived && !items[to].node.archived;
    });
    for (const { from, to } of activeEdges) incoming[to].push(from);
    return { items, incoming, activeEdges };
  }

  function analyze(project, today = dateKey()) {
    const { items, incoming, activeEdges } = mapRelations(project);
    const conflicts = activeEdges.filter(({ from, to }) => {
      const before = items[from].node.due;
      const after = items[to].node.due;
      return before && after && before > after;
    });
    const conflicted = new Set(conflicts.flatMap(({ from, to }) => [from, to]));

    function evaluate(id) {
      const item = items[id];
      if (item.status) return item;
      const { node, children, members } = item;
      const progressNodes = node.kind === 'milestone' ? members : children;
      const completed = progressNodes.filter(other => complete(evaluate(other).status));
      const blockers = incoming[id].filter(other => !complete(evaluate(other).status));
      const progress = { done: completed.length, total: progressNodes.length };
      const canConfirm = node.kind === 'milestone' && !node.archived &&
        progress.done === progress.total && blockers.length === 0;

      let status = node.status;
      if (node.kind === 'milestone') {
        status = node.status === 'confirmed' && canConfirm ? 'confirmed' : 'pending';
      } else if (children.length) {
        if (progress.done === progress.total) status = 'done';
        else if (children.some(child => evaluate(child).status !== 'todo')) status = 'doing';
        else status = 'todo';
      }

      const risk = !node.archived && status === 'done' && blockers.length > 0 &&
        (children.length > 0 || node.riskAccepted === true);
      const riskSources = new Set();
      for (const other of [...incoming[id], ...progressNodes]) {
        const upstream = evaluate(other);
        if (upstream.risk) riskSources.add(other);
        for (const source of upstream.riskSources) riskSources.add(source);
      }
      Object.assign(item, {
        progress, blockers, status, canConfirm, risk, riskSources: [...riskSources],
        overdue: Boolean(!node.archived && node.due && node.due < today && !complete(status)),
        dateConflict: conflicted.has(id),
      });
      return item;
    }

    for (const id of Object.keys(items)) evaluate(id);
    return { items, conflicts };
  }

  function inScope(node, scope) {
    return !node.archived && (scope === 'all' || node.planId === scope || node.milestoneId === scope);
  }

  function followUps(project, { items }, scope = 'all', today = dateKey()) {
    const end = addDays(today, 6);
    const recorded = new Set(project.history.filter(event => event.type === 'follow-up')
      .map(event => `${event.nodeId}:${event.date}`));
    const rows = [];

    for (const { node, status } of Object.values(items)) {
      const { id, due, followUp } = node;
      if (!inScope(node, scope) || complete(status)) continue;
      const reasons = [];
      let date;
      if (due && due <= end) {
        reasons.push(due < today ? '截止逾期' : due === today ? '今日截止' : '即将截止');
        date = due;
      }
      if (followUp && followUp <= end && (followUp >= today || !recorded.has(`${id}:${followUp}`))) {
        reasons.push(followUp < today ? '漏跟进' : followUp === today ? '今日跟进' : '即将跟进');
        if (!date || followUp < date) date = followUp;
      }
      if (date) {
        const group = date < today ? '已逾期' : date === today ? '今日' : '即将到期';
        rows.push({ id, group, reasons, date });
      }
    }

    const deadline = id => items[id].node.due || '9999-99-99';
    return rows.sort((a, b) => a.date.localeCompare(b.date) ||
      deadline(a.id).localeCompare(deadline(b.id)) || a.id.localeCompare(b.id));
  }

  function metrics(project, { items }, scope = 'all', today = dateKey()) {
    const periodStart = addDays(today, -6);
    const weekday = new Date(`${today}T00:00:00Z`).getUTCDay();
    const weekStart = addDays(today, -((weekday + 6) % 7));
    const completion = { done: 0, total: 0 };
    const late = { done: 0, total: 0 };

    for (const { node, status, children } of Object.values(items)) {
      if (!inScope(node, scope) || node.kind !== 'task' || children.length) continue;
      completion.total++;
      if (status === 'done') completion.done++;
      const { due, completedOn } = node;
      if (due && due >= periodStart && due <= today) {
        late.total++;
        if (status === 'done' ? completedOn && completedOn > due : today > due) late.done++;
      }
    }

    let effort = 0;
    for (const { nodeId, date, days } of project.efforts ?? []) {
      const item = items[nodeId];
      if (item && inScope(item.node, scope) && date >= weekStart && date <= today) effort += days;
    }
    return { completion, late, effort, periodStart, periodEnd: today, weekStart };
  }

  const statusNames = { todo: '未开始', doing: '进行中', done: '已完成' };

  function invalid(code, message, details) {
    return Object.assign(new Error(message), { code }, details);
  }

  function activeItem(items, id) {
    const item = items[id];
    if (!item || item.node.archived) throw invalid('missing-node', '该节点不存在或已归档。');
    return item;
  }

  function validateCycle(project, from, to, relation) {
    const { items, incoming } = mapRelations(project);
    const outgoing = new Map(Object.keys(items).map(id => [id, []]));
    for (const [id, { children, members }] of Object.entries(items)) {
      for (const prior of [...incoming[id], ...children, ...members]) outgoing.get(prior).push(id);
    }

    const visited = new Set();
    function search(id) {
      if (id === from) return [id];
      if (visited.has(id)) return null;
      visited.add(id);
      for (const downstream of outgoing.get(id)) {
        const path = search(downstream);
        if (path) return [id, ...path];
      }
      return null;
    }

    const returnPath = search(to);
    if (returnPath) {
      const path = [from, ...returnPath];
      const names = path.map(id => items[id].node.title).join(' → ');
      throw invalid('cycle', `${relation}会形成循环：${names}。`, { path, from, to });
    }
  }

  function addDependency(project, items, { from, to }, record) {
    const prior = activeItem(items, from);
    const next = activeItem(items, to);
    if (from === to) throw invalid('self-loop', '节点不能依赖自身。', { path: [from, from] });
    if (project.edges.some(edge => edge.from === from && edge.to === to) ||
        next.children.includes(from) || next.members.includes(from)) {
      throw invalid('duplicate', '这两个节点已存在同向关系。');
    }
    project.edges = [...project.edges, { from, to }];
    validateCycle(project, from, to, '新增依赖');
    const message = `新增依赖：${prior.node.title} → ${next.node.title}`;
    record(from, 'dependency', message, { from, to });
    record(to, 'dependency', message, { from, to });
  }

  function optionalDate(value) {
    if (value === '' || value == null) return null;
    if (typeof value !== 'string' || !/^\d{4}-\d{2}-\d{2}$/.test(value) ||
        Number.isNaN(Date.parse(`${value}T00:00:00Z`)) || addDays(value, 0) !== value) {
      throw invalid('invalid-date', '请输入有效的日期。');
    }
    return value;
  }

  const editableFields = {
    title: '名称', owner: '跟进人', originalDue: '原定截止日', due: '当前截止日',
    followUp: '下次跟进日', notes: '备注', milestoneId: '所属里程碑',
  };

  function editNode(project, node, items, changes, record) {
    for (const [field, label] of Object.entries(editableFields)) {
      if (!Object.hasOwn(changes, field)) continue;
      let value = changes[field];
      if (field === 'title' || field === 'owner') value = String(value ?? '').trim();
      if (field === 'notes') value = String(value ?? '');
      if (field === 'originalDue' || field === 'due' || field === 'followUp') value = optionalDate(value);
      if (field === 'milestoneId') value ||= null;
      const previous = node[field];
      if (value === previous) continue;
      if (field === 'title' && !value) throw invalid('empty-title', '请输入节点名称。');
      node[field] = value;

      let fromLabel = previous;
      let toLabel = value;
      if (field === 'milestoneId') {
        if (node.kind !== 'task' || items[node.id].children.length) {
          throw invalid('not-leaf', '只有叶子任务可以修改里程碑归属。');
        }
        fromLabel = items[previous]?.node.title;
        if (value !== null) {
          const target = activeItem(items, value).node;
          if (target.kind !== 'milestone') throw invalid('not-milestone', '请选择有效的所属里程碑。');
          if (project.edges.some(edge => edge.from === node.id && edge.to === value)) {
            throw invalid('duplicate', '任务与里程碑之间已存在同向依赖。');
          }
          validateCycle(project, node.id, value, '修改里程碑归属');
          toLabel = target.title;
        }
      }
      record(node.id, 'edit', `${label}：${fromLabel || '—'} → ${toLabel || '—'}`, {
        field, from: previous, to: value,
      });
    }

    if (node.milestoneId && node.milestoneId !== items[node.id].node.milestoneId) {
      const target = project.nodes.find(candidate => candidate.id === node.milestoneId);
      if (target.status === 'confirmed') {
        target.status = 'pending';
        record(target.id, 'rollback', `新增归属任务「${node.title}」，里程碑退回待确认。`);
      }
    }
  }

  function setStatus(node, item, command, today, record) {
    if (node.kind !== 'task' || item.children.length) {
      throw invalid('derived-status', '只有叶子任务可以手动修改执行状态。');
    }
    const { status } = command;
    if (!Object.hasOwn(statusNames, status)) throw invalid('invalid-status', '请选择有效的任务状态。');
    if (node.status === status) return;
    if (status === 'done' && item.blockers.length && command.force !== true) {
      throw invalid('blocked', '任务仍有未完成的前置，请先确认是否风险完成。', { blockers: item.blockers });
    }

    const previous = node.status;
    node.status = status;
    node.completedOn = status === 'done' ? today : null;
    node.riskAccepted = status === 'done' && item.blockers.length > 0;
    record(node.id, 'status', `状态：${statusNames[previous]} → ${statusNames[status]}`, {
      field: 'status', from: previous, to: status,
    });
  }

  function confirmMilestone(node, item, record) {
    if (node.kind !== 'milestone') throw invalid('not-milestone', '请选择要确认的里程碑。');
    if (item.status === 'confirmed') return;
    if (!item.canConfirm) {
      throw invalid('milestone-blocked', '归属任务和直接前置全部完成后才能确认里程碑。', {
        blockers: item.blockers,
      });
    }
    node.status = 'confirmed';
    record(node.id, 'confirm', '已手动确认里程碑。');
  }

  function recordFollowUp(project, node, command, today, record) {
    const result = String(command.result ?? '').trim();
    if (!result) throw invalid('empty-follow-up', '请输入本次跟进结果。');
    const nextDate = optionalDate(command.nextDate);
    const effortDate = optionalDate(command.effortDate);
    const effort = command.effort ?? 0;
    if (!Number.isFinite(effort) || effort < 0 || !Number.isInteger(effort * 2) ||
        Boolean(effortDate) !== (effort > 0)) {
      throw invalid('invalid-effort', '请同时填写实际发生日和投入天数，投入以 0.5 天为单位。');
    }

    record(node.id, 'follow-up', `跟进结果：${result}`, { date: today, result });
    if (node.followUp !== nextDate) {
      const previous = node.followUp;
      node.followUp = nextDate;
      record(node.id, 'edit', `下次跟进日：${previous || '—'} → ${nextDate || '暂不安排'}`, {
        field: 'followUp', from: previous, to: nextDate,
      });
    }
    if (effort > 0) {
      project.efforts = [...(project.efforts ?? []), { nodeId: node.id, date: effortDate, days: effort }];
      record(node.id, 'effort', `投入 ${effort} 天（${effortDate}）`, { date: effortDate, days: effort });
    }
  }

  function apply(project, command, { today = dateKey(), now = new Date() } = {}) {
    const before = analyze(project, today).items;
    if (command.type !== 'addDependency') activeItem(before, command.id);
    const next = { ...project, nodes: project.nodes.map(node => ({ ...node })), history: [...project.history] };
    const node = next.nodes.find(candidate => candidate.id === command.id);
    const at = new Date(now).toISOString();
    const record = (nodeId, type, message, fields) => next.history.push({ nodeId, type, message, at, ...fields });

    switch (command.type) {
      case 'status': setStatus(node, before[node.id], command, today, record); break;
      case 'confirm': confirmMilestone(node, before[node.id], record); break;
      case 'edit': editNode(next, node, before, command.changes, record); break;
      case 'addDependency': addDependency(next, before, command, record); break;
      case 'followUp': recordFollowUp(next, node, command, today, record); break;
      default: throw invalid('invalid-command', '此操作不受支持。');
    }
    if (next.history.length === project.history.length) return project;

    const after = analyze(next, today).items;
    for (const { node: milestone, status } of Object.values(after)) {
      if (milestone.kind === 'milestone' && milestone.status === 'confirmed' && status === 'pending') {
        milestone.status = 'pending';
        record(milestone.id, 'rollback', '里程碑退回待确认，需在前置和归属任务完成后重新确认。');
      }
    }
    for (const item of Object.values(after)) {
      const { node: changed, risk, children, blockers } = item;
      if (risk && !before[changed.id].risk) {
        const label = children.length ? '风险完成（派生）' : '风险完成';
        const names = blockers.map(id => after[id].node.title).join('、');
        record(changed.id, 'risk-complete', `${label}，未完成前置：${names}。`, { blockers });
      } else if (!risk && before[changed.id].risk) {
        changed.riskAccepted = false;
        const message = item.status === 'done' ? '前置已满足，风险完成标记已解除。' : '任务已重开，风险完成标记已解除。';
        record(changed.id, 'risk-cleared', message);
      }
    }
    return next;
  }

  const domain = { createProject, dateKey, addDays, analyze, apply, followUps, metrics };
  if (typeof module !== 'undefined' && module.exports) module.exports = domain;
  else globalThis.PMDomain = domain;
})();
