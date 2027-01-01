// Type definitions for Fenix WebXR runtime globals.

interface Module {
	__feWebXR?: any;
	__feWebXRShim?: any;
	fenixWebXR?: any;
	canvas?: HTMLCanvasElement | null;
	ctx?: WebGLRenderingContext | WebGL2RenderingContext | null;
	preinitializedWebGLContext?: WebGLRenderingContext | WebGL2RenderingContext | null;
	callMain?: (args?: any[]) => any;
	_main?: () => any;
	_malloc?: (size: number) => number;
	_free?: (ptr: number) => void;
	HEAPF32?: Float32Array;
	_FE_WebXR_PauseLoop?: () => void;
	_FE_WebXR_ResumeLoop?: () => void;
	_FE_WebXR_ShutdownRuntime?: (code: number) => void;
	_FE_WebXR_OnSessionStart?: (width: number, height: number) => void;
	_FE_WebXR_OnSessionEnd?: () => void;
	_FE_WebXR_OnSupportResult?: (supported: number) => void;
	_FE_WebXR_OnFrame?: (ptr: number, count: number) => void;
	[key: string]: any;
}

declare var Module: Module | undefined;

declare var GL: any;

declare var LibraryManager: any;

declare function mergeInto(target: any, source: any): void;

interface Window {
	__fenixWebXRHost?: any;
	__fenixWebXRState?: any;
	fenixWebXRHost?: any;
	fenixWebXRState?: any;
	reloadGame?: (scriptUrl?: any) => any;
	restartGame?: () => any;
	stopGame?: () => any;
	getGameRuntime?: () => any;
	isGameReloading?: () => boolean;
	getXRSessionIdentity?: () => any;
	FenixHost?: {
		reloadGame?: (scriptUrl?: any) => any;
		restartGame?: () => any;
		stopGame?: () => any;
		getGameRuntime?: () => any;
		isGameReloading?: () => boolean;
		getIdentity?: () => any;
	};
	FenixWebXR?: {
		reloadGame?: (scriptUrl?: any) => any;
		restartGame?: () => any;
		stopGame?: () => any;
		getGameRuntime?: () => any;
		isGameReloading?: () => boolean;
		getIdentity?: () => any;
	};
	Module?: Module;
	FENIX_GAME_SCRIPT_URL?: string;
}

declare global {
	interface Window {
		__fenixWebXRHost?: any;
	}
}