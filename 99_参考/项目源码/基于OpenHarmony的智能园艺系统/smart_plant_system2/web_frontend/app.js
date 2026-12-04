/**
 * app.js — 智慧植物系统 v2.0 前端主逻辑
 * Agent 管道动画、决策历史、记忆状态可视化
 */
'use strict';

const wsHost = window.location.hostname || 'localhost';
const wsUrl  = `ws://${wsHost}:8765`;
let ws;

let mediaRecorder = null;
let audioChunks   = [];
let lastImageBase64 = '';
let trendChart    = null;
let pendingConfirmId = null;

// ── 检测图片资源 ──────────────────────────────────────────────
const HEALTHY_IMAGES = ['p151', 'p152', 'p153', 'p154', 'p155'];
const DETECTION_IMAGE_DIR = 'plant_disease_image';
const DISEASE_LABELS = {
    powdery_mildew: '白粉病',
    black_spot: '黑斑病',
    anthracnose: '炭疽病',
    red_spider: '红蜘蛛',
    aphid: '蚜虫',
    root_rot: '根腐病',
    gray_mold: '灰霉病',
    sunburn: '日灼病',
    iron_deficiency: '缺铁性黄化',
    potassium_deficiency: '缺钾性焦边'
};

const trendData = { labels: [], temp: [], moisture: [], humidity: [] };
const MAX_TREND = 60;
const agentStats = { llm: 0, alert: 0, care: 0, skip: 0, exec: 0 };
const DECISION_HISTORY_STORAGE_KEY = 'smart-plant:homepage-decision-history';
const MAX_DECISION_HISTORY = 10;

// ── DOM ──────────────────────────────────────────────────────
const $ = id => document.getElementById(id);

const els = {
    temp:          $('temp'),
    moisture:      $('moisture'),
    humidity:      $('humidity'),
    light:         $('light'),
    tempBar:       $('temp-bar'),
    moistureBar:   $('moisture-bar'),
    humidityBar:   $('humidity-bar'),
    lightBar:      $('light-bar'),
    chatHistory:   $('chat-history'),
    chatInput:     $('chat-input'),
    sendBtn:       $('send-btn'),
    recordBtn:     $('record-btn'),
    status:        $('connection-status'),
    clock:         $('clock'),
    logTerminal:   $('log-terminal'),
    detImage:      $('detection-image'),
    camPlaceholder:$('cam-placeholder'),
    detInfo:       $('detection-info'),
    musicStatus:   $('music-status'),
    waterStatus:   $('water-status'),
    currentDec:    $('current-decision'),
    decFeed:       $('decisions-feed'),
    statLlm:       $('stat-llm'),
    statAlert:     $('stat-alert'),
    statCare:      $('stat-care'),
    statSkip:      $('stat-skip'),
    statExec:      $('stat-exec'),
    confirmModal:  $('agent-confirm-modal'),
    confirmMsg:    $('agent-confirm-msg'),
    confirmYes:    $('agent-confirm-yes'),
    confirmNo:     $('agent-confirm-no'),
    memDotDb:      $('mem-dot-db'),
    memDotRag:     $('mem-dot-rag'),
    memDotAgent:   $('mem-dot-agent'),
    memAgentMode:  $('mem-agent-mode'),
    memRecords:    $('mem-records'),
    memRecordsVal: $('mem-records-val'),
    scenarioGroup: $('scenario-group'),
    scenarioLabel: $('scenario-label'),
    scenarioDesc:  $('scenario-desc'),
};

// ── 初始化 ────────────────────────────────────────────────────
function init() {
    restoreDecisionHistory();
    connectWebSocket();
    startClock();
    setupEventListeners();
    initTrendChart();
    setupConfirmDialog();
}

// ── 趋势图 ────────────────────────────────────────────────────
function initTrendChart() {
    const canvas = $('trend-chart');
    if (!canvas || typeof Chart === 'undefined') return;
    trendChart = new Chart(canvas.getContext('2d'), {
        type: 'line',
        data: {
            labels: trendData.labels,
            datasets: [
                { label: 'Temp°C', data: trendData.temp,     borderColor: '#ff6655', backgroundColor: 'rgba(255,102,85,.06)', tension: 0.3, pointRadius: 0, borderWidth: 1.5 },
                { label: 'Soil%',  data: trendData.moisture, borderColor: '#33aaff', backgroundColor: 'rgba(51,170,255,.06)',  tension: 0.3, pointRadius: 0, borderWidth: 1.5 },
                { label: 'Hum%',   data: trendData.humidity, borderColor: '#00f3ff', backgroundColor: 'rgba(0,243,255,.06)',   tension: 0.3, pointRadius: 0, borderWidth: 1.5 },
            ]
        },
        options: {
            animation: false,
            responsive: true,
            maintainAspectRatio: false,
            plugins: { legend: { labels: { color: '#a0b4c8', font: { size: 9 }, boxWidth: 12, padding: 8 } } },
            scales: {
                x: { ticks: { color: '#506070', maxTicksLimit: 5, font: { size: 8 } }, grid: { color: 'rgba(255,255,255,.03)' } },
                y: { ticks: { color: '#506070', font: { size: 8 } }, grid: { color: 'rgba(255,255,255,.03)' } }
            }
        }
    });
}

