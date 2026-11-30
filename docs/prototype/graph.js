(function () {
  "use strict";

  const CARD_WIDTH = 174;
  const CARD_HEIGHT = 108;
  const COLUMN_GAP = 52;
  const ROW_GAP = 31;
  const PLOT_DAY_WIDTH = 86;
  const DEFAULT_TIMELINE_MIN_SCALE = 0.035;
  const TIMELINE_ROW_HEIGHT = 49;
  const DAY_MILLISECONDS = 86400000;

  const statusNames = {
    todo: "未开始", doing: "进行中", done: "已完成",
    pending: "待确认", confirmed: "已确认"
  };

  let surfaceCount = 0;

  function element(tag, className, text) {
    const node = document.createElement(tag);
    if (className) node.className = className;
    if (text) node.textContent = text;
    return node;
  }

  function svgElement(tag, attributes = {}) {
    const node = document.createElementNS("http://www.w3.org/2000/svg", tag);
    for (const [name, value] of Object.entries(attributes)) {
      node.setAttribute(name, value);
    }
    return node;
  }

  function control(text, label, click) {
    const button = element("button", "pm-diagram-control", text);
    button.type = "button";
    if (label) {
      button.setAttribute("aria-label", label);
      button.title = label;
    }
    button.addEventListener("click", click);
    return button;
  }

  function getGraphData(project, scope) {
    const allNodes = new Map(project.nodes.filter(node => !node.archived).map(node => [node.id, node]));
    const local = new Set(
      [...allNodes.values()].filter(node => scope === "all" || node.planId === scope).map(node => node.id)
    );
    const edges = project.edges.filter(({from, to}) => (
      allNodes.has(from) && allNodes.has(to) && (local.has(from) || local.has(to))
    ));
    const visibleIds = new Set([...local, ...edges.flatMap(({from, to}) => [from, to])]);
    const nodes = [...allNodes.values()].filter(node => visibleIds.has(node.id));
    return {nodes, local, visibleIds, edges};
  }

  function canShowNode(project, scope, id) {
    return getGraphData(project, scope).visibleIds.has(id);
  }

  function graphLayout(data, project, scope) {
    const levels = new Map(data.nodes.map(node => [node.id, 0]));
    const outgoing = new Map(data.nodes.map(node => [node.id, []]));
    const incoming = new Map(data.nodes.map(node => [node.id, 0]));
    const connected = new Set();
    for (const {from, to} of data.edges) {
      outgoing.get(from).push(to);
      incoming.set(to, incoming.get(to) + 1);
      connected.add(from);
      connected.add(to);
    }
    const ready = data.nodes.filter(node => !incoming.get(node.id)).map(node => node.id);
    for (const id of ready) {
      for (const successor of outgoing.get(id)) {
        levels.set(successor, Math.max(levels.get(successor), levels.get(id) + 1));
        incoming.set(successor, incoming.get(successor) - 1);
        if (!incoming.get(successor)) ready.push(successor);
      }
    }
    const positions = {};
    const groups = scope === "all" ? project.plans : [{id: null}];
    let groupTop = 0;
    for (const {id} of groups) {
      const members = data.nodes.filter(node => !id || node.planId === id);
      const rows = new Map();
      const siblingIndex = new Map();
      const columns = Math.max(3, ...members.map(node => levels.get(node.id) + 1));
      const ordered = [
        ...members.filter(node => connected.has(node.id)),
        ...members.filter(node => !connected.has(node.id) && !node.parentId),
        ...members.filter(node => !connected.has(node.id) && node.parentId)
      ];
      for (const node of ordered) {
        let column = levels.get(node.id);
        let row = rows.get(column) ?? 0;
        const parent = !connected.has(node.id) && positions[node.parentId];
        if (parent) {
          const sibling = siblingIndex.get(node.parentId) ?? 0;
          const parentColumn = parent.x / (CARD_WIDTH + COLUMN_GAP);
          const parentRow = (parent.y - groupTop) / (CARD_HEIGHT + ROW_GAP);
          column = (parentColumn + sibling) % columns;
          row = Math.max(rows.get(column) ?? 0, parentRow + 1);
          siblingIndex.set(node.parentId, sibling + 1);
        }
        positions[node.id] = {
          x: column * (CARD_WIDTH + COLUMN_GAP),
          y: groupTop + row * (CARD_HEIGHT + ROW_GAP)
        };
        rows.set(column, row + 1);
      }
      groupTop += Math.max(1, ...rows.values()) * (CARD_HEIGHT + ROW_GAP) + 66;
    }
    return positions;
  }

  function dateLabel(date) {
    return date ? date.slice(5) : "—";
  }

  function markSelection(container, selectedId) {
    for (const node of container.querySelectorAll("[data-node-id]")) {
      node.setAttribute("aria-pressed", String(node.dataset.nodeId === selectedId));
    }
  }

  function revealFocusedButton(event, viewport, reveal) {
    if (!event.target.matches("button:focus-visible")) return;
    const box = event.target.getBoundingClientRect();
    const view = viewport.getBoundingClientRect();
    const x = box.left + box.width / 2;
    const y = box.top + box.height / 2;
    const dx = x < view.left || x > view.right ? view.left + view.width / 2 - x : 0;
    const dy = y < view.top || y > view.bottom ? view.top + view.height / 2 - y : 0;
    if (dx || dy) reveal(dx, dy);
  }

  function zoomControls(change, fit) {
    const group = element("div", "pm-diagram-zoom");
    const scale = element("output", "pm-diagram-percentage");
    scale.setAttribute("aria-label", "缩放比例");
    group.append(
      control("−", "缩小", () => change(1 / 1.2)),
      scale,
      control("+", "放大", () => change(1.2)),
      control("适配", "适配范围", fit)
    );
    return {group, scale};
  }

  function makeLinkLayer() {
    const surface = ++surfaceCount;
    const layer = svgElement("svg", {class: "pm-diagram-links", "aria-hidden": "true"});
    const defs = svgElement("defs");
    const markers = {};
    for (const name of ["normal", "cross", "focus", "conflict"]) {
      const id = `pm-arrow-${surface}-${name}`;
      const marker = svgElement("marker", {
        id, viewBox: "0 0 8 8", refX: 7, refY: 4,
        markerWidth: 9, markerHeight: 9, orient: "auto", markerUnits: "userSpaceOnUse"
      });
      marker.append(svgElement("path", {d: "M 0 0 L 8 4 L 0 8 Z", class: `pm-diagram-arrow--${name}`}));
      defs.append(marker);
      markers[name] = `url(#${id})`;
    }
    const links = svgElement("g");
    layer.append(defs, links);
    return {layer, links, markers};
  }

  function edgePath(from, to) {
    const x1 = from.x + CARD_WIDTH + 3;
    const x2 = to.x - 4;
    const y1 = from.y + CARD_HEIGHT / 2;
    const y2 = to.y + CARD_HEIGHT / 2;
    if (x2 > x1) {
      const bend = Math.max(16, (x2 - x1) * 0.52);
      return `M ${x1} ${y1} C ${x1 + bend} ${y1}, ${x2 - bend} ${y2}, ${x2} ${y2}`;
    }
    const yBend = Math.min(y1, y2) - CARD_HEIGHT * 0.68;
    return `M ${x1} ${y1} C ${x1 + 40} ${y1}, ${x1 + 40} ${yBend}, ${x1} ${yBend}
      L ${x2} ${yBend} C ${x2 - 40} ${yBend}, ${x2 - 40} ${y2}, ${x2} ${y2}`;
  }

  function addLink(target, markers, edge, type, path, focused = false) {
    const link = svgElement("path", {
      class: `pm-diagram-link pm-diagram-link--${type}`,
      d: path, "marker-end": markers[type], "data-from": edge.from, "data-to": edge.to
    });
    if (focused) link.classList.add("pm-diagram-link--focus");
    target.append(link);
  }

  function edgeConflicts(analysis) {
    return new Set((analysis.conflicts ?? []).map(({from, to}) => `${from}\0${to}`));
  }

  function fitCamera(box, area, padding) {
    const scale = Math.max(0.22, Math.min(
      1,
      (area.clientWidth - padding * 2) / box.width,
      (area.clientHeight - padding * 2) / box.height
    ));
    return {
      scale,
      x: (area.clientWidth - box.width * scale) / 2 - box.left * scale,
      y: (area.clientHeight - box.height * scale) / 2 - box.top * scale
    };
  }

  function bounds(positions) {
    const left = Math.min(...positions.map(point => point.x));
    const top = Math.min(...positions.map(point => point.y));
    return {
      left,
      top,
      width: Math.max(...positions.map(point => point.x)) - left + CARD_WIDTH,
      height: Math.max(...positions.map(point => point.y)) - top + CARD_HEIGHT
    };
  }

  function graphSignals(item) {
    const signals = [];
    if (item.risk) {
      signals.push(item.children?.length ? "风险完成（派生）" : "风险完成");
    } else if (item.blockers?.length) {
      signals.push("等待");
    }
    if (item.overdue) signals.push("已逾期");
    if (item.dateConflict) signals.push("日期冲突");
    if (!item.risk && item.riskSources?.length) signals.push("有风险来源");
    return signals;
  }

  function graphCard(node, item, plan, externalLink, foldable, expanded, select, toggle) {
    const wrapper = element("div", "pm-flow-node");
    const milestone = node.kind === "milestone";
    const parent = !externalLink && Boolean(item.children?.length);
    const card = element("button", "pm-flow-card");
    card.type = "button";
    card.dataset.nodeId = node.id;
    card.dataset.reference = String(Boolean(externalLink?.reference));
    card.classList.toggle("pm-flow-card--milestone", milestone);
    card.classList.toggle("pm-flow-card--external", Boolean(externalLink));
    card.classList.toggle("pm-flow-card--foldable", foldable);

    const header = element("div", "pm-flow-card-header");
    const glyph = element(
      "span",
      "pm-flow-card-glyph",
      milestone ? "◇" : externalLink ? "↗" : parent ? "▤" : "□"
    );
    glyph.setAttribute("aria-hidden", "true");
    const heading = element("div", "pm-flow-card-heading");
    const title = element("strong", "pm-flow-card-title", node.title);
    title.title = node.title;
    const details = element("span", "pm-flow-card-kind");
    if (externalLink) {
      const role = externalLink.reference ? "引用节点" : "跨计划后续";
      details.textContent = `${role} · ${plan}`;
      details.title = details.textContent;
    } else if (parent) {
      details.textContent = `子任务 ${item.progress.done}/${item.progress.total}`;
    } else if (node.parentId) {
      details.textContent = "子任务";
    } else if (milestone) {
      details.textContent = "里程碑";
    }
    heading.append(title, details);
    header.append(glyph, heading);

    const summary = element("div", "pm-flow-card-summary");
    const status = element("span", `pm-flow-status pm-flow-status--${item.status}`, statusNames[item.status]);
    const meta = element("span", "pm-flow-card-meta", `${dateLabel(node.due)} · ${node.owner || "无跟进人"}`);
    meta.title = `${node.due || "无截止日"} · ${node.owner || "无跟进人"}`;
    summary.append(status, meta);
    const foot = element("div", "pm-flow-card-foot");
    const signals = graphSignals(item);
    if (signals.length) {
      const warning = element("span", "pm-flow-card-warnings", signals.join(" · "));
      warning.title = warning.textContent;
      foot.append(warning);
    }
    if (milestone) {
      const {done, total} = item.progress;
      foot.append(element("span", "pm-flow-card-progress", total ? `归属 ${done}/${total}` : "暂无归属任务"));
    }
    card.append(header, summary, foot);
    card.addEventListener("click", select);
    wrapper.append(card);
    if (foldable) {
      const fold = control(expanded ? "−" : "+", expanded ? "折叠子任务" : "展开子任务", toggle);
      fold.classList.add("pm-flow-fold");
      fold.setAttribute("aria-expanded", String(expanded));
      wrapper.append(fold);
    }
    return wrapper;
  }

  function mountGraph(container, options) {
    const {project, analysis, scope, onSelect, onViewChange} = options;
    const model = getGraphData(project, scope);
    const plans = new Map(project.plans.map(plan => [plan.id, plan.name]));
    const automatic = graphLayout(model, project, scope);
    const externalLinks = new Map();
    for (const {from, to} of model.edges) {
      const fromLocal = model.local.has(from);
      if (fromLocal === model.local.has(to)) continue;
      const externalId = fromLocal ? to : from;
      const localId = fromLocal ? from : to;
      const link = externalLinks.get(externalId) ?? {localIds: new Set(), reference: false};
      link.localIds.add(localId);
      link.reference ||= !fromLocal;
      externalLinks.set(externalId, link);
    }
    const state = {
      ...options.view,
      positions: {...options.view?.positions},
      expanded: [...(options.view?.expanded ?? [])]
    };
    let selectedId = options.selectedId;
    let highlightId = options.highlightId;
    let drag = null;
    let ignoreClick = false;
    let wheelSave = 0;
    let points = new Map();
    let cards = new Map();

    const shell = element("section", "pm-diagram pm-flow");
    shell.setAttribute("aria-label", scope === "all" ? "项目总图" : "计划图");
    shell.style.setProperty("--graph-card-width", `${CARD_WIDTH}px`);
    shell.style.setProperty("--graph-card-height", `${CARD_HEIGHT}px`);
    const surface = element("div", "pm-diagram-surface pm-flow-surface");
    surface.tabIndex = 0;
    surface.setAttribute("aria-label", "画布，可拖动空白处平移，使用滚轮缩放");
    const stage = element("div", "pm-flow-stage");
    stage.dataset.graphCamera = "";
    const zoneLayer = element("div", "pm-flow-zones");
    const {layer, links, markers} = makeLinkLayer();
    const cardLayer = element("div", "pm-flow-cards");
    stage.append(zoneLayer, layer, cardLayer);
    surface.append(stage);

    const footer = element("div", "pm-diagram-toolbar pm-flow-toolbar");
    const legend = element("div", "pm-diagram-legend");
    for (const [kind, label] of [
      ["task", "任务"], ["milestone", "里程碑"], ["external", "引用节点 / 跨计划后续"], ["dependency", "依赖方向"]
    ]) {
      const key = element("span", "pm-diagram-key", label);
      key.prepend(element("span", `pm-diagram-swatch pm-diagram-swatch--${kind}`));
      legend.append(key);
    }
    const zoom = zoomControls(zoomAtCenter, fit);
    footer.append(legend, zoom.group);
    shell.append(surface, footer);
    container.replaceChildren(shell);

    const conflicts = edgeConflicts(analysis);
    const publish = () => onViewChange?.({
      ...state,
      positions: {...state.positions},
      expanded: [...state.expanded]
    });

    function moveCamera(camera) {
      state.camera = camera;
      stage.style.transform = `translate(${camera.x}px, ${camera.y}px) scale(${camera.scale})`;
      zoom.scale.textContent = `${Math.round(camera.scale * 100)}%`;
    }

    function renderLinks() {
      links.replaceChildren();
      for (const edge of model.edges) {
        const from = points.get(edge.from);
        const to = points.get(edge.to);
        if (!from || !to) continue;
        const focused = edge.from === highlightId || edge.to === highlightId;
        let type = focused ? "focus" : from.node.planId === to.node.planId ? "normal" : "cross";
        if (conflicts.has(`${edge.from}\0${edge.to}`)) type = "conflict";
        addLink(links, markers, edge, type, edgePath(from, to), focused);
      }
    }

    function renderZones() {
      zoneLayer.replaceChildren();
      if (scope !== "all" || !points.size) return;
      const outer = bounds([...points.values()]);
      project.plans.forEach((plan, index) => {
        const planPoints = [...points.values()].filter(point => point.node.planId === plan.id);
        if (!planPoints.length) return;
        const area = bounds(planPoints);
        const zone = element("section", "pm-flow-zone");
        zone.style.left = `${outer.left - 22}px`;
        zone.style.width = `${outer.width + 44}px`;
        zone.style.top = `${area.top - 38}px`;
        zone.style.height = `${area.height + 57}px`;
        zone.classList.toggle("pm-flow-zone--alternate", index % 2 === 1);
        zone.append(element("h3", "pm-flow-zone-title", plan.name));
        zoneLayer.append(zone);
      });
    }

    function visibleGraph() {
      const expanded = new Set(state.expanded);
      const required = new Set([highlightId]);
      const directBlockers = analysis.items[highlightId]?.blockers ?? [];
      for (const id of directBlockers) required.add(id);
      for (const {from, to} of model.edges) {
        if (from === highlightId) required.add(to);
        if (to === highlightId) required.add(from);
      }
      const byId = new Map(model.nodes.map(node => [node.id, node]));
      for (const id of required) {
        let parent = byId.get(id)?.parentId;
        while (parent && !required.has(parent)) {
          required.add(parent);
          parent = byId.get(parent)?.parentId;
        }
      }
      const visibleLocal = scope === "all" ? model.local : new Set(
        model.nodes.filter(node => {
          if (!model.local.has(node.id)) return false;
          if (required.has(node.id)) return true;
          let parent = node.parentId;
          while (parent && model.local.has(parent)) {
            if (!expanded.has(parent)) return false;
            parent = byId.get(parent)?.parentId;
          }
          return true;
        }).map(node => node.id)
      );
      const visible = new Set(visibleLocal);
      for (const {from, to} of model.edges) {
        if ((visibleLocal.has(from) && !model.local.has(to)) ||
            (visibleLocal.has(to) && !model.local.has(from))) {
          visible.add(from);
          visible.add(to);
        }
      }
      if (model.visibleIds.has(highlightId) && !model.local.has(highlightId)) visible.add(highlightId);
      return visible;
    }

    function positionCard(wrapper, point) {
      wrapper.style.left = `${point.x}px`;
      wrapper.style.top = `${point.y}px`;
    }

    function externalPosition(id, link, visible) {
      const origin = automatic[id];
      let nearestId;
      let nearestDistance = Infinity;
      // Anchor to the nearest visible neighbor in the default layout so dragging never changes the anchor.
      for (const localId of link.localIds) {
        if (!visible.has(localId)) continue;
        const local = automatic[localId];
        const distance = Math.hypot(local.x - origin.x, local.y - origin.y);
        if (distance >= nearestDistance) continue;
        nearestDistance = distance;
        nearestId = localId;
      }
      const moved = state.positions[nearestId];
      if (!moved) return origin;
      const anchor = automatic[nearestId];
      return {x: origin.x + moved.x - anchor.x, y: origin.y + moved.y - anchor.y};
    }

    function updateCardSelection() {
      markSelection(cardLayer, selectedId);
      for (const [id, wrapper] of cards) {
        wrapper.classList.toggle("pm-flow-node--focused", highlightId === id);
      }
    }

    function renderCards() {
      const visible = visibleGraph();
      const fragment = document.createDocumentFragment();
      points = new Map();
      cards = new Map();
      for (const node of model.nodes) {
        if (!visible.has(node.id)) continue;
        const externalLink = externalLinks.get(node.id);
        const position = externalLink
          ? externalPosition(node.id, externalLink, visible)
          : state.positions[node.id] ?? automatic[node.id];
        const point = {node, ...position};
        points.set(node.id, point);
        const item = analysis.items[node.id];
        const open = state.expanded.includes(node.id);
        const wrapper = graphCard(
          node,
          item,
          plans.get(node.planId),
          externalLink,
          scope !== "all" && !externalLink && item.children.length > 0,
          open,
          () => {
            if (!ignoreClick) onSelect?.(node.id);
          },
          () => {
            state.expanded = open ? state.expanded.filter(id => id !== node.id) : [...state.expanded, node.id];
            renderCards();
            cards.get(node.id)?.querySelector(".pm-flow-fold")?.focus({preventScroll: true});
            publish();
          }
        );
        positionCard(wrapper, point);
        fragment.append(wrapper);
        cards.set(node.id, wrapper);
      }
      cardLayer.replaceChildren(fragment);
      updateCardSelection();
      renderZones();
      renderLinks();
    }

    function fit() {
      if (!surface.clientWidth || !surface.clientHeight) return;
      const camera = points.size ? fitCamera(bounds([...points.values()]), surface, 32) : {x: 0, y: 0, scale: 1};
      moveCamera(camera);
      publish();
    }

    function zoomTo(factor, x, y, save) {
      const camera = state.camera;
      if (!camera) return;
      const scale = Math.max(0.22, Math.min(2.4, camera.scale * factor));
      const ratio = scale / camera.scale;
      moveCamera({scale, x: x - (x - camera.x) * ratio, y: y - (y - camera.y) * ratio});
      if (save) publish();
    }

    function zoomAtCenter(factor) {
      zoomTo(factor, surface.clientWidth / 2, surface.clientHeight / 2, true);
    }

    function wheel(event) {
      event.preventDefault();
      const box = surface.getBoundingClientRect();
      zoomTo(Math.exp(-event.deltaY * 0.0016), event.clientX - box.left, event.clientY - box.top, false);
      clearTimeout(wheelSave);
      wheelSave = setTimeout(() => {
        wheelSave = 0;
        publish();
      }, 100);
    }

    function startDrag(event) {
      if (event.button !== 0 || !state.camera || event.target.closest(".pm-flow-fold")) return;
      const button = event.target.closest("[data-node-id]");
      const id = button?.dataset.nodeId;
      if (id && !model.local.has(id)) return;
      const origin = id ? points.get(id) : state.camera;
      drag = {id, pointerId: event.pointerId, x: event.clientX, y: event.clientY, origin, started: false};
    }

    function moveDrag(event) {
      if (!drag || drag.pointerId !== event.pointerId) return;
      if (!event.buttons) {
        endDrag(event);
        return;
      }
      const dx = event.clientX - drag.x;
      const dy = event.clientY - drag.y;
      if (!drag.started) {
        if (Math.hypot(dx, dy) < 4) return;
        drag.started = true;
        surface.setPointerCapture(event.pointerId);
        surface.classList.add("pm-diagram-surface--dragging");
      }
      const {id, origin} = drag;
      if (!id) {
        moveCamera({...state.camera, x: origin.x + dx, y: origin.y + dy});
        return;
      }
      const {scale} = state.camera;
      const point = {...origin, x: origin.x + dx / scale, y: origin.y + dy / scale};
      points.set(id, point);
      state.positions[id] = {x: point.x, y: point.y};
      positionCard(cards.get(id), point);
      for (const [externalId, link] of externalLinks) {
        const related = points.get(externalId);
        if (!related || !link.localIds.has(id)) continue;
        Object.assign(related, externalPosition(externalId, link, points));
        positionCard(cards.get(externalId), related);
      }
      renderZones();
      renderLinks();
    }

    function endDrag(event) {
      if (!drag || drag.pointerId !== event.pointerId) return;
      if (drag.started) {
        ignoreClick = true;
        setTimeout(() => { ignoreClick = false; }, 0);
        publish();
      }
      drag = null;
      surface.classList.remove("pm-diagram-surface--dragging");
    }

    function keyPan(event) {
      if (event.target !== surface || !state.camera) return;
      const delta = arrowPan(event.key);
      if (!delta) return;
      event.preventDefault();
      moveCamera({...state.camera, x: state.camera.x + delta.x, y: state.camera.y + delta.y});
      publish();
    }

    surface.addEventListener("wheel", wheel, {passive: false});
    surface.addEventListener("pointerdown", startDrag);
    surface.addEventListener("pointermove", moveDrag);
    surface.addEventListener("pointerup", endDrag);
    surface.addEventListener("pointercancel", endDrag);
    surface.addEventListener("lostpointercapture", endDrag);
    surface.addEventListener("keydown", keyPan);
    cardLayer.addEventListener("focusin", event => {
      const camera = state.camera;
      if (!camera) return;
      revealFocusedButton(event, surface, (dx, dy) => {
        moveCamera({...camera, x: camera.x + dx, y: camera.y + dy});
        publish();
      });
    });
    renderCards();
    if (!points.size) surface.append(element("p", "pm-diagram-empty", "当前范围没有画布节点"));
    const observer = new ResizeObserver(() => {
      if (!state.camera) fit();
    });
    observer.observe(surface);
    if (state.camera) moveCamera(state.camera);
    else fit();

    return {
      focus(id) {
        if (!model.visibleIds.has(id)) return false;
        highlightId = id;
        renderCards();
        const point = points.get(id);
        if (!point) return false;
        const scale = state.camera?.scale ?? 1;
        moveCamera({
          scale,
          x: surface.clientWidth / 2 - (point.x + CARD_WIDTH / 2) * scale,
          y: surface.clientHeight / 2 - (point.y + CARD_HEIGHT / 2) * scale
        });
        cards.get(id).querySelector(".pm-flow-card").focus({preventScroll: true});
        publish();
        return true;
      },
      setSelection(id) {
        selectedId = id;
        updateCardSelection();
      },
      dispose() {
        observer.disconnect();
        if (wheelSave) {
          clearTimeout(wheelSave);
          publish();
        }
        shell.remove();
      }
    };
  }

  function arrowPan(key) {
    return {
      ArrowLeft: {x: 32, y: 0},
      ArrowRight: {x: -32, y: 0},
      ArrowUp: {x: 0, y: 32},
      ArrowDown: {x: 0, y: -32}
    }[key];
  }

  function calendarDay(date) {
    return Date.parse(`${date}T00:00:00Z`) / DAY_MILLISECONDS;
  }

  function dayText(day, showYear) {
    const date = new Date(day * DAY_MILLISECONDS);
    if (!Number.isFinite(date.getTime())) return "";
    const key = date.toISOString().split("T")[0];
    return showYear ? key : key.slice(-5);
  }

  function timelineEdge(from, to) {
    const direction = to.x < from.x ? -1 : 1;
    const start = from.x + 9 * direction;
    const end = to.x - 11 * direction;
    if (Math.abs(end - start) < 24 || Math.abs(to.x - from.x) < 18) {
      const beside = Math.max(from.x, to.x) + 31;
      return `M ${from.x + 9} ${from.y}
        C ${beside} ${from.y}, ${beside} ${to.y}, ${to.x + 11} ${to.y}`;
    }
    const bend = Math.max(16, Math.abs(end - start) * 0.46) * direction;
    return `M ${start} ${from.y} C ${start + bend} ${from.y}, ${end - bend} ${to.y}, ${end} ${to.y}`;
  }

  function mountTimeline(container, options) {
    const {project, analysis, scope, onSelect, onViewChange} = options;
    const {view = {}} = options;
    const plans = new Map(project.plans.map(plan => [plan.id, plan.name]));
    const activeNodes = project.nodes.filter(node => !node.archived);
    const state = {
      ...view,
      filter: view.filter === "all" || plans.has(view.filter) ? view.filter : scope,
      dateMode: view.dateMode === "originalDue" ? "originalDue" : "due"
    };
    let selectedId = options.selectedId;
    let rows = new Map();
    let firstDay;
    let lastDay;
    let drag = null;
    let wheelSave = 0;
    const conflicts = edgeConflicts(analysis);
    const conflictNodes = new Set((analysis.conflicts ?? []).flatMap(({from, to}) => [from, to]));

    const shell = element("section", "pm-diagram pm-timeline");
    shell.setAttribute("aria-label", "只读时间轴");
    shell.style.setProperty("--timeline-row", `${TIMELINE_ROW_HEIGHT}px`);
    const toolbar = element("div", "pm-diagram-toolbar pm-timeline-toolbar");
    const settings = element("div", "pm-timeline-settings");
    const dates = element("div", "pm-timeline-date-toggle");
    dates.setAttribute("role", "group");
    dates.setAttribute("aria-label", "截止日期口径");
    const current = control("当前日期", "", () => setDateMode("due"));
    const original = control("原定日期", "", () => setDateMode("originalDue"));
    dates.append(current, original);
    const filter = element("select", "pm-diagram-select");
    filter.setAttribute("aria-label", "按计划筛选");
    for (const [id, name] of [["all", "全部计划"], ...plans]) {
      const option = element("option", "", name);
      option.value = id;
      filter.append(option);
    }
    filter.value = state.filter;
    filter.addEventListener("change", () => {
      state.filter = filter.value;
      resetTimeline();
    });
    settings.append(dates, filter);
    const zoom = zoomControls(zoomAtCenter, fit);
    toolbar.append(settings, zoom.group);

    const surface = element("div", "pm-diagram-surface pm-timeline-surface");
    surface.tabIndex = 0;
    surface.setAttribute("aria-label", "时间轴，可拖动平移，使用滚轮缩放");
    const columnLabel = element("div", "pm-timeline-column-label", "节点");
    const scaleHeader = element("div", "pm-timeline-axis");
    scaleHeader.setAttribute("aria-hidden", "true");
    const labels = element("div", "pm-timeline-labels");
    const plot = element("div", "pm-timeline-plot");
    const grid = element("div", "pm-timeline-grid");
    grid.setAttribute("aria-hidden", "true");
    const stage = element("div", "pm-timeline-stage");
    stage.dataset.timelineCamera = "";
    const {layer, links, markers} = makeLinkLayer();
    const markerLayer = element("div", "pm-timeline-markers");
    const empty = element("p", "pm-diagram-empty", "当前筛选范围没有对应日期的节点");
    stage.append(layer, markerLayer);
    plot.append(grid, stage, empty);
    surface.append(columnLabel, scaleHeader, labels, plot);
    shell.append(toolbar, surface);
    container.replaceChildren(shell);

    const publish = () => onViewChange?.({...state});

    function updateSelection() {
      markSelection(markerLayer, selectedId);
      for (const [id, row] of rows) {
        row.label.classList.toggle("pm-timeline-row--selected", id === selectedId);
      }
    }

    function renderRows() {
      const filtered = activeNodes.filter(node => (
        (state.filter === "all" || node.planId === state.filter) && node[state.dateMode]
      ));
      rows = new Map();
      labels.replaceChildren();
      markerLayer.replaceChildren();
      filtered.forEach((node, index) => {
        const item = analysis.items[node.id];
        const date = node[state.dateMode];
        const pending = node.kind === "milestone" && item.status === "pending";
        const conflict = conflictNodes.has(node.id);
        const flags = [];
        if (pending) flags.push("待确认");
        if (item.overdue) flags.push("已逾期");
        if (conflict) flags.push("当前日期冲突");
        const label = element("div", "pm-timeline-row");
        const title = element("strong", "pm-timeline-row-title", node.title);
        title.title = node.title;
        const metadata = state.filter === "all" ? [plans.get(node.planId), ...flags] : flags;
        label.append(title, element("span", "pm-timeline-row-meta", metadata.join(" · ")));
        labels.append(label);
        const marker = element("button", "pm-timeline-marker");
        marker.type = "button";
        marker.dataset.nodeId = node.id;
        marker.classList.toggle("pm-timeline-marker--milestone", node.kind === "milestone");
        marker.classList.toggle("pm-timeline-marker--pending", pending);
        marker.classList.toggle("pm-timeline-marker--overdue", Boolean(item.overdue));
        marker.classList.toggle("pm-timeline-marker--conflict", conflict);
        const description = [node.title, date, ...flags].join(" · ");
        marker.title = description;
        marker.setAttribute("aria-label", description);
        marker.addEventListener("click", () => onSelect?.(node.id));
        markerLayer.append(marker);
        rows.set(node.id, {
          node, label, marker, day: calendarDay(date), y: (index + 0.5) * TIMELINE_ROW_HEIGHT
        });
      });

      current.setAttribute("aria-pressed", String(state.dateMode === "due"));
      original.setAttribute("aria-pressed", String(state.dateMode === "originalDue"));
      empty.hidden = rows.size > 0;
      const days = [...rows.values()].map(row => row.day);
      firstDay = days.length ? Math.min(...days) : calendarDay(localDate());
      lastDay = days.length ? Math.max(...days) : firstDay;
      if (!Number.isFinite(state.anchorDay)) state.anchorDay = firstDay;
      updateSelection();
    }

    function localDate() {
      const date = new Date();
      return `${date.getFullYear()}-${String(date.getMonth() + 1).padStart(2, "0")}-${String(date.getDate()).padStart(2, "0")}`;
    }

    function drawScale(camera) {
      const interval = PLOT_DAY_WIDTH * camera.scale;
      const showYear = plot.clientWidth / interval >= 365;
      const minimumStep = (showYear ? 78 : 54) / interval;
      const tickSizes = [1, 2, 3, 7, 14, 30, 60, 120, 365];
      const step = tickSizes.find(value => value >= minimumStep) ?? Math.ceil(minimumStep / 365) * 365;
      const from = Math.floor(-camera.x / (interval * step)) * step;
      const to = Math.ceil((plot.clientWidth - camera.x) / (interval * step)) * step;
      const axisFragment = document.createDocumentFragment();
      const gridFragment = document.createDocumentFragment();
      for (let offset = from; offset <= to; offset += step) {
        const date = element("span", "pm-timeline-tick", dayText(state.anchorDay + offset, showYear));
        const line = element("span", "pm-timeline-grid-line");
        const left = `${camera.x + offset * interval}px`;
        date.style.left = left;
        line.style.left = left;
        axisFragment.append(date);
        gridFragment.append(line);
      }
      scaleHeader.replaceChildren(axisFragment);
      grid.replaceChildren(gridFragment);
    }

    function layoutMarkers(camera) {
      links.replaceChildren();
      for (const row of rows.values()) {
        row.x = (row.day - state.anchorDay) * PLOT_DAY_WIDTH * camera.scale;
        row.marker.style.left = `${row.x}px`;
        row.marker.style.top = `${row.y}px`;
      }
      for (const edge of project.edges) {
        const from = rows.get(edge.from);
        const to = rows.get(edge.to);
        if (!from || !to) continue;
        let type = from.node.planId === to.node.planId ? "normal" : "cross";
        if (conflicts.has(`${edge.from}\0${edge.to}`)) type = "conflict";
        addLink(links, markers, edge, type, timelineEdge(from, to));
      }
    }

    function moveCamera(camera, layout = false) {
      if (layout || camera.scale !== state.camera?.scale) layoutMarkers(camera);
      state.camera = camera;
      const percent = camera.scale * 100;
      zoom.scale.textContent = `${percent < 1 ? Number(percent.toPrecision(2)) : Math.round(percent)}%`;
      stage.style.transform = `translate(${camera.x}px, ${camera.y}px)`;
      labels.style.setProperty("--timeline-y", `${camera.y}px`);
      plot.style.setProperty("--timeline-y", `${camera.y}px`);
      drawScale(camera);
    }

    function fitScale() {
      const padding = Math.min(35, plot.clientWidth / 4);
      const width = Math.max(lastDay - firstDay, 1) * PLOT_DAY_WIDTH;
      return Math.min(1, (plot.clientWidth - padding * 2) / width);
    }

    function fit() {
      if (!plot.clientWidth) return;
      const scale = fitScale();
      const midpoint = (firstDay + lastDay) / 2 - state.anchorDay;
      const x = plot.clientWidth / 2 - midpoint * PLOT_DAY_WIDTH * scale;
      moveCamera({scale, x, y: 0}, true);
      publish();
    }

    function resetTimeline() {
      delete state.anchorDay;
      delete state.camera;
      renderRows();
      fit();
    }

    function setDateMode(mode) {
      if (mode === state.dateMode) return;
      state.dateMode = mode;
      resetTimeline();
    }

    function zoomTo(factor, x, save) {
      const camera = state.camera;
      if (!camera || !plot.clientWidth) return;
      const minScale = Math.min(DEFAULT_TIMELINE_MIN_SCALE, fitScale() / 2, camera.scale);
      const scale = Math.max(minScale, Math.min(4, camera.scale * factor));
      const ratio = scale / camera.scale;
      moveCamera({scale, x: x - (x - camera.x) * ratio, y: camera.y});
      if (save) publish();
    }

    function zoomAtCenter(factor) {
      zoomTo(factor, plot.clientWidth / 2, true);
    }

    function pan(x, y) {
      const minY = Math.min(0, plot.clientHeight - rows.size * TIMELINE_ROW_HEIGHT);
      moveCamera({...state.camera, x, y: Math.max(minY, Math.min(0, y))});
    }

    surface.addEventListener("wheel", event => {
      event.preventDefault();
      const camera = state.camera;
      if (!camera) return;
      if (event.shiftKey || event.deltaX) {
        pan(camera.x - (event.deltaX || event.deltaY), camera.y);
      } else if (event.target.closest(".pm-timeline-labels")) {
        pan(camera.x, camera.y - event.deltaY);
      } else {
        zoomTo(Math.exp(-event.deltaY * 0.0016), event.clientX - plot.getBoundingClientRect().left, false);
      }
      clearTimeout(wheelSave);
      wheelSave = setTimeout(() => {
        wheelSave = 0;
        publish();
      }, 100);
    }, {passive: false});

    surface.addEventListener("pointerdown", event => {
      if (event.button !== 0 || !state.camera || event.target.closest("button")) return;
      drag = {id: event.pointerId, x: event.clientX, y: event.clientY, camera: state.camera};
      surface.setPointerCapture(event.pointerId);
      surface.classList.add("pm-diagram-surface--dragging");
    });
    surface.addEventListener("pointermove", event => {
      if (drag?.id !== event.pointerId) return;
      pan(drag.camera.x + event.clientX - drag.x, drag.camera.y + event.clientY - drag.y);
    });
    const endDrag = event => {
      if (drag?.id !== event.pointerId) return;
      drag = null;
      surface.classList.remove("pm-diagram-surface--dragging");
      publish();
    };
    surface.addEventListener("pointerup", endDrag);
    surface.addEventListener("pointercancel", endDrag);
    surface.addEventListener("lostpointercapture", endDrag);
    surface.addEventListener("keydown", event => {
      if (event.target !== surface || !state.camera) return;
      const delta = arrowPan(event.key);
      if (!delta) return;
      event.preventDefault();
      pan(state.camera.x + delta.x, state.camera.y + delta.y);
      publish();
    });
    plot.addEventListener("focusin", event => {
      const camera = state.camera;
      if (!camera) return;
      revealFocusedButton(event, plot, (dx, dy) => {
        pan(camera.x + dx, camera.y + dy);
        publish();
      });
    });

    renderRows();
    const observer = new ResizeObserver(() => {
      if (state.camera) drawScale(state.camera);
      else fit();
    });
    observer.observe(plot);
    if (state.camera) moveCamera(state.camera, true);
    else fit();

    return {
      setSelection(id) {
        selectedId = id;
        updateSelection();
      },
      dispose() {
        observer.disconnect();
        if (wheelSave) {
          clearTimeout(wheelSave);
          publish();
        }
        shell.remove();
      }
    };
  }

  window.PMGraph = {mountGraph, mountTimeline, canShowNode};

}());
