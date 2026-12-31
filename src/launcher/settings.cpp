// dbz3 - User settings layer implementation.

#include "settings.h"
#include "settings_file.h"
#include "boot_region.h"
#include <sstream>
#include <atomic>
#include "image_profile.h"
#include "pantalla.h"
#include <rex/perf/frame_rate.h>
#if REX_PLATFORM_WIN32
#if __has_include(<rex/ui/dbz3_upscale.h>)
#include <rex/ui/dbz3_upscale.h>
#else
struct Dbz3UpscaleInfo {
  uint32_t draw_width, draw_height, output_width, output_height;
  char requested[16], effective[16], reason[64], mode[16];
};
#endif
static_assert(sizeof(Dbz3UpscaleInfo) == 128);
#endif
#include "i18n.h"
#include "update_check.h"

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/afs.h>
#include <rex/filesystem/devices/disc_image_device.h>
#include <rex/filesystem/file.h>
#include <rex/logging.h>
#include <rex/thread.h>

#include <toml++/toml.hpp>

#include <filesystem>
#include <mutex>
#include <set>
#include <utility>
#include <string>
#include <vector>
#include <algorithm>
#include <bit>
#include <chrono>
#include <thread>
#include <functional>
#include <system_error>
#include <cctype>
#include <cwctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

#if REX_PLATFORM_WIN32
#include <windows.h>
#pragma comment(lib, "advapi32.lib")
#include <dxgi.h>
#include <dxgi1_5.h>
#include <vulkan/vulkan_core.h>
#include <wrl/client.h>
// The launcher only uses DXGI for GPU detection (name + performance tier).
#pragma comment(lib, "dxgi.lib")
// Sensible per-platform backend defaults. Windows uses D3D12 + XInput; other
// platforms (Linux/BSD/macOS) use Vulkan + SDL, which is what the SDK selects
// natively on those platforms.
#define DBZ3_DEFAULT_GPU_BACKEND "d3d12"
#define DBZ3_DEFAULT_INPUT_BACKEND "xinput"
#else
#define DBZ3_DEFAULT_GPU_BACKEND "vulkan"
#define DBZ3_DEFAULT_INPUT_BACKEND "sdl"
#endif

// ---------------------------------------------------------------------------
// User-facing cvars (persisted to dbz3_user.toml)
// ---------------------------------------------------------------------------
// Creador de personajes: por defecto piezas NATIVAS de B3 (del AFS del jugador). Las piezas de Xenoverse 2 son una
// opcion que el jugador activa aqui y solo si XV2 esta instalado (nunca se reparten piezas convertidas).
REXCVAR_DEFINE_BOOL(dbz3_videos_hd, false, "DBZ3/Launcher",
                    "Opening y final reescalados por SSGPrinceVegeta (descarga opcional en videos_hd/)");
REXCVAR_DEFINE_STRING(dbz3_videos_hd_url, "https://api.github.com/repos/novapowers0/DBZ3HD-Novas-Mods/contents/videos_hd.toml", "DBZ3/Launcher",
                      "Direccion de videos_hd.toml (lista de los videos HD); sus ficheros, junto a ella si no llevan url");

REXCVAR_DEFINE_STRING(dbz3_xv2_dir, "", "DBZ3/Launcher",
                      "Carpeta de Xenoverse 2 elegida por el jugador (vacia = autodeteccion)");
REXCVAR_DEFINE_BOOL(dbz3_cac_xv2, false, "DBZ3/Launcher",
                    "Creador de personajes: permitir piezas de Xenoverse 2 (requiere XV2 instalado)");
REXCVAR_DEFINE_BOOL(dbz3_launcher_kit, true, "DBZ3/Launcher",
                    "Boton 'Kit de Modding' en la pestana Personajes (abre mod center hd/modkit_gui.py)");

// NOTE: dbz3_* cvars are defined here (single storage, compiled into dbz3.exe).
// SDK cvars (resolution, vsync, present_effect, ...) are DECLAREd at global
// scope below and read/written through the runtime's cvar registry.

REXCVAR_DEFINE_INT32(dbz3_resolution_scale, 1, "DBZ3/Video",
                     "Internal render scale (1x-6x supersampling of the 720p framebuffer)")
    .range(1, 6)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);  // live since v1.4.0 (draw scale changes live)

REXCVAR_DEFINE_INT32(dbz3_language, 1, "DBZ3/Language",
                     "Game text language (Xbox XGetLanguage id: 1=EN 2=JP 3=DE 4=FR 5=ES 6=IT)")
    .range(1, 6)
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

// Idioma del launcher y de los textos propios que el juego no trae (portugues): "" = el de dbz3_language; "pt" =
// portugues de Brasil (el texto del juego queda en ingles). Lo pone SetLanguage(9).
REXCVAR_DEFINE_STRING(dbz3_ui_language, "", "DBZ3/Language", "Launcher/mod text language override: empty or pt")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// dia1O: arreglos medidos del modo original (modo_original.h Arreglo), por comas. Vacio = ninguno (de serie).
// Tokens: manos_toon, ik_b2, caida_pal, pose_ya, capa_b2, idle_b2, ataque_b2, levantar_b2, mirada_b2. Texto libre:
// el launcher no lo ensena (solo interruptores y combos).
// 6/11 20:00: encendidos de serie con OK del usuario (INFORME_dia1B: 8 tokens B2 mejor en 3 parejas; manos_toon IoU 0,50->0,90).
REXCVAR_DEFINE_STRING(dbz3_original_on, "manos_toon,ik_b2,caida_pal,pose_ya,capa_b2,idle_b2,ataque_b2,levantar_b2,mirada_b2", "DBZ3/Original",
                      "Measured original-mode fixes (comma-separated tokens; empty = none; default = all measured fixes)")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

REXCVAR_DEFINE_STRING(dbz3_region, "us", "DBZ3/Language",
                      "Asset region: us (NTSC) or eu (PAL). Selects the us/ or eu/ asset folder "
                      "(text/audio/video packs). The dual-region core auto-detects the XEX, so "
                      "this only swaps which asset folder is mounted.")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

REXCVAR_DEFINE_STRING(dbz3_game_dir, "", "DBZ3/Paths",
                      "Override for the game data folder (the one that directly contains us/ and "
                      "eu/). Empty = auto-detect (next to the exe, project root, parent). Set by "
                      "the launcher's 'Seleccionar carpeta de datos...'.")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

REXCVAR_DEFINE_STRING(dbz3_iso_path, "", "DBZ3/Paths",
                      "Xbox 360 disc image (.iso) to play from instead of an extracted folder. "
                      "Empty = folder mode. Set by the launcher's ISO picker / auto-detect.")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

REXCVAR_DEFINE_STRING(dbz3_mod_profile, "vanilla", "DBZ3/Mods",
                      "Active mod profile (a named set of enabled mods). "
                      "'vanilla' = all mods disabled. Applied by the launcher's "
                      "Mods tab.")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_STRING(dbz3_fullscreen_mode, "windowed", "DBZ3/Video",
                      "Fullscreen mode: windowed, borderless, exclusive")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

REXCVAR_DEFINE_BOOL(dbz3_vsync, true, "DBZ3/Video", "Vertical sync")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(dbz3_vrr, true, "DBZ3/Video",
                    "Variable refresh rate (G-Sync/FreeSync). Syncs the monitor "
                    "to each presented frame for even pacing on high-refresh panels.")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(dbz3_compat_arranque, false, "DBZ3/Video",
                    "Windows: check graphics options and recover after an interrupted startup")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

// Issue #29: a non-HD video mode selects the game's SD path. The SDK reports 640x480 widescreen,
// and sub_820A7980 selects an internal 640x360 picture (measured with guest_render, not a resized capture).
REXCVAR_DEFINE_BOOL(dbz3_low_res, false, "DBZ3/Video",
                    "Low internal resolution (360p, widescreen). Needs a restart.")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

// Issue #29 (dsSERP): por debajo de 360p el juego no tiene un modo propio, asi que se baja SOLO el 3D
// anulando el tamano que el guest elige en sub_820A7980 (1280x720 -> 426x240 / 256x144, 16:9). El HUD y
// los menus se dibujan con el tamano de video y siguen nitidos (medido). 0 = apagado.
REXCVAR_DEFINE_INT32(dbz3_low_render, 0, "DBZ3/Video",
                     "Lower 3D render size only: 0 = off, 240 or 144 (widescreen). Needs a restart.")
    .range(0, 720)
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

REXCVAR_DEFINE_INT32(dbz3_frame_cap, 60, "DBZ3/Video",
                     "Frame cap in FPS (0 = uncapped)")
    .range(0, 240)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(dbz3_native_2x_msaa, true, "DBZ3/Video",
                    "Native 2x MSAA for guest 2x MSAA surfaces")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

REXCVAR_DEFINE_INT32(dbz3_anisotropic, 5, "DBZ3/Video",
    "Anisotropic filtering override (0 = off, 1..5)")
    .range(0, 5)
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

// HD textures: runtime (host-side) upscaling of the game's textures, emulator
// style. 1 = off; 2/3 = factor. No game file is modified and the guest's
// memory budget is untouched (the upscale happens in the host texture cache).
// Implemented in rexgpu-xenos (`dbz3_texture_upscale`); this is the friendly,
// persistent launcher-side value forwarded at startup/Play.
// (WIP) Filtro interno tipo emulador (capa exterior, no toca ficheros del juego).
// Escala texturas DXT y RGBA8 nativas y genera la cadena de mips; el fix del
// coste de mips quito los tirones. El coste principal es VRAM.
// El tope es x3 (no x4): x4 multiplica la VRAM y el coste casi sin ganancia
// visible sobre x3, y es la opcion que un usuario puede "abusar" sin entenderla.
REXCVAR_DEFINE_INT32(dbz3_hd_textures, 1, "DBZ3/Video",
    "HD textures (WIP): runtime texture upscale factor (1 = off, 2/3)")
    .range(1, 3)
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

// Area maxima (texeles del nivel 0) de una textura que se sube de resolucion.
// Evita que texturas enormes (2048x1024+) multipliquen la VRAM. 0 = sin limite.
// Implementado en rexgpu-xenos (`dbz3_upscale_max_texels`). AJUSTE AVANZADO:
// vive en el tab Dev, no en la vista normal (no es un concepto para el usuario
// promedio: se explica con ejemplos, no en "Mpx"). Default 0.5 M texeles
// (1024x512 / 512x1024): deja fuera las grandes de escenario y mantiene el
// consumo bajo control sin que el usuario tenga que tocar nada.
REXCVAR_DEFINE_INT32(dbz3_hd_texture_max_texels, 524288, "DBZ3/Video",
    "HD textures (WIP): max texture area to upscale in texels (0 = no limit)")
    .range(0, 67108864)
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

REXCVAR_DEFINE_STRING(dbz3_present_effect, "fsr", "DBZ3/Video",
                      "Upscaling effect: bilinear, cas, fsr, fsr3, dlss")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// FSR render resolution (v1.4.0, like a PC game's upscaler quality): with FSR
// the game can render BELOW the internal scale and FSR brings it back up, for
// real FPS. "native" renders at the internal scale (the old behaviour). Only
// whole scales exist: at 3x, quality/balanced/performance render at 2x.
REXCVAR_DEFINE_STRING(dbz3_fsr_render, "native", "DBZ3/Video",
                      "FSR render resolution: native, quality, balanced, performance, "
                      "ultra_performance")
    .allowed({"native", "quality", "balanced", "performance", "ultra_performance"})
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_STRING(dbz3_fsr_quality, "quality", "DBZ3/Video",
                      "FSR quality: auto, native_aa, quality, balanced, performance")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

REXCVAR_DEFINE_DOUBLE(dbz3_fsr_sharpness, 0.2, "DBZ3/Video",
                      "FSR sharpness reduction in stops (0.0 - 2.0)")
    .range(0.0, 2.0)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_DOUBLE(dbz3_fsr3_detail, 0.0, "DBZ3/Video", "FSR 3 sharpening")
    .range(0.0, 1.0).lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_DOUBLE(dbz3_dlss_detail, 0.0, "DBZ3/Video", "DLSS sharpening")
    .range(0.0, 1.0).lifecycle(rex::cvar::Lifecycle::kHotReload);


REXCVAR_DEFINE_DOUBLE(dbz3_cas_sharpness, 0.0, "DBZ3/Video",
                      "CAS additional sharpness (0.0 - 1.0)")
    .range(0.0, 1.0)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// FXAA on the guest output (SDK swap_post_effect). Cheap anti-aliasing applied