function pushTrendPoint(data) {
    if (!trendChart || !data) return;
    const lbl = new Date().toLocaleTimeString('zh-CN', { hour12: false });
    trendData.labels.push(lbl);
    trendData.temp.push(data.air_temp     ?? null);
    trendData.moisture.push(data.soil_moisture ?? null);
    trendData.humidity.push(data.air_humidity  ?? null);
    if (trendData.labels.length > MAX_TREND) {
        ['labels','temp','moisture','humidity'].forEach(k => trendData[k].shift());
    }
    trendChart.update('none');
}

// ── WebSocket ─────────────────────────────────────────────────
function connectWebSocket() {
    ws = new WebSocket(wsUrl);
    ws.onopen  = () => {
        updateStatus(true);
        log('已连接到服务器');
        ws.send(JSON.stringify({ type: 'get_state' }));
    };
    ws.onclose = () => { updateStatus(false); log('连接断开，3s后重连...'); setTimeout(connectWebSocket, 3000); };
    ws.onerror = () => log('[ERROR] WebSocket 连接异常');
    ws.onmessage = ev => {
        if (ev.data instanceof Blob) { playAudioResponse(ev.data); return; }
        try { handleMessage(JSON.parse(ev.data)); }
        catch (e) { console.error('Parse error:', e); }
    };
}

// ── 消息路由 ──────────────────────────────────────────────────
function handleMessage(msg) {
    switch (msg.type) {
        case 'init_state':
        case 'state_update':
            if (msg.data) {
                if (msg.data.sensor)    { updateSensorData(msg.data.sensor); pushTrendPoint(msg.data.sensor); }
                if (msg.data.detection) { updateDetection(msg.data.detection); }
                if (Array.isArray(msg.data.agent_decisions) && msg.data.agent_decisions.length) {
                    syncDecisionSnapshot(msg.data.agent_decisions);
                }
            }
            break;

        case 'sensor_update':
            updateSensorData(msg.data);
            pushTrendPoint(msg.data);
            break;

        case 'detection_update':
            updateDetection(msg.data);
            break;

        case 'chat_message':
            addChat(msg.data.ai, 'ai');
            break;

        case 'voice_recognized':
            log(`🎤 识别: "${msg.text}"`);
            break;

        case 'music_status':
            updateMusicStatus(msg.data);
            break;

        // ── Agent 消息 ────────────────────────────────────────
        case 'agent_status':
            if (msg.data) animateNode(msg.data.active_node, msg.data.status);
            break;

        case 'agent_care_advice': {
            agentStats.llm++; agentStats.care++;
            updateStats();
            const txt  = (msg.data && msg.data.advice) || '(养护建议)';
            const mode = (msg.data && msg.data.mode)   || 'llm';
            const eventKey = msg.data && msg.data.event_id ? String(msg.data.event_id) : '';
            const source = normalizeOutputSource(msg.data && msg.data.input_source);
            if (!shouldApplyDecision(eventKey, 'care', source)) break;
            animateRoute(['sensing', 'supervisor', 'care']);
            rememberDecision(eventKey, 'care', source);
            setCurrentDecision('care', `🌱 CARE [${mode}]`, txt, '#33aaff', eventKey, buildRichDecisionHtml(msg.data, txt), source);
            log(`[CARE] ${txt.slice(0, 80)}`);
            break;
        }

        case 'agent_alert': {
            agentStats.llm++; agentStats.alert++;
            updateStats();
            const sev = (msg.data && msg.data.severity) || '';
            const txt = (msg.data && (msg.data.advice || msg.data.message)) || '(病虫害告警)';
            const eventKey = msg.data && msg.data.event_id ? String(msg.data.event_id) : '';
            const source = normalizeOutputSource(msg.data && msg.data.input_source);
            if (!shouldApplyDecision(eventKey, 'alert', source)) break;
            animateRoute(['sensing', 'supervisor', 'alert']);
            rememberDecision(eventKey, 'alert', source);
            setCurrentDecision('alert', `🚨 ALERT [${sev}]`, txt, '#ff3333', eventKey, buildRichDecisionHtml(msg.data, txt), source);
            log(`[ALERT] ${sev}: ${txt.slice(0, 80)}`);
            if (msg.data && msg.data.require_confirmation) {
                showConfirmation(msg.data.confirmation_id || 'pending', `⚠️ 检测到病害: ${txt}`);
            }
            break;
        }

        case 'agent_fast_action': {
            agentStats.exec++;
            updateStats();
            const txt = (msg.data && msg.data.message) || '自动执行';
            const eventKey = msg.data && msg.data.event_id ? String(msg.data.event_id) : '';
            const source = normalizeOutputSource(msg.data && msg.data.input_source);
            if (!shouldApplyDecision(eventKey, 'exec', source)) break;
            animateRoute(['sensing', 'execution']);
            rememberDecision(eventKey, 'exec', source);
            setCurrentDecision('exec', '⚡ FAST PATH', txt, '#ff9900', eventKey, buildRichDecisionHtml(msg.data, txt), source);
            log(`[FAST PATH] ${txt}`);
            break;
        }

        case 'agent_execution_result': {
            agentStats.llm++; agentStats.alert++; agentStats.exec++;
            updateStats();
            const txt = (msg.data && (msg.data.message || msg.data.advice)) || '已执行联合处置';
            const sev = (msg.data && msg.data.severity) || '';
            const eventKey = msg.data && msg.data.event_id ? String(msg.data.event_id) : '';
            const source = normalizeOutputSource(msg.data && msg.data.input_source);
            if (!shouldApplyDecision(eventKey, 'exec', source)) break;
            animateRoute(['sensing', 'supervisor', 'alert', 'execution']);
            rememberDecision(eventKey, 'exec', source);
            setCurrentDecision('exec', `🚨 ALERT + ⚡ EXECUTE${sev ? ` [${sev}]` : ''}`, txt, '#ff9900', eventKey, buildRichDecisionHtml(msg.data, txt), source);
            log(`[EXECUTE] ${txt.slice(0, 80)}`);
            break;
        }

        case 'agent_skip': {
            agentStats.skip++;
            updateStats();
            const reason = (msg.data && msg.data.reason) || '状态正常';
            const mode   = (msg.data && msg.data.mode)   || 'rule';
            const eventKey = msg.data && msg.data.event_id ? String(msg.data.event_id) : '';
            const source = normalizeOutputSource(msg.data && msg.data.input_source);
            if (!shouldApplyDecision(eventKey, 'skip', source)) break;
            animateRoute(['sensing', 'supervisor', 'skip']);
            rememberDecision(eventKey, 'skip', source);
            setCurrentDecision('skip', '⏭ SKIP', reason, '#607080', eventKey, buildRichDecisionHtml(msg.data, reason), source);
            // skip不加入历史，只更新当前状态栏
            log(`[SKIP] ${reason}`);
            break;
        }

        case 'agent_confirmation_required':
            showConfirmation(msg.data.confirmation_id, msg.data.message);
            log(`[CONFIRM] ${msg.data.message}`);
            break;

        case 'rule_updated':
        case 'rule_learned': {
            const rules = (msg.data && msg.data.updated_rules) || [];
            const ruleStr = rules.map(r => `${r.key || r.rule_name}=${r.value || r.new_value}`).join(', ');
            setCurrentDecision('rule', '📚 LEARNING', `规则更新: ${ruleStr || '阈值已调整'}`, '#cc88ff', 'learning');
            log(`[LEARNING] ${ruleStr || '规则更新'}`);
            break;
        }

        case 'system_status':
            handleSystemStatus(msg.data);
            break;

        case 'sensor_history':
            if (Array.isArray(msg.data)) msg.data.forEach(d => pushTrendPoint(d));
            break;

        case 'plant_type_ack':
            log(`[Plant] ${msg.message || '植物类型已更新'}`);
            break;
    }
}

