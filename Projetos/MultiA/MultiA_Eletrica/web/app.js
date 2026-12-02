const PERF_COLORS = {
  cfp: "#06b6d4",
  propose: "#f59e0b",
  accept: "#10b981",
  reject: "#64748b",
  failure: "#ef4444",
  request: "#f97316",
  agree: "#a855f7",
  inform_done: "#34d399",
};

const PRESETS = {
  "bt-normal": {
    title: "Substituição de QGBT Trifásico 380V",
    voltage_class: "BT",
    nominal_voltage: "380V",
    power_kva: 75,
    location: "Centro Comercial Leste - Bloco B",
    urgent: false,
    simulate_failure: false,
  },
  "bt-urgent": {
    title: "Instalação de Banco de Capacitores 220V",
    voltage_class: "BT",
    nominal_voltage: "220V",
    power_kva: 120,
    location: "Hospital Municipal - Ala A",
    urgent: true,
    simulate_failure: false,
  },
  "mt-normal": {
    title: "Manutenção Preventiva Subestação 13.8kV",
    voltage_class: "MT",
    nominal_voltage: "13.8kV",
    power_kva: 300,
    location: "Distrito Industrial Norte - AL-04",
    urgent: false,
    simulate_failure: false,
  },
  "mt-failure": {
    title: "Troca de Transformador e Religador 13.8kV",
    voltage_class: "MT",
    nominal_voltage: "13.8kV",
    power_kva: 500,
    location: "Subestação Sul - Alimentador AL-09",
    urgent: true,
    simulate_failure: true,
  },
};

let lastSeq = 0;
let allEvents = [];
let allResults = [];
let selectedConvId = null;
let selectedSeq = null;
let replayLimit = null; // null = show all
let replayTimer = null;

const el = (id) => document.getElementById(id);

function formatBRL(v) {
  return Number(v || 0).toLocaleString("pt-BR", {
    style: "currency",
    currency: "BRL",
  });
}

// Presets
document.querySelectorAll(".preset-btn").forEach((btn) => {
  btn.addEventListener("click", () => {
    const p = PRESETS[btn.dataset.preset];
    if (!p) return;
    el("input-title").value = p.title;
    el("input-class").value = p.voltage_class;
    el("input-voltage").value = p.nominal_voltage;
    el("input-kva").value = p.power_kva;
    el("input-location").value = p.location;
    el("input-urgent").checked = p.urgent;
    el("input-failure").checked = p.simulate_failure;
    dispatchNegotiation(p);
  });
});

el("input-class").addEventListener("change", () => {
  const vc = el("input-class").value;
  el("input-voltage").value = vc === "MT" ? "13.8kV" : "380V";
});

el("order-form").addEventListener("submit", (e) => {
  e.preventDefault();
  dispatchNegotiation({
    title: el("input-title").value.trim(),
    voltage_class: el("input-class").value,
    nominal_voltage: el("input-voltage").value,
    power_kva: Number(el("input-kva").value),
    location: el("input-location").value.trim(),
    urgent: el("input-urgent").checked,
    simulate_failure: el("input-failure").checked,
  });
});

el("btn-reset").addEventListener("click", async () => {
  await fetch("/api/reset", { method: "POST" });
  lastSeq = 0;
  allEvents = [];
  allResults = [];
  selectedConvId = null;
  selectedSeq = null;
  replayLimit = null;
  stopReplay();
  resetGridCards();
  renderAll();
});

el("conv-selector").addEventListener("change", () => {
  selectedConvId = el("conv-selector").value || null;
  replayLimit = null;
  stopReplay();
  renderSequenceDiagram();
});

el("btn-replay").addEventListener("click", () => {
  const convEvents = getConvEvents();
  if (!convEvents.length) return;
  if (replayTimer) {
    stopReplay();
    return;
  }
  replayLimit = 1;
  renderSequenceDiagram();
  el("btn-replay").textContent = "⏸ Pausar";
  replayTimer = setInterval(() => {
    const evs = getConvEvents();
    if (replayLimit >= evs.length) {
      stopReplay();
      replayLimit = null;
      renderSequenceDiagram();
      return;
    }
    replayLimit++;
    renderSequenceDiagram();
    const lastEv = evs[replayLimit - 1];
    if (lastEv) {
      animateWirePulse(lastEv);
      selectEvent(lastEv);
    }
  }, 650);
});

el("btn-step-prev").addEventListener("click", () => {
  stopReplay();
  const evs = getConvEvents();
  if (!evs.length) return;
  if (replayLimit === null) replayLimit = evs.length;
  replayLimit = Math.max(1, replayLimit - 1);
  renderSequenceDiagram();
  selectEvent(evs[replayLimit - 1]);
});

