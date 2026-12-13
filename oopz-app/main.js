'use strict';

const fs = require('fs');
const os = require('os');
const path = require('path');
const { app, BrowserWindow, screen, session, shell } = require('electron');

const OOPZ_URL = 'https://web.oopz.cn/?ch=oopzcn';
const USER_DATA_DIR = path.join(os.homedir(), '.config', 'oopz-electron');
const WINDOW_STATE_FILE = path.join(USER_DATA_DIR, 'window-state.json');
const DEFAULT_BOUNDS = { width: 1280, height: 800, isMaximized: false };

const ALLOWED_PERMISSIONS = new Set([
  'media',
  'audioCapture',
  'mediaKeySystem',
  'notifications',
  'clipboard-sanitized-write',
  'clipboard-read',
  'fullscreen',
  'speaker-selection',
]);

app.setName('oopz');
app.setPath('userData', USER_DATA_DIR);
if (typeof app.setDesktopName === 'function') {
  app.setDesktopName('oopz.desktop');
}

function buildCleanUserAgent(rawUA) {
  return String(rawUA || '')
    .replace(/\sElectron\/[^\s]+/g, '')
    .replace(/\soopz\/[^\s]+/gi, '')
    .replace(/\s{2,}/g, ' ')
    .trim();
}

function isOopzOrigin(rawUrl) {
  if (!rawUrl) return false;
  try {
    const parsed = new URL(rawUrl);
    if (parsed.protocol !== 'https:') return false;
    const host = parsed.hostname.toLowerCase();
    return host === 'oopz.cn' || host.endsWith('.oopz.cn');
  } catch {
    return false;
  }
}

function extractLaunchUrl(argv) {
  for (const arg of argv.slice(1)) {
    if (typeof arg === 'string' && arg.startsWith('https://') && isOopzOrigin(arg)) {
      return arg;
    }
  }
  return null;
}

function isBoundsVisible(bounds) {
  if (typeof bounds.x !== 'number' || typeof bounds.y !== 'number') {
    return false;
  }
  const displays = screen.getAllDisplays();
  return displays.some(({ workArea }) => {
    const overlapX = Math.max(
      0,
      Math.min(bounds.x + bounds.width, workArea.x + workArea.width) - Math.max(bounds.x, workArea.x)
    );
    const overlapY = Math.max(
      0,
      Math.min(bounds.y + bounds.height, workArea.y + workArea.height) - Math.max(bounds.y, workArea.y)
    );
    return overlapX >= 100 && overlapY >= 100;
  });
}

function loadWindowState() {
  try {
    const raw = fs.readFileSync(WINDOW_STATE_FILE, 'utf8');
    const saved = JSON.parse(raw);
    const width = Number.isFinite(saved.width) && saved.width >= 900 ? Math.round(saved.width) : DEFAULT_BOUNDS.width;
    const height = Number.isFinite(saved.height) && saved.height >= 600 ? Math.round(saved.height) : DEFAULT_BOUNDS.height;
    const state = {
      width,
      height,
      isMaximized: Boolean(saved.isMaximized),
    };
    if (Number.isFinite(saved.x) && Number.isFinite(saved.y)) {
      const candidate = { x: Math.round(saved.x), y: Math.round(saved.y), width, height };
      if (isBoundsVisible(candidate)) {
        state.x = candidate.x;
        state.y = candidate.y;
      }
    }
    return state;
  } catch {
    return { ...DEFAULT_BOUNDS };
  }
}

function saveWindowState(state) {
  try {
    fs.mkdirSync(USER_DATA_DIR, { recursive: true });
    const tmpFile = `${WINDOW_STATE_FILE}.tmp`;
    fs.writeFileSync(tmpFile, JSON.stringify(state, null, 2) + '\n', 'utf8');
    fs.renameSync(tmpFile, WINDOW_STATE_FILE);
  } catch {
    // Non-fatal: ignore transient persistence errors
  }
}

