var FenixWebXR = (function () {
	'use strict';

	var globalObject = /** @type {any} */ (typeof window !== 'undefined' ? window : (typeof globalThis !== 'undefined' ? globalThis : globalThis));
	var hostKey = '__fenixWebXRHost';
	var stateKey = '__fenixWebXRState';
	var scriptSrc = null;
	try {
		if (typeof document !== 'undefined' && document.currentScript) scriptSrc = /** @type {HTMLScriptElement} */ (document.currentScript).src;
	} catch (e) { }

	function getHost() {
		var host = globalObject[hostKey];
		if (!host) {
			host = {
				state: null,
				canvas: null,
				gameScriptUrl: null,
				activeModule: null,
				reloading: false,
				reloadPromise: null,
				supported: false
			};
			globalObject[hostKey] = host;
		}
		return host;
	}

	var host = getHost();
	var initialModule = (typeof Module !== 'undefined') ? Module : null;

	if (!host.state) {
		host.state = (initialModule && (initialModule.__feWebXR || initialModule.fenixWebXR)) || {};
		globalObject[stateKey] = host.state;
	}
	if (!host.activeModule) host.activeModule = initialModule;
	if (!host.canvas) {
		host.canvas = (initialModule && initialModule.canvas) || (typeof document !== 'undefined' ? document.getElementById('canvas') : null);
	}
	if (!host.gameScriptUrl) {
		host.gameScriptUrl = scriptSrc || globalObject.FENIX_GAME_SCRIPT_URL || null;
	}

	/**  @param {Module} module */
	function syncModuleState(module) {
		if (!module) return;
		// Keep legacy property names for compatibility with existing runtime glue.
		module.__feWebXR = host.state;
		module.__feWebXRShim = host.state;
		module.fenixWebXR = host.state;
	}

	syncModuleState(initialModule);

	function activeModule() {
		return host.activeModule || (typeof Module !== 'undefined' ? Module : null);
	}

	function log() {
		if (typeof console !== 'undefined' && console.log) console.log.apply(console, ['[FenixWebXR]'].concat([].slice.call(arguments)));
	}
	function warn() {
		if (typeof console !== 'undefined' && console.warn) console.warn.apply(console, ['[FenixWebXR]'].concat([].slice.call(arguments)));
	}
	function error() {
		if (typeof console !== 'undefined' && console.error) console.error.apply(console, ['[FenixWebXR]'].concat([].slice.call(arguments)));
	}

	/**
	 * @param {string} url
	 * @param {string} stamp
	 */
	function cacheBust(url, stamp) {
		return url + (url.indexOf('?') >= 0 ? '&' : '?') + '_fenix_reload=' + stamp;
	}

	/** @param {string} url */
	function inferExportName(url) {
		try {
			var base = (url || '').split('?')[0].split('#')[0];
			var slash = base.lastIndexOf('/');
			base = slash >= 0 ? base.substring(slash + 1) : base;
			base = base.replace(/\.js$/i, '');
			if (!base) return null;
			return 'create' + base.charAt(0).toUpperCase() + base.slice(1) + 'Module';
		} catch (e) {
			return null;
		}
	}

	/**
	 * @param {string | null} exportName
	 * @param {string} url
	 */
	function resolveFactory(exportName, url) {
		var g = globalObject;
		var inferred = inferExportName(url);
		var names = [];
		/** @param {string} name */
		function add(name) { if (name && names.indexOf(name) < 0) names.push(name); }
		add(exportName);
		add(inferred);
		add('createFenixModule');
		add('createSuperShotModule');
		add('Module');

		for (var i = 0; i < names.length; ++i) {
			var name = names[i];
			if (typeof g[name] === 'function') return { factory: g[name], name: name };
		}
		return { factory: null, name: exportName || inferred || 'createFenixModule' };
	}

	/** @param {string} url */
	function loadScript(url) {
		return new Promise(function (resolve, reject) {
			if (typeof document === 'undefined') { reject(new Error('No document')); return; }
			var script = document.createElement('script');
			script.src = url;
			script.async = true;
			script.onload = function () { resolve(script); };
			script.onerror = function () { reject(new Error('Fenix hot reload: failed to load script ' + url)); };
			(document.head || document.body || document.documentElement).appendChild(script);
		});
	}

	/** @param {HTMLScriptElement | null} script */
	function removeScriptTag(script) {
		try {
			if (script && script.parentNode) script.parentNode.removeChild(script);
		} catch (e) { }
	}

	function getIdentity() {
		var state = host.state || {};
		var gl = null;
		try { gl = state.gl; } catch (e) { }
		return {
			hasSession: !!state.session,
			sessionVisibility: state.session ? state.session.visibilityState : null,
			hasLayer: !!state.layer,
			framebufferWidth: state.layer ? state.layer.framebufferWidth : (state.width || 0),
			framebufferHeight: state.layer ? state.layer.framebufferHeight : (state.height || 0),
			gl: gl ? { ctor: gl.constructor && gl.constructor.name, lost: !!(gl.isContextLost && gl.isContextLost()) } : null,
			activeModule: !!host.activeModule,
			reloading: !!host.reloading
		};
	}

	/**
	 * @param {Module} module
	 * @param {string} name
	 * @param {any[]} args
	 */
	function callExport(module, name, args) {
		if (!module || typeof module[name] !== 'function') return undefined;
		return module[name].apply(module, args || []);
	}

	/** @param {Module} module */
	function pauseLoop(module) { callExport(module, '_FE_WebXR_PauseLoop'); }
	/** @param {Module} module */
	function resumeLoop(module) { callExport(module, '_FE_WebXR_ResumeLoop'); }
	/** @param {Module} module */
	function shutdownRuntime(module) { callExport(module, '_FE_WebXR_ShutdownRuntime', [0]); }
	/**
	 * @param {Module} module
	 * @param {number} width
	 * @param {number} height
	 */
	function notifySessionStart(module, width, height) { callExport(module, '_FE_WebXR_OnSessionStart', [width, height]); }
	/** @param {Module} module */
	function notifySessionEnd(module) { callExport(module, '_FE_WebXR_OnSessionEnd'); }
	/**
	 * @param {Module} module
	 * @param {boolean | number} supported
	 */
	function notifySupport(module, supported) { callExport(module, '_FE_WebXR_OnSupportResult', [supported ? 1 : 0]); }

	/** @param {Module} module */
	function freeFrameBuffer(module) {
		var state = host.state;
		if (state.framePtr && module && typeof module._free === 'function') {
			try { module._free(state.framePtr); } catch (e) { }
		}
		state.framePtr = 0;
		state.frameCapacity = 0;
		state.frameOwner = null;
	}

	/** @param {Module} module */
	function detachActiveModule(module) {
		if (!module) return;
		try { shutdownRuntime(module); } catch (e) { warn('old runtime shutdown export failed', e); }
		try { pauseLoop(module); } catch (e) { }
		freeFrameBuffer(module);
		host.activeModule = null;
	}

	/**
	 * @param {Module} module
	 * @param {boolean} legacy
	 */
	function startModule(module, legacy) {
		if (legacy) return;
		if (typeof module.callMain === 'function') {
			log('reload stage: callMain');
			module.callMain([]);
			return;
		}
		if (typeof module._main === 'function') {
			log('reload stage: _main');
			module._main();
		}
	}

	/** @param {Module} module */
	function rebindActiveSession(module) {
		var state = host.state;
		if (!state.session) return;
		try { notifySupport(module, true); } catch (e) { }
		try { pauseLoop(module); } catch (e) { }
		var width = state.layer ? state.layer.framebufferWidth : (state.width || 0);
		var height = state.layer ? state.layer.framebufferHeight : (state.height || 0);
		try {
			notifySessionStart(module, width, height);
		} catch (e) {
			error('reload session restore failed:', e);
		}
		log('reload rebound to active XR session', { width: width, height: height, sameSession: !!state.session });
	}

	/** @param {any} scriptUrlOrConfig */
	host.reloadGame = function (scriptUrlOrConfig) {
		if (host.reloadPromise) return host.reloadPromise;

		var config = scriptUrlOrConfig;
		if (typeof config === 'string') config = { js: config };
		config = config || {};

		var url = config.js || config.script || host.gameScriptUrl;
		var exportName = config.exportName || config.factoryName || null;
		if (url) host.gameScriptUrl = url;
		if (!url) return Promise.reject(new Error('Fenix hot reload: game script URL is unknown'));

		host.reloading = true;
		var stamp = Date.now();
		var oldModule = host.activeModule;
		log('reload start', { url: url, exportName: exportName, hadModule: !!oldModule, identity: getIdentity() });

		host.reloadPromise = new Promise(function (resolve, reject) {
			log('reload stage: download');
			loadScript(cacheBust(url, stamp)).then(function (scriptTag) {
				var factoryInfo = resolveFactory(exportName, url);
				log('reload stage: factory lookup', { requested: exportName, inferred: inferExportName(url), resolved: factoryInfo.name, found: !!factoryInfo.factory });

				var canvas = host.canvas || (typeof document !== 'undefined' ? document.getElementById('canvas') : null);
				var moduleConfig = {
					print: function () { if (typeof console !== 'undefined' && console.log) console.log.apply(console, arguments); },
					printErr: function () { if (typeof console !== 'undefined' && console.error) console.error.apply(console, arguments); },
					canvas: canvas,
					noInitialRun: true,
					webglContextAttributes: { xrCompatible: true, alpha: true, depth: true, stencil: true, antialias: false, premultipliedAlpha: true, preserveDrawingBuffer: false },
					/** @param {string} text */
					setStatus: function (text) { if (text) log(String(text)); },
					monitorRunDependencies: function () { },
					/** @param {string} path */
					locateFile: function (path) {
						var base = url.substring(0, url.lastIndexOf('/') + 1) + path;
						return cacheBust(base, stamp);
					}
				};
				if (host.state.gl) moduleConfig.preinitializedWebGLContext = host.state.gl;
				if (typeof window !== 'undefined') window.Module = moduleConfig;

				if (typeof factoryInfo.factory === 'function') {
					log('reload stage: instantiate modular factory');
					return Promise.resolve(factoryInfo.factory(moduleConfig)).then(function (instance) {
						return { newModule: instance || moduleConfig, scriptTag: scriptTag, legacy: false };
					});
				}

				// Legacy/non-modular glue: script load may have created a global Module.
				if (typeof window !== 'undefined' && window.Module && typeof window.Module === 'object' && typeof window.Module._FE_WebXR_OnFrame === 'function') {
					warn('reload: no modular factory found; using legacy global Module. Hot reload requires MODULARIZE=1 build.');
					return { newModule: window.Module, scriptTag: scriptTag, legacy: true };
				}

				removeScriptTag(scriptTag);
				throw new Error('Fenix hot reload: no modular factory found and no legacy Module exports. Build with -sMODULARIZE=1 -sEXPORT_NAME=createFenixModule -sINVOKE_RUN=0');
			}).then(function (staged) {
				log('reload stage: shutdown old runtime');
				detachActiveModule(oldModule);
				return staged;
			}).then(function (staged) {
				log('reload stage: activate');
				var newModule = staged.newModule;
				host.activeModule = newModule;
				syncModuleState(newModule);
				if (typeof window !== 'undefined') window.Module = newModule;
				if (!host.state.gl) host.state.gl = newModule.ctx || newModule.preinitializedWebGLContext || host.state.gl;
				if (!host.canvas) host.canvas = newModule.canvas || host.canvas;

				startModule(newModule, staged.legacy);
				rebindActiveSession(newModule);

				host.reloading = false;
				host.reloadPromise = null;
				removeScriptTag(staged.scriptTag);
				log('reload complete', getIdentity());
				resolve(newModule);
			}).catch(function (err) {
				host.reloading = false;
				host.reloadPromise = null;
				error('reload failed:', err);
				if (!host.activeModule && oldModule) {
					warn('reload failed before activation; old module reference lost (cannot safely rollback non-modular state).');
				}
				reject(err);
			});
		});

		return host.reloadPromise;
	};

	host.restartGame = function () {
		return host.reloadGame(host.gameScriptUrl);
	};

	host.stopGame = function () {
		var module = host.activeModule;
		log('stopGame', { hadModule: !!module, hasSession: !!(host.state && host.state.session) });
		detachActiveModule(module);
		host.reloading = false;
		return Promise.resolve(true);
	};

	host.getGameRuntime = function () { return host.activeModule; };
	host.isGameReloading = function () { return !!host.reloading; };
	host.getIdentity = getIdentity;

	function publishGlobals() {
		if (typeof window === 'undefined') return;
		window.__fenixWebXRHost = host;
		window.__fenixWebXRState = host.state;
		window.fenixWebXRHost = host;
		window.fenixWebXRState = host.state;

		/** @param {any} scriptUrl */
		window.reloadGame = function (scriptUrl) { return host.reloadGame(scriptUrl); };
		window.restartGame = function () { return host.restartGame(); };
		window.stopGame = function () { return host.stopGame(); };
		window.getGameRuntime = function () { return host.getGameRuntime(); };
		window.isGameReloading = function () { return host.isGameReloading(); };
		window.getXRSessionIdentity = function () { return host.getIdentity(); };

		window.FenixHost = window.FenixHost || {};
		window.FenixHost.reloadGame = window.reloadGame;
		window.FenixHost.restartGame = window.restartGame;
		window.FenixHost.stopGame = window.stopGame;
		window.FenixHost.getGameRuntime = window.getGameRuntime;
		window.FenixHost.isGameReloading = window.isGameReloading;
		window.FenixHost.getIdentity = window.getXRSessionIdentity;

		window.FenixWebXR = window.FenixWebXR || {};
		window.FenixWebXR.host = host;
		window.FenixWebXR.activeModule = activeModule;
		window.FenixWebXR.syncModuleState = syncModuleState;
		window.FenixWebXR.log = log;
		window.FenixWebXR.warn = warn;
		window.FenixWebXR.error = error;
		window.FenixWebXR.reloadGame = window.reloadGame;
		window.FenixWebXR.restartGame = window.restartGame;
		window.FenixWebXR.stopGame = window.stopGame;
		window.FenixWebXR.getGameRuntime = window.getGameRuntime;
		window.FenixWebXR.isGameReloading = window.isGameReloading;
		window.FenixWebXR.getIdentity = window.getXRSessionIdentity;
	}

	publishGlobals();

	return {
		host: host,
		activeModule: activeModule,
		syncModuleState: syncModuleState,
		log: log,
		warn: warn,
		error: error
	};
})();
/** @param {any} source */
function fenixWebXRDescribeInputSource(source) {
	var gamepad = source && source.gamepad;
	if (!gamepad) return null;
	var buttons = [];
	for (var i = 0; i < (gamepad.buttons ? gamepad.buttons.length : 0); ++i) {
		var button = gamepad.buttons[i];
		buttons.push({
			i: i,
			pressed: !!button.pressed,
			touched: !!button.touched,
			value: +(+button.value || 0).toFixed(3)
		});
	}
	var axes = [];
	for (var j = 0; j < (gamepad.axes ? gamepad.axes.length : 0); ++j) {
		axes.push(+((+gamepad.axes[j] || 0).toFixed(3)));
	}
	return {
		hand: source.handedness,
		mapping: gamepad.mapping || '',
		id: gamepad.id || '',
		connected: !!gamepad.connected,
		buttons: buttons,
		axes: axes
	};
}

