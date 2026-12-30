'use strict';
const $ = (id) => document.getElementById(id),
  all = (q) => [...document.querySelectorAll(q)];
const put = (id, t) => ($(id).textContent = t),
  show = (id, b) => ($(id).hidden = !b);
const iconPaths = {
  pause: 'M6 4h4v16H6z M14 4h4v16h-4z',
  play: 'M6 4v16l13-8Z',
  trash: 'M3 6h18M9 6V3h6v3M6 6l1 15h10l1-15M10 10v7m4-7v7',
  close: 'M6 6l12 12M6 18L18 6',
  check: 'M3 12l6 6L21 6',
  grid: 'M3 3h7v7H3z M14 3h7v7h-7z M3 14h7v7H3z M14 14h7v7h-7z',
  display: 'M2 4h20v14H2z M8 21h8m-4-3v3 M5 13l4-4 3 3 5-5',
  clock: 'M12 2a10 10 0 1 1 0 20 10 10 0 1 1 0-20 M12 6v6l4 2',
  pulse: 'M2 12h5l3-9 4 18 3-9h5',
  settings: 'M3 6h4m4 0h10M3 18h10m4 0h4M7 3h4v6H7zM13 15h4v6h-4z',
  download: 'M4 15v5h16v-5M12 3v13m-6-6 6 6 6-6',
  upload: 'M4 15v5h16v-5M12 16V3m-6 6 6-6 6 6',
  power: 'M12 2v10 M6.5 5a9 9 0 1 0 11 0',
  stop: 'M4 4h16v16H4z M9 9h6v6H9z',
  sun: 'M12 1v3m0 16v3M1 12h3m16 0h3M4 4l2 2m12 12 2 2M4 20l2-2M18 6l2-2M17 12a5 5 0 1 1-10 0 5 5 0 1 1 10 0',
  moon: 'M20 15A9 9 0 0 1 9 3a9 9 0 1 0 11 12Z',
  chip: 'M5 5h14v14H5z M9 9h6v6H9z M9 2v3m6-3v3M2 9h3m-3 6h3m4 4v3m6-3v3m4-13h3m-3 6h3',
  in: 'M4 4 19 19M7 19h12V7',
  out: 'M4 20 19 5M7 5h12v12',
  arrow: 'M3 12h17m-6-6 6 6-6 6',
  warning: 'M12 3 2 21h20L12 3ZM12 10v4m0 3v.2',
  fan: 'M12 11a1 1 0 0 0-1 1a1 1 0 0 0 1 1a1 1 0 0 0 1-1a1 1 0 0 0-1-1m.5-9c4.5 0 4.61 3.57 2.25 4.75c-.99.49-1.43 1.54-1.62 2.47c.48.2.9.51 1.22.91c3.7-2 7.68-1.21 7.68 2.37c0 4.5-3.57 4.6-4.75 2.23c-.5-.99-1.56-1.43-2.49-1.62c-.2.48-.51.89-.91 1.23c1.99 3.69 1.2 7.66-2.38 7.66c-4.5 0-4.59-3.58-2.23-4.76c.98-.49 1.42-1.53 1.62-2.45c-.49-.2-.92-.52-1.24-.92C5.96 15.85 2 15.07 2 11.5C2 7 5.56 6.89 6.74 9.26c.5.99 1.55 1.42 2.48 1.61c.19-.48.51-.9.92-1.22C8.15 5.96 8.94 2 12.5 2',
};
const svg = (k) => k === 'fan' ? '<svg viewBox="0 0 24 24" fill="currentColor" aria-hidden="true"><path d="' + iconPaths.fan + '"/></svg>' :
  `<svg viewBox="0 0 24 24" stroke="currentColor" stroke-width="1.8" fill="none" stroke-linecap="round" stroke-linejoin="round"><path d="${iconPaths[k]}"/></svg>`;
const pages = {
  overview: ['电源总览', '总览', 'grid'],
  display: ['屏幕与按键', '屏幕', 'display'],
  cooling: ['风扇与温控', '温控', 'fan'],
  automation: ['自动任务', '任务', 'clock'],
  diagnostics: ['高级诊断', '诊断', 'pulse'],
  settings: ['设备设置', '设置', 'settings'],
  about: ['系统与关于', '系统', 'chip'],
  firmware: ['系统升级', '升级', 'upload'],
};
$('nav').innerHTML = Object.entries(pages)
  .map(
    ([id, [name, short, ico]]) =>
      `<button data-go="${id}">${svg(ico)}<span>${name}</span><span class="mobile" style="font:inherit;color:inherit">${short}</span></button>`,
  )
  .join('');
all('[data-icon]').forEach((e) => (e.innerHTML = svg(e.dataset.icon)));
for (const [id, ids] of [
  ['input', ['vin', 'iin', 'pin']],
  ['output', ['vout', 'iout', 'pout']],
])
  $(id).innerHTML = ids
    .map(
      (k, i) =>
        `<div class="reading">${['电压', '电流', '功率'][i]}<div><b data-value="${k}">—</b>${'VAW'[i]}</div></div>`,
    )
    .join('');
const demo = location.protocol === 'file:',
  styles = ['输入 / 输出', '功率仪表', '复古窗口', '英文像素', '九项数据', '功率曲线'],
  profiles = ['自动识别', 'D495E-S1', '标准 LINEAR16', '只看原始电压'];
const events = [
  '下一页',
  '切换风格',
  '上一页',
  '回到首页',
  '打开诊断',
  '查看网络',
  '无操作',
  '交流输入',
  '直流输出',
  '系统运行',
  '关于设备',
  '输入输出电压',
  '输出时长',
];
const defaultPages = [
  [0, '总览'],
  [7, '输出'],
  [6, '输入'],
  [11, '时长'],
  [10, '电压'],
  [2, '散热'],
  [1, '能效'],
  [3, '诊断'],
  [5, '网络'],
  [4, '设备'],
  [8, '系统'],
  [9, '关于'],
];
let oledPages = defaultPages.slice();
const fields = (id, list) =>
  ($(id).innerHTML = list
    .map(([name, label, type = 'number', args = '']) => {
      if (type === 'check')
        return `<label class="check"><input type="checkbox" name="${name}">${label}</label>`;
      const node = Array.isArray(type)
        ? `<select name="${name}">${type.map((t, i) => `<option value="${Array.isArray(t) ? t[0] : i}">${Array.isArray(t) ? t[1] : t}</option>`).join('')}</select>`
        : `<input type="${type}" name="${name}" ${args} ${['text', 'password'].includes(type) ? 'autocomplete="off"' : 'required'}>`;
      return `<label>${label}${node}</label>`;
    })
    .join(''));
$('styles').innerHTML = styles
  .map(
    (name, i) =>
      `<label><canvas width="128" height="64"></canvas><span><input type="radio" name="style" value="${i}">${name}</span></label>`,
  )
  .join('');
fields('panelColor', [['oled_color', 'OLED 配色', ['黄蓝双色', '纯蓝', '纯白']]]);
fields('panelClock', [['oled_fast', 'OLED 通信速率', ['100 kHz · 标准', '400 kHz · 高速']]]);
fields('webRefresh', [
  ['web_slow', '数据刷新间隔', ['0.5 秒', '1 秒']],
  ['web_direct', '数字变化方式', ['平滑滚动', '直接更新']],
]);
function drawOLED(el, data) {
  const color = +$('appearance').elements.oled_color.value;
  const ctx = el.getContext('2d'),
    img = ctx.createImageData(128, 64);
  for (let y = 0; y < 64; y++)
    for (let x = 0; x < 128; x++) {
      let on = data[x + 128 * (y >> 3)] & (1 << (y % 8));
      img.data.set(
        on ? (color === 2 ? [255, 255, 255, 255] : !color && y < 16 ? [255, 203, 62, 255] : [74, 195, 255, 255]) : [3, 7, 12, 255],
        4 * (128 * y + x),
      );
    }
  ctx.putImageData(img, 0, 0);
}
const sample = (i, page = 0) => Uint8Array.from(atob(samples[i][page]), (c) => c.charCodeAt(0));
const previewPage = $('previewPage');
previewPage.innerHTML = oledPages
  .map(([id, name], i) => `<option value="${id}">${String(i + 1).padStart(2, '0')} · ${name}</option>`)
  .join('');
function previewStyles(step = 0) {
  previewPage.selectedIndex = (previewPage.selectedIndex + step + oledPages.length) % oledPages.length;
  previewPage.syncChoice?.();
  if ($('display').hidden === false && $('idleFields').children.length) paintIdle();
  all('#styles canvas').forEach((el, i) => drawOLED(el, sample(i, +previewPage.value)));
}
$('prevPreview').onclick = () => previewStyles(-1);
$('nextPreview').onclick = () => previewStyles(1);
previewPage.onchange = () => previewStyles();
previewStyles();
fields('visuals', [
  ['brightness', '亮度 <b id="lightValue"></b>', 'range', 'min="0" max="100"'],
  ['start_page', '启动页', oledPages],
  [
    'cycle_s',
    '轮播间隔（秒）',
    [
      [0, '关闭'],
      [5, '5 秒'],
      [10, '10 秒'],
      [15, '15 秒'],
      [30, '30 秒'],
      [60, '60 秒'],
      [120, '120 秒'],
    ],
  ],
  [
    'dim_s',
    '空闲调暗',
    [
      [0, '不调暗'],
      [30, '30 秒'],
      [60, '1 分钟'],
      [120, '2 分钟'],
      [300, '5 分钟'],
      [600, '10 分钟'],
    ],
  ],
  ['scroll_speed', '滚动速度（像素 / 秒）', 'number', 'min="8" max="60"'],
]);
const saverModes = [
  '常亮显示', '颜文字 · 随机漫游', '关闭屏幕', '月薪喵 · 缩小微移',
  '月薪喵 · 原尺寸', '月薪喵 · 半屏漫游', '月薪喵与颜文字 · 轮换', '流水 zzZ',
];
const idleDelays = [
  [0, '不触发'], [10, '10 秒'], [30, '30 秒'], [60, '1 分钟'], [120, '2 分钟'],
  [300, '5 分钟'], [600, '10 分钟'], [1800, '30 分钟'], [3600, '1 小时'],
];
fields('idleFields', [
  ['saver_mode', '电源待机时', saverModes],
  ['saver_s', '待机无操作时长', idleDelays],
  ['saver_on', '输出运行时', saverModes],
  ['saver_on_s', '输出无操作时长', idleDelays],
]);
// Reuse the SSD1306 buffers produced by tests/render.py. Fetch only when visible.
let idleField = 'saver_mode', idleStart = 0, idleTimer, idleVisible = false, idleLoading = false;
function idleFrame(list, index) {
  const data = list[index];
  if (typeof data !== 'string') return data;
  const src = atob(data), dst = new Uint8Array(1024);
  let j = 0;
  for (let i = 0; i < src.length; ++i) {
    const v = src.charCodeAt(i);
    if (v) dst[j++] = v;
    else j += src.charCodeAt(++i);
  }
  return list[index] = dst;
}
// Match the firmware's triangular path and count every crossing, including skipped frames.
function travel(ms, period, span) {
  const phase = (ms + period / 2) % (2 * period);
  return Math.round(Math.min(phase, 2 * period - phase) * span / period);
}
function impacts(ms) {
  return Math.floor((ms + 3600) / 7200) + Math.floor((ms + 2400) / 4800);
}
function facePreview(faces, ms, mixed) {
  // Same shuffle as the panel, with a reproducible preview seed of zero.
  function hash(n) {
    n = (n + 0x9e3779b9) >>> 0;
    n = Math.imul(n ^ (n >>> 16), 0x7feb352d);
    n = Math.imul(n ^ (n >>> 15), 0x846ca68b);
    return (n ^ (n >>> 16)) >>> 0;
  }
  const step = Math.floor(impacts(ms) / (mixed ? 2 : 1)), order = [0,1,2,3,4,5,6,7,8];
  let random = hash(Math.floor(step / 9));
  for (let i = 8; i > 1; --i) {
    const j = 1 + random % i;
    [order[i], order[j]] = [order[j], order[i]];
    random = hash(random);
  }
  const sprite = idleFrame(faces, order[step % 9]), out = new Uint8Array(1024);
  const left = travel(ms, 7200, 57), top = travel(ms, 4800, 41);
  for (let y = 0; y < 23; ++y) for (let x = 0; x < 71; ++x) {
    if (sprite[((21 + y) >> 3) * 128 + 29 + x] & (1 << ((21 + y) & 7)))
      out[((top + y) >> 3) * 128 + left + x] |= 1 << ((top + y) & 7);
  }
  return out;
}
function catPreview(frame, mode, ms) {
  if (mode === 4) return frame;
  const bounce = (v, span) => span - Math.abs(Math.floor(v) % (2 * span) - span);
  const half = mode === 5, out = new Uint8Array(1024);
  const left = half ? travel(ms, 7200, 64) : 2 + bounce(ms / 500 + 6, 12);
  const top = half ? travel(ms, 4800, 32) : 1 + bounce(ms / 800 + 3, 6);
  const bit = (x, y) => frame[(y >> 3) * 128 + x] >> (y & 7) & 1;
  // Same area weights as salary_cat_draw(), including the 2-of-4 half-size threshold.
  for (let y = 0; y < (half ? 32 : 56); ++y) {
    const sy = half ? y * 2 : Math.floor(y * 8 / 7), b = half ? 4 : 1 + y % 7;
    for (let x = 0; x < (half ? 64 : 112); ++x) {
      const sx = half ? x * 2 : Math.floor(x * 8 / 7), a = half ? 4 : 1 + x % 7;
      const hi = bit(sx, sy) * (8 - a) + bit(sx + 1, sy) * a;
      const lo = bit(sx, sy + 1) * (8 - a) + bit(sx + 1, sy + 1) * a;
      if (hi * (8 - b) + lo * b >= (half ? 32 : 26)) out[((top + y) >> 3) * 128 + left + x] |= 1 << ((top + y) & 7);
    }
  }
  return out;
}
function paintIdle() {
  clearTimeout(idleTimer);
  if (!idleVisible || document.hidden || $('display').hidden) return;
  const f = $('appearance').elements, now = Math.floor(performance.now() - idleStart);
  const selected = +f[idleField].value, delay = +f[idleField === 'saver_on' ? 'saver_on_s' : 'saver_s'].value;
  const mode = selected === 6 ? (impacts(now) % 2 ? 1 : 5) : selected;
  const caption = saverModes[mode] + (selected === 6 ? ' · 轮换中' : '') + (!delay && selected ? ' · 未启用' : '');
  if ($('idleCaption').textContent !== caption) put('idleCaption', caption);
  if (!mode) return drawOLED($('idleCanvas'), sample(+f.style.value || 0, +previewPage.value));
  if (mode === 2) return drawOLED($('idleCanvas'), new Uint8Array(1024));
  if (!window.saverFrames) {
    if (idleLoading) return;
    idleLoading = true;
    const script = document.createElement('script');
    script.src = 'saver.js';
    script.onload = paintIdle;
    script.onerror = () => { idleLoading = false; put('idleCaption', '预览加载失败，点击待机或输出重试'); };
    document.head.append(script);
    return;
  }
  const {cat, faces, zzz} = window.saverFrames;
  const frame = mode === 7 ? idleFrame(zzz, Math.floor(now / 800) % zzz.length)
    : mode === 1 ? facePreview(faces, now, selected === 6)
    : catPreview(idleFrame(cat, Math.floor(now / 30) % cat.length), mode, now);
  drawOLED($('idleCanvas'), frame);
  idleTimer = setTimeout(paintIdle, mode === 7 ? 800 - now % 800 : mode === 1 ? 50 : 30);
}
function chooseIdle(field = idleField) {
  idleField = field;
  idleStart = performance.now();
  for (const b of all('[data-idle]')) b.setAttribute('aria-pressed', String(b.dataset.idle === field));
  paintIdle();
}
for (const b of all('[data-idle]')) b.onclick = () => chooseIdle(b.dataset.idle);
$('idleFields').addEventListener('change', e => chooseIdle(e.target.name.startsWith('saver_on') ? 'saver_on' : 'saver_mode'));
new IntersectionObserver(([entry]) => {
  idleVisible = entry.isIntersecting;
  if (idleVisible) chooseIdle(); else clearTimeout(idleTimer);
}).observe($('idleCanvas'));
document.addEventListener('visibilitychange', paintIdle);
fields('keys', [
  ['click', '单击', events],
  ['double_click', '双击', events],
  ['triple_click', '三击', events],
  [
    'hold_ms',
    '长按开关输出',
    [
      [1500, '1.5 秒'],
      [2000, '2 秒'],
      [2500, '2.5 秒'],
      [3000, '3 秒'],
      [4000, '4 秒'],
      [5000, '5 秒'],
    ],
  ],
]);
fields('timed', [
  ['type', '动作', ['时间段', '开机', '关机']],
  ['repeat', '重复', ['一次', '每天', '每周']],
  ['start', '开始时间', 'time', 'value="08:00"'],
  ['end', '结束时间', 'time', 'value="18:00"'],
]);
$('days').innerHTML = Array.from(
  '日一二三四五六',
  (d, i) => `<label><input type="checkbox" checked value="${1 << i}">${d}</label>`,
).join('');
const period = $('period').elements;
period.repeat.value = '1';
period.type.onchange = () => (period.end.parentElement.hidden = period.type.value !== '0');
period.repeat.onchange = () => show('days', period.repeat.value === '2');
fields('conditional', [
  [
    'domain',
    '监控来源',
    [
      [0, '输入'],
      [1, '输出'],
      [2, '温度'],
    ],
  ],
  ['quantity', '读数', []],
  ['compare', '条件', ['大于等于', '小于等于', '大于']],
  ['threshold', '阈值', 'number', 'required min="0" step="0.0001" value="30"'],
  [
    'action',
    '达到条件后',
    [
      ['0', '关机'],
      ['1', '风扇联动'],
    ],
  ],
  ['fan_percent', '风扇目标（0 自动）', 'number', 'min="0" max="100" value="60"'],
  ['duration', '持续时间', 'number', 'min="0" max="60000" step="1" required value="5"'],
  ['duration_unit', '时间单位', [['0', '分钟'], ['1', '秒'], ['2', '小时']]],
]);
const durationLabel = (rule) => (rule.duration ?? rule.minutes) + ' ' + (['分钟', '秒', '小时'][rule.duration_unit] || '分钟');
const thermalNames = ['平均温度', 'T1', 'T2', 'T3', '芯片温度'];
const quantities = [
  ['电流 A', '功率 W', '电压 V', '电量 Wh', '电量 kWh'],
  ['电流 A', '功率 W', '电压 V', '电量 Wh', '电量 kWh', '容量 Ah', '负载率 %', '效率 %', '风扇转速 RPM'],
  thermalNames.map(name => name + ' ℃'),
];
const comparisons = [' ≥ ', ' ≤ ', ' > '];
const metricLabel = (domain, index) => (domain === 2 || index >= 6 ? '' : domain ? '输出' : '输入') + quantities[domain][index];
const cond = $('condition').elements;
cond.domain.value = '1';
function updateCondition() {
  const chip = cond.domain.value === '2' && cond.quantity.value === '4';
  cond.threshold.min = chip ? -10 : 0;
  cond.threshold.max = chip ? 80 : 100000;
  show('chipRuleNote', chip);
  show('energyRuleNote', cond.domain.value !== '2' && [3, 4, 5].includes(+cond.quantity.value));
  show('voltageRuleNote', cond.domain.value === '1' && cond.quantity.value === '2');
  const fan = cond.action.value === '1';
  cond.fan_percent.parentElement.hidden = !fan;
  cond.fan_percent.disabled = !fan;
  const target = +cond.fan_percent.value;
  const result = !fan ? '关闭输出' : target ? '风扇至少 ' + target + '%' : '交还电源自动调速';
  const wait = +cond.duration.value;
  cond.duration.max = cond.duration_unit.value === '2' ? 1000 : 60000;
  if (!quantities[cond.domain.value][cond.quantity.value]) return;
  const [source, unit] = metricLabel(+cond.domain.value, +cond.quantity.value).split(' ');
  put(
    'condSummary',
    source +
      comparisons[cond.compare.value] +
      cond.threshold.value +
      ' ' +
      unit +
      (wait ? ' 持续 ' + durationLabel(values('condition')) : '') +
      ' → ' +
      result +
      (fan ? '。条件解除时恢复原策略。' : '。'),
  );
}
function setQuantities() {
  const thermal = cond.domain.value === '2';
  const labels = quantities[cond.domain.value];
  cond.quantity.replaceChildren(...labels.map((label, i) => new Option(label, i)));
  cond.quantity.value = thermal ? '0' : '1';
  cond.quantity.syncChoice?.();
  updateCondition();
}
cond.domain.onchange = setQuantities;
cond.action.onchange = () => {
  cond.duration.value = cond.action.value === '1' ? 0 : 5;
  cond.duration_unit.value = '0';
  cond.duration_unit.syncChoice?.();
};
$('condition').oninput = $('condition').onchange = updateCondition;
setQuantities();
$('chipBoost').onclick = () => {
  go('automation');
  cond.domain.value = '2';
  setQuantities();
  fill('condition', {domain: 2, quantity: 4, compare: 2, threshold: 55, action: 1,
    duration: 10, duration_unit: 1, fan_percent: 50});
  updateCondition();
  $('condition').scrollIntoView({ block: 'center' });
  toast('已填入示例，添加条件后才会执行', 'info');
};
$('addBoost').onclick = () => {
  go('automation');
  cond.domain.value = '1';
  setQuantities();
  fill('condition', {
    domain: 1,
    quantity: 1,
    compare: 0,
    threshold: 200,
    action: 1,
    duration: 0,
    duration_unit: 0,
    fan_percent: 75,
  });
  updateCondition();
  $('condition').scrollIntoView({ block: 'center' });
};
$('quickFan').onclick = () => {
  go('overview');
  $('fanForm').scrollIntoView({ block: 'center' });
};
const hex = (n, d = 2) => (Number.isFinite(n) ? '0x' + n.toString(16).padStart(d, '0').toUpperCase() : '—');
fields('profileFields', [
  ['profile', '输出电压解码', profiles],
  ['address', 'PMBus 地址', Array.from({ length: 8 }, (_, i) => [88 + i, hex(88 + i)])],
  ['max_minutes', '最长连续输出（分钟）', 'number', 'min="0" max="10080"'],
  ['extended', '扩展只读采样', 'check'],
]);
function syncRatingOptions() {
  for (const button of all('#ratingOptions button')) {
    button.setAttribute('aria-pressed', String($('ratedWatts').valueAsNumber === +button.value));
  }
}
$('ratedWatts').oninput = syncRatingOptions;
for (const button of all('#ratingOptions button')) {
  button.onclick = () => {
    $('ratedWatts').value = button.value;
    syncRatingOptions();
  };
}
fields('bootFields', [
  ['boot_mode', '上电后的输出状态', ['保持待机', '自动开启输出', '恢复掉电前状态']],
  ['fast_boot', '<span class="fastBoot"><svg aria-hidden="true" width="17" height="17" viewBox="0 0 24 24"><path fill="currentColor" d="M14 1 3 14h8l-1 9 11-14h-8z"/></svg>Fast Boot</span>', 'check'],
  ['self_test', '带输出自检', 'check'],
  ['ac_recover', 'AC 恢复输出', 'check'],
  ['ac_delay', '恢复延迟（秒）', 'number', 'min="0" max="60" value="10"'],
]);
function bootHint() {
  const f = $('advanced').elements;
  f.ac_delay.disabled = !f.ac_recover.checked;
  const lines = [
    ['上电后保持待机。', '上电检查通过后自动开启输出。', '仅在掉电前已正常输出时重新开启。'][+f.boot_mode.value],
    f.self_test.checked ? '自检会先接通再关断输出。' : f.fast_boot.checked ? '跳过加载画面，保留约 0.5 秒按键窗口。' : '',
    !f.ac_recover.checked ? 'AC 波动导致关断后，等待手动处理。'
      : f.ac_delay.value === '0' ? 'AC 恢复且检查通过后立即尝试一次，无额外延迟。'
      : 'AC 恢复后倒计时 ' + (f.ac_delay.value || '—') + ' 秒，检查通过后尝试一次，可按键取消。',
  ];
  if (f.ac_recover.checked) lines.push('D495E-S1 仅在确认交流恢复且只剩输入欠压锁存时尝试清除一次，复查通过后才启动。');
  put('bootHint', lines.join(''));
}
$('bootFields').oninput = $('bootFields').onchange = bootHint;
fields('wifi', [
  [
    'boot_network',
    '开机联网方式',
    [
      [3, '自动切换'],
      [1, '仅设备热点'],
      [2, '仅连路由器'],
      [7, '热点 + 路由器'],
      [0, '关闭 Wi-Fi'],
    ],
  ],
  [
    'tx_dbm',
    'Wi-Fi 发射上限',
    [
      [20, '20 dBm · 最强'],
      [18, '18 dBm'],
      [14, '14 dBm · 均衡'],
      [11, '11 dBm'],
      [5, '5 dBm · 近距'],
    ],
  ],
  ['sta_ssid', '路由器 Wi-Fi 名称', 'text', 'maxlength="32" placeholder="选择网络或手动输入"'],
  ['sta_pass', 'Wi-Fi 新密码', 'password', 'maxlength="63"'],
  ['ap_ssid', '热点名称', 'text', 'required maxlength="32"'],
  ['ap_pass', '热点新密码', 'password', 'minlength="8" maxlength="63"'],
  ['standby_eco', '待机节能', 'check'],
]);
const calLabels = {
  vout: 'D495 输出 V',
  linear_offset: '标准输出 V',
  iout: '输出 A',
  pout: '输出 W',
  vin: '输入 V',
  iin: '输入 A',
  pin: '输入 W',
  temp1: '电源 T1 ℃',
  temp2: '电源 T2 ℃',
  temp3_offset: '电源 T3 ℃',
};
const calKeys = {
  vout: 'vout',
  linear_offset: 'vout',
  iout: 'iout',
  pout: 'pout',
  vin: 'vin',
  iin: 'iin',
  pin: 'pin',
  temp1: 't1',
  temp2: 't2',
  temp3_offset: 't3',
};
const calLimits = {
  vout: 10,
  linear_offset: 10,
  iout: 100,
  vin: 100,
  iin: 50,
  pin: 2000,
  pout: 2000,
  temp1: 100,
  temp2: 100,
  temp3_offset: 100,
};
$('calFields').innerHTML = Object.entries(calLabels)
  .map(
    ([k, l]) =>
      `<label class="calRow"><span>${l}</span><span id="source-${k}">—</span><input type="number" min="${-calLimits[k] + 0.0001}" max="${calLimits[k] - 0.0001}" required name="${k}" step="0.0001" aria-label="${l} 偏移"><b id="adjust-${k}">—</b></label>`,
  )
  .join('');
