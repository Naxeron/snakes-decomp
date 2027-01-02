import createSnakesModule from './snakeshd.mjs';
import {
  buildStoreZip,
  cleanBasename,
  collectGameAssets,
  extractZipEntries,
  isZipBytes,
  validateAssetMap,
} from './extractor.js';

const MOUNT_ROOT = '/snakes';
const APP_DIR = `${MOUNT_ROOT}/apps/6r45_1`;
const SAVE_DIR = `${MOUNT_ROOT}/saves`;
const FONT_DIR = '/fonts';
const TOUCH_PREFS_KEY = 'snakeshd.web.touch.v1';

// Android/Web bridge file action codes (mirrors android_bridge.h)
const FILE_ACT = {
  EXPORT_SAVES: 1,
  IMPORT_SAVES: 2,
  IMPORT_PKG: 3,
  IMPORT_FOLDER: 4,
  REMOVE_FILES: 5,
  SEND_GAME: 8,
};

const SEND_STATE = {
  IDLE: 0,
  WORKING: 1,
  READY: 2,
  ERROR: 3,
};

const HAPTIC_MS = {
  1: 18, // pickup
  2: 14, // boost
  3: 32, // combo
  4: 45, // wall
  5: 90, // death
  6: 10, // UI tap
};

const dom = {
  canvas: document.getElementById('canvas'),
  launcher: document.getElementById('launcher-overlay'),
  backdropCanvas: document.getElementById('backdrop-canvas'),
  launcherStatus: document.getElementById('launcher-status'),
  launcherProgress: document.getElementById('launcher-progress'),
  launcherFootnote: document.getElementById('launcher-footnote'),
  rowDevLoad: document.getElementById('row-dev-load'),
  btnDevLoad: document.getElementById('btn-dev-load'),
  btnImportPkg: document.getElementById('btn-import-pkg'),
  btnImportFolder: document.getElementById('btn-import-folder'),
  rowExportSaves: document.getElementById('row-export-saves'),
  btnLauncherExportSaves: document.getElementById('btn-launcher-export-saves'),
  dropOverlay: document.getElementById('drop-overlay'),
  hudBar: document.getElementById('web-hud-bar'),
  btnAudioUnlock: document.getElementById('btn-audio-unlock'),
  btnHudMute: document.getElementById('btn-hud-mute'),
  btnHudOptions: document.getElementById('btn-hud-options'),
  btnHudFiles: document.getElementById('btn-hud-files'),
  btnHudFullscreen: document.getElementById('btn-hud-fullscreen'),
  filesDialog: document.getElementById('files-dialog'),
  filesDialogStatus: document.getElementById('files-dialog-status'),
  dlgExportSaves: document.getElementById('dlg-export-saves'),
  dlgImportSaves: document.getElementById('dlg-import-saves'),
  dlgSendGame: document.getElementById('dlg-send-game'),
  dlgImportPkg: document.getElementById('dlg-import-pkg'),
  dlgImportFolder: document.getElementById('dlg-import-folder'),
  dlgRemoveFiles: document.getElementById('dlg-remove-files'),
  inputPkg: document.getElementById('input-pkg'),
  inputFolder: document.getElementById('input-folder'),
  inputSaves: document.getElementById('input-saves'),
  toast: document.getElementById('toast-notice'),
};

let wasm = null;
let gameStarted = false;
let audioMuted = false;
let fsSyncTimer = null;
let fsSyncInFlight = false;
let fsSyncPending = false;
let toastTimer = null;
let dragCounter = 0;
let backdropAnimId = 0;
let devManifest = null;
let pendingReplaceAction = false;

/* ================= Track Web Audio Contexts for Autoplay Unlock ================= */
const trackedAudioContexts = new Set();
if (typeof window.AudioContext === 'function') {
  const NativeAC = window.AudioContext;
  window.AudioContext = function WrappedAudioContext(...args) {
    const opts = args.length === 0 ? [{ latencyHint: 'interactive' }] : args;
    const ctx = new NativeAC(...opts);
    trackedAudioContexts.add(ctx);
    ctx.addEventListener('statechange', updateAudioUnlockUi);
    queueMicrotask(updateAudioUnlockUi);
    return ctx;
  };
  window.AudioContext.prototype = NativeAC.prototype;
}

function anyAudioSuspended() {
  for (const ctx of trackedAudioContexts) {
    if (ctx.state === 'suspended') return true;
  }
  return false;
}

function unlockAllAudio() {
  for (const ctx of trackedAudioContexts) {
    if (ctx.state === 'suspended') {
      ctx.resume().then(updateAudioUnlockUi).catch(() => {});
    }
  }
  updateAudioUnlockUi();
}

function updateAudioUnlockUi() {
  if (!dom.btnAudioUnlock) return;
  const needUnlock = gameStarted && !audioMuted && anyAudioSuspended();
  dom.btnAudioUnlock.hidden = !needUnlock;
  dom.hudBar.dataset.pinned = needUnlock ? 'true' : 'false';
}

