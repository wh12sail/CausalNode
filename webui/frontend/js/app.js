/*
 * CausalNode WebUI - 规则推演控制台交互
 * Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
 * SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0
 * Additional terms and conditions apply; see LICENSE-ADDENDUM.
 *
 * 这里不生成任何结论。所有输出都来自 POST /api/run → 本机 ./aic_seed。
 */
(function () {
  'use strict';

  var API = (window.APP_CONFIG && window.APP_CONFIG.apiBase) || 'http://127.0.0.1:10011';
  var HISTORY_KEY = 'causalnode_console_history_v1';

  var GROUPS = [
    { name: '推演', items: [
      { id: 'say', label: '投喂事实并推理', fields: [
        { key: 'facts', label: '事实（每行一条，主体|谓词|客体）', type: 'textarea', placeholder: '文件A|哈希一致|文件B\n文件A|实体一致|文件B' }
      ]},
      { id: 'explain', label: '解释结论依据', fields: [
        { key: 'triple', label: '结论三元组', type: 'text', placeholder: '文件A|同源|文件B' }
      ]},
      { id: 'report', label: '报告内核自述', fields: [] }
    ]},
    { name: '回溯', items: [
      { id: 'query', label: '回溯查询', fields: [
        { key: 'target', label: '目标（X/Y/Z/W 变量，* 通配）', type: 'text', placeholder: 'X|同源|Y' },
        { key: 'max', label: '最多解数（可留空）', type: 'text', placeholder: '3' },
        { key: 'premises', label: '本次前提（每行一条，可留空）', type: 'textarea', placeholder: '文件A|实体一致|文件B' }
      ]},
      { id: 'crosscheck', label: '前向 / 回溯对拍', fields: [] },
      { id: 'logic', label: '13 条不变量自检', fields: [] }
    ]},
    { name: '审计', items: [
      { id: 'audit', label: 'x86-64 汇编审计', fields: [
        { key: 'file', label: '汇编文件（仓库内相对路径）', type: 'text', placeholder: 'samples/ok_accum.s' },
        { key: 'outdir', label: '卷宗目录（仓库内，可留空；目录需已存在）', type: 'text', placeholder: 'cold_repo/asm_cases' }
      ]}
    ]},
    { name: '文言', items: [
      { id: 'compress', label: '文言压缩', fields: [
        { key: 'text', label: '因果串', type: 'textarea', placeholder: '因为仅凭哈希一致即判定文件同源，所以导致在缺少实体核验的情况下强行断定来源一致' }
      ]},
      { id: 'decompress', label: '按需解压', fields: [
        { key: 'text', label: '成语槽', type: 'textarea', placeholder: '因为「孤证不立」，所以导致「管中窥豹」' }
      ]},
      { id: 'roundtrip', label: '无损自检', fields: [
        { key: 'text', label: '因果串', type: 'textarea', placeholder: '因为仅凭哈希一致即判定文件同源，所以导致在缺少实体核验的情况下强行断定来源一致' }
      ]}
    ]},
    { name: '维护', items: [
      { id: 'archive', label: '两层归档（.tar + .xz）', fields: [
        { key: 'clean', label: '填 clean 则归档后清理旧分片，留空只归档', type: 'text', placeholder: '' }
      ]},
      { id: 'train', label: '案例训练（写入冷记忆）', fields: [
        { key: 'casefile', label: '案例文件（仓库内相对路径，会向 cold_repo 写入/提交规则）', type: 'text', placeholder: 'train_cases.example.txt' }
      ]}
    ]}
  ];

  var CMDS = {};
  GROUPS.forEach(function (g) { g.items.forEach(function (c) { CMDS[c.id] = c; }); });

  var state = { cmd: null, running: false, history: [], rules: [] };
  var els = {};

  function $(id) { return document.getElementById(id); }

  function toast(msg) {
    els.toast.textContent = msg;
    els.toast.classList.add('is-on');
    clearTimeout(toast._timer);
    toast._timer = setTimeout(function () { els.toast.classList.remove('is-on'); }, 2200);
  }

  /* ---------------- 命令面板 ---------------- */
  function renderCommands() {
    GROUPS.forEach(function (group) {
      var title = document.createElement('div');
      title.className = 'group-title';
      title.textContent = group.name;
      els.commandGroups.appendChild(title);
      group.items.forEach(function (cmd) {
        var btn = document.createElement('button');
        btn.className = 'cmd-btn';
        btn.dataset.cmd = cmd.id;
        btn.innerHTML = '<span class="cmd-name">' + cmd.id + '</span>' +
                        '<span class="cmd-label">' + cmd.label + '</span>';
        btn.addEventListener('click', function () { selectCommand(cmd.id); });
        els.commandGroups.appendChild(btn);
      });
    });
  }

  function selectCommand(id) {
    var cmd = CMDS[id];
    if (!cmd) return;
    if (state.running) { toast('命令执行中，请先等待或停止'); return; }
    state.cmd = id;
    Array.prototype.forEach.call(els.commandGroups.querySelectorAll('.cmd-btn'), function (b) {
      b.classList.toggle('active', b.dataset.cmd === id);
    });
    els.paramCard.hidden = false;
    els.paramTitle.textContent = id + ' · ' + cmd.label;
    els.paramHint.textContent = '参数将原样传给 ./aic_seed ' + id;
    els.paramFields.innerHTML = '';
    cmd.fields.forEach(function (field) {
      var label = document.createElement('label');
      label.className = 'field-label';
      label.textContent = field.label;
      var input = document.createElement(field.type === 'textarea' ? 'textarea' : 'input');
      if (field.type === 'text') input.type = 'text';
      input.dataset.key = field.key;
      input.placeholder = field.placeholder || '';
      input.spellcheck = false;
      if (field.type === 'textarea') input.rows = 3;
      els.paramFields.appendChild(label);
      els.paramFields.appendChild(input);
    });
    if (!cmd.fields.length) {
      var note = document.createElement('div');
      note.className = 'rule-empty';
      note.textContent = '此命令无需参数，直接执行。';
      els.paramFields.appendChild(note);
    }
  }

  function collectArgs(cmd) {
    var values = {};
    Array.prototype.forEach.call(els.paramFields.querySelectorAll('[data-key]'), function (input) {
      values[input.dataset.key] = input.value.trim();
    });
    switch (cmd) {
      case 'say':
        return (values.facts || '').split('\n').map(function (s) { return s.trim(); }).filter(Boolean);
      case 'explain':
        return [values.triple || ''];
      case 'report': case 'crosscheck': case 'logic':
        return [];
      case 'query': {
        var args = [values.target || ''];
        if (values.max) args.push(values.max);
        (values.premises || '').split('\n').forEach(function (s) {
          if (s.trim()) args.push(s.trim());
        });
        return args;
      }
      case 'audit': {
        var auditArgs = [values.file || ''];
        if (values.outdir) auditArgs.push(values.outdir);
        return auditArgs;
      }
      case 'compress': case 'decompress': case 'roundtrip':
        return [values.text || ''];
      case 'archive':
        return values.clean === 'clean' ? ['clean'] : [];
      case 'train':
        return [values.casefile || ''];
      default:
        return [];
    }
  }

  /* ---------------- 结果渲染 ---------------- */
  function clearResult() {
    els.resultView.innerHTML = '';
    els.resultCard.hidden = false;
    els.resultMeta.textContent = '';
  }

  function appendLine(text) {
    var cls = 'result-line';
    if (/^=+.*=+$/.test(text)) cls = 'result-section';
    else if (/^\s*·/.test(text)) cls = 'result-infer';
    else if (/^\[[^\]]+\]/.test(text)) cls = 'result-tag';
    else if (/拒绝|失败|无法|不存在|错误/.test(text)) cls = 'result-err';
    var div = document.createElement('div');
    div.className = cls;
    div.textContent = text;
    els.resultView.appendChild(div);
    els.resultView.scrollTop = els.resultView.scrollHeight;
  }

  function handleEvent(block) {
    var event = 'message';
    var data = '';
    block.split('\n').forEach(function (line) {
      if (line.indexOf('event:') === 0) event = line.slice(6).trim();
      else if (line.indexOf('data:') === 0) data += line.slice(5).trim();
    });
    var obj = {};
    try { obj = JSON.parse(data); } catch (e) { return; }
    if (event === 'start') {
      els.resultMeta.textContent = './aic_seed ' + obj.cmd + ' ' + (obj.argv || []).join(' ');
    } else if (event === 'line') {
      appendLine(obj.text || '');
    } else if (event === 'done') {
      appendLine('[退出码 ' + obj.code + '] ' + (obj.code === 0 ? '命令完成' : '命令非零退出'));
      els.resultMeta.textContent += ' · 退出码 ' + obj.code;
    } else if (event === 'error') {
      appendLine('[错误] ' + obj.message);
    }
  }

  function setRunning(on) {
    state.running = on;
    els.runBtn.disabled = on;
    els.feedBtn.disabled = on;
    els.cancelBtn.hidden = !on;
  }

  function runCommand(cmd, args) {
    if (state.running) { toast('已有命令正在执行'); return; }
    /* 只有必须带参数的命令才检查空参数；report / crosscheck / logic /
       archive（不带 clean）本来就是无参命令，不能在这里被拦下。 */
    if (!args.length && ['say', 'explain', 'query', 'audit', 'compress', 'decompress', 'roundtrip', 'train'].indexOf(cmd) >= 0) {
      toast('请先填写参数');
      return;
    }
    clearResult();
    setRunning(true);
    var finished = false;
    fetch(API + '/api/run', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ cmd: cmd, args: args })
    }).then(function (resp) {
      if (!resp.ok) {
        return resp.json().then(function (j) { throw new Error(j.error || '请求失败'); });
      }
      var reader = resp.body.getReader();
      var decoder = new TextDecoder('utf-8');
      var buffer = '';
      function pump() {
        return reader.read().then(function (result) {
          if (result.done) return;
          buffer += decoder.decode(result.value, { stream: true });
          var idx;
          while ((idx = buffer.indexOf('\n\n')) >= 0) {
            handleEvent(buffer.slice(0, idx));
            buffer = buffer.slice(idx + 2);
          }
          return pump();
        });
      }
      return pump();
    }).catch(function (err) {
      appendLine('[错误] ' + err.message);
    }).then(function () {
      finished = true;
      setRunning(false);
      saveHistory(cmd, args);
    });
  }

  /* ---------------- 历史（仅本机 localStorage） ---------------- */
  function loadHistory() {
    try {
      var raw = localStorage.getItem(HISTORY_KEY);
      state.history = raw ? JSON.parse(raw) : [];
    } catch (e) { state.history = []; }
    renderHistory();
  }

  function saveHistory(cmd, args) {
    state.history.unshift({ cmd: cmd, args: args, ts: Date.now() });
    state.history = state.history.slice(0, 30);
    try { localStorage.setItem(HISTORY_KEY, JSON.stringify(state.history)); } catch (e) {}
    renderHistory();
  }

  function renderHistory() {
    els.historyList.innerHTML = '';
    if (!state.history.length) {
      els.historyList.innerHTML = '<span class="history-empty">尚无记录</span>';
      return;
    }
    state.history.forEach(function (item) {
      var btn = document.createElement('button');
      btn.className = 'history-item';
      btn.textContent = item.cmd + ' ' + (item.args || []).join(' ');
      btn.title = btn.textContent;
      btn.addEventListener('click', function () {
        selectCommand(item.cmd);
        var keys = Array.prototype.map.call(els.paramFields.querySelectorAll('[data-key]'), function (i) { return i.dataset.key; });
        var idx = 0;
        keys.forEach(function (key) {
          var input = els.paramFields.querySelector('[data-key="' + key + '"]');
          if (!input) return;
          if (key === 'facts' || key === 'premises') {
            input.value = (item.args || []).slice(idx).join('\n');
          } else if (key === 'max' && item.args && /^\d+$/.test(item.args[1] || '')) {
            input.value = item.args[1];
          } else {
            input.value = (item.args || [])[idx] || '';
          }
          idx++;
        });
      });
      els.historyList.appendChild(btn);
    });
  }

  /* ---------------- 规则库 / 内核状态 ---------------- */
  function renderRules() {
    var q = els.ruleFilter.value.trim().toLowerCase();
    els.ruleList.innerHTML = '';
    var shown = state.rules.filter(function (r) {
      if (!q) return true;
      var hay = [r.rule_id, r.origin, r.conclusion, (r.premises || []).join(' ')].join(' ').toLowerCase();
      return hay.indexOf(q) >= 0;
    });
    if (!shown.length) {
      els.ruleList.innerHTML = '<span class="rule-empty">没有匹配的规则</span>';
      return;
    }
    shown.forEach(function (r) {
      var div = document.createElement('div');
      div.className = 'rule-item';
      var premises = (r.premises || []).map(function (p) { return '<code>' + escapeHtml(p) + '</code>'; }).join(' 且 ');
      div.innerHTML =
        '<div class="rule-id">' + escapeHtml(r.rule_id || r.file) + '</div>' +
        '<div class="rule-meta">' +
          '<span>来源 <b>' + escapeHtml(r.origin || '—') + '</b></span>' +
          '<span>支持度 <b>' + escapeHtml(r.support || '0') + '</b></span>' +
          '<span>证据 <b>' + escapeHtml(r.verified || '0') + '</b></span>' +
          '<span>反例 <b>' + escapeHtml(r.refuted || '0') + '</b></span>' +
        '</div>' +
        '<div class="rule-body">' + premises +
          ' → <code>' + escapeHtml(r.conclusion || '—') + '</code></div>';
      els.ruleList.appendChild(div);
    });
  }

  function escapeHtml(s) {
    return String(s == null ? '' : s).replace(/[&<>"']/g, function (c) {
      return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c];
    });
  }

  function loadRules() {
    fetch(API + '/api/rules').then(function (r) { return r.json(); }).then(function (j) {
      state.rules = j.rules || [];
      els.rulesCount.textContent = (j.count || 0) + ' 条';
      renderRules();
    }).catch(function () {
      els.ruleList.innerHTML = '<span class="rule-empty">规则库读取失败</span>';
    });
  }

  function loadHealth() {
    fetch(API + '/api/health').then(function (r) { return r.json(); }).then(function (j) {
      if (!j || j.service !== 'causalnode-webui-c') {
        /* 端口上跑的不是本版 C 后端（常见：旧版演示服务没退出占着 10011）。
           旧后端没有 /api/window/* 等接口，必须明确告诉用户，而不是静默失败。 */
        els.kernelState.textContent = '后端身份不符：' + API + ' 不是本版 C 服务（可能是旧版残留占用端口）';
        toast('端口 ' + API + ' 上是旧服务：窗口按钮不可用，请先运行 sh scripts/stop.sh 再 start.sh');
        return;
      }
      els.kernelState.textContent = j.aic_seed
        ? ('内核就绪 · ' + (j.rules || 0) + ' 条规则 · 仅本机')
        : '未找到 ./aic_seed，请先运行 sh build.sh';
    }).catch(function () {
      els.kernelState.textContent = '后端未启动';
    });
  }

  function winActionError(msg) {
    if (els.toast) toast('窗口操作失败：' + (msg || '后端未响应'));
  }

  function parseErr(xhrOrResp) {
    if (!xhrOrResp) return '';
    if (xhrOrResp.error) return xhrOrResp.error;
    return '';
  }

  /* ---------------- 窗口控制 ---------------- */
  function winRequest(action, extra, sync) {
    var body = JSON.stringify(extra || {});
    if (sync) {
      /* 拖动/缩放用同步请求，让窗口助手在鼠标仍按住时就开始跟踪指针。
         失败时同样要提示，不能像以前那样静默吞掉。 */
      var xhr = new XMLHttpRequest();
      xhr.open('POST', API + '/api/window/' + action, false);
      xhr.setRequestHeader('Content-Type', 'application/json');
      try {
        xhr.send(body);
        if (xhr.status >= 400) {
          var xj = {};
          try { xj = JSON.parse(xhr.responseText); } catch (e0) {}
          winActionError(parseErr(xj) || ('HTTP ' + xhr.status));
        }
      } catch (e) {
        winActionError('无法连接后端');
      }
      return;
    }
    fetch(API + '/api/window/' + action, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: body
    }).then(function (r) {
      return r.text().then(function (t) {
        var j = {};
        try { j = JSON.parse(t); } catch (e1) {}
        if (!r.ok) winActionError(parseErr(j) || ('HTTP ' + r.status));
      });
    }).catch(function () {
      winActionError('无法连接后端');
    });
  }

  function bindWindowControls() {
    document.querySelectorAll('[data-win]').forEach(function (btn) {
      btn.addEventListener('click', function (e) {
        e.stopPropagation();
        winRequest(btn.dataset.win);
      });
    });
    var drag = document.querySelector('[data-window-drag]');
    if (drag) {
      drag.addEventListener('mousedown', function (e) {
        if (e.button !== 0) return;
        winRequest('move', { x: e.screenX, y: e.screenY }, true);
      });
    }
    document.querySelectorAll('[data-resize]').forEach(function (handle) {
      handle.addEventListener('mousedown', function (e) {
        if (e.button !== 0) return;
        winRequest('resize', {
          direction: Number(handle.dataset.resize),
          x: e.screenX, y: e.screenY
        }, true);
      });
    });
  }

  /* ---------------- 启动 ---------------- */
  function init() {
    els = {
      toast: $('toast'), commandGroups: $('commandGroups'), historyList: $('historyList'),
      factInput: $('factInput'), feedBtn: $('feedBtn'), factClearBtn: $('factClearBtn'),
      paramCard: $('paramCard'), paramTitle: $('paramTitle'), paramHint: $('paramHint'),
      paramFields: $('paramFields'), runBtn: $('runBtn'), cancelBtn: $('cancelBtn'),
      resultCard: $('resultCard'), resultView: $('resultView'), resultMeta: $('resultMeta'),
      ruleFilter: $('ruleFilter'), ruleList: $('ruleList'), rulesCount: $('rulesCount'),
      kernelState: $('kernelState')
    };

    renderCommands();
    loadHistory();
    loadRules();
    loadHealth();
    bindWindowControls();

    els.feedBtn.addEventListener('click', function () {
      var lines = els.factInput.value.split('\n').map(function (s) { return s.trim(); }).filter(Boolean);
      if (!lines.length) { toast('请先输入至少一条事实三元组'); return; }
      runCommand('say', lines);
    });
    els.factClearBtn.addEventListener('click', function () { els.factInput.value = ''; });
    els.runBtn.addEventListener('click', function () {
      if (!state.cmd) { toast('请先在左侧选择命令'); return; }
      runCommand(state.cmd, collectArgs(state.cmd));
    });
    els.cancelBtn.addEventListener('click', function () {
      fetch(API + '/api/cancel', { method: 'POST' }).then(function () {
        toast('已请求停止');
      }).catch(function () {});
    });
    els.ruleFilter.addEventListener('input', renderRules);
  }

  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', init);
  else init();
})();