const gotSingleInstanceLock = app.requestSingleInstanceLock();
if (!gotSingleInstanceLock) {
  app.quit();
} else {
  const cleanUA = buildCleanUserAgent(app.userAgentFallback);
  app.userAgentFallback = cleanUA;

  let mainWindow = null;

  app.on('second-instance', (_event, commandLine) => {
    if (!mainWindow) return;
    if (mainWindow.isMinimized()) {
      mainWindow.restore();
    }
    if (!mainWindow.isVisible()) {
      mainWindow.show();
    }
    mainWindow.focus();

    const targetUrl = extractLaunchUrl(commandLine);
    if (targetUrl) {
      mainWindow.loadURL(targetUrl, { userAgent: cleanUA });
    }
  });

  function createMainWindow() {
    const state = loadWindowState();
    let normalBounds = {
      x: state.x,
      y: state.y,
      width: state.width,
      height: state.height,
    };
    let saveTimer = null;

    const persistNow = () => {
      if (!mainWindow || mainWindow.isDestroyed()) return;
      const isMaximized = mainWindow.isMaximized();
      if (!isMaximized && !mainWindow.isMinimized()) {
        normalBounds = mainWindow.getBounds();
      }
      saveWindowState({
        ...normalBounds,
        isMaximized,
      });
    };

    const schedulePersist = () => {
      if (saveTimer) clearTimeout(saveTimer);
      saveTimer = setTimeout(() => {
        saveTimer = null;
        persistNow();
      }, 250);
    };

    const windowOptions = {
      width: state.width,
      height: state.height,
      minWidth: 900,
      minHeight: 600,
      title: 'OOPZ',
      backgroundColor: '#121417',
      autoHideMenuBar: true,
      show: false,
      webPreferences: {
        contextIsolation: true,
        nodeIntegration: false,
        sandbox: true,
        backgroundThrottling: false,
        spellcheck: false,
      },
    };
    if (typeof state.x === 'number' && typeof state.y === 'number') {
      windowOptions.x = state.x;
      windowOptions.y = state.y;
    }

    mainWindow = new BrowserWindow(windowOptions);

    let shown = false;
    const showWindow = () => {
      if (shown || !mainWindow || mainWindow.isDestroyed()) return;
      shown = true;
      if (state.isMaximized) {
        mainWindow.maximize();
      }
      mainWindow.show();
    };

    mainWindow.once('ready-to-show', showWindow);
    setTimeout(showWindow, 3000);

    mainWindow.on('resize', schedulePersist);
    mainWindow.on('move', schedulePersist);
    mainWindow.on('maximize', schedulePersist);
    mainWindow.on('unmaximize', schedulePersist);
    mainWindow.on('close', () => {
      if (saveTimer) {
        clearTimeout(saveTimer);
        saveTimer = null;
      }
      persistNow();
    });
    mainWindow.on('closed', () => {
      mainWindow = null;
    });

    mainWindow.on('page-title-updated', (event, title) => {
      const trimmed = (title || '').trim();
      if (!trimmed || /^oopz$/i.test(trimmed)) {
        event.preventDefault();
        mainWindow.setTitle('OOPZ');
      }
    });

    mainWindow.webContents.setWindowOpenHandler(({ url }) => {
      if (isOopzOrigin(url)) {
        return { action: 'allow' };
      }
      try {
        const parsed = new URL(url);
        if (parsed.protocol === 'https:' || parsed.protocol === 'http:' || parsed.protocol === 'mailto:') {
          shell.openExternal(url);
        }
      } catch {
        // Ignore malformed external URLs
      }
      return { action: 'deny' };
    });

    const initialUrl = extractLaunchUrl(process.argv) || OOPZ_URL;
    mainWindow.loadURL(initialUrl, { userAgent: cleanUA });

    if (process.env.OOPZ_DEBUG === '1') {
      mainWindow.webContents.once('did-finish-load', async () => {
        try {
          console.log('[oopz-debug] post-load gpuFeatureStatus:', JSON.stringify(app.getGPUFeatureStatus()));
          const gpuInfo = await app.getGPUInfo('complete');
          console.log('[oopz-debug] post-load gpuInfo:', JSON.stringify({
            gpuDevice: gpuInfo.gpuDevice,
            glRenderer: gpuInfo.auxAttributes && gpuInfo.auxAttributes.glRenderer,
            glVendor: gpuInfo.auxAttributes && gpuInfo.auxAttributes.glVendor,
            glVersion: gpuInfo.auxAttributes && gpuInfo.auxAttributes.glVersion,
            glImplementationParts: gpuInfo.auxAttributes && gpuInfo.auxAttributes.glImplementationParts,
            hardwareSupportsVulkan: gpuInfo.auxAttributes && gpuInfo.auxAttributes.hardwareSupportsVulkan,
          }));
          const webglInfo = await mainWindow.webContents.executeJavaScript(`(() => {
            try {
              const c = document.createElement('canvas');
              const gl = c.getContext('webgl2') || c.getContext('webgl');
              if (!gl) return { ok: false };
              const ext = gl.getExtension('WEBGL_debug_renderer_info');
              return {
                ok: true,
                vendor: gl.getParameter(gl.VENDOR),
                renderer: gl.getParameter(gl.RENDERER),
                unmaskedVendor: ext ? gl.getParameter(ext.UNMASKED_VENDOR_WEBGL) : null,
                unmaskedRenderer: ext ? gl.getParameter(ext.UNMASKED_RENDERER_WEBGL) : null,
                userAgent: navigator.userAgent,
                title: document.title,
                url: location.href,
              };
            } catch (e) {
              return { ok: false, error: String(e) };
            }
          })()`);
          console.log('[oopz-debug] webglInfo:', JSON.stringify(webglInfo));
        } catch (err) {
          console.log('[oopz-debug] post-load error:', String(err));
        }
      });
    }
  }

  app.whenReady().then(async () => {
    session.defaultSession.setUserAgent(cleanUA);

    session.defaultSession.setPermissionRequestHandler((webContents, permission, callback, details) => {
      const origin = (details && details.requestingUrl) || (webContents && webContents.getURL()) || '';
      callback(isOopzOrigin(origin) && ALLOWED_PERMISSIONS.has(permission));
    });

    session.defaultSession.setPermissionCheckHandler((webContents, permission, requestingOrigin) => {
      const origin = requestingOrigin || (webContents && webContents.getURL()) || '';
      return isOopzOrigin(origin) && ALLOWED_PERMISSIONS.has(permission);
    });

    if (process.env.OOPZ_DEBUG === '1') {
      console.log('[oopz-debug] versions:', JSON.stringify(process.versions));
      console.log('[oopz-debug] cleanUA:', cleanUA);
      console.log('[oopz-debug] gpuFeatureStatus:', JSON.stringify(app.getGPUFeatureStatus()));
      try {
        const gpuInfo = await app.getGPUInfo('basic');
        console.log('[oopz-debug] gpuInfo:', JSON.stringify(gpuInfo));
      } catch (err) {
        console.log('[oopz-debug] gpuInfo error:', String(err));
      }
    }

    createMainWindow();
  });

  app.on('window-all-closed', () => {
    app.quit();
  });
}