const fmt = (n, d = 1, u = '') => (Number.isFinite(n) ? n.toFixed(d) + u : '—');
const span = (n) =>
  [Math.floor(n / 3600), Math.floor(n / 60) % 60, n % 60].map((i) => String(i).padStart(2, '0')).join(':');
const safe = (x) => String(x ?? '').replace(/[<>&"']/g, (c) => `&#${c.charCodeAt(0)};`);
// Only the displayed text is interpolated. Controls and alarms always use the newest sample.
const liveValues = new Map();
let rolling = 0, lastRefresh = 0, refreshGap = 500;
function rollDuration(from, to, precision, gap) {
  const steps = Math.abs(to - from) * 10 ** precision;
  const distance = Math.min(1, Math.log10(1 + steps) / 3);
  return Math.min(460, Math.max(110, gap * (0.36 + 0.54 * distance)));
}
function rollFrame(now) {
  rolling = 0;
  for (const [el, a] of liveValues) {
    const t = Math.max(0, Math.min(1, (now - a.start) / a.duration));
    if (t === 1 || cfg.web_direct || !online || d.alarm || document.hidden || !el.isConnected || reduced.matches) {
      el.textContent = a.target;
      liveValues.delete(el);
      continue;
    }
    // Smooth acceleration and braking, with no filter blur or overshoot.
    const eased = t * t * (3 - 2 * t);
    const value = a.from + (a.to - a.from) * eased;
    const text = a.prefix + value.toFixed(a.precision) + a.unit;
    if (text !== el.textContent) el.textContent = text;
  }
  if (liveValues.size) rolling = requestAnimationFrame(rollFrame);
}
function liveText(el, target) {
  if (cfg.web_direct) {
    liveValues.delete(el);
    if (el.textContent !== target) el.textContent = target;
    return;
  }
  if (liveValues.get(el)?.target === target && online && !d.alarm && !document.hidden && !reduced.matches) return;
  liveValues.delete(el);
  if (target === el.textContent) return;
  const number = /^(实测 |~)?(-?\d+(?:\.\d+)?)([^\d]*)$/;
  const old = el.textContent.match(number), next = target.match(number);
  if (!old || !next || old[1] !== next[1] || old[3] !== next[3] || !online || d.alarm ||
      document.hidden || reduced.matches || el.closest('[hidden]') || +next[2] === 0) {
    el.textContent = target;
    return;
  }
  const precision = next[2].split('.')[1]?.length || 0;
  const from = +old[2], to = +next[2];
  liveValues.set(el, {target, start: performance.now(), from, to, precision,
    prefix: next[1] || '', unit: next[3], duration: rollDuration(from, to, precision, refreshGap)});
  if (!rolling) rolling = requestAnimationFrame(rollFrame);
}
function rows(id, arr) {
  const root = $(id);
  const animate = ['thermal', 'coolRows', 'signalRows'].includes(id);
  arr.forEach(([k, v, b], i) => {
    let row = root.children[i];
    if (!row) {
      row = document.createElement('div');
      row.className = 'kv';
      row.append(document.createElement('span'), document.createElement('b'));
      root.append(row);
    }
    const [key, value] = row.children;
    if (key.textContent !== k) {
      key.textContent = k;
      liveValues.delete(value);
      value.textContent = '';
    }
    value.className = b ? 'dot ok' : '';
    const text = String(v ?? '—');
    if (animate) liveText(value, text);
    else value.textContent = text;
  });
  while (root.children.length > arr.length) root.lastChild.remove();
}
let d = {},
  cfg = {},
  net = {},
  tab = 'overview',
  lastAlarm = 0,
  lastStaConnected = false,
  online = false,
  updating = false,
  rebooting = false,
  toastTimer,
  historyData = [],
  timer,
  demoStart,
  demoOutputStart = -7623000,
  lastFan = null,
  refreshBusy = false,
  screenBusy = false,
  trendLoaded = false,
  trendRetryAt = 0,
  energyUnit = 'auto';
const sampleData = {
  fw: '3.6.8',
  chip: 'ESP32-C3 r0.4',
  build_date: 'Dec 22 2026',
  build_time: '10:35:42',
  idf: 'v6.1',
  chip_temp: 47.5,
  chip_temp_seq: 1,
  chip_min: 36.8,
  chip_max: 51.3,
  chip_mean: 45.6,
  chip_count: 13266,
  clock_ready: true,
  device_id: 'D495E-S1_20EA',
  ap_name: 'D495E-S1_20EA',
  dell_volts: 12.603,
  fan_config: 128,
  fan_mode: 'percent',
  fan_target: 60,
  current_page: 0,
  vout_note: '戴尔兼容',
  mfr_model: 'D495E-S1',
  mfr_id: 'DELTA',
  mfr_serial: 'DEMO-0123456',
  mfr_rev: 'A01',
  state: 'ON',
  ac_ok: true,
  pwr_ok: true,
  pmbus_online: true,
  uptime: 26532,
  connected_ssid: 'Studio Wi-Fi',
  sta_ip: '192.168.31.158',
  ap_ip: '192.168.4.1',
  ap_tx_dbm: 20,
  tx_dbm: 20,
  sta_rssi: -51,
  cpu_min_mhz: 160,
  cpu_max_mhz: 160,
  sta_connected: true,
  vin: 229.6,
  iin: 1.42,
  pin: 321.8,
  vout: 12.22,
  iout: 24.36,
  pout: 297.7,
  t1: 36.4,
  t2: 42.8,
  t3: 33,
  fan: 4250,
  load: 60.1,
  max_pout: 495,
  rating: 495,
  max_iout: 40.57,
  efficiency: 92.5,
  energy: 358.24,
  input_wh: 392.6,
  min_heap: 95744,
  largest_heap: 82304,
  energy_ah: 29.32,
  peak: 389.5,
  loss: 24.1,
  raw_vout: 6276,
  vout_mode: 255,
  vout_exp: -1,
  status_word: 2,
  status_cml: 2,
  status_byte: 2,
  flags: 'CML',
  address: 88,
  profile: 1,
  polls: 3467,
  reset_cause: 'POWERON', nvs_attempts: 3, nvs_errors: 0,
  oled_errors: 0, bus_waits: 0, bus_resets: 0, pm_misses: 0, pm_max_ms: 83,
  failed: 0,
  age_ms: 127,
  free_heap: 141024,
  slot: 'ota_0',
  slot_size: 1966080,
  oled: true,
  style: 0,
};
const mock = {
  status: sampleData,
  deck: {
    style: 0,
    click: 0,
    double_click: 2,
    triple_click: 1,
    oled_color: 0, oled_fast: 0, web_slow: 0, web_direct: 0,
    extended: 0,
    self_test: 0,
    boot_mode: 0,
    fast_boot: 0,
    ac_recover: 1,
    ac_delay: 10,
    linear_offset: 0,
    temp3_offset: 0,
    pages: defaultPages.map((p) => p[0]),
    start_page: 0,
    hold_ms: 2000,
    dim_s: 30,
    saver_mode: 6,
    saver_on: 6,
    saver_s: 30,
    saver_on_s: 60,
    max_minutes: 0,
    cycle_s: 0,
    scroll_speed: 24,
    rated_w: 0,
    address: 88,
    profile: 1,
  },
  settings: {
    ap_enabled: true,
    ap_ssid: 'D495E-S1_20EA',
    brightness: 80,
    wifi_enabled: true,
    sta_ssid: 'Studio Wi-Fi',
    routers: [{name:'Studio Wi-Fi', locked:true}],
    standby_eco: true,
    tx_dbm: 20,
  },
  cal: Object.fromEntries(Object.keys(calLabels).map((k) => [k, k === 'vout' ? 0.383 : 0])),
  tasks: { period: [], condition: [{id: 1, enabled: true, domain: 2, quantity: 4, compare: 2,
    threshold: 55, duration: 10, duration_unit: 1, action: 1, fan_percent: 50}] },
};
function simulate(path, body, del) {
  if (path === 'connect') {
    if (!mock.settings.routers.some(ap => ap.name === body.ssid)) throw Error('请先保存这个 Wi-Fi');
    Object.assign(sampleData, {connecting_ssid:body.ssid, connected_ssid:'', sta_ip:'', sta_connected:false});
    clearTimeout(simulate.join);
    simulate.join = setTimeout(() => {
      Object.assign(sampleData, {connecting_ssid:'', connected_ssid:body.ssid, sta_ip:'192.168.31.158', sta_connected:true});
    }, 1800);
    return {ok:true};
  }
  if (path === 'scan')
    return {
      networks: [
        { name: 'Studio Wi-Fi', signal: -43, locked: true },
        { name: 'Home 2.4G', signal: -58, locked: true },
        { name: 'Guest', signal: -75, locked: false },
      ],
    };
  if (path === 'events/clear') {
    simulate('events');
    mock.events[body.group] = [];
    return {ok:true};
  }
  if (path === 'events') return mock.events ??= {
    errors: [{code:'P402', title:'输出功率超限', alarm:true, detail:'请降低负载 · 同时报出 P404、P405', utc:1704067200,
      sample:{online:true, age_ms:8, peak:526.4, peak_ms:508, rating:495, pin:552.1, pout:503.2, vin:230.4,
        iin:2.43, vout:12.20, iout:41.25, rpm:9080, t1:43.2, t2:54.7, t3:40, status:0x4000}},
      {code:'P203', title:'温度偏高', alarm:true, detail:'请检查散热', utc:0}],
    actions: [{code:'A802', title:'条件关机', detail:'输出功率>=250W', task:3, duration:5, duration_unit:1, value:262.4, utc:1704067230}],
  };
  if (path === 'trend') {
    const now = Date.now();
    return {
      points: Array.from({ length: 24 }, (_, i) => ({
        age_ms: (23 - i) * 1000,
        pin: 320 + i,
        pout: 298 + i,
      })),
    };
  }
  if (path === 'view') {
    if (body.pages) mock.deck.pages = body.pages;
    if (body.page != null) sampleData.current_page = body.page;
    return { ok: true };
  }
  if (path === 'cal' && body) {
    for (const [k, v] of Object.entries(body)) {
      const key = calKeys[k];
      if (Number.isFinite(sampleData[key])) sampleData[key] += mock.cal[k] - v;
    }
  }
  if (path === 'cooling') {
    mock.settings.cooling = structuredClone(body);
    sampleData.fan_manual = false;
    return { ok: true };
  }
  if (path === 'fan') {
    sampleData.fan_standby = !!body.standby;
    sampleData.fan_manual = !body.standby;
    mock.manualTarget = body.percent;
    return { ok: true };
  }
  if (body) {
    let [, kind, action] = path.split('/');
    if (path === 'power') {
      clearTimeout(demoStart);
      sampleData.fan_standby = false;
      if (body.on && !body.ready) {
        sampleData.state = 'STARTING';
        sampleData.pwr_ok = false;
        demoStart = setTimeout(() => {
          if (sampleData.state !== 'STARTING') return;
          simulate('power', { on: true, ready: true });
          refresh();
        }, 1250);
        return { ok: true };
      }
      if (body.on) demoOutputStart = performance.now();
      sampleData.state = body.on ? 'ON' : 'OFF';
      sampleData.pwr_ok = body.on;
      Object.assign(
        sampleData,
        body.on
          ? {
              pout: 297.7,
              pin: 321.8,
              vout: 12.22,
              raw_vout: 6276,
              dell_volts: 12.603,
              iout: 24.36,
              load: 60.1,
              efficiency: 92.5,
              iin: 1.42,
            }
          : {
              pout: 0,
              pin: 5.2,
              vout: 0,
              raw_vout: 0,
              dell_volts: 0,
              iout: 0,
              load: 0,
              efficiency: 0,
              iin: 0.03,
            },
      );
    } else if (path === 'clear_faults') {
      if (sampleData.state === 'FAULT') simulate('power', { on: false });
      Object.assign(sampleData, {
        ac_ok: true,
        alarms: [],
        alarm_code: 0,
        alarm_id: '',
        alarm: '',
        alarm_hint: '',
        status_word: 2,
        flags: 'CML',
        status_temperature: 0,
      });
    } else if (path === 'countdown') {
      mock.stopAt = del ? 0 : performance.now() + body.seconds * 1000;
    } else if (path === 'tasks/clear') mock.tasks = { period: [], condition: [] };
    else if (action === 'add') mock.tasks[kind].push({ ...body, id: Date.now(), enabled: true });
    else if (action === 'delete') mock.tasks[kind] = mock.tasks[kind].filter((t) => t.id !== body.id);
    else if (action === 'toggle') {
      let t = mock.tasks[kind].find((t) => t.id === body.id);
      t.enabled = !t.enabled;
    } else if (path === 'deck' && body.page != null) {
      const { page, ...fields } = body;
      sampleData.current_page = page;
      Object.assign(mock.deck, fields);
    } else if (path === 'settings') {
      const {sta_ssid, sta_pass, forget_ssid, ap_pass, ...rest} = body;
      const known = mock.settings.routers;
      if (forget_ssid) mock.settings.routers = known.filter(a => a.name !== forget_ssid);
      if (sta_ssid) {
        const found = known.find(a => a.name === sta_ssid);
        if (!found) known.push({name:sta_ssid, locked:!!sta_pass});
        else if (sta_pass !== undefined) found.locked = !!sta_pass;
      }
      if (ap_pass !== undefined) mock.settings.ap_pass_set = !!ap_pass;
      Object.assign(mock.settings, rest, {sta_ssid:mock.settings.routers[0]?.name || ''});
    } else if (mock[path]) Object.assign(mock[path], body);
    sampleData.style = mock.deck.style;
    return { ok: true };
  }
  const policy = mock.settings.cooling || example;
  sampleData.cool_mode = policy.mode;
  const running = sampleData.state === 'ON' && sampleData.pwr_ok && sampleData.pmbus_online;
  sampleData.chip_temp_seq = 1 + Math.floor(performance.now() / 2000);
  sampleData.chip_temp = 47.5 + Math.sin(sampleData.chip_temp_seq / 3) * 1.4;
  let boost = -1;
  for (const rule of mock.tasks.condition) {
    if (rule.action !== 1) continue;
    const temps = [sampleData.t1, sampleData.t2, sampleData.t3].filter(Number.isFinite);
    const mean = temps.reduce((sum, t) => sum + t, 0) / temps.length;
    const m = sampleData;
    const input = Number.isFinite(m.pin) ? m.input_wh : NaN;
    const output = Number.isFinite(m.pout) ? m.energy : NaN;
    const reading = [
      [m.iin, m.pin, m.vin, input, input / 1000],
      [m.iout, m.pout, m.vout_estimated ? NaN : m.vout, output, output / 1000,
        Number.isFinite(m.iout) ? m.energy_ah : NaN, m.load, m.efficiency, m.fan],
      [mean, m.t1, m.t2, m.t3, m.chip_temp],
    ][rule.domain][rule.quantity];
    const met = rule.compare === 2 ? reading > rule.threshold : rule.compare ? reading <= rule.threshold : reading >= rule.threshold;
    if (!running || !rule.enabled || !Number.isFinite(reading) || !met) {
      delete rule.since;
      continue;
    }
    rule.since ??= performance.now();
    if (performance.now() - rule.since >= (rule.duration ?? rule.minutes) * ([60000, 1000, 3600000][rule.duration_unit] ?? 60000)) boost = Math.max(boost, rule.fan_percent);
  }
  sampleData.fan_rule = boost >= 0;
  if (sampleData.state !== 'ON') sampleData.fan_manual = false;
  const curve = policy.mode === 2 && !sampleData.fan_manual;
  const temp = chosenTemperature(policy, sampleData);
  sampleData.fan_no_sensor = running && curve && !Number.isFinite(temp);
  const base = sampleData.fan_manual ? mock.manualTarget : curve && Number.isFinite(temp)
    ? interpolate(policy, temp) : policy.mode === 1 ? policy.fixed : 0;
  sampleData.fan_sent = sampleData.fan_target = !running ? (sampleData.fan_standby ? mock.manualTarget : null)
    : sampleData.fan_no_sensor || boost === 0 ? 0 : Math.max(boost, base);
  const eco = mock.settings.standby_eco && sampleData.state === 'OFF' && !sampleData.alarm_code;
  sampleData.cpu_min_mhz = eco ? 40 : 160;
  sampleData.cpu_max_mhz = eco ? 80 : 160;
  if (sampleData.state === 'ON')
    sampleData.output_seconds = Math.floor((performance.now() - demoOutputStart) / 1000);
  if (mock.stopAt != null) {
    sampleData.cd_remaining = Math.max(0, Math.ceil((mock.stopAt - performance.now()) / 1000));
    sampleData.cd_active = sampleData.cd_remaining > 0;
    sampleData.shutdown_source = sampleData.cd_active ? 'countdown' : 'none';
    sampleData.shutdown_remaining = sampleData.cd_remaining;
  }
  sampleData.max_pout = mock.deck.extended ? 495 : null;
  sampleData.rating = mock.deck.rated_w || sampleData.max_pout || 495;
  sampleData.rating_source = mock.deck.rated_w ? 'manual' : sampleData.max_pout ? 'pmbus' : 'model';
  sampleData.load = sampleData.pout * 100 / sampleData.rating;
  sampleData.time = Date.now() / 1000;
  sampleData.uptime = 26532 + Math.floor(performance.now() / 1000);
  return structuredClone(mock[path]);
}
async function api(path, body, del = false) {
  if (demo) return simulate(path, body, del);
  const abort = new AbortController(),
    timeout = setTimeout(() => abort.abort(), path === 'password' ? 22000 : 6000);
  try {
    const r = await fetch('/api/' + path, {
      method: del ? 'DELETE' : body ? 'POST' : 'GET',
      headers: body || del ? { 'Content-Type': 'application/json', 'X-PowerDeck': '1' } : {},
      body: del ? undefined : JSON.stringify(body),
      signal: abort.signal,
      cache: 'no-store',
    });
    if (r.status === 401) {
      location.reload();
      throw Error('登录已过期');
    }
    const data = await r.json();
    if (!r.ok || data.ok === false) throw Error(data.error || '请求失败');
    return data;
  } finally {
    clearTimeout(timeout);
  }
}
function closeToast() {
  clearTimeout(toastTimer);
  $('toast').classList.add('leaving');
  toastTimer = setTimeout(() => show('toast', false), 200);
}
$('hideToast').onclick = closeToast;
function toast(msg, tone = 'ok') {
  clearTimeout(toastTimer);
  const box = $('toast');
  box.className = tone;
  $('toastIcon').innerHTML = svg(tone === 'ok' ? 'check' : tone === 'warn' ? 'warning' : 'clock');
  put('toastText', msg);
  show('toast', true);
  toastTimer = setTimeout(closeToast, tone === 'warn' ? 5000 : 3000);
}
// Disabled native buttons suppress click. Pointer feedback must not execute the action.
document.addEventListener('pointerdown', (event) => {
  const button = event.target.closest('button:disabled');
  if (!button) return;
  const hint = rebooting ? '控制板正在重启' : updating ? '固件正在更新，请稍候' : !online ? '设备未连接，请等待自动重连' :
    ['reboot','install'].includes(button.id) && d.state !== 'OFF' ? '请先关闭输出并等待进入待机，再' + (button.id === 'reboot' ? '重启控制板' : '升级固件') :
    button.id === 'install' ? (demo ? '演示模式无法写入固件' : '请先选择固件文件') :
    button.id === 'power' ? (!d.ac_ok ? '交流输入异常，请检查供电' : '请先排除故障并清除锁存') :
    button.id === 'factoryReset' ? '请先关闭输出并清除故障，再恢复出厂设置' :
    button.closest('#period,#periodList') ? '时钟尚未同步，请连接网络校时' : '正在处理，请稍候';
  toast(hint, 'warn');
}, true);
async function dialog(title, msg, yes = '知道了', cancel = false, tone = '', reason = '') {
  closeChoices();
  const m = $('modal');
  if (m.open && m._closeDialog) await m._closeDialog(false);
  if (reason === 'disconnect' && online) return false;
  return new Promise((resolve) => {
    m.dataset.reason = reason;
    put('modalTitle', title);
    put('message', msg);
    put('confirm', yes);
    put('dismiss', yes === '取消恢复' ? '仅收起' : '取消');
    show('dismiss', cancel);
    const level = tone || (cancel ? 'ask' : 'notice');
    m.dataset.tone = level;
    $('modalIcon').innerHTML = svg(
      level === 'danger' && title.includes('输出')
        ? 'power'
        : ['warning', 'fault', 'danger', 'error'].includes(level)
          ? 'warning'
          : title.includes('风扇')
            ? 'fan'
            : title.includes('输出')
              ? 'power'
              : 'pulse',
    );
    m.classList.toggle('danger', level === 'danger');
    m.showModal();
    let closing = false,
      finishClose;
    const animationDone = new Promise((done) => {
      finishClose = done;
    });
    const close = (v) => {
      if (closing) return animationDone;
      closing = true;
      m.classList.add('closing');
      const reduced = matchMedia('(prefers-reduced-motion: reduce)').matches;
      setTimeout(
        () => {
          if (m.open) m.close();
          m.classList.remove('closing', 'danger');
          m._closeDialog = null;
          resolve(v);
          finishClose();
        },
        reduced ? 0 : 200,
      );
      return animationDone;
    };
    m._closeDialog = close;
    $('dismiss').onclick = () => close(false);
    $('confirm').onclick = () => close(true);
    m.oncancel = (e) => {
      e.preventDefault();
      close(false);
    };
    if (cancel) $('dismiss').focus();
  });
}
function error(e) {
  return dialog('操作未完成', e.message || String(e), '知道了', false, 'error');
}
const action = (id, fn) => ($(id).onclick = () => Promise.resolve().then(fn).catch(error));
function submit(id, fn) {
  $(id).onsubmit = async (e) => {
    e.preventDefault();
    const btn = e.submitter || $(id).querySelector('button:not([type=button])');
    if (btn.disabled) return;
    btn.disabled = true;
    try {
      await fn(btn);
    } catch (err) {
      await error(err);
    } finally {
      btn.disabled =
        id === 'period'
          ? !timeReady()
          : id === 'factoryForm' ? !online || d.state !== 'OFF' || updating || rebooting
          : id === 'update' && (!online || d.state !== 'OFF' || !$('file').files.length || demo);
    }
  };
}
function fill(id, values) {
  const el = $(id).elements;
  for (const [key, val] of Object.entries(values)) {
    const input = el.namedItem(key);
    if (!input || val == null) continue;
    if (input.type === 'checkbox') input.checked = !!val;
    else input.value = val;
    input.syncChoice?.();
  }
}
function values(id) {
  const obj = {};
  for (const e of $(id).elements) {
    if (!e.name || e.disabled || (e.type === 'radio' && !e.checked)) continue;
    obj[e.name] =
      e.type === 'checkbox'
        ? e.checked
        : ['text', 'password', 'time'].includes(e.type)
          ? e.value
          : Number(e.value);
  }
  return obj;
}
function sensorSample() {
  const valid = Number.isFinite(d.chip_temp) && Number.isInteger(d.chip_temp_seq) && d.chip_temp_seq > 0;
  put('chipNow', fmt(d.chip_temp, 1, ' ℃'));
  for (const [id, v] of [
    ['chipLow', d.chip_min],
    ['chipHigh', d.chip_max],
    ['chipMean', d.chip_mean],
  ])
    put(id, fmt(v, 1, ' ℃'));
  put('chipResult', online ? `开机以来已自动采样 ${d.chip_count || 0} 次` : '等待设备连接');
  put('sensorState', !valid ? '读数不可用' : demo ? '模拟读数' : '自动采样中');
  $('sensorState').className = 'badge' + (valid ? ' good' : '');
}
function renderEnergy() {
  const unit = energyUnit === 'auto' ? ['Wh', 'Ah', 'kWh'][Math.floor(performance.now() / 5000) % 3] : energyUnit;
  const value = unit === 'Ah' ? d.energy_ah : d.energy;
  const degrees = (wh) => Number.isFinite(wh) ? fmt(wh / 1000, 4) : '—';
  put('energyUnit', unit === 'kWh' ? '度' : unit);
  put('energyValue', unit === 'kWh' ? degrees(value) : fmt(value, 2));
  put('inputKwh', degrees(d.input_wh));
}
function setEnergyUnit(unit) {
  energyUnit = unit;
  try { localStorage.setItem('powerdeck-energy-unit', unit); } catch {}
  renderEnergy();
}
try {
  const saved = localStorage.getItem('powerdeck-energy-unit');
  if (['Wh', 'Ah', 'kWh', 'auto'].includes(saved)) energyUnit = saved;
} catch {}
$('energyUnitChoice').value = energyUnit;
$('energyUnitChoice').onchange = (e) => setEnergyUnit(e.target.value);

function duration(seconds) {
  if (!Number.isFinite(seconds)) return '—';
  const units = ['d', 'h', 'm', 's'];
  const values = [
    Math.floor(seconds / 86400),
    Math.floor(seconds / 3600) % 24,
    Math.floor(seconds / 60) % 60,
    seconds % 60,
  ];
  const first = values.findIndex((n, i) => n > 0 || i === 3);
  return values
    .slice(first)
    .map((n, i) => String(n).padStart(i ? 2 : 1, '0') + units[first + i])
    .join(' ');
}
function timeReady() {
  return online && !updating && d.clock_ready && Number.isFinite(d.time) && d.time >= 1704067200;
}
function renderClock() {
  const ready = timeReady();
  const stamp = ready ? new Date((d.time + 28800) * 1000).toISOString() : '';
  const state = !online ? '已断开' : updating ? '升级中' : d.sta_connected ? '网络校时中' : '未联网';
  put('deviceTime', ready ? stamp.slice(11, 19) : state);
  put(
    'clock',
    ready
      ? (demo ? '模拟时间' : d.sta_connected ? '已校时' : '离线走时') + ' · 北京时间 ' + stamp.slice(0, 10) + ' ' + stamp.slice(11, 19)
      : !online ? '通信中断 · 暂时无法读取设备时间' : state + ' · 定时任务暂停，完成网络校时后启用',
  );
  $('period').querySelector('button:not([type=button])').disabled = !ready;
  all('#periodList [data-enable]').forEach((e) => (e.disabled = !ready));
}
function render() {
  const on = ['ON', 'STARTING'].includes(d.state),
    fault = d.state === 'FAULT';
  put('version', 'PowerDeck v' + d.fw);
  put('model', d.mfr_model || 'Dell PSU');
  put('link', !online ? '连接中断' : demo ? '模拟在线' : '设备在线');
  $('link').className = 'badge ' + (online ? 'good' : 'bad');
  put('state', { ON: '运行中', STARTING: '启动中', OFF: '待机中', FAULT: '故障' }[d.state] || '—');
  $('state').className =
    'badge ' + (fault ? 'bad' : d.state === 'STARTING' ? 'starting' : on ? 'good' : 'standby');
  put('psuWatts', fmt(d.pout, d.pout >= 1000 ? 0 : 1, 'W'));
  $('ledRed').setAttribute('fill', d.ac_ok ? '#ff4e54' : '#3e5164');
  $('led').setAttribute('fill', d.state === 'ON' && d.pwr_ok ? '#55fca3' : '#3e5164');
  const recovering = fault && d.alarm_id === 'E003' && Number.isFinite(d.recovery_seconds) && d.recovery_seconds >= 0;
  const recoverText = [d.ac_ok ? '交流已恢复' : '等待交流恢复',
    d.recovery_seconds > 0 ? d.recovery_seconds + '秒后尝试恢复' : '',
    d.ac_ok ? d.recovery_wait : ''].filter(Boolean).join(' · ');
  $('power').disabled = !recovering && (fault || (!on && !d.ac_ok));
  $('power').classList.toggle('offAction', on || recovering);
  $('power').firstElementChild.innerHTML = svg('power');
  $('power').lastElementChild.textContent = recovering ? '取消恢复' : fault
    ? '输出锁定'
    : d.state === 'STARTING'
      ? '取消启动'
      : on
        ? '关闭输出'
        : '开启输出';
  show('clear', !recovering && (fault || d.alert));
  const active = d.alarms?.length ? d.alarms : d.alarm ? [{code:d.alarm_id, title:d.alarm, hint:d.alarm_hint}] : [];
  const faultTitle = [d.alarm_id, d.alarm].filter(Boolean).join(' · ');
  const banners = $('alarm');
  show('alarm', active.length > 0);
  // Reuse each banner across polls so focus and transitions survive countdown ticks.
  for (const [i, a] of active.entries()) {
    let el = banners.children[i];
    if (!el) {
      el = document.createElement('button');
      el.innerHTML = svg('warning') + '<b></b><span></span>' + svg('arrow');
      banners.append(el);
    }
    el.className = 'alert' + (fault && !i ? ' critical' : '');
    if (el.querySelector('b').textContent !== a.code) el.querySelector('b').textContent = a.code;
    const text = [a.title, !i && (recovering ? recoverText : d.recovery_wait)].filter(Boolean).join(' · ');
    if (el.querySelector('span').textContent !== text) el.querySelector('span').textContent = text;
    el.title = (a.hint || '') + ' · 查看诊断';
  }
  while (banners.children.length > active.length) banners.lastElementChild.remove();
  const summaries = active.map(a => [a.code, a.title, a.hint].filter(Boolean).join(' · '));
  put('faultDetail', summaries.join('\n') || '当前无活动告警');
  all('[data-value]').forEach((el) => {
    let k = el.dataset.value;
    if (k === 'load' && d.load > 0 && d.load < 0.1) {
      liveText(el, d.load < 0.005 ? '<0.01' : fmt(d.load, 2));
      return;
    }
    const prefix = k === 'vout' && d.vout_estimated && Number.isFinite(d.vout) ? '~' : '';
    liveText(el, prefix + fmt(d[k], ['vout', 'iin', 'iout', 'energy'].includes(k) ? 2 : 1));
  });
  const temps = [d.t1, d.t2, d.t3].filter(Number.isFinite);
  liveText($('avgTemp'), temps.length ? fmt(temps.reduce((a, b) => a + b, 0) / temps.length) : '—');
  renderEnergy();
  const sourceName = { manual: '手动', pmbus: '电源上报', model: '型号参考' }[d.rating_source] || '额定';
  const ratingLabel = d.rating > 0 ? sourceName + ' ' + Number(d.rating.toFixed(2)) + ' W'
    : d.rating_source === 'conflict' ? '上报与型号不符' : '额定功率未知';
  put('rating', d.rating_source === 'manual' && d.rating > 0 ? '额定 ' + d.rating + ' W' : ratingLabel);
  put('ratingNow', d.rating_source === 'conflict' ? '请按铭牌设置' : '当前 · ' + ratingLabel);
  const load = Math.min(100, Math.max(0, d.load || 0));
  $('level').style.width = load + '%';
  $('level').className = load >= 85 ? 'load-hot' : load >= 60 ? 'load-warm' : 'load-cool';
  const outputTime = [d.state === 'ON' ? '本次输出时长' : '上次输出', duration(d.output_seconds)];
  const source = { countdown: '倒计时关机', timer: '定时关机', condition: '条件关机', limit: '输出上限' }[d.shutdown_source];
  const remaining = source ? [[source + '剩余', duration(d.shutdown_remaining)]] :
    d.shutdown_source === 'sync' ? [['定时关机', '待校时']] :
    d.limit_reached ? [['连续输出', '到时已关闭']] : [];
  put('sessionTitle', outputTime[0]);
  put('sessionTime', outputTime[1]);
  rows('signalRows', [
    ...remaining,
    ['交流输入', d.ac_ok ? '正常' : '异常', d.ac_ok],
    ['输出就绪', d.pwr_ok ? '正常' : '未就绪', d.pwr_ok],
    ['PMBus', d.pmbus_online ? '在线' : '离线', d.pmbus_online],
    ['转换效率', fmt(d.efficiency, 1, ' %')],
  ]);
  rows('thermal', [
    ['电源 T1', fmt(d.t1, 1, ' ℃')],
    ['电源 T2', fmt(d.t2, 1, ' ℃')],
    ['电源 T3', fmt(d.t3, 1, ' ℃')],
    ['芯片温度', fmt(d.chip_temp, 1, ' ℃')],
    ['风扇 1', fmt(d.fan, 0, ' RPM')],
    ...(d.fan2 == null ? [] : [['风扇 2', fmt(d.fan2, 0, ' RPM')]]),
  ]);
  put(
    'limitNote',
    d.limit_reached
      ? '已达到连续输出上限，输出已关闭。'
      : cfg.max_minutes
        ? `连续输出上限 ${cfg.max_minutes} 分钟` +
          (d.limit_remaining ? ` · 剩余 ${span(d.limit_remaining)}` : '')
        : '未设置连续输出上限',
  );
  put('countdown', d.cd_active ? span(d.cd_remaining) : '未启动');
  const countAction = $('countAction');
  countAction.formNoValidate = !!d.cd_active;
  countAction.className = d.cd_active ? 'danger' : 'primary';
  put('countAction', d.cd_active ? '取消定时' : '开始倒计时');
  renderClock();
  rows('identity', [
    ['制造商', d.mfr_id],
    ['型号', d.mfr_model],
    ['硬件修订', d.mfr_rev],
    ['序列号', d.mfr_serial],
    ['UUID', d.device_id],
    ['生产地点', d.mfr_location],
    ['生产日期', d.mfr_date],
    ['最大电流', fmt(d.max_iout, 2, ' A')],
    ['上报上限', fmt(d.max_pout, 1, ' W')],
    ['负载率依据', ratingLabel],
  ]);
  rows('bus', [
    ['设备地址', hex(d.address)],
    ...(d.alarm_id === 'E003' ? [['AC 恢复', d.recovery_wait || '已关断'],
      ['输入明细 0x7C', hex(d.status_input)], ['状态字 0x79', hex(d.status_word, 4)]] : []),
    ['电压解码', d.pmbus_online ? profiles[d.profile] : '—'],
    ['电压来源', d.vout_note],
    ['0x8B 原始值', String(d.raw_vout ?? '—')],
    ['VOUT_MODE', hex(d.vout_mode)],
    ['换算指数', String(d.vout_exp ?? '—')],
    ['风扇配置 0x3A', hex(d.fan_config)],
    ['本轮电压复读', String(d.vout_retries ?? 0) + ' 次'],
    ['戴尔换算 · 校准前', fmt(d.dell_volts, 3, ' V')],
    ['标准换算 · 校准前', fmt(d.linear_volts, 3, ' V')],
    ['协议修订 / 能力', hex(d.revision) + ' / ' + hex(d.capability)],
    ['最近采样', fmt(d.age_ms, 0, ' ms 前')],
    ['采样轮数 / 本轮基础读取失败', d.polls + ' / ' + d.failed],
    ['OLED 写失败 / PMBus 无响应', (d.oled_errors ?? '—') + ' / ' + (d.pm_misses ?? '—')],
    ['总线等待超时 / 复位尝试', (d.bus_waits ?? '—') + ' / ' + (d.bus_resets ?? '—')],
    ['开机以来最长采样', fmt(d.pm_max_ms, 0, ' ms')],
    ['配置与日志写入 / 失败', (d.nvs_attempts ?? '—') + ' / ' + (d.nvs_errors ?? '—')],
    ['本次启动原因', d.reset_cause ?? '—'],
    ['功率损耗', fmt(d.loss, 1, ' W')],
  ]);
  put('word', hex(d.status_word, 4));
  put(
    'flags',
    d.flags === 'none'
      ? '无置位标志'
      : d.flags
        ? d.flags
            .split(',')
            .map(
              (k) =>
                ({
                  VOUT: '输出电压',
                  IOUT: '输出电流',
                  INPUT: '输入异常',
                  MFR: '厂商告警',
                  'PG#': '未就绪',
                  FANS: '风扇',
                  OFF: '输出关闭',
                  CML: '通信或逻辑告警',
                  TEMP: '温度异常',
                  BUSY: '忙',
                  VOUT_OV: '输出过压',
                  IOUT_OC: '输出过流',
                  VIN_UV: '输入欠压',
                })[k] || k,
            )
            .join(' · ')
        : '暂无状态字',
  );
  rows(
    'bytes',
    ['byte', 'vout', 'iout', 'input', 'temperature', 'cml', 'other', 'mfr', 'fans'].map((k, i) => [
      ['汇总', '输出电压', '输出电流', '输入', '温度', '通信', '其他', '厂商', '风扇'][i],
      hex(d['status_' + k]),
    ]),
  );
  const regs = [
    ['88', '输入电压', 'vin', 'V'],
    ['89', '输入电流', 'iin', 'A'],
    ['8B', '输出电压', 'vout', 'V'],
    ['8C', '输出电流', 'iout', 'A'],
    ['8D', '电源 T1', 't1', '℃'],
    ['8E', '电源 T2', 't2', '℃'],
    ['8F', '电源 T3', 't3', '℃'],
    ['90', '风扇 1', 'fan', 'RPM'],
    ['91', '风扇 2', 'fan2', 'RPM'],
    ['96', '输出功率', 'pout', 'W'],
    ['97', '输入功率', 'pin', 'W'],
    ['3B', '风扇目标', 'fan_target', d.fan_mode === 'rpm' ? 'RPM' : '%'],
    ['A0', '最低输入电压', 'min_vin', 'V'],
    ['A1', '最高输入电压', 'max_vin', 'V'],
    ['A2', '最大输入电流', 'max_iin', 'A'],
    ['A3', '最大输入功率', 'max_pin', 'W'],
    ['A6', '最大输出电流', 'max_iout', 'A'],
    ['A7', '上报输出上限', 'max_pout', 'W'],
  ];
  $('raw').innerHTML = regs
    .map(
      ([reg, l, k, u]) =>
        `<tr><td>0x${reg}</td><td>${l}</td><td>${hex(d['raw_' + k], 4)}</td><td>${k === 'vout' && d.vout_estimated ? '~' : ''}${fmt(d[k], u === 'RPM' ? 0 : 2, ' ' + u)}</td></tr>`,
    )
    .join('');
  put(
    'voltageHelp',
    d.vout_ratio
      ? '电压读取失败，本轮用输出功率除以输出电流估算。估算值仅供参考。'
      : d.vout_mode === 255 && d.profile === 1
        ? '戴尔兼容模式取 0xFF 低五位，指数为 −1。功率独立读取，原始电压为 0 时显示 0.00 V。'
        : '输出功率由电源独立上报。带 ~ 的电压仅供参考，不参与保护。',
  );
  renderFan();
  renderCalibration();
  renderNetworkName();
  all('#pageOrder [data-page]').forEach((e) =>
    e.classList.toggle('selected', Number(e.dataset.page) === d.current_page),
  );
  const cpu = d.cpu_max_mhz
    ? (d.cpu_min_mhz === d.cpu_max_mhz ? '' : d.cpu_min_mhz + '–') + d.cpu_max_mhz + ' MHz'
    : '—';
  const signal = d.sta_connected ? fmt(d.sta_rssi, 0, ' dBm') : '未连接';
  put('cpuRange', cpu);
  put('txLimit', fmt(d.tx_dbm, 1, ' dBm'));
  put('staSignal', signal);
  rows('runtime', [
    ['开机时长', duration(d.uptime)],
    outputTime,
    ['可用内存', fmt(d.free_heap / 1024, 1, ' KiB')],
    ['开机后最低可用内存', fmt(d.min_heap / 1024, 1, ' KiB')],
    ['最大连续空闲块', fmt(d.largest_heap / 1024, 1, ' KiB')],
    ['运行分区', d.slot],
    ['CPU 调频范围', cpu],
    ['无线发射上限', fmt(d.tx_dbm, 2, ' dBm')],
    ['路由器信号', signal],
    ['OLED', d.oled ? '已初始化' : '未检测到'],
    ['PMBus', d.pmbus_online ? '在线' : '离线', d.pmbus_online],
  ]);
  rows('buildInfo', [
    ['固件版本', 'PowerDeck v' + d.fw],
    ['UUID', d.device_id],
    ['构建日期', d.build_date],
    ['构建时间', d.build_time],
    ['芯片及修订', d.chip],
    ['ESP-IDF', d.idf],
  ]);
  sensorSample();
  rows('info', [
    ['固件', 'PowerDeck v' + d.fw],
    ['芯片', d.chip],
    ['开机时长', duration(d.uptime)],
    ['剩余内存', fmt(d.free_heap / 1024, 1, ' KiB')],
    ['使用中的分区', d.slot],
    ['升级槽容量', fmt(d.slot_size / 1048576, 3, ' MiB')],
    ['OLED', d.oled ? '已初始化' : '未检测到'],
  ]);
  updateWifiStatus();
  put('netInfo', d.ap_ip ? (d.temporary_ap ? '临时热点 ' : '设备热点 ') + (d.ap_name || '') + ' · ' + d.ap_ip +
      (!net.ap_pass_set ? '。当前配置为开放热点，建议设置密码。' : '') : '设备热点未开启');
  $('factoryReset').disabled = $('reboot').disabled = !online || d.state !== 'OFF' || updating || rebooting;
  $('install').disabled = d.state !== 'OFF' || !$('file').files.length || updating || demo;
  if (!updating)
    put(
      'otaNote',
      demo
        ? '演示模式不会写入设备。'
        : d.state !== 'OFF'
          ? '请先关闭输出并清除故障。'
          : '升级完成后自动重启。设置、校准和任务会保留。',
    );
  const others = summaries.length > 1 ? '\n' + summaries.slice(1).join('\n') : '';
  const recoveryMessage = '输出已关断。' + recoverText + '。\n按 BOOT 或点击“取消恢复”可阻止自动启动。' + others;
  const modal = $('modal');
  const faultMessage = recovering ? recoveryMessage : [
    fault ? '输出已关断。排除故障后再清除锁存。' : '设备告警',
    (d.alarm_hint || '') + others,
    Number.isFinite(d.status_word) ? '状态字 ' + hex(d.status_word, 4) : '',
  ].filter(Boolean).join('\n');
  if (modal.open && lastAlarm && /^(fault|warning)$/.test(modal.dataset.tone) &&
      /^(取消恢复|查看诊断)$/.test($('confirm').textContent)) {
    if (!d.alarm_code || (!recovering && $('confirm').textContent === '取消恢复' && d.alarm_code === lastAlarm))
      modal._closeDialog?.(false);
    else if (d.alarm_code === lastAlarm && $('message').textContent !== faultMessage) put('message', faultMessage);
  }
  if (d.alarm_code && d.alarm_code !== lastAlarm)
    dialog(
      faultTitle || '未知错误',
      faultMessage,
      recovering ? '取消恢复' : '查看诊断',
      true,
      fault ? 'fault' : 'warning',
    ).then((v) => {
      if (v && recovering) cancelRecovery().catch(error);
      else if (v) go('diagnostics');
    });
  lastAlarm = d.alarm_code;
}
// Use the plotted timestamps, including preloaded device history. Never invent
// a value in a gap or trigger an extra device request on pointer movement.
let plotted, trendPointer;
function hideSample() {
  trendPointer = null;
  $('trendFocus').hidden = true;
}
function showSample() {
  if (!plotted || !trendPointer) return;
  const {points, x, y, w, h, now, sec} = plotted;
  const {left, top} = $('trend').getBoundingClientRect();
  const px = trendPointer.x - left, py = trendPointer.y - top;
  if (px < 41 || px > w - 6 || py < 0 || py > h - 23) return hideSample();
  const target = now - (w - 6 - px) * sec * 1000 / (w - 47);
  let sample = null, distance = 3000;
  for (const a of points) {
    const delta = Math.abs(a[0] - target);
    if (delta <= distance && (Number.isFinite(a[1]) || Number.isFinite(a[2]))) {
      sample = a;
      distance = delta;
    }
  }
  if (!sample) { $('trendFocus').hidden = true; return; }
  const tip = $('trendTip'), pos = x(sample[0]) + 'px';
  $('trendFocus').hidden = false;
  $('trendGuide').style.left = pos;
  tip.querySelector('time').textContent = new Date(sample[0] + 28800000).toISOString().slice(11, 19) + ' · 北京时间';
  const rows = tip.querySelectorAll('b');
  for (const [i, dot] of [$('trendIn'), $('trendOut')].entries()) {
    const v = sample[i + 1];
    dot.hidden = !Number.isFinite(v);
    rows[i].textContent = dot.hidden ? '—' : v.toFixed(1) + ' W';
    if (!dot.hidden) { dot.style.left = pos; dot.style.top = y(v) + 'px'; }
  }
  const tw = tip.offsetWidth, th = tip.offsetHeight;
  tip.style.left = Math.max(0, px + tw + 14 <= w ? px + 14 : px - tw - 14) + 'px';
  tip.style.top = Math.max(0, Math.min(h - th, py - th / 2)) + 'px';
}
function inspectTrend(e) {
  trendPointer = {x: e.clientX, y: e.clientY};
  showSample();
}
$('trend').onpointermove = $('trend').onpointerdown = inspectTrend;
$('trend').onpointerleave = e => { if (e.pointerType !== 'touch') hideSample(); };
$('trend').onpointercancel = hideSample;
document.addEventListener('pointerdown', e => { if (e.target !== $('trend')) hideSample(); });
window.addEventListener('scroll', hideSample, {passive: true, capture: true});
function chart() {
  if (tab !== 'overview') return hideSample();
  const el = $('trend'),
    ctx = el.getContext('2d'),
    w = el.clientWidth,
    h = el.clientHeight,
    ratio = devicePixelRatio || 1;
  el.width = w * ratio;
  el.height = h * ratio;
  ctx.scale(ratio, ratio);
  const sec = +$('range').value,
    now = Date.now(),
    points = historyData.filter((a) => now - a[0] <= sec * 1000),
    peak = Math.max(1, ...points.flatMap((a) => a.slice(1).filter(Number.isFinite))),
    step = peak > 500 ? 100 : peak > 160 ? 25 : peak > 30 ? 10 : 1,
    max = Math.ceil((peak * 1.1) / 4 / step) * 4 * step;
  const color = (k) => getComputedStyle(document.documentElement).getPropertyValue('--' + k);
  const x = (t) => w - 6 - ((now - t) * (w - 47)) / (sec * 1000),
    y = (v) => h - 23 - (v * (h - 35)) / max;
  ctx.font = '11px Segoe UI, sans-serif';
  ctx.fillStyle = color('muted');
  ctx.strokeStyle = color('edge');
  ctx.setLineDash([3, 4]);
  for (let k = 0; k < 5; k++) {
    let pos = y((max * k) / 4);
    ctx.fillText((max * k) / 4 + (k === 4 ? ' W' : ''), 0, pos + 4);
    ctx.beginPath();
    ctx.moveTo(41, pos);
    ctx.lineTo(w - 6, pos);
    ctx.stroke();
    ctx.fillText(k === 4 ? '现在' : `−${((4 - k) * sec) / 4}s`, 41 + (k * (w - 70)) / 4, h - 2);
  }
  ctx.setLineDash([]);
  ctx.lineWidth = 2;
  ctx.lineJoin = 'round';
  for (const [idx, c] of [
    [1, '#4577f9'],
    [2, '#0bb495'],
  ]) {
    let prev = null;
    for (const a of points) {
      if (!Number.isFinite(a[idx])) continue;
      const px = x(a[0]),
        py = y(a[idx]);
      if (prev && a[0] - prev[0] <= 6000) {
        const xx = x(prev[0]),
          yy = y(prev[idx]);
        const grad = ctx.createLinearGradient(0, 0, 0, h);
        grad.addColorStop(0, c + '2a');
        grad.addColorStop(1, c + '01');
        ctx.fillStyle = grad;
        ctx.beginPath();
        ctx.moveTo(xx, yy);
        ctx.lineTo(px, py);
        ctx.lineTo(px, h - 23);
        ctx.lineTo(xx, h - 23);
        ctx.fill();
        ctx.strokeStyle = c;
        ctx.beginPath();
        ctx.moveTo(xx, yy);
        ctx.lineTo(px, py);
        ctx.stroke();
      }
      prev = a;
    }
    if (prev) {
      ctx.fillStyle = c;
      ctx.beginPath();
      ctx.arc(x(prev[0]), y(prev[idx]), 3, 0, 2 * Math.PI);
      ctx.fill();
    }
  }
  plotted = {points, x, y, w, h, now, sec};
  showSample();
}
$('range').onchange = chart;
window.addEventListener('resize', chart);
if (demo) {
  show('demo', true);
  show('demoAlarms', true);
  $('tryAlarm').onclick = async () => {
    const id = $('demoFault').value;
    simulate('clear_faults', {});
    if (id === 'E003') {
      simulate('power', { on: false });
      Object.assign(sampleData, {
        ac_ok: false,
        state: 'FAULT',
        alarm_code: 65539,
        alarm_id: id,
        alarm: 'AC 输入异常',
        alarm_hint: '请检查交流供电',
        status_word: 0x284a,
        flags: 'INPUT,PG#,OFF,VIN_UV,CML',
      });
    } else if (id === 'P408' || id === 'P401') {
      simulate('power', { on: false });
      Object.assign(sampleData, {
        state: 'FAULT', alarm_code: id === 'P408' ? 65543 : 65542, alarm_id: id,
        alarm: id === 'P408' ? '疑似输出短路' : '输出过流',
        alarm_hint: id === 'P408' ? '过流伴低压，请断电检查负载和接线。' : '请检查负载和短路',
        status_word: 0x4010, flags: 'IOUT,OC',
      });
    } else if (id === 'multi') {
      Object.assign(sampleData, {
        alarm_code: 0x5000b, alarm_id: 'P402', alarm: '输出功率超限', alarm_hint: '请降低负载 · 同时报出 P404、P405',
        alarms: [{code:'P402',title:'输出功率超限',hint:'请降低负载 · 同时报出 P404、P405'},
          {code:'P203',title:'温度偏高',hint:'请检查散热'}, {code:'P503',title:'风扇 1 告警',hint:'请检查转速'}],
      });
    } else if (id === 'P201') {
      Object.assign(sampleData, {
        alarm_code: 0x50004,
        alarm_id: id,
        alarm: '电源过温',
        alarm_hint: '请检查风道和风扇',
        status_word: 6,
        flags: 'TEMP,CML',
        status_temperature: 128,
      });
    } else if (id === 'E999') {
      Object.assign(sampleData, {
        alarm_code: 256,
        alarm_id: id,
        alarm: '未知错误',
        alarm_hint: '请导出诊断快照',
        status_word: 256,
        flags: 'UNKNOWN',
      });
    }
    lastAlarm = 0;
    await refresh();
  };
  for (let t = 300; t > 0; t--) {
    const a =
      282 + Math.sin(t / 4) * 24 + Math.cos(t / 2) * 10 + Math.sin(t * 7.7) * 6 - (t > 29 && t < 44 ? 68 : 0);
    historyData.push([Date.now() - t * 1000, a + 24 + 5 * Math.sin(t), a]);
  }
}
let journal, journalBusy = false, group = 'errors', journalRetry = 0;
const eventTime = (e) => e.utc ? new Date((e.utc + 28800) * 1000).toISOString().slice(0, 19).replace('T', ' ') : '未校时';
const eventUnit = (e) => e.detail?.match(/(℃|kWh|Wh|Ah|W|A|V|%|RPM)$/)?.[0] || '';
const sampleFields = [
  ['pout','输出功率','W',1], ['vout','输出电压','V',2], ['iout','输出电流','A',2],
  ['pin','输入功率','W',1], ['vin','输入电压','V',1], ['iin','输入电流','A',2],
  ['t1','T1','℃',1], ['t2','T2','℃',1], ['t3','T3','℃',1], ['rpm','风扇','RPM',0],
];
function faultDetails(e) {
  const s = e.sample;
  const note = (text) => '<p>' + safe(text) + '</p>';
  if (!s) return e.alarm || !e.detail ? note('这条记录没有保存采样值。') : note('记录时间 · ' + eventTime(e));
  let html = '';
  if (Number.isFinite(s.peak)) {
    const delta = s.peak - s.rating;
    html += '<div class="peakRow">触发前 2 秒内输出峰值 <strong>' + fmt(s.peak,1,' W') + '</strong>' +
      (s.rating > 0 ? ' · 额定 ' + fmt(s.rating,0,' W') + (delta > 0 ? ' · 超出额定 ' + fmt(delta,1,' W') + '（' + fmt(100*delta/s.rating,1,'%') + '）' : '') : '') + '</div>';
  }
  if (s.online) {
    html += '<div class="sampleGrid">' + sampleFields.map(([k,label,unit,digits]) =>
      '<div>' + label + (k === 'vout' && s.estimated ? '（估算）' : '') + '<b>' + fmt(s[k],digits,' '+unit) + '</b></div>').join('') +
      '<div>状态字<b>' + hex(s.status,4) + '</b></div><div>额定功率<b>' + fmt(s.rating,0,' W') + '</b></div></div>';
  }
  html += note([s.online ? '读数采于触发前 ' + s.age_ms + ' ms' : '触发时 PMBus 无有效读数',
    Number.isFinite(s.peak_ms) ? '峰值采于触发前 ' + s.peak_ms + ' ms' : '',
    '仅含实际采样点，短暂尖峰可能未被采到。'].filter(Boolean).join(' · '));
  return html;
}
function paintJournal() {
  const box = $('journalRows');
  $('errTab').setAttribute('aria-pressed', group === 'errors');
  $('actTab').setAttribute('aria-pressed', group === 'actions');
  if (!journal) return;
  const entries = journal[group] || [];
  box.replaceChildren();
  if (!entries.length) box.textContent = group === 'errors' ? '暂无故障和告警' : '暂无自动化动作';
  for (const e of entries) {
    const errorRow = group === 'errors';
    const row = document.createElement(errorRow ? 'summary' : 'div');
    const when = eventTime(e);
    const detail = [e.task ? '#' + e.task : '', e.detail,
      e.duration ? '持续 ' + durationLabel(e) : '',
      Number.isFinite(e.value) ? '触发值 ' + Number(e.value.toFixed(eventUnit(e) === 'kWh' ? 4 : 2)) + eventUnit(e) : '',
      e.fan != null ? (e.fan ? '目标至少 ' + e.fan + '%' : '自动调速') : ''].filter(Boolean).join(' · ');
    row.className = 'eventRow ' + group;
    row.innerHTML = '<code>' + safe(e.code) + '</code><strong>' + safe(e.title) + '</strong><time>' + when + '</time>' +
      (detail ? '<small>' + safe(detail) + '</small>' : '');
    if (errorRow) {
      const entry = document.createElement('details');
      entry.className = 'faultEntry';
      const panel = document.createElement('div');
      panel.className = 'samplePanel';
      panel.innerHTML = faultDetails(e);
      entry.append(row, panel);
      box.append(entry);
    } else box.append(row);
  }
}
async function loadJournal() {
  if (journalBusy || rebooting || updating || !online || tab !== 'diagnostics' || Date.now() < journalRetry) return;
  if (journal && journal.boot === d.boot_id && journal.revision === d.event_revision) return;
  journalBusy = true;
  const boot = d.boot_id;
  try {
    const data = await api('events');
    journal = { ...data, boot };
    paintJournal();
  } catch {
    journalRetry = Date.now() + 3000;
    if (!journal) put('journalRows', '暂时无法读取日志，正在重试');
  } finally { journalBusy = false; }
}
action('clearLog', async () => {
  if (!journal || journalBusy) return toast('请等待日志加载完成', 'info');
  const selected = group;
  if (!journal[selected]?.length) return toast('当前日志已经为空', 'info');
  const title = selected === 'errors' ? '故障与告警' : '自动化与恢复';
  if (!await dialog('清空「' + title + '」日志？', '仅删除这类历史记录，当前故障和保护状态会保留。此操作无法撤销。', '清空日志', true, 'danger')) return;
  await post('events/clear', {group:selected}, '已清空「' + title + '」日志');
  journal = null;
  journalRetry = 0;
  $('journalRows').replaceChildren();
  await loadJournal();
});
$('errTab').onclick = () => { group = 'errors'; paintJournal(); };
$('actTab').onclick = () => { group = 'actions'; paintJournal(); };
$('taskHistory').onclick = () => {
  group = 'actions';
  paintJournal();
  go('diagnostics');
  requestAnimationFrame(() => $('journal').scrollIntoView({block: 'start'}));
};
function go(id) {
  if (!Object.hasOwn(pages, id)) id = 'overview';
  tab = id;
  put('title', pages[id][0]);
  all('section').forEach((el) => (el.hidden = el.id !== id));
  all('nav button').forEach((el) => el.classList.toggle('active', el.dataset.go === id));
  window.scrollTo(0, 0);
  closeChoices();
  if (location.hash !== '#' + id) history.replaceState(null, '', '#' + id);
  if (id === 'automation') loadTasks().catch(error);
  if (id === 'diagnostics') loadJournal();
  if (id === 'display') mirror();
  if (id === 'cooling') renderCooling();
  else rotor?.pause();
  chart();
}
all('[data-go]').forEach((el) => (el.onclick = () => go(el.dataset.go)));
$('alarm').onclick = () => go('diagnostics');
async function mirror() {
  if (screenBusy || updating || tab !== 'display') return;
  screenBusy = true;
  try {
    const raw = demo
      ? sample(mock.deck.style, sampleData.current_page)
      : new Uint8Array(
          await (
            await fetch('/api/screen', { cache: 'no-store', signal: AbortSignal.timeout(4000) })
          ).arrayBuffer(),
        );
    if (raw.length !== 1024) throw Error();
    drawOLED($('live'), raw);
    put('mirrorNote', demo ? '离线示例 · 当前风格与页面' : '当前设备画面 · 实时刷新');
  } catch {
    $('live').getContext('2d').clearRect(0, 0, 128, 64);
    put('mirrorNote', '暂时无法读取屏幕');
  } finally {
    screenBusy = false;
  }
}
let ready = false;
async function loadSettings() {
  const config = await api('deck'),
    settings = await api('settings'),
    cal = await api('cal');
  cfg = config;
  net = settings;
  setCooling(net.cooling || example);
  fill('appearance', { ...net, ...cfg });
  previewStyles();
  chooseIdle();
  fill('advanced', { boot_mode: +!!net.auto_power_on, ac_delay: 10, ...net, ...cfg });
  syncRatingOptions();
  bootHint();
  fillNetwork();
  loadCalibration({ ...cal, linear_offset: cfg.linear_offset, temp3_offset: cfg.temp3_offset });
  pageSettings(cfg.pages);
  securityState();
  put('lightValue', net.brightness + '%');
  $('network').elements.ap_pass.placeholder = net.ap_pass_set ? '已保存 · 留空不变' : '未设置';
  ready = true;
}
async function loadTrend() {
  if (demo || document.hidden || Date.now() < trendRetryAt) return;
  const now = Date.now();
  trendRetryAt = now + 10000;
  try {
    const result = await api('trend');
    if (!Array.isArray(result.points)) return;
    const samples = result.points
      .filter((p) => Number.isFinite(p.age_ms) && p.age_ms >= 0 &&
        (Number.isFinite(p.pin) || Number.isFinite(p.pout)))
      .map((p) => [now - p.age_ms, p.pin, p.pout]);
    if (samples.length) historyData = samples;
    trendLoaded = true;
  } catch {
    // Keep live samples and retry when the history endpoint is available again.
    trendLoaded = false;
  }
}

function nextRefreshDelay(elapsed) {
  if (document.hidden) return 3000;
  if (!online) return 1200;
  if (d.state === 'STARTING') return 180;
  // Maintain the selected cadence without overlapping requests on a slow link.
  return Math.max(100, (cfg.web_slow ? 1000 : 500) - elapsed);
}
async function refresh() {
  if (updating || rebooting || refreshBusy) return;
  refreshBusy = true;
  const started = performance.now();
  try {
    const item = await api('status');
    const stamp = Date.now() - (Number.isFinite(item.age_ms) ? Math.max(0, item.age_ms) : 0);
    if (!online) trendRetryAt = 0;
    if (updating || rebooting) return;
    if (!ready) await loadSettings();
    if (d.uptime > item.uptime) {
      historyData = [];
      trendLoaded = false;
      trendRetryAt = 0;
      lastFan = null;
      lastAlarm = 0;
      await loadSettings();
    }
    if (!online || (historyData.length && stamp - historyData[historyData.length-1][0] > 2500))
      trendLoaded = false;
    const now = performance.now();
    refreshGap = lastRefresh && online ? Math.max(150, Math.min(650, now - lastRefresh)) : 500;
    lastRefresh = now;
    d = item;
    const khz = demo ? (cfg.oled_fast ? 400 : 100) : d.oled_khz;
    put('clockActual', !d.oled || !khz ? '等待屏幕初始化' :
      '当前通信速率 ' + khz + ' kHz' + (cfg.oled_fast && khz === 100 ? ' · 高速未生效，请检查总线或切回标准模式' : ''));
    online = true;
    const modal = $('modal');
    if (modal.open && modal.dataset.reason === 'disconnect') await modal._closeDialog?.(false);
    if (!demo && !joinTarget && item.sta_connected && !lastStaConnected)
      toast('联网成功 · ' + (item.sta_ip || '已获取地址'));
    lastStaConnected = !!item.sta_connected;
    render();
    if (tab === 'diagnostics') loadJournal();
    if (!demo && !trendLoaded) await loadTrend();
    if ((demo || d.pmbus_online !== false) && (Number.isFinite(d.pin) || Number.isFinite(d.pout)) &&
        (!historyData.length || stamp - historyData[historyData.length - 1][0] >= 900))
      historyData.push([stamp, d.pin, d.pout]);
    historyData = historyData.slice(-360);
    chart();
    mirror();
  } catch (e) {
    if (updating || rebooting) return;
    put('chipResult', '连接中断，等待设备自动重连');
    for (const id of ['cpuRange', 'txLimit', 'staSignal']) put(id, '—');
    $('wifiStatus').dataset.state = 'off';
    put('wifiStatus', '网页已断开 · 路由器状态未知');
    put('netInfo', joinTarget ? '请连接目标网络，在 OLED 网络页查看新 IP。' : '连接中断，等待设备重新连接');
    put('sensorState', '已断开');
    put('chipNow', '—');
    put('link', '连接中断');
    $('link').className = 'badge bad';
    $('power').disabled = $('install').disabled = $('factoryReset').disabled = $('reboot').disabled = true;
    const wasOnline = online;
    online = false;
    routerKey = '';
    if (wasOnline) renderRouters();
    if (wasOnline && !$('modal').open)
      dialog(joinTarget ? '正在切换 Wi-Fi' : '连接中断', joinTarget ? '输出不受影响。请连接目标网络，在 OLED 网络页查看新 IP。若连接失败，请通过原网络或设备热点重试。' : '界面保留上次读数，正在尝试重新连接。', '知道了', false, 'warning', 'disconnect');
    renderClock();
    renderFan();
    lastAlarm = 0;
  } finally {
    refreshBusy = false;
    clearTimeout(timer);
    if (!updating && !rebooting)
      timer = setTimeout(refresh, nextRefreshDelay(performance.now() - started));
  }
}
async function post(path, payload = {}, msg = '设置已保存', del = false) {
  if (!online) throw Error('设备尚未连接');
  if (rebooting) throw Error('面板正在重启，请稍候');
  if (updating) throw Error('正在升级，请等待设备重启');
  await api(path, payload, del);
  if (msg) toast(msg, path === 'power' ? 'info' : 'ok');
}
async function waitPowerState(expected, timeout = 4500) {
  const until = Date.now() + timeout;
  while (Date.now() < until) {
    try {
      const item = await api('status');
      d = item;
      online = true;
      render();
      chart();
      const ready =
        expected === 'ON' ? item.state === 'ON' && item.pwr_ok : item.state === 'OFF' && !item.pwr_ok;
      if (ready) return true;
    } catch {}
    await new Promise((resolve) => setTimeout(resolve, 120));
  }
  return false;
}
async function cancelRecovery() {
  await post('power', { on: false }, '已发送取消恢复请求');
  await refresh();
}
action('power', async () => {
  if (d.state === 'FAULT' && d.recovery_seconds >= 0) return cancelRecovery();
  const on = d.state === 'OFF';
  if (
    !(await dialog(
      on ? '开启电源输出？' : '关闭电源输出？',
      on
        ? '控制板会读取 AC_OK 和 PWR_OK，输出就绪后自动更新状态。'
        : '输出关闭后，控制板会读取 PWR_OK 自动确认状态。',
      on ? '开启输出' : '关闭输出',
      true,
      on ? '' : 'danger',
    ))
  )
    return;
  if ((d.state === 'OFF') !== on) throw Error('电源状态已变化，请稍后重试');
  await post('power', { on }, '正在读取 PWR_OK，状态会自动更新');
  if (on && !demo) await new Promise((resolve) => setTimeout(resolve, 45));
  const confirmed = await waitPowerState(on ? 'ON' : 'OFF');
  if (!confirmed) toast('PWR_OK 尚未在超时内就绪，继续等待设备状态', 'warn');
  await refresh();
});
for (const id of ['clear', 'resetFault'])
  action(id, async () => {
    if (await dialog('清除故障与告警？', '请确认已排除故障。此操作不会主动开启输出。', '确认清除', true)) {
      await post('clear_faults', {}, '已发送清除请求');
      await refresh();
    }
  });
submit('advanced', async () => {
  const v = values('advanced');
  v.fast_boot = +v.fast_boot;
  v.ac_recover = +v.ac_recover;
  v.extended = +v.extended;
  v.self_test = +v.self_test;
  if (
    v.max_minutes &&
    v.max_minutes !== cfg.max_minutes &&
    !(await dialog(
      '设置连续输出上限？',
      `输出就绪 ${v.max_minutes} 分钟后自动关断。若本次运行已经超时，保存后立即关断。`,
      '确定',
      true,
    ))
  )
    return;
  if (
    (v.self_test || v.boot_mode || v.ac_recover) &&
    !(await dialog('允许自动接通负载？', $('bootHint').textContent + '\n仅用于允许无人值守重新上电的负载。', '确认保存', true, 'danger'))
  )
    return;
  await post('deck', v, d.address === v.address ? '电源配置已保存' : '地址已保存，重启生效');
  Object.assign(cfg, v);
  net.auto_power_on = v.boot_mode === 1;
});
let nearby = [];
let routerKey = '', joinTarget = '', joinUntil = 0, joinStarted = 0;
function updateWifiStatus() {
  const name = d.sta_connected && d.sta_ip ? d.connected_ssid : '';
  const waiting = d.connecting_ssid;
  const now = performance.now();
  const issue = d.wifi_errors?.find(e => e.name === joinTarget);
  if (joinTarget && now > joinStarted + 1050) {
    if (name === joinTarget) {
      toast('已连接 ' + name + ' · ' + d.sta_ip + '，新地址见 OLED 网络页');
      joinTarget = '';
    } else if (issue && (!waiting || waiting !== joinTarget || now > joinUntil)) {
      toast(joinTarget + ' · ' + issue.message, 'warn');
      joinTarget = '';
    } else if (now > joinUntil) joinTarget = '';
  }
  const target = joinTarget || waiting;
  $('wifiStatus').dataset.state = target ? 'busy' : name ? 'ok' : 'off';
  put('wifiStatus', target ? '正在连接 · ' + target : name ? '已连接 · ' + name + ' · ' + d.sta_ip : '路由器未连接');
  const key = JSON.stringify([name, target, d.wifi_errors]);
  if (routerKey !== key) {
    routerKey = key;
    renderRouters();
  }
}
async function connectRouter(name) {
  if (!name) throw Error('请先选择或输入 Wi-Fi 名称');
  if (!online || updating || rebooting) throw Error('请等待面板恢复连接后重试');
  if (joinTarget && performance.now() < joinUntil) return toast('正在切换网络，请稍候', 'info');
  await api('connect', {ssid:name});
  joinTarget = name;
  joinStarted = performance.now();
  joinUntil = joinStarted + 20000;
  updateWifiStatus();
  toast('正在连接 ' + name + '，如网页断开，请按 OLED 网络页的新 IP 访问', 'info');
}
function knownRouters() {
  return net.routers || (net.sta_ssid ? [{ name: net.sta_ssid, locked: !!net.sta_pass_set }] : []);
}
function pickRouter(name) {
  const f = $('network').elements;
  f.sta_ssid.value = name;
  f.sta_pass.value = '';
  if (name) f.boot_network.value = String(+f.boot_network.value | 2);
  f.boot_network.syncChoice?.();
  renderNetworkName();
  (name ? f.sta_pass : f.sta_ssid).focus();
}
async function forgetRouter(name) {
  if (!(await dialog('移除 Wi-Fi？', '将删除「' + name + '」及密码。当前连接不会立即断开。', '移除', true, 'danger'))) return;
  await post('settings', { forget_ssid: name }, '已从保存列表移除');
  net = await api('settings');
  if ($('network').elements.sta_ssid.value === name) pickRouter('');
  renderRouters();
  renderNetworkName();
}
function renderRouters() {
  const saved = knownRouters(), list = $('routers');
  put('routerCount', saved.length + ' / ' + (net.router_limit || 5));
  list.replaceChildren();
  for (const ap of saved) {
    const row = document.createElement('div'), label = document.createElement('button');
    const title = document.createElement('b'), info = document.createElement('small');
    const found = nearby.find(n => n.name === ap.name);
    title.textContent = ap.name;
    const active = online && d.sta_connected && d.sta_ip && ap.name === d.connected_ssid;
    const pending = online && ap.name === (joinTarget || d.connecting_ssid);
    if (active && !pending) info.className = 'activeRouter';
    info.textContent = [pending ? '连接中' : active ? '已连接' : '', ap.locked ? '已加密' : '开放',
      found ? found.signal + ' dBm' : ''].filter(Boolean).join(' · ');
    label.type = 'button';
    label.append(title, info);
    label.onclick = () => pickRouter(ap.name);
    const remove = document.createElement('button');
    remove.type = 'button';
    remove.setAttribute('aria-label', '移除 ' + ap.name);
    remove.innerHTML = svg('trash');
    remove.onclick = () => forgetRouter(ap.name).catch(error);
    const connect = document.createElement('button');
    connect.type = 'button';
    connect.className = 'joinRouter';
    connect.textContent = pending ? '连接中' : active ? '重新连接' : '连接';
    connect.setAttribute('aria-label', connect.textContent + ' ' + ap.name);
    connect.onclick = () => connectRouter(ap.name).catch(error);
    row.append(label, connect, remove);
    const last = d.wifi_errors?.find(e => e.name === ap.name);
    if (last && !active) {
      const warning = document.createElement('small');
      warning.className = 'wifiReason';
      warning.textContent = '上次失败 · ' + last.message + ' (' + last.code + ')';
      row.append(warning);
    }
    list.append(row);
  }
  if (saved.length < (net.router_limit || 5)) {
    const add = document.createElement('button');
    add.type = 'button';
    add.textContent = '＋ 添加 Wi-Fi';
    add.onclick = () => pickRouter('');
    list.append(add);
  }
}
function fillNetwork() {
  const mode = net.ap_enabled && net.wifi_enabled && net.keep_ap ? 7 :
    (net.ap_enabled ? 1 : 0) + (net.wifi_enabled ? 2 : 0);
  fill('network', { ...net, sta_ssid: '', sta_pass: '', boot_network: mode });
  $('ssidList').value = '';
  $('ssidList').syncChoice?.();
  renderRouters();
  renderNetworkName();
}
submit('network', async (btn) => {
  const connectNow = btn.id === 'joinNow';
  const obj = values('network');
  obj.ap_enabled = !!(obj.boot_network & 1);
  obj.wifi_enabled = !!(obj.boot_network & 2);
  obj.keep_ap = obj.boot_network === 7;
  delete obj.boot_network;
  const known = knownRouters(), ap = known.find(n => n.name === obj.sta_ssid);
  if (connectNow && (!obj.sta_ssid || !obj.wifi_enabled)) throw Error('请选择 Wi-Fi 并启用路由器连接');
  if (obj.sta_pass && (new TextEncoder().encode(obj.sta_pass).length < 8 || new TextEncoder().encode(obj.sta_pass).length > 63))
    throw Error('加密网络的密码应为 8–63 字节');
  if (!obj.sta_ssid && obj.sta_pass) throw Error('请先选择或输入路由器名称');
  if (!obj.sta_ssid) delete obj.sta_ssid;
  if (obj.sta_ssid && !ap && known.length >= (net.router_limit || 5)) throw Error('已达到保存上限，请先移除一个网络');
  if (!ap?.locked && !obj.sta_pass && nearby.some(n => n.name === obj.sta_ssid && n.locked)) throw Error('此网络已加密，请填写 Wi-Fi 密码');
  if (obj.wifi_enabled && (!obj.ap_enabled || obj.keep_ap) && !obj.sta_ssid && !known.length) throw Error('请扫描或填写要自动连接的路由器名称。');
  if (new TextEncoder().encode(obj.ap_ssid).length > 32) throw Error('热点名称最多 32 字节，中文通常每字占 3 字节。');
  if (!obj.ap_ssid.trim()) throw Error('请保留热点名称，以便使用临时热点。');
  for (const k of ['sta', 'ap']) if (!obj[k + '_pass']) delete obj[k + '_pass'];
  if (!obj.ap_enabled) {
    const warning = obj.wifi_enabled
      ? '重启后请通过路由器分配的 IP 访问。'
      : '重启后网页、OTA 和联网定时将不可用。';
    if (
      !(await dialog(
        '关闭开机热点？',
        warning + '如需恢复，看到 Loading 后短按 BOOT，临时热点仅本次开启。',
        '确认保存',
        true,
        'danger',
      ))
    )
      return;
    if (!obj.wifi_enabled) obj.confirm_offline = true;
  }
  await post('settings', obj, connectNow ? '' : '已保存设置，当前连接保持不变');
  $('network').reset();
  await reloadNetworkSettings();
  if (connectNow) await connectRouter(obj.sta_ssid);
});
async function reloadNetworkSettings() {
  net = await api('settings');
  fillNetwork();
  $('network').elements.ap_pass.placeholder = net.ap_pass_set ? '已保存 · 留空不变' : '未设置';
}
async function clearNetworkPassword(kind) {
  const isAp = kind === 'ap';
  const name = $('network').elements.sta_ssid.value;
  const title = isAp ? '设为开放热点？' : '清空「' + name + '」的密码？';
  const text = isAp
    ? '设备热点密码会被清除，重启后连接到热点的设备都能访问后台入口。'
    : '保存后将删除路由器密码。如果原网络需要密码，重启后可能无法连接。';
  if (!(await dialog(title, text, isAp ? '设为开放' : '清空密码', true, isAp ? 'danger' : ''))) return;
  await post('settings', isAp ? {ap_pass: ''} : {sta_ssid:name, sta_pass:''}, isAp ? '设备热点已设为开放' : '路由器密码已清空');
  await reloadNetworkSettings();
}
action('forgetSta', () => clearNetworkPassword('sta'));
action('openAp', () => clearNetworkPassword('ap'));
submit('fanForm', async () => {
  const blocked = fanBlock();
  if (blocked) return dialog('暂时无法调速', blocked, '知道了', false, 'warning');
  const { percent } = values('fanForm');
  const mode = d.fan_mode, standby = d.state === 'OFF';
  const detail =
    mode === 'd495'
      ? '将使用 D495E-S1 兼容命令。'
      : mode === 'probe'
        ? '先检测风扇是否支持百分比调速，再写入。'
        : '';
  if (
    !(await dialog(
      standby ? '将待机风扇目标设为 ' + percent + '%？' : '将风扇目标设为 ' + percent + '%？',
      detail + (standby ? standbyFanHint : '转速过低可能导致过热。请核对实际转速和电源温度。'),
      '确认写入',
      true,
    ))
  )
    return;
  const reason = fanBlock();
  if (reason || mode !== d.fan_mode || standby !== (d.state === 'OFF'))
    throw Error(reason || '输出状态或调速模式已变化，请重新确认。');
  await post('fan', standby ? { percent, standby: true } : { percent },
    (standby ? '待机已发送 ' : '本次输出已发送 ') + percent + '% 调速请求，请观察实测 RPM');
  lastFan = percent;
  renderFan();
  await refresh();
});
function downloadFile(name, text, type) {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([text], { type }));
  a.download = name;
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 1000);
}
action('download', () => downloadFile('PowerDeck-status.json', JSON.stringify(d, null, 2), 'application/json'));
function csvField(value) {
  let text = String(value ?? '');
  if (typeof value === 'string' && /^\s*[=+@-]/.test(text)) text = "'" + text;
  return '"' + text.replaceAll('"', '""') + '"';
}
async function exportJournal(scope) {
  if (!online || rebooting || updating) throw Error('请在设备连接恢复后导出日志');
  $('exportLog').disabled = $('exportAll').disabled = true;
  try {
    const data = await api('events');
    const kinds = scope === 'all' ? ['errors', 'actions'] : [scope];
    const rows = [['类别', '北京时间', '代码', '事件', '任务编号', '详情', '触发值', '单位', '持续时间', '风扇目标',
      ...sampleFields.map(([,label,unit]) => label + '(' + unit + ')'), '额定功率(W)', '触发前2秒输出峰值(W)', '峰值超额(W)',
      '峰值距触发(ms)', '读数距触发(ms)', '状态字', '输出电压估算', 'PMBus']];
    for (const kind of kinds) {
      for (const e of data[kind]) {
        rows.push([kind === 'errors' ? '故障与告警' : '自动化与恢复', eventTime(e), e.code, e.title,
          e.task, e.detail, e.value, eventUnit(e), e.duration ? durationLabel(e) : '',
          e.fan == null ? '' : e.fan ? e.fan + '%' : '自动调速', ...sampleFields.map(([k]) => e.sample?.[k]),
          e.sample?.rating, e.sample?.peak, e.sample?.rating > 0 && Number.isFinite(e.sample.peak) ? Math.max(0,e.sample.peak-e.sample.rating).toFixed(1) : '',
          e.sample?.peak_ms, e.sample?.age_ms, Number.isFinite(e.sample?.status) ? hex(e.sample.status,4) : '',
          e.sample?.online ? (e.sample.estimated ? '是' : '否') : '', e.sample ? (e.sample.online ? '在线' : '离线') : '']);
      }
    }
    if (rows.length === 1) return toast('暂无可导出的日志', 'info');
    const csv = rows.map((row) => row.map(csvField).join(',')).join('\r\n');
    downloadFile('PowerDeck-' + scope + '.csv', '\uFEFF' + csv + '\r\n', 'text/csv;charset=utf-8');
    toast('已导出 ' + (rows.length - 1) + ' 条记录');
  } finally {
    $('exportLog').disabled = $('exportAll').disabled = false;
  }
}
action('exportLog', () => exportJournal(group));
action('exportAll', () => exportJournal('all'));
const timeStr = (h, m) => [h, m].map((i) => String(i).padStart(2, '0')).join(':');
async function loadTasks() {
  const t = await api('tasks');
  for (const kind of ['period', 'condition']) {
    const box = $(kind + 'List');
    box.replaceChildren();
    if (!t[kind].length) box.innerHTML = '<p>暂无任务</p>';
    for (const v of t[kind]) {
      let desc;
      if (kind === 'period') {
        const days = Array.from('日一二三四五六')
          .filter((_, i) => v.weekdays & (1 << i))
          .join('、');
        desc =
          ['一次', '每天', '每周' + days][v.repeat] +
          ' ' +
          timeStr(v.sh, v.sm) +
          [' – ' + timeStr(v.eh, v.em), ' 开机', ' 关机'][v.type];
      } else {
        const delay = (v.duration ?? v.minutes) ? '持续 ' + durationLabel(v) + ' 后' : '立即';
        const [source, unit] = metricLabel(v.domain, v.quantity).split(' ');
        desc =
          source + comparisons[v.compare] + Number(v.threshold.toFixed(4)) + ' ' + unit +
          (v.action === 1
            ? ` · ${delay}风扇${v.fan_percent === 0 ? '自动' : '至少 ' + v.fan_percent + '%'}`
            : ` · ${delay}关机`);
      }
      const div = document.createElement('div');
      div.className = 'task';
      const toggle = v.enabled ? '暂停' : '启用';
      div.innerHTML = '<span>' + safe(desc) + '</span>' +
        '<button aria-label="' + toggle + '" title="' + toggle + '">' + svg(v.enabled ? 'pause' : 'play') + '</button>' +
        '<button class="danger" title="删除" aria-label="删除">' + svg('trash') + '</button>';
      div.classList.toggle('paused', !v.enabled);
      if (kind === 'period' && !v.enabled) {
        div.querySelector('button').dataset.enable = '1';
        div.querySelector('button').disabled = !timeReady();
      }
      div.querySelectorAll('button').forEach(
        (el, i) =>
          (el.onclick = async () => {
            try {
              if (i && !(await dialog('删除任务？', desc, '删除', true))) return;
              await post(`tasks/${kind}/${i ? 'delete' : 'toggle'}`, { id: v.id }, '任务已更新');
              await loadTasks();
            } catch (e) {
              error(e);
            }
          }),
      );
      box.append(div);
    }
  }
}
$('count').onchange = () => {
  $('count').elements.duration.max = 604800 / +$('count').elements.unit.value;
};
submit('count', async () => {
  if (d.cd_active) await post('countdown', {}, '倒计时已取消', true);
  else {
    const { duration, unit } = values('count');
    await post('countdown', { seconds: duration * unit }, '已启动倒计时');
  }
  await refresh();
});
submit('period', async () => {
  const { start, end, type, repeat } = values('period'),
    [sh, sm] = start.split(':').map(Number),
    [eh, em] = end.split(':').map(Number);
  let weekdays = all('#days input:checked').reduce((n, e) => n | +e.value, 0);
  if (repeat === 2 && !weekdays) throw Error('请至少选择一天');
  if (type === 0 && start === end) throw Error('开始与结束时间不能相同');
  await post('tasks/period/add', { type, repeat, sh, sm, eh, em, weekdays }, '已添加定时任务');
  await loadTasks();
});
submit('condition', async () => {
  const rule = values('condition');
  if (rule.action && d.fan_mode === 'rpm') throw Error('该电源使用 RPM 模式，不支持百分比调速。');
  if (rule.action && !(await dialog('启用风扇联动？', $('condSummary').textContent, '启用规则', true)))
    return;
  await post('tasks/condition/add', rule, '已添加条件任务');
  await loadTasks();
});
action('clearTasks', async () => {
  if (await dialog('清空全部任务？', '此操作将删除定时开关、条件关机和风扇联动任务。', '清空', true)) {
    await post('tasks/clear', {}, '已清空');
    await loadTasks();
  }
});
const bootNotice = () =>
  cfg.self_test || cfg.boot_mode || net.auto_power_on
    ? '软件重启跳过自检与上电启动策略。已启用的定时任务仍可能接通负载。'
    : '重启期间将短暂失去连接。';