// at swap time, before the upscaling effect, so it composes with FSR/CAS.
REXCVAR_DEFINE_STRING(dbz3_fxaa, "none", "DBZ3/Video",
                      "FXAA: none, fxaa, fxaa_extreme")
    .allowed({"none", "fxaa", "fxaa_extreme"})
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// "Brillo HD" (rim light) on character models: 0 = off, 1 = original (SDK
// dbz3_rim_light_scale, scales the model shaders' rim strength constant).
REXCVAR_DEFINE_DOUBLE(dbz3_hd_rim_light, 1.0, "DBZ3/Video",
                      "HD rim light on character models (0 = off, 1 = original)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// Experimental relight (SDK dbz3_relight_level): subtle ambient occlusion on
// the 3D scene, never on the HUD or the menus. Off by default (costs GPU time).
REXCVAR_DEFINE_INT32(dbz3_relight, 0, "DBZ3/Video",
                     "Experimental ambient occlusion on the 3D scene: 0 = off, 1 = low, 2 = high")
    .range(0, 2)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// Dithering of the final image (SDK present_dither).
REXCVAR_DEFINE_BOOL(dbz3_present_dither, false, "DBZ3/Video",
                    "Dither the final image (smoother gradients)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// Widescreen on wide/ultrawide monitors. The HD Collection always renders its
// 3D scene and HUD at a native 16:9 (1280x720); on a 21:9/32:9 panel the SDK's
// presenter has to decide what to do with the extra width. "keep" (default)
// shows the 16:9 image centered with bars (pillarbox) so nothing is distorted;
// "stretch" fills the whole window, stretching the image along X (no bars, but
// the characters look wider). This only drives the SDK's present_letterbox
// cvar; it does not touch the game files or its own HUD layout (the guest HUD
// is drawn inside the 16:9 image, so it always stays glued to the scene).
REXCVAR_DEFINE_STRING(dbz3_aspect, "keep", "DBZ3/Video",
                      "Widescreen on wide/ultrawide monitors: keep (bars, no distortion) or stretch (fill, distorted)")
    .allowed({"keep", "stretch"})
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// One-click quality profile: "auto" (detect the GPU tier and apply the
// recommended settings on every launch), "performance", "balanced", "quality",
// or "manual" (the individual scale/MSAA/aniso/effect options are used as-is).
// Old presets ("low"/"medium"/"high"/"ultra") are accepted as aliases and
// mapped to the new ones at load, and old installs (toml without this key) are
// migrated to "manual" so an existing custom setup is never silently changed.
// 22/11: version the user's settings were last loaded with (MigrarTrasActualizar).
REXCVAR_DEFINE_STRING(dbz3_version_previa, "", "DBZ3/Launcher", "Game version of the last launch (update migration)");
REXCVAR_DEFINE_STRING(dbz3_quality_preset, "unset", "DBZ3/Video",
                      "Quality preset: auto, performance, balanced, quality, manual")
    .allowed({"unset", "auto", "performance", "balanced", "quality", "manual",
              "low", "medium", "high", "ultra"})
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_DOUBLE(dbz3_master_volume, 1.0, "DBZ3/Audio", "Master volume (0.0 - 1.0)")
    .range(0.0, 1.0)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// The guest mixes every channel into ONE stream, so per-category volume (music /
// SFX / voice) cannot be separated on the host side. The launcher therefore only
// offers what really works: an output gain (dbz3_master_volume -> the SDK's
// audio_gain, applied in the SDL callback) plus a silence toggle (dbz3_mute ->
// the SDK's audio_mute).
REXCVAR_DEFINE_BOOL(dbz3_mute, false, "DBZ3/Audio", "Mute all audio output")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// Focus behaviour (see also the SDK's dbz3_mute_unfocused, forwarded below).
// `dbz3_dim_unfocused` is only used by the in-game overlay: it darkens the
// picture while the window is in the background so the state is obvious (and
// so the paused/background picture cannot be read while the player is away).
REXCVAR_DEFINE_BOOL(dbz3_dim_unfocused, true, "DBZ3/Video",
                    "Dim the picture while the window is in the background")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// Update check (GitHub releases). On by default; the request only reads the
// latest release tag/URL over HTTPS and can be turned off in the Dev tab.
REXCVAR_DEFINE_BOOL(dbz3_update_check, true, "DBZ3/Dev",
                    "Check GitHub for a newer release when the launcher opens")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_DOUBLE(dbz3_deadzone, 0.1, "DBZ3/Input", "Left stick deadzone (0.0 - 1.0)")
    .range(0.0, 0.9)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(dbz3_rumble, true, "DBZ3/Input", "Enable controller vibration")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// Controller backend: "xinput" (native, avoids the SDL_INIT_GAMEPAD hang with
// RTSS/OBS) or "sdl" (generic pads, needs the SDL gamepad layer). Forwarded to
// the SDK's input_backend before the input drivers are created in Setup.
REXCVAR_DEFINE_STRING(dbz3_input_backend, DBZ3_DEFAULT_INPUT_BACKEND, "DBZ3/Input",
                      "Controller backend: xinput or sdl")
    .allowed({"xinput", "sdl"})
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

// Iconos de botones (ingame/iconos_mando.h). Solo el dibujo: la asignacion de botones no cambia.
REXCVAR_DEFINE_STRING(dbz3_input_glyphs, "auto", "DBZ3/Input",
                      "Button icons: auto, xbox, playstation, switch or keyboard")
    .allowed({"auto", "xbox", "playstation", "switch", "keyboard"})
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
// Marca de que los ajustes ya conocen "auto": sin ella, un "xbox" guardado era el de serie.
REXCVAR_DEFINE_BOOL(dbz3_input_glyphs_v2, false, "DBZ3/Input", "Button icon setting migrated to auto")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// Keyboard/mouse controller emulation (MnK driver in the runtime). Defaults to
// ON: Budokai 3 is a gamepad game and the keyboard must work out of the box on
// PC. Disable it if you only ever use a real pad.
REXCVAR_DEFINE_BOOL(dbz3_mnk_mode, true, "DBZ3/Input",
                    "Enable keyboard/mouse controller emulation")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// Mouse -> right stick (with the SDK's mnk_sensitivity). Off means the right
// stick comes only from the rstick_* keys.
REXCVAR_DEFINE_BOOL(dbz3_mnk_mouse, false, "DBZ3/Input",
                    "Use the mouse for the right stick")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// Mouse -> right stick sensitivity (SDK mnk_sensitivity). Only used when
// dbz3_mnk_mouse is on.
REXCVAR_DEFINE_DOUBLE(dbz3_mnk_sensitivity, 1.0, "DBZ3/Input",
                      "Mouse sensitivity for the right stick")
    .range(0.01, 10.0)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// MnK keybinds. These dbz3_* wrappers live in the launcher's registry so they
// persist to dbz3_user.toml; the values are forwarded to the shared keybind_*
// cvars (defined in rexinput -> rexruntime.dll) in ApplyUserSettingsToSdk.
// Defaults mirror the SDK 0.10 mnk_input_driver.cpp (except start, where the
// bare X key would double as the pause button). Empty = unbound.
#define DBZ3_KEYBIND(name, default_val)                                             \
  REXCVAR_DEFINE_STRING(dbz3_keybind_##name, default_val, "DBZ3/Input", "Key: " #name) \
      .lifecycle(rex::cvar::Lifecycle::kHotReload)
DBZ3_KEYBIND(a, "Semicolon,Space");
DBZ3_KEYBIND(b, "Quote,Backspace");
DBZ3_KEYBIND(x, "L");
DBZ3_KEYBIND(y, "P");
DBZ3_KEYBIND(left_trigger, "Q,I");
DBZ3_KEYBIND(right_trigger, "E,O");
DBZ3_KEYBIND(left_shoulder, "1");
DBZ3_KEYBIND(right_shoulder, "3");
DBZ3_KEYBIND(lstick_up, "W");
DBZ3_KEYBIND(lstick_down, "S");
DBZ3_KEYBIND(lstick_left, "A");
DBZ3_KEYBIND(lstick_right, "D");
DBZ3_KEYBIND(lstick_press, "F");
DBZ3_KEYBIND(rstick_up, "Up");
DBZ3_KEYBIND(rstick_down, "Down");
DBZ3_KEYBIND(rstick_left, "Left");
DBZ3_KEYBIND(rstick_right, "Right");
DBZ3_KEYBIND(rstick_press, "K");
DBZ3_KEYBIND(dpad_up, "Shift+Up");
DBZ3_KEYBIND(dpad_down, "Shift+Down");
DBZ3_KEYBIND(dpad_left, "Shift+Left");
DBZ3_KEYBIND(dpad_right, "Shift+Right");
DBZ3_KEYBIND(back, "Z,Tab");
DBZ3_KEYBIND(start, "Return");
DBZ3_KEYBIND(guide, "");
#undef DBZ3_KEYBIND

REXCVAR_DEFINE_BOOL(dbz3_pack_update, false, "DBZ3/Dev",
                    "Pack HD: guardar en <pack>/update las texturas que el pack no trae (para el autor del pack; escribe hasta 1 GB) | HD pack: save textures the pack lacks to <pack>/update (for pack authors)");
REXCVAR_DEFINE_BOOL(dbz3_dev_mode, false, "DBZ3/Dev", "Enable the F10 dev-mode overlay")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(dbz3_diag_logging, false, "DBZ3/Dev",
                    "Write per-frame GPU diagnostics to dbz3_gpu_diag.log")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

REXCVAR_DEFINE_BOOL(dbz3_diag_crashdump, false, "DBZ3/Dev",
                    "Write a crash_*.dmp minidump on an unhandled exception")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

REXCVAR_DEFINE_BOOL(dbz3_show_fps, false, "DBZ3/Dev",
                    "Show the in-game FPS counter overlay (60fps debug)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// Host shader compilation policy (SDK async_shader_compilation). On = compile in
// parallel (default: faster loads, may hitch when a new pipeline first appears);
// off = compile synchronously (no hitching, slower first-time loads). Useful to
// tell a shader-compilation hitch apart from a real performance problem.
REXCVAR_DEFINE_BOOL(dbz3_async_shaders, true, "DBZ3/Dev",
                    "Compile shaders asynchronously (off = no hitching)")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

// Guest occlusion queries (SDK occlusion_query_enable). Off skips them, trading
// overdraw for fewer GPU sync stalls: a diagnostic lever for slow GPUs.
REXCVAR_DEFINE_BOOL(dbz3_occlusion_queries, true, "DBZ3/Dev",
                    "Let the guest use occlusion queries")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

// Grafica (fabricante:modelo:subsistema:revision:driver) en la que Direct3D 12 ya funciono: con la misma
// grafica y el mismo driver no se repite la prueba al arrancar (cargaba el driver dos veces: 0,2-0,4 s).
REXCVAR_DEFINE_STRING(dbz3_d3d12_ok, "", "DBZ3/Launcher", "Adapter key on which Direct3D 12 last worked");

// 1.5.6.3: el camino RTV para Intel UHD/Iris Xe (dbz3_intel_rtv del SDK, encendido de serie en la 1.5.6.1)
// solo se probo con WARP; un i3 de 12.a gen (UHD 730) dejo de arrancar con la 1.5.6.1. De serie vuelve el
// camino de la 1.5.6 (ROV); quien quiera probar el rapido pone dbz3_intel_rapido = true.
REXCVAR_DEFINE_BOOL(dbz3_intel_rapido, false, "DBZ3/Video",
                    "Intel UHD/Iris Xe: camino de dibujo rapido (experimental; puede no arrancar)")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
REXCVAR_DEFINE_BOOL(dbz3_skip_launcher, false, "DBZ3/Dev",
                    "Skip the pre-game launcher and boot straight into the game")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

// One-shot self-repair. Set by the launcher's "Reparar instalacion" button (via
// RepairInstallation) or from the command line as --dbz3_repair=true /
// REX_DBZ3_REPAIR=1; the launcher reads and clears it on the next draw.
REXCVAR_DEFINE_BOOL(dbz3_repair, false, "DBZ3/Dev",
                    "Repair the installation on the next launcher start")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

// Destination folder for the dev texture dump. The dump can be hundreds of MB
// (every unique texture as a DDS), so it must NOT default to the install/build
// drive: the user picks a folder here and it is remembered across sessions.
//
// NOTE: this deliberately reuses the GPU plugin's cvar name
// (`dbz3_texture_dump`, defined in rexgpu-xenos). The plugin reads its own
// registry from `dbz3_user.toml` at startup, so this launcher-side cvar is what
// persists the path to that file (the exe's registry and the plugin's are
// separate; the TOML is the bridge).
REXCVAR_DEFINE_STRING(dbz3_texture_dump, "", "DBZ3/Dev",
                      "Folder for the dev texture dump (empty = off)")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

// Texture packs: folders inside `mods/` with `<hash>_<W>x<H>_<FOURCC>.dds`
// (or .png) that replace the game's textures at runtime (PCSX2 style). The
// launcher detects them (see RefreshTexturePacks) and persists the list here;
// the GPU plugin reads it (same cvar name).
REXCVAR_DEFINE_STRING(dbz3_texture_packs, "", "DBZ3/Dev",
                      "Active texture pack folders, ';'-separated (empty = off)")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

// Live switch for the texture packs (F1 menu): off = original textures, no restart.
// The GPU plugin reads it by name every frame.
REXCVAR_DEFINE_BOOL(dbz3_texture_packs_on, true, "DBZ3/Video",
                    "Use the installed HD texture packs (off = original textures)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// Tiras doradas de los lados en los menus (las del juego y las de nuestras pantallas). Apagado: fondos a toda
// la ventana, sin tiras.
REXCVAR_DEFINE_BOOL(dbz3_ui_side_borders, false, "DBZ3/Video",
                    "Golden side borders on menus (off = full-width backgrounds)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// X1: musica de combate del jugador: "original" (la del juego: el combate de B3 no abre ninguna pista, solo ambiente),
// "aleatoria" (una pista al azar de todas las que hay), "aleatoria:<fuente>" (b3, b2, iw, b1, t3) o "fija:<fuente>:<n>" (la n-esima de esa fuente; t3 = Tenkaichi 3, pista 0..19). Las pistas salen de
// la copia del jugador y de sus ISO de PS2, leidas en marcha (mods_opcionales.cpp, namespace musica).
REXCVAR_DEFINE_STRING(dbz3_musica_combate, "original", "DBZ3/Audio",
                      "Battle music: original | aleatoria | aleatoria:<b3|b2|iw|b1|t3> | fija:<fuente>:<n>")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_STRING(dbz3_gpu_backend, DBZ3_DEFAULT_GPU_BACKEND, "DBZ3/Video",
                      "Host graphics backend: d3d12 or vulkan")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

// ---------------------------------------------------------------------------
// SDK cvars that the friendly dbz3_* options map onto.
// NOTE: only some SDK cvars are exported as linkable symbols by the runtime
// (resolution, present_effect, user_language, audio_mute, fullscreen). The
// rest are read/written via rex::cvar::GetFlagByName / SetFlagByName, which
// resolves them by name at runtime without needing a linkable symbol.
// ---------------------------------------------------------------------------
REXCVAR_DECLARE(std::string, resolution);
REXCVAR_DECLARE(bool, fullscreen);
REXCVAR_DECLARE(std::string, present_effect);
REXCVAR_DECLARE(uint32_t, user_language);
REXCVAR_DECLARE(bool, audio_mute);
REXCVAR_DECLARE(bool, host_present_from_non_ui_thread);
REXCVAR_DECLARE(double, video_mode_refresh_rate);
// dbz1_diag_logging lives in rexruntime.dll (shared diagnostic flag). It IS
// exported by WINDOWS_EXPORT_ALL_SYMBOLS, so the exe can link its accessor and
// write it directly with REXCVAR_SET (same storage the GPU plugin reads).
// NOTE: do NOT use SetFlagByName for it: that resolves in the EXE's own cvar
// registry, where this flag is not registered, so it silently does nothing.
REXCVAR_DECLARE(bool, dbz1_diag_logging);

static std::string GetSdkString(const char* name) {
  return rex::cvar::Query<std::string>(name);
}
static void SetSdkString(const char* name, const std::string& value) {
  rex::cvar::SetFlagByName(name, value);
}
static bool GetSdkBool(const char* name) {
  return rex::cvar::Query<bool>(name);
}
static void SetSdkBool(const char* name, bool value) {
  rex::cvar::SetFlagByName(name, value ? "true" : "false");
}
static int32_t GetSdkInt(const char* name) {
  return rex::cvar::Query<int32_t>(name);
}
static void SetSdkInt(const char* name, int32_t value) {
  rex::cvar::SetFlagByName(name, std::to_string(value));
}
static double GetSdkDouble(const char* name) {
  return rex::cvar::Query<double>(name);
}
static void SetSdkDouble(const char* name, double value) {
  rex::cvar::SetFlagByName(name, std::to_string(value));
}

namespace {

// Re-write a config file escaping `\` and `"` inside double-quoted string
// values (`name = "value"`). The SDK's writer emits the raw value, so a Windows
// path such as E:\Game Roms\... lands as an invalid escape sequence and the
// WHOLE file fails to parse on the next start ("unknown escape sequence '\G'"),
// silently discarding every user setting. Escaping after each save keeps the
// file loadable (and self-heals files written by older builds).
std::string NormalizedToml(const std::string& bytes) {
  std::istringstream in(bytes);
  std::string line;
  std::string out;
  while (std::getline(in, line)) {
    const auto eq = line.find('=');
    if (eq != std::string::npos) {
      size_t i = eq + 1;
      while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i]))) ++i;
      if (i < line.size() && line[i] == '"') {
        const size_t close = line.rfind('"');
        if (close > i) {
          const std::string raw = line.substr(i + 1, close - i - 1);
          // Decode the escapes a previous pass may have added, then re-encode:
          // the pass has to be idempotent (SaveConfig only rewrites the file
          // when a cvar is modified, so this can run over an already-escaped
          // file, and doubling every backslash would corrupt the paths).
          std::string value;
          value.reserve(raw.size());
          for (size_t k = 0; k < raw.size(); ++k) {
            if (raw[k] == '\\' && k + 1 < raw.size() &&
                (raw[k + 1] == '\\' || raw[k + 1] == '"')) {
              value.push_back(raw[k + 1]);
              ++k;
            } else {
              value.push_back(raw[k]);
            }
          }
          std::string esc;
          esc.reserve(value.size() + 8);
          for (const char c : value) {
            if (c == '\\' || c == '"') {
              esc.push_back('\\');
            }
            esc.push_back(c);
          }
          if (esc != raw) {
            line = line.substr(0, i + 1) + esc + line.substr(close);
          }
        }
      }
    }
    out += line;
    out += '\n';
  }
  return out;
}

bool ValidToml(const std::string& text) {
  try {
    (void)toml::parse(text);
    return true;
  } catch (const toml::parse_error&) {
    return false;
  }
}

bool TomlParses(const std::filesystem::path& path) {
  dbz3::settings_file::Snapshot file;
  return dbz3::settings_file::Read(path, file) && file.exists && ValidToml(file.bytes);
}

// Reparación de una ruta de Windows de una versión anterior. Nunca se abre
// el original para escritura ni se instala una reparación que no se lea.
bool EscapeTomlStrings(const std::filesystem::path& path) {
  dbz3::settings_file::Snapshot original;
  if (!dbz3::settings_file::Read(path, original) || !original.exists) return false;
  const auto repaired = NormalizedToml(original.bytes);
  dbz3::settings_file::Transaction txn;
  return ValidToml(repaired) && txn.Begin(path) && txn.Commit(path, original, repaired);
}

}  // namespace

#if REX_PLATFORM_WIN32
namespace dbz3 { extern std::atomic<void*> g_hwnd; }
#endif

namespace dbz3::settings {

namespace {
struct GraphicsCompat {
  bool enabled = false;
  bool safe = false;
  bool low_memory = false;
  bool no_tearing = false;
  bool no_fidelityfx = false;
  bool adapter_invalid = false;
  std::string requested_backend;
  std::string backend;
  std::string test;
#if REX_PLATFORM_WIN32
  std::mutex marker_mutex;
  std::filesystem::path marker_path;
  HANDLE marker = INVALID_HANDLE_VALUE;
#endif
} graphics_compat;

bool ReduceGraphicsLoad() { return graphics_compat.safe || graphics_compat.low_memory; }
}

int32_t EffectiveRenderScale() { return ReduceGraphicsLoad() ? 1 : ResolutionScale(); }

namespace {
// Cached: the probe creates folders/files, so it must not run per frame.
std::filesystem::path g_user_data_root;
bool g_user_data_portable = true;

// Result of the last LoadUserSettings(): lets the launcher warn when the file
// had to be repaired or is still unusable (see ConfigLoadState).
ConfigLoadState g_config_load_state = ConfigLoadState::kMissing;
// Bloqueo de sesión: un fallo de respaldo protege también el auto-guardado.
std::atomic<bool> g_settings_write_blocked{false};
std::atomic<bool> g_settings_write_failed{false};
std::filesystem::path g_preserved_path;
bool HasBackup(const settings_file::Snapshot& original) {
  settings_file::Snapshot saved;
  return !g_preserved_path.empty() && settings_file::Read(g_preserved_path, saved) && saved == original;
}
bool PreserveSettings(const std::filesystem::path& path) {
  settings_file::Snapshot original;
  if (!settings_file::Read(path, original) || !original.exists) return false;
  if (HasBackup(original)) return true;
  std::error_code ec;
  auto backup = path;
  backup += ".backup";
  unsigned suffix = 0;
  while (std::filesystem::exists(backup, ec) && !ec) {
    backup = path;
    backup += ".backup." + std::to_string(++suffix);
  }
  settings_file::Snapshot saved;
  if (ec || !std::filesystem::copy_file(path, backup, std::filesystem::copy_options::none, ec) ||
      !settings_file::Read(backup, saved) || saved != original) return false;
  g_preserved_path = backup;
  REXLOG_INFO("dbz3: ajustes preservados en {}", backup.string());
  return true;
}

// True when `dir` can be created and written to. Used to keep the release
// portable (everything next to the exe) without breaking when the install
// folder is read-only (Program Files, a locked-down share, OneDrive).
bool IsWritableDir(const std::filesystem::path& dir) {
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  if (!std::filesystem::is_directory(dir, ec)) {
    return false;
  }
  const auto probe = dir / ".dbz3_write_test";
  {
    std::ofstream out(probe, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << "dbz3";
    if (!out) return false;
  }
  std::filesystem::remove(probe, ec);
  return true;
}
}  // namespace

std::filesystem::path UserSettingsPath() {
  const auto exe_dir = rex::filesystem::GetExecutableFolder();
  const auto portable = exe_dir / "dbz3_user.toml";
  // Normally the settings file lives next to the executable (portable). If that
  // folder cannot be written, saving would fail silently and every option would
  // reset on the next launch, so use the per-user data folder instead.
  if (std::filesystem::exists(portable) || IsWritableDir(exe_dir)) {
    return portable;
  }
  return UserDataRoot() / "dbz3_user.toml";
}

std::filesystem::path UserDataRoot() {
  if (!g_user_data_root.empty()) return g_user_data_root;
  const auto exe_dir = rex::filesystem::GetExecutableFolder();
  const auto portable = exe_dir / "user_data" / "dbz3";
  if (IsWritableDir(portable)) {
    g_user_data_portable = true;
    g_user_data_root = portable;
    return g_user_data_root;
  }
  const auto fallback = rex::filesystem::GetUserFolder() / "dbz3";
  if (IsWritableDir(fallback)) {
    g_user_data_portable = false;
    g_user_data_root = fallback;
    REXLOG_WARN("dbz3: '{}' is not writable; storing user data (saves) in '{}'",
                portable.string(), fallback.string());
    return g_user_data_root;
  }
  // Nothing writable: keep the portable path so behaviour is unchanged.
  g_user_data_root = portable;
  return g_user_data_root;
}

bool UserDataIsPortable() {
  UserDataRoot();
  return g_user_data_portable;
}

// Primer arranque (sin dbz3_user.toml): el launcher, los avisos previos y el texto del juego salen en el
// idioma de Windows (es/it/de/fr; el resto, ingles). Nunca pisa un idioma elegido (entorno o linea de comandos).
static void ApplyFirstRunLanguage() {
  if (rex::cvar::HasNonDefaultValue("dbz3_language") || std::getenv("REX_DBZ3_LANGUAGE")) return;
  int32_t id = 1;
#if REX_PLATFORM_WIN32
  switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_SPANISH: id = 5; break;
    case LANG_ITALIAN: id = 6; break;
    case LANG_GERMAN: id = 3; break;
    case LANG_FRENCH: id = 4; break;
    case LANG_JAPANESE: id = 2; break;
    case LANG_PORTUGUESE: id = 9; break;
    default: break;
  }
#else
  if (const char* l = std::getenv("LANG")) {
    const std::string s(l);
    id = s.rfind("es", 0) == 0 ? 5 : s.rfind("it", 0) == 0 ? 6 : s.rfind("de", 0) == 0 ? 3
       : s.rfind("fr", 0) == 0 ? 4 : s.rfind("ja", 0) == 0 ? 2 : s.rfind("pt", 0) == 0 ? 9 : 1;
  }
#endif
  if (id != 1) {
    SetLanguage(id);
    REXLOG_INFO("dbz3: primer arranque: idioma {} (el de Windows)", id);
  }
}

void LoadUserSettings() {
  const auto path = UserSettingsPath();
  if (!std::filesystem::exists(path)) {
    g_config_load_state = ConfigLoadState::kMissing;
    REXLOG_INFO("dbz3: no user settings file at {}, using defaults", path.string());
    ApplyFirstRunLanguage();
    return;
  }
  // Self-heal a file an older build left with an unescaped Windows path: it
  // fails to parse as a whole, so the runtime would ignore EVERY setting. Repair
  // first (idempotent), then load, and remember what happened for the UI.
  if (!TomlParses(path)) {
    if (!PreserveSettings(path)) {
      g_settings_write_blocked = true;
      g_config_load_state = ConfigLoadState::kInvalid;
      REXLOG_ERROR("dbz3: respaldo imposible: ajustes intactos, guardado bloqueado");
      return;
    }
    REXLOG_WARN("dbz3: user settings at {} failed to parse; attempting repair", path.string());
    if (!EscapeTomlStrings(path)) {
      g_config_load_state = ConfigLoadState::kInvalid;
      REXLOG_ERROR("dbz3: could not repair the settings, original preserved: {}", path.string());
      return;
    }
    g_config_load_state = ConfigLoadState::kRepaired;
    REXLOG_INFO("dbz3: user settings repaired at {}", path.string());
  } else if (g_config_load_state != ConfigLoadState::kRepaired &&
             g_config_load_state != ConfigLoadState::kInvalid) {
    // Keep the "repaired"/"invalid" notice: LoadUserSettings runs twice per boot
    // (path setup, then pre-setup) and the second pass already sees the fixed
    // file, so unconditionally writing kOk would swallow the message.
    g_config_load_state = ConfigLoadState::kOk;
  }
  rex::cvar::LoadConfig(path);
  REXLOG_INFO("dbz3: user settings loaded from {}", path.string());
  if (!REXCVAR_GET(dbz3_input_glyphs_v2) && REXCVAR_GET(dbz3_input_glyphs) == "xbox") REXCVAR_SET(dbz3_input_glyphs, "auto");
  // Quality presets were added after earlier releases: an existing toml that
  // does not mention dbz3_quality_preset belongs to a user who already set up
  // their options manually, so default it to "manual" (never auto-apply and
  // change their current setup). Fresh installs (no toml) keep the "auto"
  // default and get GPU-appropriate defaults on first run.
  if (!rex::cvar::HasNonDefaultValue("dbz3_quality_preset")) {
    REXLOG_INFO("dbz3: existing user settings have no quality preset -> using 'manual'");
    REXCVAR_SET(dbz3_quality_preset, "manual");
  }
}

// 22/11 (1.5.7): what someone who updates by unzipping over the old version needs, once per version change.
// 1) Defaults: SaveConfig rewrites every key already in dbz3_user.toml even when it equals the default, so an old
//    default stays pinned forever. res/datos/defaults_historial.toml (tools/defaults_historial.py) lists, per
//    published version, the cvars whose default changed; if the user's value is exactly that old default (they never
//    chose another one), it moves to the new default. A value the user picked is never touched.
// 2) Files that no longer belong to the game (res/datos/obsoletos_actualizacion.txt, one relative path per line):
//    they are moved to _respaldo_actualizacion/<previous version>/, never deleted.
// Coming from <=1.5.6 there is no record (dbz3_version_previa empty): assume 1.5.6, the last published one.
static std::string NormaCvar(std::string s) {
  char* fin = nullptr;
  const double d = std::strtod(s.c_str(), &fin);
  if (!s.empty() && fin && *fin == '\0') {   // number: 1, 1.0 and 1.000000 are the same value
    char b[64];
    std::snprintf(b, sizeof(b), "%.6g", d);
    return b;
  }
  return s;
}

static bool ApartarObsoletos(const std::filesystem::path& datos, const std::string& prev, int& movidos) {
  namespace fs = std::filesystem;
  const auto lista = datos / "obsoletos_actualizacion.txt";
  std::error_code ec;
  if (!fs::exists(lista, ec)) return !ec;  // Optional on native builds.
  if (prev.empty() || prev == "." || prev.find("..") != std::string::npos ||
      prev.find_first_of("/\\:") != std::string::npos) return false;
  std::ifstream in(lista);
  if (!in) return false;
  const fs::path raiz = rex::filesystem::GetExecutableFolder();
  for (std::string l; std::getline(in, l);) {
    while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
    if (l.rfind("\xEF\xBB\xBF", 0) == 0) l.erase(0, 3);
    if (l.empty() || l[0] == '#') continue;
    const auto rel = fs::u8path(l);
    if (rel.has_root_path() || l.find("..") != std::string::npos || l.find(':') != std::string::npos) {
      REXLOG_WARN("dbz3 actualizar: ruta no valida en la lista de obsoletos: {}", l);
      return false;
    }
    const auto src = raiz / rel;
    const bool exists = fs::exists(src, ec);
    if (ec) return false;
    if (!exists) continue;
    if (fs::exists(raiz / "res" / "conversion" / rel, ec)) continue;
    if (ec) return false;
    // Keep every previous backup, including when a partial update is retried.
    fs::path dst;
    for (unsigned k = 1; k <= 100; ++k) {
      const auto version = k == 1 ? prev : prev + "_" + std::to_string(k);
      dst = raiz / "_respaldo_actualizacion" / version / rel;
      const bool taken = fs::exists(dst, ec);
      if (ec || !taken) break;
      if (k == 100) ec = std::make_error_code(std::errc::file_exists);
    }
    if (!ec) fs::create_directories(dst.parent_path(), ec);
    if (!ec) fs::rename(src, dst, ec);
    if (ec) {
      REXLOG_WARN("dbz3 actualizar: no se pudo apartar {} ({})", l, ec.message());
      return false;
    }
    ++movidos;
  }
  return !in.bad();
}

static bool g_migration_pending = false;
bool MigrationPending() { return g_migration_pending; }

void MigrarTrasActualizar() {   // main.cpp, once, after LoadUserSettings (with the log already open)
  if (g_config_load_state == ConfigLoadState::kMissing) {
    // Fresh install: nothing to migrate. Record the version (saved with the first settings write) or the second start
    // would take it for an update from 1.5.6 and move away the packages downloaded in the first one.
    std::string v = dbz3::launcher::CurrentVersion();
    if (v.size() > 2 && v.compare(v.size() - 2, 2, ".0") == 0) v.resize(v.size() - 2);
    REXCVAR_SET(dbz3_version_previa, v);
    return;
  }
  if (g_config_load_state != ConfigLoadState::kOk && g_config_load_state != ConfigLoadState::kRepaired) return;
  std::string cur = dbz3::launcher::CurrentVersion();
  if (cur.size() > 2 && cur.compare(cur.size() - 2, 2, ".0") == 0) cur.resize(cur.size() - 2);   // 1.5.7.0 -> 1.5.7 (tag name)
  std::string prev = REXCVAR_GET(dbz3_version_previa);
  REXLOG_INFO("dbz3 actualizar: version {} (anterior: {})", cur, prev.empty() ? "sin registro" : prev);
  if (cur.empty() || prev == cur) return;
  if (prev.empty()) prev = "1.5.6";
  const auto datos = rex::filesystem::GetExecutableFolder() / "res" / "datos";
  int movidos = 0, ajustes = 0;
  // Do not advance the version or rewrite defaults on a partial migration.
  // Already moved entries are absent on the next launch, so retry is safe.
  g_migration_pending = !ApartarObsoletos(datos, prev, movidos);
  if (g_migration_pending) {
    REXLOG_WARN("dbz3 actualizar: migracion pendiente desde {}, se reintentara al iniciar", prev);
    return;
  }
  try {
    const auto t = toml::parse_file((datos / "defaults_historial.toml").string());
    if (const auto* tabla = t[prev].as_table()) {
      for (const auto& [k, v] : *tabla) {
        const std::string nombre(k.str());
        const auto viejo = v.value<std::string>();
        if (!viejo || !rex::cvar::HasNonDefaultValue(nombre)) continue;
        if (NormaCvar(rex::cvar::GetFlagByName(nombre)) != NormaCvar(*viejo)) continue;   // the user chose it: keep
        rex::cvar::ResetToDefault(nombre);
        ++ajustes;
        REXLOG_INFO("dbz3 actualizar: {} tenia el valor de serie de la {} ({}) -> nuevo valor de serie {}", nombre, prev,
                    *viejo, rex::cvar::GetFlagByName(nombre));
      }
    }
  } catch (const std::exception& e) {
    REXLOG_WARN("dbz3 actualizar: sin historial de valores de serie ({})", e.what());
  }
  // The 0 in the file was written by main.cpp on its own in older versions, not chosen: weak PCs get the CPU saving back.
  if (HilosUtiles() <= 4 && rex::cvar::GetFlagByName("dbz3_espera_dormir_us") == "0") {
    rex::cvar::ResetToDefault("dbz3_espera_dormir_us");
    ++ajustes;
  }
  REXLOG_INFO("dbz3 actualizar: {} -> {}: {} ajustes al nuevo valor de serie, {} archivos viejos apartados", prev, cur,
              ajustes, movidos);
  REXCVAR_SET(dbz3_version_previa, cur);
  SaveUserSettings();   // persist now: a run that never closes the launcher must not migrate again (and undo a later choice)
}

ConfigLoadState LastConfigLoadState() { return g_config_load_state; }

bool SettingsWriteFailed() { return g_settings_write_blocked.load() || g_settings_write_failed.load(); }

static bool WriteUserSettings() {
  static std::mutex writing;
  std::lock_guard lock(writing);
  if (g_settings_write_blocked) {
    REXLOG_WARN("dbz3: guardado omitido para conservar ajustes sin respaldo");
    return false;
  }
  // Persist the friendly dbz3_* cvars plus the derived SDK cvars the user
  // controls (draw_resolution_scale_x/y). SaveConfig writes all modified
  // cvars; ensure the SDK scale is kept in sync with the friendly option.
  rex::cvar::SetFlagByName("draw_resolution_scale_x", std::to_string(EffectiveRenderScale()));
  rex::cvar::SetFlagByName("draw_resolution_scale_y", std::to_string(EffectiveRenderScale()));
  REXCVAR_SET(dbz3_input_glyphs_v2, true);
  const auto path = UserSettingsPath();
  settings_file::Snapshot original;
  settings_file::Transaction txn;
  if (!settings_file::Read(path, original) || !txn.Begin(path)) return false;
  auto input = original.bytes;
  if (!ValidToml(input)) {
    // Solo se puede regenerar el mismo archivo inválido del que se comprobó
    // el respaldo al arrancar. No descartar una edición ajena sobre la marcha.
    if (!HasBackup(original)) return false;
    input.clear();
  }
  if (input.empty()) input = "# Auto-generated cvar configuration\n";
  std::string rendered;
  if (!txn.Render(std::move(input), [](const auto& temp) { rex::cvar::SaveConfig(temp); }, rendered)) return false;
  const auto normalized = NormalizedToml(rendered);
  if (!ValidToml(normalized) || !txn.Commit(path, original, normalized)) return false;
  REXLOG_INFO("dbz3: user settings saved to {}", path.string());
  return true;
}

static bool TrySaveUserSettings() {
  const bool saved = WriteUserSettings();
  g_settings_write_failed = !saved;
  return saved;
}

void SaveUserSettings() {
  if (!TrySaveUserSettings()) REXLOG_ERROR("dbz3: no se pudieron guardar los ajustes, se conserva el original");
}

std::string RepairInstallation() {
  std::string report;
  auto line = [&](const std::string& s) {
    report += s;
    report += '\n';
    REXLOG_INFO("dbz3 repair: {}", s);
  };
  line(i18n::T("[OK] Reparacion del launcher iniciada", "[OK] Launcher repair started"));
  bool missing_required = false;      // falta una DLL imprescindible
  bool settings_quarantined = false;  // los ajustes ilegibles se apartaron

  // 1. User settings: quarantine an unreadable file, then write a clean one.
  bool settings_ok_to_write = true;
  const auto settings_path = UserSettingsPath();
  if (std::filesystem::exists(settings_path)) {
    bool parses = TomlParses(settings_path);
    if (!parses) {
      if (PreserveSettings(settings_path)) {
        EscapeTomlStrings(settings_path);
        parses = TomlParses(settings_path);
      } else {
        settings_ok_to_write = false;
        g_settings_write_blocked = true;
        line(i18n::T("[!] No se pudo respaldar: se conservan los ajustes originales",
                     "[!] Backup failed: the original settings are kept"));
      }
    }
    if (!parses && settings_ok_to_write) {
      std::error_code ec;
      std::filesystem::path quarantine = settings_path.string() + ".invalid";
      unsigned suffix = 0;
      while (std::filesystem::exists(quarantine, ec) && !ec) {
        quarantine = settings_path.string() + ".invalid." + std::to_string(++suffix);
      }
      if (!ec) std::filesystem::rename(settings_path, quarantine, ec);
      if (ec) {
        settings_ok_to_write = false;
        g_settings_write_blocked = true;
        line(std::string(i18n::T("[!] No se pudo apartar el archivo de ajustes: ",
                                "[!] Could not move the settings file aside: ")) + ec.message());
      } else {
        settings_quarantined = true;
        line(std::string(i18n::T("[i] Archivo de ajustes ilegible apartado en: ",
                                "[i] Unreadable settings file moved to: ")) + quarantine.string());
      }
    }
  }
  if (settings_ok_to_write) {
    g_settings_write_blocked = false;
    if (TrySaveUserSettings()) {
      line(std::string(i18n::T("[i] Ajustes guardados en: ", "[i] Settings saved to: ")) + settings_path.string());
    } else {
      line(i18n::T("No se han guardado los ajustes. Comprueba el espacio libre, los permisos y si otra aplicación usa el archivo.",
                   "Settings were not saved. Check free space, permissions and whether another app is using the file."));
    }
  }

  // 2. Runtime DLLs next to the executable.
  const auto exe_dir = rex::filesystem::GetExecutableFolder();
  struct DllCheck {
    const char* name;
    bool required;
  };
  const DllCheck dlls[] = {
#ifdef _WIN32
      {"rexruntime.dll", true},
      {"rexgpu-xenos.dll", true},
      {"amd_fidelityfx_dx12.dll", false},
#elif defined(__APPLE__)
      {"librexruntime.dylib", true},
      {"librexgpu-xenos.dylib", true},
#else
      {"librexruntime.so", true},
      {"librexgpu-xenos.so", true},
#endif
  };
  for (const DllCheck& d : dlls) {
    const auto file = exe_dir / d.name;
    std::error_code ec;
    const bool exists = std::filesystem::exists(file, ec);
    if (exists && std::filesystem::is_regular_file(file, ec)) {
      const auto size = std::filesystem::file_size(file, ec);
      if (ec || size == 0) {
        missing_required = missing_required || d.required;
        line(std::string("[!] ") + d.name + i18n::T(" no se puede leer (0 bytes)", " cannot be read (0 bytes)"));
      } else {
        line(std::string("[OK] ") + d.name + " (" + std::to_string(size) + " B)");
      }
    } else {
      missing_required = missing_required || d.required;
      line(std::string(d.required ? i18n::T("[!] FALTA ", "[!] MISSING ")
                                   : i18n::T("[i] No encontrado (opcional): ", "[i] Not found (optional): ")) + d.name);
    }
  }

  // 3. SDL controller mappings (only used by the SDL backend).
  if (std::filesystem::exists(exe_dir / "gamecontrollerdb.txt")) {
    line(i18n::T("[OK] gamecontrollerdb.txt presente", "[OK] gamecontrollerdb.txt present"));
  } else {
    line(i18n::T("[i] gamecontrollerdb.txt no encontrado (solo afecta al backend SDL)",
                 "[i] gamecontrollerdb.txt not found (only matters for the SDL backend)"));
  }

  // 4. User-data folder (saves, xex/iso caches).
  const auto data_root = UserDataRoot();
  std::error_code ec;
  std::filesystem::create_directories(data_root, ec);
  line(std::string(ec ? "[!] " : "[OK] ") + i18n::T("Datos de usuario: ", "User data: ") + data_root.string() +
       (UserDataIsPortable() ? " (portable)" : i18n::T(" (fuera del ejecutable)", " (outside the game folder)")));

  line(i18n::T("[OK] Reparacion completada.", "[OK] Repair finished."));

  // Primero, en una frase, lo que entiende un jugador y que hacer; la lista de comprobaciones va
  // detras de una linea en blanco (el launcher la pliega en "Detalle tecnico").
  std::string summary;
  if (missing_required) {
#ifdef _WIN32
    summary = i18n::T("Falta una parte del juego (archivos .dll). Descomprime otra vez el zip completo del "
                      "juego en una carpeta nueva y copia ahí tus carpetas mods y user_data (tus partidas).",
                      "A part of the game is missing (.dll files). Unzip the full game package again into a "
                      "new folder and copy your mods and user_data folders (your saves) there.");
#else   // Linux (#62): el paquete es un .tar.gz con bibliotecas .so junto a dbz3
    summary = i18n::T("Falta una parte del juego (bibliotecas .so junto a dbz3). Extrae otra vez el paquete "
                      ".tar.gz completo en una carpeta nueva y copia ahí tus carpetas mods y user_data (tus partidas).",
                      "A part of the game is missing (.so libraries next to dbz3). Extract the full .tar.gz package "
                      "again into a new folder and copy your mods and user_data folders (your saves) there.");
#endif
  } else if (!settings_ok_to_write) {
    summary = i18n::T("No se pudo arreglar el archivo de ajustes: puede que la carpeta del juego sea de solo "
                      "lectura. Mueve el juego a una carpeta tuya (por ejemplo, Documentos) y vuelve a "
                      "pulsar «Reparar instalación».",
                      "The settings file could not be fixed: the game folder may be read-only. Move the game "
                      "to a folder of your own (for example, Documents) and press 'Repair install' again.");
  } else if (settings_quarantined) {
    summary = i18n::T("Tus ajustes estaban dañados: se han apartado (no se borran) y ahora se usan los de "
                      "fábrica. Ya puedes jugar.",
                      "Your settings were damaged: they were moved aside (not deleted) and the defaults are "
                      "now in use. You can play now.");
  } else {
    summary = i18n::T("Todo en orden: los archivos del juego están completos y tus ajustes se han guardado "
                      "de nuevo. No se ha tocado ninguna partida ni ningún mod.",
                      "All good: the game files are complete and your settings were saved again. No save "
                      "or mod was touched.");
  }
  return summary + "\n\n" + report;
}

int32_t ResolutionScale() { return REXCVAR_GET(dbz3_resolution_scale); }

void SetResolutionScale(int32_t scale) { REXCVAR_SET(dbz3_resolution_scale, scale); }

int32_t Language() { return REXCVAR_GET(dbz3_language); }

bool JapaneseUiOnly() { return Language() == 2 && Region() == "eu"; }

int32_t GuestLanguage() { return JapaneseUiOnly() ? 1 : Language(); }

int32_t UiLanguage() { return REXCVAR_GET(dbz3_ui_language) == "pt" ? 9 : Language(); }

void SetLanguage(int32_t xbox_language_id) {
  REXCVAR_SET(dbz3_ui_language, std::string(xbox_language_id == 9 ? "pt" : ""));
  REXCVAR_SET(dbz3_language, xbox_language_id == 9 ? 1 : xbox_language_id);   // portugues: el juego, en ingles
}

const char* LanguageName(int32_t xbox_language_id) {
  switch (xbox_language_id) {
    case 1:  return "English";
    case 2:  return "Japanese";
    case 3:  return "German";
    case 4:  return "French";
    case 5:  return "Spanish";
    case 6:  return "Italian";
    case 9:  return "Portuguese (Brazil)";
    default: return "English";
  }
}

std::string Region() { return REXCVAR_GET(dbz3_region); }

int HilosUtiles() {
#if REX_PLATFORM_WIN32
  DWORD_PTR mia = 0, sistema = 0;
  if (GetProcessAffinityMask(GetCurrentProcess(), &mia, &sistema) && mia) return std::popcount(uint64_t(mia));
#endif
  return std::max(1, int(std::thread::hardware_concurrency()));
}

void SetRegion(const std::string& region) { REXCVAR_SET(dbz3_region, region); }

std::string ResolveRegion(const std::filesystem::path& root) {
  const std::string sel = Region();
  if (root.empty()) {
    return sel;
  }
  if (std::filesystem::is_directory(root / sel)) {
    return sel;
  }
  // The selected folder is missing (e.g. EU-only data with the default "us").
  // Prefer whichever of us/eu actually exists. "eu" first so an EU-only folder
  // does not accidentally stay "us" when both are absent.
  if (std::filesystem::is_directory(root / "eu")) return "eu";
  if (std::filesystem::is_directory(root / "us")) return "us";
  return sel;
}

std::string GameDirOverride() { return REXCVAR_GET(dbz3_game_dir); }

void SetGameDirOverride(const std::string& path) { REXCVAR_SET(dbz3_game_dir, path); }

bool IsValidGameDataDir(const std::filesystem::path& root) {
  if (std::filesystem::is_directory(root / "us") ||
      std::filesystem::is_directory(root / "eu") ||
      std::filesystem::is_regular_file(root / "default.xex")) {
    return true;
  }
  // Retail disc dumps keep Budokai 3 inside DBZ3/ (next to the HD Collection's
  // own default.xex menu) and extracted copies often keep the original name, so
  // accept every layout the boot resolver can work with.
  const std::filesystem::path dirs[] = {root / "DBZ3", root / "assets",
                                        root / "assets" / "DBZ3"};
  for (const auto& dir : dirs) {
    if (std::filesystem::is_directory(dir / "us") ||
        std::filesystem::is_directory(dir / "eu")) {
      return true;
    }
  }
  const std::filesystem::path xexes[] = {root / "yae3_xenon.xex",
                                         root / "yae3_xenon_eu.xex",
                                         root / "DBZ3" / "yae3_xenon.xex",
                                         root / "DBZ3" / "yae3_xenon_eu.xex",
                                         root / "assets" / "default.xex"};
  for (const auto& xex : xexes) {
    if (XexIsExpected(ClassifyXexFile(xex))) {
      return true;
    }
  }
  return false;
}

std::string IsoPath() { return REXCVAR_GET(dbz3_iso_path); }

void SetIsoPath(const std::string& path) { REXCVAR_SET(dbz3_iso_path, path); }

bool IsIsoMode() {
  const std::string p = IsoPath();
  return !p.empty() && std::filesystem::is_regular_file(p);
}

std::filesystem::path FindIsoInDir(const std::filesystem::path& dir) {
  std::error_code ec;
  if (!std::filesystem::is_directory(dir, ec)) {
    return {};
  }
  for (auto [it_1, iec_1] = std::pair{std::filesystem::directory_iterator(dir, ec), std::error_code{}}; !iec_1 && it_1 != std::filesystem::directory_iterator(); it_1.increment(iec_1)) {
    const auto& entry = *it_1;
    if (entry.is_regular_file() && IsValidIso(entry.path())) return entry.path();
  }
  return {};
}

// Imagen de disco de Xbox 360 con cualquier extension (o sin ella: Windows oculta las extensiones):
// se mira la marca del disco en los mismos sitios que el lector (disc_image_device.cpp).
bool IsValidIso(const std::filesystem::path& iso) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(iso, ec)) {
    return false;
  }
  std::string ext = iso.extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  // tambien un .iso: uno de PS2 o a medio descargar no se da por bueno (el juego callaba el fallo)
  (void)ext;
  if (std::filesystem::file_size(iso, ec) < (256u << 20) || ec) return false;
  std::ifstream f(iso, std::ios::binary);
  for (const uint64_t off : {0x00000000ull, 0x0000FB20ull, 0x00020600ull, 0x02080000ull, 0x0FD90000ull}) {
    char magic[20] = {};
    if (f.seekg(std::streamoff(off + 32 * 2048)) && f.read(magic, 20) && std::memcmp(magic, "MICROSOFT*XBOX*MEDIA", 20) == 0) {
      return true;
    }
    f.clear();
  }
  return false;
}

// Portable MD5 (RFC 1321), public-domain style. Used to fingerprint the ~4.9MB
// XEX so CheckDefaultXex can tell the US/NA executable from the EU/PAL one
// without depending on Windows CryptoAPI (keeps the launcher buildable on Linux).
namespace {

struct Md5Digest {
  static constexpr uint32_t kK[64] = {
      0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a,
      0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be,
      0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340,
      0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
      0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8,
      0x676f02d9, 0x8d2a4c8a, 0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c,
      0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa,
      0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
      0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92,
      0xffeff47d, 0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1,
      0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391,
  };
  static constexpr int kS[64] = {
      7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
      5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
      4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
      6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21,
  };

  uint32_t a0 = 0x67452301, b0 = 0xefcdab89, c0 = 0x98badcfe, d0 = 0x10325476;
  uint8_t block[64] = {};
  size_t block_len = 0;
  uint64_t total_bytes = 0;

  static uint32_t Rot(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }
  static uint32_t F(uint32_t x, uint32_t y, uint32_t z) { return (x & y) | (~x & z); }
  static uint32_t G(uint32_t x, uint32_t y, uint32_t z) { return (x & z) | (y & ~z); }
  static uint32_t H(uint32_t x, uint32_t y, uint32_t z) { return x ^ y ^ z; }
  static uint32_t I(uint32_t x, uint32_t y, uint32_t z) { return y ^ (x | ~z); }

  void ProcessBlock(const uint8_t* p) {
    uint32_t m[16];
    for (int i = 0; i < 16; ++i) {
      m[i] = uint32_t(p[i * 4]) | (uint32_t(p[i * 4 + 1]) << 8) |
             (uint32_t(p[i * 4 + 2]) << 16) | (uint32_t(p[i * 4 + 3]) << 24);
    }
    uint32_t a = a0, b = b0, c = c0, d = d0;
    for (int i = 0; i < 64; ++i) {
      const int round = i / 16;
      const int j = i % 16;
      const uint32_t mi = (round == 0) ? uint32_t(j)
                         : (round == 1) ? uint32_t((5 * j + 1) & 15)
                         : (round == 2) ? uint32_t((3 * j + 5) & 15)
                         : uint32_t((7 * j) & 15);
      const uint32_t f = (round == 0) ? F(b, c, d)
                       : (round == 1) ? G(b, c, d)
                       : (round == 2) ? H(b, c, d)
                       : I(b, c, d);
      a += f + m[mi] + kK[i];
      a = Rot(a, kS[i]);
      a += b;
      const uint32_t tmp = a;
      a = d;
      d = c;
      c = b;
      b = tmp;
    }
    a0 += a;
    b0 += b;
    c0 += c;
    d0 += d;
  }

 public:
  void Update(const uint8_t* data, size_t len) {
    total_bytes += len;
    while (len > 0) {
      const size_t take = std::min(len, sizeof(block) - block_len);
      std::memcpy(block + block_len, data, take);
      block_len += take;
      data += take;
      len -= take;
      if (block_len == sizeof(block)) {
        ProcessBlock(block);
        block_len = 0;
      }
    }
  }
  void Final(uint8_t out[16]) {
    const uint64_t bit_len = total_bytes * 8;
    uint8_t pad = 0x80;
    Update(&pad, 1);
    uint8_t zero = 0;
    while (block_len != 56) {
      Update(&zero, 1);
    }
    for (int i = 0; i < 8; ++i) {
      const uint8_t byte = static_cast<uint8_t>(bit_len >> (8 * i));
      Update(&byte, 1);
    }
    const uint32_t words[4] = {a0, b0, c0, d0};
    for (int i = 0; i < 4; ++i) {
      out[i * 4 + 0] = static_cast<uint8_t>(words[i]);
      out[i * 4 + 1] = static_cast<uint8_t>(words[i] >> 8);
      out[i * 4 + 2] = static_cast<uint8_t>(words[i] >> 16);
      out[i * 4 + 3] = static_cast<uint8_t>(words[i] >> 24);
    }
  }
};

// Read the XEX2 entry-point address from the (unencrypted) optional header.
// The market variant keeps a fixed entry point even across minor re-prints or
// re-dumps of the same region, so this identifies US vs EU when the MD5 does
// not match a known hash (modified bytes, different pressing, decrypted dump).
// Returns 0 when the file is not a readable XEX2.
uint32_t ReadXexEntryPoint(const std::filesystem::path& xex) {
  std::ifstream f(xex, std::ios::binary);
  if (!f) return 0;
  uint8_t hdr[0x18 + 16 * 8] = {};
  f.read(reinterpret_cast<char*>(hdr), sizeof(hdr));
  if (f.gcount() < 0x18) return 0;
  if (std::memcmp(hdr, "XEX2", 4) != 0) return 0;
  auto be32 = [](const uint8_t* p) -> uint32_t {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
  };
  const uint32_t count = be32(hdr + 0x14);
  if (count > 16) return 0;  // the retail XEX has 14-15 optional headers
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* e = hdr + 0x18 + i * 8;
    if (be32(e) == 0x00010100) {  // XEX_HEADER_ENTRY_POINT
      return be32(e + 4);
    }
  }
  return 0;
}

}  // namespace