/* ================= Toast & Status Helpers ================= */

function showToast(msg, tone = 'normal', durationMs = 2600) {
  dom.toast.textContent = msg;
  dom.toast.dataset.tone = tone;
  dom.toast.hidden = false;
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => {
    dom.toast.hidden = true;
  }, durationMs);
}

function setLauncherStatus(msg, tone = 'normal') {
  dom.launcherStatus.textContent = msg;
  dom.launcherStatus.dataset.tone = tone;
}

function setLauncherBusy(busy, msg) {
  dom.launcherProgress.hidden = !busy;
  dom.btnImportPkg.disabled = busy;
  dom.btnImportFolder.disabled = busy;
  dom.btnDevLoad.disabled = busy;
  if (busy && msg) setLauncherStatus(msg, 'busy');
}

function setDialogStatus(msg, tone = 'normal') {
  dom.filesDialogStatus.textContent = msg;
  dom.filesDialogStatus.dataset.tone = tone;
}

/* ================= Perspective Cyber-Grid Backdrop (Matches SnakesUi.java) ================= */

function startBackdropAnimation() {
  if (backdropAnimId) return;
  const canvas = dom.backdropCanvas;
  const ctx = canvas.getContext('2d');
  if (!ctx) return;

  const reducedMotion = window.matchMedia('(prefers-reduced-motion: reduce)').matches;
  const startTime = performance.now();

  function drawFrame(now) {
    if (dom.launcher.hidden) {
      backdropAnimId = 0;
      return;
    }

    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    const w = Math.max(1, Math.round(window.innerWidth * dpr));
    const h = Math.max(1, Math.round(window.innerHeight * dpr));
    if (canvas.width !== w || canvas.height !== h) {
      canvas.width = w;
      canvas.height = h;
    }

    ctx.fillStyle = '#000000';
    ctx.fillRect(0, 0, w, h);

    // Subtle cobalt horizon aura
    const aura = ctx.createRadialGradient(w * 0.5, h * 0.54, 0, w * 0.5, h * 0.54, Math.max(w, h) * 0.55);
    aura.addColorStop(0, 'rgba(28, 12, 148, 0.22)');
    aura.addColorStop(1, 'rgba(0, 0, 0, 0)');
    ctx.fillStyle = aura;
    ctx.fillRect(0, 0, w, h);

    const elapsed = reducedMotion ? 0 : now - startTime;
    const scroll = (elapsed % 5600) / 5600;
    const horizonY = h * 0.56;
    const floorH = h - horizonY;
    const cx = w * 0.5;

    ctx.lineWidth = Math.max(1, 0.9 * dpr);
    const numRows = 11;
    for (let i = 0; i < numRows; i++) {
      const depth = (i + (1 - scroll)) / numRows;
      if (depth <= 0.05) continue;
      const y = horizonY + floorH * (depth * depth);
      const alpha = Math.min(0.24, Math.max(0.02, depth * depth * 0.25));
      ctx.strokeStyle = `rgba(102, 102, 186, ${alpha.toFixed(3)})`;
      ctx.beginPath();
      ctx.moveTo(0, y);
      ctx.lineTo(w, y);
      ctx.stroke();
    }

    const halfCols = 7;
    const spread = w * 0.15;
    for (let c = -halfCols; c <= halfCols; c++) {
      const xTop = cx + c * (spread * 0.22);
      const xBot = cx + c * (spread * 1.95);
      const alpha = Math.max(0.03, (42 - Math.abs(c) * 4) / 255);
      ctx.strokeStyle = `rgba(96, 96, 178, ${alpha.toFixed(3)})`;
      ctx.beginPath();
      ctx.moveTo(xTop, horizonY);
      ctx.lineTo(xBot, h);
      ctx.stroke();
    }

    // Top/bottom vignette
    const vig = ctx.createLinearGradient(0, 0, 0, h);
    vig.addColorStop(0, 'rgba(0, 0, 0, 0.62)');
    vig.addColorStop(0.24, 'rgba(0, 0, 0, 0.05)');
    vig.addColorStop(0.8, 'rgba(0, 0, 0, 0.10)');
    vig.addColorStop(1, 'rgba(0, 0, 0, 0.68)');
    ctx.fillStyle = vig;
    ctx.fillRect(0, 0, w, h);

    if (!reducedMotion) {
      backdropAnimId = requestAnimationFrame(drawFrame);
    }
  }

  backdropAnimId = requestAnimationFrame(drawFrame);
}

/* ================= Emscripten Virtual FS & IDBFS Helpers ================= */

function ensureDir(FS, path) {
  const parts = path.split('/').filter(Boolean);
  let cur = '';
  for (const part of parts) {
    cur += `/${part}`;
    try {
      FS.mkdir(cur);
    } catch {
      // already exists
    }
  }
}

function listDirFiles(FS, dir) {
  try {
    return FS.readdir(dir).filter((name) => name !== '.' && name !== '..');
  } catch {
    return [];
  }
}