/**
 * @param {any} state
 * @param {any} session
 * @param {any} left
 * @param {any} right
 */
function fenixWebXRLogInputDebug(state, session, left, right) {
	var now = (typeof performance !== 'undefined' && performance.now) ? performance.now() : Date.now();
	var sources = [left, right];
	var sawGamepad = false;

	for (var i = 0; i < sources.length; ++i) {
		var source = sources[i];
		if (!source || !source.gamepad) continue;
		sawGamepad = true;

		var gamepad = source.gamepad;
		var signatureParts = [source.handedness, gamepad.mapping || '', gamepad.connected ? 1 : 0, gamepad.buttons ? gamepad.buttons.length : 0, gamepad.axes ? gamepad.axes.length : 0];
		for (var b = 0; b < (gamepad.buttons ? gamepad.buttons.length : 0); ++b) {
			var button = gamepad.buttons[b];
			signatureParts.push(b, button.pressed ? 1 : 0, button.touched ? 1 : 0, Math.round((+button.value || 0) * 100));
		}
		for (var a = 0; a < (gamepad.axes ? gamepad.axes.length : 0); ++a) {
			signatureParts.push(Math.round((+gamepad.axes[a] || 0) * 100));
		}

		var signature = signatureParts.join(',');
		var signatureKey = source.handedness === 'left' ? 'leftDebugSignature' : 'rightDebugSignature';
		var lastLogKey = source.handedness === 'left' ? 'leftDebugAt' : 'rightDebugAt';
		var changed = state[signatureKey] !== signature;
		var due = !state[lastLogKey] || (now - state[lastLogKey]) > 2000;
		if (!changed && !due) continue;

		state[signatureKey] = signature;
		state[lastLogKey] = now;
		FenixWebXR.log('Input debug (' + source.handedness + '):', fenixWebXRDescribeInputSource(source));

		if (changed) {
			var known = { 0: 'trigger', 1: 'squeeze', 2: 'touchpad/unused', 3: 'thumbstick', 4: 'X/A', 5: 'Y/B' };
			for (var k = 0; k < (gamepad.buttons ? gamepad.buttons.length : 0); ++k) {
				var unknownButton = gamepad.buttons[k];
				if ((unknownButton.pressed || unknownButton.touched || (+unknownButton.value || 0) > 0.15) && !Object.prototype.hasOwnProperty.call(known, String(k))) {
					FenixWebXR.warn('Unmapped button active (' + source.handedness + '): index=' + k, {
						pressed: !!unknownButton.pressed,
						touched: !!unknownButton.touched,
						value: +(+unknownButton.value || 0)
					});
				}
			}
		}
	}

	if (sawGamepad || (state.lastNoGamepadLogAt && (now - state.lastNoGamepadLogAt) <= 2000)) return;
	state.lastNoGamepadLogAt = now;

	var sourceSummary = [];
	for (var s = 0; s < session.inputSources.length; ++s) {
		var inputSource = session.inputSources[s];
		sourceSummary.push({
			handedness: inputSource.handedness,
			targetRayMode: inputSource.targetRayMode,
			hasGamepad: !!inputSource.gamepad,
			profiles: inputSource.profiles ? Array.prototype.slice.call(inputSource.profiles) : []
		});
	}

	FenixWebXR.warn('Input debug: no gamepad on left/right sources', {
		inputSourceCount: session.inputSources.length,
		sources: sourceSummary,
		leftFound: !!left,
		rightFound: !!right,
		leftSqueezeEvent: !!state.leftSqueeze,
		rightSqueezeEvent: !!state.rightSqueeze,
		leftSelectEvent: !!state.leftSelect,
		rightSelectEvent: !!state.rightSelect
	});
}
/**
 * @param {string} name
 * @param {any} detail
 */