submit('factoryForm', async () => {
  if (d.state !== 'OFF' || !online || updating || rebooting) throw Error('请先确认设备在线且处于待机状态。');
  const input = $('factoryForm').elements.confirmation;
  if (input.value !== 'RESET') return;
  input.value = '';
  if (!await dialog('恢复出厂设置并重启？',
    '网络、密码、任务、校准和日志将被清除，无法撤销。重置后上电保持待机。',
    '清除并重启', true, 'danger')) return;
  if (demo) return toast('演示模式不会清除设置', 'info');
  if (d.state !== 'OFF' || !online || updating || rebooting) throw Error('设备状态已变化，请重新确认。');
  rebooting = true;
  clearTimeout(timer);
  try {
    await api('factory-reset', {confirm: 'RESET'});
  } catch (e) {
    rebooting = false;
    refresh();
    if (['TimeoutError', 'AbortError', 'TypeError', 'SyntaxError'].includes(e.name))
      throw Error('尚未收到重置结果，请先检查设备热点 ' + d.device_id + '，然后重新连接。');
    throw e;
  }
  put('link', '正在重启');
  await dialog('已恢复出厂设置', '重新连接开放热点 ' + d.device_id + '，访问 192.168.4.1 并重新设置密码。', '前往设备热点');
  location.assign('http://192.168.4.1/');
});
action('reboot', async () => {
  if (await dialog('重启控制板？', bootNotice(), '重启', true)) {
    if (demo) return toast('演示模式不会重启面板', 'info');
    if (!online || rebooting || updating) return;
    const before = d.boot_id, uptime = d.uptime;
    rebooting = true;
    clearTimeout(timer);
    $('factoryReset').disabled = $('reboot').disabled = $('power').disabled = $('install').disabled = true;
    put('link', '正在重启');
    toast('正在重启面板，等待设备重新连接', 'info');
    try {
      try {
        await api('reboot', {});
      } catch (e) {
        // The connection may close before the acknowledgement. Never resend this POST.
        if (!['TypeError', 'AbortError', 'TimeoutError', 'SyntaxError'].includes(e.name)) throw e;
      }
      ready = false;
      const until = Date.now() + 30000;
      while (Date.now() < until) {
        await new Promise(resolve => setTimeout(resolve, 900));
        let status;
        try { status = await api('status'); } catch { continue; }
        if (before != null ? status.boot_id != null && status.boot_id !== before : status.uptime < uptime) {
          historyData = [];
          trendLoaded = false;
          return toast('面板已重启，连接已恢复');
        }
      }
      online = false;
      toast('尚未确认重启，正在重连。若网络已更改，请使用面板显示的新地址。', 'warn');
    } finally {
      rebooting = false;
      refresh();
    }
  }
});
$('file').onchange = () => {
  const file = $('file').files[0];
  put('fileName', file?.name || '选择 .bin 固件');
  $('install').disabled = !file || !online || d.state !== 'OFF' || demo;
};
function upload(file) {
  return new Promise((resolve, reject) => {
    const xhr = new XMLHttpRequest(),
      bar = document.querySelector('progress');
    bar.hidden = false;
    bar.value = 0;
    xhr.open('POST', '/api/ota');
    xhr.timeout = 240000;
    xhr.setRequestHeader('Content-Type', 'application/octet-stream');
    xhr.setRequestHeader('X-PowerDeck', '1');
    xhr.upload.onprogress = (e) => {
      if (e.lengthComputable) {
        const now = performance.now();
        if (!xhr._speedAt) {
          xhr._speedAt = now;
          xhr._speedBytes = e.loaded;
        }
        const seconds = Math.max(0.001, (now - xhr._speedAt) / 1000);
        const speed = Math.max(0, e.loaded - xhr._speedBytes) / seconds;
        bar.value = Math.round((e.loaded * 100) / e.total);
        const rate =
          speed >= 1048576 ? (speed / 1048576).toFixed(2) + ' MB/s' : (speed / 1024).toFixed(0) + ' KB/s';
        put(
          'otaNote',
          bar.value === 100 ? '正在验证固件，请勿断电' : '正在上传 ' + bar.value + '% · ' + rate,
        );
        if (seconds >= 0.5) {
          xhr._speedAt = now;
          xhr._speedBytes = e.loaded;
        }
      }
    };
    xhr.onload = () => {
      let res;
      try {
        res = JSON.parse(xhr.responseText);
      } catch {}
      if (xhr.status === 200 && res?.ok) resolve();
      else reject(Error(res?.error || '固件校验失败'));
    };
    xhr.onerror = xhr.ontimeout = () => reject(Error('上传中断，请检查连接和正在运行的版本。'));
    xhr.send(file);
  });
}
submit('update', async () => {
  const file = $('file').files[0];
  if (demo || !online || d.state !== 'OFF' || updating) throw Error('设备需在线且处于待机状态');
  if (!file || file.size < 65536 || file.size > d.slot_size) throw Error('镜像大小不符合 OTA 分区要求');
  const header = new Uint8Array(await file.slice(0, 112).arrayBuffer()),
    read = (i) => new TextDecoder().decode(header.slice(i, i + 32)).split('\0')[0];
  if (header[0] !== 0xe9 || header[12] !== 5 || header[13] !== 0 || read(80) !== 'dell_powerdeck')
    throw Error('请选择本项目 ESP32-C3 应用镜像');
  if (
    !(await dialog(
      '升级至 ' + read(48) + '？',
      bootNotice() + '\n请确保固件来源可信，升级期间请勿断电。',
      '开始升级',
      true,
    ))
  )
    return;
  if (!online || d.state !== 'OFF') throw Error('请先确认设备处于待机');
  const oldSlot = d.slot;
  let verified = false;
  updating = true;
  renderClock();
  $('power').disabled = true;
  $('factoryReset').disabled = $('reboot').disabled = true;
  $('file').disabled = true;
  clearTimeout(timer);
  try {
    await upload(file);
    put('otaNote', '已写入，等待设备重启…');
    $('file').value = '';
    put('fileName', '选择 .bin 固件');
    for (let i = 0; i < 18; i++) {
      await new Promise((r) => setTimeout(r, 2000));
      try {
        const check = await api('status');
        if (check.fw === read(48) && check.slot && check.slot !== oldSlot) {
          verified = true;
          put('otaNote', '升级成功，正在加载 v' + check.fw + ' 控制台…');
          return;
        }
      } catch {}
    }
    throw Error('固件已提交，尚未确认新版本。请检查设备网络并重新连接。');
  } finally {
    if (verified) {
      location.reload();
    } else {
      updating = false;
      $('file').disabled = false;
      ready = false;
      document.querySelector('progress').hidden = true;
      refresh();
    }
  }
});
// Instant device feedback. Serialize saves and batch slider changes to avoid repeated NVS writes.
let appearanceBusy = false,
  saveTimer,
  previewTimer,
  previewPending = false;