function syncFs(populateFromIdb) {
  return new Promise((resolve) => {
    if (!wasm || !wasm.FS) {
      resolve();
      return;
    }
    wasm.FS.syncfs(populateFromIdb, (err) => {
      if (err) console.warn('[SnakesWeb] IDBFS sync error:', err);
      resolve();
    });
  });
}

function scheduleFsSync() {
  if (fsSyncTimer) clearTimeout(fsSyncTimer);
  fsSyncTimer = setTimeout(async () => {
    fsSyncTimer = null;
    if (fsSyncInFlight) {
      fsSyncPending = true;
      return;
    }
    fsSyncInFlight = true;
    await syncFs(false);
    fsSyncInFlight = false;
    if (fsSyncPending) {
      fsSyncPending = false;
      scheduleFsSync();
    }
  }, 180);
}

function inspectInstalledAssets() {
  if (!wasm || !wasm.FS) return { ok: false, missing: [], edition: 'Not Imported', count: 0 };
  const map = new Map();
  for (const name of listDirFiles(wasm.FS, APP_DIR)) {
    try {
      const st = wasm.FS.stat(`${APP_DIR}/${name}`);
      if (wasm.FS.isFile(st.mode) && st.size > 0) {
        map.set(name, new Uint8Array(1)); // non-empty marker
      }
    } catch {
      // ignore
    }
  }
  return validateAssetMap(map);
}

function getSaveFileEntries() {
  if (!wasm || !wasm.FS) return [];
  const entries = [];
  for (const name of listDirFiles(wasm.FS, SAVE_DIR)) {
    const low = name.toLowerCase();
    if (low === 'sno.bin' || low === 'sts.bin' || low === 'snakes.ini') {
      try {
        const data = wasm.FS.readFile(`${SAVE_DIR}/${name}`);
        if (data && data.length > 0) entries.push({ name, data });
      } catch {
        // ignore
      }
    }
  }
  return entries;
}

function clearDirectoryFiles(dir) {
  if (!wasm || !wasm.FS) return;
  for (const name of listDirFiles(wasm.FS, dir)) {
    const full = `${dir}/${name}`;
    try {
      const st = wasm.FS.stat(full);
      if (wasm.FS.isFile(st.mode)) wasm.FS.unlink(full);
    } catch {
      // ignore
    }
  }
}

async function preloadFonts() {
  ensureDir(wasm.FS, FONT_DIR);
  const fonts = [
    ['fonts/LiberationSans-Regular.ttf', `${FONT_DIR}/regular.ttf`],
    ['fonts/LiberationSans-Bold.ttf', `${FONT_DIR}/bold.ttf`],
  ];
  await Promise.all(
    fonts.map(async ([url, vfsPath]) => {
      try {
        const res = await fetch(url);
        if (!res.ok) return;
        const buf = new Uint8Array(await res.arrayBuffer());
        wasm.FS.writeFile(vfsPath, buf);
      } catch (err) {
        console.warn(`[SnakesWeb] Optional HD font load skipped (${url}):`, err);
      }
    }),
  );
}

async function probeDevLocalAssets() {
  try {
    const res = await fetch('./__dev_assets__/manifest.json', { cache: 'no-store' });
    if (!res.ok) return null;
    const data = await res.json();
    if (data && Array.isArray(data.files) && data.files.length >= 5) {
      return data;
    }
  } catch {
    // Expected in production / static hosting
  }
  return null;
}

/* ================= Native Bridge Synchronization ================= */

function loadTouchPrefs() {
  try {
    const raw = localStorage.getItem(TOUCH_PREFS_KEY);
    if (!raw) return null;
    return JSON.parse(raw);
  } catch {
    return null;
  }
}

function saveTouchPrefs(prefs) {
  try {
    localStorage.setItem(TOUCH_PREFS_KEY, JSON.stringify(prefs));
  } catch {
    // ignore storage quota errors
  }
}

function pushFilesStatusToC(msg, tone = 0) {
  if (!wasm || !wasm._web_set_files_status) return;
  const len = wasm.lengthBytesUTF8(msg) + 1;
  const ptr = wasm._malloc(len);
  try {
    wasm.stringToUTF8(msg, ptr, len);
    wasm._web_set_files_status(ptr, tone);
  } finally {
    wasm._free(ptr);
  }
}

function pushSendGameStatusToC(state, pct, msg) {
  if (!wasm || !wasm._web_set_send_game_status) return;
  const text = msg || '';
  const len = wasm.lengthBytesUTF8(text) + 1;
  const ptr = wasm._malloc(len);
  try {
    wasm.stringToUTF8(text, ptr, len);
    wasm._web_set_send_game_status(state, pct, ptr);
  } finally {
    wasm._free(ptr);
  }
}

