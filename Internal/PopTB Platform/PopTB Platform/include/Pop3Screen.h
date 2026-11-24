#pragma once

// Pop3Screen.h
//
// Native Direct3D 9 display backend for PopTB Platform.
// Replaces the CNCDDraw wrapper DLL with direct D3D9 device management,
// framebuffer presentation (8bpp palette → D3D9 texture), and overlay
// rendering callbacks for ImGui.

struct IDirect3D9;
struct IDirect3DDevice9;
struct IDirect3DTexture9;
struct IDirect3DPixelShader9;
struct _D3DPRESENT_PARAMETERS_;

typedef void(__stdcall* Pop3ScreenCallback)(void);

class Pop3Screen
{
public:
    Pop3Screen() = delete;

    // ---------------------------------------------------------------
    //  Lifecycle
    // ---------------------------------------------------------------

    // Create the D3D9 device for the given window.
    // Call once after the HWND is created (LbScreen_Initialise).
    // borderless: the window was pre-shaped as a desktop-size WS_POPUP
    // "fullscreen" window but the device stays WINDOWED (never exclusive).
    static bool create(void* hWnd, int backbufferWidth, int backbufferHeight, bool windowed, bool borderless = false);

    // Tear down the D3D9 device and release all resources.
    static void destroy();

    // Returns true if the D3D9 device is valid and ready.
    static bool isReady();

    // ---------------------------------------------------------------
    //  Framebuffer presentation
    // ---------------------------------------------------------------

    // Present the software-rendered 8bpp framebuffer to the screen.
    //   pixels      - pointer to 8bpp indexed pixel data
    //   pitch       - row stride in bytes
    //   width/height- framebuffer dimensions
    //   palette     - 256-entry RGBX palette (4 bytes per entry: R,G,B,X)
    //
    // This uploads the framebuffer into a D3D9 texture, draws a
    // fullscreen quad, invokes the overlay callback, and calls Present().
    static void present(const unsigned char* pixels, int pitch,
                        int width, int height,
                        const unsigned char* palette);

    // ---------------------------------------------------------------
    //  Overlay rendering callback
    // ---------------------------------------------------------------

    // Register a callback invoked between the framebuffer quad draw
    // and the Present() call — used for ImGui overlay rendering.
    static void setOverlayCallback(Pop3ScreenCallback cb);

    // HW UI overlay callback — fired in HW-composite mode AFTER
    // the SW framebuffer quad, for HW draws that must render on top of
    // the SW UI (shaman portrait, minimap 3D preview, debug overlays).
    // In SW-only mode this slot is unused.
    static void setHwUiOverlayCallback(Pop3ScreenCallback cb);

    // Register callbacks for D3D9 device init and shutdown —
    // used for ImGui device setup/teardown.
    static void setDeviceInitCallback(Pop3ScreenCallback cb);
    static void setDeviceDeinitCallback(Pop3ScreenCallback cb);
    // Full device destroy (toggleFullscreen / destroy) vs the Reset-grade
    // deinit callback above. Fired instead of the deinit callback on paths
    // that Release() the device outright, so the game can release EVERY
    // device-owned resource (MANAGED textures + shaders too), not just the
    // DEFAULT-pool ones a Reset invalidates. Falls back to the deinit callback
    // when unset.
    static void setDeviceDestroyCallback(Pop3ScreenCallback cb);

    // ---------------------------------------------------------------
    //  D3D9 device access
    // ---------------------------------------------------------------

    // Returns the D3D9 device pointer (for ImGui, textures, etc.)
    static IDirect3DDevice9* getDevice();

    // ---------------------------------------------------------------
    //  Display state
    // ---------------------------------------------------------------

    // Toggle between a bordered window and borderless fullscreen (a
    // desktop-size WS_POPUP window over a WINDOWED device). This toggle
    // never requests an exclusive device - see toggleFullscreen().
    static void toggleFullscreen();
    // Record a window-mode change performed OUTSIDE Pop3Screen.
    // LbScreen_SetMode restyles the window itself and only recreates the
    // device when windowed-ness flips, so windowed<->borderless and border
    // changes would otherwise leave these flags stale and isFullscreen() /
    // hasBorder() would describe the previous mode. Pure state: touches no
    // device, no window, no backbuffer.
    static void setWindowModeState(bool windowed, bool borderless, bool border);

    // Current render dimensions (output/window size after upscale).
    static int getRenderWidth();
    static int getRenderHeight();

    // Backbuffer dimensions (the actual D3D9 surface HW geometry
    // rasterises into). HW XYZRHW vertex coords must be scaled to these,
    // not the SW logical resolution, or HW geometry only covers the
    // SW-sized top-left corner of the backbuffer.
    static int getBackbufferWidth();
    static int getBackbufferHeight();

    // The dimensions of the most recently uploaded SW framebuffer texture
    // (i.e. _lbFrontSurface.Size at the last `present` call). Used by HW
    // path to compute the backbuffer-vs-SW scale ratio for vertex coords.
    // Returns 0 until first present.
    static int getFramebufferWidth();
    static int getFramebufferHeight();