let pickedPage = 0;
$('styles').addEventListener('click', (e) => {
  if (!e.target.matches('input[name=style]')) return;
  pickedPage = +previewPage.value;
  appearanceChange(e); // A checked radio gets click but no change on a second selection.
});
const pendingAppearance = new Set();
async function saveAppearance() {
  if (appearanceBusy || !pendingAppearance.size) return;
  const keys = [...pendingAppearance];
  pendingAppearance.clear();
  appearanceBusy = true;
  const fields = values('appearance');
  const targetPage = pickedPage;
  const updates = Object.fromEntries(keys.filter((k) => k !== 'brightness').map((k) => [k, fields[k]]));
  try {
    if (Object.keys(updates).length) {
      await post('deck', keys.includes('style') ? { ...updates, page: targetPage } : updates, '');
      if (keys.includes('style')) setTimeout(refresh, 160);
      Object.assign(cfg, updates);
    }
    if (keys.includes('brightness')) {
      await post('settings', { brightness: fields.brightness }, '');
      net.brightness = fields.brightness;
    }
    put('saveState', '已自动保存');
    mirror();
  } catch (e) {
    put('saveState', '保存失败，已重新读取');
    try {
      const a = await api('deck'),
        b = await api('settings');
      fill(
        'appearance',
        Object.fromEntries(
          keys.filter((k) => !pendingAppearance.has(k)).map((k) => [k, k === 'brightness' ? b[k] : a[k]]),
        ),
      );
      previewStyles();
      put('lightValue', $('appearance').elements.brightness.value + '%');
    } catch {}
    error(e);
  } finally {
    appearanceBusy = false;
    if (pendingAppearance.size) {
      clearTimeout(saveTimer);
      saveTimer = setTimeout(saveAppearance, 120);
    }
  }
}
function appearanceChange(e) {
  const input = e.target;
  if (!input.name || !input.checkValidity()) return;
  if (input.name === 'style') paintIdle();
  if (input.name === 'oled_color') previewStyles();
  pendingAppearance.add(input.name);
  put('saveState', '正在保存…');
  clearTimeout(saveTimer);
  saveTimer = setTimeout(saveAppearance, input.name === 'brightness' ? 450 : 65);
}
$('appearance').onsubmit = (e) => {
  e.preventDefault();
  saveAppearance();
};
$('appearance').onchange = appearanceChange;
$('appearance').elements.brightness.oninput = (e) => {
  put('lightValue', e.target.value + '%');
  appearanceChange(e);
  if (previewPending || !online) return;
  previewPending = true;
  previewTimer = setTimeout(async () => {
    try {
      await post('view', { brightness: +e.target.value }, '');
    } catch {
    } finally {
      previewPending = false;
    }
  }, 75);
};
function pageSettings(order) {
  const index = new Map(defaultPages);
  const prev = +previewPage.value;
  if (
    !Array.isArray(order) ||
    order.length !== index.size ||
    new Set(order).size !== index.size ||
    !order.every((id) => index.has(id))
  )
    order = [...index.keys()];
  oledPages = order.map((id) => [id, index.get(id)]);
  const startup = $('appearance').elements.start_page,
    first = startup.value;
  previewPage.replaceChildren(
    ...oledPages.map(([id, name], i) => new Option(String(i + 1).padStart(2, '0') + ' · ' + name, id)),
  );
  startup.replaceChildren(...oledPages.map(([id, name]) => new Option(name, id)));
  startup.value = first;
  startup.syncChoice?.();
  previewPage.value = String(prev);
  previewPage.syncChoice?.();
  previewStyles();
  $('pageOrder').innerHTML = oledPages
    .map(
      ([id, name], i) =>
        `<div class="pageItem"><button data-page="${id}" type="button" class="${id === d.current_page ? 'selected' : ''}"><small>${String(i + 1).padStart(2, '0')}</small>${name}</button><button type="button" data-from="${i}" data-shift="-1" aria-label="上移${name}" ${i ? '' : 'disabled'}>↑</button><button type="button" data-from="${i}" data-shift="1" aria-label="下移${name}" ${i + 1 === order.length ? 'disabled' : ''}>↓</button></div>`,
    )
    .join('');
}
async function savePages(pages) {
  await post('view', { pages }, '顺序已保存');
  cfg.pages = pages;
  pageSettings(pages);
}
$('pageOrder').onclick = async (e) => {
  const btn = e.target.closest('button');
  if (!btn) return;
  try {
    if (btn.dataset.page != null) {
      const page = +btn.dataset.page;
      await post('view', { page }, '');
      previewPage.value = String(page);
      previewStyles();
      previewPage.syncChoice();
      setTimeout(refresh, 180);
      return;
    }
    const i = +btn.dataset.from,
      j = i + Number(btn.dataset.shift);
    const ids = oledPages.map((p) => p[0]);
    [ids[i], ids[j]] = [ids[j], ids[i]];
    await savePages(ids);
  } catch (e) {
    error(e);
  }
};
action('resetOrder', () => savePages(defaultPages.map((p) => p[0])));