function syncCanvasViewport() {
  if (!wasm) return;
  const w = Math.max(1, Math.round(window.innerWidth));
  const h = Math.max(1, Math.round(window.innerHeight));
  if (wasm._web_set_viewport_size) {
    wasm._web_set_viewport_size(w, h);
  }
  if (wasm._web_set_safe_insets) {
    const cs = getComputedStyle(document.documentElement);
    const parsePx = (v) => Math.max(0, Math.round(parseFloat(v) || 0));
    const dpr = Math.max(1, window.devicePixelRatio || 1);
    wasm._web_set_safe_insets(
      parsePx(cs.getPropertyValue('--snk-safe-left')) * dpr,
      parsePx(cs.getPropertyValue('--snk-safe-top')) * dpr,
      parsePx(cs.getPropertyValue('--snk-safe-right')) * dpr,
      parsePx(cs.getPropertyValue('--snk-safe-bottom')) * dpr,
      dpr,
    );
  }
}

/* ================= Asset & Save Import / Export Flows ================= */

async function installAssetMap(assetMap, shouldReloadIfRunning) {
  const check = validateAssetMap(assetMap);
  if (!check.ok) {
    const msg = `Missing required Snakes PAK files: ${check.missing.join(', ')}`;
    if (!gameStarted) {
      setLauncherStatus(msg, 'error');
    } else {
      setDialogStatus(msg, 'error');
      pushFilesStatusToC('Missing PAK files', 2);
      showToast(msg, 'error', 4000);
    }
    return false;
  }

  ensureDir(wasm.FS, APP_DIR);
  clearDirectoryFiles(APP_DIR);
  for (const [name, bytes] of assetMap.entries()) {
    wasm.FS.writeFile(`${APP_DIR}/${name}`, bytes);
  }
  await syncFs(false);

  if (!gameStarted) {
    setLauncherStatus(`${check.edition} — Launching Snakes HD…`, 'ok');
    setTimeout(() => launchGame(), 180);
  } else if (shouldReloadIfRunning) {
    pushFilesStatusToC(check.edition, 1);
    showToast(`${check.edition} imported — reloading…`, 'ok', 1800);
    setTimeout(() => window.location.reload(), 450);
  }
  return true;
}

async function handleImportFiles(fileList, replaceRunning = false) {
  if (!fileList || fileList.length === 0) return;
  if (!gameStarted) {
    setLauncherBusy(true, 'Extracting and validating game files…');
  } else {
    setDialogStatus('Extracting and validating game files…', 'normal');
  }

  try {
    const assets = await collectGameAssets(fileList);
    if (!gameStarted) setLauncherBusy(false);
    await installAssetMap(assets, replaceRunning);
  } catch (err) {
    const msg = err?.message || 'Failed to read game archive.';
    if (!gameStarted) {
      setLauncherBusy(false);
      setLauncherStatus(msg, 'error');
    } else {
      setDialogStatus(msg, 'error');
      pushFilesStatusToC('Import failed', 2);
      showToast(msg, 'error', 3800);
    }
  }
}

async function handleLoadDevAssets() {
  if (!devManifest) return;
  setLauncherBusy(true, 'Loading local apps/6r45_1 files…');
  try {
    const map = new Map();
    await Promise.all(
      devManifest.files.map(async (fname) => {
        const res = await fetch(`./__dev_assets__/${encodeURIComponent(fname)}`, { cache: 'no-store' });
        if (!res.ok) throw new Error(`Failed to fetch ${fname}`);
        map.set(fname.toLowerCase(), new Uint8Array(await res.arrayBuffer()));
      }),
    );
    setLauncherBusy(false);
    await installAssetMap(map, false);
  } catch (err) {
    setLauncherBusy(false);
    setLauncherStatus(err?.message || 'Failed to load local assets.', 'error');
  }
}

function handleExportSaves() {
  const entries = getSaveFileEntries();
  if (entries.length === 0) {
    const msg = 'No saved progress found yet.';
    setDialogStatus(msg, 'error');
    pushFilesStatusToC(msg, 2);
    showToast(msg, 'error');
    return;
  }
  const zipBytes = buildStoreZip(entries);
  const blob = new Blob([zipBytes], { type: 'application/zip' });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = 'snakes-saves-backup.zip';
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 4000);

  const okMsg = `Exported ${entries.length} save file${entries.length === 1 ? '' : 's'}.`;
  setDialogStatus(okMsg, 'ok');
  pushFilesStatusToC('Saves exported', 1);
  showToast(okMsg, 'ok');
}

