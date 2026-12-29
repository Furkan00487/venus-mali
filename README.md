# venus-mali

Patched Mesa Venus (`libvulkan_virtio.so`) and Termux Android `virglrenderer` (`virgl_test_server` + `virgl_render_server`) builds for zero-copy DRI3 `AHardwareBuffer` presentation (`1255`, `1256`, `1257`) with `modern-termux-advanced` (`-glamor` / `-glamor-extra`).

> **CPU target:** Optimized for **ARMv8.2-A+** (`Cortex-A55` / `Cortex-A78`, e.g., Samsung Galaxy A25 / Exynos 1280):
> `-O3 -march=armv8.2-a+crypto+fp16+dotprod -mtune=cortex-a78` with `ThinLTO` on NDK `clang` (`virglrenderer`). Mesa `26.2.8` disables LTO (`-Db_lto=false`, unsupported by upstream `meson.build`). No `-ffast-math` / `-Ofast`.

## Contents

- `patches/virglrenderer-termux/` — pinned patches from `termux/termux-packages` `packages/virglrenderer` (`1.3.0-3`).
- `patches/virglrenderer/0100-venus-mali-ahb-zero-copy.patch` —
  - Moves `venus-ahb-shim.c` workarounds directly into `virglrenderer` (`vkr_physical_device.c`, `vkr_device.c` mutex destroy order, `vkr_library.c` pinned `libvulkan` on Android).
  - Allocates 2D `AHardwareBuffer` (`R8G8B8A8_UNORM` / `B8G8R8A8_UNORM`) for dedicated swapchain images.
  - Adds `VCMD_RESOURCE_EXPORT_AHB_SOCKET = 39` + `RENDER_CONTEXT_OP_EXPORT_AHB_SOCKET` to send `AHardwareBuffer` handles via `AHardwareBuffer_sendHandleToUnixSocket()` on a detached thread.
- `patches/mesa/0001-venus-mali-ahb-wsi-1255-1256-1257.patch` —
  - Adds `export_ahb_socket` callback across `vn_renderer`, `vn_renderer_vtest`, `vn_wsi`, `wsi_device`, and `wsi_common_x11`.
  - Detects Termux:X11 modifiers (`1255`, `1256`, `1257`) and bridges a `socketpair()` between `virgl_render_server` and `xcb_dri3_pixmap_from_buffers()`.
  - Falls back cleanly to `raw fd` (`modifier 0`) when running against stock `virglrenderer` or when `TX11_AHB_ZERO_COPY=0`.
- `poc/` — standalone PRoot glibc <-> Termux Bionic `socketpair` + `AHardwareBuffer_sendHandleToUnixSocket` verification programs.

## Runtime Setup (Host / Termux)

Run `install-virgl/bin/virgl_test_server` as `virgl_test_server` (required for `--no-virgl --venus`) with `RENDER_SERVER_EXEC_PATH` pointing to `install-virgl/libexec/virgl_render_server_wrapper.sh`, which launches `virgl_render_server` under `argv[0]=virgl_test_server_android` and sets `wrapper_icd.aarch64.json` + `LD_LIBRARY_PATH`.

CI caches `apt`/`.deb`, `pip` wheels, source tarballs, and `ccache`, and skips runs on `README.md` / `poc/**`-only pushes.

## Environment Flags (Guest / PRoot)

- `TX11_AHB_ZERO_COPY=0` — force fallback to `raw fd` (`modifier 0`).
- `TX11_AHB_RGBA=0` — force modifier `1255` instead of `1257` for `R8G8B8A8` swapchains.
- `TX11_AHB_FLIPPED=1` — send modifier `1256` (`LORIE_AHARDWAREBUFFER_FLIPPED_SOCKET_FD`).