namespace {

// MD5 of a file as 32 uppercase hex characters. Empty string on failure.
std::string FileMd5Hex(const std::filesystem::path& file) {
  Md5Digest md5;
  std::ifstream f(file, std::ios::binary);
  if (!f) return {};
  uint8_t buf[65536];
  while (f) {
    f.read(reinterpret_cast<char*>(buf), sizeof(buf));
    const std::streamsize n = f.gcount();
    if (n > 0) {
      md5.Update(buf, static_cast<size_t>(n));
    }
  }
  uint8_t digest[16];
  md5.Final(digest);
  std::string hex;
  hex.reserve(32);
  for (size_t i = 0; i < sizeof(digest); ++i) {
    char tmp[3];
    snprintf(tmp, sizeof(tmp), "%02X", digest[i]);
    hex += tmp;
  }
  return hex;
}

// Retail executable sizes (bytes). Checked before hashing so a hunt over a
// whole disc dump never reads a 4.9MB file unless it is a plausible candidate.
constexpr uintmax_t kSizeDbz3 = 4890624;    // yae3_xenon.xex / yae3_xenon_eu.xex
constexpr uintmax_t kSizeDbz1 = 4464640;    // DBZ1's own executable (other port)
constexpr uintmax_t kSizeHdMenu = 3317760;  // HD Collection menu (disc root default.xex)

}  // namespace

XexStatus ClassifyXexFile(const std::filesystem::path& xex) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(xex, ec)) return XexStatus::kMissing;
  const uintmax_t size = std::filesystem::file_size(xex, ec);

  // Cache by (path, size, mtime) so the per-frame banner does not re-hash the
  // ~4.9MB executable every frame.
  static std::string cached_path;
  static uintmax_t cached_size = 0;
  static std::filesystem::file_time_type cached_mtime{};
  static XexStatus cached_status = XexStatus::kUnknown;
  const auto mtime = std::filesystem::last_write_time(xex, ec);
  if (cached_path == xex.string() && cached_size == size && cached_mtime == mtime) {
    return cached_status;
  }

  // The retail disc files are fixed: every US/NA copy hashes A53E..., every
  // EU/PAL copy C37E... (the raw bytes are encrypted with the region's key).
  // DBZ Budokai HD Collection (the DBZ1 sister project) ships the SAME
  // executable for both US and EU (5A6A..., 4464640 B). It is recognized here
  // so the launcher can tell the user "this is the DBZ1 game, use its launcher"
  // instead of letting the DBZ3 core crash on a foreign executable. The disc's
  // root default.xex is the HD Collection's own menu (3317760 B), which this
  // core cannot boot either (it is a different program, not Budokai 3).
  static constexpr char kUsMd5[] = "A53E324B5D2A65EBCBF648E4F85A7271";
  static constexpr char kEuMd5[] = "C37EB979B762DA0AB5B8C9BA8037CE4E";
  static constexpr char kDbz1Md5[] = "5A6AB28A4911851FCA955B5925CDFEBB";
  XexStatus status = XexStatus::kUnknown;
  if (size == kSizeDbz3 || size == kSizeDbz1 || size == kSizeHdMenu) {
    const std::string hex = FileMd5Hex(xex);
    if (hex == kUsMd5) {
      status = XexStatus::kUs;
    } else if (hex == kEuMd5) {
      status = XexStatus::kEu;
    } else if (hex == kDbz1Md5) {
      status = XexStatus::kDbz1;
    } else if (size == kSizeHdMenu) {
      status = XexStatus::kHdMenu;
    }
  }

  // Fallback for a modified/re-pressed/decrypted dump whose MD5 is unknown: the
  // US/NA and EU/PAL executables keep distinct XEX entry points, which survive
  // minor edits. Without this, a valid copy of the wrong variant would be left
  // as kUnknown and the dual core would silently pick the US image config (the
  // default branch of ResolveImageInfo), booting an EU exe with US code -> the
  // guest exits with "No function registered at <addr>".
  if (status == XexStatus::kUnknown && size != kSizeDbz1 && size != kSizeHdMenu) {
    const uint32_t entry = ReadXexEntryPoint(xex);
    if (entry == 0x8221DDB0u) {
      status = XexStatus::kUs;
    } else if (entry == 0x8221C570u) {
      status = XexStatus::kEu;
    } else if (entry == 0x820D54A8u || entry == 0x820D54C8u) {
      // Entry point observed for the HD Collection's menu: booting it with this
      // core reports "No function registered at 820D54A8/820D54C8" (it is the
      // disc's root default.xex, not Budokai 3).
      status = XexStatus::kHdMenu;
    }
  }

  cached_path = xex.string();
  cached_size = size;
  cached_mtime = mtime;
  cached_status = status;
  return status;
}

XexStatus CheckDefaultXex(const std::filesystem::path& root) {
  return ClassifyXexFile(root / "default.xex");
}

const char* XexStatusLabel(XexStatus status) {
  switch (status) {
    case XexStatus::kMissing: return "missing";
    case XexStatus::kUs: return "US/NA Budokai 3";
    case XexStatus::kEu: return "EU/PAL Budokai 3";
    case XexStatus::kUnknown: return "unrecognized executable";
    case XexStatus::kDbz1: return "DBZ1 executable";
    case XexStatus::kHdMenu: return "HD Collection menu";
  }
  return "unrecognized executable";
}

bool GameExecutable::usable() const { return XexIsExpected(status); }

namespace {

bool HasXexExtension(const std::filesystem::path& p) {
  std::string ext = p.extension().string();
  for (char& c : ext) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return ext == ".xex";
}

bool IsRegionFolderName(const std::filesystem::path& p) {
  const auto name = p.filename().string();
  return name == "us" || name == "eu";
}

// The asset folder that belongs to `xex`: the folder that directly contains
// us/ or eu/. On a retail disc that is DBZ3/ (right next to the executable); in
// other layouts it is often one level up (assets/) or one level down.
std::filesystem::path DataRootFor(const std::filesystem::path& xex) {
  std::error_code ec;
  const auto dir = xex.parent_path();
  if (std::filesystem::is_directory(dir / "us", ec) ||
      std::filesystem::is_directory(dir / "eu", ec)) {
    return dir;
  }
  const std::filesystem::path candidates[] = {
      dir.parent_path(),
      dir / "assets",
      dir.parent_path() / "assets",
      dir / "DBZ3",
      dir.parent_path() / "DBZ3",
  };
  for (const auto& cand : candidates) {
    if (cand.empty()) continue;
    if (std::filesystem::is_directory(cand / "us", ec) ||
        std::filesystem::is_directory(cand / "eu", ec)) {
      return cand;
    }
  }
  return dir;
}

// Directories that never hold the executable and can be enormous (the AFS asset
// folders alone are ~1.5GB), so the hunt never descends into them.
bool SkipDir(const std::filesystem::path& dir) {
  const auto name = dir.filename().string();
  static const char* kSkip[] = {"us",          "eu",        "mods",        "mods_archivo",
                                "_archivo_mods", "user_data", "logs",      "cache",
                                "iso_cache",   "xex_cache", "shaders",     "metadata",
                                "System Volume Information", "$RECYCLE.BIN"};
  for (const char* s : kSkip) {
    if (name == s) return true;
  }
  return false;
}

}  // namespace