async function handleImportSaves(fileList) {
  if (!fileList || fileList.length === 0) return;
  ensureDir(wasm.FS, SAVE_DIR);

  let imported = 0;
  try {
    for (const file of Array.from(fileList)) {
      const bytes = new Uint8Array(await file.arrayBuffer());
      if (isZipBytes(bytes)) {
        const entries = await extractZipEntries(bytes);
        for (const [name, payload] of entries.entries()) {
          if (name === 'sno.bin' || name === 'sts.bin' || name === 'snakes.ini') {
            wasm.FS.writeFile(`${SAVE_DIR}/${name}`, payload);
            imported++;
          }
        }
      } else {
        const base = cleanBasename(file.name);
        if (base === 'sno.bin' || base === 'sts.bin' || base === 'snakes.ini') {
          wasm.FS.writeFile(`${SAVE_DIR}/${base}`, bytes);
          imported++;
        }
      }
    }
    if (imported === 0) {
      throw new Error('No Snakes save files (sno.bin, sts.bin, snakes.ini) found.');
    }
    await syncFs(false);
    if (wasm._web_trigger_reload_saves) wasm._web_trigger_reload_saves();
    const msg = `Imported ${imported} save file${imported === 1 ? '' : 's'}.`;
    setDialogStatus(msg, 'ok');
    pushFilesStatusToC('Saves imported', 1);
    showToast(msg, 'ok');
  } catch (err) {
    const msg = err?.message || 'Save import failed.';
    setDialogStatus(msg, 'error');
    pushFilesStatusToC('Save import failed', 2);
    showToast(msg, 'error', 3600);
  }
}

async function handleRemoveGameFiles() {
  clearDirectoryFiles(APP_DIR);
  await syncFs(false);
  showToast('Game files removed (saves preserved). Reloading…', 'ok', 1500);
  setTimeout(() => window.location.reload(), 400);
}

function getGameAssetEntries() {
  if (!wasm || !wasm.FS) return [];
  const entries = [];
  for (const name of listDirFiles(wasm.FS, APP_DIR)) {
    const low = name.toLowerCase();
    if (low === 'sno.bin' || low === 'sts.bin' || low === 'snakes.ini') continue;
    try {
      const full = `${APP_DIR}/${name}`;
      const st = wasm.FS.stat(full);
      if (!wasm.FS.isFile(st.mode) || st.size <= 0) continue;
      const data = wasm.FS.readFile(full);
      if (data && data.length > 0) {
        entries.push({ name: `6r45_1/${name}`, data });
      }
    } catch {
      // ignore unreadable entry
    }
  }
  return entries;
}

function triggerBlobDownload(blob, filename) {
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 4000);
}

async function handleSendGame() {
  pushSendGameStatusToC(SEND_STATE.WORKING, 20, 'Packing 6r45_1.zip...');
  const entries = getGameAssetEntries();
  if (entries.length === 0) {
    const msg = 'No game files found';
    pushSendGameStatusToC(SEND_STATE.ERROR, 0, msg);
    setDialogStatus(msg, 'error');
    showToast(msg, 'error');
    return;
  }

  try {
    pushSendGameStatusToC(SEND_STATE.WORKING, 65, 'Packing 6r45_1.zip...');
    const zipBytes = buildStoreZip(entries);
    const zipName = 'SnakesHD-6r45_1.zip';
    const blob = new Blob([zipBytes], { type: 'application/zip' });
    const sizeLabel =
      zipBytes.byteLength >= 950 * 1024
        ? `${(zipBytes.byteLength / (1024 * 1024)).toFixed(1)} MB`
        : `${Math.max(1, Math.round(zipBytes.byteLength / 1024))} KB`;

    let shared = false;
    if (typeof navigator !== 'undefined' && typeof navigator.share === 'function' && typeof File === 'function') {
      try {
        const shareFile = new File([blob], zipName, { type: 'application/zip' });
        if (typeof navigator.canShare !== 'function' || navigator.canShare({ files: [shareFile] })) {
          pushSendGameStatusToC(SEND_STATE.READY, 100, `Ready (${sizeLabel})`);
          await navigator.share({
            title: 'Snakes HD Game Assets',
            text: 'Import this ZIP in Snakes HD (Web, Android, or PC).',
            files: [shareFile],
          });
          shared = true;
        }
      } catch (err) {
        if (err && err.name === 'AbortError') {
          pushSendGameStatusToC(SEND_STATE.READY, 100, `Ready (${sizeLabel})`);
          return;
        }
        // Fallback to direct download when Web Share is unavailable or declined by activation policy
      }
    }

    if (!shared) {
      triggerBlobDownload(blob, zipName);
    }

    const okMsg = shared ? `Shared (${sizeLabel})` : `Saved ZIP (${sizeLabel})`;
    pushSendGameStatusToC(SEND_STATE.READY, 100, okMsg);
    setDialogStatus(`${zipName} (${sizeLabel}) — clean assets, no saves`, 'ok');
    showToast(`${okMsg} — ${zipName}`, 'ok');
  } catch (err) {
    const msg = err?.message || 'Failed to pack game ZIP';
    pushSendGameStatusToC(SEND_STATE.ERROR, 0, msg);
    setDialogStatus(msg, 'error');
    showToast(msg, 'error', 3600);
  }
}

/* ================= Web Bridge Registered Before WASM Boot ================= */

