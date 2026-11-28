(function () {
  "use strict";

  const domain = window.PMDomain;
  const graph = window.PMGraph;
  const elements = Object.fromEntries(Array.from(document.querySelectorAll("[id]"), (element) => [element.id, element]));
  const byId = (id) => elements[id];
  const storageKey = "pm-visual-trial-v1";
  const statusLabels = {
    todo: "未开始",
    doing: "进行中",
    done: "已完成",
    pending: "待确认",
    confirmed: "已确认",
  };

  if (!domain || !graph) {
    byId("save-status").hidden = false;
    byId("save-status").textContent = "工作区载入失败。请从完整的原型目录打开 index.html。";
    return;
  }

  const saved = readTrial();
  let today = domain.dateKey();
  let project = saved?.project || domain.createProject(today);
  let analysis = domain.analyze(project, today);
  let scope = saved?.scope || project.plans[0].id;
  let graphViews = saved?.graphViews || {};
  let timelineViews = saved?.timelineViews || {};
  let viewName = "graph";
  let viewController = null;
  let selectedId = scope === "release" ? "M-RELEASE" : null;
  let highlightId = null;
  let plansCollapsed = window.innerWidth <= 1120;
  let floatingPosition = null;
  let followDrag = null;

  function make(tag, className, label) {
    const element = document.createElement(tag);
    if (className) element.className = className;
    if (label != null) element.textContent = label;
    return element;
  }

  function button(label, handler, className = "button-secondary") {
    const element = make("button", className, label);
    element.type = "button";
    element.addEventListener("click", handler);
    return element;
  }

  function readTrial() {
    try {
      const raw = window.localStorage.getItem(storageKey);
      if (!raw) return null;
      const savedTrial = JSON.parse(raw);
      const savedProject = savedTrial?.project;
      if (
        !Array.isArray(savedProject?.plans) || !Array.isArray(savedProject.nodes) ||
        !Array.isArray(savedProject.edges) || !Array.isArray(savedProject.history) ||
        (savedTrial.scope !== "all" && !savedProject.plans.some((plan) => plan.id === savedTrial.scope))
      ) {
        throw new Error("Invalid saved project");
      }
      domain.analyze(savedProject);
      return savedTrial;
    } catch {
      showSaveStatus("无法恢复上次试用记录，已载入示例。");
      return null;
    }
  }

  function showSaveStatus(message) {
    const status = byId("save-status");
    if (status.textContent !== message) status.textContent = message;
    status.hidden = !message;
  }

  function saveTrial() {
    try {
      window.localStorage.setItem(storageKey, JSON.stringify({ project, scope, graphViews, timelineViews }));
      showSaveStatus("");
    } catch {
      showSaveStatus("当前更改尚未保存成功，仍保留在本次会话中。");
    }
  }

  function planName(id) {
    return project.plans.find((plan) => plan.id === id)?.name || "";
  }

  function scopeName(id = scope) {
    return id === "all" ? "总图" : planName(id);
  }

  function buildPlanNavigation() {
    const options = [...project.plans, { id: "all", name: "总图" }];
    const navigation = byId("plan-buttons");
    navigation.replaceChildren(...options.map((plan) => {
      const link = button(plan.name, () => switchScope(plan.id), "plan-button");
      link.dataset.scope = plan.id;
      return link;
    }));
  }

  function updateWorkspaceControls() {
    const currentTitle = scopeName();
    byId("project-title").textContent = project.title;
    byId("scope-label").textContent = currentTitle;
    byId("view-title").textContent = { graph: currentTitle, list: "任务清单", timeline: "时间轴" }[viewName];
    byId("add-dependency").hidden = viewName !== "graph";
    for (const tab of document.querySelectorAll("[data-view]")) {
      tab.setAttribute("aria-pressed", String(tab.dataset.view === viewName));
    }
    for (const plan of byId("plan-buttons").children) {
      plan.setAttribute("aria-pressed", String(plan.dataset.scope === scope));
    }
    byId("app").classList.toggle("plans-collapsed", plansCollapsed);
    const toggle = byId("toggle-plans");
    const toggleLabel = plansCollapsed ? "展开项目计划" : "折叠项目计划";
    toggle.textContent = plansCollapsed ? "›" : "‹";
    toggle.setAttribute("aria-expanded", String(!plansCollapsed));
    toggle.setAttribute("aria-label", toggleLabel);
    toggle.title = toggleLabel;
    byId("plan-buttons").hidden = plansCollapsed;
  }

  function renderView() {
    viewController?.dispose();
    viewController = null;
    const content = byId("view-content");
    content.replaceChildren();
    content.dataset.currentView = viewName;
    if (viewName === "list") {
      renderTaskList(content);
      return;
    }
    const activeScope = scope;
    const viewStore = viewName === "graph" ? graphViews : timelineViews;
    const options = {
      project,
      analysis,
      scope: activeScope,
      selectedId,
      highlightId,
      view: viewStore[activeScope] || {},
      onSelect: selectNode,
      onViewChange(nextView) {
        viewStore[activeScope] = nextView;
        saveTrial();
      },
      onAddDependency: openDependencyDialog,
    };
    viewController = viewName === "graph" ? graph.mountGraph(content, options) : graph.mountTimeline(content, options);
  }

  function switchView(next) {
    if (viewName === next) return;
    viewName = next;
    updateWorkspaceControls();
    renderView();
    renderDetail();
  }

  function switchScope(next) {
    if (scope === next) {
      switchView("graph");
      return;
    }
    scope = next;
    viewName = "graph";
    highlightId = null;
    if (selectedId && !graph.canShowNode(project, scope, selectedId)) selectedId = null;
    updateWorkspaceControls();
    renderView();
    renderFollow();
    renderDetail(true);
    saveTrial();
  }

  function selectNode(id) {
    if (id && !analysis.items[id]) return;
    if (id === selectedId) return;
    selectedId = id;
    viewController?.setSelection(id);
    if (viewName === "list") {
      for (const row of byId("view-content").querySelectorAll("[data-node-id]")) {
        row.classList.toggle("is-selected", row.dataset.nodeId === id);
        row.querySelector("button").setAttribute("aria-pressed", String(row.dataset.nodeId === id));
      }
    }
    updateFollowSelection();
    renderDetail(true);
  }

  function locateNode(id, source = false) {
    const item = analysis.items[id];
    if (!item) return;
    const targetScope = source || !graph.canShowNode(project, scope, id) ? item.node.planId : scope;
    if (targetScope !== scope) switchScope(targetScope);
    if (viewName !== "graph") switchView("graph");
    selectNode(id);
    highlightId = id;
    viewController?.focus(id);
  }

  function statusBadges(item) {
    const { status, blockers, risk, riskSources, overdue, dateConflict, children } = item;
    const badges = [make("span", `badge badge-${status}`, statusLabels[status])];
    if (blockers.length && !risk) badges.push(make("span", "badge badge-waiting", "等待"));
    if (status === "todo" && !children.length && !blockers.length) badges.push(make("span", "badge badge-ready", "可开始"));
    if (overdue) badges.push(make("span", "badge badge-overdue", "已逾期"));
    if (dateConflict) badges.push(make("span", "badge badge-conflict", "日期冲突"));
    if (risk) badges.push(make("span", "badge badge-risk", children.length ? "风险完成（派生）" : "风险完成"));
    if (riskSources.length) badges.push(make("span", "badge badge-risk", "有风险来源"));
    return badges;
  }

  function renderTaskList(container) {
    const wrapper = make("div", "task-list");
    const table = make("table", "task-table");
    const header = table.createTHead().insertRow();
    ["名称", "状态", "跟进人", "原定截止日", "当前截止日", "操作"].forEach((label) => {
      const cell = make("th", "", label);
      cell.scope = "col";
      header.append(cell);
    });
    const body = table.createTBody();
    for (const node of project.nodes) {
      if (node.archived || (scope !== "all" && node.planId !== scope)) continue;
      const row = body.insertRow();
      row.dataset.nodeId = node.id;
      row.classList.toggle("is-selected", selectedId === node.id);
      const name = row.insertCell();
      const nameButton = button(node.title, () => selectNode(node.id), "button-quiet item-title");
      nameButton.setAttribute("aria-pressed", String(selectedId === node.id));
      name.append(nameButton);
      if (scope === "all") name.append(make("span", "meta", planName(node.planId)));
      const statusCell = row.insertCell();
      statusCell.append(...statusBadges(analysis.items[node.id]));
      [node.owner, node.originalDue, node.due].forEach((value) => {
        row.insertCell().textContent = value || "—";
      });
      const edit = button("编辑", () => {
        selectNode(node.id);
        openEditDialog(node.id);
      }, "button-quiet");
      edit.setAttribute("aria-label", `编辑${node.title}`);
      row.insertCell().append(edit);
      row.addEventListener("click", (event) => {
        if (!event.target.closest("button")) selectNode(node.id);
      });
    }
    wrapper.append(table);
    container.append(wrapper);
  }

  function renderFollow() {
    const list = byId("follow-list");
    const scroll = list.scrollTop;
    const entries = domain.followUps(project, analysis, scope, today);
    list.replaceChildren();
    if (!entries.length) list.append(make("p", "empty-state", "当前范围没有近期跟进事项"));
    for (const group of ["已逾期", "今日", "即将到期"]) {
      const matching = entries.filter((entry) => entry.group === group);
      if (!matching.length) continue;
      const section = make("section", "follow-group");
      section.dataset.group = group;
      const heading = make("h3", "follow-group-heading", group);
      heading.append(make("span", "follow-group-count", matching.length));
      section.append(heading);
      for (const entry of matching) section.append(followRow(entry));
      list.append(section);
    }
    updateFollowSelection();
    list.scrollTop = scroll;
  }

  function followRow(entry) {
    const { node } = analysis.items[entry.id];
    const row = make("div", "follow-item");
    row.dataset.followId = node.id;
    row.dataset.group = entry.group;
    const summary = button("", () => selectNode(node.id), "follow-summary");
    summary.append(make("span", "item-title", node.title));
    const metadata = [node.owner, scope === "all" && planName(node.planId), entry.date].filter(Boolean);
    if (metadata.length) summary.append(make("span", "meta", metadata.join(" · ")));
    const reasons = make("span", "follow-reasons");
    reasons.append(...entry.reasons.map((reason) => make("span", "badge", reason)));
    summary.append(reasons);
    const record = button("记录跟进", () => {
      selectNode(node.id);
      openFollowDialog(node.id);
    }, "button-quiet follow-record");
    record.setAttribute("aria-label", `记录${node.title}的跟进`);
    row.append(summary, record);
    return row;
  }

  function updateFollowSelection() {
    for (const row of byId("follow-list").querySelectorAll("[data-follow-id]")) {
      row.classList.toggle("is-selected", row.dataset.followId === selectedId);
      row.querySelector("button").setAttribute("aria-pressed", String(row.dataset.followId === selectedId));
    }
  }

  function detailSection(title, ...contents) {
    const section = make("section", "detail-section");
    section.append(make("h4", "detail-section-title", title), ...contents);
    return section;
  }

  function detailsGrid(entries) {
    const grid = make("dl", "detail-grid");
    for (const [label, value] of entries) {
      const term = make("div", "detail-term");
      term.append(make("dt", "", label), make("dd", "", value || "—"));
      grid.append(term);
    }
    return grid;
  }

  function relatedNodes(ids, emptyText, interactive = true) {
    if (!ids.length) return make("p", "meta", emptyText);
    const list = make("ul", "related-list");
    for (const id of ids) {
      const item = analysis.items[id];
      if (!item) continue;
      const entry = make("li", "related-item");
      const link = interactive ? button(item.node.title, () => {
        selectNode(id);
        byId("detail-content").querySelector(".detail-name")?.focus();
      }, "button-quiet related-link") : make("span", "", item.node.title);
      if (interactive) link.dataset.relatedId = id;
      entry.append(link, make("span", "meta", item.node.owner || "未分配跟进人"));
      list.append(entry);
    }
    return list;
  }

  function renderDetail(resetScroll = false) {
    const item = analysis.items[selectedId];
    const panel = byId("detail-panel");
    byId("right-pane").classList.toggle("has-selection", Boolean(item));
    panel.hidden = !item;
    const content = byId("detail-content");
    const scroll = resetScroll ? 0 : content.scrollTop;
    content.replaceChildren();
    if (!item) return;

    const { node } = item;
    const heading = make("div", "detail-identity");
    const type = node.kind === "milestone" ? "里程碑" : item.children.length ? "父任务" : "任务";
    const identification = make("p", "meta detail-category", `${planName(node.planId)} · ${type}`);
    const name = make("h3", "detail-name", node.title);
    name.dataset.detailId = node.id;
    name.tabIndex = -1;
    const badges = make("div", "detail-badges");
    badges.append(...statusBadges(item));
    heading.append(identification, name, badges);
    content.append(heading);

    const links = make("div", "detail-actions");
    links.append(button("在图中定位", () => locateNode(node.id)));
    if (scope !== "all" && node.planId !== scope && graph.canShowNode(project, scope, node.id)) {
      links.append(button("前往所属计划", () => locateNode(node.id, true)));
    }
    if (viewName !== "timeline") {
      links.append(button("编辑", () => openEditDialog(node.id)));
      links.append(button("记录跟进", () => openFollowDialog(node.id)));
    }
    content.append(links);

    if (node.kind === "milestone") {
      const milestone = make("div", "milestone-progress");
      const progressText = item.progress.total ? `${item.progress.done}/${item.progress.total}` : "暂无归属任务";
      const progressValue = make("strong", "progress-value", progressText);
      milestone.append(make("span", "meta", "里程碑归属进度"), progressValue);
      milestone.append(button("查看完成比例", () => openMetrics(node.id), "button-quiet"));
      if (viewName !== "timeline" && item.status !== "confirmed") {
        const confirm = button("确认里程碑", () => applyAction({ type: "confirm", id: node.id }), "button-primary");
        confirm.disabled = !item.canConfirm;
        milestone.append(confirm);
      }
      content.append(milestone);
    } else if (item.children.length) {
      content.append(make("p", "meta", `子任务已完成 ${item.progress.done}/${item.progress.total}`));
    } else if (viewName !== "timeline") {
      const states = make("div", "detail-actions status-actions");
      const names = {
        todo: item.status === "done" ? "重开任务" : "标为未开始",
        doing: item.status === "todo" ? "开始任务" : "标为进行中",
        done: "完成任务",
      };
      for (const [status, label] of Object.entries(names)) {
        if (status === item.status) continue;
        states.append(button(label, () => setStatus(node.id, status), status === "done" ? "button-primary" : "button-secondary"));
      }
      content.append(states);
    }

    if (item.blockers.length || node.kind === "milestone") {
      content.append(detailSection("阻塞者", relatedNodes(item.blockers, "没有未完成的阻塞者")));
    }
    if (node.kind === "milestone" && item.progress.done < item.progress.total) {
      const unfinished = item.members.filter((id) => analysis.items[id].status !== "done");
      content.append(detailSection("未完成的归属任务", relatedNodes(unfinished)));
    }
    if (item.riskSources.length) content.append(detailSection("风险来源", relatedNodes(item.riskSources)));

    const facts = [
      ["跟进人", node.owner],
      ["下次跟进日", node.followUp],
      ["原定截止日", node.originalDue],
      ["当前截止日", node.due],
    ];
    if (node.milestoneId) facts.push(["所属里程碑", analysis.items[node.milestoneId]?.node.title]);
    content.append(detailSection("任务信息", detailsGrid(facts)));
    if (node.notes) content.append(detailSection("备注", make("p", "node-notes", node.notes)));

    const incoming = project.edges.filter((edge) => edge.to === node.id).map((edge) => edge.from);
    const outgoing = project.edges.filter((edge) => edge.from === node.id).map((edge) => edge.to);
    if (incoming.length || outgoing.length) {
      const directions = [];
      if (incoming.length) directions.push(make("p", "meta", "前置"), relatedNodes(incoming));
      if (outgoing.length) directions.push(make("p", "meta", "后续"), relatedNodes(outgoing));
      content.append(detailSection("显式依赖", ...directions));
    }
    content.append(detailSection("历史", historyList(node.id)));
    content.scrollTop = scroll;
  }

  function historyList(id) {
    const records = project.history.filter((record) => record.nodeId === id)
      .reverse().sort((first, second) => String(second.at).localeCompare(String(first.at)));
    if (!records.length) return make("p", "meta", "暂无历史记录");
    const list = make("ol", "history-list");
    for (const record of records) {
      const entry = make("li", "history-item");
      const timestamp = make("time", "meta");
      const date = new Date(record.at);
      if (!Number.isNaN(date.getTime())) {
        timestamp.dateTime = record.at;
        timestamp.textContent = date.toLocaleString("zh-CN");
      }
      entry.append(make("p", "history-message", record.message), timestamp);
      list.append(entry);
    }
    return list;
  }

  function applyAction(command, formError = null) {
    today = domain.dateKey();
    let updated;
    try {
      updated = domain.apply(project, command, { today });
    } catch (error) {
      if (formError) {
        formError.textContent = error.message;
        formError.hidden = false;
        formError.focus();
      } else if (command.type === "status" && command.status === "done" && error.code === "blocked") {
        openRiskDialog(command.id, error.blockers || analysis.items[command.id].blockers);
      } else {
        showDialog("无法保存改动", make("p", "", error.message));
      }
      return;
    }
    const dialog = byId("dialog");
    if (dialog.open) dialog.close();
    project = updated;
    analysis = domain.analyze(project, today);
    saveTrial();
    renderView();
    renderFollow();
    renderDetail();
  }

  function setStatus(id, status) {
    applyAction({ type: "status", id, status });
  }

  function showDialog(title, body) {
    byId("dialog-title").textContent = title;
    byId("dialog-body").replaceChildren(body);
    const dialog = byId("dialog");
    if (!dialog.open) dialog.showModal();
  }

  function dialogForm(label, fields, submit) {
    const form = make("form", "workspace-form");
    const error = make("p", "form-error");
    error.id = "form-error";
    error.setAttribute("role", "alert");
    error.tabIndex = -1;
    error.hidden = true;
    const footer = make("div", "dialog-actions");
    const commit = make("button", "button-primary", label);
    commit.type = "submit";
    footer.append(button("取消", () => byId("dialog").close()), commit);
    form.append(fields, error, footer);
    form.addEventListener("submit", (event) => {
      event.preventDefault();
      error.hidden = true;
      submit(new FormData(form), error);
    });
    return form;
  }

  function formField(name, label, type, value) {
    const field = make("label", "form-field");
    const control = make(type === "textarea" || type === "select" ? type : "input");
    control.name = name;
    control.id = `field-${name}`;
    if (control.tagName === "INPUT") control.type = type;
    if (value != null) control.value = value;
    field.append(make("span", "form-label", label), control);
    return field;
  }

  function formRow(...children) {
    const row = make("div", "form-row");
    row.append(...children);
    return row;
  }

  function selectOption(value, label) {
    const option = make("option", "", label);
    option.value = value;
    return option;
  }

  function openEditDialog(id) {
    const item = analysis.items[id];
    const { node } = item;
    const fields = make("div", "form-fields");
    const title = formField("title", "名称", "text", node.title);
    title.lastElementChild.required = true;
    title.lastElementChild.autofocus = true;
    fields.append(title, formField("owner", "跟进人", "text", node.owner));
    fields.append(formRow(
      formField("originalDue", "原定截止日", "date", node.originalDue),
      formField("due", "当前截止日", "date", node.due),
    ));
    fields.append(formField("followUp", "下次跟进日", "date", node.followUp));
    if (node.kind === "task" && !item.children.length) {
      const membership = formField("milestoneId", "所属里程碑", "select");
      const select = membership.lastElementChild;
      select.append(selectOption("", "无归属"));
      for (const milestone of project.nodes) {
        if (milestone.kind === "milestone" && !milestone.archived) {
          select.append(selectOption(milestone.id, `${milestone.title} · ${planName(milestone.planId)}`));
        }
      }
      select.value = node.milestoneId || "";
      fields.append(membership);
    }
    fields.append(formField("notes", "备注", "textarea", node.notes));
    showDialog("编辑节点", dialogForm("保存修改", fields, (data, error) => {
      const changes = Object.fromEntries(data);
      for (const name of ["originalDue", "due", "followUp", "milestoneId"]) {
        if (changes[name] === "") changes[name] = null;
      }
      applyAction({ type: "edit", id, changes }, error);
    }));
  }

  function openDependencyDialog() {
    const fields = make("div", "form-fields");
    const from = formField("from", "前置节点", "select");
    const to = formField("to", "后续节点", "select");
    for (const field of [from, to]) {
      const select = field.lastElementChild;
      select.required = true;
      select.append(selectOption("", "选择节点"));
      for (const node of project.nodes) {
        if (!node.archived) select.append(selectOption(node.id, `${node.title} · ${planName(node.planId)}`));
      }
    }
    const preview = make("p", "dependency-preview");
    preview.setAttribute("aria-live", "polite");
    function updatePreview() {
      const first = analysis.items[from.lastElementChild.value]?.node.title || "前置节点";
      const second = analysis.items[to.lastElementChild.value]?.node.title || "后续节点";
      preview.textContent = `${first} → ${second}`;
    }
    from.addEventListener("change", updatePreview);
    to.addEventListener("change", updatePreview);
    updatePreview();
    fields.append(from, to, preview);
    showDialog("新增依赖", dialogForm("添加依赖", fields, (data, error) => {
      applyAction({ type: "addDependency", from: data.get("from"), to: data.get("to") }, error);
    }));
  }

  function openFollowDialog(id) {
    const fields = make("div", "form-fields");
    const node = analysis.items[id].node;
    const result = formField("result", "本次跟进结果", "textarea");
    result.lastElementChild.required = true;
    result.lastElementChild.autofocus = true;
    const nextDate = formField("nextDate", "下次跟进日", "date", node.followUp);
    const postpone = formField("unscheduled", "暂不安排", "checkbox");
    postpone.classList.add("checkbox-field");
    const nextDateInput = nextDate.lastElementChild;
    const postponeInput = postpone.lastElementChild;
    nextDateInput.required = true;
    postponeInput.addEventListener("change", () => {
      nextDateInput.disabled = postponeInput.checked;
      nextDateInput.required = !postponeInput.checked;
    });
    const effortDate = formField("effortDate", "投入实际发生日", "date");
    const effort = formField("effort", "投入天数", "number");
    const effortInput = effort.lastElementChild;
    effortInput.min = "0.5";
    effortInput.step = "0.5";
    effortInput.placeholder = "例如 0.5";
    effortInput.addEventListener("input", () => {
      effortDate.lastElementChild.required = effortInput.value !== "";
    });
    fields.append(make("p", "meta", node.title), result, nextDate, postpone, formRow(effortDate, effort));
    showDialog("记录跟进", dialogForm("保存跟进", fields, (data, error) => {
      applyAction({
        type: "followUp",
        id,
        result: data.get("result"),
        nextDate: data.get("nextDate") || null,
        effortDate: data.get("effortDate") || null,
        effort: Number(data.get("effort")),
      }, error);
    }));
  }

  function openRiskDialog(id, blockers) {
    const fields = make("div", "form-fields");
    fields.append(
      make("p", "", `${analysis.items[id].node.title}仍在等待以下阻塞者。确认后，下游可继续，并会显示该任务为风险来源。`),
      relatedNodes(blockers, "", false),
    );
    showDialog("确认风险完成", dialogForm("确认风险完成", fields, (_data, error) => {
      applyAction({ type: "status", id, status: "done", force: true }, error);
    }));
  }

  function metricCard(label, value, description) {
    const card = make("section", "metric-card");
    card.append(make("h3", "", label), make("strong", "metric-value", value), make("p", "meta", description));
    return card;
  }

  function metricRatio({ done, total }) {
    return total ? `${done}/${total}` : "—（无样本）";
  }

  function openMetrics(milestoneId = null) {
    const observedToday = domain.dateKey();
    const metrics = domain.metrics(project, analysis, milestoneId || scope, observedToday);
    const title = milestoneId ? analysis.items[milestoneId].node.title : scope === "all" ? project.title : scopeName();
    const body = make("div", "metrics-content");
    const cards = make("div", "metric-grid");
    cards.append(metricCard("任务完成比例", metricRatio(metrics.completion),
      `已完成 ${metrics.completion.done} 项 · 样本 ${metrics.completion.total} 项`));
    if (!milestoneId) {
      cards.append(
        metricCard("延期率", metricRatio(metrics.late), `${metrics.periodStart} 至 ${metrics.periodEnd} · 当前截止日`),
        metricCard("本周投入", `${metrics.effort} 天`, `${metrics.weekStart} 起 · 按实际发生日`),
      );
    }
    body.append(make("p", "meta metrics-scope", `${title} · ${observedToday}`), cards);
    showDialog(milestoneId ? "里程碑完成比例" : "当前指标", body);
  }

  function openResetDialog() {
    const description = make("p", "", "重置将清除任务修改、跟进与投入记录，以及各画布的试用布局。");
    showDialog("重置示例", dialogForm("确认重置", description, () => {
      byId("dialog").close();
      today = domain.dateKey();
      project = domain.createProject(today);
      analysis = domain.analyze(project, today);
      scope = project.plans[0].id;
      graphViews = {};
      timelineViews = {};
      viewName = "graph";
      selectedId = "M-RELEASE";
      highlightId = null;
      dockFollow();
      byId("follow-list").scrollTop = 0;
      buildPlanNavigation();
      updateWorkspaceControls();
      renderView();
      renderFollow();
      renderDetail(true);
      locateNode(selectedId);
      saveTrial();
    }));
  }

  function setFloatingPosition(left, top) {
    const margin = 8;
    const panel = byId("follow-panel");
    const { width, height } = panel.getBoundingClientRect();
    floatingPosition = {
      left: Math.max(margin, Math.min(left, window.innerWidth - width - margin)),
      top: Math.max(margin, Math.min(top, window.innerHeight - height - margin)),
    };
    panel.style.left = `${floatingPosition.left}px`;
    panel.style.top = `${floatingPosition.top}px`;
  }

  function detachFollow(left, top) {
    const panel = byId("follow-panel");
    const scroll = byId("follow-list").scrollTop;
    panel.classList.add("floating");
    byId("floating-layer").append(panel);
    byId("right-pane").classList.add("follow-detached");
    byId("detach-follow").hidden = true;
    byId("dock-follow").hidden = false;
    setFloatingPosition(left, top);
    byId("follow-list").scrollTop = scroll;
  }

  function dockFollow() {
    if (!floatingPosition) return;
    const panel = byId("follow-panel");
    const scroll = byId("follow-list").scrollTop;
    panel.classList.remove("floating");
    panel.style.removeProperty("left");
    panel.style.removeProperty("top");
    byId("right-pane").prepend(panel);
    byId("right-pane").classList.remove("follow-detached", "dock-target");
    byId("dock-hint").hidden = true;
    byId("detach-follow").hidden = false;
    byId("dock-follow").hidden = true;
    floatingPosition = null;
    byId("follow-list").scrollTop = scroll;
  }

  function startFollowDrag(event) {
    if (!event.isPrimary || event.button !== 0 || event.target.closest("button")) return;
    const bounds = byId("follow-panel").getBoundingClientRect();
    followDrag = {
      pointerId: event.pointerId,
      startX: event.clientX,
      startY: event.clientY,
      offsetX: event.clientX - bounds.left,
      offsetY: event.clientY - bounds.top,
      moving: false,
    };
    byId("app").setPointerCapture(event.pointerId);
  }

  function pointerOverDock(event) {
    const bounds = byId("right-pane").getBoundingClientRect();
    return event.clientX >= bounds.left && event.clientX <= bounds.right &&
      event.clientY >= bounds.top && event.clientY <= bounds.bottom;
  }

  function moveFollowDrag(event) {
    if (followDrag?.pointerId !== event.pointerId) return;
    if (!followDrag.moving && Math.hypot(event.clientX - followDrag.startX, event.clientY - followDrag.startY) < 6) return;
    const left = event.clientX - followDrag.offsetX;
    const top = event.clientY - followDrag.offsetY;
    if (!floatingPosition) detachFollow(left, top);
    else setFloatingPosition(left, top);
    followDrag.moving = true;
    byId("follow-panel").classList.add("is-dragging");
    byId("dock-hint").hidden = false;
    byId("right-pane").classList.toggle("dock-target", pointerOverDock(event));
  }

  function endFollowDrag(event) {
    if (followDrag?.pointerId !== event.pointerId) return;
    if (event.type === "pointerup" && followDrag.moving && pointerOverDock(event)) dockFollow();
    followDrag = null;
    byId("follow-panel").classList.remove("is-dragging");
    byId("right-pane").classList.remove("dock-target");
    byId("dock-hint").hidden = true;
  }

  for (const tab of document.querySelectorAll("[data-view]")) {
    tab.addEventListener("click", () => switchView(tab.dataset.view));
  }
  byId("toggle-plans").addEventListener("click", () => {
    plansCollapsed = !plansCollapsed;
    updateWorkspaceControls();
  });
  byId("show-metrics").addEventListener("click", () => openMetrics());
  byId("reset-project").addEventListener("click", openResetDialog);
  byId("add-dependency").addEventListener("click", openDependencyDialog);
  byId("clear-selection").addEventListener("click", () => selectNode(null));
  byId("close-dialog").addEventListener("click", () => byId("dialog").close());
  byId("detach-follow").addEventListener("click", () => {
    const bounds = byId("follow-panel").getBoundingClientRect();
    detachFollow(bounds.left - 80, bounds.top + 44);
    byId("dock-follow").focus();
  });
  byId("dock-follow").addEventListener("click", () => {
    dockFollow();
    byId("detach-follow").focus();
  });
  byId("follow-heading").addEventListener("pointerdown", startFollowDrag);
  byId("app").addEventListener("pointermove", moveFollowDrag);
  byId("app").addEventListener("pointerup", endFollowDrag);
  byId("app").addEventListener("pointercancel", endFollowDrag);
  window.addEventListener("resize", () => {
    if (floatingPosition) setFloatingPosition(floatingPosition.left, floatingPosition.top);
  });

  buildPlanNavigation();
  updateWorkspaceControls();
  renderView();
  renderFollow();
  renderDetail(true);
  if (!saved && selectedId) locateNode(selectedId);
  saveTrial();
})();