GameExecutable FindGameExecutable(const std::vector<std::filesystem::path>& roots) {
  std::error_code ec;
  GameExecutable best;
  GameExecutable fallback;
  int visited_dirs = 0;
  static constexpr int kMaxDirs = 4000;

  auto record = [&](const std::filesystem::path& xex) -> bool {
    if (!HasXexExtension(xex)) return false;
    const XexStatus st = ClassifyXexFile(xex);
    if (st == XexStatus::kMissing) return false;
    if (XexIsExpected(st)) {
      if (best.xex.empty()) {
        best.xex = xex;
        best.status = st;
        best.data_root = DataRootFor(xex);
        best.found_hint = xex.filename().string();
      }
      return true;  // bootable: stop hunting
    }
    // Recognized but not bootable by this core (DBZ1 / the HD Collection menu /
    // an unknown build): remembered only to explain the failure to the user.
    if (fallback.xex.empty()) {
      fallback.xex = xex;
      fallback.status = st;
      fallback.data_root = DataRootFor(xex);
      fallback.found_hint = xex.filename().string();
    }
    return false;
  };

  // Conventional spots: the folder itself, DBZ3/ (retail disc), assets/ and
  // assets/DBZ3/ (extracted release layouts).
  static const char* kNames[] = {"default.xex", "yae3_xenon.xex", "yae3_xenon_eu.xex"};
  auto scan_flat = [&](const std::filesystem::path& dir) {
    if (dir.empty()) return false;
    for (const char* n : kNames) {
      if (record(dir / n)) return true;
    }
    return false;
  };

  // Bounded recursive hunt (depth <= 3) for the executable under any other
  // name/location the user may have ended up with.
  std::function<bool(const std::filesystem::path&, int)> scan_deep =
      [&](const std::filesystem::path& dir, int depth) -> bool {
    if (depth > 3 || visited_dirs >= kMaxDirs) return false;
    if (!std::filesystem::is_directory(dir, ec)) return false;
    ++visited_dirs;
    std::vector<std::filesystem::path> subdirs;
    for (auto [it_2, iec_2] = std::pair{std::filesystem::directory_iterator(dir, ec), std::error_code{}}; !iec_2 && it_2 != std::filesystem::directory_iterator(); it_2.increment(iec_2)) {
    const auto& entry = *it_2;
      if (entry.is_directory(ec)) {
        if (!SkipDir(entry.path())) subdirs.push_back(entry.path());
      } else if (entry.is_regular_file(ec)) {
        if (record(entry.path())) return true;
      }
    }
    for (const auto& sub : subdirs) {
      if (scan_deep(sub, depth + 1)) return true;
    }
    return false;
  };

  // The FIRST root is the folder the launcher actually points at (or the data
  // folder it resolved): that one gets the bounded recursive hunt, so a dump the
  // user dropped a level or two deeper is still found. The remaining roots are
  // only probed at the conventional spots - recursing over a parent folder could
  // otherwise pick up an unrelated copy of the game from elsewhere on the disk.
  for (size_t i = 0; i < roots.size(); ++i) {
    const auto& root = roots[i];
    if (root.empty() || !std::filesystem::is_directory(root, ec)) continue;
    REXLOG_INFO("FindGameExecutable: searching {}", root.string());
    if (scan_flat(root)) break;
    if (scan_flat(root / "DBZ3")) break;
    if (scan_flat(root / "assets")) break;
    if (scan_flat(root / "assets" / "DBZ3")) break;
    if (i == 0 && scan_deep(root, 0)) break;
  }

  if (!best.xex.empty()) {
    REXLOG_INFO("FindGameExecutable: found {} ({}) at {} -> data root {}",
                best.found_hint, XexStatusLabel(best.status), best.xex.string(),
                best.data_root.string());
    return best;
  }
  if (!fallback.xex.empty()) {
    REXLOG_WARN("FindGameExecutable: only found {} ({}) at {} - not bootable by this core",
                fallback.found_hint, XexStatusLabel(fallback.status),
                fallback.xex.string());
    return fallback;
  }
  REXLOG_INFO("FindGameExecutable: no executable found");
  return {};
}

std::filesystem::path EnsureXexCache(const std::filesystem::path& exe,
                                     const std::filesystem::path& cache_dir) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(exe, ec)) {
    return {};
  }
  const auto dst = cache_dir / "default.xex";
  const auto stamp = cache_dir / "source.stamp";

  // Identity of the source executable: absolute path + size + mtime. Only the
  // executable is ever copied (few MB): the AFS assets stay where they are.
  const auto exe_abs = std::filesystem::absolute(exe, ec).string();
  const auto exe_size = std::filesystem::file_size(exe, ec);
  const auto exe_mtime = static_cast<long long>(
      std::filesystem::last_write_time(exe, ec).time_since_epoch().count());
  const std::string want = exe_abs + "\n" + std::to_string(exe_size) + "\n" +
                           std::to_string(exe_mtime) + "\n";

  std::string have;
  if (std::filesystem::is_regular_file(dst, ec) &&
      std::filesystem::is_regular_file(stamp, ec)) {
    std::ifstream in(stamp, std::ios::binary);
    if (in) {
      have.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
  }
  if (have != want || ClassifyXexFile(dst) != ClassifyXexFile(exe)) {
    std::filesystem::create_directories(cache_dir, ec);
    REXLOG_INFO("EnsureXexCache: copying {} -> {}", exe.string(), dst.string());
    std::filesystem::copy_file(exe, dst, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) {
      REXLOG_ERROR("EnsureXexCache: copy failed for {}: {}", exe.string(), ec.message());
      return {};
    }
    std::ofstream out(stamp, std::ios::binary | std::ios::trunc);
    if (out) {
      out << want;
    }
  }
  return std::filesystem::is_regular_file(dst, ec) ? dst : std::filesystem::path{};
}

namespace {

// Read `path` (guest path inside the disc image, e.g. "default.xex") from the
// ISO via the SDK's GDFX reader. Returns the file bytes on success.
bool ReadFileFromIso(const std::filesystem::path& iso, const char* path,
                     std::vector<uint8_t>& out) {
  rex::filesystem::DiscImageDevice device("\\Device\\IsoProbe", iso);
  if (!device.Initialize()) {
    return false;
  }
  rex::filesystem::Entry* entry = device.ResolvePath(path);
  if (!entry) {
    return false;
  }
  rex::filesystem::File* file = nullptr;
  if (XFAILED(entry->Open(rex::filesystem::FileAccess::kGenericRead, &file)) || !file) {
    return false;
  }
  const size_t size = entry->size();
  out.resize(size);
  size_t got = 0;
  const auto status = file->ReadSync({out.data(), size}, 0, &got);
  delete file;
  return XSUCCEEDED(status) && got == size;
}

}  // namespace

namespace {

bool WriteBytesToFile(const std::filesystem::path& path, const std::vector<uint8_t>& bytes) {
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  f.write(reinterpret_cast<const char*>(bytes.data()),
          static_cast<std::streamsize>(bytes.size()));
  f.close();
  return f.good();
}

}  // namespace

bool ExtractGameXexFromIso(const std::filesystem::path& iso,
                           const std::filesystem::path& dst,
                           std::string* out_source) {
  if (out_source) out_source->clear();
  // A repacked image keeps Budokai 3 as the root default.xex, while a RETAIL HD
  // Collection disc keeps it at DBZ3/yae3_xenon.xex (its root default.xex is the
  // collection's own menu, which this core cannot boot). Try the known spots and
  // keep the first that really is this port's executable.
  static const char* kCandidates[] = {
      "default.xex",
      "DBZ3/yae3_xenon.xex",
      "DBZ3/yae3_xenon_eu.xex",
      "yae3_xenon.xex",
      "yae3_xenon_eu.xex",
      "DBZ3/default.xex",
  };

  // Each candidate is classified from its OWN temporary file: the classifier
  // caches by path+size+mtime, and rewriting the same path could be mistaken for
  // the previously classified file.
  const auto scratch = dst.parent_path() / "candidates";
  std::filesystem::path last_bytes_path;
  std::string last_source;

  for (const char* cand : kCandidates) {
    std::vector<uint8_t> bytes;
    if (!ReadFileFromIso(iso, cand, bytes) || bytes.empty()) continue;
    const auto temp = scratch / std::filesystem::path(cand).filename();
    if (!WriteBytesToFile(temp, bytes)) continue;
    last_bytes_path = temp;
    last_source = cand;

    const auto status = ClassifyXexFile(temp);
    if (XexIsExpected(status)) {
      std::error_code ec;
      std::filesystem::copy_file(temp, dst, std::filesystem::copy_options::overwrite_existing, ec);
      if (ec) {
        REXLOG_ERROR("ExtractGameXexFromIso: could not stage {}: {}", cand, ec.message());
        return false;
      }
      if (out_source) *out_source = cand;
      REXLOG_INFO("ExtractGameXexFromIso: using '{}' ({})", cand, XexStatusLabel(status));
      return true;
    }
    REXLOG_INFO("ExtractGameXexFromIso: '{}' is {} - not bootable, trying next", cand,
                XexStatusLabel(status));
  }

  // Nothing bootable: keep the last readable candidate so the launcher can still
  // tell the user what the disc contains (the HD Collection menu, DBZ1, ...).
  if (!last_bytes_path.empty()) {
    std::error_code ec;
    std::filesystem::copy_file(last_bytes_path, dst,
                               std::filesystem::copy_options::overwrite_existing, ec);
    if (out_source) *out_source = last_source;
    REXLOG_WARN("ExtractGameXexFromIso: no bootable Budokai 3 executable in {} (kept '{}')",
                iso.string(), last_source);
  }
  return false;
}

bool ExtractDefaultXexFromIso(const std::filesystem::path& iso,
                              const std::filesystem::path& dst) {
  return ExtractGameXexFromIso(iso, dst, nullptr);
}

std::string IsoXexSourcePath() {
  const auto stamp = UserDataRoot() / "iso_cache" / "source.stamp";
  std::ifstream in(stamp, std::ios::binary);
  if (!in) return {};
  std::string line;
  std::string last;
  while (std::getline(in, line)) {
    last = line;
  }
  return last;
}

bool EnsureIsoXexCache(const std::filesystem::path& iso,
                       const std::filesystem::path& cache_dir) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(iso, ec)) {
    return false;
  }
  const auto xex_dst = cache_dir / "default.xex";
  const auto stamp = cache_dir / "source.stamp";

  // Identity of the disc the cache must match: absolute path + size + mtime.
  const auto iso_abs = std::filesystem::absolute(iso, ec).string();
  const auto iso_size = std::filesystem::file_size(iso, ec);
  const auto iso_mtime =
      static_cast<long long>(std::filesystem::last_write_time(iso, ec).time_since_epoch().count());
  const std::string identity = iso_abs + "\n" + std::to_string(iso_size) + "\n" +
                               std::to_string(iso_mtime) + "\n";

  // The stamp's 4th line records which file inside the image provided the
  // executable (e.g. "DBZ3/yae3_xenon.xex" for a retail disc). A stamp written
  // by an older build has only three lines and no source: re-extract once so the
  // retail layout (and the DBZ3 prefix it needs) is picked up.
  std::string have_raw;
  if (std::filesystem::is_regular_file(xex_dst, ec) &&
      std::filesystem::is_regular_file(stamp, ec)) {
    std::ifstream in(stamp, std::ios::binary);
    if (in) {
      have_raw.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
  }
  std::vector<std::string> have;
  {
    size_t start = 0;
    while (start <= have_raw.size()) {
      const size_t pos = have_raw.find('\n', start);
      if (pos == std::string::npos) {
        if (start < have_raw.size()) have.push_back(have_raw.substr(start));
        break;
      }
      have.push_back(have_raw.substr(start, pos - start));
      start = pos + 1;
    }
  }
  const bool have_identity =
      have.size() >= 3 && (have[0] + "\n" + have[1] + "\n" + have[2] + "\n") == identity;
  const bool have_source = have.size() >= 4 && !have[3].empty();

  if (!have_identity || !have_source) {
    // The cached xex belongs to another disc (or is missing): re-extract so the
    // region detection matches the executable the runtime will actually run.
    REXLOG_INFO("EnsureIsoXexCache: (re)extracting the executable from {}", iso.string());
    std::string source;
    const bool bootable = ExtractGameXexFromIso(iso, xex_dst, &source);
    // A disc without a bootable executable still gets its cache written so the
    // launcher can report what it is (HD Collection menu / DBZ1 / unknown).
    if (std::filesystem::is_regular_file(xex_dst, ec)) {
      std::ofstream out(stamp, std::ios::binary | std::ios::trunc);
      if (out) {
        out << identity << source << "\n";
      }
    }
    (void)bootable;
  }
  return std::filesystem::is_regular_file(xex_dst, ec);
}

// --- ISO + mods: copia de los .afs (ver settings.h) ---------------------------------------------------------------
std::filesystem::path IsoDataCacheDir() { return UserDataRoot() / "iso_datos"; }

namespace {

std::string Lower(std::string s) {
  for (char& c : s) c = char(std::tolower(uint8_t(c)));
  return s;
}

// Identidad de la ISO actual (ruta + tamano + fecha), como el sello del xex.
std::string IsoIdentity() {
  std::error_code ec;
  const std::filesystem::path iso = std::filesystem::u8path(IsoPath());
  if (!std::filesystem::is_regular_file(iso, ec)) return {};
  const auto size = std::filesystem::file_size(iso, ec);
  const auto mtime =
      static_cast<long long>(std::filesystem::last_write_time(iso, ec).time_since_epoch().count());
  return rex::path_to_utf8(std::filesystem::absolute(iso, ec)) + "\n" + std::to_string(size) + "\n" +
         std::to_string(mtime) + "\n";
}

// Archivos que nombran los mods activos: mods/<mod>/<x> y mods/<mod>/us|eu/<x> (mismas reglas que el runtime:
// fuera "<mod>.disabled", el marcador ".disabled" y lo que empieza por '.').
std::set<std::string> ModTouchedNames() {
  std::set<std::string> out;
  std::error_code ec;
  const std::filesystem::path root = rex::filesystem::AfsModsRoot();
  for (auto it = std::filesystem::directory_iterator(root, ec); !ec && it != std::filesystem::directory_iterator();
       it.increment(ec)) {
    const std::string mod = Lower(rex::path_to_utf8(it->path().filename()));
    std::error_code fec;
    if (!it->is_directory(fec) || mod.empty() || mod[0] == '.' ||
        (mod.size() > 9 && mod.compare(mod.size() - 9, 9, ".disabled") == 0) ||
        std::filesystem::exists(it->path() / ".disabled", fec)) {
      continue;
    }
    for (const std::filesystem::path& dir : {it->path(), it->path() / "us", it->path() / "eu"}) {
      for (auto f = std::filesystem::directory_iterator(dir, fec); !fec && f != std::filesystem::directory_iterator();
           f.increment(fec)) {
        out.insert(Lower(rex::path_to_utf8(f->path().filename())));
      }
    }
  }
  return out;
}

struct IsoCopy {
  rex::filesystem::Entry* entry;
  std::filesystem::path rel;   // dentro de IsoDataCacheDir(): <region>/<archivo> o <archivo>
};

// Lo que se copia: los .afs (menos las voces adx_*, 650 MB cada una, salvo `voices`: el montaje de personajes nuevos
// lee sus tablas) y lo que nombre un mod activo, de la raiz de Budokai 3 (DBZ3\ en el disco original) y de la carpeta de la region elegida.
void IsoCopyList(rex::filesystem::DiscImageDevice& dev, std::vector<IsoCopy>& out, bool voices) {
  rex::filesystem::Entry* root = dev.ResolvePath("");
  if (!root) return;
  if (auto* d = root->GetChild("DBZ3"); d && (d->GetChild("us") || d->GetChild("eu"))) root = d;
  const std::string region = Region() == "eu" ? "eu" : "us";
  const std::set<std::string> names = ModTouchedNames();
  auto pick = [&](rex::filesystem::Entry* dir, const std::filesystem::path& rel) {
    for (const auto& c : dir->children()) {
      if (c->attributes() & rex::filesystem::kFileAttributeDirectory) continue;
      const std::string n = Lower(c->name());
      const bool afs = n.size() > 4 && n.compare(n.size() - 4, 4, ".afs") == 0 && (voices || n.rfind("adx_", 0) != 0);
      if (afs || names.count(n)) out.push_back({c.get(), rel / std::filesystem::u8path(c->name())});
    }
  };
  pick(root, {});
  if (auto* r = root->GetChild(region)) pick(r, region);
}

}  // namespace