    // Diagnostic: clear the HW backbuffer to bright magenta instead of
    // black, to distinguish HW writing black explicitly (halos stay black)
    // from alpha-test discards revealing the cleared bg (halos become
    // magenta). Toggle from the bgui menu.
    static void setDebugBackbufferPink(bool on);
    static bool debugBackbufferPink();

    // True if running in windowed mode.
    static bool isWindowed();

    // True if running in fullscreen mode.
    static bool isFullscreen();

    // True if windowed mode has a border.
    static bool hasBorder();

    // Get the window client rect (output size).
    static void getWindowRect(int& left, int& top, int& right, int& bottom);

    // Handle device lost / reset (e.g. Alt+Tab).
    static bool handleDeviceLost();

    // Game calls this when HwRender::setActive flips. When on,
    // present() flips composite order (HW first, SW alpha-keyed quad on
    // top) and clears the back surface to the alpha-key palette index
    // after every LbScreen_Swap so each frame starts fully transparent.
    static void setHwCompositeActive(bool on);
    static bool hwCompositeActive();

    // ---------------------------------------------------------------
    //  Present sync / frame-timing (perf introspection)
    // ---------------------------------------------------------------

    // Wire from DDrawConfig (ddraw.ini). vsync=false selects
    // D3DPRESENT_INTERVAL_IMMEDIATE; maxFps>0 applies a CPU frame cap
    // (only meaningful with vsync off). Call before create() to affect the
    // presentation interval. Default keeps prior behavior (vsync on).
    static void setPresentMode(bool vsync, int maxFps);

    // Runtime variant of setPresentMode: if the presentation interval
    // actually changes while the device is live, Reset the device so the
    // new interval takes effect (Reset-grade: MANAGED textures + shaders
    // survive; the deinit/init callbacks fire around it exactly like
    // matchWindowSizeToBackbuffer). NEVER call from inside the overlay
    // callback or an ImGui draw fn - the deinit callback tears ImGui down.
    static void applyPresentMode(bool vsync, int maxFps);

    // ddraw.ini `maintas` (maintain aspect ratio): letterbox the SW
    // framebuffer quad to the framebuffer's own aspect, centered in the
    // backbuffer, instead of stretching it to fill. The bars are the
    // regular black Clear. Safe to flip at runtime - the dest rect is
    // recomputed every frame (no device Reset involved).
    static void setMaintainAspect(bool on);
    static bool maintainAspect();

    // Exclusive fullscreen at the DESKTOP display mode (ddraw.ini
    // exclusivenative): the backbuffer is the current adapter mode and the
    // game framebuffer is scaled into it like borderless, so the monitor is
    // not switched to the game resolution. Read when an exclusive device is
    // created; setting it clears an earlier refusal.
    static void setExclusiveNative(bool on);
    // The next exclusive device is to be created at the desktop mode.
    static bool exclusiveNative();
    // The live exclusive device runs at the desktop mode.
    static bool exclusiveNativeActive();
    // Requested, but the display refused it and the ordinary exclusive mode
    // is in use instead.
    static bool exclusiveNativeFailed();

    // The framebuffer's destination rect inside the backbuffer, i.e. where
    // drawFramebufferQuad will place the SW image this frame. Full
    // backbuffer unless maintas is on and the aspects differ. HW geometry
    // scaling (HwRender renderScale/renderOffset) and absolute-mouse
    // mapping must use this same rect so world, UI and cursor stay aligned.
    static void getPresentRect(int& x, int& y, int& w, int& h);

    // LOCAL-ONLY frame-timing diagnostic (QueryPerformanceCounter). Values
    // are the last-1s rolling average in ms; fps is 1000/frameTotal. Never
    // feed these into the deterministic sim.
    static void getFrameTimingMs(double& convertUpload, double& hwDraw,
                                 double& present, double& frameTotal, double& fps);
    // Time spent in the maxfps limiter loop inside present(), averaged over
    // the same 1s window. It is NOT part of getFrameTimingMs()'s `present`
    // (that is the Present() call alone) but is part of `frameTotal`.
    static double getLimiterWaitMs();

    // Frame-period (present-to-present) distribution since the last
    // resetFrameStats(): 0.5 ms bins up to 250 ms, slower frames share the
    // last bin. A match-length view where the 1s window shows only the final
    // second. Percentiles are bin midpoints. LOCAL-ONLY, like the above.
    struct FrameStats
    {
        unsigned frames       = 0;
        double   p50Ms        = 0.0;
        double   p95Ms        = 0.0;
        double   p99Ms        = 0.0;
        double   shareOver33Ms = 0.0;   // fraction of frames slower than 33 ms
    };
    static void       resetFrameStats();
    static FrameStats getFrameStats();
    // ---------------------------------------------------------------
    //  Device identity latch (telemetry)
    // ---------------------------------------------------------------

