/* ============================================================
   CausalNode WebUI · 运行时配置
   Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
   SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0
   Additional terms and conditions apply; see LICENSE-ADDENDUM.
   前端与后端分端口部署，默认只在本机回环地址访问：
     - 前端页面：http://127.0.0.1:10010
     - 后端 API ：http://127.0.0.1:10011
   后端地址默认跟随当前访问的主机名，只换端口；也可以在地址栏用
   ?api=http://127.0.0.1:10011 临时覆盖，或修改本文件。
   ============================================================ */
(function () {
  'use strict';

  var params = new URLSearchParams(window.location.search);
  var host = window.location.hostname || '127.0.0.1';
  var proto = window.location.protocol === 'https:' ? 'https:' : 'http:';
  var apiPort = params.get('apiPort') || window.__API_PORT__ || '10011';
  var apiBase = params.get('api') || window.__API_BASE__ || (proto + '//' + host + ':' + apiPort);

  window.APP_CONFIG = Object.freeze({
    appName: 'CausalNode WebUI',
    frontendPort: window.location.port || '10010',
    apiPort: String(apiPort),
    apiBase: String(apiBase).replace(/\/+$/, ''),
    frontendBase: window.location.origin,
    healthTimeoutMs: 4500
  });
})();