bool IsoDataCacheValid() {
  const std::string id = IsoIdentity();
  if (id.empty()) return false;
  std::ifstream in(IsoDataCacheDir() / "iso.stamp", std::ios::binary);
  const std::string have((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  return have == id;
}

long long IsoDataPending(bool voices) {
  rex::filesystem::DiscImageDevice dev("\\Device\\IsoDatos", std::filesystem::u8path(IsoPath()));
  if (!dev.Initialize()) return -1;
  std::vector<IsoCopy> list;
  IsoCopyList(dev, list, voices);
  const bool valid = IsoDataCacheValid();
  long long pending = 0;
  std::error_code ec;
  for (const IsoCopy& c : list) {
    const auto p = IsoDataCacheDir() / c.rel;
    if (!valid || !std::filesystem::is_regular_file(p, ec) || std::filesystem::file_size(p, ec) != c.entry->size()) {
      pending += (long long)c.entry->size();
    }
  }
  return pending;
}

bool PrepareIsoData(bool voices, std::atomic<int>* progress, std::string* error) {
  auto fail = [&](std::string msg) {
    REXLOG_WARN("dbz3: ISO + mods: {}", msg);
    if (error) *error = std::move(msg);
    return false;
  };
  const std::filesystem::path iso = std::filesystem::u8path(IsoPath());
  rex::filesystem::DiscImageDevice dev("\\Device\\IsoDatos", iso);
  if (!dev.Initialize()) return fail(i18n::T("no se pudo leer la ISO", "the ISO could not be read"));
  std::vector<IsoCopy> list;
  IsoCopyList(dev, list, voices);
  if (list.empty()) return fail(i18n::T("la ISO no tiene los datos de Budokai 3", "the ISO has no Budokai 3 data"));
  const std::filesystem::path dir = IsoDataCacheDir();
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  const bool valid = IsoDataCacheValid();
  std::vector<const IsoCopy*> todo;
  unsigned long long total = 0, done = 0;
  for (const IsoCopy& c : list) {
    const auto p = dir / c.rel;
    if (!valid || !std::filesystem::is_regular_file(p, ec) || std::filesystem::file_size(p, ec) != c.entry->size()) {
      todo.push_back(&c);
      total += c.entry->size();
    }
  }
  if (todo.empty()) return true;
  const auto space = std::filesystem::space(dir, ec);
  if (!ec && space.available < total + (64ull << 20)) {
    char buf[200];
    std::snprintf(buf, sizeof(buf), i18n::T("falta espacio: hacen falta %.1f GB libres en el disco del juego",
                                            "not enough space: %.1f GB free are needed on the game's drive"),
                  double(total) / (1024.0 * 1024.0 * 1024.0));
    return fail(buf);
  }
  // mientras se copia, el sello no vale (otra ISO a medias no puede pasar por la de antes)
  { std::ofstream(dir / "iso.stamp", std::ios::binary | std::ios::trunc); }
  REXLOG_INFO("dbz3: ISO + mods: copiando {} archivos ({} MB) a {}", todo.size(), total >> 20, rex::path_to_utf8(dir));
  std::vector<uint8_t> buf(8u << 20);
  for (const IsoCopy* c : todo) {
    const auto dst = dir / c->rel;
    auto part = dst;
    part += ".part";
    std::filesystem::create_directories(dst.parent_path(), ec);
    rex::filesystem::File* file = nullptr;
    if (XFAILED(c->entry->Open(rex::filesystem::FileAccess::kGenericRead, &file)) || !file) {
      return fail(std::string(i18n::T("no se pudo abrir ", "could not open ")) + rex::path_to_utf8(c->rel));
    }
    std::ofstream out(part, std::ios::binary | std::ios::trunc);
    bool ok = bool(out);
    for (size_t off = 0, size = c->entry->size(); ok && off < size;) {
      size_t got = 0;
      const size_t n = std::min(buf.size(), size - off);
      ok = XSUCCEEDED(file->ReadSync({buf.data(), n}, off, &got)) && got == n;
      if (ok) out.write(reinterpret_cast<const char*>(buf.data()), std::streamsize(n));
      ok = ok && out.good();
      off += n;
      done += n;
      if (progress && total) progress->store(int(done * 1000 / total));
    }
    delete file;
    out.close();
    if (!ok || !out.good()) {
      std::filesystem::remove(part, ec);
      return fail(std::string(i18n::T("no se pudo copiar ", "could not copy ")) + rex::path_to_utf8(c->rel) +
                  i18n::T(" (revisa el espacio libre)", " (check the free space)"));
    }
    std::filesystem::rename(part, dst, ec);   // reemplaza la copia vieja de esta misma cache
    if (ec) return fail(std::string(i18n::T("no se pudo guardar ", "could not save ")) + rex::path_to_utf8(c->rel));
  }
  std::ofstream(dir / "iso.stamp", std::ios::binary | std::ios::trunc) << IsoIdentity();
  if (progress) progress->store(1000);
  REXLOG_INFO("dbz3: ISO + mods: listo ({} MB)", total >> 20);
  return true;
}

std::filesystem::path XexCacheDir() {
  // Lives with the rest of the user data (portable unless the exe folder is not
  // writable, see UserDataRoot).
  return UserDataRoot() / "xex_cache";
}

bool BootSource::usable() const { return XexIsExpected(status) && !xex.empty(); }

namespace {
BootSource g_boot_source;
#if defined(DBZ3_DUAL_REGION)
XexStatus loaded_image = XexStatus::kMissing;
std::string loaded_disc;

XexStatus FolderRegion(const std::filesystem::path& root) {
  if (root.empty()) return XexStatus::kMissing;
  const auto region = ResolveRegion(root);
  std::error_code ec;
  if ((region == "eu" || region == "us") && std::filesystem::is_directory(root / region, ec))
    return region == "eu" ? XexStatus::kEu : XexStatus::kUs;
  return XexStatus::kMissing;
}
#endif
}  // namespace

#if defined(DBZ3_DUAL_REGION)
void RememberBootImage(XexStatus status) {
  loaded_image = status;
  loaded_disc = IsIsoMode() ? IsoPath() : "";
}

LaunchChange CheckLaunchSource(const std::filesystem::path& root) {
  if (IsIsoMode())
    return IsoPath() == loaded_disc ? LaunchChange::kReady : LaunchChange::kRestart;
  const auto requested = FolderRegion(root);
  auto available = CurrentBootSource().status;
  if (available != requested && requested != XexStatus::kMissing) {
    const auto canonical = CheckDefaultXex(root);
    if (canonical == requested || !RegionalSibling(root, requested, canonical, ClassifyXexFile).xex.empty())
      available = requested;
  }
  return CheckLaunchRegion(loaded_image, requested, available, !loaded_disc.empty());
}
#endif

const BootSource& CurrentBootSource() { return g_boot_source; }
void SetCurrentBootSource(const BootSource& source) { g_boot_source = source; }

BootSource ResolveBootSource(const std::filesystem::path& data_root,
                             const std::vector<std::filesystem::path>& extra_roots,
                             const std::filesystem::path& cache_dir) {
  BootSource src;
  src.data_root = data_root;

  // 1) The canonical spot: <data_root>/default.xex. When it already is a real
  //    Budokai 3 executable nothing has to be staged and the game folder is
  //    served as-is (the documented layout).
  const auto canonical = data_root / "default.xex";
  const XexStatus canonical_status = ClassifyXexFile(canonical);
  GameExecutable preferred;
#if defined(DBZ3_DUAL_REGION)
  if (!IsIsoMode())
    preferred = RegionalSibling(data_root, FolderRegion(data_root), canonical_status, ClassifyXexFile);
#endif
  if (XexIsExpected(canonical_status) && preferred.xex.empty()) {
    src.xex = canonical;
    src.status = canonical_status;
    src.note = std::string(XexStatusLabel(canonical_status)) + " (default.xex)";
    REXLOG_INFO("ResolveBootSource: canonical {} -> {}", canonical.string(), src.note);
    return src;
  }
  REXLOG_INFO("ResolveBootSource: {} is {} - hunting for the real executable",
              canonical.string(), XexStatusLabel(canonical_status));

  // 2) Hunt for the real executable around the data folder: the retail disc
  //    keeps it as DBZ3/yae3_xenon.xex, dumps often as yae3_xenon.xex, and the
  //    user may have nested it somewhere else.
  // The data folder goes first: it gets the recursive hunt (see
  // FindGameExecutable), the extra roots are only probed at the usual spots.
  std::vector<std::filesystem::path> roots;
  roots.push_back(data_root);
  for (const auto& extra : extra_roots) {
    roots.push_back(extra);
  }
  const GameExecutable found = preferred.xex.empty() ? FindGameExecutable(roots) : preferred;
  if (found.usable()) {
    // The drive can serve it directly when it is already named default.xex at
    // the mount root.
    if (found.xex == canonical) {
      src.xex = canonical;
      src.status = found.status;
      src.note = std::string(XexStatusLabel(found.status)) + " (default.xex)";
      return src;
    }
    const auto staged = EnsureXexCache(found.xex, cache_dir);
    if (!staged.empty() && ClassifyXexFile(staged) == found.status) {
      src.xex = staged;
      src.status = found.status;
      src.redirect_default_xex = true;
      src.note = found.found_hint + " -> default.xex";
      if (!found.data_root.empty() && std::filesystem::is_directory(found.data_root)) {
        src.data_root = found.data_root;
      }
      REXLOG_INFO("ResolveBootSource: {} ({}) staged at {}; game data root {}",
                  found.xex.string(), XexStatusLabel(found.status), staged.string(),
                  src.data_root.string());
      return src;
    }
    src.status = found.status;
    src.note = "found " + found.found_hint + " but could not stage it";
    REXLOG_ERROR("ResolveBootSource: {}", src.note);
    return src;
  }

  // 3) Nothing bootable anywhere: keep whatever is at the canonical spot so the
  //    launcher can tell the user exactly what it is (DBZ1 / HD menu / unknown).
  src.xex = canonical;
  src.status = canonical_status;
  src.note = XexStatusLabel(canonical_status);
  REXLOG_WARN("ResolveBootSource: no bootable Budokai 3 executable found (canonical: {})",
              src.note);
  return src;
}

std::filesystem::path LatestLogPath() {
  const auto logs_dir = rex::filesystem::GetExecutableFolder() / "logs";
  if (!std::filesystem::is_directory(logs_dir)) return {};
  std::filesystem::path newest;
  std::filesystem::file_time_type newest_time{};
  std::error_code ec;
  for (auto [it_3, iec_3] = std::pair{std::filesystem::directory_iterator(logs_dir, ec), std::error_code{}}; !iec_3 && it_3 != std::filesystem::directory_iterator(); it_3.increment(iec_3)) {
    const auto& entry = *it_3;
    std::error_code fec;
    if (!entry.is_regular_file(fec)) continue;
    if (entry.path().extension() != ".log") continue;
    const auto t = entry.last_write_time(fec);
    if (fec) continue;
    if (newest.empty() || t > newest_time) {
      newest = entry.path();
      newest_time = t;
    }
  }
  return newest;
}

// v1.4.1: DRED (diagnostico de "device removed") deja de ir siempre encendido: sus
// breadcrumbs y el seguimiento de page faults tienen coste en cada lista de comandos
// y en cada recurso creado, y desde que se activo por defecto (v1.3.0) llegaron los
// reportes de bajones en equipos potentes. Ahora se arma solo para la sesion
// siguiente a un fallo de la GPU (la sesion anterior registro "D3D12 device
// removed"), que es justo cuando hace falta el informe. Un `d3d12_dred = true`
// puesto a mano en el toml se respeta.
// Final del registro de la sesion anterior (256 KB), vacio si no lo hay.
static std::string PreviousSessionLogTail() {
  const auto logs_dir = rex::filesystem::GetExecutableFolder() / "logs";
  std::error_code ec;
  if (!std::filesystem::is_directory(logs_dir, ec)) return {};
  // La sesion actual ya ha creado su log (el mas reciente): mirar el anterior.
  std::vector<std::pair<std::filesystem::file_time_type, std::filesystem::path>> logs;
  for (auto [it_4, iec_4] = std::pair{std::filesystem::directory_iterator(logs_dir, ec), std::error_code{}}; !iec_4 && it_4 != std::filesystem::directory_iterator(); it_4.increment(iec_4)) {
    const auto& entry = *it_4;
    if (entry.is_regular_file(ec) && entry.path().extension() == ".log") {
      logs.emplace_back(entry.last_write_time(ec), entry.path());
    }
  }
  if (logs.size() < 2) return {};
  std::sort(logs.begin(), logs.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  std::ifstream in(logs[1].second, std::ios::binary);
  if (!in) return {};
  in.seekg(0, std::ios::end);
  const std::streamoff size = in.tellg();
  if (size <= 0) return {};
  const std::streamoff tail = std::min<std::streamoff>(size, 256 * 1024);
  in.seekg(size - tail);
  std::string text(static_cast<size_t>(tail), '\0');
  in.read(text.data(), tail);
  return text;
}

void ArmGpuCrashDiagnostics() {
  const std::string previous = PreviousSessionLogTail();
#if REX_PLATFORM_WIN32
  // The actual adapter and any late SDK override are known only in the GPU
  // plugin. Do not infer the crashing adapter from the largest VRAM value.
  if (previous.find("D3D12 device removed:") != std::string::npos && graphics_compat.enabled) {
    REXLOG_WARN("dbz3 compat: perdida D3D12 en el registro anterior, consultar DRED");
  }
#endif
  if (rex::cvar::GetFlagSource("d3d12_dred") != rex::cvar::Source::kDefault) return;
  if (previous.find("D3D12 device removed:") != std::string::npos) {
    rex::cvar::SetFlagByName("d3d12_dred", "true");
    REXLOG_INFO("dbz3: la sesion anterior perdio la GPU (device removed): DRED activado para esta "
                "sesion");
  }
}

std::string FullscreenMode() { return REXCVAR_GET(dbz3_fullscreen_mode); }
void SetFullscreenMode(const std::string& mode) { REXCVAR_SET(dbz3_fullscreen_mode, mode); }

bool VsyncEnabled() { return REXCVAR_GET(dbz3_vsync); }
void SetVsyncEnabled(bool enabled) { REXCVAR_SET(dbz3_vsync, enabled); }

bool LowResEnabled() { return REXCVAR_GET(dbz3_low_res); }
void SetLowResEnabled(bool enabled) { REXCVAR_SET(dbz3_low_res, enabled); }
int32_t LowRenderHeight() { return REXCVAR_GET(dbz3_low_render); }
void SetLowRenderHeight(int32_t height) { REXCVAR_SET(dbz3_low_render, height); }
bool VrrEnabled() { return REXCVAR_GET(dbz3_vrr); }
void SetVrrEnabled(bool enabled) { REXCVAR_SET(dbz3_vrr, enabled); }

bool VideosHd() { return REXCVAR_GET(dbz3_videos_hd); }
void SetVideosHd(bool on) { REXCVAR_SET(dbz3_videos_hd, on); }
std::string VideosHdUrl() { return REXCVAR_GET(dbz3_videos_hd_url); }

bool CacXv2Piezas() { return REXCVAR_GET(dbz3_cac_xv2); }
void SetCacXv2Piezas(bool enabled) { REXCVAR_SET(dbz3_cac_xv2, enabled); }
bool LauncherKitButton() { return REXCVAR_GET(dbz3_launcher_kit); }

// Xenoverse 2: carpeta elegida por el jugador (vacia = autodeteccion). data.cpk manda; DBZ3_XENO2_CPK sigue mandando
// sobre todo (compat con pruebas). Al encontrarlo se exporta DBZ3_XENO2_CPK para que xv2_leer.py use el mismo.
namespace {
std::string g_xv2_cache;
bool g_xv2_cache_ok = false;
bool g_xv2_env_nuestro = false;   // DBZ3_XENO2_CPK exportada por nosotros (no cuenta como orden del usuario)
bool EnvDelUsuario() { const char* e = std::getenv("DBZ3_XENO2_CPK"); return e && *e && !g_xv2_env_nuestro; }
std::filesystem::path Xv2CpkEnCarpeta(const std::filesystem::path& d) {
  namespace fs = std::filesystem;
  std::error_code ec;
  for (const fs::path& c : {d / "cpk" / "data.cpk", d / "data.cpk", d / "DB Xenoverse 2" / "cpk" / "data.cpk"})
    if (!d.empty() && fs::is_regular_file(c, ec)) return c;
  return {};
}
std::filesystem::path Xv2Buscar() {
  namespace fs = std::filesystem;
  if (EnvDelUsuario()) {
    const char* e = std::getenv("DBZ3_XENO2_CPK");
    std::error_code ec;
    return fs::is_regular_file(fs::u8path(e), ec) ? fs::u8path(e) : fs::path{};
  }
  const std::string elegida = REXCVAR_GET(dbz3_xv2_dir);
  if (!elegida.empty()) {
    // Una eleccion explicita nunca cae silenciosamente en otra instalacion.
    return Xv2CpkEnCarpeta(fs::u8path(elegida));
  }
  std::vector<fs::path> steams;   // carpetas de instalacion de Steam: registro + sitios habituales
#if REX_PLATFORM_WIN32
  for (const wchar_t* sub : {L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"SOFTWARE\\Valve\\Steam"}) {
    wchar_t buf[MAX_PATH] = {};
    DWORD n = sizeof(buf);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, sub, L"InstallPath", RRF_RT_REG_SZ, nullptr, buf, &n) == ERROR_SUCCESS)
      steams.emplace_back(buf);
  }
  {
    wchar_t buf[MAX_PATH] = {};
    DWORD n = sizeof(buf);
    if (RegGetValueW(HKEY_CURRENT_USER, L"SOFTWARE\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, buf, &n) ==
        ERROR_SUCCESS)
      steams.emplace_back(buf);
  }
#endif
  steams.emplace_back("C:/Program Files (x86)/Steam");
  steams.emplace_back("C:/Program Files/Steam");
  std::vector<fs::path> bases;
  for (char d = 'C'; d <= 'Z'; ++d) {
    bases.emplace_back(std::string(1, d) + ":/SteamLibrary");
    bases.emplace_back(std::string(1, d) + ":/Steam");
  }
  bases.insert(bases.end(), steams.begin(), steams.end());
  // Tambien Steam instalado fuera de Program Files puede declarar otras bibliotecas.
  const auto lectores = bases;
  for (const fs::path& st : lectores) {
    std::ifstream f(st / "steamapps" / "libraryfolders.vdf");
    std::string linea;
    while (std::getline(f, linea)) {
      const auto p = linea.find("\"path\"");
      if (p == std::string::npos) continue;
      const auto a = linea.find('"', p + 6), z = linea.find('"', a + 1);
      if (a == std::string::npos || z == std::string::npos) continue;
      std::string r = linea.substr(a + 1, z - a - 1);
      for (size_t i = 0; (i = r.find("\\\\", i)) != std::string::npos; ++i) r.erase(i, 1);   // vdf duplica las barras
      bases.push_back(fs::u8path(r));
    }
  }
  for (const fs::path& b : bases) {
    const fs::path c = Xv2CpkEnCarpeta(b / "steamapps" / "common" / "DB Xenoverse 2");
    if (!c.empty()) return c;
  }
  return {};
}
}  // namespace

std::string Xv2Cpk() {
  if (!g_xv2_cache_ok) {
    { auto u = Xv2Buscar().u8string(); g_xv2_cache.assign(u.begin(), u.end()); }
    g_xv2_cache_ok = true;
    if (!EnvDelUsuario()) {
      // Si una carpeta guardada desaparece, los lectores tampoco deben autodetectar otra.
      std::string source = g_xv2_cache;
      if (source.empty() && !Xv2Carpeta().empty())
        source = rex::path_to_utf8(std::filesystem::u8path(Xv2Carpeta()) / "cpk" / "data.cpk");
#if REX_PLATFORM_WIN32
      _putenv_s("DBZ3_XENO2_CPK", source.c_str());
      SetEnvironmentVariableW(L"DBZ3_XENO2_CPK", source.empty() ? nullptr : std::filesystem::u8path(source).c_str());
#else
      if (source.empty()) unsetenv("DBZ3_XENO2_CPK");
      else setenv("DBZ3_XENO2_CPK", source.c_str(), 1);
#endif
      g_xv2_env_nuestro = true;
    }
  }
  return g_xv2_cache;
}
bool Xv2Instalado() { return !Xv2Cpk().empty(); }
std::string Xv2Version() {
  std::string version;
  const std::string cpk = Xv2Cpk();
  if (cpk.empty()) return version;
  auto root = std::filesystem::u8path(cpk).parent_path();
  if (root.filename() == "cpk") root = root.parent_path();
#if REX_PLATFORM_WIN32
  const auto exe = root / "bin" / "DBXV2.exe";
  DWORD ignored = 0;
  const DWORD size = GetFileVersionInfoSizeW(exe.c_str(), &ignored);
  if (size > 0 && size < 1024 * 1024) {
    std::vector<char> bytes(size);
    VS_FIXEDFILEINFO* info = nullptr;
    UINT count = 0;
    if (GetFileVersionInfoW(exe.c_str(), 0, size, bytes.data()) &&
        VerQueryValueW(bytes.data(), L"\\", reinterpret_cast<void**>(&info), &count) &&
        count >= sizeof(VS_FIXEDFILEINFO) && info->dwSignature == 0xFEEF04BD) {
      version = std::to_string(HIWORD(info->dwFileVersionMS)) + "." +
                std::to_string(LOWORD(info->dwFileVersionMS)) + "." +
                std::to_string(HIWORD(info->dwFileVersionLS)) + "." +
                std::to_string(LOWORD(info->dwFileVersionLS));
    }
  }
#endif
  if (version.empty()) {
    std::ifstream f(root.parent_path().parent_path() / "appmanifest_454650.acf");
    std::string line;
    while (std::getline(f, line)) {
      const auto p = line.find("\"buildid\"");
      if (p == std::string::npos) continue;
      const auto a = line.find('"', p + 9);
      const auto z = a == std::string::npos ? a : line.find('"', a + 1);
      if (a != std::string::npos && z != std::string::npos)
        version = "Steam build " + line.substr(a + 1, z - a - 1);
      break;
    }
  }
  return version;   // vacio = version no declarada, nunca una version inventada
}
std::string Xv2Carpeta() { return REXCVAR_GET(dbz3_xv2_dir); }
bool Xv2CarpetaValida(const std::string& dir) { return !Xv2CpkEnCarpeta(std::filesystem::u8path(dir)).empty(); }
void SetXv2Carpeta(const std::string& dir) {
  REXCVAR_SET(dbz3_xv2_dir, dir);
  RefreshXv2();
}
void RefreshXv2() {
  g_xv2_cache_ok = false;
#if REX_PLATFORM_WIN32
  if (g_xv2_env_nuestro) _putenv_s("DBZ3_XENO2_CPK", "");   // se recalcula (y se re-exporta) en la siguiente consulta
#else
  if (g_xv2_env_nuestro) unsetenv("DBZ3_XENO2_CPK");
#endif
  g_xv2_env_nuestro = false;
  (void)Xv2Cpk();
}

std::string ModProfile() { return REXCVAR_GET(dbz3_mod_profile); }
void SetModProfile(const std::string& name) { REXCVAR_SET(dbz3_mod_profile, name); }

int32_t FrameCap() { return REXCVAR_GET(dbz3_frame_cap); }
void SetFrameCap(int32_t cap) { REXCVAR_SET(dbz3_frame_cap, cap); }

double DetectRefreshRate() {
#if REX_PLATFORM_WIN32
  DEVMODEW dm{};
  dm.dmSize = sizeof(dm);
  const HWND hwnd = static_cast<HWND>(dbz3::g_hwnd.load());
  MONITORINFOEXW monitor{};
  monitor.cbSize = sizeof(monitor);
  if (hwnd && !GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor)) return 0.0;
  if (EnumDisplaySettingsW(hwnd ? monitor.szDevice : nullptr, ENUM_CURRENT_SETTINGS, &dm)) {
    const DWORD hz = dm.dmDisplayFrequency;
    if (hz >= 30 && hz <= 500) {
      return static_cast<double>(hz);
    }
  }
#endif
  return 0.0;  // unknown -> caller falls back to 60.0
}

int32_t SafeFrameCap(int32_t requested) {
  // Never let the cap stall the presenter: anything below ~15 FPS would make
  // the game feel hung, and anything absurd (> 1000) is invalid. 0 = uncapped.
  if (requested == 0) {
    return 0;
  }
  if (requested < 15) {
    return 15;
  }
  if (requested > 1000) {
    return 1000;
  }
  return requested;
}

// Pick a frame cap that duplicates the guest content evenly on the current
// display: the highest exact divisor of the monitor refresh rate that is <=
// `requested` (and >= 15). This removes judder deterministically on any panel,
// VRR or not. Falls back to `requested` when the monitor is unknown.
int32_t RefreshRateCleanCap(int32_t requested) {
  if (requested == 0) {
    return 0;
  }
  const double hz = DetectRefreshRate();
  const int hz_int = static_cast<int>(hz + 0.5);
  if (hz_int < 30) {
    // Monitor unknown -> keep the requested cap (SafeFrameCap already validated).
    return requested;
  }
  // Look for the largest divisor of the refresh rate that is <= requested.
  int best = 0;
  for (int d = std::min(requested, hz_int); d >= 15; --d) {
    if (hz_int % d == 0) {
      best = d;
      break;
    }
  }
  // A divisor was found (hz_int itself always divides hz_int, and hz_int >= 30
  // > 15, so the loop never leaves best == 0 for valid inputs).
  return best != 0 ? best : requested;
}

bool Native2xMsaa() { return REXCVAR_GET(dbz3_native_2x_msaa); }
void SetNative2xMsaa(bool enabled) { REXCVAR_SET(dbz3_native_2x_msaa, enabled); }
int32_t AnisotropicOverride() { return REXCVAR_GET(dbz3_anisotropic); }

void SetAnisotropicOverride(int32_t level) { REXCVAR_SET(dbz3_anisotropic, level); }

int32_t HdTextures() { return REXCVAR_GET(dbz3_hd_textures); }

void SetHdTextures(int32_t factor) { REXCVAR_SET(dbz3_hd_textures, factor); }

// Suppress the extra passes without deleting the user's manual values.
static bool LightImage() {
  const auto preset = QualityPreset();
  return (preset == "auto" || preset == "performance") && AnisotropicOverride() == 0 &&
         ResolutionScale() == 1 && !Native2xMsaa() && PresentEffect() == "bilinear";
}

int32_t HdTexturesEffective() {
  if (LightImage()) return 1;
  // Solo el modo Automatico (el recomendado por defecto) limita por memoria:
  // en Personalizado manda lo que el usuario eligio (la UI le avisa).
  const int32_t requested = HdTextures();
  if (QualityPreset() != "auto") {
    return requested;
  }
  return SafeHdTextureFactor(requested);
}

int32_t HdTextureMaxTexels() { return REXCVAR_GET(dbz3_hd_texture_max_texels); }

void SetHdTextureMaxTexels(int32_t texels) {
  REXCVAR_SET(dbz3_hd_texture_max_texels, texels);
}

// #82: the Linux build has no FidelityFX (REXGLUE_ENABLE_FIDELITYFX=OFF) and its SDK only accepts
// present_effect=bilinear; the saved "fsr" (the default) was forwarded and rejected with a warning.
std::string PresentEffect() {
#if REX_PLATFORM_WIN32
  return REXCVAR_GET(dbz3_present_effect);
#else
  return "bilinear";
#endif
}
void SetPresentEffect(const std::string& effect) { REXCVAR_SET(dbz3_present_effect, effect); }

std::string FsrQualityMode() { return REXCVAR_GET(dbz3_fsr_quality); }
std::string FsrRender() { return REXCVAR_GET(dbz3_fsr_render); }
void SetFsrRender(const std::string& mode) { REXCVAR_SET(dbz3_fsr_render, mode); }
void SetFsrQualityMode(const std::string& mode) { REXCVAR_SET(dbz3_fsr_quality, mode); }

double FsrSharpness() { return REXCVAR_GET(dbz3_fsr_sharpness); }
void SetFsrSharpness(double sharpness) { REXCVAR_SET(dbz3_fsr_sharpness, sharpness); }

double CasSharpness() { return REXCVAR_GET(dbz3_cas_sharpness); }
void SetCasSharpness(double sharpness) { REXCVAR_SET(dbz3_cas_sharpness, sharpness); }

std::string Fxaa() { return REXCVAR_GET(dbz3_fxaa); }
void SetFxaa(const std::string& mode) { REXCVAR_SET(dbz3_fxaa, mode); }

double HdRimLight() { return REXCVAR_GET(dbz3_hd_rim_light); }
void SetHdRimLight(double strength) { REXCVAR_SET(dbz3_hd_rim_light, std::clamp(strength, 0.0, 1.0)); }
int32_t Relight() { return std::clamp(REXCVAR_GET(dbz3_relight), 0, 2); }
void SetRelight(int32_t level) { REXCVAR_SET(dbz3_relight, std::clamp(level, 0, 2)); }
bool PresentDither() { return REXCVAR_GET(dbz3_present_dither); }
void SetPresentDither(bool enabled) { REXCVAR_SET(dbz3_present_dither, enabled); }

// Wide/ultrawide presentation: "keep" (bars, no distortion) or "stretch"
// (fill the window, distorted). Drives the SDK's present_letterbox.
std::string AspectMode() { return REXCVAR_GET(dbz3_aspect); }
void SetAspectMode(const std::string& mode) { REXCVAR_SET(dbz3_aspect, mode); }

// ---------------------------------------------------------------------------
// Quality presets + GPU detection
// ---------------------------------------------------------------------------

namespace {

// Enumerate the primary (first non-software) DXGI adapter and return its
// description. Cached after the first call. Windows-only: on other platforms
// the launcher has no DXGI and reports an unknown GPU (tier 1/medium).
#if REX_PLATFORM_WIN32
bool GetPrimaryGpu(DXGI_ADAPTER_DESC1* desc_out) {
  static DXGI_ADAPTER_DESC1 cached{};
  static bool cached_initialized = false;
  if (cached_initialized) {
    if (desc_out) *desc_out = cached;
    return true;
  }
  Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
  if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
    return false;
  }
  // Pick the best non-software adapter. Iterating all of them and keeping the
  // one with the most dedicated video memory handles hybrid/Optimus laptops:
  // the discrete GPU almost always has far more dedicated VRAM than the iGPU,
  // so the iGPU is NOT selected just because it enumerates first.
  Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
  SIZE_T best_vram = 0;
  bool found = false;
  const int32_t selected = GetSdkInt("d3d12_adapter");
  const bool manual = graphics_compat.enabled && graphics_compat.backend == "d3d12" && selected >= 0;
  for (UINT i = manual ? UINT(selected) : 0; SUCCEEDED(factory->EnumAdapters1(i, &adapter)); ++i) {
    DXGI_ADAPTER_DESC1 desc{};
    if (SUCCEEDED(adapter->GetDesc1(&desc))) {
      const std::wstring name(desc.Description);
      const bool is_software = (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0 ||
                               name.find(L"Microsoft Basic Render Driver") != std::wstring::npos;
      if (!is_software && (!found || desc.DedicatedVideoMemory > best_vram)) {
        best_vram = desc.DedicatedVideoMemory;
        cached = desc;
        found = true;
      }
    }
    if (manual) break;
    adapter.Reset();
  }
  if (found) {
    cached_initialized = true;
    if (desc_out) *desc_out = cached;
    return true;
  }
  return false;
}

// 1.4.3 EX: true si algun adaptador hardware crea un dispositivo D3D12 de
// nivel 11_0 (lo mismo que exige el runtime). Si no (GPU muy antigua, driver
// roto, maquina virtual, escritorio remoto), el juego arranca con Vulkan en
// vez de cerrarse con "Unable to initialize Direct3D 12". Se mide una vez.
bool D3D12Usable() {
  static int cached = -1;
  if (cached >= 0) {
    return cached == 1;
  }
  cached = 0;
  // Clave de todas las graficas de verdad, con su driver: una actualizacion, una grafica nueva o una que
  // desaparece (portatil hibrido) vuelven a probar.
  std::string key;
  {
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
      for (UINT i = 0; SUCCEEDED(factory->EnumAdapters1(i, &adapter)); ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        LARGE_INTEGER umd{};
        if (SUCCEEDED(adapter->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) &&
            SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &umd))) {
          char buf[96];
          std::snprintf(buf, sizeof(buf), "%04x:%04x:%08x:%02x:%llx;", desc.VendorId, desc.DeviceId, desc.SubSysId,
                        desc.Revision, static_cast<unsigned long long>(umd.QuadPart));
          key += buf;
        }
        adapter.Reset();
      }
    }
  }
  if (!key.empty() && REXCVAR_GET(dbz3_d3d12_ok) == key) {
    cached = 1;
    return true;
  }
  HMODULE d3d12 = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!d3d12) {
    return false;
  }
  using CreateDeviceFn = HRESULT(WINAPI*)(IUnknown*, int, REFIID, void**);
  auto create_device =
      reinterpret_cast<CreateDeviceFn>(GetProcAddress(d3d12, "D3D12CreateDevice"));
  // IID de ID3D12Device (d3d12.h); con ppDevice nulo solo se comprueba.
  static const GUID kIidD3D12Device = {
      0x189819f1, 0x1db6, 0x4b57, {0xbe, 0x54, 0x18, 0x21, 0x33, 0x9b, 0x85, 0xf7}};
  Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
  if (create_device && SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; cached == 0 && SUCCEEDED(factory->EnumAdapters1(i, &adapter));
         ++i) {
      DXGI_ADAPTER_DESC1 desc{};
      if (SUCCEEDED(adapter->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) &&
          SUCCEEDED(create_device(adapter.Get(), 0xb000 /* D3D_FEATURE_LEVEL_11_0 */,
                                  kIidD3D12Device, nullptr))) {
        cached = 1;
      }
      adapter.Reset();
    }
  }
  FreeLibrary(d3d12);
  if (cached == 1 && !key.empty()) REXCVAR_SET(dbz3_d3d12_ok, key);   // se guarda con los demas ajustes
  return cached == 1;
}