// ── Agent 节点动画 ────────────────────────────────────────────
const NODE_IDS = ['sensing','supervisor','care','alert','execution','skip'];
let _routeTimer = null;

function setAllNodesIdle() {
    NODE_IDS.forEach(n => setNodeClass(n, 'idle'));
}

function setNodeClass(name, cls) {
    const el = $(`node-${name}`);
    if (!el) return;
    el.className = el.className.replace(/\b(active|dim|idle)\b/g, '').trim() + ` ${cls}`;
}

function animateRoute(route) {
    if (_routeTimer) { clearTimeout(_routeTimer); setAllNodesIdle(); }
    route.forEach((name, i) => {
        setTimeout(() => {
            route.slice(0, i).forEach(prev => setNodeClass(prev, 'dim'));
            setNodeClass(name, 'active');
        }, i * 320);
    });
    _routeTimer = setTimeout(setAllNodesIdle, route.length * 320 + 2400);
}

function animateNode(name, status) {
    if (!name) { setAllNodesIdle(); return; }
    NODE_IDS.forEach(n => setNodeClass(n, n === name ? (status === 'error' ? 'active' : 'active') : 'dim'));
}

// ── 决策显示 ──────────────────────────────────────────────────
const TYPE_COLORS = { care: '#33aaff', alert: '#ff3333', exec: '#ff9900', skip: '#607080', rule: '#cc88ff' };
const DECISION_PRIORITY = { skip: 0, care: 1, exec: 2, alert: 2, rule: 3 };

// 决策历史显示上一次结果，当前结果在下一次决策到来时才入历史
let _currentDecision = null;  // { eventKey, entries: { source: { type, label, text, color, richHtml, source, time } } }
const diseaseEventKeys = new Set();
const decisionState = new Map();
let decisionHistory = [];

