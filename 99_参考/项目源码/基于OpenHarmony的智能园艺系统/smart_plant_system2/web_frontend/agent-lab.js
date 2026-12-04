/**
 * agent-lab.js — AGENTLAB 2.0 多智能体对比实验平台
 * 连接 WS:8765 (新系统) 和 WS:8766 (旧系统)
 * 实时展示新旧系统对同一输入的处理差异
 */
'use strict';

const NEW_WS_URL = `ws://${location.hostname || 'localhost'}:8765`;
const OLD_WS_URL = `ws://${location.hostname || 'localhost'}:8766`;
const BASELINE_RULES = {
    soil_moisture_low: 30,
    soil_moisture_high: 80,
    air_temp_warn: 35,
};
const DECISION_PRIORITY = {
    skip: 0,
    fast: 1,
    care: 1,
    alert: 2,
    llm: 1,
    rule: 1,
};
const HOMEPAGE_DECISION_HISTORY_KEY = 'smart-plant:homepage-decision-history';
const HOMEPAGE_DECISION_HISTORY_LIMIT = 10;
const DISEASE_MEMORY_MAP = {
    powdery_mildew: '白粉病：剪除病叶，喷洒硫磺悬浮剂，增强通风并避免叶面长期潮湿。',
    black_spot: '黑斑病：及时清理病叶，喷施杀菌剂，并降低叶面残留水分。',
    anthracnose: '炭疽病：清除病残体，控制湿度，并喷施针对性杀菌剂。',
    red_spider: '红蜘蛛：提高湿度，冲洗叶背，并喷施杀螨剂。',
    aphid: '蚜虫：喷洒肥皂水或低毒杀虫剂，并清理虫害聚集部位。',
};

let wsNew = null, wsOld = null;
let lastOldDetection = null;  // 旧系统最新检测结果，供 generateOldOutput 使用
let lastOldSensorData = null;
let simRunning = false;
let manualSimPaused = false;
let activeDisplayEventKey = '';
let currentConfirmationId = null;
let lastLearnedDataset = null;  // 最近一次学习的数据集，用于快照测试
let pendingInput = null;
let pendingComparison = null;
let learnedRules = { ...BASELINE_RULES };
let snapshotTests = [];
const diseaseEventKeys = new Set();
const newDecisionState = new Map();
const outputState = {
    'new-output': {},
    'old-output': {},
};

// ── 7天学习数据表 (4种情况) ──────────────────────────────
const LEARNING_DATASETS = [
    {
        name: '高湿环境适应',
        desc: '连续第高湿天气，植物健康，进而调高高湿阈值',
        data: [
            {day:'Day1', soil:55, temp:24, humi:82, light:600, health:'good'},
            {day:'Day2', soil:58, temp:25, humi:85, light:550, health:'good'},
            {day:'Day3', soil:60, temp:23, humi:88, light:500, health:'good'},
            {day:'Day4', soil:56, temp:24, humi:84, light:580, health:'good'},
            {day:'Day5', soil:62, temp:26, humi:87, light:520, health:'good'},
            {day:'Day6', soil:59, temp:25, humi:86, light:540, health:'good'},
            {day:'Day7', soil:57, temp:24, humi:83, light:560, health:'good'},
        ],
        result: { soil_low: '25%', soil_high: '88%', temp_warn: '35°C', insight: '高湿环境下植物健康，调高高湿阈值至88%' }
    },
    {
        name: '干旱频发季节',
        desc: '反复出现小湿情况，植物尚健康，降低低湿阈值',
        data: [
            {day:'Day1', soil:20, temp:30, humi:35, light:900, health:'stress'},
            {day:'Day2', soil:18, temp:32, humi:32, light:950, health:'stress'},
            {day:'Day3', soil:22, temp:29, humi:38, light:880, health:'ok'},
            {day:'Day4', soil:19, temp:31, humi:34, light:920, health:'stress'},
            {day:'Day5', soil:24, temp:28, humi:40, light:860, health:'ok'},
            {day:'Day6', soil:17, temp:33, humi:30, light:980, health:'stress'},
            {day:'Day7', soil:21, temp:30, humi:36, light:910, health:'ok'},
        ],
        result: { soil_low: '20%', soil_high: '75%', temp_warn: '32°C', insight: '干旱季节调低湿度阈值20%，提前预警' }
    },
    {
        name: '温和标准环境',
        desc: '最佳生长条件，保持默认阈值',
        data: [
            {day:'Day1', soil:42, temp:26, humi:65, light:750, health:'good'},
            {day:'Day2', soil:44, temp:25, humi:63, light:780, health:'good'},
            {day:'Day3', soil:41, temp:27, humi:66, light:740, health:'good'},
            {day:'Day4', soil:45, temp:26, humi:64, light:760, health:'good'},
            {day:'Day5', soil:43, temp:25, humi:62, light:800, health:'good'},
            {day:'Day6', soil:46, temp:27, humi:67, light:720, health:'good'},
            {day:'Day7', soil:44, temp:26, humi:65, light:750, health:'good'},
        ],
        result: { soil_low: '30%', soil_high: '80%', temp_warn: '35°C', insight: '标准环境，阈值保持默认配置' }
    },
    {
        name: '循环异常检测',
        desc: '小小异常并自恢复，提高异常容忍度',
        data: [
            {day:'Day1', soil:35, temp:26, humi:70, light:700, health:'good'},
            {day:'Day2', soil:12, temp:26, humi:68, light:710, health:'stress'},
            {day:'Day3', soil:38, temp:26, humi:71, light:695, health:'good'},
            {day:'Day4', soil:90, temp:26, humi:72, light:680, health:'stress'},
            {day:'Day5', soil:36, temp:26, humi:69, light:715, health:'good'},
            {day:'Day6', soil:14, temp:26, humi:67, light:720, health:'stress'},
            {day:'Day7', soil:40, temp:26, humi:70, light:700, health:'good'},
        ],
        result: { soil_low: '15%', soil_high: '85%', temp_warn: '35°C', insight: '检测到自恢复异常，拓宽宽容度至15-85%' }
    },
];
// ── 记忆卡片详情存储 ─────────────────────────────────────────
const memDetails = {
    work: '暂无 checkpoint 信息',
    episode: '暂无情景记录',
    semantic: '尚未检索到相关知识',
    proc: '低湿阈值: 30%\n高湿阈值: 80%\n温度预警: 35°C'
};

let roundStats = { scenes: [], newLlm: 0, oldLlm: 0, newSkip: 0, newConfirm: 0, newMemHit: 0, newLatencies: [], oldLatencies: [] };
let cycleRound = 0;

// ── 总统计 ────────────────────────────────────────────────────
const stats = {
    new: { total: 0, llm: 0, skip: 0, fast: 0, alert: 0, care: 0, confirm: 0, memHit: 0, latencies: [] },
    old: { total: 0, llm: 0, rule: 0, alert: 0, latencies: [] },
};

// 实验记录
const expRecords = [];

// ── 预设实验场景 ──────────────────────────────────────────────
const SCENARIOS = [
    { id: 'normal',  icon: '🌿', name: '正常生长周期',  desc: '土壤湿度正常，无病害',    cls: 'sb-normal',
      sensor: { air_temp:26, air_humidity:65, soil_moisture:45, light_intensity:800, watering:false },
      detection: null },
    { id: 'dry',     icon: '🌵', name: '极端干旱',      desc: '土壤湿度仅5%',            cls: 'sb-dry',
      sensor: { air_temp:32, air_humidity:30, soil_moisture:5, light_intensity:900, watering:false },
      detection: null },
        { id: 'wet',     icon: '💧', name: '过湿环境',      desc: '土壤湿度90%，高湿度',     cls: 'sb-wet',
            sensor: { air_temp:24, air_humidity:88, soil_moisture:90, light_intensity:400, watering:false },
      detection: null },
    { id: 'hot',     icon: '🔥', name: '高温环境',      desc: '温度38°C，光照强',        cls: 'sb-hot',
      sensor: { air_temp:38, air_humidity:45, soil_moisture:40, light_intensity:950, watering:false },
      detection: null },
    { id: 'cold',    icon: '❄', name: '低温环境',       desc: '温度12°C，光照弱',        cls: 'sb-cold',
      sensor: { air_temp:12, air_humidity:70, soil_moisture:50, light_intensity:300, watering:false },
      detection: null },
    { id: 'disease', icon: '🦠', name: '白粉病爆发',    desc: '检测置信度0.92',          cls: 'sb-disease',
      sensor: { air_temp:24, air_humidity:78, soil_moisture:48, light_intensity:600, watering:false },
      detection: { disease_type:'powdery_mildew', confidence:0.92, detections:[{class:'powdery_mildew',confidence:0.92,bbox:[100,150,300,350]}] } },
];

const SCENE_COLORS = { normal:'#33ff66', dry:'#ff7050', wet:'#50aaff', hot:'#ff5050', cold:'#8aadff', bright:'#ffd033', dark:'#9090d0', disease:'#e060e0' };

// ── 辅助函数 ──────────────────────────────────────────────────
const $ = id => document.getElementById(id);
const fmt = (v, d=1) => (v !== undefined && v !== null && v !== '') ? Number(v).toFixed(d) : '--';

function getEventKey(data, fallback = 'event') {
    if (!data) return '';
    return String(data.event_id || data.scenario || data.scene_desc || fallback);
}

function rememberDiseaseEvent(data) {
    const key = getEventKey(data, 'disease');
    if (!key) return;
    diseaseEventKeys.add(key);
    setTimeout(() => diseaseEventKeys.delete(key), 8000);
}

function clearPendingInput() {
    pendingInput = null;
}

function getStrictEventKey(data) {
    return data && data.event_id ? String(data.event_id) : '';
}

function rememberNewDecision(eventKey, type) {
    if (!eventKey || !type) return;
    const current = newDecisionState.get(eventKey);
    if (!current || DECISION_PRIORITY[type] >= DECISION_PRIORITY[current]) {
        newDecisionState.set(eventKey, type);
        setTimeout(() => {
            if (newDecisionState.get(eventKey) === type) newDecisionState.delete(eventKey);
        }, 30000);
    }
}

function shouldApplyNewDecision(eventKey, type) {
    if (!eventKey || !type) return true;
    const current = newDecisionState.get(eventKey);
    if (!current) return true;
    return DECISION_PRIORITY[type] >= DECISION_PRIORITY[current];
}

