mergeInto(LibraryManager.library, {
  FE_WebXR_Js_CheckSupport: function () {
    var m = typeof Module !== 'undefined' ? Module : this;
    var globalObj = (typeof globalThis !== 'undefined') ? globalThis : (typeof window !== 'undefined' ? window : this);
    function log() { if (typeof console !== 'undefined' && console.log) console.log.apply(console, ['[FenixWebXR]'].concat([].slice.call(arguments))); }
    function warn() { if (typeof console !== 'undefined' && console.warn) console.warn.apply(console, ['[FenixWebXR]'].concat([].slice.call(arguments))); }
    log('CheckSupport: start', {
      hasNavigator: typeof navigator !== 'undefined',
      hasXR: typeof navigator !== 'undefined' && !!navigator['xr'],
      isSecureContext: typeof window !== 'undefined' ? window.isSecureContext : undefined,
      origin: typeof location !== 'undefined' ? location.origin : undefined,
      host: !!(globalObj && globalObj.FenixHost)
    });
    if (typeof navigator === 'undefined' || !navigator['xr']) {
      warn('CheckSupport: navigator.xr unavailable');
      if (typeof m["_FE_WebXR_OnSupportResult"] === 'function') m["_FE_WebXR_OnSupportResult"](0);
      return;
    }
    navigator['xr']['isSessionSupported']('immersive-vr').then(function (supported) {
      log('CheckSupport: immersive-vr supported =', supported);
      if (typeof m["_FE_WebXR_OnSupportResult"] === 'function') m["_FE_WebXR_OnSupportResult"](supported ? 1 : 0);
    }).catch(function (err) {
      warn('CheckSupport: isSessionSupported failed', err);
      if (typeof m["_FE_WebXR_OnSupportResult"] === 'function') m["_FE_WebXR_OnSupportResult"](0);
    });
  },

  FE_WebXR_Js_RequestSession: function () {
    var m = typeof Module !== 'undefined' ? Module : this;
    var globalObj = (typeof globalThis !== 'undefined') ? globalThis : (typeof window !== 'undefined' ? window : this);
    var host = globalObj && globalObj.FenixHost;
    function notify(name, detail) {
      if (typeof window !== 'undefined' && typeof window.dispatchEvent === 'function') {
        try { window.dispatchEvent(new CustomEvent(name, { detail: detail })); } catch (e) {}
      }
    }
    function log() { if (typeof console !== 'undefined' && console.log) console.log.apply(console, ['[FenixWebXR]'].concat([].slice.call(arguments))); }
    function err() { if (typeof console !== 'undefined' && console.error) console.error.apply(console, ['[FenixWebXR]'].concat([].slice.call(arguments))); }

    if (host && typeof host.requestSession === 'function') {
      log('RequestSession: delegating to FenixHost (persistent XR owner)');
      host.requestSession().catch(function (e) {
        err('Host requestSession failed', e);
        notify('fenix-webxr-error', e && e.message ? e.message : String(e));
      });
      return;
    }

    // Fallback legacy path (no host). Keeps old behavior for standalone builds.
    log('RequestSession: no FenixHost found, using legacy in-module WebXR path');
    var state = m["__feWebXR"] || {};
    m["__feWebXR"] = state;
    function fail(detail, error) {
      state.requesting = false;
      err('RequestSession failed:', detail, error || '');
      notify('fenix-webxr-error', detail);
      if (typeof m["_FE_WebXR_OnSessionEnd"] === 'function') m["_FE_WebXR_OnSessionEnd"]();
    }
    if (typeof navigator === 'undefined' || !navigator['xr']) { fail('WebXR unavailable: navigator.xr missing.'); return; }
    if (state.session || state.requesting) { notify('fenix-webxr-error', 'A VR session is already active or starting.'); return; }
    var canvas = m["canvas"] || (typeof document !== 'undefined' ? document.getElementById('canvas') : null);
    var gl = state.gl || m["preinitializedWebGLContext"] || (typeof GL !== 'undefined' && GL.currentContext && GL.currentContext['GLctx']) || (canvas && (canvas.getContext('webgl2') || canvas.getContext('webgl')));
    if (!gl) { fail('WebXR unavailable: no WebGL context found.'); return; }
    if (typeof gl['makeXRCompatible'] !== 'function') { fail('WebXR unavailable: makeXRCompatible missing.'); return; }
    state.requesting = true;
    Promise.resolve(navigator['xr'].requestSession('immersive-vr', { optionalFeatures: ['local-floor', 'bounded-floor', 'hand-tracking'] })).then(function (session) {
      state.session = session;
      m["__feWebXRShim"] = { session: session, leftSource: null, rightSource: null };
      return Promise.resolve(gl['makeXRCompatible']()).then(function () { return session; });
    }).then(function (session) {
      session.addEventListener('end', function () {
        state.session = null; state.requesting = false; state.layer = null; state.refSpace = null;
        if (state.frameHandle && session.cancelAnimationFrame) { try { session.cancelAnimationFrame(state.frameHandle); } catch (e) {} }
        state.frameHandle = null; state.onFrame = null;
        if (typeof m["_FE_WebXR_OnSessionEnd"] === 'function') m["_FE_WebXR_OnSessionEnd"]();
        if (typeof m["_FE_WebXR_ResumeLoop"] === 'function') m["_FE_WebXR_ResumeLoop"]();
        notify('fenix-webxr-session-end', {});
      });
      session.addEventListener('squeezestart', function (e) { var h = e.inputSource && e.inputSource.handedness; if (h==='left') state.leftSqueeze=true; if (h==='right') state.rightSqueeze=true; });
      session.addEventListener('squeezeend', function (e) { var h = e.inputSource && e.inputSource.handedness; if (h==='left') state.leftSqueeze=false; if (h==='right') state.rightSqueeze=false; });
      session.addEventListener('selectstart', function (e) { var h = e.inputSource && e.inputSource.handedness; if (h==='left') state.leftSelect=true; if (h==='right') state.rightSelect=true; });
      session.addEventListener('selectend', function (e) { var h = e.inputSource && e.inputSource.handedness; if (h==='left') state.leftSelect=false; if (h==='right') state.rightSelect=false; });
      state.gl = gl;
      var layer = new window['XRWebGLLayer'](session, gl, { alpha: true, depth: true, stencil: false });
      session.updateRenderState({ baseLayer: layer });
      state.layer = layer;
      return session.requestReferenceSpace('local-floor').catch(function () { return session.requestReferenceSpace('local'); }).then(function (refSpace) {
        state.refSpace = refSpace;
        state.onFrame = function (time, frame) {
          if (!state.session) return;
          state.frameHandle = state.session.requestAnimationFrame(state.onFrame);
          var pose = frame.getViewerPose(refSpace);
          if (!pose || !state.layer) return;
          var views = pose.views;
          var needed = 106;
          if (!state.framePtr || state.frameCapacity < needed) {
            if (state.framePtr && typeof m["_free"] === 'function') m["_free"](state.framePtr);
            state.framePtr = typeof m["_malloc"] === 'function' ? m["_malloc"](needed * 4) : 0;
            state.frameCapacity = state.framePtr ? needed : 0;
          }
          if (!state.framePtr) return;
          var f = new Float32Array(needed);
          f[0] = views.length; f[1] = state.layer.framebufferWidth; f[2] = state.layer.framebufferHeight;
          f[3]=pose.transform.position.x; f[4]=pose.transform.position.y; f[5]=pose.transform.position.z;
          f[6]=pose.transform.orientation.x; f[7]=pose.transform.orientation.y; f[8]=pose.transform.orientation.z; f[9]=pose.transform.orientation.w;
          function writeView(base, view) { var t=view.transform,p=view.projectionMatrix; f[base]=t.position.x; f[base+1]=t.position.y; f[base+2]=t.position.z; f[base+3]=t.orientation.x; f[base+4]=t.orientation.y; f[base+5]=t.orientation.z; f[base+6]=t.orientation.w; for (var i=0;i<16;++i) f[base+7+i]=p[i]; }
          writeView(10, views[0]); if (views.length > 1) writeView(33, views[1]);
          var left=null,right=null; for (var si=0; si<session.inputSources.length; ++si) { var src=session.inputSources[si]; if (src.handedness==='left') left=src; if (src.handedness==='right') right=src; }
          state.leftSource = left; state.rightSource = right; m["__feWebXRShim"].leftSource = left; m["__feWebXRShim"].rightSource = right;
          function writePose(base, xrPose) { if (!xrPose) return; f[base]=xrPose.transform.position.x; f[base+1]=xrPose.transform.position.y; f[base+2]=xrPose.transform.position.z; f[base+3]=xrPose.transform.orientation.x; f[base+4]=xrPose.transform.orientation.y; f[base+5]=xrPose.transform.orientation.z; f[base+6]=xrPose.transform.orientation.w; }
          var leftGrip = left && left.gripSpace ? frame.getPose(left.gripSpace, refSpace) : null;
          var leftAim = left ? frame.getPose(left.targetRaySpace, refSpace) : null;
          var rightGrip = right && right.gripSpace ? frame.getPose(right.gripSpace, refSpace) : null;
          var rightAim = right ? frame.getPose(right.targetRaySpace, refSpace) : null;
          writePose(56,leftGrip); f[63]=leftGrip?1:0; writePose(64,leftAim); f[71]=leftAim?1:0; writePose(72,rightGrip); f[79]=rightGrip?1:0; writePose(80,rightAim); f[87]=rightAim?1:0;
          function axes(source){ var a = source && source.gamepad ? source.gamepad.axes : null; if(!a||a.length<2) return [0,0]; var x=a.length>=4?a[2]:a[0]; var y=a.length>=4?a[3]:a[1]; return [x||0,y||0]; }
          var lm=axes(left), rm=axes(right); f[88]=lm[0]; f[89]=lm[1]; f[90]=rm[0]; f[91]=rm[1];
          function pressed(source,index){ var b = source && source.gamepad && source.gamepad.buttons ? source.gamepad.buttons[index] : null; return b ? (b.pressed || b.touched || b.value > 0.15) : false; }
          function axisValue(source,index){ var b = source && source.gamepad && source.gamepad.buttons ? source.gamepad.buttons[index] : null; return b ? (+b.value||0) : 0; }
          var held=0; if(pressed(left,4)) held|=1; if(pressed(left,5)) held|=2; if(pressed(right,4)) held|=4; if(pressed(right,5)) held|=8; if(pressed(left,0)||state.leftSelect) held|=16; if(pressed(right,0)||state.rightSelect) held|=32;
          var grip=0; if(pressed(left,1)||state.leftSqueeze) grip|=1; if(pressed(right,1)||state.rightSqueeze) grip|=2;
          var leftGripValue = axisValue(left,1); var rightGripValue = axisValue(right,1);
          if (leftGripValue <= 0 && (state.leftSqueeze || (grip & 1))) leftGripValue = 1;
          if (rightGripValue <= 0 && (state.rightSqueeze || (grip & 2))) rightGripValue = 1;
          f[92]=held; f[93]=held & ~state.prevButtons; f[94]=grip; f[95]=grip & ~state.prevGrip; state.prevButtons=held; state.prevGrip=grip;
          f[104]=Math.max(0,Math.min(1,leftGripValue)); f[105]=Math.max(0,Math.min(1,rightGripValue));
          var vp0 = state.layer.getViewport(views[0]); var vp1 = views.length > 1 ? state.layer.getViewport(views[1]) : vp0;
          f[96]=vp0.x; f[97]=vp0.y; f[98]=vp0.width; f[99]=vp0.height; f[100]=vp1.x; f[101]=vp1.y; f[102]=vp1.width; f[103]=vp1.height;
          var heap = m['HEAPF32']; if (!heap) return;
          heap.set(f, state.framePtr >> 2);
          gl.bindFramebuffer(gl.FRAMEBUFFER, state.layer.framebuffer);
          if (typeof m["_FE_WebXR_OnFrame"] === 'function') m["_FE_WebXR_OnFrame"](state.framePtr, needed);
        };
        if (typeof m["_FE_WebXR_PauseLoop"] === 'function') m["_FE_WebXR_PauseLoop"]();
        if (typeof m["_FE_WebXR_OnSessionStart"] === 'function') m["_FE_WebXR_OnSessionStart"](state.layer.framebufferWidth, state.layer.framebufferHeight);
        state.requesting = false;
        session.requestAnimationFrame(state.onFrame);
        notify('fenix-webxr-session-start', {});
      });
    }).catch(function (error) {
      state.requesting = false; state.session = null;
      err('WebXR session failed:', error);
      notify('fenix-webxr-error', error && error.message ? error.message : String(error));
      if (typeof m["_FE_WebXR_OnSessionEnd"] === 'function') m["_FE_WebXR_OnSessionEnd"]();
    });
  },

  FE_WebXR_Js_ExitSession: function () {
    var m = typeof Module !== 'undefined' ? Module : this;
    var globalObj = (typeof globalThis !== 'undefined') ? globalThis : (typeof window !== 'undefined' ? window : this);
    var host = globalObj && globalObj.FenixHost;
    if (host && typeof host.exitSession === 'function') { host.exitSession(); return; }
    var state = m["__feWebXR"] || {};
    if (state.session) state.session['end']();
  },

  FE_WebXR_Js_SetHaptic: function (hand, amplitude, durationMs) {
    var m = typeof Module !== 'undefined' ? Module : this;
    var globalObj = (typeof globalThis !== 'undefined') ? globalThis : (typeof window !== 'undefined' ? window : this);
    var host = globalObj && globalObj.FenixHost;
    var state = (host && host._host && host._host.xr) ? host._host.xr : (m["__feWebXR"] || {});
    var shimState = m["__feWebXRShim"];
    var handName = hand === 0 ? 'left' : 'right';

    // Prefer live shim, then host state, then module state.
    if (shimState && (shimState.session || shimState.leftSource || shimState.rightSource)) {
      state = shimState;
    }
    var source = hand === 0 ? state.leftSource : state.rightSource;
    var gamepad = source && source['gamepad'];
    var actuator = gamepad && gamepad['hapticActuators'] && gamepad['hapticActuators'][0];

    if (!actuator || typeof actuator['pulse'] !== 'function') {
      if (typeof console !== 'undefined' && console.warn) console.warn('[FenixWebXR] No pulse() actuator', { hand: handName, hasSource: !!source, hasGamepad: !!gamepad, host: !!host });
      return;
    }
    var amp = Math.max(0, Math.min(1, +amplitude || 0));
    var dur = Math.max(1, durationMs | 0);
    try {
      Promise.resolve(actuator['pulse'](amp, dur)).then(function (result) {
        if (typeof console !== 'undefined' && console.log) console.log('[FenixWebXR] pulse result', { hand: handName, amplitude: amp, durationMs: dur, result: result });
      }).catch(function (e) {
        if (typeof console !== 'undefined' && console.warn) console.warn('[FenixWebXR] pulse rejected', { hand: handName, error: String(e) });
      });
    } catch (e) {
      if (typeof console !== 'undefined' && console.warn) console.warn('[FenixWebXR] pulse failed', { hand: handName, error: String(e) });
    }
  }
});