function rememberDiseaseEvent(data) {
    const eventKey = data && data.event_id ? String(data.event_id) : '';
    if (!eventKey) return;
    diseaseEventKeys.add(eventKey);
    setTimeout(() => diseaseEventKeys.delete(eventKey), 30000);
}

function normalizeOutputSource(source) {
    if (source === 'detection_update') return 'detect';
    if (source === 'sensor_update') return 'sensor';
    return 'general';
}

function describeOutputSource(source) {
    if (source === 'detect') return 'DETECT';
    if (source === 'sensor') return 'SENSOR';
    return 'GENERAL';
}

function getDecisionStateKey(eventKey, source = 'general') {
    return eventKey ? `${eventKey}:${source}` : '';
}

function shouldApplyDecision(eventKey, type, source = 'general') {
    if (!eventKey || !type) return true;
    if (type === 'skip' && diseaseEventKeys.has(eventKey) && source === 'detect') return false;
    const current = decisionState.get(getDecisionStateKey(eventKey, source));
    if (!current) return true;
    return (DECISION_PRIORITY[type] || 0) >= (DECISION_PRIORITY[current] || 0);
}

function rememberDecision(eventKey, type, source = 'general') {
    if (!eventKey || !type) return;
    const stateKey = getDecisionStateKey(eventKey, source);
    const current = decisionState.get(stateKey);
    if (!current || (DECISION_PRIORITY[type] || 0) >= (DECISION_PRIORITY[current] || 0)) {
        decisionState.set(stateKey, type);
        setTimeout(() => {
            if (decisionState.get(stateKey) === type) decisionState.delete(stateKey);
        }, 30000);
    }
}