function fenixWebXRDispatch(name, detail) {
	if (typeof window === 'undefined' || typeof window.dispatchEvent !== 'function') return;
	try {
		window.dispatchEvent(new CustomEvent(name, { detail: detail }));
	} catch (e) { }
}

/**
 * @param {any} state
 * @param {Module} module
 */
function fenixWebXRSelectGL(state, module) {
	var canvas = (module && module.canvas) || (typeof document !== 'undefined' ? document.getElementById('canvas') : null);
	var candidates = [];

	/**
	 * @param {string} name
	 * @param {any} value
	 */
	function add(name, value) {
		if (!value) return;
		for (var i = 0; i < candidates.length; ++i) {
			if (candidates[i].value === value) return;
		}
		candidates.push({ name: name, value: value });
	}

	add('state.gl', state.gl);
	add('Module.ctx', module ? module.ctx : null);
	add('Module.preinitializedWebGLContext', module ? module.preinitializedWebGLContext : null);
	if (typeof GL !== 'undefined' && GL.currentContext && GL.currentContext.GLctx) add('GL.currentContext.GLctx', GL.currentContext.GLctx);
	if (canvas) {
		add('canvas.getContext(webgl2)', canvas.getContext('webgl2'));
		add('canvas.getContext(webgl)', canvas.getContext('webgl'));
	}

	var selected = null;
	for (var i = 0; i < candidates.length; ++i) {
		var candidate = candidates[i];
		var hasMakeXRCompatible = !!(candidate.value && typeof candidate.value.makeXRCompatible === 'function');
		FenixWebXR.log('RequestSession: GL candidate', {
			name: candidate.name,
			hasMakeXRCompatible: hasMakeXRCompatible,
			ctor: candidate.value && candidate.value.constructor ? candidate.value.constructor.name : undefined
		});
		if (!selected) selected = candidate;
		if (hasMakeXRCompatible) { selected = candidate; break; }
	}

	return { canvas: canvas, gl: selected ? selected.value : null, source: selected ? selected.name : null, count: candidates.length };
}

