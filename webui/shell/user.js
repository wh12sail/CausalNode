// Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
// SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0
// Additional terms and conditions apply; see LICENSE-ADDENDUM.
// CausalNode WebUI · Firefox 独立配置模板
// 由 scripts/start.sh 复制到 .runtime/firefox-profile/user.js，
// 只影响本应用的窗口，不会改动系统默认 Firefox。
user_pref("browser.shell.checkDefaultBrowser", false);
user_pref("browser.aboutwelcome.enabled", false);
user_pref("browser.aboutwelcome.didSeeFinalScreen", true);
user_pref("browser.translations.enable", false);
user_pref("browser.translations.automaticallyPopup", false);
user_pref("browser.translations.neverTranslateLanguages", "zh-CN");
user_pref("browser.translations.alwaysTranslateLanguages", "");
user_pref("browser.startup.homepage", "about:blank");
user_pref("startup.homepage_welcome_url", "");
user_pref("startup.homepage_welcome_url.additional", "");
user_pref("startup.homepage_override_url", "");
user_pref("browser.startup.page", 0);
user_pref("browser.startup.homepage_override.mstone", "ignore");
user_pref("browser.startup.homepage_override.buildID", "ignore");
user_pref("browser.sessionstore.resume_from_crash", false);
user_pref("browser.sessionstore.resume_session_once", false);
user_pref("browser.tabs.warnOnClose", false);
// 0 = 不使用 Firefox 客户端标题栏（CSD）。
// CSD 会在 X 窗口四周留出约 24px/22px 的阴影边距，网页内容贴不满窗口，
// 还会挡住 X Shape 的真实圆角。系统标题栏由 windowctl 的 Motif hint 去掉，
// 页面即可铺满整个窗口，四角由 X Shape 直接裁出圆角。
user_pref("browser.tabs.inTitlebar", 0);
user_pref("browser.newtabpage.enabled", false);
user_pref("browser.uitour.enabled", false);
user_pref("browser.fullscreen.autohide", true);
user_pref("browser.search.update", false);
user_pref("browser.rights.3.shown", true);
user_pref("app.update.auto", false);
user_pref("app.update.enabled", false);
user_pref("extensions.update.enabled", false);
user_pref("extensions.autoDisableScopes", 15);
user_pref("toolkit.telemetry.enabled", false);
user_pref("toolkit.telemetry.reportingpolicy.firstRun", false);
user_pref("datareporting.policy.dataSubmissionEnabled", false);
user_pref("datareporting.healthreport.uploadEnabled", false);
user_pref("toolkit.legacyUserProfileCustomizations.stylesheets", true);
user_pref("layout.css.devPixelsPerPx", "1.0");
user_pref("browser.display.use_system_colors", false);
user_pref("browser.startup.blankWindow", false);
user_pref("browser.tabs.remote.autostart", true);
user_pref("dom.disable_open_during_load", false);
user_pref("pdfjs.disabled", true);