window.SnakesWebBridge = {
  scheduleFsSync,

  onPrefsChanged(prefs) {
    saveTouchPrefs(prefs);
    if (prefs && typeof prefs.touch_mode === 'number') {
      const coarse =
        window.matchMedia('(pointer: coarse)').matches || (navigator.maxTouchPoints || 0) > 0;
      const touchOn = prefs.touch_mode === 1 || (prefs.touch_mode === 0 && coarse);
      document.body.dataset.touch = touchOn ? 'true' : 'false';
    }
  },

  onHaptic(eventId) {
    if (typeof navigator !== 'undefined' && typeof navigator.vibrate === 'function') {
      const ms = HAPTIC_MS[eventId] || 12;
      try {
        navigator.vibrate(ms);
      } catch {
        // ignore blocked vibration
      }
    }
  },

  onFileAction(action) {
    switch (action) {
      case FILE_ACT.EXPORT_SAVES:
        handleExportSaves();
        break;
      case FILE_ACT.IMPORT_SAVES:
        dom.inputSaves.value = '';
        dom.inputSaves.click();
        break;
      case FILE_ACT.IMPORT_PKG:
        pendingReplaceAction = true;
        dom.inputPkg.value = '';
        dom.inputPkg.click();
        break;
      case FILE_ACT.IMPORT_FOLDER:
        pendingReplaceAction = true;
        dom.inputFolder.value = '';
        dom.inputFolder.click();
        break;
      case FILE_ACT.REMOVE_FILES:
        handleRemoveGameFiles();
        break;
      case FILE_ACT.SEND_GAME:
        handleSendGame();
        break;
      default:
        break;
    }
  },

  requestFullscreen(enable) {
    toggleFullscreen(enable);
  },

  onRuntimeFlags(flags, langCode) {
    document.documentElement.lang = langCode || 'en';
    const inGameplay = (flags & 1) !== 0;
    const inMenu = (flags & 4) !== 0;
    dom.hudBar.dataset.gameplay = inGameplay && !inMenu ? 'true' : 'false';
  },

  onExited() {
    window.location.reload();
  },
};

/* ================= Launch Snakes HD WASM Runtime ================= */

function launchGame() {
  if (gameStarted || !wasm) return;
  gameStarted = true;

  dom.launcher.hidden = true;
  if (backdropAnimId) {
    cancelAnimationFrame(backdropAnimId);
    backdropAnimId = 0;
  }
  dom.hudBar.hidden = false;

  const isCoarseTouch =
    window.matchMedia('(pointer: coarse)').matches || (navigator.maxTouchPoints || 0) > 0;
  if (wasm._web_set_touch_device) {
    wasm._web_set_touch_device(isCoarseTouch ? 1 : 0);
  }

  const savedTouch = loadTouchPrefs();
  const touchActive =
    savedTouch?.touch_mode === 1 || (savedTouch?.touch_mode !== 2 && isCoarseTouch);
  document.body.dataset.touch = touchActive ? 'true' : 'false';
  updateHudLabels();
  if (savedTouch && wasm._web_set_touch_config) {
    wasm._web_set_touch_config(
      savedTouch.touch_mode ?? 0,
      savedTouch.touch_layout ?? 0,
      savedTouch.smart_dpad === false ? 0 : 1,
      savedTouch.extra_buttons === false ? 0 : 1,
      savedTouch.touch_scale ?? 100,
      savedTouch.touch_opacity ?? 72,
      savedTouch.touch_mirror ? 1 : 0,
      savedTouch.haptics === false ? 0 : 1,
    );
  }

  const status = inspectInstalledAssets();
  pushFilesStatusToC(status.edition, 0);
  setDialogStatus(`${status.edition} — Stored in browser IndexedDB`, 'normal');

  syncCanvasViewport();
  dom.canvas.focus({ preventScroll: true });

  const urlParams = new URLSearchParams(window.location.search);
  const args = [];
  if (urlParams.get('vanilla') === '1') args.push('--vanilla');
  if (urlParams.get('fps') === '1') args.push('--fps');
  if (urlParams.get('skip-intro') === '1') args.push('--skip-intro');
  if (urlParams.get('lang')) {
    args.push('--lang', urlParams.get('lang'));
  }

  try {
    wasm.callMain(args);
  } catch (err) {
    console.error('[SnakesWeb] Launch error:', err);
    gameStarted = false;
    dom.launcher.hidden = false;
    dom.hudBar.hidden = true;
    startBackdropAnimation();
    setLauncherStatus(`Launch failed: ${err?.message || err}`, 'error');
    return;
  }

  setTimeout(updateAudioUnlockUi, 350);
}

/* ================= Fullscreen, Dialog & Input Event Wiring ================= */

function updateHudLabels() {
  const compact = window.innerWidth <= 680;
  const isFs = Boolean(document.fullscreenElement);
  dom.btnHudMute.textContent = compact
    ? audioMuted
      ? 'Muted'
      : 'Audio'
    : audioMuted
      ? 'Sound: Off'
      : 'Sound: On';
  dom.btnHudFullscreen.textContent = compact
    ? isFs
      ? 'Exit'
      : 'Full'
    : isFs
      ? 'Exit Full'
      : 'Fullscreen';
  dom.btnHudFullscreen.hidden = !document.documentElement.requestFullscreen;
}