function normalizeOutputSource(source) {
    if (source === 'detection_update') return 'detect';
    if (source === 'sensor_update') return 'sensor';
    if (source === 'fused_update') return 'general';
    return 'general';
}

function extractKnowledgeText(ragContext) {
    if (!ragContext) return '';
    if (typeof ragContext === 'string') {
        const text = ragContext.trim();
        if (/^传感器历史|^历史操作记录/.test(text)) return '';
        return text;
    }
    if (Array.isArray(ragContext)) {
        return ragContext
            .map(item => {
                if (!item) return '';
                if (typeof item === 'string') return item.trim();
                return item.title || item.summary || item.snippet || item.content || '';
            })
            .filter(Boolean)
            .slice(0, 2)
            .join(' | ');
    }
    if (typeof ragContext === 'object') {
        return ragContext.title || ragContext.summary || ragContext.snippet || ragContext.content || '';
    }
    return '';
}

function normalizeRulePayload(data) {
    if (!data) return {};
    if (Array.isArray(data.updated_rules)) {
        return data.updated_rules.reduce((acc, item) => {
            const key = item && (item.key || item.rule_name);
            const value = item && (item.new_value ?? item.value);
            if (key && value !== undefined && value !== null) acc[key] = value;
            return acc;
        }, {});
    }
    return data;
}

function beginInputCycle(data) {
    const key = getEventKey(data, 'input');
    if (!key) return '';
    if (pendingInput && pendingInput.key === key) return key;
    activeDisplayEventKey = key;
    if (!manualSimPaused && !simRunning) {
        updateSimulationIndicator(true);
    }
    clearPendingInput();
    pendingInput = { key, oldDone: false, newDone: false };
    const preserveComparison = Boolean(pendingComparison && pendingComparison.key === key);
    clearOutputs({ preserveComparison });
    updateDetectionChip('old', null);
    updateDetectionChip('new', null);
    activateNodes([]);
    setFlowDesc('等待两侧系统处理当前输入...');
    return key;
}

function setSemanticPlaceholder(label = '未检索') {
    const mv = $('mv-semantic');
    if (mv) mv.textContent = label;
    memDetails.semantic = label === '未检索' ? '未检索到相关知识' : label;
}

function updateSimulationIndicator(running) {
    simRunning = running;
    const dot = $('sim-dot');
    const txt = $('sim-status-txt');
    const btn = $('btn-sim-toggle');
    if (running) {
        if (dot) dot.className = 'sim-dot';
        if (txt) txt.textContent = '模拟数据 · 运行中（30s/场景）';
        if (btn) { btn.textContent = '⏸ 暂停循环'; btn.className = 'tpbtn tpbtn-red'; }
    } else {
        if (dot) dot.className = 'sim-dot stopped';
        if (txt) txt.textContent = '模拟数据 · 已暂停';
        if (btn) { btn.textContent = '▶ 恢复循环'; btn.className = 'tpbtn tpbtn-green'; }
    }
}

function isActiveDisplayEvent(eventKey) {
    if (!eventKey) return true;
    if (!activeDisplayEventKey) return true;
    return eventKey === activeDisplayEventKey;
}

function buildOutputBadge(source) {
    if (source === 'sensor') return '来源: sensor';
    if (source === 'detect') return '来源: detect';
    return '来源: general';
}

function renderOutputState(id) {
    const el = $(id);
    if (!el) return;
    const entries = Object.entries(outputState[id] || {});
    if (!entries.length) {
        el.className = 'output-card oc-empty';
        el.innerHTML = '<div style="color:#405060">等待处理...</div>';
        return;
    }
    const typeMap = { 'oc-care': 'care', 'oc-alert': 'alert', 'oc-exec': 'fast', 'oc-skip': 'skip', 'oc-llm': 'llm' };
    const ordered = entries
        .map(([source, item]) => ({ source, ...item, decisionType: typeMap[item.typeClass] || 'rule' }))
        .sort((a, b) => (DECISION_PRIORITY[b.decisionType] || 0) - (DECISION_PRIORITY[a.decisionType] || 0) || (b.time || 0) - (a.time || 0));
    const detailHtml = ordered.map(item => `
        <div class="output-card ${item.typeClass}" style="min-height:auto;margin-top:8px;padding:8px;">
            <div style="display:flex;justify-content:space-between;align-items:center;gap:8px;margin-bottom:6px;">
                <div class="oc-badge">${item.badgeHtml}</div>
                <div style="font-size:10px;color:#607080;font-family:'Share Tech Mono',monospace;">${buildOutputBadge(item.source)}</div>
            </div>
            <div class="oc-text">${item.text}</div>
            ${item.warn ? `<div class="oc-warn">${item.warn}</div>` : ''}
        </div>`).join('');
    el.className = 'output-card';
    el.innerHTML = detailHtml;
}

function updateSemanticMemory(text) {
    const normalized = text && String(text).trim();
    const content = normalized || '未检索到相关知识';
    const mv = $('mv-semantic');
    if (mv) mv.textContent = content.length > 30 ? content.slice(0, 30) + '...' : content;
    memDetails.semantic = content;
    if (normalized) flashMemCard('mc-semantic');
}