// dsPGPU: integrada = comparte la memoria del sistema. Los nombres de las APU
// de AMD no llevan "RX"/"Pro"/"Instinct"; Intel integrada es cualquier cosa que
// no sea una Arc. Ademas, una grafica con muy poca VRAM dedicada (< 512 MB) es
// integrada o una dedicada muy basica: en ambos casos conviene el mismo limite
// de memoria. Se mira tambien el nombre para no confundir una dedicada antigua
// con 0 MB reportados.
bool AdapterLooksIntegrated(const DXGI_ADAPTER_DESC1& desc) {
  const std::wstring name(desc.Description);
  const std::wstring lower = [&name] {
    std::wstring s = name;
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return std::towlower(c); });
    return s;
  }();
  const bool is_arc = lower.find(L"arc") != std::wstring::npos;
  if (desc.VendorId == 0x8086) {  // Intel
    return !is_arc;
  }
  if (desc.VendorId == 0x1002) {  // AMD
    const bool is_rx = lower.find(L"rx") != std::wstring::npos;
    const bool is_pro = lower.find(L"pro") != std::wstring::npos;
    const bool is_instinct = lower.find(L"instinct") != std::wstring::npos;
    const bool is_firepro = lower.find(L"firepro") != std::wstring::npos;
    return !is_rx && !is_pro && !is_instinct && !is_firepro;
  }
  // NVIDIA no tiene integradas x86: si reporta poca memoria dedicada, se trata
  // como dedicada basica (mismo limite prudente), no como integrada.
  return desc.VendorId != 0x10de && desc.DedicatedVideoMemory < (512ull << 20);
}
#endif  // REX_PLATFORM_WIN32

}  // namespace

std::string DetectGpuName() {
#if REX_PLATFORM_WIN32
  DXGI_ADAPTER_DESC1 desc{};
  if (!GetPrimaryGpu(&desc)) {
    return {};
  }
  // Convert the UTF-16 name to UTF-8 for the UI.
  std::string narrow;
  const int wide_len = lstrlenW(desc.Description);
  if (wide_len <= 0) {
    return {};
  }
  int needed = WideCharToMultiByte(CP_UTF8, 0, desc.Description, wide_len, nullptr, 0, nullptr,
                                   nullptr);
  if (needed > 0) {
    narrow.resize(needed);
    WideCharToMultiByte(CP_UTF8, 0, desc.Description, wide_len, narrow.data(), needed, nullptr,
                        nullptr);
  }
  return narrow;
#else
  // No DXGI on non-Windows platforms: report an unknown GPU (the quality preset
  // "auto" then defaults to medium tier).
  return {};
#endif
}

int32_t DetectGpuTier() {
#if REX_PLATFORM_WIN32
  // Solo para pruebas (dsPGPU): fuerza el nivel detectado para medir el perfil
  // automatico de una integrada sin tener una en este equipo.
  if (const char* forced = std::getenv("PGPU_TEST_GPU_TIER")) {
    const int32_t v = std::atoi(forced);
    if (v >= 0 && v <= 2) {
      return v;
    }
  }
  DXGI_ADAPTER_DESC1 desc{};
  if (!GetPrimaryGpu(&desc)) {
    return 1;  // unknown -> medium
  }
  const size_t vram_mb = desc.DedicatedVideoMemory / (1024 * 1024);
  if (AdapterLooksIntegrated(desc)) {
    // Integrated: never auto-assign the top tier. Modern iGPUs with
    // plenty of shared memory still get "medium"; old ones get "low".
    return vram_mb >= 2048 ? 1 : 0;
  }
  // 1.4.3 EX: "alta" (MSAA 2x) desde 6 GB; las de 3-4 GB (RX 570/580 4 GB,
  // GTX 1650, GTX 970) van a "media", que es fluida en todas ellas.
  if (vram_mb >= 6000) {
    return 2;  // high
  }
  if (vram_mb >= 1536) {
    return 1;  // medium
  }
  return 0;  // low
#else
  // No DXGI on non-Windows platforms: unknown GPU -> medium tier.
  return 1;
#endif
}

GpuMemoryInfo DetectGpuMemory() {
  GpuMemoryInfo info;
#if REX_PLATFORM_WIN32
  DXGI_ADAPTER_DESC1 desc{};
  if (!GetPrimaryGpu(&desc)) {
    return info;
  }
  info.dedicated_mb = static_cast<int32_t>(desc.DedicatedVideoMemory / (1024 * 1024));
  info.shared_mb = static_cast<int32_t>(desc.SharedSystemMemory / (1024 * 1024));
  info.integrated = AdapterLooksIntegrated(desc);
  info.vendor_id = desc.VendorId;
  // Solo para pruebas: simula la memoria de una integrada/floja.
  if (const char* forced = std::getenv("PGPU_TEST_GPU_VRAM_MB")) {
    const int32_t v = std::atoi(forced);
    if (v >= 0) {
      info.dedicated_mb = v;
      info.integrated = v <= 1024;
    }
  }
#endif
  return info;
}

const char* GpuVendorName(uint32_t vendor_id) {
  switch (vendor_id) {
    case 0x8086:
      return "intel";
    case 0x1002:
      return "amd";
    case 0x10de:
      return "nvidia";
    default:
      return "other";
  }
}

// RAM total del equipo (MB). En una APU la VRAM es RAM del sistema: con 4-5 GB
// las texturas HD x2 (+~200 MB) empujan al archivo de paginacion. Override solo
// para pruebas, como PGPU_TEST_GPU_*. En Linux devuelve 0 (sin tope por RAM).
uint64_t HostRamMb() {
  if (const char* forced = std::getenv("PGPU_TEST_RAM_MB")) {
    const long v = std::atol(forced);
    if (v > 0) {
      return static_cast<uint64_t>(v);
    }
  }
#if REX_PLATFORM_WIN32
  MEMORYSTATUSEX status = {};
  status.dwLength = sizeof(status);
  if (GlobalMemoryStatusEx(&status)) {
    return status.ullTotalPhys >> 20;
  }
#endif
  return 0;
}

int32_t SafeHdTextureFactor(int32_t requested) {
  if (requested <= 1) {
    return requested;
  }
#if REX_PLATFORM_WIN32
  const GpuMemoryInfo gpu = DetectGpuMemory();
  // La mejora crea texturas Nx RGBA8 en la GPU: +~200 MB a x2 y +~450 MB a x3
  // (medido en combate a 720p). En una integrada la memoria es del sistema y en
  // una dedicada de 2 GB el juego ya usa ~450 MB, asi que x3 es lo que hace que
  // el driver empiece a paginar. x2 sigue siendo ligero; por debajo de 1 GB se
  // apaga. En una dedicada de 3 GB o mas se respeta lo pedido.
  int32_t limit = 3;
  if (gpu.integrated) {
    // tPERF: en una APU de 4-5 GB la VRAM compartida es RAM del sistema. Aunque
    // tenga 1-2 GB "dedicados" de BIOS, x2 suma ~200 MB reales de RAM; en el
    // perfil automatico se apaga. En 6-8 GB se mantiene x2; en mas, lo de antes.
    const uint64_t ram_mb = HostRamMb();
    if (ram_mb > 0 && ram_mb <= 5120) {
      limit = 1;
    } else {
      limit = gpu.dedicated_mb >= 1024 ? 2 : 1;
    }
  } else if (gpu.dedicated_mb < 1024) {
    limit = 1;
  } else if (gpu.dedicated_mb < 3072) {
    limit = 2;
  }
  return requested < limit ? requested : limit;
#else
  return requested;
#endif
}

const char* GpuTierLabel(int32_t tier) {
  switch (tier) {
    case 0:
      return "Low";
    case 1:
      return "Medium";
    case 2:
      return "High";
    default:
      return "?";
  }
}

// Do not recompute or rewrite legacy names when loading a saved profile.
static auto PictureDisplay() {
  auto display = dbz3::launcher::PantallaActual();
#if REX_PLATFORM_WIN32
  // Windows can report logical pixels before the launcher initializes DPI.
  DEVMODEW mode{};
  mode.dmSize = sizeof(mode);
  if (!std::getenv("PGPU_TEST_SCREEN") &&
      EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode) &&
      mode.dmPelsWidth && mode.dmPelsHeight) {
    display.width = int(mode.dmPelsWidth);
    display.height = int(mode.dmPelsHeight);
  }
#endif
  return display;
}

static image::Device ImageDevice() {
  int threads = int(rex::thread::logical_processor_count());
#if REX_PLATFORM_WIN32
  DWORD_PTR process = 0, system = 0;
  if (GetProcessAffinityMask(GetCurrentProcess(), &process, &system) && process)
    threads = std::popcount(process);
#endif
  const auto display = PictureDisplay();
  const auto gpu = DetectGpuMemory();
  return {DetectGpuTier(), gpu.dedicated_mb, int(HostRamMb()), display.width, display.height,
          threads, gpu.integrated, rex::cvar::GetFlagInfo("present_fsr_quality_mode") != nullptr};
}

std::string QualityPreset() {
  const auto value = REXCVAR_GET(dbz3_quality_preset);
  return value == "unset" ? "auto" : value;
}

void SetQualityPreset(const std::string& preset) { REXCVAR_SET(dbz3_quality_preset, preset); }

void ApplyQualityPreset() {
  const std::string preset = QualityPreset();
  if (image::PresetIndex(preset) == 3) return;
  auto cfg = image::kLight;
  if (image::IsAutomatic(preset)) {
    const auto device = ImageDevice();
    cfg = image::Recommend(device);
    REXLOG_INFO("dbz3: auto {}x{} vram={} threads={} -> {}x {} msaa={} aniso={}",
                device.width, device.height, device.vram_mb, device.threads, cfg.scale,
                cfg.effect, cfg.msaa, cfg.aniso);
  } else if (image::PresetIndex(preset) == 2) {
    // Explicit Quality. Use the display's whole scale, capped at 4K.
    const auto screen = PictureDisplay();
    const int scale = std::clamp(std::min(screen.width / 1280, screen.height / 720), 1, 3);
    cfg = {scale, scale == 1, 5,
           screen.width > scale * 1280 && screen.height > scale * 720 ? "fsr" : "bilinear"};
  }
  SetResolutionScale(cfg.scale);
  SetNative2xMsaa(cfg.msaa);
  SetAnisotropicOverride(cfg.aniso);
  SetPresentEffect(cfg.effect);
  // Only an explicit change from the menu can replace a saved input size.
  if (!image::IsAutomatic(preset)) SetFsrRender("native");
}

void ApplyQualityPresetIfAuto() {
  // Apply the "auto" preset at most once per process. ApplyUserSettingsToSdk
  // runs both at OnPreSetup (before the launcher shows) and again when Play is
  // pressed; without this guard, "auto" would recompute and discard an option
  // the user just changed in the launcher during the same session.
  static bool applied = false;
  if (applied) {
    return;
  }
  applied = true;
  if (image::IsAutomatic(QualityPreset())) {
    if (REXCVAR_GET(dbz3_quality_preset) == "unset") REXCVAR_SET(dbz3_quality_preset, "auto");
    ApplyQualityPreset();
  }
}

double MasterVolume() { return REXCVAR_GET(dbz3_master_volume); }
void SetMasterVolume(double v) { REXCVAR_SET(dbz3_master_volume, v); }
bool AudioMute() { return REXCVAR_GET(dbz3_mute); }
void SetAudioMute(bool mute) { REXCVAR_SET(dbz3_mute, mute); }
bool UpdateCheckEnabled() { return REXCVAR_GET(dbz3_update_check); }
void SetUpdateCheckEnabled(bool enabled) { REXCVAR_SET(dbz3_update_check, enabled); }

double Deadzone() { return REXCVAR_GET(dbz3_deadzone); }
void SetDeadzone(double v) { REXCVAR_SET(dbz3_deadzone, v); }

bool RumbleEnabled() { return REXCVAR_GET(dbz3_rumble); }
void SetRumbleEnabled(bool enabled) { REXCVAR_SET(dbz3_rumble, enabled); }

std::string InputBackend() { return REXCVAR_GET(dbz3_input_backend); }
void SetInputBackend(const std::string& backend) { REXCVAR_SET(dbz3_input_backend, backend); }

std::string InputGlyphs() { return REXCVAR_GET(dbz3_input_glyphs); }
void SetInputGlyphs(const std::string& glyph_set) { REXCVAR_SET(dbz3_input_glyphs, glyph_set); }

bool MnkMode() { return REXCVAR_GET(dbz3_mnk_mode); }
void SetMnkMode(bool enabled) { REXCVAR_SET(dbz3_mnk_mode, enabled); }

bool MnkMouse() { return REXCVAR_GET(dbz3_mnk_mouse); }
void SetMnkMouse(bool enabled) { REXCVAR_SET(dbz3_mnk_mouse, enabled); }

double MnkSensitivity() { return REXCVAR_GET(dbz3_mnk_sensitivity); }
void SetMnkSensitivity(double v) { REXCVAR_SET(dbz3_mnk_sensitivity, v); }

// Read/write a dbz3_keybind_<name> cvar by suffix (e.g. "a", "dpad_up").
std::string Keybind(const std::string& name) {
  return rex::cvar::Query<std::string>("dbz3_keybind_" + name);
}
void SetKeybind(const std::string& name, const std::string& value) {
  rex::cvar::SetFlagByName("dbz3_keybind_" + name, value);
}

bool DevMode() { return REXCVAR_GET(dbz3_dev_mode); }
void SetDevMode(bool enabled) {
  REXCVAR_SET(dbz3_dev_mode, enabled);
  // The SDK diagnostic .bmp/readback dumps are gated by Dev mode too (see
  // SetDiagLogging): toggling Dev mode re-asserts the effective diag flag so
  // the GPU plugin stops writing frontbuf_*.bmp/black_*.bmp the moment Dev
  // mode is turned off. REXCVAR_SET writes the shared runtime flag directly
  // (SetFlagByName would not find it in the exe's own registry).
  REXCVAR_SET(dbz1_diag_logging, DiagLogging() && enabled);
}

bool DiagLogging() { return REXCVAR_GET(dbz3_diag_logging); }
void SetDiagLogging(bool enabled) {
  REXCVAR_SET(dbz3_diag_logging, enabled);
  // Propagate to the SDK's shared dbz1_diag_logging cvar (defined in
  // rexruntime.dll) so the GPU plugin's diagnostic logging/readbacks/.bmp
  // dumps are gated by the same toggle. Default off -> no log/.bmp clutter.
  //
  // The .bmp/readback dumps only run when Dev mode is ALSO enabled: they are
  // diagnostic-only and should never produce frontbuf_*.bmp/black_*.bmp in
  // normal play, even if this toggle is left on by accident.
  REXCVAR_SET(dbz1_diag_logging, enabled && DevMode());
}

bool CrashDumpEnabled() { return REXCVAR_GET(dbz3_diag_crashdump); }
void SetCrashDumpEnabled(bool enabled) { REXCVAR_SET(dbz3_diag_crashdump, enabled); }

bool ShowFps() { return REXCVAR_GET(dbz3_show_fps); }
void SetShowFps(bool enabled) { REXCVAR_SET(dbz3_show_fps, enabled); }

bool AsyncShaderCompilation() { return REXCVAR_GET(dbz3_async_shaders); }
void SetAsyncShaderCompilation(bool enabled) { REXCVAR_SET(dbz3_async_shaders, enabled); }

bool OcclusionQueries() { return REXCVAR_GET(dbz3_occlusion_queries); }
void SetOcclusionQueries(bool enabled) { REXCVAR_SET(dbz3_occlusion_queries, enabled); }

// AFS I/O diagnostics live in the runtime (rexruntime.dll, src/filesystem/afs.cpp)
// and are read by the host read path; set through the SDK registry by name.
bool IoLogging() { return GetSdkBool("dbz3_io_logging"); }
void SetIoLogging(bool enabled) { SetSdkBool("dbz3_io_logging", enabled); }

// Performance diagnostics live in the GPU runtime (rexgpu-xenos.dll,
// src/ui/d3d12/d3d12_presenter.cpp); set through the SDK registry by name.
bool PerfLogging() { return GetSdkBool("dbz3_perf_logging"); }
void SetPerfLogging(bool enabled) { SetSdkBool("dbz3_perf_logging", enabled); }

bool IoReadahead() { return GetSdkBool("dbz3_io_readahead"); }
void SetIoReadahead(bool enabled) { SetSdkBool("dbz3_io_readahead", enabled); }

// Dev texture dump (runtime `dbz3_texture_dump`, a directory path): writes each
// unique guest texture as a DDS + index.jsonl so texture packs can be authored.
// Enabled while the path is non-empty. The dump can be huge (hundreds of MB),
// so it lives OUTSIDE the project/build tree: a user-chosen folder (persisted
// via `dbz3_texture_dump_dir`, empty = off) rather than under user_data.
bool TextureDumpEnabled() { return !REXCVAR_GET(dbz3_texture_dump).empty(); }
std::string TextureDumpDir() { return REXCVAR_GET(dbz3_texture_dump); }
void SetTextureDumpDir(const std::string& dir) { REXCVAR_SET(dbz3_texture_dump, dir); }
// Suggested location when the user enables the dump without picking a folder:
// next to the project (a sibling of the install drive, where there is room).
std::string DefaultTextureDumpDir() {
  // Junto al juego (antes una ruta de desarrollo en D:, que no existe en otros equipos).
  return (rex::filesystem::GetExecutableFolder() / "texturas" / "capturas").string();
}
void SetTextureDumpEnabled(bool enabled) {
  if (!enabled) {
    REXCVAR_SET(dbz3_texture_dump, std::string());
    return;
  }
  if (REXCVAR_GET(dbz3_texture_dump).empty()) {
    REXCVAR_SET(dbz3_texture_dump, DefaultTextureDumpDir());
  }
}

// Texture packs: a pack is a folder in `mods/` containing files named like the
// dev dump (`<hash>_<W>x<H>_<FOURCC>.dds`). The launcher detects them and
// persists the list so the GPU plugin replaces those textures at runtime.
namespace {
std::filesystem::path LauncherModsRoot() {
  if (std::getenv("DBZ3_VANILLA_SESSION")) return rex::filesystem::AfsModsRoot();
  std::filesystem::path probe = rex::filesystem::GetExecutableFolder();
  std::error_code ec;
  for (int depth = 0; depth < 4; ++depth) {
    const std::filesystem::path candidate = probe / "mods";
    if (std::filesystem::is_directory(candidate, ec)) {
      return candidate;
    }
    probe = probe.parent_path();
  }
  return rex::filesystem::GetExecutableFolder() / "mods";
}

bool LooksLikeTexturePackFile(const std::string& stem) {
  if (stem.size() < 20 || stem[16] != '_') {
    return false;
  }
  for (int i = 0; i < 16; ++i) {
    if (!std::isxdigit(static_cast<unsigned char>(stem[i]))) {
      return false;
    }
  }
  size_t pos = 17;
  if (!std::isdigit(static_cast<unsigned char>(stem[pos]))) {
    return false;
  }
  while (pos < stem.size() && std::isdigit(static_cast<unsigned char>(stem[pos]))) {
    ++pos;
  }
  if (pos >= stem.size() || stem[pos] != 'x') {
    return false;
  }
  ++pos;
  return pos < stem.size() && std::isdigit(static_cast<unsigned char>(stem[pos]));
}

// UTF-8 text of a path: path::string() throws on names outside the Windows code page.
std::string PathUtf8(const std::filesystem::path& p) {
  const auto s = p.u8string();   // auto: con -fno-char8_t (NDK) u8string() devuelve std::string
  return std::string(s.begin(), s.end());
}

// \\?\ path on Windows: a pack inside an already long game folder goes past 260
// characters in its subfolders and the walk failed with "The system cannot find the
// path specified" (user log 2026-10-09: HD pack + HD language pack).
std::filesystem::path LongPath(const std::filesystem::path& p) {
#ifdef _WIN32
  std::error_code ec;
  std::filesystem::path full = std::filesystem::absolute(p, ec);
  std::wstring w = full.lexically_normal().make_preferred().wstring();
  if (ec || w.rfind(L"\\\\", 0) == 0) {
    return p;
  }
  return std::filesystem::path(L"\\\\?\\" + w);
#else
  return p;
#endif
}

bool IsTexturePackDir(const std::filesystem::path& plain_dir) {
  std::error_code ec;
  const std::filesystem::path dir = LongPath(plain_dir);
  // Recursivo: un pack puede ir ordenado en subcarpetas (personajes/, escenarios/...).
  for (auto [it_5, iec_5] = std::pair{std::filesystem::recursive_directory_iterator(
           dir, std::filesystem::directory_options::skip_permission_denied, ec), std::error_code{}}; !iec_5 && it_5 != std::filesystem::recursive_directory_iterator(); it_5.increment(iec_5)) {
    const auto& entry = *it_5;
    std::error_code fec;
    if (!entry.is_regular_file(fec)) {
      continue;
    }
    std::string ext = PathUtf8(entry.path().extension());
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    if (ext != ".dds" && ext != ".png") {
      continue;
    }
    if (LooksLikeTexturePackFile(PathUtf8(entry.path().stem()))) {
      return true;
    }
  }
  return false;
}
}  // namespace

namespace {
std::string g_packs_detectados, g_pack_iconos;   // los del jugador y el de botones de PlayStation
}  // namespace

bool TexturePacksEnabled() { return !TexturePacksList().empty(); }
// Solo los del jugador: el de botones no es un pack que haya puesto.
std::string TexturePacksList() {
  std::string list = rex::cvar::GetFlagByName("dbz3_texture_packs");
  if (g_pack_iconos.empty() || !list.ends_with(g_pack_iconos)) return list;
  list.resize(list.size() - g_pack_iconos.size());
  if (list.ends_with(';')) list.pop_back();
  return list;
}

bool IsTexturePackFileName(const std::string& stem) { return LooksLikeTexturePackFile(stem); }

bool IsTexturePackMod(const std::string& mod_dir) {
  std::error_code ec;
  const std::filesystem::path dir(mod_dir);
  return std::filesystem::is_directory(dir, ec) && IsTexturePackDir(dir);
}