function toggleFullscreen(forceEnable) {
  const isFs = Boolean(document.fullscreenElement);
  const wantFs = typeof forceEnable === 'boolean' ? forceEnable : !isFs;
  if (wantFs && !isFs) {
    document.documentElement.requestFullscreen?.().catch(() => {});
  } else if (!wantFs && isFs) {
    document.exitFullscreen?.().catch(() => {});
  }
}

function wireEvents() {
  // Audio autoplay unlock on first user interaction
  const unlockOnce = () => unlockAllAudio();
  window.addEventListener('pointerdown', unlockOnce, { passive: true });
  window.addEventListener('keydown', unlockOnce, { passive: true });
  dom.btnAudioUnlock.addEventListener('click', () => {
    unlockAllAudio();
    dom.canvas.focus({ preventScroll: true });
  });

  // Prevent browser page scroll / browser F-key defaults while playing
  window.addEventListener(
    'keydown',
    (e) => {
      if (!gameStarted || dom.filesDialog.open) return;
      const blockKeys = new Set([
        'ArrowUp',
        'ArrowDown',
        'ArrowLeft',
        'ArrowRight',
        'Space',
        'F1',
        'F2',
        'F3',
        'F4',
        'F5',
        'F6',
        'F7',
        'F8',
        'F9',
        'F10',
        'F12',
      ]);
      if (blockKeys.has(e.code)) {
        e.preventDefault();
      }
    },
    { passive: false },
  );

  // Canvas resize & DPR updates
  let resizeTimer = null;
  const onResize = () => {
    clearTimeout(resizeTimer);
    resizeTimer = setTimeout(() => {
      syncCanvasViewport();
      updateHudLabels();
    }, 40);
  };
  window.addEventListener('resize', onResize);
  window.addEventListener('orientationchange', onResize);
  window.addEventListener(
    'touchstart',
    () => {
      document.body.dataset.touch = 'true';
    },
    { passive: true, once: true },
  );
  updateHudLabels();

  // Flush IDBFS & update pause/audio on visibility changes
  document.addEventListener('visibilitychange', () => {
    if (document.hidden) {
      if (wasm && wasm._web_release_all_keys) wasm._web_release_all_keys();
      scheduleFsSync();
    } else {
      syncCanvasViewport();
    }
  });

  // Launcher buttons
  dom.btnImportPkg.addEventListener('click', () => {
    pendingReplaceAction = false;
    dom.inputPkg.value = '';
    dom.inputPkg.click();
  });
  dom.btnImportFolder.addEventListener('click', () => {
    pendingReplaceAction = false;
    dom.inputFolder.value = '';
    dom.inputFolder.click();
  });
  dom.btnDevLoad.addEventListener('click', handleLoadDevAssets);
  dom.btnLauncherExportSaves.addEventListener('click', handleExportSaves);

  // Hidden file inputs
  dom.inputPkg.addEventListener('change', (e) => {
    handleImportFiles(e.target.files, pendingReplaceAction || gameStarted);
  });
  dom.inputFolder.addEventListener('change', (e) => {
    handleImportFiles(e.target.files, pendingReplaceAction || gameStarted);
  });
  dom.inputSaves.addEventListener('change', (e) => {
    handleImportSaves(e.target.files);
  });

  // Global drag & drop support
  window.addEventListener('dragenter', (e) => {
    if (!e.dataTransfer || !Array.from(e.dataTransfer.types).includes('Files')) return;
    e.preventDefault();
    dragCounter++;
    dom.dropOverlay.hidden = false;
  });
  window.addEventListener('dragover', (e) => {
    if (!e.dataTransfer || !Array.from(e.dataTransfer.types).includes('Files')) return;
    e.preventDefault();
    e.dataTransfer.dropEffect = 'copy';
  });
  window.addEventListener('dragleave', () => {
    dragCounter = Math.max(0, dragCounter - 1);
    if (dragCounter === 0) dom.dropOverlay.hidden = true;
  });
  window.addEventListener('drop', (e) => {
    e.preventDefault();
    dragCounter = 0;
    dom.dropOverlay.hidden = true;
    if (e.dataTransfer?.files?.length) {
      handleImportFiles(e.dataTransfer.files, gameStarted);
    }
  });

  // In-game toolbar actions
  dom.btnHudMute.addEventListener('click', () => {
    audioMuted = !audioMuted;
    if (wasm && wasm._web_set_audio_muted) {
      wasm._web_set_audio_muted(audioMuted ? 1 : 0);
    }
    dom.btnHudMute.setAttribute('aria-pressed', String(audioMuted));
    updateHudLabels();
    updateAudioUnlockUi();
    dom.canvas.focus({ preventScroll: true });
  });

  dom.btnHudOptions.addEventListener('click', () => {
    unlockAllAudio();
    if (wasm && wasm._web_open_options) wasm._web_open_options();
    dom.canvas.focus({ preventScroll: true });
  });

  dom.btnHudFiles.addEventListener('click', () => {
    const status = inspectInstalledAssets();
    const saves = getSaveFileEntries();
    setDialogStatus(
      `${status.edition} • ${saves.length} save file${saves.length === 1 ? '' : 's'} stored`,
      'normal',
    );
    if (wasm && wasm._web_set_modal_open) wasm._web_set_modal_open(1);
    dom.filesDialog.showModal();
  });

  dom.btnHudFullscreen.addEventListener('click', () => {
    toggleFullscreen();
    dom.canvas.focus({ preventScroll: true });
  });

  document.addEventListener('fullscreenchange', () => {
    updateHudLabels();
    syncCanvasViewport();
  });

  // Dialog buttons & light-dismiss fallback (per Modern Web Guidance Dialog guide)
  dom.filesDialog.addEventListener('close', () => {
    dom.filesDialog.returnValue = '';
    if (wasm && wasm._web_set_modal_open) wasm._web_set_modal_open(0);
    dom.canvas.focus({ preventScroll: true });
  });

  if (!('closedBy' in HTMLDialogElement.prototype)) {
    const isOutside = (e) => {
      const r = dom.filesDialog.getBoundingClientRect();
      return e.clientX < r.left || e.clientX > r.right || e.clientY < r.top || e.clientY > r.bottom;
    };
    let downOutside = false;
    dom.filesDialog.addEventListener('pointerdown', (e) => {
      downOutside = isOutside(e);
    });
    dom.filesDialog.addEventListener('pointerup', (e) => {
      if (downOutside && isOutside(e)) dom.filesDialog.close();
    });
  }

  dom.dlgExportSaves.addEventListener('click', handleExportSaves);
  dom.dlgSendGame.addEventListener('click', handleSendGame);
  dom.dlgImportSaves.addEventListener('click', () => {
    dom.inputSaves.value = '';
    dom.inputSaves.click();
  });
  dom.dlgImportPkg.addEventListener('click', () => {
    pendingReplaceAction = true;
    dom.inputPkg.value = '';
    dom.inputPkg.click();
  });
  dom.dlgImportFolder.addEventListener('click', () => {
    pendingReplaceAction = true;
    dom.inputFolder.value = '';
    dom.inputFolder.click();
  });
  dom.dlgRemoveFiles.addEventListener('click', () => {
    dom.filesDialog.close();
    handleRemoveGameFiles();
  });
}