function escapeHtml(text) {
    return String(text || '')
        .replace(/&/g, '&amp;')
        .replace(/</g, '&lt;')
        .replace(/>/g, '&gt;')
        .replace(/"/g, '&quot;')
        .replace(/'/g, '&#39;');
}

function buildMemoryUsageBadges(memoryUsage = {}) {
    const items = [
        ['情景记忆', memoryUsage.episodic],
        ['语义记忆', memoryUsage.semantic],
        ['程序记忆', memoryUsage.procedural],
    ];
    return items.map(([label, active]) => {
        const color = active ? '#00f3ff' : '#607080';
        const bg = active ? 'rgba(0,243,255,.12)' : 'rgba(96,112,128,.12)';
        return `<span style="display:inline-flex;align-items:center;gap:4px;padding:2px 8px;border:1px solid ${color}55;border-radius:999px;background:${bg};color:${color};font-size:10px;"><span style="width:6px;height:6px;border-radius:50%;background:${color};display:inline-block;"></span>${label}</span>`;
    }).join('');
}

function buildStructuredDecisionHtml(data, fallbackText) {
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
            <div style="font-size:10px;color:#74cbe8;letter-spacing:.04em;">${escapeHtml(title)}</div>
            <div style="line-height:1.65;margin-top:2px;">${escapeHtml(content)}</div>
        </div>
    `).join('');
    return `
        <div style="display:flex;flex-direction:column;gap:6px;">
            <div style="display:flex;flex-wrap:wrap;gap:6px;">${buildMemoryUsageBadges(memoryUsage)}</div>
            ${body || `<div>${escapeHtml(advice || '等待处理...')}</div>`}
        </div>
    `;
}

function applyDecisionMemoryState(data) {
    if (!data) return;
    const details = data.memory_details || {};
    if (details.episodic) {
        const mv = $('mv-episode');
        if (mv) mv.textContent = details.episodic.length > 24 ? details.episodic.slice(0, 24) + '...' : details.episodic;
        memDetails.episode = details.episodic;
        flashMemCard('mc-episode');
    }
    if (data.knowledge_reference) {
        updateSemanticMemory(data.knowledge_reference);
    } else if (data.memory_usage && data.memory_usage.semantic === false) {
        setSemanticPlaceholder('未命中知识库');
    }
    if (data.soft_rules && Object.keys(data.soft_rules).length) {
        updateProcMemory(data.soft_rules);
    } else if (details.procedural) {
        memDetails.proc = details.procedural;
        const mv = $('mv-proc');
        if (mv) mv.textContent = details.procedural;
        flashMemCard('mc-proc');
    }
}

function captureComparison(system, text, eventKey) {
    if (!pendingComparison) return;
    if (eventKey && pendingComparison.key && eventKey !== pendingComparison.key) return;
    const targetId = system === 'old' ? 'dc-before-text' : 'dc-after-text';
    const target = $(targetId);
    if (target) target.textContent = text;
    if (system === 'old') pendingComparison.oldDone = true;
    if (system === 'new') pendingComparison.newDone = true;
    if (pendingComparison.oldDone && pendingComparison.newDone) pendingComparison = null;
}

function markInputResolved(system, text, eventKey = '') {
    captureComparison(system, text, eventKey);
    if (!pendingInput) return;
    if (eventKey && pendingInput.key !== eventKey) return;
    if (system === 'old') pendingInput.oldDone = true;
    if (system === 'new') pendingInput.newDone = true;
    if (pendingInput.oldDone && pendingInput.newDone) clearPendingInput();
}

function toast(msg, type='info', duration=3000) {
    const tc = $('toast-container');
    if (!tc) return;
    const el = document.createElement('div');
    el.className = `toast ${type}`;
    el.textContent = msg;
    tc.appendChild(el);
    setTimeout(() => el.remove(), duration);
}

function setDot(id, online) {
    const el = $(id);
    if (el) el.className = `conn-dot ${online ? 'online' : 'offline'}`;
}

function flashPanel(id) {
    const el = $(id);
    if (!el) return;
    el.classList.add('input-flash');
    setTimeout(() => el.classList.remove('input-flash'), 400);
}

function addHistItem(containerId, type, text, cssClass, meta = {}) {
    const el = $(containerId);
    if (!el) return;
    const time = new Date().toLocaleTimeString('zh-CN', { hour12: false });
    const div = document.createElement('div');
    div.className = 'hist-item';
    if (meta.eventKey) div.dataset.eventKey = meta.eventKey;
    if (meta.decisionType) div.dataset.decisionType = meta.decisionType;
    div.innerHTML = `<span class="hist-time">${time}</span><span class="hist-type ${cssClass}">${type}</span><span class="hist-text">${text}</span>`;
    el.insertBefore(div, el.firstChild);
    // 保持最多30条
    while (el.children.length > 30) el.removeChild(el.lastChild);
}

function appendHomepageDecisionHistory(type, text, mode) {
    if (!text) return;
    try {
        const raw = localStorage.getItem(HOMEPAGE_DECISION_HISTORY_KEY);
        const history = raw ? JSON.parse(raw) : [];
        const entry = {
            type,
            text,
            mode,
            time: new Date().toLocaleTimeString('zh-CN', { hour12: false })
        };
        const nextHistory = [entry, ...(Array.isArray(history) ? history : [])].slice(0, HOMEPAGE_DECISION_HISTORY_LIMIT);
        localStorage.setItem(HOMEPAGE_DECISION_HISTORY_KEY, JSON.stringify(nextHistory));
    } catch (_) {
        // ignore storage failures
    }
}

function clearNewSkipArtifacts(eventKey) {
    if (!eventKey) return;
    const hist = $('new-hist');
    if (!hist) return;
    let removed = 0;
    Array.from(hist.children).forEach(item => {
        if (item.dataset.eventKey === eventKey && item.dataset.decisionType === 'skip') {
            hist.removeChild(item);
            removed += 1;
        }
    });
    if (removed > 0) {
        stats.new.skip = Math.max(0, stats.new.skip - removed);
        updateNewStats();
        updateDashMetrics();
    }
}

function setOutput(id, typeClass, badgeHtml, text, warn='', source='general') {
    outputState[id] = outputState[id] || {};
    outputState[id][source] = {
        typeClass,
        badgeHtml,
        text,
        warn,
        time: Date.now(),
    };
    renderOutputState(id);
}

function clearOutput(id) {
    outputState[id] = {};
    renderOutputState(id);
}

function updateSensorDisplay(prefix, data) {
    if (!data) return;
    const soilWarn = data.soil_moisture < 15 ? 'danger' : data.soil_moisture < 30 ? 'warn' : data.soil_moisture > 80 ? 'warn' : 'good';
    const tempWarn = data.air_temp > 35 ? 'danger' : data.air_temp > 30 ? 'warn' : data.air_temp < 15 ? 'warn' : '';
    const el_temp  = $(`${prefix}-temp`);
    const el_soil  = $(`${prefix}-soil`);
    const el_humi  = $(`${prefix}-humi`);
    const el_light = $(`${prefix}-light`);
    if (el_temp)  { el_temp.textContent  = fmt(data.air_temp)+'°C';   el_temp.parentElement.className  = `s-chip ${tempWarn}`; }
    if (el_soil)  { el_soil.textContent  = fmt(data.soil_moisture)+'%'; el_soil.parentElement.className  = `s-chip ${soilWarn}`; }
    if (el_humi)  el_humi.textContent  = fmt(data.air_humidity)+'%';
    if (el_light) el_light.textContent = data.light_intensity !== undefined ? Math.round(data.light_intensity)+' lux' : '--';

    if (data.scenario) {
        const tag = $(`${prefix}-scene-tag`);
        if (tag) {
            const sc = SCENARIOS.find(s => s.id === data.scenario);
            tag.textContent = (sc ? sc.icon+' ' : '') + (data.scene_desc || data.scenario);
            tag.style.display = 'inline-block';
            const color = SCENE_COLORS[data.scenario] || '#a0c8e8';
            tag.style.background = color + '18';
            tag.style.border = `1px solid ${color}44`;
            tag.style.color = color;
        }
    }
    if (data.event_id) {
        const eid = $(`${prefix}-event-id`);
        if (eid) eid.textContent = `事件ID: ${data.event_id}`;
    }
}

function updateDetectionChip(prefix, det) {
    const chip = $(`${prefix}-det-chip`);
    const txt  = $(`${prefix}-det-text`);
    if (!chip || !txt) return;
    if (det && (det.disease_type || (det.detections && det.detections.length > 0))) {
        const d = det.detections && det.detections[0];
        const cls = (d && d.class) || det.disease_type || '未知';
        const conf = (d && d.confidence) || det.confidence || 0;
        const names = { powdery_mildew:'白粉病', black_spot:'黑斑病', anthracnose:'炭疽病', red_spider:'红蜘蛛', aphid:'蚜虫' };
        txt.textContent = `${names[cls]||cls}（置信度 ${(conf*100).toFixed(0)}%）`;
        txt.style.color = '#ff6666';
        chip.style.display = 'block';
    } else {
        // 无病虫害：显示"健康"状态
        txt.textContent = '✓ 健康（无病害）';
        txt.style.color = '#33ff66';
        chip.style.display = 'block';
    }
}

function isDiseaseDetection(det) {
    return Boolean(det && det.detections && det.detections.length > 0);
}

// ── 多智能体节点控制 ──────────────────────────────────────────
const NODES = ['sensing','supervisor','care','alert','exec','skip'];
function activateNodes(active) {
    NODES.forEach(n => {
        const el = $(`nd-${n}`);
        if (!el) return;
        if (active.includes(n)) {
            el.className = 'af-node active';
        } else if (active.length > 0 && NODES.indexOf(n) < NODES.indexOf(active[0])) {
            el.className = 'af-node done';
        } else {
            el.className = 'af-node idle';
        }
    });
}

function setFlowDesc(text) {
    const el = $('agent-flow-desc');
    if (el) el.textContent = text;
}

function flashMemCard(id) {
    const el = $(id);
    if (!el) return;
    el.classList.add('mem-active');
    setTimeout(() => el.classList.remove('mem-active'), 1000);
}

function showMemDetail(type) {
    const titles = { work: '🔄 工作记忆 — 当前会话状态', episode: '📸 情景记忆 — 历史传感器记录', semantic: '🧠 语义记忆 — 知识库检索结果', proc: '⚙️ 程序记忆 — 当前阈值规则' };
    const t = $('mem-detail-title');
    const b = $('mem-detail-body');
    const m = $('mem-detail-modal');
    if (!t || !b || !m) return;
    t.textContent = titles[type] || type;
    b.textContent = memDetails[type] || '暂无内容';
    m.style.display = 'flex';
}

function closeMemDetail() {
    const m = $('mem-detail-modal');
    if (m) m.style.display = 'none';
}

// ── WebSocket 连接 ────────────────────────────────────────────
function connectNew() {
    wsNew = new WebSocket(NEW_WS_URL);
    wsNew.onopen  = () => { setDot('new-dot', true); toast('新系统已连接', 'success'); };
    wsNew.onclose = () => { setDot('new-dot', false); setTimeout(connectNew, 4000); };
    wsNew.onerror = () => {};
    wsNew.onmessage = ev => {
        if (ev.data instanceof Blob) return; // 忽略音频
        try { handleNew(JSON.parse(ev.data)); } catch(e) {}
    };
}

function connectOld() {
    wsOld = new WebSocket(OLD_WS_URL);
    wsOld.onopen  = () => { setDot('old-dot', true); toast('旧系统已连接', 'success'); };
    wsOld.onclose = () => { setDot('old-dot', false); setTimeout(connectOld, 4000); };
    wsOld.onerror = () => {};
    wsOld.onmessage = ev => {
        if (ev.data instanceof Blob) return;
        try { handleOld(JSON.parse(ev.data)); } catch(e) {}
    };
}

// ── 新系统消息处理 ────────────────────────────────────────────
function handleNew(msg) {
    stats.new.total++;
    switch (msg.type) {
        case 'sensor_update':
        case 'state_update': {
            const data = msg.type === 'state_update' ? (msg.data && msg.data.sensor) : msg.data;
            if (!data) break;
            beginInputCycle(data);
            updateSensorDisplay('new', data);
            flashPanel('new-input-panel');
            // 更新情景记忆
            stats.new.total++;
            const mv = $('mv-episode');
            if (mv) { const cur = parseInt(mv.textContent)||0; mv.textContent = `${cur+1} 条记录`; }
            if (data) {
                const epLine = `[${new Date().toLocaleTimeString('zh-CN')}] 土壤:${data.soil_moisture||'--'}% 温度:${data.air_temp||'--'}°C 湿度:${data.air_humidity||'--'}%`;
                const lines = memDetails.episode === '暂无情景记录' ? [] : memDetails.episode.split('\n');
                lines.unshift(epLine);
                if (lines.length > 10) lines.length = 10;
                memDetails.episode = lines.join('\n');
            }
            flashMemCard('mc-episode');
            break;
        }

        case 'detection_update': {
            updateDetectionChip('new', msg.data);
            if (isDiseaseDetection(msg.data)) rememberDiseaseEvent(msg.data);
            break;
        }

        case 'agent_status': {
            const node = msg.data && msg.data.active_node;
            if (node) {
                activateNodes([node]);
                setFlowDesc(`当前节点：${node.toUpperCase()} — ${msg.data.detail || ''}`);
            }
            if (msg.data && msg.data.checkpoint_id) {
                const mv = $('mv-work');
                if (mv) mv.textContent = msg.data.checkpoint_id.slice(0,12)+'...';
                memDetails.work = `Checkpoint ID: ${msg.data.checkpoint_id}\n活跃节点: ${msg.data.active_node || '--'}\n详情: ${msg.data.detail || '--'}`;
                flashMemCard('mc-work');
            }
            break;
        }

        case 'agent_care_advice': {
            stats.new.llm++; stats.new.care++;
            const advice = msg.data && msg.data.advice || '';
            const eventKey = getStrictEventKey(msg.data);
            const outputSource = normalizeOutputSource(msg.data && msg.data.input_source);
            const isActive = isActiveDisplayEvent(eventKey);
            if (isActive) {
                activateNodes(['sensing','supervisor','care']);
                setFlowDesc('→ Supervisor 路由到 Care → 正在生成护理建议...');
                setOutput('new-output', 'oc-care', '🌱 CARE — 护理建议', buildStructuredDecisionHtml(msg.data, advice), '', outputSource);
                applyDecisionMemoryState(msg.data);
            }
            rememberNewDecision(`${eventKey}:${outputSource}`, 'care');
            stats.new.latencies.push(msg.data && msg.data.latency_ms || 500);
            const knowledgeText = (msg.data && msg.data.knowledge_reference) || extractKnowledgeText(msg.data && msg.data.rag_context);
            if (isActive && knowledgeText) {
                updateSemanticMemory(knowledgeText);
                stats.new.memHit++;
            } else if (isActive) {
                setSemanticPlaceholder('未命中知识库');
            }
            addHistItem('new-hist', `CARE/${outputSource.toUpperCase()}`, advice.slice(0,60), 'ht-care', { eventKey, decisionType: 'care' });
            appendHomepageDecisionHistory('care', advice, `CARE/${outputSource.toUpperCase()}`);
            updateNewStats();
            recordExp('sensor_update', SCENARIOS.find(s=>s.id===currentSceneId)||{name:'自定义'}, advice, null, msg.data && msg.data.latency_ms || null);
            markInputResolved('new', '🌱 CARE: ' + advice.slice(0,80), eventKey);
            break;
        }

        case 'agent_alert': {
            stats.new.llm++; stats.new.alert++;
            const alertMsg = msg.data && (msg.data.advice || msg.data.message) || '';
            const eventKey = getStrictEventKey(msg.data);
            const outputSource = normalizeOutputSource(msg.data && msg.data.input_source);
            const isActive = isActiveDisplayEvent(eventKey);
            if (isActive) {
                activateNodes(['sensing','supervisor','alert']);
                setFlowDesc('→ Supervisor 路由到 Alert → 检测到高风险情况');
                if (outputSource === 'general') clearOutput('new-output');
                setOutput('new-output', 'oc-alert', '🚨 ALERT — 高危警告', buildStructuredDecisionHtml(msg.data, alertMsg), '⚠️ 需要用户确认后执行', outputSource);
                applyDecisionMemoryState(msg.data);
            }
            rememberNewDecision(`${eventKey}:${outputSource}`, 'alert');
            stats.new.latencies.push(msg.data && msg.data.latency_ms || 1000);
            const knowledgeText = (msg.data && msg.data.knowledge_reference) || extractKnowledgeText(msg.data && msg.data.rag_context);
            if (isActive && knowledgeText) {
                updateSemanticMemory(knowledgeText);
                stats.new.memHit++;
            } else if (isActive) {
                const diseaseClass = msg.data && msg.data.detections && msg.data.detections[0] && msg.data.detections[0].class;
                const fallback = diseaseClass ? DISEASE_MEMORY_MAP[diseaseClass] : '';
                if (fallback) {
                    updateSemanticMemory(fallback);
                } else {
                    setSemanticPlaceholder('未命中知识库');
                }
                if (fallback) stats.new.memHit++;
            }
            addHistItem('new-hist', `ALERT/${outputSource.toUpperCase()}`, alertMsg.slice(0,60), 'ht-alert', { eventKey, decisionType: 'alert' });
            appendHomepageDecisionHistory('alert', alertMsg, `ALERT/${outputSource.toUpperCase()}`);
            updateNewStats();
            markInputResolved('new', '🚨 ALERT: ' + alertMsg.slice(0,80), eventKey);
            break;
        }

        case 'agent_confirmation_needed': {
            stats.new.confirm++;
            const detail = msg.data && msg.data.message || '系统建议执行高风险操作';
            const cid = msg.data && msg.data.confirmation_id || '';
            currentConfirmationId = cid;
            $('confirm-modal-body').textContent = '智能体建议执行以下操作，请确认是否批准：';
            $('confirm-modal-detail').textContent = detail;
            $('confirm-modal').style.display = 'flex';
            $('new-confirm-area').style.display = 'block';
            toast('⚠️ 需要您确认操作！', 'warn', 5000);
            updateNewStats();
            break;
        }

        case 'agent_confirmation': {
            $('confirm-modal').style.display = 'none';
            $('new-confirm-area').style.display = 'none';
            break;
        }

        case 'agent_fast_action': {
            stats.new.fast++;
            const fastMsg = msg.data && msg.data.message || '';
            const eventKey = getStrictEventKey(msg.data);
            const outputSource = normalizeOutputSource(msg.data && msg.data.input_source);
            const isActive = isActiveDisplayEvent(eventKey);
            if (isActive) {
                activateNodes(['sensing','exec']);
                setFlowDesc('→ Sensing 快速路径 → 直接执行（无LLM）');
                setOutput('new-output', 'oc-exec', '⚡ FAST PATH — 快速执行', buildStructuredDecisionHtml(msg.data, fastMsg), '', outputSource);
                applyDecisionMemoryState(msg.data);
            }
            rememberNewDecision(`${eventKey}:${outputSource}`, 'fast');
            stats.new.latencies.push(msg.data && msg.data.latency_ms || 50);
            const knowledgeText = (msg.data && msg.data.knowledge_reference) || extractKnowledgeText(msg.data && msg.data.rag_context);
            if (isActive && knowledgeText) {
                updateSemanticMemory(knowledgeText);
                stats.new.memHit++;
            } else if (isActive) {
                setSemanticPlaceholder('未命中知识库');
            }
            addHistItem('new-hist', `FAST/${outputSource.toUpperCase()}`, fastMsg.slice(0,60), 'ht-exec', { eventKey, decisionType: 'fast' });
            appendHomepageDecisionHistory('exec', fastMsg, `FAST/${outputSource.toUpperCase()}`);
            updateNewStats();
            markInputResolved('new', '⚡ FAST: ' + fastMsg.slice(0,80), eventKey);
            break;
        }

        case 'agent_execution_result': {
            stats.new.llm++; stats.new.alert++; stats.new.fast++;
            const execMsg = msg.data && (msg.data.message || msg.data.advice) || '';
            const eventKey = getStrictEventKey(msg.data);
            const outputSource = normalizeOutputSource(msg.data && msg.data.input_source);
            const isActive = isActiveDisplayEvent(eventKey);
            if (isActive) {
                activateNodes(['sensing','supervisor','alert','exec']);
                setFlowDesc('→ Sensing 融合双路输入 → Alert 联合分析 → Execute 下发硬件指令');
                if (outputSource === 'general') clearOutput('new-output');
                setOutput('new-output', 'oc-exec', '🚨 ALERT + ⚡ EXECUTE', buildStructuredDecisionHtml(msg.data, execMsg), '', outputSource);
                applyDecisionMemoryState(msg.data);
            }
            clearNewSkipArtifacts(eventKey);
            rememberNewDecision(`${eventKey}:${outputSource}`, 'fast');
            stats.new.latencies.push(msg.data && msg.data.latency_ms || 900);
            const knowledgeText = (msg.data && msg.data.knowledge_reference) || extractKnowledgeText(msg.data && msg.data.rag_context);
            if (isActive && knowledgeText) {
                updateSemanticMemory(knowledgeText);
                stats.new.memHit++;
            } else if (isActive) {
                setSemanticPlaceholder('未命中知识库');
            }
            addHistItem('new-hist', 'ALERT+EXEC', execMsg.slice(0,60), 'ht-exec', { eventKey, decisionType: 'fast' });
            appendHomepageDecisionHistory('exec', execMsg, 'ALERT+EXEC');
            updateNewStats();
            markInputResolved('new', '⚡ EXEC: ' + execMsg.slice(0,80), eventKey);
            break;
        }

        case 'agent_skip': {
            const eventKey = getStrictEventKey(msg.data);
            const outputSource = normalizeOutputSource(msg.data && msg.data.input_source);
            const decisionKey = `${eventKey}:${outputSource}`;
            const isActive = isActiveDisplayEvent(eventKey);
            if (!shouldApplyNewDecision(decisionKey, 'skip')) {
                break;
            }
            stats.new.skip++;
            const skipReason = msg.data && msg.data.reason || '状态正常';
            if (isActive) {
                activateNodes(['sensing','supervisor','skip']);
                setFlowDesc('→ 状态正常，无需LLM → 智能跳过');
            }
            if (isActive && !(eventKey && diseaseEventKeys.has(eventKey) && outputSource === 'detect')) {
                setOutput('new-output', 'oc-skip', '⏭ SKIP — 智能跳过', buildStructuredDecisionHtml(msg.data, skipReason), '', outputSource);
                applyDecisionMemoryState(msg.data);
            }
            rememberNewDecision(decisionKey, 'skip');
            stats.new.latencies.push(10);
            if (isActive) {
                setSemanticPlaceholder('未命中知识库');
            }
            addHistItem('new-hist', `SKIP/${outputSource.toUpperCase()}`, skipReason.slice(0,60), 'ht-skip', { eventKey, decisionType: 'skip' });
            appendHomepageDecisionHistory('skip', skipReason, `SKIP/${outputSource.toUpperCase()}`);
            updateNewStats();
            markInputResolved('new', '⏭ SKIP: ' + skipReason.slice(0,80), eventKey);
            break;
        }

        case 'system_status': {
            if (msg.data && msg.data.stats) {
                const s = msg.data.stats;
                if (s.sensor_records !== undefined) {
                    const mv = $('mv-episode');
                    if (mv) mv.textContent = `${s.sensor_records} 条记录`;
                }
            }
            if (msg.data && msg.data.care_rules) {
                updateProcMemory(msg.data.care_rules);
            }
            if (msg.data && msg.data.learning_status) {
                const learning = msg.data.learning_status;
                if ($('last-learn-time') && learning.last_learn_time) $('last-learn-time').textContent = learning.last_learn_time;
                if ($('learn-data-count') && learning.data_count !== undefined) $('learn-data-count').textContent = learning.data_count + ' 条';
                if ($('learn-adj-count') && learning.adj_count !== undefined) $('learn-adj-count').textContent = learning.adj_count;
            }
            break;
        }

        case 'rule_updated':
        case 'rule_learned': {
            const rules = (msg.data && msg.data.updated_rules) || [];
            const txt = rules.map(r => `${r.key||r.rule_name}→${r.value||r.new_value}`).join(', ') || JSON.stringify(msg.data);
            addLearningTimeline(txt);
            updateThresholdDisplay(msg.data && (msg.data.thresholds || msg.data));
            flashMemCard('mc-proc');
            toast('✅ 学习完成，阈值已更新', 'success');
            const now2 = new Date().toLocaleString('zh-CN');
            const el = $('last-learn-time');
            if (el) el.textContent = now2;
            const adjEl = $('learn-adj-count');
            if (adjEl && rules.length) adjEl.textContent = String(rules.length);
            break;
        }

        case 'rag_result': {
            handleRAGResponse(msg.data);
            break;
        }

        case 'learning_status': {
            if (msg.data) {
                if ($('last-learn-time') && msg.data.last_learn_time) $('last-learn-time').textContent = msg.data.last_learn_time;
                if ($('learn-data-count') && msg.data.data_count !== undefined) $('learn-data-count').textContent = msg.data.data_count + ' 条';
                if ($('learn-adj-count') && msg.data.adj_count !== undefined) $('learn-adj-count').textContent = msg.data.adj_count;
                if (msg.data.thresholds) updateThresholdDisplay(msg.data.thresholds);
            }
            break;
        }

        case 'cycle_complete': {
            cycleRound++;
            showCycleReport();
            break;
        }
    }
    updateDashMetrics();
}

// ── 旧系统消息处理 ────────────────────────────────────────────
let oldProcTimer = null;
function handleOld(msg) {
    stats.old.total++;
    switch (msg.type) {
        case 'sensor_update': {
            beginInputCycle(msg.data);
            updateSensorDisplay('old', msg.data);
            flashPanel('old-input-panel');
            lastOldSensorData = msg.data;
            simulateOldLLM(msg.data);
            break;
        }
        case 'state_update': {
            if (msg.data && msg.data.sensor) {
                beginInputCycle(msg.data.sensor);
                updateSensorDisplay('old', msg.data.sensor);
                flashPanel('old-input-panel');
                lastOldSensorData = msg.data.sensor;
                simulateOldLLM(msg.data.sensor);
            }
            break;
        }
        case 'detection_update': {
            lastOldDetection = msg.data;
            // 无病害检测时清除缓存
            if (msg.data && (!msg.data.detections || msg.data.detections.length === 0)) {
                lastOldDetection = null;
            } else {
                rememberDiseaseEvent(msg.data);
            }
            updateDetectionChip('old', msg.data);
            break;
        }
        case 'chat_message': {
            stats.old.llm++;
            if (msg.data && msg.data.ai) {
                setOutput('old-output', 'oc-llm', '🤖 LLM — 对话响应', msg.data.ai, '', 'general');
                addHistItem('old-hist', 'LLM', (msg.data.ai||'').slice(0,60), 'ht-llm');
                markInputResolved('old', '🤖 LLM: ' + (msg.data.ai || '').slice(0,80));
            }
            updateOldStats();
            break;
        }
        case 'agent_care_advice': {
            stats.old.llm++;
            const advice = msg.data && msg.data.advice || '';
            completeOldProc(advice, 'oc-llm', '🤖 LLM', 'ht-llm', '⚠️ 直接执行，无用户确认', msg.data && msg.data.event_id);
            break;
        }
        case 'agent_alert': {
            // 旧系统输出只保留 sensor 维度，病虫害输入仅作为同步输入展示，不进入旧系统决策输出。
            break;
        }
        case 'agent_skip': {
            stats.old.rule++;
            const reason = msg.data && msg.data.reason || '规则通过';
            completeOldProc(reason, 'oc-skip', '📋 RULE', 'ht-rule', '', msg.data && msg.data.event_id);
            break;
        }
    }
    updateDashMetrics();
}

// 旧系统LLM模拟动画（当收到sensor_update时，模拟LLM调用过程）
function simulateOldLLM(data) {
    const statusEl = $('old-proc-status');
    const barEl    = $('old-proc-bar');
    const latEl    = $('old-latency');
    if (!statusEl) return;
    if (oldProcTimer) { clearTimeout(oldProcTimer); oldProcTimer = null; }
    statusEl.textContent = '正在调用 LLM...';
    if (barEl) { barEl.style.width = '0%'; setTimeout(() => { if(barEl) barEl.style.width = '100%'; }, 50); }
    const latency = 1200 + Math.random() * 1800;
    const capturedData = Object.assign({}, data);  // 捕获当前数据快照
    oldProcTimer = setTimeout(() => {
        oldProcTimer = null;
        stats.old.latencies.push(Math.round(latency));
        stats.old.llm++;
        statusEl.textContent = '✓ 调用完成';
        if (latEl) latEl.textContent = Math.round(latency) + ' ms';
        // 根据数据生成模拟输出
        const output = generateOldSensorOutput(capturedData);
        setOutput(
            'old-output',
            'oc-llm',
            '🤖 LLM 输出',
            output,
            '⚠️ 直接执行，无用户确认',
            'sensor'
        );
        addHistItem('old-hist', `LLM/SENSOR`, output.slice(0,60), 'ht-llm');
        updateOldStats();
        updateDashMetrics();
        markInputResolved('old', '🤖 LLM: ' + output.slice(0,80), getEventKey(capturedData, 'old'));
    }, latency);
}

function completeOldProc(text, typeClass, badge, histCls, warn='', eventKey='') {
    const isActive = isActiveDisplayEvent(eventKey);
    const statusEl = $('old-proc-status');
    const latEl    = $('old-latency');
    if (isActive && statusEl) statusEl.textContent = '✓ 调用完成';
    const outputSource = normalizeOutputSource(typeClass === 'oc-alert' ? 'detection_update' : 'sensor_update');
    if (isActive) {
        setOutput('old-output', typeClass, badge, text, warn, outputSource);
    }
    if (isActive && latEl) latEl.textContent = (stats.old.latencies.slice(-1)[0]||'--') + ' ms';
    addHistItem('old-hist', `${badge.replace(/[^A-Z]/g,'')}/${outputSource.toUpperCase()}`, text.slice(0,60), histCls);
    updateOldStats();
    markInputResolved('old', `${badge} ${text}`.slice(0,80), eventKey);
}

function generateOldSensorOutput(data) {
    if (!data) return '无法生成输出';
    if (data.soil_moisture < 15) return '⚠️ 土壤湿度严重不足，立即开启水泵灌溉。';
    if (data.soil_moisture < 30) return '土壤湿度偏低，建议适当浇水，维持在40%以上。';
    if (data.soil_moisture > 80) return '土壤湿度过高，停止浇水，注意排水。';
    if (data.air_temp > 35) return '⚠️ 温度过高，建议降温通风，避免热害。';
    if (data.air_temp < 15) return '温度偏低，注意保暖，减少浇水频次。';
    if (data.light_intensity > 1100) return '光照过强，建议遮阴处理。';
    if (data.light_intensity < 100) return '光照不足，建议补光或移至向阳处。';
    return '环境正常，植物状态良好，无需特殊操作。';
}

function generateOldDetectionOutput(detection = lastOldDetection) {
    if (!detection) return '';
    const dets = detection.detections || [];
    if (!dets.length) return '';
    const d = dets[0];
    const names = { powdery_mildew:'白粉病', black_spot:'黑斑病', anthracnose:'炭疽病', red_spider:'红蜘蛛', aphid:'蚜虫' };
    const disName = names[d.class] || d.class;
    const conf = ((d.confidence || 0) * 100).toFixed(0);
    return `⚠️ 检测到${disName}（置信度${conf}%），建议立即施药处理并隔离患株，增加通风，每7天复查。`;
}

function generateOldOutput(data, detection = lastOldDetection) {
    return generateOldDetectionOutput(detection) || generateOldSensorOutput(data);
}

// ── 统计更新 ──────────────────────────────────────────────────
function updateNewStats() {
    $('new-llm-cnt')     && ($('new-llm-cnt').textContent     = stats.new.llm);
    $('new-skip-cnt')    && ($('new-skip-cnt').textContent    = stats.new.skip);
    $('new-fast-cnt')    && ($('new-fast-cnt').textContent    = stats.new.fast);
    $('new-confirm-cnt') && ($('new-confirm-cnt').textContent = stats.new.confirm);
}

function updateOldStats() {
    $('old-llm-cnt')   && ($('old-llm-cnt').textContent   = stats.old.llm);
    $('old-rule-cnt')  && ($('old-rule-cnt').textContent  = stats.old.rule);
    $('old-alert-cnt') && ($('old-alert-cnt').textContent = stats.old.alert);
}

function updateDashMetrics() {
    // 平均延迟
    const avgOld = stats.old.latencies.length ? Math.round(stats.old.latencies.reduce((a,b)=>a+b,0)/stats.old.latencies.length) : null;
    const avgNew = stats.new.latencies.length ? Math.round(stats.new.latencies.reduce((a,b)=>a+b,0)/stats.new.latencies.length) : null;
    $('dm-old-lat') && ($('dm-old-lat').textContent = avgOld !== null ? avgOld+' ms' : '—');
    $('dm-new-lat') && ($('dm-new-lat').textContent = avgNew !== null ? avgNew+' ms' : '—');
    // LLM次数
    $('dm-old-llm') && ($('dm-old-llm').textContent = stats.old.llm);
    $('dm-new-llm') && ($('dm-new-llm').textContent = stats.new.llm);
    // 成本节省
    const totalOld = stats.old.llm;
    const totalNew = stats.new.llm;
    const save = totalOld > 0 ? Math.round((1 - totalNew/totalOld)*100) : 0;
    $('dm-cost-save') && ($('dm-cost-save').textContent = Math.max(0,save)+'%');
    // 记忆/确认/跳过率
    $('dm-new-mem')     && ($('dm-new-mem').textContent     = stats.new.memHit);
    $('dm-new-confirm') && ($('dm-new-confirm').textContent = stats.new.confirm);
    const skipRate = stats.new.total > 0 ? Math.round(stats.new.skip/stats.new.total*100) : 0;
    $('dm-new-skip') && ($('dm-new-skip').textContent = skipRate+'%');
}

// ── 预设场景注入 ──────────────────────────────────────────────
let currentSceneId = null;

function buildSceneList() {
    const container = $('scene-list');
    if (!container) return;
    container.innerHTML = '';
    SCENARIOS.forEach(sc => {
        const div = document.createElement('div');
        div.className = 'scene-btn';
        div.id = `scene-${sc.id}`;
        div.innerHTML = `
            <div class="scene-badge">${sc.icon}</div>
            <div class="scene-info">
                <div class="scene-name">${sc.name}</div>
                <div class="scene-desc">${sc.desc}</div>
            </div>
            <button class="scene-run" onclick="runScene('${sc.id}')">运行</button>`;
        container.appendChild(div);
    });
}

function runScene(sceneId) {
    const sc = SCENARIOS.find(s => s.id === sceneId);
    if (!sc) return;
    currentSceneId = sceneId;
    // 高亮当前场景按钮
    document.querySelectorAll('.scene-btn').forEach(b => b.classList.remove('active'));
    const btn = $(`scene-${sceneId}`);
    if (btn) btn.classList.add('active');

    const eventId = 'evt-'+Date.now().toString(36);
    const sensorData = { ...sc.sensor, scenario: sc.id, scene_desc: sc.name, event_id: eventId };
    const detectionData = sc.detection ? { ...sc.detection, scenario: sc.id, scene_desc: sc.name, event_id: eventId } : null;

    // 清空两侧输出，便于观察新输出
    clearOutputs();

    // 先暂停循环（同时向服务器发送暂停指令）
    pauseSimulation(false);

    // 向两系统发送
    injectToNew(sensorData, detectionData);
    injectToOld(sensorData, detectionData);

    // 显示注入成功Toast
    toast(`✅ 已成功注入 ${sc.icon} ${sc.name} 数据，当前循环已暂停`, 'success', 4000);

    // 记录实验
    recordExp('scene', sc, '处理中...', '处理中...');
}

function clearOutputs(options = {}) {
    const preserveComparison = Boolean(options.preserveComparison);
    // 清空新旧系统输出区域，便于观察新输出
    const newOut = $('new-output');
    outputState['new-output'] = {};
    if (newOut) { newOut.className = 'output-card oc-empty'; newOut.innerHTML = '<div style="color:#405060">等待处理...</div>'; }
    const oldOut = $('old-output');
    outputState['old-output'] = {};
    if (oldOut) { oldOut.className = 'output-card oc-empty'; oldOut.innerHTML = '<div style="color:#405060">等待处理...</div>'; }
    const oldStatus = $('old-proc-status');
    if (oldStatus) oldStatus.textContent = '等待输入...';
    const oldLatency = $('old-latency');
    if (oldLatency) oldLatency.textContent = '— ms';
    // 新输入时，重置语义记忆显示（程序记忆/情景记忆保留）
    setSemanticPlaceholder('未检索');
    // 确认区域隐藏
    const confirmArea = $('new-confirm-area');
    if (confirmArea) confirmArea.style.display = 'none';
    lastOldDetection = null;
    if (!preserveComparison) pendingComparison = null;
    if (oldProcTimer) { clearTimeout(oldProcTimer); oldProcTimer = null; }
}

function buildEmptyDetection(sensorData) {
    return {
        event_id: sensorData && sensorData.event_id,
        scenario: sensorData && sensorData.scenario,
        scene_desc: sensorData && sensorData.scene_desc,
        detections: [],
        count: 0,
    };
}

function injectToNew(sensorData, detection) {
    if (wsNew && wsNew.readyState === WebSocket.OPEN) {
        wsNew.send(JSON.stringify({ type: 'inject_sensor', data: sensorData }));
        if (detection) {
            setTimeout(() => {
                wsNew.send(JSON.stringify({ type: 'inject_detection', data: detection }));
            }, 500);
        } else {
            setTimeout(() => {
                wsNew.send(JSON.stringify({ type: 'inject_detection', data: buildEmptyDetection(sensorData) }));
            }, 500);
        }
    } else {
        // WebSocket未连接，直接在前端模拟
        updateSensorDisplay('new', sensorData);
        flashPanel('new-input-panel');
        updateDetectionChip('new', detection || buildEmptyDetection(sensorData));
    }
}

function injectToOld(sensorData, detection) {
    if (wsOld && wsOld.readyState === WebSocket.OPEN) {
        wsOld.send(JSON.stringify({ type: 'inject_sensor', data: sensorData }));
        if (detection) {
            setTimeout(() => {
                wsOld.send(JSON.stringify({ type: 'inject_detection', data: detection }));
            }, 500);
        } else {
            setTimeout(() => {
                wsOld.send(JSON.stringify({ type: 'inject_detection', data: buildEmptyDetection(sensorData) }));
            }, 500);
        }
    } else {
        updateSensorDisplay('old', sensorData);
        flashPanel('old-input-panel');
        lastOldDetection = detection || null;
        updateDetectionChip('old', detection || buildEmptyDetection(sensorData));
        simulateOldLLM(sensorData);
    }
}

// ── 自定义数据发送 ────────────────────────────────────────────
function sendCustomData() {
    const soil  = parseInt($('sl-soil').value);
    const temp  = parseInt($('sl-temp').value);
    const humi  = parseInt($('sl-humi').value);
    const light = parseInt($('sl-light').value);
    const diseaseType = $('sl-disease').value;
    const conf  = parseInt($('sl-conf').value) / 100;
    const diseaseSceneLabel = {
        powdery_mildew: '自定义病害场景：白粉病',
        black_spot: '自定义病害场景：黑斑病',
        anthracnose: '自定义病害场景：炭疽病',
        red_spider: '自定义病害场景：红蜘蛛',
        aphid: '自定义病害场景：蚜虫'
    };
    const sceneDesc = diseaseType !== 'none'
        ? (diseaseSceneLabel[diseaseType] || '自定义病害场景')
        : '自定义数据';

    const sensorData = {
        air_temp: temp, air_humidity: humi, soil_moisture: soil,
        light_intensity: light, watering: false,
        scenario: 'custom', scene_desc: sceneDesc,
        event_id: 'custom-'+Date.now().toString(36)
    };
    let detection = null;
    if (diseaseType !== 'none') {
        detection = { disease_type: diseaseType, confidence: conf,
            event_id: sensorData.event_id,
            scenario: sensorData.scenario,
            scene_desc: sensorData.scene_desc,
            detections: [{ class: diseaseType, confidence: conf, bbox: [100,100,300,300] }] };
    }
    currentSceneId = 'custom';
    clearOutputs();
    pauseSimulation(false);
    toast('已发送自定义数据到双系统', 'info');
    injectToNew(sensorData, detection);
    injectToOld(sensorData, detection);
    recordExp('custom', { name:'自定义数据', id:'custom' }, '处理中...', '处理中...');
}

// ── 模拟循环控制 ──────────────────────────────────────────────
function toggleSimulation() {
    if (simRunning) {
        pauseSimulation(true);
    } else {
        resumeSimulation();
    }
}

function pauseSimulation(showToast=true) {
    manualSimPaused = true;
    updateSimulationIndicator(false);
    // 向服务器发送暂停指令
    if (wsNew && wsNew.readyState === WebSocket.OPEN) {
        wsNew.send(JSON.stringify({ type: 'sim_control', action: 'pause' }));
    }
    if (showToast) toast('模拟循环已暂停', 'warn');
}

function resumeSimulation() {
    manualSimPaused = false;
    updateSimulationIndicator(true);
    // 向服务器发送恢复指令
    if (wsNew && wsNew.readyState === WebSocket.OPEN) {
        wsNew.send(JSON.stringify({ type: 'sim_control', action: 'resume' }));
    }
    toast('模拟循环已恢复', 'success');
    $('report-modal') && ($('report-modal').style.display = 'none');
}

// ── 确认弹窗 ──────────────────────────────────────────────────
function sendConfirmation(approved) {
    if (wsNew && wsNew.readyState === WebSocket.OPEN && currentConfirmationId) {
        wsNew.send(JSON.stringify({ type: 'agent_confirmation', confirmation_id: currentConfirmationId, approved: approved }));
    }
    $('confirm-modal').style.display = 'none';
    $('new-confirm-area').style.display = 'none';
    toast(approved ? '✓ 已批准执行' : '✗ 已拒绝执行', approved ? 'success' : 'warn');
    currentConfirmationId = null;
}

// ── RAG检索 ──────────────────────────────────────────────────
function doRAGSearch() {
    const q = $('rag-query-input') && $('rag-query-input').value.trim();
    if (!q) return;
    const resultsEl = $('rag-results');
    const typeEl    = $('rag-type-indicator');
    if (resultsEl) resultsEl.innerHTML = '<div style="color:#406070;font-size:11px">检索中...</div>';
    if (wsNew && wsNew.readyState === WebSocket.OPEN) {
        wsNew.send(JSON.stringify({ type: 'rag_search', query: q }));
        toast('RAG检索请求已发送', 'info');
    } else {
        // 前端模拟
        setTimeout(() => showRAGResults(q, false), 500);
    }
}

function showRAGResults(query, isVector, results=[]) {
    const el = $('rag-results');
    const typeEl = $('rag-type-indicator');
    if (!el) return;
    if (typeEl) {
        typeEl.innerHTML = isVector
            ? '<span class="rag-type-tag rag-vec">✅ 向量检索 (pgvector)</span>'
            : '<span class="rag-type-tag rag-kw">⚠️ 关键词降级检索</span>';
    }
    // 模拟知识库结果
    const KB = {
        '白粉': [
            { title:'白粉病防治指南', snippet:'白粉病（Powdery Mildew）主要发生在叶片表面，呈现白色粉状菌丝覆盖...', score:0.95 },
            { title:'真菌类病害识别与控制', snippet:'真菌性病害在高湿度环境下容易爆发，建议及时喷施杀菌剂...', score:0.87 },
        ],
        '发黄': [
            { title:'植物缺铁症状与处理', snippet:'叶片发黄（黄化病）通常由缺铁、缺镁或排水不良引起，需针对性补充...', score:0.91 },
            { title:'浇水过量症状识别', snippet:'过度浇水会导致根部缺氧，叶片失绿发黄，应及时排水...', score:0.82 },
        ],
        '干旱': [
            { title:'干旱胁迫植物响应机制', snippet:'当土壤湿度低于30%时，植物开始产生干旱胁迫信号，叶片边缘卷曲...', score:0.93 },
        ],
    };
    let found = [];
    Object.keys(KB).forEach(k => { if (query.includes(k)) found.push(...KB[k]); });
    if (results.length > 0) found = results;
    if (found.length === 0) {
        el.innerHTML = '<div style="color:#607080;font-size:11px">未检索到相关知识</div>';
        updateSemanticMemory('未检索到相关知识');
        return;
    }
    el.innerHTML = found.slice(0,3).map(r => `
        <div class="rag-result">
            <div class="rag-title">${r.title} <span class="rag-score">匹配度: ${(r.score*100).toFixed(0)}%</span></div>
            <div class="rag-snippet">${r.snippet}</div>
        </div>`).join('');
    if (found[0]) { updateSemanticMemory(found[0].title); stats.new.memHit++; }
}

// 处理RAG响应消息
function handleRAGResponse(data) {
    showRAGResults(data.query, data.is_vector, data.results || []);
}

// ── 学习功能 ──────────────────────────────────────────────────
function triggerLearning() {
    const btn = $('btn-trigger-learn');
    if (btn) { btn.disabled = true; btn.textContent = '🔄 学习中...'; }
    toast('正在分析历史数据...', 'info');

    // 随机选择一个7天数据集
    const dataset = LEARNING_DATASETS[Math.floor(Math.random() * LEARNING_DATASETS.length)];
    lastLearnedDataset = dataset;
    const dataCount = dataset.data.length;

    // 更新分析数据量
    const countEl = $('learn-data-count');
    if (countEl) countEl.textContent = `${dataCount * 24} 条`;

    // 向服务器发送学习请求（含数据）
    if (wsNew && wsNew.readyState === WebSocket.OPEN) {
        wsNew.send(JSON.stringify({
            type: 'trigger_learning',
            dataset: dataset.data,
            expected_rules: buildExpectedLearningRules(dataset.result),
        }));
    }

    // 展示学习过程
    let step = 0;
    const steps = [
        `加载数据集：${dataset.name}（${dataCount}天，${dataCount*24}条记录）`,
        '提取特征：温度、湿度、土壤水分、光照强度趋势分析',
        '检测异常模式：识别胁迫与恢复区间',
        `优化阈值：${dataset.result.insight}`,
        '保存新阈值到程序记忆，广播规则更新事件',
    ];

    const interval = setInterval(() => {
        if (step < steps.length) {
            addLearningTimeline(steps[step]);
            step++;
        } else {
            clearInterval(interval);
            if (btn) { btn.disabled = false; btn.textContent = '🧬 手动触发学习（分析历史数据）'; }
        }
    }, 600);
}

function buildExpectedLearningRules(result) {
    return {
        soil_low: parseFloat(String(result.soil_low).replace('%', '')),
        soil_high: parseFloat(String(result.soil_high).replace('%', '')),
        temp_warn: parseFloat(String(result.temp_warn).replace('°C', '')),
    };
}

function buildSnapshotTests() {
    const tests = [];
    const lowRule = Number(learnedRules.soil_moisture_low || BASELINE_RULES.soil_moisture_low);
    const highRule = Number(learnedRules.soil_moisture_high || BASELINE_RULES.soil_moisture_high);
    const tempRule = Number(learnedRules.air_temp_warn || BASELINE_RULES.air_temp_warn);

    const pickContrastingValue = (baseline, learned, mode) => {
        if (mode === 'low') {
            if (learned < baseline) return Math.max(learned + 2, baseline - 5);
            if (learned > baseline) return Math.min(learned - 2, baseline + 5);
        }
        if (mode === 'high') {
            if (learned > baseline) return Math.min(learned - 1, baseline + 4);
            if (learned < baseline) return Math.max(learned + 1, baseline - 4);
        }
        if (mode === 'temp') {
            if (learned < baseline) return Number((learned + 1.5).toFixed(1));
            if (learned > baseline) return Number((learned - 1.5).toFixed(1));
        }
        return null;
    };

    if (lowRule !== BASELINE_RULES.soil_moisture_low) {
        const soil = pickContrastingValue(BASELINE_RULES.soil_moisture_low, lowRule, 'low');
        tests.push({
            id: 'soil-low',
            label: '测试土壤低阈值',
            data: { air_temp: 26, air_humidity: 65, soil_moisture: soil, light_intensity: 700, watering: false },
            desc: `土壤湿度 ${soil}%`,
        });
    }
    if (highRule !== BASELINE_RULES.soil_moisture_high) {
        const soil = pickContrastingValue(BASELINE_RULES.soil_moisture_high, highRule, 'high');
        tests.push({
            id: 'soil-high',
            label: '测试土壤高阈值',
            data: { air_temp: 25, air_humidity: 72, soil_moisture: soil, light_intensity: 650, watering: false },
            desc: `土壤湿度 ${soil}%`,
        });
    }
    if (tempRule !== BASELINE_RULES.air_temp_warn) {
        const temp = pickContrastingValue(BASELINE_RULES.air_temp_warn, tempRule, 'temp');
        tests.push({
            id: 'temp-warn',
            label: '测试温度警告',
            data: { air_temp: temp, air_humidity: 55, soil_moisture: 45, light_intensity: 780, watering: false },
            desc: `温度 ${temp}°C`,
        });
    }
    if (tests.length === 0) {
        tests.push({
            id: 'baseline',
            label: '测试基线阈值',
            data: { air_temp: 26, air_humidity: 65, soil_moisture: 28, light_intensity: 700, watering: false },
            desc: '土壤湿度 28%',
        });
    }
    return tests;
}

function renderSnapshotTestButtons() {
    snapshotTests = buildSnapshotTests();
    const container = $('snapshot-test-buttons');
    if (!container) return;
    container.innerHTML = snapshotTests.map(test => (
        `<button class="mini-btn" style="border-color:#33ff66;color:#33ff66" onclick="sendSnapshotTest('${test.id}')">${test.label}</button>`
    )).join('');
}

function sendSnapshotTest(testId) {
    const selected = snapshotTests.find(test => test.id === testId) || snapshotTests[0];
    if (!selected) return;
    pauseSimulation(false);
    clearOutputs();
    const eventId = 'snapshot-' + Date.now().toString(36);
    const testData = {
        ...selected.data,
        scenario: 'snapshot_test',
        scene_desc: selected.desc,
        event_id: eventId,
    };
    pendingComparison = { key: eventId, oldDone: false, newDone: false };
    const beforeEl = $('dc-before-text');
    const afterEl = $('dc-after-text');
    if (beforeEl) beforeEl.textContent = '等待旧系统响应...';
    if (afterEl) afterEl.textContent = '等待新系统响应...';
    injectToNew(testData, null);
    injectToOld(testData, null);
    toast(`⚗ 已发送 ${selected.label}（${selected.desc}）`, 'info', 4000);
}

function addLearningTimeline(text) {
    const container = $('learn-timeline');
    if (!container) return;
    const today = new Date().toLocaleDateString('zh-CN');
    const item = document.createElement('div');
    item.className = 'tl-item';
    item.innerHTML = `<div class="tl-dot tl-active"></div><div class="tl-date">${today}</div><div class="tl-text">${text}</div>`;
    container.insertBefore(item, container.firstChild);
    // 移除旧的"等待"提示
    const placeholder = container.querySelector('.tl-text');
    if (container.children.length > 6) container.removeChild(container.lastChild);
    // 打开折叠
    const body = $('learn-tl');
    const icon = $('learn-tl-icon');
    if (body) body.classList.add('open');
    if (icon) icon.classList.add('open');
}

function updateThresholdDisplay(data) {
    const normalized = normalizeRulePayload(data);
    if (!normalized || Object.keys(normalized).length === 0) return;
    const afterList = $('thresh-after-list');
    if (!afterList) return;
    const low  = normalized.soil_low_threshold  || normalized.soil_moisture_low  || normalized.soil_low  || '--';
    const high = normalized.soil_high_threshold || normalized.soil_moisture_high || normalized.soil_high || '--';
    const temp = normalized.temp_warning        || normalized.air_temp_warn       || normalized.temperature_high || normalized.temp_warn || '--';
    learnedRules = {
        soil_moisture_low: Number(low) || BASELINE_RULES.soil_moisture_low,
        soil_moisture_high: Number(high) || BASELINE_RULES.soil_moisture_high,
        air_temp_warn: Number(temp) || BASELINE_RULES.air_temp_warn,
    };
    afterList.innerHTML = `
        <div class="thresh-item"><span class="thresh-key">土壤低阈值</span><span class="thresh-val down">${typeof low==='number'?low+'%':low}</span></div>
        <div class="thresh-item"><span class="thresh-key">土壤高阈值</span><span class="thresh-val up">${typeof high==='number'?high+'%':high}</span></div>
        <div class="thresh-item"><span class="thresh-key">温度警告</span><span class="thresh-val up">${typeof temp==='number'?temp+'°C':temp}</span></div>`;
    updateProcMemory(normalized);
    renderSnapshotTestButtons();
}

function updateProcMemory(rules) {
    const mv = $('mv-proc');
    const normalized = normalizeRulePayload(rules);
    if (!mv || !normalized || Object.keys(normalized).length === 0) return;
    const low  = normalized.soil_low_threshold  || normalized.soil_moisture_low  || BASELINE_RULES.soil_moisture_low;
    const high = normalized.soil_high_threshold || normalized.soil_moisture_high || BASELINE_RULES.soil_moisture_high;
    const temp = normalized.temp_warning || normalized.air_temp_warn || normalized.temp_warn || BASELINE_RULES.air_temp_warn;
    mv.textContent = `低:${low}% 高:${high}%`;
    memDetails.proc = `低湿阈值: ${low}%\n高湿阈值: ${high}%\n温度预警: ${temp}°C\n更新时间: ${new Date().toLocaleString('zh-CN')}`;
    flashMemCard('mc-proc');
}

// ── 植物类型切换 ──────────────────────────────────────────────
const PLANT_TEMPLATES = {
    general:     { low:30, high:80, temp:35 },
    pothos:      { low:35, high:75, temp:32 },
    money_tree:  { low:25, high:70, temp:35 },
    succulent:   { low:15, high:60, temp:38 },
};

function changePlantType(type) {
    const tpl = PLANT_TEMPLATES[type] || PLANT_TEMPLATES.general;
    $('pt-low')  && ($('pt-low').textContent  = tpl.low+'%');
    $('pt-high') && ($('pt-high').textContent = tpl.high+'%');
    $('pt-temp') && ($('pt-temp').textContent = tpl.temp+'°C');
    if (wsNew && wsNew.readyState === WebSocket.OPEN) {
        wsNew.send(JSON.stringify({ type: 'plant_type_change', plant_type: type }));
    }
    updateProcMemory({ soil_low_threshold: tpl.low, soil_high_threshold: tpl.high, temp_warning: tpl.temp });
    toast(`植物类型已切换至：${type}`, 'info');
}

// ── 实验记录 ──────────────────────────────────────────────────
function recordExp(type, scene, newOutput, oldOutput, latMs) {
    const time = new Date().toLocaleString('zh-CN');
    const rec = { time, type, scene: scene.name||'未知', newOutput, oldOutput,
        oldLat: stats.old.latencies.slice(-1)[0]||null,
        newLat: latMs || stats.new.latencies.slice(-1)[0]||null,
        oldLlm: stats.old.llm, newLlm: stats.new.llm };
    expRecords.push(rec);
    updateExpTable();
}

function updateExpTable() {
    const tbody = $('exp-table-body');
    if (!tbody) return;
    if (expRecords.length === 0) {
        tbody.innerHTML = '<tr><td colspan="8" style="text-align:center;color:#303540;padding:16px">暂无实验记录</td></tr>';
        return;
    }
    tbody.innerHTML = expRecords.slice(-20).reverse().map(r => {
        const save = r.oldLlm > 0 ? Math.max(0, Math.round((1-r.newLlm/r.oldLlm)*100)) : 0;
        const latCmp = r.oldLat && r.newLat ? `${r.oldLat}ms → ${r.newLat}ms` : '—';
        return `<tr>
            <td>${r.time}</td>
            <td>${r.type}</td>
            <td class="exp-name">${r.scene}</td>
            <td style="max-width:120px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;color:#8090b0">${r.oldOutput||'—'}</td>
            <td style="max-width:120px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;color:#80c0e0">${r.newOutput||'—'}</td>
            <td style="color:#a0c8e8">${latCmp}</td>
            <td>${r.oldLlm||0} vs ${r.newLlm||0}</td>
            <td style="color:#33ff66">${save}%</td>
        </tr>`;
    }).join('');
}

function exportCSV() {
    const header = '时间,类型,场景,旧系统输出,新系统输出,延迟对比,LLM次数(旧),LLM次数(新),成本节省\n';
    const rows = expRecords.map(r => {
        const save = r.oldLlm > 0 ? Math.max(0, Math.round((1-r.newLlm/r.oldLlm)*100)) : 0;
        return [r.time, r.type, r.scene, r.oldOutput||'', r.newOutput||'', `${r.oldLat||'—'}ms→${r.newLat||'—'}ms`, r.oldLlm||0, r.newLlm||0, save+'%'].join(',');
    }).join('\n');
    const blob = new Blob(['\ufeff'+header+rows], { type: 'text/csv;charset=utf-8;' });
    const a = document.createElement('a');
    a.href = URL.createObjectURL(blob);
    a.download = `agentlab-report-${new Date().toISOString().slice(0,10)}.csv`;
    a.click();
    toast('CSV报告已导出', 'success');
}

function exportReport() {
    exportCSV();
}

function resetStats() {
    if (!confirm('确定要重置所有统计数据吗？')) return;
    Object.assign(stats.new, { total:0, llm:0, skip:0, fast:0, alert:0, care:0, confirm:0, memHit:0, latencies:[] });
    Object.assign(stats.old, { total:0, llm:0, rule:0, alert:0, latencies:[] });
    expRecords.length = 0;
    updateNewStats(); updateOldStats(); updateDashMetrics(); updateExpTable();
    toast('统计数据已重置', 'success');
}

// ── 循环报告弹窗 ──────────────────────────────────────────────
function showCycleReport() {
    pauseSimulation(false);
    const avgOld = stats.old.latencies.length ? Math.round(stats.old.latencies.reduce((a,b)=>a+b,0)/stats.old.latencies.length) : 0;
    const avgNew = stats.new.latencies.length ? Math.round(stats.new.latencies.reduce((a,b)=>a+b,0)/stats.new.latencies.length) : 0;
    const save = stats.old.llm > 0 ? Math.round((1-stats.new.llm/stats.old.llm)*100) : 0;
    const skipRate = stats.new.total > 0 ? Math.round(stats.new.skip/stats.new.total*100) : 0;

    $('report-title').textContent = `📊 第 ${cycleRound} 轮模拟循环对比报告`;
    $('report-body').innerHTML = `
        <div class="report-section">
            <div class="report-section-title">本轮场景摘要</div>
            <p style="font-size:12px;color:#8098b0">本轮共模拟 ${SCENARIOS.length} 个典型场景，涵盖正常生长、极端干旱、过湿、高温、低温和病虫害爆发。</p>
        </div>
        <div class="report-section">
            <div class="report-section-title">关键指标对比</div>
            <table class="report-table">
                <thead><tr><th>指标</th><th>旧系统 Legacy v1</th><th>新系统 Smart Plant v2</th></tr></thead>
                <tbody>
                    <tr><td>平均响应延迟</td><td class="rval-old">${avgOld} ms</td><td class="rval-new">${avgNew} ms ${avgOld>0?'(↓'+Math.round((1-avgNew/avgOld)*100)+'%)':''}</td></tr>
                    <tr><td>LLM 调用次数</td><td class="rval-old">${stats.old.llm} 次</td><td class="rval-new">${stats.new.llm} 次 ${save>0?'(节省'+save+'%)':''}</td></tr>
                    <tr><td>智能跳过率</td><td class="rval-old">0%（无此功能）</td><td class="rval-new">${skipRate}%</td></tr>
                    <tr><td>记忆命中次数</td><td class="rval-old">0</td><td class="rval-new">${stats.new.memHit}</td></tr>
                    <tr><td>安全确认次数</td><td class="rval-old">0（无此功能）</td><td class="rval-new">${stats.new.confirm}</td></tr>
                </tbody>
            </table>
        </div>
        <div class="report-section">
            <div class="report-section-title">新系统优势亮点</div>
            <div class="report-adv">
                <div class="adv-item"><div class="adv-icon">⚡</div><div class="adv-text">在"极端干旱"场景中走快速路径，响应时间仅 ${avgNew||50} ms，相比旧系统约 ${avgOld||2000} ms，<strong>响应速度提升 ${avgOld>0?Math.round((1-avgNew/avgOld)*100):90}%</strong>。</div></div>
                <div class="adv-item"><div class="adv-icon">🧠</div><div class="adv-text">通过四层记忆体系与病害知识检索，新系统能利用历史数据和专业知识进行更精准的决策，累计 ${stats.new.memHit} 次语义命中。</div></div>
                <div class="adv-item"><div class="adv-icon">💰</div><div class="adv-text">智能跳过率 ${skipRate}%，在传感器正常时无需调用 LLM，<strong>估计节省 ${save}% API 成本</strong>。</div></div>
                <div class="adv-item"><div class="adv-icon">🛡️</div><div class="adv-text">在病虫害场景中，新系统触发安全确认流程 ${stats.new.confirm} 次，避免误操作，旧系统直接执行无任何确认。</div></div>
            </div>
        </div>`;
    $('report-modal').style.display = 'flex';
}

function closeReport() {
    $('report-modal').style.display = 'none';
}

function closeReportAndResume() {
    closeReport();
    resumeSimulation();
}

// ── 折叠控制 ──────────────────────────────────────────────────
function toggleCollapse(id) {
    const body = $(id);
    const icon = $(`${id}-icon`);
    if (body) body.classList.toggle('open');
    if (icon) icon.classList.toggle('open');
}

// ── Tab切换 ───────────────────────────────────────────────────
function switchRTab(tab) {
    document.querySelectorAll('.rtab').forEach(b => b.classList.remove('active'));
    document.querySelectorAll('.rtab-content').forEach(c => c.classList.remove('active'));
    const btn = $(`rtab-${tab}`);
    if (btn) btn.classList.add('active');
    // Support both rtab-content-learn and rtab-learn id patterns
    const content = $(`rtab-content-${tab}`) || $(`rtab-${tab}-content`);
    if (content) content.classList.add('active');
}

// ── 导览模式 ──────────────────────────────────────────────────
const TOUR_STEPS = [
    { target: 'tour-agent-flow', title: '🤖 多智能体处理流程', body: '新系统将任务分配给专门的智能体：SENSING感知数据 → SUPERVISOR路由决策 → CARE/ALERT/EXEC/SKIP执行。每个节点有明确职责，旧系统所有决策由一个LLM完成，缺乏分工。' },
    { target: 'tour-memory', title: '🧠 四层记忆体系', body: '新系统拥有工作记忆（当前推理状态）、情景记忆（传感器历史）、语义记忆（RAG知识库）、程序记忆（软性阈值规则）。旧系统每次决策都是无状态的，无法利用历史信息。' },
    { target: 'tour-output', title: '🛡️ 安全确认与护栏', body: '当智能体检测到高风险操作（如喷药）时，会暂停执行并请求用户确认。旧系统直接执行所有指令，存在安全风险。' },
    { target: 'tour-learning', title: '📚 自学习与阈值优化', body: 'LearningAgent每24小时分析历史传感器数据，自动优化软性阈值。例如，如果植物在高湿度下仍然健康，系统会调高湿度阈值减少误报。旧系统使用固定阈值，无法适应不同环境。' },
    { target: 'tour-rag', title: '🔍 RAG 语义记忆检索', body: '新系统通过向量搜索（pgvector）从专业知识库中检索相关信息，增强LLM的决策依据。检索结果的匹配度和来源都透明展示。旧系统仅依赖LLM的内置知识。' },
];
let tourIdx = 0;

function startTour() {
    tourIdx = 0;
    showTourStep();
    $('tour-overlay').style.display = 'block';
}

function showTourStep() {
    if (tourIdx >= TOUR_STEPS.length) { endTour(); return; }
    const step = TOUR_STEPS[tourIdx];
    $('tour-bubble-title').textContent = step.title;
    $('tour-bubble-body').textContent  = step.body;
    // 定位气泡
    const target = $(step.target);
    const bubble = $('tour-bubble');
    if (target && bubble) {
        const rect = target.getBoundingClientRect();
        bubble.style.top  = Math.max(10, rect.bottom + 10) + 'px';
        bubble.style.left = Math.min(Math.max(10, rect.left), window.innerWidth - 340) + 'px';
    }
}

function tourNext() {
    tourIdx++;
    if (tourIdx >= TOUR_STEPS.length) { endTour(); return; }
    showTourStep();
}

function endTour() {
    $('tour-overlay').style.display = 'none';
}

// ── 初始化 ────────────────────────────────────────────────────
document.addEventListener('DOMContentLoaded', () => {
    buildSceneList();
    connectNew();
    connectOld();
    renderSnapshotTestButtons();
    // 给四个记忆卡片绑定点击事件
    const memCardMap = { 'mc-work': 'work', 'mc-episode': 'episode', 'mc-semantic': 'semantic', 'mc-proc': 'proc' };
    Object.entries(memCardMap).forEach(([id, type]) => {
        const el = $(id);
        if (el) { el.style.cursor = 'pointer'; el.onclick = () => showMemDetail(type); }
    });
    // 检查disease选择变化
    const diseaseSelect = $('sl-disease');
    if (diseaseSelect) {
        diseaseSelect.addEventListener('change', () => {
            const confRow = $('conf-row');
            if (confRow) confRow.style.display = diseaseSelect.value !== 'none' ? '' : 'none';
        });
        $('conf-row') && ($('conf-row').style.display = 'none');
    }
    // 监听来自模拟器的cycle_complete通知（可通过WebSocket接收）
    toast('AGENTLAB 2.0 已启动 · 连接中...', 'info', 3000);
});