std::string DetectTexturePacks() {
  const auto t0 = std::chrono::steady_clock::now();
  const std::filesystem::path mods_root = LauncherModsRoot();
  std::vector<std::string> dirs;
  std::vector<std::filesystem::path> candidatos;
  std::error_code ec;
  if (std::filesystem::is_directory(mods_root, ec)) {
    for (auto [it_6, iec_6] = std::pair{std::filesystem::directory_iterator(mods_root, ec), std::error_code{}}; !iec_6 && it_6 != std::filesystem::directory_iterator(); it_6.increment(iec_6)) {
    const auto& mod_entry = *it_6;
      std::error_code fec;
      if (!mod_entry.is_directory(fec)) {
        continue;
      }
      if (std::filesystem::exists(mod_entry.path() / ".disabled", fec)) {
        continue;
      }
      // Igual que ListMods: "<mod>.disabled" es un mod desactivado y ".install_*" un zip a medio
      // instalar; antes ambos se cargaban como pack aunque la pestana Mods no los mostrara.
      const std::string folder = PathUtf8(mod_entry.path().filename());
      if (folder.empty() || folder[0] == '.' ||
          (folder.size() > 9 && folder.compare(folder.size() - 9, 9, ".disabled") == 0)) {
        continue;
      }
      candidatos.push_back(mod_entry.path());
    }
  }
  // CIERRE50-V1: el recorrido de cada mod solo lee: en paralelo (hasta 4 hilos) el arranque no espera
  // ~24.000 ficheros en fila. Mismo resultado, ordenado igual que antes.
  std::vector<char> es_pack(candidatos.size(), 0);
  const size_t hilos = std::min<size_t>(4, std::max<unsigned>(1, std::thread::hardware_concurrency()));
  if (candidatos.size() > 1 && hilos > 1) {
    std::vector<std::thread> obreros;
    obreros.reserve(hilos - 1);
    for (size_t h = 1; h < hilos; ++h)
      obreros.emplace_back([&candidatos, &es_pack, h, hilos] {
        for (size_t i = h; i < candidatos.size(); i += hilos) {
          try {
            es_pack[i] = IsTexturePackDir(candidatos[i]) ? 1 : 0;
          } catch (const std::exception& ex) {
            REXLOG_WARN("dbz3: texture pack '{}' skipped: {}", PathUtf8(candidatos[i]), ex.what());
          }
        }
      });
    for (size_t i = 0; i < candidatos.size(); i += hilos) {
      try {
        es_pack[i] = IsTexturePackDir(candidatos[i]) ? 1 : 0;
      } catch (const std::exception& ex) {
        REXLOG_WARN("dbz3: texture pack '{}' skipped: {}", PathUtf8(candidatos[i]), ex.what());
      }
    }
    for (auto& t : obreros) t.join();
  } else {
    for (size_t i = 0; i < candidatos.size(); ++i) {
      try {
        es_pack[i] = IsTexturePackDir(candidatos[i]) ? 1 : 0;
      } catch (const std::exception& ex) {
        REXLOG_WARN("dbz3: texture pack '{}' skipped: {}", PathUtf8(candidatos[i]), ex.what());
      }
    }
  }
  for (size_t i = 0; i < candidatos.size(); ++i)
    if (es_pack[i]) dirs.push_back(PathUtf8(candidatos[i]));  // UTF-8: the GPU plugin reads it so
  std::sort(dirs.begin(), dirs.end());
  std::string list;
  for (size_t i = 0; i < dirs.size(); ++i) {
    if (i != 0) {
      list += ';';
    }
    list += dirs[i];
  }
  REXLOG_INFO("dbz3: texturas: barrido de {} mods en {} ms", candidatos.size(),
              std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
  return list;
}

void SetPackIconos(const std::string& dir) {
  g_pack_iconos = dir;
  ApplyTexturePacks(g_packs_detectados);
}

void ApplyTexturePacks(const std::string& list) {
  g_packs_detectados = list;
  const std::string todo = g_pack_iconos.empty() ? list : list.empty() ? g_pack_iconos : list + ";" + g_pack_iconos;
  // Set through the registry by name: the plugin's own storage is the ignored
  // duplicate, so a plain REXCVAR_SET here would not reach the plugin.
  // Solo si cambia: cada escritura hace que el plugin rehaga el indice del pack (con un pack HD, un
  // tiron de ~1,2 s en el launcher cada vez que se releia la lista de mods).
  if (rex::cvar::GetFlagByName("dbz3_texture_packs") != todo) rex::cvar::SetFlagByName("dbz3_texture_packs", todo);
  REXLOG_INFO("dbz3: texture packs detected: '{}'", list);
}

void RefreshTexturePacks() { ApplyTexturePacks(DetectTexturePacks()); }

// Focus behaviour. MuteUnfocused is registered by the SDK's audio driver
// (dbz3_mute_unfocused) and forwarded through the SDK registry; the dim option
// only exists in the launcher and is read by the in-game overlay.
bool MuteUnfocused() { return GetSdkBool("dbz3_mute_unfocused"); }
void SetMuteUnfocused(bool enabled) { SetSdkBool("dbz3_mute_unfocused", enabled); }

bool DimUnfocused() { return REXCVAR_GET(dbz3_dim_unfocused); }
void SetDimUnfocused(bool enabled) { REXCVAR_SET(dbz3_dim_unfocused, enabled); }

std::string GpuBackend() { return REXCVAR_GET(dbz3_gpu_backend); }
void SetGpuBackend(const std::string& backend) { REXCVAR_SET(dbz3_gpu_backend, backend); }

namespace {
#if REX_PLATFORM_WIN32
constexpr char kBootPending = 'P';
constexpr char kBootReady = 'R';
constexpr char kBootSafeD3D = 'D';
constexpr char kBootSafeVulkan = 'V';

bool WriteGraphicsMarker(HANDLE file, char value) {
  DWORD written = 0;
  return SetFilePointer(file, 0, nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER &&
         WriteFile(file, &value, 1, &written, nullptr) && written == 1 &&
         SetEndOfFile(file) && FlushFileBuffers(file);
}

const wchar_t* GraphicsMarkerName(bool tests) {
  return tests ? L"compat_gfx_v1_test.state" : L"compat_gfx_v1.state";
}

bool InterruptedThisBoot(char previous, uint64_t written, uint64_t now, uint64_t uptime_ms) {
  if (previous != kBootPending && previous != kBootSafeD3D && previous != kBootSafeVulkan) return false;
  // Do not mistake a rapid process restart during the same boot for a clean
  // exit. Conversely a Windows reboot or a future timestamp isn't GPU evidence.
  return written && now >= written && (now - written) / 10000 <= uptime_ms;
}

HANDLE OpenGraphicsMarker(const std::filesystem::path& path, char& previous) {
  previous = 0;
  HANDLE file = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    REXLOG_WARN("dbz3 compat: marcador no disponible (Win32 {}); no se presupone un cierre anterior", GetLastError());
    return file;
  }
  BY_HANDLE_FILE_INFORMATION info{};
  DWORD read = 0;
  char data[4096]{};
  bool valid = GetFileInformationByHandle(file, &info) &&
               !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && info.nNumberOfLinks == 1 &&
               !info.nFileSizeHigh && info.nFileSizeLow <= sizeof(data) &&
               ReadFile(file, data, sizeof(data), &read, nullptr) && read == info.nFileSizeLow;
  if (valid && read && (read != 1 || (data[0] != kBootReady && data[0] != kBootPending &&
      data[0] != kBootSafeD3D && data[0] != kBootSafeVulkan))) {
    // Preserve unexpected data before repairing. Never follow or overwrite a backup.
    const auto backup = path.wstring() + L"." + std::to_wstring(GetTickCount64()) + L".invalid";
    HANDLE copy = CreateFileW(backup.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD saved = 0;
    valid = copy != INVALID_HANDLE_VALUE && WriteFile(copy, data, read, &saved, nullptr) &&
            saved == read && FlushFileBuffers(copy);
    if (copy != INVALID_HANDLE_VALUE) CloseHandle(copy);
    if (valid) REXLOG_WARN("dbz3 compat: marcador danado, copia .invalid conservada");
    read = 0;
  }
  if (!valid || !WriteGraphicsMarker(file, kBootPending)) {
    REXLOG_WARN("dbz3 compat: marcador inseguro o inaccesible, vigilancia omitida");
    CloseHandle(file);
    return INVALID_HANDLE_VALUE;
  }
  if (read == 1) {
    auto ticks = [](FILETIME t) { return uint64_t(t.dwHighDateTime) << 32 | t.dwLowDateTime; };
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    if (InterruptedThisBoot(data[0], ticks(info.ftLastWriteTime), ticks(now), GetTickCount64())) previous = data[0];
  }
  return file;
}

// A loader with a visible ICD alone does not imply a usable Windows swap chain.
bool VulkanDevicePresentable(PFN_vkGetInstanceProcAddr lookup, VkInstance instance, VkPhysicalDevice gpu) {
  using CanPresent = VkBool32(VKAPI_PTR*)(VkPhysicalDevice, uint32_t);
  const auto present = reinterpret_cast<CanPresent>(lookup(instance, "vkGetPhysicalDeviceWin32PresentationSupportKHR"));
  const auto families = reinterpret_cast<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(
      lookup(instance, "vkGetPhysicalDeviceQueueFamilyProperties"));
  const auto extensions = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(
      lookup(instance, "vkEnumerateDeviceExtensionProperties"));
  uint32_t count = 0;
  if (!present || !families || !extensions ||
      extensions(gpu, nullptr, &count, nullptr) != VK_SUCCESS || !count || count > 4096) return false;
  std::vector<VkExtensionProperties> list(count);
  if (extensions(gpu, nullptr, &count, list.data()) != VK_SUCCESS ||
      std::none_of(list.begin(), list.begin() + count, [](const auto& e) {
        return !std::strcmp(e.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME);
      })) return false;
  families(gpu, &count, nullptr);
  if (!count || count > 1024) return false;
  std::vector<VkQueueFamilyProperties> queues(count);
  families(gpu, &count, queues.data());
  bool graphics = false, window = false;
  constexpr VkQueueFlags required = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
  for (uint32_t i = 0; i < count; ++i) {
    if (!queues[i].queueCount) continue;
    graphics |= (queues[i].queueFlags & required) == required;
    window |= present(gpu, i) != VK_FALSE;
  }
  return graphics && window;
}

bool VulkanAdapterVisible(bool simulate_no_device) {
  const HMODULE module = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!module) return false;
  const auto lookup = reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(module, "vkGetInstanceProcAddr"));
  bool found = false;
  if (lookup) {
    const auto create = reinterpret_cast<PFN_vkCreateInstance>(lookup(nullptr, "vkCreateInstance"));
    VkInstanceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    const char* const required[] = {VK_KHR_SURFACE_EXTENSION_NAME, "VK_KHR_win32_surface"};
    info.enabledExtensionCount = 2;
    info.ppEnabledExtensionNames = required;
    VkInstance instance = VK_NULL_HANDLE;
    if (create && create(&info, nullptr, &instance) == VK_SUCCESS) {
      const auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(lookup(instance, "vkDestroyInstance"));
      const auto enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(lookup(instance, "vkEnumeratePhysicalDevices"));
      uint32_t count = 0;
      if (enumerate && enumerate(instance, &count, nullptr) == VK_SUCCESS) {
        if (simulate_no_device) count = 0;
        if (count && count <= 256) {
          std::vector<VkPhysicalDevice> devices(count);
          if (enumerate(instance, &count, devices.data()) == VK_SUCCESS) {
            for (uint32_t i = 0; i < count && !found; ++i)
              found = VulkanDevicePresentable(lookup, instance, devices[i]);
          }
        }
        REXLOG_INFO("dbz3 compat: dispositivos Vulkan visibles={} presentable={}", count, found);
      }
      if (destroy) destroy(instance, nullptr);
    }
  }
  FreeLibrary(module);
  return found;
}

bool ExplicitD3D12AdapterUsable(int32_t index) {
  if (index < -2) return false;
  Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
  if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return false;
  const HMODULE module = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!module) return false;
  using CreateDeviceFn = HRESULT(WINAPI*)(IUnknown*, int, REFIID, void**);
  const auto create = reinterpret_cast<CreateDeviceFn>(GetProcAddress(module, "D3D12CreateDevice"));
  static const GUID kIid = {0x189819f1, 0x1db6, 0x4b57, {0xbe, 0x54, 0x18, 0x21, 0x33, 0x9b, 0x85, 0xf7}};
  bool usable = false;
  if (create) {
    for (UINT i = index >= 0 ? UINT(index) : 0; ; ++i) {
      Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
      if (FAILED(factory->EnumAdapters1(i, &adapter))) break;
      DXGI_ADAPTER_DESC1 desc{};
      usable = SUCCEEDED(adapter->GetDesc1(&desc)) &&
               (index >= 0 || (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) &&
               SUCCEEDED(create(adapter.Get(), 0xb000, kIid, nullptr));
      if (usable || index >= 0) break;
    }
  }
  FreeLibrary(module);
  return usable;
}
#endif

}  // namespace

std::string EffectivePresentEffect() {
  if (ReduceGraphicsLoad()) return "bilinear";
  const auto requested = PresentEffect();
  if (!graphics_compat.enabled) return requested;
  if (graphics_compat.backend == "vulkan" && requested == "dlss") return "fsr3";
  // Let NGX try DLSS on D3D12; the presenter already falls back if NGX cannot run.
  if (graphics_compat.no_fidelityfx && (requested == "fsr3" || requested == "fsr2")) return "fsr";
  return requested;
}

bool GraphicsCompatibilityEnabled() { return graphics_compat.enabled; }

std::string EffectiveGraphicsBackend() {
  return graphics_compat.enabled ? graphics_compat.backend : GpuBackend();
}

bool BeginGraphicsStartup() {
#if REX_PLATFORM_WIN32
  auto& state = graphics_compat;
  if (!REXCVAR_GET(dbz3_compat_arranque)) return true;
  if (state.enabled) return state.backend != "none";
  state.enabled = true;
  const bool tests = std::getenv("DBZ3_NO_DIALOGS") != nullptr;
  const char* scenario = std::getenv("DBZ3_TEST_COMPAT");
  if (tests && scenario) state.test = scenario;
  char previous = 0;
  const auto path = UserDataRoot() / GraphicsMarkerName(tests || scenario != nullptr);
  state.marker = OpenGraphicsMarker(path, previous);
  if (state.marker != INVALID_HANDLE_VALUE) state.marker_path = path;
  state.safe = previous != 0;
  REXLOG_INFO("dbz3 compat: vigilancia={} modo_seguro={}", state.marker != INVALID_HANDLE_VALUE, state.safe);
  if (state.test == "interrumpir" && !state.safe && state.marker != INVALID_HANDLE_VALUE) {
    REXLOG_INFO("dbz3 compat: interrupcion de prueba antes del renderizador");
    rex::FlushLogging();
    Sleep(45000);  // El arnés termina exclusivamente este proceso, tras observar el marcador.
  }

  const int32_t adapter = GetSdkInt("d3d12_adapter");
  state.requested_backend = GpuBackend();
  const bool prefer_vulkan = state.safe ? previous == kBootSafeD3D : state.requested_backend == "vulkan";
  const char* d3d12_probe = "no_sondeado";
  auto usable_d3d12 = [&] {
    const bool simulated = state.test == "sin_d3d12" || state.test == "sin_gpu";
    const bool usable = !simulated && (adapter == -1 ? D3D12Usable() : ExplicitD3D12AdapterUsable(adapter));
    d3d12_probe = usable ? "true" : "false";
    state.adapter_invalid = adapter != -1 && !usable && !simulated;
    if (state.adapter_invalid && D3D12Usable() && rex::cvar::SetFlagByName("d3d12_adapter", "-1")) {
      d3d12_probe = "auto";
      REXLOG_WARN("dbz3 compat: adaptador {} ausente, seleccion automatica para esta sesion", adapter);
      return true;
    }
    return usable;
  };
  auto usable_vulkan = [&] {
    // ReXGlue still validates the remaining device features and the actual surface.
    const bool usable = state.test != "sin_vulkan" && state.test != "sin_gpu" &&
                        VulkanAdapterVisible(state.test == "vulkan_sin_dispositivo");
    if (!usable) REXLOG_WARN("dbz3 compat: Vulkan no expone un dispositivo (cargador o controlador no disponible)");
    return usable;
  };
  state.backend = prefer_vulkan ? (usable_vulkan() ? "vulkan" : usable_d3d12() ? "d3d12" : "none")
                                : (usable_d3d12() ? "d3d12" : usable_vulkan() ? "vulkan" : "none");
  REXLOG_INFO("dbz3 compat: backend pedido={} efectivo={} d3d12_11_0={} adaptador={} invalido={}",
              state.requested_backend, state.backend, d3d12_probe, adapter, state.adapter_invalid);
  if (state.backend == "none") {
    REXLOG_ERROR("dbz3 compat: D3D12 11_0/seleccion de GPU no disponible y sin dispositivo Vulkan. "
                 "Actualiza el controlador de video y revisa el adaptador elegido (d3d12_adapter = -1 en dbz3_user.toml para automatico).");
    FinishGraphicsStartup("sin_backend");  // Fallo conocido, no un cierre inesperado.
    return false;
  }
  if (state.safe && state.marker != INVALID_HANDLE_VALUE && !WriteGraphicsMarker(
          state.marker, state.backend == "d3d12" ? kBootSafeD3D : kBootSafeVulkan)) {
    REXLOG_WARN("dbz3 compat: no se pudo anotar el modo grafico del reintento");
  }

  if (state.backend == "d3d12") {
    Microsoft::WRL::ComPtr<IDXGIFactory5> factory;
    BOOL tearing = FALSE;
    state.no_tearing = state.test == "sin_vrr" ||
        FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof(tearing))) || !tearing;
    std::error_code ec;
    state.no_fidelityfx = state.test == "sin_ffx" || !std::filesystem::is_regular_file(
        rex::filesystem::GetExecutableFolder() / "amd_fidelityfx_dx12.dll", ec);
  }
  MEMORYSTATUSEX memory{};
  memory.dwLength = sizeof(memory);
  state.low_memory = state.test == "poca_memoria" ||
      (GlobalMemoryStatusEx(&memory) && memory.ullTotalPhys <= (5120ull << 20));
  if (state.low_memory) REXLOG_WARN("dbz3 compat: RAM limitada; escala 1x, sin MSAA ni mejoras de textura");
  if (state.no_tearing && VrrEnabled()) REXLOG_WARN("dbz3 compat: VRR de DXGI no disponible; se conserva el ritmo del juego");
#endif
  return true;
}