/* ================= Bootstrap ================= */

async function bootstrap() {
  startBackdropAnimation();
  wireEvents();

  // Feature check: WebGL 2.0
  const glProbe = document.createElement('canvas').getContext('webgl2');
  if (!glProbe) {
    setLauncherStatus('WebGL 2.0 is required to run Snakes HD in this browser.', 'error');
    return;
  }

  // Prefer dedicated high-performance GPU for the game canvas on dual-GPU systems
  const origCanvasGetContext = dom.canvas.getContext.bind(dom.canvas);
  dom.canvas.getContext = (type, attrs) => {
    if (type === 'webgl2' || type === 'webgl') {
      return origCanvasGetContext(type, {
        powerPreference: 'high-performance',
        ...attrs,
      });
    }
    return origCanvasGetContext(type, attrs);
  };

  try {
    wasm = await createSnakesModule({
      canvas: dom.canvas,
      print: (txt) => console.log('[Snakes]', txt),
      printErr: (txt) => console.log('[Snakes]', txt),
    });
  } catch (err) {
    console.error('[SnakesWeb] Failed to load WASM module:', err);
    setLauncherStatus(`Failed to initialize WebAssembly runtime: ${err?.message || err}`, 'error');
    return;
  }

  ensureDir(wasm.FS, MOUNT_ROOT);
  wasm.FS.mount(wasm.IDBFS, {}, MOUNT_ROOT);
  await syncFs(true);
  ensureDir(wasm.FS, APP_DIR);
  ensureDir(wasm.FS, SAVE_DIR);

  await preloadFonts();

  const installed = inspectInstalledAssets();
  const saves = getSaveFileEntries();

  if (installed.ok) {
    launchGame();
    return;
  }

  // Dev-server convenience: probe optional local apps/6r45_1 endpoint (absent in production)
  devManifest = await probeDevLocalAssets();
  if (devManifest) {
    dom.rowDevLoad.hidden = false;
    dom.btnImportPkg.classList.remove('hex-btn--primary');
    dom.btnImportPkg.classList.add('hex-btn--secondary');
  }

  dom.btnImportPkg.disabled = false;
  dom.btnImportFolder.disabled = false;

  if (saves.length > 0) {
    dom.rowExportSaves.hidden = false;
    dom.launcherFootnote.textContent = `${saves.length} existing save file${saves.length === 1 ? '' : 's'} preserved in IndexedDB. Import game files to resume right where you left off.`;
  }

  setLauncherStatus('Import your Snakes game files (.zip, .sis/.sisx, or folder) to play.');

  // Optional dev shortcut (?autoload=1 when local dev server exposes __dev_assets__)
  const params = new URLSearchParams(window.location.search);
  if (devManifest && params.get('autoload') === '1') {
    await handleLoadDevAssets();
  }
}

bootstrap();