el("btn-step-next").addEventListener("click", () => {
  stopReplay();
  const evs = getConvEvents();
  if (!evs.length) return;
  if (replayLimit === null) replayLimit = 1;
  else replayLimit = Math.min(evs.length, replayLimit + 1);
  renderSequenceDiagram();
  const ev = evs[replayLimit - 1];
  if (ev) {
    animateWirePulse(ev);
    selectEvent(ev);
  }
});

function stopReplay() {
  if (replayTimer) {
    clearInterval(replayTimer);
    replayTimer = null;
  }
  el("btn-replay").textContent = "▶ Replay";
}

async function dispatchNegotiation(payload) {
  resetGridCards();
  replayLimit = null;
  stopReplay();
  const res = await fetch("/api/negotiate", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify(payload),
  });
  const data = await res.json();
  if (data.conversationId) {
    selectedConvId = data.conversationId;
    el("active-conv-badge").textContent = data.conversationId;
    el("manager-status").textContent = `Negociando ${data.conversationId}...`;
  }
}

function resetGridCards() {
  ["VoltTech_Eletrica", "AltaTensao_Engenharia"].forEach((name) => {
    const node = el(`node-${name}`);
    if (node) node.classList.remove("winner-glow", "failure-glow");
    const chip = el(`chip-${name}`);
    if (chip) {
      chip.className = "status-chip";
      chip.textContent = "DISPONÍVEL";
    }
    const cost = el(`cost-${name}`);
    if (cost) cost.textContent = "—";
    const eta = el(`eta-${name}`);
    if (eta) eta.textContent = "—";
  });
}

function getConvEvents() {
  if (!selectedConvId) return [];
  return allEvents.filter((e) => e.conversationId === selectedConvId);
}

function animateWirePulse(ev) {
  const wireId =
    ev.sender === "VoltTech_Eletrica" || ev.target === "VoltTech_Eletrica"
      ? "wire-1"
      : "wire-2";
  const path = el(wireId);
  const pulses = el("wire-pulses");
  if (!path || !pulses) return;

  const reverse = ev.senderRole === "contractor";
  const color = PERF_COLORS[ev.performative] || "#06b6d4";
  const totalLen = path.getTotalLength();

  const circle = document.createElementNS("http://www.w3.org/2000/svg", "circle");
  circle.setAttribute("r", "6");
  circle.setAttribute("fill", color);
  circle.setAttribute("filter", "url(#glow)");
  pulses.appendChild(circle);

  path.classList.add("wire-active");
  const start = performance.now();
  const duration = 420;

  function frame(now) {
    const t = Math.min(1, (now - start) / duration);
    const dist = reverse ? totalLen * (1 - t) : totalLen * t;
    const pt = path.getPointAtLength(dist);
    circle.setAttribute("cx", pt.x);
    circle.setAttribute("cy", pt.y);
    if (t < 1) {
      requestAnimationFrame(frame);
    } else {
      circle.remove();
      path.classList.remove("wire-active");
    }
  }
  requestAnimationFrame(frame);
}

function updateGridFromEvent(ev) {
  const perf = ev.performative;
  const actor = ev.senderRole === "contractor" ? ev.sender : ev.target;

  if (perf === "propose") {
    const chip = el(`chip-${ev.sender}`);
    if (chip) {
      chip.className = "status-chip propose";
      chip.textContent = "PROPOSTA ENVIADA";
    }
    if (ev.metadata && ev.metadata.cost_formatted) {
      el(`cost-${ev.sender}`).textContent = ev.metadata.cost_formatted;
    }
    if (ev.metadata && ev.metadata.eta_hours) {
      el(`eta-${ev.sender}`).textContent = `${ev.metadata.eta_hours}h`;
    }
  } else if (perf === "accept") {
    const node = el(`node-${ev.target}`);
    const chip = el(`chip-${ev.target}`);
    if (node) node.classList.add("winner-glow");
    if (chip) {
      chip.className = "status-chip accept";
      chip.textContent = "ACEITA • EXECUTANDO";
    }
    el("manager-status").textContent = `Aguardando execução de ${ev.target}`;
  } else if (perf === "reject") {
    const chip = el(`chip-${ev.target}`);
    if (chip) {
      chip.className = "status-chip reject";
      chip.textContent = "REJEITADA";
    }
  } else if (perf === "failure") {
    const node = el(`node-${ev.sender}`);
    const chip = el(`chip-${ev.sender}`);
    if (node) {
      node.classList.remove("winner-glow");
      node.classList.add("failure-glow");
    }
    if (chip) {
      chip.className = "status-chip failure";
      chip.textContent = "FALHA EM CAMPO";
    }
    el("manager-status").textContent = `Falha reportada! Acionando REQUEST de contingência...`;
  } else if (perf === "request") {
    const chip = el(`chip-${ev.target}`);
    if (chip) {
      chip.className = "status-chip propose";
      chip.textContent = "CONTINGÊNCIA";
    }
  } else if (perf === "agree") {
    const node = el(`node-${ev.sender}`);
    const chip = el(`chip-${ev.sender}`);
    if (node) {
      node.classList.remove("failure-glow");
      node.classList.add("winner-glow");
    }
    if (chip) {
      chip.className = "status-chip agree";
      chip.textContent = "AGREE • RECUPERANDO";
    }
  } else if (perf === "inform_done") {
    const node = el(`node-${ev.sender}`);
    const chip = el(`chip-${ev.sender}`);
    if (node) {
      node.classList.remove("failure-glow");
      node.classList.add("winner-glow");
    }
    if (chip) {
      chip.className = "status-chip done";
      chip.textContent = "CONCLUÍDA ⚡";
    }
    el("manager-status").textContent = `Serviço concluído por ${ev.sender}`;
  }
}