// Signed corrections on the screen. Preserve the original NVS convention (subtract an offset).
let savedCal = {};
function loadCalibration(cal) {
  savedCal = Object.fromEntries(Object.keys(calKeys).map((k) => [k, cal[k] ?? 0]));
  fill('calibration', Object.fromEntries(Object.entries(savedCal).map(([k, v]) => [k, -v])));
  renderCalibration();
}
function renderCalibration() {
  for (const [k, key] of Object.entries(calKeys)) {
    const voltage = key === 'vout';
    let raw = d['raw_' + key],
      value;
    if (voltage) {
      const active = k === 'vout' ? d.profile === 1 : d.profile === 2;
      if (active && !d.vout_estimated) value = k === 'vout' ? d.dell_volts : d.linear_volts;
      if (active && !d.vout_estimated && raw === 0) value = 0;
    } else if (Number.isFinite(raw)) value = ((raw << 21) >> 21) * Math.pow(2, (raw << 16) >> 27);
    else if (Number.isFinite(d[key])) value = d[key] + (savedCal[k] ?? 0);
    const shift = $('calibration').elements[k].valueAsNumber;
    const result = voltage ? (value === 0 ? 0 : Math.max(0, value + shift)) : value + shift;
    put('source-' + k, fmt(value, voltage ? 3 : 2));
    put('adjust-' + k, fmt(result, voltage ? 3 : 2));
  }
}
$('calibration').oninput = renderCalibration;
$('resetCal').onclick = () => {
  fill('calibration', Object.fromEntries(Object.keys(calLabels).map((k) => [k, k === 'vout' ? -0.383 : 0])));
  renderCalibration();
  toast('已填入默认偏移，保存后生效');
};
submit('calibration', async () => {
  const data = Object.fromEntries(Object.entries(values('calibration')).map(([k, v]) => [k, -v]));
  const { linear_offset, temp3_offset, ...cal } = data;
  const extras = { linear_offset, temp3_offset };
  const changed = Object.keys(extras).some((k) => extras[k] !== savedCal[k]);
  if (changed) await post('deck', extras, '');
  try {
    await post('cal', cal, '');
  } catch (e) {
    if (changed)
      await post('deck', { linear_offset: savedCal.linear_offset, temp3_offset: savedCal.temp3_offset }, '');
    throw e;
  }
  Object.assign(cfg, extras);
  loadCalibration(data);
  toast('校准已保存');
});
const modes = ['电源自动', '固定比例', '温控曲线'];
const example = { mode: 0, source: 0, fixed: 60, temp: [10, 20, 30, 40, 50, 60, 70, 80, 90, 100], speed: [35, 35, 35, 45, 60, 80, 100, 100, 100, 100] };
const coolForm = $('coolForm'),
  controls = coolForm.elements,
  plot = $('curvePlot');