mergeInto(LibraryManager.library, {
	FE_WebXR_Js_CheckSupport: function () {
		var module = FenixWebXR.activeModule();
		var state = FenixWebXR.host.state;
		FenixWebXR.syncModuleState(module);

		FenixWebXR.log('CheckSupport: start', {
			hasNavigator: typeof navigator !== 'undefined',
			hasXR: typeof navigator !== 'undefined' && !!navigator.xr,
			isSecureContext: typeof window !== 'undefined' ? window.isSecureContext : undefined,
			origin: typeof location !== 'undefined' ? location.origin : undefined,
			protocol: typeof location !== 'undefined' ? location.protocol : undefined,
			userAgent: typeof navigator !== 'undefined' ? navigator.userAgent : undefined
		});

		if (typeof navigator === 'undefined' || !navigator.xr) {
			FenixWebXR.warn('CheckSupport: navigator.xr unavailable');
			if (module && typeof module._FE_WebXR_OnSupportResult === 'function') module._FE_WebXR_OnSupportResult(0);
			return;
		}

		navigator.xr.isSessionSupported('immersive-vr').then(function (supported) {
			FenixWebXR.log('CheckSupport: immersive-vr supported =', supported);
			if (module && typeof module._FE_WebXR_OnSupportResult === 'function') module._FE_WebXR_OnSupportResult(supported ? 1 : 0);
		}).catch(function (err) {
			FenixWebXR.warn('CheckSupport: isSessionSupported failed', err);
			if (module && typeof module._FE_WebXR_OnSupportResult === 'function') module._FE_WebXR_OnSupportResult(0);
		});
	},

	FE_WebXR_Js_RequestSession: function () {
		var module = FenixWebXR.activeModule();
		var state = FenixWebXR.host.state;
		FenixWebXR.syncModuleState(module);

		/**
		 * @param {any} detail
		 * @param {any} err
		 */
		function fail(detail, err) {
			state.requesting = false;
			FenixWebXR.error('RequestSession failed:', detail, err || '');
			if (err && err.name) FenixWebXR.error('Error name:', err.name, 'message:', err.message, 'stack:', err.stack);
			fenixWebXRDispatch('fenix-webxr-error', detail);
			var callbackModule = FenixWebXR.activeModule();
			if (callbackModule && typeof callbackModule._FE_WebXR_OnSessionEnd === 'function') callbackModule._FE_WebXR_OnSessionEnd();
		}

		FenixWebXR.log('RequestSession: start', {
			hasNavigator: typeof navigator !== 'undefined',
			hasXR: typeof navigator !== 'undefined' && !!navigator.xr,
			isSecureContext: typeof window !== 'undefined' ? window.isSecureContext : undefined,
			origin: typeof location !== 'undefined' ? location.origin : undefined,
			protocol: typeof location !== 'undefined' ? location.protocol : undefined,
			visibilityState: typeof document !== 'undefined' ? document.visibilityState : undefined,
			hasFocus: typeof document !== 'undefined' && document.hasFocus ? document.hasFocus() : undefined,
			hasModule: !!module
		});

		if (typeof navigator === 'undefined') { fail('WebXR unavailable: navigator is undefined (non-browser context).'); return; }
		var xr = navigator.xr;
		if (!xr) {
			var reason = 'navigator.xr is missing';
			if (typeof window !== 'undefined' && window.isSecureContext === false) reason += '; page is not a secure context';
			if (typeof location !== 'undefined') reason += '; origin=' + location.origin;
			fail('WebXR unavailable: ' + reason + '.');
			return;
		}

		if (state.session || state.requesting) {
			FenixWebXR.warn('RequestSession: already active/starting', { hasSession: !!state.session, requesting: !!state.requesting });
			fenixWebXRDispatch('fenix-webxr-error', 'A VR session is already active or starting.');
			return;
		}

		var selection = fenixWebXRSelectGL(state, module);
		FenixWebXR.log('RequestSession: context selected', {
			hasCanvas: !!selection.canvas,
			canvasId: selection.canvas && selection.canvas.id,
			candidateCount: selection.count,
			selected: selection.source,
			glFound: !!selection.gl,
			hasMakeXRCompatible: !!(selection.gl && selection.gl.makeXRCompatible),
			glConstructor: selection.gl && selection.gl.constructor ? selection.gl.constructor.name : undefined
		});

		if (!selection.gl) { fail('WebXR unavailable: no WebGL context found (checked Module.ctx/preinitializedWebGLContext/GL.currentContext/canvas).'); return; }
		if (typeof selection.gl.makeXRCompatible !== 'function') { fail('WebXR unavailable: selected WebGL context does not expose makeXRCompatible().'); return; }

		state.gl = selection.gl;
		if (!FenixWebXR.host.canvas) FenixWebXR.host.canvas = selection.canvas;
		state.prevButtons = 0;
		state.prevGrip = 0;
		state.requesting = true;

		var sessionInit = { optionalFeatures: ['local-floor', 'bounded-floor', 'hand-tracking'] };
		FenixWebXR.log('RequestSession: calling xr.requestSession(immersive-vr)', sessionInit);

		xr.requestSession('immersive-vr', sessionInit).then(function (session) {
			FenixWebXR.log('RequestSession: session created', {
				hasSession: !!session,
				visibilityState: session ? session.visibilityState : undefined,
				inputSources: session && session.inputSources ? session.inputSources.length : undefined
			});
			state.session = session;
			FenixWebXR.log('RequestSession: calling gl.makeXRCompatible()');
			return Promise.resolve(state.gl.makeXRCompatible()).then(function () {
				FenixWebXR.log('RequestSession: makeXRCompatible resolved');
				return session;
			});
		}).then(function (session) {
			FenixWebXR.log('RequestSession: creating XRWebGLLayer');
			var layer = new window.XRWebGLLayer(session, state.gl, { alpha: true, depth: true, stencil: false });
			session.updateRenderState({ baseLayer: layer });
			state.layer = layer;
			state.leftSqueeze = false;
			state.rightSqueeze = false;
			state.leftSelect = false;
			state.rightSelect = false;
			state.unknownSqueeze = false;
			state.unknownSelect = false;

			/**
			 * @param {any} source
			 * @param {string} prop
			 * @param {any} value
			 */
			function setSourceFlag(source, prop, value) {
				if (!source) return;
				var hand = source.handedness;
				if (hand === 'left') state['left' + prop] = !!value;
				else if (hand === 'right') state['right' + prop] = !!value;
				else {
					state['unknown' + prop] = !!value;
					state['unknown' + prop + 'Source'] = source;
				}
			}

			session.addEventListener('end', function () {
				FenixWebXR.log('Session event: end');
				state.session = null;
				state.requesting = false;
				state.layer = null;
				state.refSpace = null;
				state.leftSource = null;
				state.rightSource = null;
				state.leftSqueeze = false;
				state.rightSqueeze = false;
				state.leftSelect = false;
				state.rightSelect = false;
				state.unknownSqueeze = false;
				state.unknownSelect = false;
				if (state.gl) state.gl.bindFramebuffer(state.gl.FRAMEBUFFER, null);
				var callbackModule = FenixWebXR.activeModule();
				if (callbackModule && typeof callbackModule._FE_WebXR_OnSessionEnd === 'function') callbackModule._FE_WebXR_OnSessionEnd();
				if (callbackModule && typeof callbackModule._FE_WebXR_ResumeLoop === 'function') callbackModule._FE_WebXR_ResumeLoop();
				fenixWebXRDispatch('fenix-webxr-session-end');
			});

			session.addEventListener('inputsourceschange', function (event) {
				FenixWebXR.log('Session event: inputsourceschange', { added: event.added ? event.added.length : 0, removed: event.removed ? event.removed.length : 0 });
			});
			session.addEventListener('visibilitychange', function () {
				FenixWebXR.log('Session event: visibilitychange', { visibilityState: session.visibilityState });
			});
			session.addEventListener('squeezestart', function (event) {
				FenixWebXR.log('Session event: squeezestart', { handedness: event.inputSource && event.inputSource.handedness, targetRayMode: event.inputSource && event.inputSource.targetRayMode });
				setSourceFlag(event.inputSource, 'Squeeze', true);
			});
			session.addEventListener('squeezeend', function (event) {
				FenixWebXR.log('Session event: squeezeend', { handedness: event.inputSource && event.inputSource.handedness });
				setSourceFlag(event.inputSource, 'Squeeze', false);
			});
			session.addEventListener('selectstart', function (event) {
				FenixWebXR.log('Session event: selectstart', { handedness: event.inputSource && event.inputSource.handedness, targetRayMode: event.inputSource && event.inputSource.targetRayMode });
				setSourceFlag(event.inputSource, 'Select', true);
			});
			session.addEventListener('selectend', function (event) {
				FenixWebXR.log('Session event: selectend', { handedness: event.inputSource && event.inputSource.handedness });
				setSourceFlag(event.inputSource, 'Select', false);
			});

			FenixWebXR.log('RequestSession: requesting reference space local-floor');
			return session.requestReferenceSpace('local-floor').catch(function (refError) {
				FenixWebXR.warn('RequestSession: local-floor failed, falling back to local', refError);
				return session.requestReferenceSpace('local');
			}).then(function (refSpace) {
				state.refSpace = refSpace;
				FenixWebXR.log('RequestSession: reference space acquired');

				/**
				 * @param {number} time
				 * @param {any} frame
				 */
				state.onFrame = function (time, frame) {
					if (!state.session) return;
					state.session.requestAnimationFrame(state.onFrame);

					var active = FenixWebXR.activeModule();
					if (!active) return;

					var pose = frame.getViewerPose(refSpace);
					if (!pose || !state.layer) return;

					var views = pose.views;
					var needed = 106;
					if (!state.framePtr || state.frameCapacity < needed || state.frameOwner !== active) {
						if (state.framePtr && state.frameOwner && typeof state.frameOwner._free === 'function') {
							try { state.frameOwner._free(state.framePtr); } catch (e) { }
						}
						state.framePtr = typeof active._malloc === 'function' ? active._malloc(needed * 4) : 0;
						state.frameCapacity = state.framePtr ? needed : 0;
						state.frameOwner = active;
					}
					if (!state.framePtr) return;

					var data = new Float32Array(needed);
					data[0] = views.length;
					data[1] = state.layer.framebufferWidth;
					data[2] = state.layer.framebufferHeight;

					data[3] = pose.transform.position.x;
					data[4] = pose.transform.position.y;
					data[5] = pose.transform.position.z;
					data[6] = pose.transform.orientation.x;
					data[7] = pose.transform.orientation.y;
					data[8] = pose.transform.orientation.z;
					data[9] = pose.transform.orientation.w;

					/**
					 * @param {number} base
					 * @param {any} view
					 */
					function writeView(base, view) {
						var transform = view.transform;
						var projection = view.projectionMatrix;
						data[base] = transform.position.x;
						data[base + 1] = transform.position.y;
						data[base + 2] = transform.position.z;
						data[base + 3] = transform.orientation.x;
						data[base + 4] = transform.orientation.y;
						data[base + 5] = transform.orientation.z;
						data[base + 6] = transform.orientation.w;
						for (var i = 0; i < 16; ++i) data[base + 7 + i] = projection[i];
					}

					writeView(10, views[0]);
					if (views.length > 1) writeView(33, views[1]);

					state.leftSource = null;
					state.rightSource = null;
					var left = null;
					var right = null;
					for (var sourceIndex = 0; sourceIndex < session.inputSources.length; ++sourceIndex) {
						var source = session.inputSources[sourceIndex];
						if (source.handedness === 'left') left = source;
						if (source.handedness === 'right') right = source;
					}
					state.leftSource = left;
					state.rightSource = right;

					/**
					 * @param {number} base
					 * @param {any} xrPose
					 */
					function writePose(base, xrPose) {
						if (!xrPose) return;
						data[base] = xrPose.transform.position.x;
						data[base + 1] = xrPose.transform.position.y;
						data[base + 2] = xrPose.transform.position.z;
						data[base + 3] = xrPose.transform.orientation.x;
						data[base + 4] = xrPose.transform.orientation.y;
						data[base + 5] = xrPose.transform.orientation.z;
						data[base + 6] = xrPose.transform.orientation.w;
					}

					var leftGrip = left && left.gripSpace ? frame.getPose(left.gripSpace, refSpace) : null;
					var leftAim = left ? frame.getPose(left.targetRaySpace, refSpace) : null;
					var rightGrip = right && right.gripSpace ? frame.getPose(right.gripSpace, refSpace) : null;
					var rightAim = right ? frame.getPose(right.targetRaySpace, refSpace) : null;

					writePose(56, leftGrip); data[63] = leftGrip ? 1 : 0;
					writePose(64, leftAim); data[71] = leftAim ? 1 : 0;
					writePose(72, rightGrip); data[79] = rightGrip ? 1 : 0;
					writePose(80, rightAim); data[87] = rightAim ? 1 : 0;

					/** @param {any} source */
					function axesFor(source) {
						var axes = source && source.gamepad ? source.gamepad.axes : null;
						if (!axes || axes.length < 2) return [0, 0];
						var x = axes.length >= 4 ? axes[2] : axes[0];
						var y = axes.length >= 4 ? axes[3] : axes[1];
						return [x || 0, y || 0];
					}
					var leftMove = axesFor(left);
					var rightMove = axesFor(right);
					data[88] = leftMove[0]; data[89] = leftMove[1];
					data[90] = rightMove[0]; data[91] = rightMove[1];

					/**
					 * @param {any} source
					 * @param {number} index
					 */
					function isPressed(source, index) {
						var button = source && source.gamepad && source.gamepad.buttons ? source.gamepad.buttons[index] : null;
						// Capacitive "touched" only means a finger is resting on the button;
						// only report a press on an actual physical press (or strong analog press).
						return button ? (!!button.pressed || (+button.value || 0) > 0.5) : false;
					}
					/**
					 * @param {any} source
					 * @param {number} index
					 */
					function valueFor(source, index) {
						var button = source && source.gamepad && source.gamepad.buttons ? source.gamepad.buttons[index] : null;
						return button ? (+button.value || 0) : 0;
					}

					fenixWebXRLogInputDebug(state, session, left, right);

					var held = 0;
					if (isPressed(left, 4)) held |= 1 << 0;
					if (isPressed(left, 5)) held |= 1 << 1;
					if (isPressed(right, 4)) held |= 1 << 2;
					if (isPressed(right, 5)) held |= 1 << 3;
					if (isPressed(left, 0) || state.leftSelect) held |= 1 << 4;
					if (isPressed(right, 0) || state.rightSelect) held |= 1 << 5;

					var grip = 0;
					if (isPressed(left, 1) || state.leftSqueeze) grip |= 1;
					if (isPressed(right, 1) || state.rightSqueeze) grip |= 2;

					/** @param {any} source */
					function findGripFallback(source) {
						if (!source || !source.gamepad || !source.gamepad.buttons) return -1;
						for (var i = 0; i < source.gamepad.buttons.length; ++i) {
							if (i === 0 || i === 1 || i === 3 || i === 4 || i === 5) continue;
							if (isPressed(source, i)) return i;
						}
						return -1;
					}

					var gripFallbackLeft = (!(grip & 1)) ? findGripFallback(left) : -1;
					var gripFallbackRight = (!(grip & 2)) ? findGripFallback(right) : -1;
					if (gripFallbackLeft >= 0) { grip |= 1; if (state.lastGripFallbackLeft !== gripFallbackLeft) { state.lastGripFallbackLeft = gripFallbackLeft; FenixWebXR.warn('Grip fallback used (left): button index=' + gripFallbackLeft, { value: valueFor(left, gripFallbackLeft) }); } } else { state.lastGripFallbackLeft = -1; }
					if (gripFallbackRight >= 0) { grip |= 2; if (state.lastGripFallbackRight !== gripFallbackRight) { state.lastGripFallbackRight = gripFallbackRight; FenixWebXR.warn('Grip fallback used (right): button index=' + gripFallbackRight, { value: valueFor(right, gripFallbackRight) }); } } else { state.lastGripFallbackRight = -1; }

					var leftGripValue = valueFor(left, 1);
					var rightGripValue = valueFor(right, 1);
					if (gripFallbackLeft >= 0) leftGripValue = Math.max(leftGripValue, valueFor(left, gripFallbackLeft));
					if (gripFallbackRight >= 0) rightGripValue = Math.max(rightGripValue, valueFor(right, gripFallbackRight));
					if (leftGripValue <= 0 && (state.leftSqueeze || (grip & 1))) leftGripValue = 1;
					if (rightGripValue <= 0 && (state.rightSqueeze || (grip & 2))) rightGripValue = 1;

					data[92] = held;
					data[93] = held & ~state.prevButtons;
					data[94] = grip;
					data[95] = grip & ~state.prevGrip;
					state.prevButtons = held;
					state.prevGrip = grip;
					data[104] = Math.max(0, Math.min(1, leftGripValue));
					data[105] = Math.max(0, Math.min(1, rightGripValue));

					var vp0 = state.layer.getViewport(views[0]);
					var vp1 = views.length > 1 ? state.layer.getViewport(views[1]) : vp0;
					data[96] = vp0.x; data[97] = vp0.y; data[98] = vp0.width; data[99] = vp0.height;
					data[100] = vp1.x; data[101] = vp1.y; data[102] = vp1.width; data[103] = vp1.height;

					var heap = active.HEAPF32;
					if (!heap) return;
					heap.set(data, state.framePtr >> 2);
					state.gl.bindFramebuffer(state.gl.FRAMEBUFFER, state.layer.framebuffer);
					if (typeof active._FE_WebXR_OnFrame === 'function') active._FE_WebXR_OnFrame(state.framePtr, needed);
				};

				if (module && typeof module._FE_WebXR_PauseLoop === 'function') module._FE_WebXR_PauseLoop();
				var callbackModule = FenixWebXR.activeModule();
				if (callbackModule && typeof callbackModule._FE_WebXR_OnSessionStart === 'function') {
					callbackModule._FE_WebXR_OnSessionStart(state.layer.framebufferWidth, state.layer.framebufferHeight);
				}
				state.requesting = false;
				fenixWebXRDispatch('fenix-webxr-session-start');
				FenixWebXR.log('RequestSession: VR session started; requesting first XR animation frame', {
					framebufferWidth: state.layer.framebufferWidth,
					framebufferHeight: state.layer.framebufferHeight
				});
				session.requestAnimationFrame(state.onFrame);
			});
		}).catch(function (err) {
			state.requesting = false;
			state.session = null;
			FenixWebXR.error('WebXR session failed:', err);
			fenixWebXRDispatch('fenix-webxr-error', err && err.message ? err.message : String(err));
			var callbackModule = FenixWebXR.activeModule();
			if (callbackModule && typeof callbackModule._FE_WebXR_OnSessionEnd === 'function') callbackModule._FE_WebXR_OnSessionEnd();
		});
	},

	FE_WebXR_Js_ExitSession: function () {
		var state = FenixWebXR.host.state;
		if (state.session) state.session.end();
	},

	/**
	 * @param {number} hand
	 * @param {number} amplitude
	 * @param {number} durationMs
	 */
	FE_WebXR_Js_SetHaptic: function (hand, amplitude, durationMs) {
		// Self-contained: Emscripten extracts this function body, so it must not
		// reference the IIFE-scoped FenixWebXR variable (which is undefined there).
		var m = (typeof Module !== 'undefined') ? Module : this;
		var state = (m && (m.__feWebXR || m.fenixWebXR)) || {};
		var shimState = m && (m.__feWebXRShim || m.fenixWebXRShim);
		if (shimState && (shimState.session || shimState.leftSource || shimState.rightSource)) {
			state = shimState;
		}

		var handName = hand === 0 ? 'left' : 'right';
		var source = hand === 0 ? state.leftSource : state.rightSource;
		var gamepad = source && source.gamepad;
		var actuator = gamepad && gamepad.hapticActuators && gamepad.hapticActuators[0];

		if (!actuator || typeof actuator.pulse !== 'function') {
			if (typeof console !== 'undefined' && console.warn) console.warn('[FenixWebXR] No pulse() actuator', {
				hand: handName,
				hasSource: !!source,
				hasGamepad: !!gamepad
			});
			return;
		}

		var pulseAmplitude = Math.max(0, Math.min(1, +amplitude || 0));
		var pulseDurationMs = Math.max(1, durationMs | 0);
		try {
			Promise.resolve(actuator.pulse(pulseAmplitude, pulseDurationMs)).then(function (result) {
				if (typeof console !== 'undefined' && console.log) console.log('[FenixWebXR] pulse result', { hand: handName, amplitude: pulseAmplitude, durationMs: pulseDurationMs, result: result });
			}).catch(function (err) {
				if (typeof console !== 'undefined' && console.warn) console.warn('[FenixWebXR] pulse rejected', { hand: handName, error: String(err) });
			});
		} catch (err) {
			if (typeof console !== 'undefined' && console.warn) console.warn('[FenixWebXR] pulse failed', { hand: handName, error: String(err) });
		}
	}
});