function renderSequenceDiagram() {
  const svg = el("sequence-svg");
  const empty = el("sequence-empty");
  const fullEvents = getConvEvents();

  if (!fullEvents.length) {
    svg.innerHTML = "";
    empty.style.display = "block";
    return;
  }
  empty.style.display = "none";

  const events =
    replayLimit !== null ? fullEvents.slice(0, replayLimit) : fullEvents;

  const lanes = [
    { id: "Coordenador_Concessionaria", label: "manager", sub: "Concessionária", x: 130 },
    { id: "VoltTech_Eletrica", label: "contractor 1", sub: "VoltTech Elétrica", x: 380 },
    { id: "AltaTensao_Engenharia", label: "contractor 2", sub: "AltaTensão Eng.", x: 630 },
  ];

  const rowH = 44;
  const topY = 58;
  const height = Math.max(290, topY + events.length * rowH + 30);
  svg.setAttribute("viewBox", `0 0 760 ${height}`);
  svg.style.height = `${height}px`;

  let html = `
    <defs>
      ${Object.entries(PERF_COLORS)
        .map(
          ([k, col]) => `
        <marker id="arrow-${k}" viewBox="0 0 10 10" refX="8" refY="5" markerWidth="6" markerHeight="6" orient="auto-start-reverse">
          <path d="M 0 1 L 10 5 L 0 9 z" fill="${col}" />
        </marker>`
        )
        .join("")}
    </defs>
  `;

  // Lifelines
  lanes.forEach((l) => {
    html += `
      <rect x="${l.x - 78}" y="8" width="156" height="40" rx="8" fill="#131c31" stroke="#334155" />
      <text x="${l.x}" y="25" text-anchor="middle" fill="#e2e8f0" font-size="12" font-weight="700">${l.label}</text>
      <text x="${l.x}" y="40" text-anchor="middle" fill="#94a3b8" font-size="10">${l.sub}</text>
      <line x1="${l.x}" y1="48" x2="${l.x}" y2="${height - 12}" stroke="#334155" stroke-dasharray="5 5" stroke-width="1.5" />
    `;
  });

  // Message arrows
  events.forEach((ev, idx) => {
    const fromLane = lanes.find((l) => l.id === ev.sender) || lanes[0];
    const toLane = lanes.find((l) => l.id === ev.target) || lanes[1];
    const y = topY + idx * rowH + 22;
    const col = PERF_COLORS[ev.performative] || "#06b6d4";
    const x1 = fromLane.x;
    const x2 = toLane.x;
    const dir = x2 > x1 ? 1 : -1;
    const lineEnd = x2 - dir * 6;
    const midX = (x1 + x2) / 2;

    let label = ev.performative;
    if (ev.performative === "propose" && ev.metadata && ev.metadata.cost_formatted) {
      label += ` (${ev.metadata.cost_formatted})`;
    }

    const isSel = selectedSeq === ev.seq;
    html += `
      <g class="seq-arrow" data-seq="${ev.seq}" style="cursor:pointer">
        ${isSel ? `<rect x="${Math.min(x1, x2) + 8}" y="${y - 22}" width="${Math.abs(x2 - x1) - 16}" height="28" rx="5" fill="rgba(6,182,212,0.12)" />` : ""}
        <line x1="${x1}" y1="${y}" x2="${lineEnd}" y2="${y}" stroke="${col}" stroke-width="${isSel ? 3 : 2.2}" marker-end="url(#arrow-${ev.performative})" />
        <rect x="${midX - label.length * 3.6 - 8}" y="${y - 19}" width="${label.length * 7.2 + 16}" height="16" rx="4" fill="#070b14" stroke="${col}" stroke-opacity="0.55" />
        <text x="${midX}" y="${y - 8}" text-anchor="middle" fill="${col}" font-size="10.5" font-family="Cascadia Code, monospace" font-weight="700">${label}</text>
      </g>
    `;
  });

  svg.innerHTML = html;
  svg.querySelectorAll(".seq-arrow").forEach((g) => {
    g.addEventListener("click", () => {
      const seq = Number(g.dataset.seq);
      const ev = allEvents.find((e) => e.seq === seq);
      if (ev) selectEvent(ev);
    });
  });
}