const pointIndices = example.temp.map((_, i) => i);
$('pointInputs').innerHTML = pointIndices.map(i =>
  `<label><span>${example.temp[i]}°</span><input type="number" required min="1" max="100" name="speed${i}" aria-label="${example.temp[i]} ℃ 风扇比例 %" /></label>`
).join('');
function setCooling(c) {
  controls.mode.value = c.mode;
  controls.source.value = c.source;
  controls.source.syncChoice?.();
  $('fixedSlider').value = controls.fixed.value = c.fixed;
  pointIndices.forEach((i) => {
    controls['speed' + i].value = c.speed[i];
  });
  coolChanged();
}
function coolingDraft() {
  return {
    mode: +controls.mode.value,
    source: +controls.source.value,
    fixed: controls.fixed.valueAsNumber,
    temp: example.temp.slice(),
    speed: pointIndices.map((i) => controls['speed' + i].valueAsNumber),
  };
}
function validCurve(c) {
  return (
    c.temp.every((t, i) => t === example.temp[i]) &&
    c.speed.every((v) => Number.isInteger(v) && v >= 1 && v <= 100)
  );
}
function chosenTemperature(c, data) {
  if (!data.pmbus_online) return null;
  if (c.source) return data['t' + c.source];
  const temps = [data.t1, data.t2, data.t3].filter(Number.isFinite);
  return temps.length ? Math.max(...temps) : null;
}
function interpolate(c, t) {
  if (t <= c.temp[0]) return c.speed[0];
  for (let i = 1; i < c.temp.length; i++) {
    if (t <= c.temp[i])
      return Math.round(
        c.speed[i - 1] + ((t - c.temp[i - 1]) * (c.speed[i] - c.speed[i - 1])) / (c.temp[i] - c.temp[i - 1]),
      );
  }
  return c.speed[c.speed.length - 1];
}
function paintCurve() {
  if (tab !== 'cooling' || $('curveBlock').hidden) return;
  const c = coolingDraft(),
    valid = validCurve(c),
    t = online ? chosenTemperature(c, d) : null;
  const estimate = valid && Number.isFinite(t) ? interpolate(c, t) : null;
  put(
    'curveEstimate',
    !valid ? '检查节点' : estimate == null ? '无温度' : fmt(t, 1, ' ℃') + ' → ' + estimate + '%',
  );
  const w = plot.clientWidth || 480,
    h = plot.clientHeight || 218;
  const x = (v) => 40 + (v * (w - 62)) / 100,
    y = (v) => h - 30 - (v * (h - 52)) / 100;
  const path = valid
    ? 'M' +
      x(0) +
      ' ' +
      y(c.speed[0]) +
      c.temp.map((a, i) => ' L' + x(a) + ' ' + y(c.speed[i])).join('') +
      ' L' +
      x(100) +
      ' ' +
      y(c.speed[c.speed.length - 1])
    : '';
  plot.setAttribute('viewBox', '0 0 ' + w + ' ' + h);
  let html =
    '<defs><linearGradient id="shade" x2="0" y2="1"><stop stop-color="currentColor" stop-opacity=".25"/><stop offset="1" stop-color="currentColor" stop-opacity=".015"/></linearGradient></defs>';
  for (let v = 0; v <= 100; v += 20) {
    html +=
      '<path d="M40 ' +
      y(v) +
      'H' +
      x(100) +
      '" stroke="var(--edge)" stroke-dasharray="4 4"/>' +
      '<text x="32" y="' +
      (y(v) + 4) +
      '" text-anchor="end">' +
      v +
      '%</text>';
  }
  for (let v = 10; v <= 100; v += 10) {
    html += '<text x="' +
      x(v) +
      '" y="' +
      (h - 8) +
      '" text-anchor="middle">' +
      v +
      '°</text>';
  }
  if (valid) {
    html +=
      '<path d="' +
      path +
      'V' +
      y(0) +
      'H40Z" fill="url(#shade)"/><path d="' +
      path +
      '" fill="none" stroke="currentColor" stroke-width="3" stroke-linejoin="round"/>';
    if (estimate != null && t >= 0 && t <= 100)
      html +=
        '<path d="M' +
        x(t) +
        ' ' +
        y(0) +
        'V' +
        y(estimate) +
        '" stroke="var(--green)" stroke-dasharray="3 3"/><circle cx="' +
        x(t) +
        '" cy="' +
        y(estimate) +
        '" r="5" fill="var(--green)" stroke="var(--paper)" stroke-width="2"/>';
    c.temp.forEach((a, i) => {
      html +=
        '<g transform="translate(' +
        x(a) +
        ' ' +
        y(c.speed[i]) +
        ')"><circle r="6" fill="var(--paper)" stroke="currentColor" stroke-width="3"/><circle data-knot="' +
        i +
        '" r="14" fill="transparent"/></g>';
    });
  }
  plot.innerHTML = html;
}
let dragPoint = null;
plot.onpointerdown = (e) => {
  if (e.target.dataset.knot == null) return;
  dragPoint = +e.target.dataset.knot;
  plot.setPointerCapture(e.pointerId);
};
plot.onpointermove = (e) => {
  if (dragPoint == null || !plot.hasPointerCapture(e.pointerId)) return;
  const i = dragPoint,
    r = plot.getBoundingClientRect();
  const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, Math.round(v)));
  controls['speed' + i].value = clamp(
    (100 * (r.bottom - e.clientY - 30)) / (r.height - 52),
    1,
    100,
  );
  coolChanged();
};
plot.onlostpointercapture = () => {
  dragPoint = null;
};
window.addEventListener('resize', paintCurve);
function coolChanged() {
  const c = coolingDraft();
  coolForm.style.setProperty('--mode', c.mode);
  show('fixedBlock', c.mode === 1);
  show('curveBlock', c.mode === 2);
  controls.fixed.disabled = c.mode !== 1;
  all('#pointInputs input').forEach((el) => (el.disabled = c.mode !== 2));
  const invalid = c.mode === 2 && !validCurve(c);
  put(
    'coolHelp',
    invalid
      ? '每个温度点的风扇比例须为 1–100%。'
      : [
          '由电源自行调节转速。保存后结束本次手动设置，已启用的条件联动仍会生效。',
          '每次输出就绪后发送固定百分比。比例过低可能过热，请留意温度和实测转速。',
          '10–100 ℃ 每隔 10 ℃ 一点，转速可独立升降，两点间线性调速。高温下请保留足够风量。测温失效时尝试交还电源调速。',
        ][c.mode],
  );
  $('coolHelp').classList.toggle('invalid', invalid);
  paintCurve();
}
coolForm.oninput = coolForm.onchange = (e) => {
  if (e.target.id === 'fixedSlider') controls.fixed.value = e.target.value;
  if (e.target === controls.fixed) $('fixedSlider').value = e.target.value;
  coolChanged();
};
$('resetCurve').onclick = () =>
  setCooling({ ...example, mode: 2, source: +controls.source.value, fixed: +controls.fixed.value });