function escapeHtml(text) {
    return String(text || '')
        .replace(/&/g, '&amp;')
        .replace(/</g, '&lt;')
        .replace(/>/g, '&gt;')
        .replace(/"/g, '&quot;')
        .replace(/'/g, '&#39;');
}

function buildMemoryIndicatorHtml(memoryUsage = {}) {
    const items = [
        ['情景记忆', memoryUsage.episodic],
        ['语义记忆', memoryUsage.semantic],
        ['程序记忆', memoryUsage.procedural],
    ];
    return items.map(([label, active]) => {
        const bg = active ? 'rgba(0,243,255,.14)' : 'rgba(96,112,128,.14)';
        const border = active ? '#00f3ff55' : '#50607055';
        const color = active ? '#00f3ff' : '#708090';
        return `<span style="display:inline-flex;align-items:center;gap:4px;padding:2px 8px;border:1px solid ${border};border-radius:999px;background:${bg};color:${color};font-size:10px;line-height:1.6;"><span style="width:6px;height:6px;border-radius:50%;background:${color};display:inline-block;"></span>${label}</span>`;
    }).join('');
}

function buildRichDecisionHtml(data, fallbackText) {
    const trend = data && data.trend_summary ? String(data.trend_summary).trim() : '';
    const knowledge = data && data.knowledge_reference ? String(data.knowledge_reference).trim() : '';
    const execution = data && data.execution_summary ? String(data.execution_summary).trim() : '';
    const advice = fallbackText || (data && (data.advice || data.message || data.reason)) || '';
    const memoryUsage = (data && data.memory_usage) || {};
    const sections = [];
    if (trend) sections.push(['历史趋势分析', trend]);
    if (knowledge) sections.push(['专业知识引用', knowledge]);
    if (advice) sections.push(['具体操作建议', advice]);
    if (execution) sections.push(['执行动作', execution]);
    const body = sections.map(([title, content]) => `
        <div style="margin-top:6px;">
            <div style="font-size:10px;color:#7ccde6;letter-spacing:.04em;">${escapeHtml(title)}</div>
            <div style="color:var(--text-color);margin-top:2px;line-height:1.65;">${escapeHtml(content)}</div>
        </div>
    `).join('');
    return `
        <div style="display:flex;flex-direction:column;gap:6px;">
            <div style="display:flex;flex-wrap:wrap;gap:6px;">${buildMemoryIndicatorHtml(memoryUsage)}</div>
            ${body || `<div style="color:var(--text-color);line-height:1.65;">${escapeHtml(advice || '等待决策输出')}</div>`}
        </div>
    `;
}

function archiveCurrentDecision() {
    if (!_currentDecision || !_currentDecision.entries) return;
    const archived = Object.values(_currentDecision.entries)
        .filter(Boolean)
        .map(item => ({
            type: item.type,
            text: item.text,
            mode: `${item.label} · ${describeOutputSource(item.source)}`,
            time: new Date().toLocaleTimeString('zh-CN', { hour12: false }),
            eventKey: _currentDecision.eventKey || ''
        }));
    if (archived.length) mergeDecisionHistory(archived);
}

function renderCurrentDecisionEntries(entries) {
    const ordered = Object.values(entries || {})
        .filter(Boolean)
        .sort((a, b) => (DECISION_PRIORITY[b.type] || 0) - (DECISION_PRIORITY[a.type] || 0) || (b.time || 0) - (a.time || 0));
    if (!ordered.length) {
        els.currentDec.innerHTML = '<span style="opacity:.4;font-size:10px">STANDBY — 等待传感器数据...</span>';
        return;
    }
    const accent = ordered[0].color || TYPE_COLORS[ordered[0].type] || '#00f3ff';
    els.currentDec.style.borderLeftColor = accent;
    els.currentDec.style.color = accent;
    els.currentDec.innerHTML = ordered.map((item, index) => `
        <div style="${index ? 'margin-top:10px;padding-top:10px;border-top:1px solid rgba(0,243,255,.12);' : ''}">
            <div style="display:flex;justify-content:space-between;align-items:center;gap:8px;">
                <strong style="font-family:'Orbitron',sans-serif;font-size:8px;letter-spacing:.08em">${item.label}</strong>
                <span style="font-size:10px;color:#607080;font-family:'Share Tech Mono',monospace;">${describeOutputSource(item.source)}</span>
            </div>
            <div style="margin-top:6px;color:var(--text-color)">${item.richHtml || escapeHtml(item.text)}</div>
        </div>
    `).join('');
}

function setCurrentDecision(type, label, text, color, eventKey = '', richHtml = '', source = 'general') {
    if (!els.currentDec) return;
    if (_currentDecision && _currentDecision.eventKey && eventKey && _currentDecision.eventKey !== eventKey) {
        archiveCurrentDecision();
        _currentDecision = null;
    }
    if (type === 'rule') {
        renderCurrentDecisionEntries({
            general: { type, label, text, color: color || TYPE_COLORS[type] || '#00f3ff', richHtml, source: 'general', time: Date.now() }
        });
        _currentDecision = null;
        return;
    }
    if (!_currentDecision || _currentDecision.eventKey !== eventKey) {
        _currentDecision = { eventKey: eventKey || '', entries: {} };
    }
    _currentDecision.entries[source] = {
        type,
        label,
        text,
        color: color || TYPE_COLORS[type] || '#00f3ff',
        richHtml,
        source,
        time: Date.now()
    };
    renderCurrentDecisionEntries(_currentDecision.entries);
}

function renderCurrentDecision(type, label, text, color, richHtml = '') {
    renderCurrentDecisionEntries({
        general: { type, label, text, color: color || TYPE_COLORS[type] || '#00f3ff', richHtml, source: 'general', time: Date.now() }
    });
}

const TYPE_ICONS = { care: '🌱', alert: '🚨', exec: '⚡', skip: '⏭', rule: '📚' };
function normalizeDecisionEntry(entry) {
    if (!entry || !entry.type || !entry.text) return null;
    return {
        type: entry.type,
        text: entry.text,
        mode: entry.mode || '',
        time: entry.time || '',
        eventKey: entry.eventKey ? String(entry.eventKey) : ''
    };
}

function getDecisionEntryKey(entry) {
    return [entry.type || '', entry.text || '', entry.time || ''].join('::');
}

function commitDecisionHistory(entries) {
    decisionHistory = entries.slice(0, MAX_DECISION_HISTORY);
    persistDecisionHistory();
    renderDecisionHistory();
}

function mergeDecisionHistory(entries) {
    const merged = [];
    const seen = new Set();
    [...entries, ...decisionHistory]
        .map(normalizeDecisionEntry)
        .filter(Boolean)
        .forEach(entry => {
            const key = getDecisionEntryKey(entry);
            if (seen.has(key)) return;
            seen.add(key);
            merged.push(entry);
        });
    commitDecisionHistory(merged);
}

function restoreDecisionHistory() {
    try {
        const raw = localStorage.getItem(DECISION_HISTORY_STORAGE_KEY);
        const parsed = raw ? JSON.parse(raw) : [];
        decisionHistory = Array.isArray(parsed)
            ? parsed.map(normalizeDecisionEntry).filter(Boolean).slice(0, MAX_DECISION_HISTORY)
            : [];
    } catch (_) {
        decisionHistory = [];
    }
    renderDecisionHistory();
}

function persistDecisionHistory() {
    try {
        localStorage.setItem(
            DECISION_HISTORY_STORAGE_KEY,
            JSON.stringify(decisionHistory.slice(0, MAX_DECISION_HISTORY))
        );
    } catch (_) {
        // ignore storage failures
    }
}

function createDecisionCard(entry) {
    const type = entry.type || 'skip';
    const c = TYPE_COLORS[type] || '#00f3ff';
    const icon = TYPE_ICONS[type] || '●';
    const div = document.createElement('div');
    div.className = 'decision-card';
    div.style.borderLeftColor = c;
    div.innerHTML = `
        <div class="dc-header">
            <span style="color:${c}">${icon} ${type.toUpperCase()}</span>
            <span class="dc-mode">${entry.mode || ''}</span>
            <span class="dc-time">${entry.time || ''}</span>
        </div>
        <div class="dc-body">${entry.text || ''}</div>
    `;
    return div;
}

function renderDecisionHistory() {
    if (!els.decFeed) return;
    els.decFeed.innerHTML = '';
    if (!decisionHistory.length) {
        const placeholder = document.createElement('div');
        placeholder.style.opacity = '.3';
        placeholder.style.fontSize = '10px';
        placeholder.style.padding = '4px';
        placeholder.style.textAlign = 'center';
        placeholder.textContent = '— 决策历史 —';
        els.decFeed.appendChild(placeholder);
        return;
    }
    const fragment = document.createDocumentFragment();
    decisionHistory.forEach(entry => fragment.appendChild(createDecisionCard(entry)));
    els.decFeed.appendChild(fragment);
}

function syncDecisionSnapshot(entries) {
    const normalized = Array.isArray(entries)
        ? entries.map(normalizeDecisionEntry).filter(Boolean)
        : [];
    if (!normalized.length) return;

    const [currentEntry, ...historyEntries] = normalized;
    _currentDecision = {
        eventKey: currentEntry.eventKey || '',
        entries: {
            general: {
                type: currentEntry.type,
                label: currentEntry.mode || currentEntry.type,
                text: currentEntry.text,
                color: TYPE_COLORS[currentEntry.type] || '#00f3ff',
                richHtml: '',
                source: 'general',
                time: Date.now()
            }
        }
    };
    renderCurrentDecisionEntries(_currentDecision.entries);
    mergeDecisionHistory(historyEntries);
}

function addDecisionCard(type, text, mode) {
    const entry = {
        type,
        text,
        mode,
        time: new Date().toLocaleTimeString('zh-CN', { hour12: false })
    };
    mergeDecisionHistory([entry]);
}

// ── 传感器数据 ────────────────────────────────────────────────
function updateSensorData(data) {
    if (!data) return;
    const fmt = (v, d = 1) => v !== undefined && v !== null ? Number(v).toFixed(d) : '--';

    if (els.temp)     els.temp.textContent     = fmt(data.air_temp);
    if (els.moisture) els.moisture.textContent = fmt(data.soil_moisture);
    if (els.humidity) els.humidity.textContent = fmt(data.air_humidity);
    if (els.light)    els.light.textContent    = data.light_intensity !== undefined ? Math.round(data.light_intensity) : '--';

    if (data.air_temp      !== undefined && els.tempBar)     els.tempBar.style.width     = `${Math.min(data.air_temp * 2, 100)}%`;
    if (data.soil_moisture !== undefined && els.moistureBar) els.moistureBar.style.width = `${Math.min(data.soil_moisture, 100)}%`;
    if (data.air_humidity  !== undefined && els.humidityBar) els.humidityBar.style.width = `${Math.min(data.air_humidity, 100)}%`;
    if (data.light_intensity !== undefined && els.lightBar)  els.lightBar.style.width    = `${Math.min(data.light_intensity / 10, 100)}%`;

    if (data.watering !== undefined && els.waterStatus) {
        els.waterStatus.textContent = data.watering ? 'PUMP: ON' : 'PUMP: OFF';
        els.waterStatus.style.color = data.watering ? '#00f3ff' : '';
    }

    if (data.scenario && els.scenarioLabel) {
        if (els.scenarioGroup) els.scenarioGroup.style.display = '';
        els.scenarioLabel.textContent = data.scenario;
        if (els.scenarioDesc) els.scenarioDesc.textContent = data.scene_desc || '';
    }
}

// ── 检测结果 ──────────────────────────────────────────────────
function updateDetection(data) {
    if (!data) return;
    const dets = Array.isArray(data.detections) ? data.detections : [];
    const firstDetection = dets[0] || null;
    const scenarioText = `${data.scenario || ''}${data.scene_desc || ''}`;
    const diseaseLike = Boolean(
        firstDetection || data.disease_type || /病|虫|powdery|spot|anthracnose|spider|aphid|rot|mold/i.test(scenarioText)
    );
    const isDisease = diseaseLike && dets.length > 0;

    if (isDisease) rememberDiseaseEvent(data);

    if (els.camPlaceholder) {
        els.camPlaceholder.style.display = 'none';
    }
    if (els.detImage) {
        els.detImage.style.display = 'block';
    }

    if (!isDisease) {
        lastImageBase64 = '';
        showHealthyDetection();
        return;
    }

    const diseaseClass = firstDetection?.class || data.disease_type || 'unknown';
    const diseaseName = DISEASE_LABELS[diseaseClass] || diseaseClass;
    const confidence = Number(firstDetection?.confidence ?? data.confidence ?? 0);

    if (data.image_base64) {
        lastImageBase64 = data.image_base64;
        if (els.detImage) {
            els.detImage.src = `data:image/jpeg;base64,${data.image_base64}`;
        }
        if (els.detInfo) {
            els.detInfo.innerHTML = `<span style="color:#ff6666">⚠️ ${diseaseName} · ${Math.round(confidence * 100)}%</span>`;
        }
        return;
    }

    showSampleDiseaseImage(diseaseName, confidence);
}

function getRandomHealthyImage() {
    const index = Math.floor(Math.random() * HEALTHY_IMAGES.length);
    return HEALTHY_IMAGES[index];
}

function getDetectionImagePath(imageName) {
    return `${DETECTION_IMAGE_DIR}/${imageName}.jpg`;
}

function showHealthyDetection() {
    const imageName = getRandomHealthyImage();
    if (els.detImage) {
        els.detImage.src = getDetectionImagePath(imageName);
    }
    if (els.detInfo) {
        els.detInfo.innerHTML = '<span style="color:#33ff66">✓ NORMAL</span>';
    }
}

function showSampleDiseaseImage(diseaseName, confidence) {
    const imageName = getRandomHealthyImage();
    if (els.detImage) {
        els.detImage.src = getDetectionImagePath(imageName);
    }
    if (els.detInfo) {
        els.detInfo.innerHTML = `<span style="color:#ff6666">⚠️ ${diseaseName} · ${Math.round(confidence * 100)}%</span><span style="color:#8098b0"> · 示例图</span>`;
    }
}

// ── 聊天 ─────────────────────────────────────────────────────
function addChat(text, sender) {
    if (!text || !els.chatHistory) return;
    const div = document.createElement('div');
    div.className = `message ${sender}`;
    div.textContent = text;
    els.chatHistory.appendChild(div);
    if (els.chatHistory.children.length > 100) els.chatHistory.removeChild(els.chatHistory.firstChild);
    els.chatHistory.scrollTop = els.chatHistory.scrollHeight;
}

// ── 系统状态 ──────────────────────────────────────────────────
function handleSystemStatus(data) {
    if (!data) return;
    setMemDot('mem-dot-db',    data.db_connected    ? 'active' : 'off');
    setMemDot('mem-dot-rag',   data.embedding_ready ? 'active' : 'warn');
    setMemDot('mem-dot-agent', data.agent_enabled   ? 'active' : 'off');
    if (els.memAgentMode) els.memAgentMode.textContent = data.agent_mode || 'disabled';
    if (data.stats && data.stats.sensor_records !== undefined) {
        if (els.memRecords)    els.memRecords.style.display = '';
        if (els.memRecordsVal) els.memRecordsVal.textContent = data.stats.sensor_records;
    }
    log(`[SYS] agent=${data.agent_enabled ? data.agent_mode : 'OFF'} db=${data.db_connected ? 'ON' : 'OFF'} rag=${data.embedding_ready ? 'READY' : 'OFF'}`);
}

function setMemDot(id, state) {
    const el = $(id);
    if (el) el.className = `mem-dot ${state}`;
}

function updateStats() {
    if (els.statLlm)   els.statLlm.textContent   = agentStats.llm;
    if (els.statAlert) els.statAlert.textContent  = agentStats.alert;
    if (els.statCare)  els.statCare.textContent   = agentStats.care;
    if (els.statSkip)  els.statSkip.textContent   = agentStats.skip;
    if (els.statExec)  els.statExec.textContent   = agentStats.exec;
}

// ── 确认弹窗 ──────────────────────────────────────────────────
function setupConfirmDialog() {
    if (!els.confirmYes || !els.confirmNo) return;
    els.confirmYes.addEventListener('click', () => {
        if (pendingConfirmId && ws && ws.readyState === WebSocket.OPEN) {
            ws.send(JSON.stringify({ type: 'agent_confirmation', confirmation_id: pendingConfirmId, approved: true }));
        }
        els.confirmModal.style.display = 'none';
        pendingConfirmId = null;
    });
    els.confirmNo.addEventListener('click', () => {
        if (pendingConfirmId && ws && ws.readyState === WebSocket.OPEN) {
            ws.send(JSON.stringify({ type: 'agent_confirmation', confirmation_id: pendingConfirmId, approved: false }));
        }
        els.confirmModal.style.display = 'none';
        pendingConfirmId = null;
    });
}

function showConfirmation(id, msg) {
    if (!els.confirmModal) return;
    pendingConfirmId = id;
    els.confirmMsg.textContent = msg;
    els.confirmModal.style.display = 'flex';
}

// ── 音乐状态 ──────────────────────────────────────────────────
function updateMusicStatus(data) {
    if (!data || !els.musicStatus) return;
    if (data.is_playing) {
        els.musicStatus.textContent = `♪ ${data.current_music || 'Playing'}`;
        els.musicStatus.style.color = '#33ff66';
        els.musicStatus.style.borderColor = '#33ff66';
    } else {
        els.musicStatus.textContent = 'STOPPED';
        els.musicStatus.style.color = '';
        els.musicStatus.style.borderColor = '';
    }
}

// ── 状态 / 日志 / 时钟 ────────────────────────────────────────
function updateStatus(online) {
    if (!els.status) return;
    els.status.textContent = online ? '● ONLINE' : '● OFFLINE';
    els.status.className = `status-item ${online ? 'online' : 'offline'}`;
}

function log(msg) {
    if (!els.logTerminal) return;
    const div = document.createElement('div');
    div.textContent = `[${new Date().toLocaleTimeString('zh-CN', { hour12: false })}] ${msg}`;
    els.logTerminal.appendChild(div);
    if (els.logTerminal.children.length > 200) els.logTerminal.removeChild(els.logTerminal.firstChild);
    els.logTerminal.scrollTop = els.logTerminal.scrollHeight;
}

function startClock() {
    const tick = () => { if (els.clock) els.clock.textContent = new Date().toLocaleTimeString('zh-CN', { hour12: false }); };
    tick();
    setInterval(tick, 1000);
}

// ── 事件 ─────────────────────────────────────────────────────
function setupEventListeners() {
    if (els.sendBtn) els.sendBtn.addEventListener('click', sendChat);
    if (els.chatInput) els.chatInput.addEventListener('keydown', e => { if (e.key === 'Enter') sendChat(); });
    if (els.recordBtn) els.recordBtn.addEventListener('click', toggleRecording);
}

function sendChat() {
    const txt = els.chatInput && els.chatInput.value.trim();
    if (!txt || !ws || ws.readyState !== WebSocket.OPEN) return;
    ws.send(JSON.stringify({ type: 'chat', text: txt }));
    addChat(txt, 'user');
    els.chatInput.value = '';
}

// ── 录音 ─────────────────────────────────────────────────────
function toggleRecording() {
    if (!mediaRecorder) { startRecording(); } else { stopRecording(); }
}

function startRecording() {
    navigator.mediaDevices.getUserMedia({ audio: true })
        .then(stream => {
            mediaRecorder = new MediaRecorder(stream, { mimeType: 'audio/webm' });
            audioChunks = [];
            mediaRecorder.ondataavailable = e => audioChunks.push(e.data);
            mediaRecorder.onstop = () => {
                const blob = new Blob(audioChunks, { type: 'audio/webm' });
                if (ws && ws.readyState === WebSocket.OPEN) ws.send(blob);
                mediaRecorder = null;
                if (els.recordBtn) { els.recordBtn.textContent = '🎤 VOICE'; els.recordBtn.classList.remove('warning'); }
            };
            mediaRecorder.start();
            if (els.recordBtn) { els.recordBtn.textContent = '⏹ STOP'; els.recordBtn.classList.add('warning'); }
            log('🎤 录音中...');
        })
        .catch(e => log(`[ERROR] 麦克风: ${e.message}`));
}

function stopRecording() {
    if (mediaRecorder) { mediaRecorder.stop(); log('🎤 录音完成，发送中...'); }
}

function playAudioResponse(blob) {
    const url = URL.createObjectURL(blob);
    const audio = new Audio(url);
    audio.play()
        .then(() => { audio.onended = () => URL.revokeObjectURL(url); })
        .catch(e => log(`[Audio] ${e.message}`));
}

// ── 控制指令 ──────────────────────────────────────────────────
function changePlantType(type) {
    if (!ws || ws.readyState !== WebSocket.OPEN) return;
    ws.send(JSON.stringify({ type: 'plant_type_change', plant_type: type }));
    log(`[Plant] 切换: ${type}`);
}

function toggleManualMode(checkbox) {
    const manual = checkbox.checked;
    const lbl = $('mode-label');
    if (lbl) lbl.textContent = manual ? 'MANUAL' : 'AUTO';
    const btnOn  = $('btn-water-on');
    const btnOff = $('btn-water-off');
    if (btnOn)  btnOn.disabled  = !manual;
    if (btnOff) btnOff.disabled = !manual;
    if (ws && ws.readyState === WebSocket.OPEN) {
        ws.send(JSON.stringify({ type: 'manual_mode', enabled: manual }));
    }
}

function controlWater(action) {
    if (!ws || ws.readyState !== WebSocket.OPEN) return;
    ws.send(JSON.stringify({ type: 'water_control', action }));
    log(`[Water] ${action}`);
}

function playMusic(file) {
    if (!ws || ws.readyState !== WebSocket.OPEN) return;
    ws.send(JSON.stringify({ type: 'music_mode_control', mode: 'manual' }));
    ws.send(JSON.stringify({ type: 'play_music', music_file: file }));
}

function stopMusic() {
    if (!ws || ws.readyState !== WebSocket.OPEN) return;
    ws.send(JSON.stringify({ type: 'music_mode_control', mode: 'manual' }));
    ws.send(JSON.stringify({ type: 'stop_music' }));
}

// ── 启动 ─────────────────────────────────────────────────────
window.addEventListener('DOMContentLoaded', init);
window.addEventListener('beforeunload', () => { if (ws) ws.close(); });