function renderChatFeed() {
  const feed = el("chat-feed");
  el("msg-count").textContent = `${allEvents.length} msgs`;

  if (!allEvents.length) {
    feed.innerHTML = `<div class="empty-state">Nenhuma mensagem FIPA-ACL trocada ainda.</div>`;
    return;
  }

  feed.innerHTML = allEvents
    .map((ev) => {
      const col = PERF_COLORS[ev.performative] || "#06b6d4";
      const selClass = selectedSeq === ev.seq ? "selected" : "";
      return `
        <div class="chat-msg ${selClass}" data-seq="${ev.seq}" style="border-left-color:${col}">
          <div class="chat-msg-top">
            <span class="perf-badge perf-${ev.performative}">${ev.performative}</span>
            <span class="mono" style="color:#64748b">${ev.conversationId} • #${ev.seq}</span>
          </div>
          <div class="chat-route">${ev.sender} ➔ ${ev.target}</div>
          <div class="chat-content">${ev.content}</div>
        </div>
      `;
    })
    .join("");

  feed.querySelectorAll(".chat-msg").forEach((card) => {
    card.addEventListener("click", () => {
      const seq = Number(card.dataset.seq);
      const ev = allEvents.find((e) => e.seq === seq);
      if (ev) {
        selectedConvId = ev.conversationId;
        el("conv-selector").value = selectedConvId;
        selectEvent(ev);
        renderSequenceDiagram();
      }
    });
  });

  feed.scrollTop = feed.scrollHeight;
}

function selectEvent(ev) {
  selectedSeq = ev.seq;
  el("insp-id").textContent = `ACL #${ev.seq} (${ev.fipaName})`;
  const envelope = {
    performative: ev.fipaName,
    sender: ev.sender,
    receiver: ev.target,
    "conversation-id": ev.conversationId,
    protocol: ev.protocol,
    ontology: ev.ontology,
    content: ev.content,
    params: ev.metadata,
  };
  el("insp-body").textContent = JSON.stringify(envelope, null, 2);
  renderChatFeed();
}

function renderAll() {
  // Update conversation selector
  const convIds = [...new Set(allEvents.map((e) => e.conversationId))];
  const sel = el("conv-selector");
  const prev = selectedConvId;
  sel.innerHTML = convIds.length
    ? convIds.map((id) => `<option value="${id}">${id}</option>`).join("")
    : `<option value="">Sem negociações</option>`;
  if (prev && convIds.includes(prev)) {
    sel.value = prev;
  } else if (convIds.length) {
    selectedConvId = convIds[convIds.length - 1];
    sel.value = selectedConvId;
  }

  // Stats
  el("stat-total-neg").textContent = allResults.length;
  const totalSavings = allResults.reduce((acc, r) => {
    if (r.runnerUpCost > r.winningCost && r.winningCost > 0) {
      return acc + (r.runnerUpCost - r.winningCost);
    }
    return acc;
  }, 0);
  el("stat-savings").textContent = formatBRL(totalSavings);

  renderSequenceDiagram();
  renderChatFeed();
}

async function pollState() {
  try {
    const res = await fetch(`/api/state?after=${lastSeq}`);
    if (!res.ok) return;
    const data = await res.json();

    // Update DF & contractor job counts
    if (data.contractors) {
      el("df-list").innerHTML = data.contractors
        .map(
          (c) => `
          <div class="df-item">
            <strong>${c.name}</strong>
            <span>${c.specialty} • ${c.certifications}</span>
          </div>`
        )
        .join("");

      data.contractors.forEach((c) => {
        const j = el(`jobs-${c.name}`);
        if (j) j.textContent = c.completedJobs;
      });
    }

    if (data.results) {
      allResults = data.results;
    }

    if (data.events && data.events.length > 0) {
      data.events.forEach((ev) => {
        allEvents.push(ev);
        lastSeq = Math.max(lastSeq, ev.seq);
        selectedConvId = ev.conversationId;
        el("active-conv-badge").textContent = ev.conversationId;
        animateWirePulse(ev);
        updateGridFromEvent(ev);
        selectedSeq = ev.seq;
      });
      renderAll();
      selectEvent(allEvents[allEvents.length - 1]);
    } else if (allResults.length > 0) {
      el("stat-total-neg").textContent = allResults.length;
    }
  } catch (err) {
    // Ignore transient poll errors
  }
}

setInterval(pollState, 250);
pollState();