$('undoCool').onclick = () => setCooling(net.cooling || example);
submit('coolForm', async () => {
  const c = coolingDraft();
  const saved = net.cooling || example;
  if (c.mode !== 2) Object.assign(c, { temp: saved.temp, speed: saved.speed, source: saved.source });
  if (c.mode !== 1) c.fixed = saved.fixed;
  if (!validCurve(c)) throw Error('请检查温度和转速节点。');
  if (c.mode && d.fan_mode === 'rpm') throw Error('此电源使用 RPM 模式，不支持百分比调速。');
  const detail =
    c.mode === 2
      ? c.temp.map((v, i) => v + '℃ / ' + c.speed[i] + '%').join(' · ')
      : c.mode
        ? '每次输出就绪后发送 ' + c.fixed + '%。'
        : '结束手动和固定调速。';
  if (
    !(await dialog(
      '应用' + modes[c.mode] + '？',
      detail + '\n重启后仍生效。已启用的风扇联动仍会生效。',
      '保存并应用',
      true,
    ))
  )
    return;
  await post('cooling', c, '策略已保存，输出就绪后生效');
  net.cooling = c;
  lastFan = null;
  setCooling(c);
  await refresh();
});
let rotor;
function spinFan(rpm) {
  const icon = document.querySelector('.coolSide [data-icon="fan"] svg');
  if (!icon?.animate) return;
  if (!Number.isFinite(rpm) || rpm <= 0 || reduced.matches || document.hidden || tab !== 'cooling') {
    rotor?.pause();
    return;
  }
  rotor ??= icon.animate([{transform:'rotate(0deg)'}, {transform:'rotate(360deg)'}],
    {duration:1000, iterations:Infinity});
  rotor.updatePlaybackRate(0.35 + 3.65 * Math.min(1, rpm / 18000));
  if (rotor.playState === 'paused') rotor.play();
}
function renderCooling() {
  const active = online && d.state === 'ON' && d.pwr_ok && d.pmbus_online;
  const policy = modes[d.cool_mode ?? net.cooling?.mode ?? 0];
  const idle = online && d.state === 'OFF' && !fanBlock();
  const why = !active
    ? fanBlock() || standbyFanHint
    : d.fan_mode === 'rpm'
      ? 'RPM 模式不支持百分比调速。'
      : d.fan_failed
        ? '电源未确认调速命令。请检查风扇模式与总线。'
        : d.fan_no_sensor
          ? '温度不可用，暂停曲线并尝试恢复电源自动调速。'
          : d.fan_rule
            ? '条件联动中，解除后恢复原策略。'
            : d.fan_manual
              ? '本次手动设置在关闭输出或重新保存策略后结束。'
              : '百分比是控制目标，实际转速以 RPM 读数为准。';
  put('coolState', !online ? '已断开' : '已保存 · ' + policy);
  const rpm = online && d.pmbus_online ? d.fan : null;
  liveText($('coolRpm'), fmt(rpm, 0));
  spinFan(rpm);
  rows('coolRows', [
    [
      '当前控制',
      !active
        ? idle ? (d.fan_standby ? '待机手动' : '待机') : '未就绪'
        : d.fan_failed
          ? '写入失败'
          : d.fan_no_sensor
            ? '温度缺失'
            : d.fan_rule
              ? '条件联动'
              : d.fan_manual
                ? '本次手动'
                : policy,
    ],
    ['最近已发送', (d.fan_standby ? idle : active) && d.fan_sent != null ? (d.fan_sent === 0 ? '自动请求' : d.fan_sent + '%') : '—'],
    ['输出功率', online ? fmt(d.pout, 1, ' W') : '—'],
    ...[1, 2, 3].map((i) => ['电源 T' + i, online ? fmt(d['t' + i], 1, ' ℃') : '—']),
    ['芯片温度', online ? fmt(d.chip_temp, 1, ' ℃') : '—'],
  ]);
  put('coolNote', why);
  paintCurve();
}
const standbyFanHint = '待机指令可能被忽略或被电源温控覆盖。0% 请求自动调速，实际转速以 RPM 为准。';
function fanBlock() {
  if (updating) return '正在升级，请等待控制板重新启动。';
  if (!online) return '设备未连接，请检查网络并等待重连。';
  if (d.state === 'FAULT') return '输出已锁定。请先排除故障。';
  if (d.state === 'OFF') {
    if (!d.ac_ok || d.pwr_ok) return '等待交流输入正常且主输出完全关闭。';
  } else if (d.state !== 'ON' || !d.pwr_ok) return '正在等待输出就绪，请稍后再试。';
  if (!d.pmbus_online) return 'PMBus 离线，请检查通信状态。';
  if (d.state === 'ON' && d.fan_rule) return '风扇联动中，暂停条件任务后可以手动调速。';
  if (d.fan_mode === 'rpm') return '电源报告风扇使用 RPM 模式，无法写入百分比。';
  return '';
}
function renderFan() {
  const why = fanBlock();
  if (!online || d.state !== 'ON' || !d.pwr_ok || !d.pmbus_online) lastFan = null;
  const hint =
    d.fan_mode === 'd495'
      ? 'D495E-S1 兼容调速，无需开启扩展采样。'
      : d.fan_mode === 'percent'
        ? '风扇已报告百分比模式。'
        : '写入前会检测百分比调速能力。';
  liveText($('fanSpeed'), '实测 ' + fmt(d.fan, 0, ' RPM'));
  const target = [];
  const sent = Object.hasOwn(d, 'fan_sent') ? d.fan_sent : lastFan;
  if (online && sent != null && (d.fan_standby ? d.state === 'OFF' : d.state === 'ON'))
    target.push((d.fan_standby ? '待机已发送 ' : '已发送 ') + sent + '%');
  if (Number.isFinite(d.fan_target))
    target.push('回读 ' + fmt(d.fan_target, 0, d.fan_mode === 'rpm' ? ' RPM' : '%'));
  put('fanTarget', target.join(' · ') || '尚无目标回读');
  put('fanWrite', why ? '查看原因' : d.state === 'OFF' ? '待机调速' : '写入目标');
  $('fanWrite').classList.toggle('primary', !why);
  put('fanNote', why || (d.state === 'OFF' ? standbyFanHint : hint + '本次输出目标，0% 请求电源自动调速。'));
  renderCooling();
}
$('fanSlider').oninput = (e) => ($('fanForm').elements.percent.value = e.target.value);
$('fanForm').elements.percent.oninput = (e) => ($('fanSlider').value = e.target.value);
$('resetSSID').onclick = () => {
  if (!d.device_id) return toast('等待读取设备编号', 'warn');
  $('network').elements.ap_ssid.value = d.device_id;
  renderNetworkName();
  toast('已填入默认热点名，保存并重启后生效');
};
function renderNetworkName() {
  const fields = $('network').elements;
  const saved = knownRouters().find(a => a.name === fields.sta_ssid.value);
  fields.sta_pass.placeholder = saved?.locked ? '已保存 · 留空不变' : '开放网络可留空';
  show('forgetSta', !!saved?.locked);
  const next = fields.ap_ssid.value;
  const mode = +fields.boot_network.value;
  const canJoin = !!fields.sta_ssid.value && !!(mode & 2);
  show('joinNow', canJoin);
  $('saveNetwork').classList.toggle('primary', !canJoin);
  put('saveNetwork', fields.sta_ssid.value ? '仅保存' : '保存网络与待机');
  const hints = [
    '离线运行，网页、OTA 和联网定时停用。',
    '开机仅开热点，访问 192.168.4.1。不会连接路由器，联网定时停用。',
    '开机自动连接路由器，关闭常驻热点。连接成功后在 OLED 网络页查看 IP。',
    '开机先扫描并连接已保存的 Wi-Fi。没有配置、连接失败或断线时开启热点，联网后自动关闭。Loading 时单击 BOOT 可临时只开热点。',
  ];
  const rescue = mode & 1 ? '' : '看到 Loading 后短按 BOOT 可临时开启热点，沿用原热点密码。';
  put(
    'modeHint',
    (mode === 7 ? '保持热点与路由器同时在线。' : hints[mode]) +
      rescue +
      (fields.standby_eco.checked ? ' 待机时 CPU 动态降频至 40–80 MHz。' : ' CPU 保持 160 MHz。'),
  );
  put(
    'namePreview',
    (mode === 3 ? '备用热点 ' : mode & 1 ? '开机热点 ' : '临时热点 ') +
      next +
      ' · ' +
      new TextEncoder().encode(next).length +
      '/32 字节',
  );
}
$('network').oninput = (e) => {
  if (e.target.name === 'sta_ssid') {
    const f = $('network').elements;
    f.sta_pass.value = '';
    if (f.sta_ssid.value) f.boot_network.value = String(+f.boot_network.value | 2);
    f.boot_network.syncChoice?.();
  }
  renderNetworkName();
};
$('network').onchange = renderNetworkName;
action('scan', async () => {
  const btn = $('scan');
  btn.disabled = true;
  put('scan', '扫描中…');
  show('networkList', false);
  try {
    let res = await api('scan', {});
    const until = performance.now() + 21000;
    while (res.busy && performance.now() < until) {
      await new Promise((resolve) => setTimeout(resolve, 450));
      try { res = await api('scan'); }
      catch (e) {
        if (!(e instanceof TypeError || e.name === 'AbortError') || performance.now() >= until) throw e;
      }
    }
    if (res.busy) throw Error('扫描超时，请重试');
    if (!Array.isArray(res.networks)) throw Error('无线扫描返回异常，请重启后重试');
    nearby = res.networks;
    renderRouters();
    if (!res.networks.length) return toast('没有发现 2.4 GHz 网络。ESP32-C3 只支持 2.4 GHz，可手动输入名称');
    $('ssidList').replaceChildren(
      new Option('选择附近 Wi-Fi', ''),
      ...res.networks.map(
        (n) => new Option(`${n.name}${d.sta_connected && d.connected_ssid === n.name ? ' · 已连接' : ''} · ${n.signal} dBm · ${n.locked ? '加密' : '开放'}`, n.name),
      ),
    );
    $('ssidList').syncChoice();
    show('networkList', true);
    openChoices($('ssidList'));
  } finally {
    btn.disabled = false;
    put('scan', '扫描 Wi-Fi');
  }
});
$('ssidList').onchange = () => {
  if ($('ssidList').value) pickRouter($('ssidList').value);
};
function securityState() {
  for (const id of ['oldField', 'logout', 'disablePassword']) show(id, !!net.password_set);
  $('security').elements.password.required = !!net.password_set;
  put(
    'passwordNote',
    demo
      ? '离线演示不保存密码。'
      : net.password_set
        ? '密码保护已开启。修改密码后，其他已登录设备需重新登录。'
        : '当前未设置后台密码。设置后，访问后台、开关输出及升级都需先登录。',
  );
}
submit('security', async () => {
  if (demo) return toast('离线演示不保存密码');
  const { password, next, verify, remove } = values('security');
  if (remove) {
    if (!(await dialog('关闭后台密码？', '可访问设备网络的人将可以控制电源。', '确认关闭', true))) return;
  } else {
    const n = new TextEncoder().encode(next).length;
    if (n < 8 || n > 64) throw Error('请输入 8–64 字节的新密码');
    if (verify !== next) throw Error('两次输入的新密码不同');
  }
  await post('password', { password, next, remove }, remove ? '已关闭密码保护' : '后台密码已保存');
  $('security').reset();
  net.password_set = !remove;
  securityState();
});
action('logout', async () => {
  await post('logout', {}, '');
  location.reload();
});