#if REX_PLATFORM_WIN32
// Also cover a loss after launcher_visible. Refuse aliases, another running
// startup's exclusive file and anything other than a clean one-byte marker.
void MarkGraphicsLoss() {
  auto& state = graphics_compat;
  std::scoped_lock lock(state.marker_mutex);
  if (state.marker_path.empty() || (state.backend != "d3d12" && state.backend != "vulkan")) return;
  HANDLE file = state.marker;
  if (file == INVALID_HANDLE_VALUE) {
    file = CreateFileW(state.marker_path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                       OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    BY_HANDLE_FILE_INFORMATION info{};
    char status = 0;
    DWORD count = 0;
    if (!GetFileInformationByHandle(file, &info) || (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        info.nNumberOfLinks != 1 || info.nFileSizeHigh || info.nFileSizeLow != 1 ||
        !ReadFile(file, &status, 1, &count, nullptr) || count != 1 || status != kBootReady) {
      CloseHandle(file);
      return;
    }
  }
  const bool ok = WriteGraphicsMarker(file, state.backend == "d3d12" ? kBootSafeD3D : kBootSafeVulkan);
  CloseHandle(file);
  state.marker = INVALID_HANDLE_VALUE;
  REXLOG_WARN("dbz3 compat: dispositivo perdido backend={} reintento={}", state.backend, ok);
}

REXCVAR_DEFINE_COMMAND(dbz3_compat_perdida_gpu, MarkGraphicsLoss, "DBZ3/Dev",
                       "Record a lost graphics device for the next compatibility startup");
#endif

void FinishGraphicsStartup(const char* milestone) {
#if REX_PLATFORM_WIN32
  std::scoped_lock lock(graphics_compat.marker_mutex);
  auto& marker = graphics_compat.marker;
  if (marker == INVALID_HANDLE_VALUE) return;
  const bool ok = WriteGraphicsMarker(marker, kBootReady);
  CloseHandle(marker);
  marker = INVALID_HANDLE_VALUE;
  if (ok) REXLOG_INFO("dbz3 compat: vigilancia cerrada en {}", milestone);
  else REXLOG_WARN("dbz3 compat: no se pudo cerrar el marcador ({})", milestone);
#endif
}

void FitStartupWindow(void* native_window) {
#if REX_PLATFORM_WIN32
  const HWND window = static_cast<HWND>(native_window);
  if (!graphics_compat.enabled || !window || IsIconic(window)) return;
  MONITORINFOEXW monitor{};
  monitor.cbSize = sizeof(monitor);
  RECT rect{};
  if (!GetWindowRect(window, &rect) ||
      !GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) return;
  // Consultar la pantalla de la ventana, no la principal. Solo al recibir un
  // evento; no multiplicar por el DPI los rectángulos que ya entrega Windows.
  using DpiFn = UINT(WINAPI*)(HWND);
  static auto dpi = reinterpret_cast<DpiFn>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
  DEVMODEW mode{};
  mode.dmSize = sizeof(mode);
  const DWORD hz = EnumDisplaySettingsW(monitor.szDevice, ENUM_CURRENT_SETTINGS, &mode) &&
                   mode.dmDisplayFrequency > 1 ? mode.dmDisplayFrequency : 0;
  const bool popup = (GetWindowLongPtrW(window, GWL_STYLE) & WS_POPUP) != 0;
  REXLOG_INFO("dbz3 compat: monitor origen={},{} dpi={} hz={} sin_marco={} vrr_pedido={} api={}",
              monitor.rcMonitor.left, monitor.rcMonitor.top, dpi ? dpi(window) : 0, hz, popup,
              VrrEnabled(), graphics_compat.backend);
  // También protege la ventana compuesta (+1 px) al volver de Alt+Tab.
  if (popup || IsZoomed(window)) return;
  auto work = monitor.rcWork;
  if (graphics_compat.test == "pantalla_pequena") {
    work.right = std::min(work.right, work.left + 1024);
    work.bottom = std::min(work.bottom, work.top + 600);
  }
  const LONG available_w = work.right - work.left, available_h = work.bottom - work.top;
  if (available_w <= 0 || available_h <= 0) return;
  const LONG old_w = rect.right - rect.left, old_h = rect.bottom - rect.top;
  const LONG w = std::min(old_w, available_w), h = std::min(old_h, available_h);
  const LONG x = std::clamp(rect.left, work.left, work.right - w);
  const LONG y = std::clamp(rect.top, work.top, work.bottom - h);
  if (w == old_w && h == old_h && x == rect.left && y == rect.top) return;
  if (SetWindowPos(window, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE) && GetWindowRect(window, &rect)) {
    REXLOG_INFO("dbz3 compat: ventana {}x{} -> {}x{} (area {}x{})", old_w, old_h,
                rect.right - rect.left, rect.bottom - rect.top, available_w, available_h);
  }
#endif
}

bool EffectiveFullscreen() { return !graphics_compat.safe && FullscreenMode() != "windowed"; }

std::string GraphicsCompatibilityNotice() {
  const auto& state = graphics_compat;
  if (!state.enabled) return {};
  using i18n::T;
  std::string notice;
  auto add = [&](const char* text) {
    if (!notice.empty()) notice += ' ';
    notice += text;
  };
  if (state.safe) add(T("Modo seguro por un cierre durante el arranque: ventana, escala 1x y sin filtros en esta sesión.",
                        "Safe mode after an interrupted startup: windowed, 1x scale and no filters for this session."));
  else if (state.low_memory) add(T("Memoria limitada: escala 1x y sin mejoras de textura en esta sesión.",
                                  "Limited memory: 1x scale and no texture enhancement for this session."));
  if (state.backend != state.requested_backend || state.adapter_invalid) {
    add(state.backend == "vulkan" ? T("Se inició con Vulkan.", "Started with Vulkan.")
                                  : T("Se inició con Direct3D 12.", "Started with Direct3D 12."));
    if (state.adapter_invalid) add(T("La GPU elegida no admite Direct3D 12 o ya no está disponible.",
                                     "The selected GPU is unavailable or does not support Direct3D 12."));
  }
  if (state.no_tearing && VrrEnabled() && !state.safe)
    add(T("Frecuencia variable (VRR) no disponible.", "Variable refresh rate (VRR) unavailable."));
  if (!ReduceGraphicsLoad() && EffectivePresentEffect() != PresentEffect())
    add(PresentEffect() == "dlss" ? T("DLSS no está disponible con Vulkan; se pidió FSR 3.",
                                     "DLSS is unavailable with Vulkan; FSR 3 was requested.")
                                  : T("Falta FidelityFX para Direct3D 12; se usa FSR 1.",
                                      "FidelityFX for Direct3D 12 is missing; using FSR 1."));
  return notice;
}

void ApplyUserSettingsToSdk() {
  (void)Xv2Cpk();   // tambien al saltarse el launcher: los lectores reciben la carpeta persistida
  // NOTE: do NOT set the "resolution" or "fullscreen" cvars here. Both would
  // resize/fullscreen the host window before the pre-game launcher is shown,
  // making the launcher huge or borderless. They are applied on Play via
  // ApplyWindowSizeToSdk() so the launcher always opens windowed at 1280x720.
  // If the quality preset is "auto", apply the GPU-detected profile first so
  // the individual cvars below carry the recommended values (once per process,
  // see ApplyQualityPresetIfAuto).
  ApplyQualityPresetIfAuto();
  ArmGpuCrashDiagnostics();
  // Re-detect the texture packs in mods/ (a pack is a folder with the dump's
  // `<hash>_<W>x<H>_<FOURCC>.dds` files). This runs before the GPU plugin loads,
  // so it must be set here and not only saved to the TOML.
  RefreshTexturePacks();
  REXCVAR_SET(present_effect, EffectivePresentEffect());
  REXCVAR_SET(user_language, static_cast<uint32_t>(GuestLanguage()));
  if (JapaneseUiOnly()) {
    REXLOG_INFO("dbz3 idioma: datos EU, interfaz ja, juego en (data_eng.afs)");
  }
  // Host graphics backend (d3d12/vulkan). Read by the runtime when it loads
  // the GPU plugin during SetupPresentation, so it must be set before then.
  // The GPU plugin resolves dbz3_intel_rapido after it knows the actual adapter.
  // An early SetFlagByName could fail before registration or overwrite a TOML override.
  std::string backend = EffectiveGraphicsBackend();
#if REX_PLATFORM_WIN32
  if (!graphics_compat.enabled && backend != "vulkan" && !D3D12Usable()) {
    static bool warned = false;
    if (!warned) {
      warned = true;
      REXLOG_WARN(
          "dbz3: Direct3D 12 no disponible en este equipo (GPU sin D3D12 11_0, driver o escritorio "
          "remoto): se usa Vulkan. Actualiza el driver de la grafica si el juego no arranca.");
    }
    backend = "vulkan";
  }
#endif
  rex::cvar::SetFlagByName("gpu_backend", backend);
  // VRR must be set BEFORE the swapchain is created (the D3D12 presenter reads
  // this cvar while creating the swap chain in SetupPresentation). This runs in
  // OnPreSetup, ahead of the swapchain creation, so the swapchain gets
  // DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING only if the user enabled VRR. Default is
  // OFF (clean-divisor frame cap alone gives even pacing on any panel).
  rex::cvar::SetFlagByName("d3d12_allow_variable_refresh_rate_and_tearing",
                           (VrrEnabled() && !graphics_compat.safe && !graphics_compat.no_tearing) ? "true" : "false");
  // Set the internal render scale BEFORE the GPU plugin registers its cvars
  // (Runtime::Setup). The SDK defers unknown-config values until the cvar
  // registers, so TextureCache/RenderTargetCache pick up the right scale.
  int32_t scale = EffectiveRenderScale();
  rex::cvar::SetFlagByName("draw_resolution_scale_x", std::to_string(scale));
  rex::cvar::SetFlagByName("draw_resolution_scale_y", std::to_string(scale));
  // Low resolution (issue #29): a non hi-def widescreen mode makes the game select its 640x360 SD picture. Only
  // touched when on, or to undo our own 640x480 (the SDK cvars may have been saved in the user file).
  if (LowResEnabled()) {
    rex::cvar::SetFlagByName("video_mode_width", "640");
    rex::cvar::SetFlagByName("video_mode_height", "480");
  } else if (GetSdkInt("video_mode_width") == 640 && GetSdkInt("video_mode_height") == 480) {
    rex::cvar::SetFlagByName("video_mode_width", "1280");
    rex::cvar::SetFlagByName("video_mode_height", "720");
  }

  // Input: backend (before the input drivers are created in Setup), deadzone
  // (applied on the merged state), rumble (gates vibration), MnK emulation
  // toggle + mouse mode, and the keyboard bindings.
  rex::cvar::SetFlagByName("input_backend", InputBackend());
  SetSdkDouble("deadzone", Deadzone());
  SetSdkBool("rumble", RumbleEnabled());
  SetSdkBool("mnk_mode", MnkMode() || graphics_compat.safe);
  SetSdkBool("mnk_mouse", MnkMouse());
  SetSdkDouble("mnk_sensitivity", MnkSensitivity());
#define DBZ3_FORWARD_KEYBIND(name) \
  SetSdkString("keybind_" #name, Keybind(#name))
  DBZ3_FORWARD_KEYBIND(a);
  DBZ3_FORWARD_KEYBIND(b);
  DBZ3_FORWARD_KEYBIND(x);
  DBZ3_FORWARD_KEYBIND(y);
  DBZ3_FORWARD_KEYBIND(left_trigger);
  DBZ3_FORWARD_KEYBIND(right_trigger);
  DBZ3_FORWARD_KEYBIND(left_shoulder);
  DBZ3_FORWARD_KEYBIND(right_shoulder);
  DBZ3_FORWARD_KEYBIND(lstick_up);
  DBZ3_FORWARD_KEYBIND(lstick_down);
  DBZ3_FORWARD_KEYBIND(lstick_left);
  DBZ3_FORWARD_KEYBIND(lstick_right);
  DBZ3_FORWARD_KEYBIND(lstick_press);
  DBZ3_FORWARD_KEYBIND(rstick_up);
  DBZ3_FORWARD_KEYBIND(rstick_down);
  DBZ3_FORWARD_KEYBIND(rstick_left);
  DBZ3_FORWARD_KEYBIND(rstick_right);
  DBZ3_FORWARD_KEYBIND(rstick_press);
  DBZ3_FORWARD_KEYBIND(dpad_up);
  DBZ3_FORWARD_KEYBIND(dpad_down);
  DBZ3_FORWARD_KEYBIND(dpad_left);
  DBZ3_FORWARD_KEYBIND(dpad_right);
  DBZ3_FORWARD_KEYBIND(back);
  DBZ3_FORWARD_KEYBIND(start);
  DBZ3_FORWARD_KEYBIND(guide);
#undef DBZ3_FORWARD_KEYBIND

  REXLOG_INFO("dbz3: applied user settings -> present_effect={} internal_scale={}x lang={} backend={} preset={}",
              REXCVAR_GET(present_effect), scale, LanguageName(Language()),
              graphics_compat.enabled ? backend : GpuBackend(),
              QualityPreset());
}

// Apply the selected window size and fullscreen mode ("resolution"/"fullscreen"
// cvars). Called on Play so the launcher stays windowed at 1280x720 and the
// Apply the selected fullscreen mode ("fullscreen" cvar). Called on Play so
// the launcher stays windowed and the game opens in the chosen mode.
void ApplyWindowSizeToSdk() {
  REXCVAR_SET(fullscreen, EffectiveFullscreen());
  REXLOG_INFO("dbz3: applied window mode -> fullscreen={}",
              REXCVAR_GET(fullscreen) ? "true" : "false");
}

void ApplyRuntimeSettingsToSdk(bool for_game) {
  // Re-assert the render scale (in case the cvar was read already), plus the
  // runtime-only cvars that only exist after the GPU plugin has registered.
  int32_t scale = EffectiveRenderScale();
  SetSdkInt("draw_resolution_scale_x", scale);
  SetSdkInt("draw_resolution_scale_y", scale);
  // The SDK's `vsync` cvar drives the GUEST vblank pacing (GraphicsSystem's
  // vsync worker): with it enabled the guest ticks at 60 Hz and the game runs
  // at its intended speed. With it disabled the guest vblank runs at ~1000 Hz
  // and the game logic runs ~16x too fast (the classic "juego acelerado").
  // The game MUST run at 60 Hz, so always force it on here regardless of the
  // launcher toggle (which no longer exists for this reason).
  if (!REXCVAR_GET(dbz3_vsync)) {
    REXLOG_WARN("dbz3: vsync was disabled; forcing it ON so the game runs at its 60 Hz speed");
  }
  SetSdkBool("vsync", true);
  SetSdkBool("native_2x_msaa", !ReduceGraphicsLoad() && REXCVAR_GET(dbz3_native_2x_msaa));
  SetSdkInt("anisotropic_override", REXCVAR_GET(dbz3_anisotropic));
  // HD textures (runtime texture upscale). The graphics texture cache is
  // initialized right after these settings are applied, so the value here is
  // what governs the upscale pipeline for this session (hence "restart
  // required" in the UI).
  // dsPGPU: en integradas / poca VRAM se limita el factor (ver
  // SafeHdTextureFactor). El valor pedido se conserva en dbz3_hd_textures.
  const int32_t hd_requested = REXCVAR_GET(dbz3_hd_textures);
  const int32_t hd_effective = ReduceGraphicsLoad() ? 1 : HdTexturesEffective();
  SetSdkInt("dbz3_texture_upscale", hd_effective);
  if (hd_effective != hd_requested && !ReduceGraphicsLoad()) {
    const GpuMemoryInfo gpu = DetectGpuMemory();
    REXLOG_INFO("dbz3: HD textures {}x pedido -> {}x (GPU {} {} MB, integrada={}, RAM {} MB), "
                "limitado por memoria (VRAM/RAM)",
                hd_requested, hd_effective, GpuVendorName(gpu.vendor_id), gpu.dedicated_mb,
                gpu.integrated ? 1 : 0, HostRamMb());
  }
  SetSdkInt("dbz3_upscale_max_texels", REXCVAR_GET(dbz3_hd_texture_max_texels));
  // tPERF: en Automatico, cache de texturas menor en equipos flojos. En el
  // tablero de B2 la cache 384/768 retiene ~235 MB de VRAM y ~260 MB de commit
  // de mas (medido con 1 GB de GPU simulada: 736 -> 501 MB y 2.110 -> 1.846 MB,
  // 60 fps). En B3 el ahorro es ~20 MB y no rompe nada. En Personalizado no se
  // toca: manda lo que haya elegido el usuario.
  if (QualityPreset() == "auto") {
    const GpuMemoryInfo gpu = DetectGpuMemory();
    const uint64_t ram_mb = HostRamMb();
    const bool conocido = gpu.integrated || gpu.dedicated_mb > 0 || ram_mb > 0;
    const bool flojo = conocido && (gpu.integrated || gpu.dedicated_mb < 3072 ||
                                    (ram_mb > 0 && ram_mb <= 5120));
    SetSdkInt("texture_cache_memory_limit_soft", flojo ? 96 : 384);
    SetSdkInt("texture_cache_memory_limit_hard", flojo ? 192 : 768);
    if (flojo) {
      REXLOG_INFO("dbz3: cache de texturas 96/192 (equipo flojo: GPU {} {} MB, "
                  "integrada={}, RAM {} MB)",
                  GpuVendorName(gpu.vendor_id), gpu.dedicated_mb, gpu.integrated ? 1 : 0, ram_mb);
    }
  }
  // The upscaler and its render resolution apply live (v1.4.0). dbz3_fsr_quality
  // is the pre-1.4 value: it never lowered the render resolution, so it is not
  // forwarded (its old default "quality" would now halve the picture at 2x).
  const auto effect = EffectivePresentEffect();
  SetSdkString("present_effect", effect);
  if (graphics_compat.enabled) {
    REXLOG_INFO("dbz3 compat: escalado pedido={} efectivo={} teclado={}", PresentEffect(), effect, GetSdkBool("mnk_mode"));
  }
  {
    const std::string render = image::IsAutomatic(QualityPreset()) ? "native" : FsrRender();
    SetSdkString("present_fsr_quality_mode", render == "native" ? "nativeaa" : render);
  }
  // The frame rate panel (F3) is the Dev tab's "Show FPS".
  SetSdkBool("debug_overlay", REXCVAR_GET(dbz3_show_fps));
  SetSdkDouble("present_fsr_sharpness_reduction", REXCVAR_GET(dbz3_fsr_sharpness));
  if (image::HasDetailSlider("fsr3"))
    SetSdkDouble("present_fsr3_sharpness", REXCVAR_GET(dbz3_fsr3_detail));
  if (image::HasDetailSlider("dlss"))
    SetSdkDouble("present_dlss_sharpness", REXCVAR_GET(dbz3_dlss_detail));
  SetSdkDouble("present_cas_additional_sharpness", REXCVAR_GET(dbz3_cas_sharpness));
  // Present-time filters and GPU plugin switches (these cvars are registered by
  // the time this runs: OnPostSetup). swap_post_effect runs before the upscaler,
  // so FXAA composes with FSR/CAS.
  const bool light = ReduceGraphicsLoad() || LightImage();
  SetSdkString("swap_post_effect", light ? "none" : REXCVAR_GET(dbz3_fxaa));
  SetSdkBool("present_dither", !light && REXCVAR_GET(dbz3_present_dither));
  // Widescreen (issue #35): present_letterbox=false stretches the 16:9 guest
  // image to fill a wider window (no bars, distorted); keeping it true leaves
  // the 16:9 image centered with bars. The cvar is read at paint time, so this
  // is live.
  SetSdkBool("present_letterbox", REXCVAR_GET(dbz3_aspect) != "stretch");
  SetSdkDouble("dbz3_rim_light_scale", HdRimLight());
  SetSdkInt("dbz3_relight_level", light ? 0 : Relight());
  SetSdkBool("async_shader_compilation", REXCVAR_GET(dbz3_async_shaders));
  SetSdkBool("occlusion_query_enable", REXCVAR_GET(dbz3_occlusion_queries));
  // Real audio controls. `audio_gain` is the output gain the SDL callback
  // multiplies the mix by and `audio_mute` hard-silences it, both registered by
  // the SDK's audio driver. (The old code wrote a non-existent `master_volume`
  // cvar and forced audio_mute=false, which is why the volume sliders and the
  // mute toggle never did anything.)
  SetSdkDouble("audio_gain", REXCVAR_GET(dbz3_master_volume));
  SetSdkBool("audio_mute", REXCVAR_GET(dbz3_mute));
  // Focus behaviour: the SDK's audio driver silences the mix while the window is
  // in the background (the app writes `dbz3_window_focused` on focus changes).
  SetSdkBool("dbz3_mute_unfocused", MuteUnfocused());
  REXCVAR_SET(dbz1_diag_logging, DiagLogging() && DevMode());

  // The D3D12 presenter always calls Present(0) (never waits for vsync), so
  // the "vsync" cvar has no host-present meaning: it only paces the guest
  // vblank above. The host present rate is throttled by the real `frame_cap`
  // cvar (added to the 0.10 presenter) which the launcher maps to dbz3_frame_cap.
  // The cap is applied only for the game; before Play the launcher's ImGui
  // repaints are capped at 60 by main.cpp (OnPostSetup).
  REXCVAR_SET(host_present_from_non_ui_thread, true);
  // The game paces its main loop by the guest vblank; keep it at 60 Hz (never
  // raise it or the game logic would run faster than intended).
  REXCVAR_SET(video_mode_refresh_rate, 60.0);
  int32_t cap = SafeFrameCap(FrameCap());
  if (for_game) {
    SetSdkInt("frame_cap", cap);
  }
  REXLOG_INFO(
      "dbz3: applied runtime settings -> internal_scale={}x vsync={} msaa={} aniso={} "
      "hd_tex={}x "
      "fsr_quality={} fsr_sharpness={} cas_sharpness={} fxaa={} dither={} aspect={} "
      "async_shaders={} occ_queries={} mnk_sens={} "
      "audio_gain={} mute={} mute_unfocused={} dim_unfocused={} host_present={} vrr={} cap={}",
      scale, GetSdkBool("vsync") ? "true" : "false",
      GetSdkBool("native_2x_msaa") ? "true" : "false", GetSdkInt("anisotropic_override"),
      GetSdkInt("dbz3_texture_upscale"),
      GetSdkString("present_fsr_quality_mode"), GetSdkDouble("present_fsr_sharpness_reduction"),
      GetSdkDouble("present_cas_additional_sharpness"), GetSdkString("swap_post_effect"),
      GetSdkBool("present_dither") ? "true" : "false",
      REXCVAR_GET(dbz3_aspect),
      GetSdkBool("async_shader_compilation") ? "true" : "false",
      GetSdkBool("occlusion_query_enable") ? "true" : "false",
      GetSdkDouble("mnk_sensitivity"),
      GetSdkDouble("audio_gain"),
      GetSdkBool("audio_mute") ? "true" : "false",
      GetSdkBool("dbz3_mute_unfocused") ? "true" : "false",
      DimUnfocused() ? "true" : "false",
      REXCVAR_GET(host_present_from_non_ui_thread) ? "true" : "false",
      GetSdkBool("d3d12_allow_variable_refresh_rate_and_tearing") ? "true" : "false",
      for_game ? GetSdkInt("frame_cap") : 0);
}

}  // namespace dbz3::settings


namespace dbz3::image {
namespace {
const char* Filter(std::string_view value) {
  if (value == "fsr") return "FSR 1";
  if (value == "fsr3" || value == "fsr2") return "FSR 3";
  if (value == "dlss") return "DLSS";
  if (value == "dlaa") return "DLAA";
  if (value == "cas") return "CAS";
  if (value == "bilinear") return dbz3::i18n::T("Básico", "Basic");
  return dbz3::i18n::T("Sin datos del motor", "No engine data");
}

const char* Reason(std::string_view code) {
  if (code == "native") return dbz3::i18n::T("Sin ampliación", "No upscaling");
  if (code == "no_scene") return dbz3::i18n::T("Sin escena 3D", "No 3D scene");
  if (code == "no_motion") return dbz3::i18n::T("Sin movimiento válido", "No motion data");
  if (code == "intel") return dbz3::i18n::T("Intel en pruebas", "Intel testing");
  if (code == "downsample") return dbz3::i18n::T("Imagen reducida", "Downscaled");
  if (code == "ngx_missing" || code == "ffx_missing") return dbz3::i18n::T("Falta la biblioteca", "Missing library");
  if (code == "ngx_unsupported") return dbz3::i18n::T("GPU no compatible", "Unsupported GPU");
  if (code == "ngx_size") return dbz3::i18n::T("Tamaño incompatible", "Unsupported size");
  if (code == "ngx_create" || code == "ngx_eval" || code == "ffx_error") return dbz3::i18n::T("Falló el filtro", "Filter failed");
  if (code == "disabled") return dbz3::i18n::T("Filtro apagado", "Filter off");
  if (code == "backend") return dbz3::i18n::T("Requiere Direct3D 12", "Needs Direct3D 12");
  return dbz3::i18n::T("Compatibilidad", "Compatibility");
}

std::string CompatibilityReason() {
  using namespace dbz3::settings;
  if (graphics_compat.safe) return dbz3::i18n::T("Modo seguro", "Safe mode");
  if (graphics_compat.low_memory) return dbz3::i18n::T("Memoria limitada", "Low memory");
  if (PresentEffect() != EffectivePresentEffect())
    return Reason(EffectiveGraphicsBackend() == "vulkan" ? "backend" : "ffx_missing");
  return {};
}
}  // namespace

const char* PresetName(int index) {
  switch (index) {
    case 0: return dbz3::i18n::T("Automático", "Automatic");
    case 1: return dbz3::i18n::T("Rendimiento", "Performance");
    case 2: return dbz3::i18n::T("Calidad", "Quality");
    default: return dbz3::i18n::T("Personalizado", "Custom");
  }
}
const char* PresetHelp(int index) {
  switch (index) {
    case 0: return dbz3::i18n::T("Adapta la imagen a tu equipo y pantalla.", "Matches the picture to your computer and screen.");
    case 1: return dbz3::i18n::T("Usa 720p y reduce los efectos para equipos modestos.", "Uses 720p and fewer effects for slower PCs.");
    case 2: return dbz3::i18n::T("Prioriza el detalle. Si hay tirones, prueba Rendimiento.", "Favors detail. Try Performance if the game stutters.");
    default: return dbz3::i18n::T("Elige la resolución, el filtro y la nitidez.", "Choose resolution, filter and sharpness.");
  }
}

bool HasDetailSlider(const std::string& effect) {
  if (effect == "fsr3") return rex::cvar::GetFlagInfo("present_fsr3_sharpness") != nullptr;
  if (effect == "dlss") return rex::cvar::GetFlagInfo("present_dlss_sharpness") != nullptr;
  return effect == "fsr" || effect == "cas";
}

void ChangePreset(const std::string& value) {
  settings::SetQualityPreset(value);
  settings::ApplyQualityPreset();
}

Status ReadStatus() {
  Status result;
  result.reason = CompatibilityReason();
#if REX_PLATFORM_WIN32
  // INTERFAZ v1. Old SDKs may not have the header or the optional export.
  using Read = int (__cdecl*)(Dbz3UpscaleInfo*, uint32_t);
  static const Read read = reinterpret_cast<Read>(
      GetProcAddress(GetModuleHandleW(L"rexruntime.dll"), "Dbz3GetUpscaleInfo"));
  Dbz3UpscaleInfo data{};
  if (read && read(&data, sizeof(data)) && data.draw_height && data.output_height) {
    data.effective[sizeof(data.effective) - 1] = 0;
    data.reason[sizeof(data.reason) - 1] = 0;
    result.measured = true;
    result.draw = std::to_string(data.draw_height) + "p";
    result.output = std::to_string(data.output_height) + "p";
    result.effect = Filter(data.effective);
    const auto requested = settings::PresentEffect();
    result.selected = Filter(requested);
    result.matches = result.selected == result.effect ||
                     (requested == "dlss" && result.effect == "DLAA");
    result.reduced = std::string_view(data.reason) == "downsample";
    result.awaiting_scene = std::string_view(data.reason) == "no_scene" &&
                            result.reason.empty() && (requested == "fsr3" || requested == "dlss");
    std::string_view reasons(data.reason);
    while (!reasons.empty()) {
      const auto end = reasons.find(',');
      const auto reason = Reason(reasons.substr(0, end));
      if (result.reason.find(reason) == std::string::npos) {
        if (!result.reason.empty()) result.reason += " · ";
        result.reason += reason;
      }
      if (end == std::string_view::npos) break;
      reasons.remove_prefix(end + 1);
    }
    return result;
  }
#endif
  result.effect = dbz3::i18n::T("Sin datos del motor", "No engine data");
  return result;
}

std::string Summary(bool in_game, const Status& info) {
  std::string text;
  if (info.measured) {
    text = std::string(dbz3::i18n::T("Dibuja a", "Renders at")) + " " + info.draw + "  ·  " + dbz3::i18n::T("Muestra a", "Displays at") + " " + info.output +
           "  ·  " + dbz3::i18n::T("Filtro activo", "Active filter") + "  ·  " + info.effect;
  } else {
    const auto effect = settings::EffectivePresentEffect();
    const bool scales = effect == "fsr" || effect == "fsr3" || effect == "fsr2" || effect == "dlss";
    const bool use_mode = scales && !IsAutomatic(settings::QualityPreset());
    const auto scale = InputScale(settings::EffectiveRenderScale(), use_mode ? settings::FsrRender() : "native");
    const auto height = settings::LowResEnabled() ? 360 :
        settings::LowRenderHeight() > 0 ? settings::LowRenderHeight() : 720;
    text = std::string(dbz3::i18n::T("Al iniciar", "At launch")) + "  ·  " +
           dbz3::i18n::T("Dibuja a", "Renders at") + " " + std::to_string(height * scale) + "p";
    if (!in_game) {
      static const auto desktop = settings::PictureDisplay();
      if (desktop.height > 0) text += std::string("  ·  ") + dbz3::i18n::T("Pantalla", "Display") +
                                      " " + std::to_string(desktop.height) + "p";
    }
    text += std::string("  ·  ") + Filter(effect);
    if (in_game) text += std::string("  ·  ") + info.effect;
  }
  const auto reason = in_game ? info.reason : CompatibilityReason();
  char explanation[384]{};
  if (info.reduced && reason == Reason("downsample"))
    std::snprintf(explanation, sizeof(explanation), dbz3::i18n::T("La imagen se reduce de %s a %s.", "The image is reduced from %s to %s."),
                  info.draw.c_str(), info.output.c_str());
  else if (info.awaiting_scene)
    std::snprintf(explanation, sizeof(explanation), dbz3::i18n::T("%s se usará cuando haya una escena 3D compatible.", "%s will be used in a compatible 3D scene."), info.selected.c_str());
  if (explanation[0]) text += std::string("\n") + explanation;
  else if (!reason.empty()) text += "\n" + reason;
  return text;
}

// The SDK draws F3. Return a single translated snapshot, never a borrowed string.
#if REX_PLATFORM_WIN32
#define DBZ3_IMAGE_API __declspec(dllexport)
#else
#define DBZ3_IMAGE_API __attribute__((visibility("default")))
#endif
extern "C" DBZ3_IMAGE_API int Dbz3ImagePanel(char (*rows)[2][128], uint32_t bytes) {
  if (!rows || (bytes != 5 * sizeof(*rows) && bytes != 6 * sizeof(*rows))) return 0;
  auto row = [&](int i, const char* label, const std::string& value) {
    std::snprintf(rows[i][0], 128, "%s", label);
    std::snprintf(rows[i][1], 128, "%s", value.c_str());
  };
  auto status = ReadStatus();
  if (!status.measured) {
    const auto real = rex::perf::GetRenderInfo();
    if (real.frontbuffer_height && real.scale_y)
      status.draw = std::to_string(real.frontbuffer_height * real.scale_y) + "p";
  }
  row(0, dbz3::i18n::T("Juego", "Game"), dbz3::i18n::T("Pantalla", "Display"));
  row(1, dbz3::i18n::T("Dibuja a", "Renders at"), status.draw);
  row(2, dbz3::i18n::T("Muestra a", "Displays at"), status.output);
  row(3, dbz3::i18n::T("Activo", "Active"), status.effect);
  row(4, status.matches || status.selected.empty() ? dbz3::i18n::T("Motivo", "Reason") : status.selected.c_str(),
      status.reason.substr(0, status.reason.find(" · ")));
  if (bytes == 6 * sizeof(*rows)) row(5, dbz3::i18n::T("Por cuadro", "Per frame"), "");
  return 1;
}
#undef DBZ3_IMAGE_API
}  // namespace dbz3::image