    // Snapshot of D3DADAPTER_IDENTIFIER9 + the vertex-processing mode the
    // HWVP -> MIXED -> SWVP ladder settled on, taken inside createDevice and
    // KEPT after teardown. destroy() Release()s the IDirect3D9 that owns the
    // identifier and the mode is only a local in createDevice, while the
    // diagnostics report is built after the renderer has already been torn
    // down - so these must be latched, not queried on demand.
    // Strings are never null; "" until the first successful createDevice.
    static const char*  adapterDescription();
    static const char*  adapterDriver();          // e.g. "nvldumd.dll"
    static const char*  adapterDriverVersion();   // "a.b.c.d", "" if unknown
    static unsigned int adapterVendorId();        // 0x8086 Intel, 0x1414 MS basic/WARP
    static unsigned int adapterDeviceId();
    static unsigned int adapterSubSysId();
    static unsigned int deviceMaxTextureWidth();
    static unsigned int deviceMaxTextureHeight();
    // IDirect3DDevice9::GetAvailableTextureMem() sampled once, immediately
    // after the device was created. BYTES, and a driver ESTIMATE - it can
    // saturate on cards with >4 GiB. 0 = unknown / no device.
    static unsigned int availableTextureMemAtInit();
    // 2 = D3DCREATE_HARDWARE_VERTEXPROCESSING, 1 = MIXED, 0 = SOFTWARE,
    // -1 = no device was ever created.
    static int          vertexProcessingMode();

    // Present-mode settings currently latched into the device
    // (setPresentMode / applyPresentMode). Plain statics, valid after
    // teardown. vsync on == D3DPRESENT_INTERVAL_ONE.
    static bool presentVsync();
    static int  presentMaxFps();


private:
    static IDirect3D9*          s_pD3D;
    static IDirect3DDevice9*    s_pDevice;
    static IDirect3DTexture9*   s_pFramebufferTex;

    static Pop3ScreenCallback   s_overlayCallback;
    static Pop3ScreenCallback   s_hwUiOverlayCallback;
    static Pop3ScreenCallback   s_deviceInitCallback;
    static Pop3ScreenCallback   s_deviceDeinitCallback;
    static Pop3ScreenCallback   s_deviceDestroyCallback;

    static void*                s_hWnd;
    static int                  s_backbufferWidth;
    static int                  s_backbufferHeight;
    static int                  s_framebufferWidth;
    static int                  s_framebufferHeight;
    static bool                 s_windowed;
    static bool                 s_fullscreen;
    static bool                 s_border;
    static bool                 s_borderPref;   // windowed border PREFERENCE
    static bool                 s_ready;
    static bool                 s_hwComposite;    // HW composite-order flip
    static bool                 s_debugBackbufferPink; // magenta-clear diagnostic
    static bool                 s_vsync;          // present interval (config)
    static int                  s_maxFps;         // CPU frame cap, 0 = off
    static bool                 s_maintas;        // letterbox to fb aspect (ddraw.ini maintas)
    static bool                 s_exclusiveNative;       // exclusive at the desktop mode requested
    static bool                 s_exclusiveNativeActive; // live device runs at the desktop mode
    static bool                 s_exclusiveNativeFailed; // desktop mode refused, ordinary exclusive in use
    // GPU palette-lookup path (offloads the per-frame CPU convert).
    static IDirect3DTexture9*      s_pIndexTex;    // L8 indices
    static IDirect3DTexture9*      s_pPaletteTex;  // 256x1 RGBA LUT
    static IDirect3DPixelShader9*  s_pPalettePS;   // palette-lookup shader
    static int                  s_indexTexW;
    static int                  s_indexTexH;
    static bool                 s_gpuPalette;     // GPU path enabled (auto-off on failure)
    static bool                 s_gpuActiveFrame; // GPU path used this frame

    // probeDesktopMode: creating the desktop-mode exclusive device; stop at
    // the first refusal that says the mode itself cannot be set.
    static bool createDevice(bool probeDesktopMode = false);
    // Device Reset that drops the desktop-mode exclusive device to the
    // ordinary one if the display rejects the desktop mode. Returns the
    // HRESULT of the last Reset.
    static long resetDevice(_D3DPRESENT_PARAMETERS_& pp);
    static void releaseDevice();
    static bool createFramebufferTexture(int width, int height);
    static void drawFramebufferQuad(bool alphaBlend = false);
    // GPU palette-lookup path helpers.
    static bool createPaletteShader();
    static bool ensurePaletteTexture();
    static bool createIndexTexture(int width, int height);
    static void uploadIndices(const unsigned char* pixels, int pitch, int width, int height);
    static void uploadPalette(const unsigned char* palette, bool composite);
    static void releaseGpuPaletteResources();
    // Detect a window resize and Reset() the device so the backbuffer tracks
    // the window client rect. Returns true if the device was just reset and
    // the caller should skip this frame (mirrors handleDeviceLost).
    static bool matchWindowSizeToBackbuffer();
};