// Draw the theme from the toggle, with a short color fade on older WebViews.
const root = document.documentElement,
  reduced = matchMedia('(prefers-reduced-motion: reduce)');
function themeIcon() {
  $('mode').firstElementChild.innerHTML = svg(root.classList.contains('dark') ? 'sun' : 'moon');
}
try {
  root.classList.toggle('dark', localStorage.getItem('deck-mode') === 'dark');
} catch {}
themeIcon();
$('mode').onclick = () => {
  const flip = () => {
    const dark = root.classList.toggle('dark');
    try {
      localStorage.setItem('deck-mode', dark ? 'dark' : 'light');
    } catch {}
    themeIcon();
    chart();
  };
  if (reduced.matches) return flip();
  if (!document.startViewTransition) {
    root.classList.add('fadeTheme');
    flip();
    setTimeout(() => root.classList.remove('fadeTheme'), 340);
    return;
  }
  const r = $('mode').getBoundingClientRect();
  root.style.setProperty('--tx', r.left + r.width / 2 + 'px');
  root.style.setProperty('--ty', r.top + r.height / 2 + 'px');
  document.startViewTransition(flip);
};
// Native selects carry form values. A shared keyboard- and touch-accessible list handles interaction.
const menu = document.createElement('div');
menu.id = 'choices';
menu.hidden = true;
menu.setAttribute('role', 'listbox');
document.body.append(menu);
let owner = null,
  cursor = -1;
function closeChoices() {
  if (owner) {
    owner.trigger.setAttribute('aria-expanded', 'false');
    owner.trigger.removeAttribute('aria-activedescendant');
  }
  owner = null;
  menu.hidden = true;
}
function highlight(i) {
  if (!owner || !owner.options.length) return;
  cursor = Math.min(Math.max(i, 0), owner.options.length - 1);
  Array.from(menu.children).forEach((el, k) => el.classList.toggle('focus', k === cursor));
  owner.trigger.setAttribute('aria-activedescendant', 'opt' + cursor);
  const item = menu.children[cursor];
  if (item.offsetTop < menu.scrollTop) menu.scrollTop = item.offsetTop;
  else if (item.offsetTop + item.offsetHeight > menu.scrollTop + menu.clientHeight)
    menu.scrollTop = item.offsetTop + item.offsetHeight - menu.clientHeight;
}
function pick(i) {
  const el = owner;
  if (!el || el.options[i]?.disabled) return;
  closeChoices();
  el.selectedIndex = i;
  el.syncChoice();
  el.trigger.focus({ preventScroll: true });
  el.dispatchEvent(new Event('change', { bubbles: true }));
}
function openChoices(el) {
  if (owner === el) {
    closeChoices();
    return;
  }
  closeChoices();
  if (el.disabled || !el.options.length) return;
  owner = el;
  el.trigger.focus({ preventScroll: true });
  el.trigger.setAttribute('aria-expanded', 'true');
  menu.replaceChildren(
    ...Array.from(el.options, (opt, i) => {
      const item = document.createElement('div');
      item.id = 'opt' + i;
      item.setAttribute('role', 'option');
      item.setAttribute('aria-selected', String(opt.selected));
      item.textContent = opt.text;
      item.onclick = () => pick(i);
      return item;
    }),
  );
  const rect = el.trigger.getBoundingClientRect(),
    space = innerHeight - rect.bottom - 12,
    above = space < 200 && rect.top > space;
  menu.anchor = rect.top;
  menu.style.minWidth = Math.min(innerWidth - 24, Math.max(rect.width, 154)) + 'px';
  menu.style.maxHeight = Math.max(70, Math.min(305, above ? rect.top - 14 : space)) + 'px';
  menu.hidden = false;
  menu.style.left = Math.max(12, Math.min(rect.left, innerWidth - menu.offsetWidth - 12)) + 'px';
  menu.style.top = (above ? rect.top - menu.offsetHeight - 5 : rect.bottom + 5) + 'px';
  highlight(el.selectedIndex);
}
for (const el of all('select')) {
  const field = document.createElement('span');
  field.className = 'choice';
  field.tabIndex = 0;
  field.setAttribute('role', 'combobox');
  field.setAttribute('aria-controls', 'choices');
  field.setAttribute('aria-expanded', 'false');
  field.setAttribute(
    'aria-label',
    el.getAttribute('aria-label') || el.parentElement.firstChild.textContent.trim() || el.name || '选择',
  );
  el.trigger = field;
  el.hidden = true;
  el.after(field);
  el.syncChoice = () => (field.textContent = el.selectedOptions[0]?.text || '请选择');
  el.syncChoice();
  el.addEventListener('change', el.syncChoice);
  field.onclick = (e) => {
    e.preventDefault();
    openChoices(el);
  };
  field.onkeydown = (e) => {
    if (e.key === 'Tab') {
      closeChoices();
      return;
    }
    if (![' ', 'Enter', 'Escape', 'ArrowUp', 'ArrowDown', 'Home', 'End'].includes(e.key)) return;
    e.preventDefault();
    if (e.key === 'Escape') return closeChoices();
    if (owner !== el) return openChoices(el);
    if (e.key === 'Enter' || e.key === ' ') return pick(cursor);
    highlight(
      e.key === 'Home'
        ? 0
        : e.key === 'End'
          ? el.options.length - 1
          : cursor + (e.key === 'ArrowUp' ? -1 : 1),
    );
  };
}
document.addEventListener('pointerdown', (e) => {
  if (owner && !menu.contains(e.target) && !owner.trigger.contains(e.target)) closeChoices();
});
window.addEventListener('resize', closeChoices);
window.addEventListener('scroll', () => {
  if (!owner) return;
  const r = owner.trigger.getBoundingClientRect();
  if (Math.abs(r.top - menu.anchor) > 3) closeChoices();
});

document.addEventListener('visibilitychange', () => {
  if (!document.hidden) {
    trendLoaded = false;
    clearTimeout(timer);
    refresh();
  }
});
window.addEventListener('hashchange', () => go(location.hash.slice(1)));
go(location.hash.slice(1));
refresh();
