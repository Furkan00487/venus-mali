# venus-mali

Patched Mesa Venus (`libvulkan_virtio.so`) and Termux Android `virglrenderer` (`virgl_test_server` + `virgl_render_server`) builds for zero-copy DRI3 `AHardwareBuffer` (AFBC) presentation (`1255`, `1256`, `1257`) with `modern-termux-advanced` (`-glamor` / `-glamor-extra`).

> **CPU target:** Built for **ARMv8.2-A+** (`Cortex-A55` / `Cortex-A78`, e.g., Samsung Galaxy A25 5G / Exynos 1280 / Mali-G68):
> `-O3 -march=armv8.2-a+crypto+fp16+dotprod -mtune=cortex-a78` with `ThinLTO` on NDK `r27c` `clang` (`virglrenderer 1.3.0`). Mesa `26.2.8` disables LTO (`-Db_lto=false`, unsupported by upstream `meson.build`). No `-ffast-math` / `-Ofast`.

## Quick Start (Prebuilt Release)

No compilation is required. Download and install the latest GitHub Release (`install-virgl` + `install-virtio`) with automatic SHA-256 verification and `virtio_icd.aarch64.json` path setup:

```bash
curl -fsSL https://raw.githubusercontent.com/Furkan00487/venus-mali/main/scripts/setup.sh | bash
```

Default install path: `~/.local/share/venus-mali` (override with `VENUS_MALI_DIR=/your/path` or pin a release with `VENUS_MALI_TAG=v1.0.0`).

### Requirements

- **Device:** arm64 Android device with ARMv8.2-A+ CPU and Mali Vulkan 1.1+ (`SM-A256E` / Exynos 1280 / Mali-G68 tested).
- **Host (Termux):**
  - `modern-termux-advanced` (`-glamor` or `-glamor-extra`)
  - `vulkan-wrapper-android` providing `$PREFIX/share/vulkan/icd.d/wrapper_icd.aarch64.json`
  - `curl`, `tar`, `sha256sum`
- **Guest (PRoot):** `proot-distro` with `--shared-tmp` (and an empty bind for `/proc/bus/pci` if required by the app).

## Launch

### Host (Termux)

```bash
DEST="${VENUS_MALI_DIR:-$HOME/.local/share/venus-mali}"
termux-x11 :0 -glamor-extra &

LD_LIBRARY_PATH="${DEST}/install-virgl/lib" \
RENDER_SERVER_EXEC_PATH="${DEST}/install-virgl/libexec/virgl_render_server_wrapper.sh" \
"${DEST}/install-virgl/bin/virgl_test_server" \
  --multi-clients --no-fork --socket-path "${TMPDIR:-$PREFIX/tmp}/.virgl_test" --venus --no-virgl &
```

`virgl_render_server_wrapper.sh` invokes `virgl_render_server` under `argv[0]=virgl_test_server_android` and sets `LD_LIBRARY_PATH` plus `wrapper_icd.aarch64.json`.

### Guest (PRoot)

```bash
DEST="${VENUS_MALI_DIR:-$HOME/.local/share/venus-mali}"
export DISPLAY=:0
export VTEST_SOCKET_NAME=/tmp/.virgl_test
export VK_ICD_FILENAMES="${DEST}/install-virtio/share/vulkan/icd.d/virtio_icd.aarch64.json"
export VK_DRIVER_FILES="${VK_ICD_FILENAMES}"
export VN_PERF=no_fence_feedback,no_semaphore_feedback,no_event_feedback,no_query_feedback
```

### Guest Environment Flags

- `TX11_AHB_ZERO_COPY=0` — force fallback to `raw fd` (`modifier 0`).
- `TX11_AHB_RGBA=0` — send modifier `1255` instead of `1257` for `R8G8B8A8` swapchains.
- `TX11_AHB_FLIPPED=1` — send modifier `1256` (`LORIE_AHARDWAREBUFFER_FLIPPED_SOCKET_FD`).

## Verified Results (`SM-A256E`, Mali-G68, `modifier 1255`)

| App | Mode | Transfer (`transfers/5s`) | FPS | Result |
| --- | --- | --- | --- | --- |
| `vkcube` (`500x500`) | Zero-copy AFBC (`1255`) | `0 upload / 0 blit` | `36.8 FPS` | Clean, 0 crashes |
| `Antigravity Desktop` (`1080x2238`) | `-glamor` (`1255`) | `0 rgba upload / 0 blit` | `15.1 FPS` avg / `28.8 FPS` peak | Clean, 0 crashes |
| `Antigravity Desktop` (`1080x2238`) | `-glamor-extra` (`1255`) | `0 rgba upload / 0 blit` | `14.4 FPS` avg / `29.6 FPS` peak | Clean, 0 crashes, ~`78 MB` lower total RSS |

## Patches

- `patches/virglrenderer-termux/` — pinned patches from `termux/termux-packages` `packages/virglrenderer` (`1.3.0-3`).
- `patches/virglrenderer/0100-venus-mali-ahb-zero-copy.patch` —
  - Moves `venus-ahb-shim.c` workarounds into `virglrenderer` (`vkr_physical_device.c`, `vkr_device.c`, `vkr_library.c`).
  - Allocates 2D AFBC `AHardwareBuffer` (`R8G8B8A8_UNORM` / `B8G8R8A8_UNORM`, without `CPU_*` flags) for dedicated swapchain images with `BLOB` fallback.
  - Adds `VCMD_RESOURCE_EXPORT_AHB_SOCKET = 39` + `RENDER_CONTEXT_OP_EXPORT_AHB_SOCKET` to send `AHardwareBuffer` handles over a Unix `socketpair()`.
- `patches/virglrenderer/0101-venus-mali-ahb-ext-sync.patch` —
  - Keeps/adds `VkExternalMemoryImageCreateInfo(ANDROID_HARDWARE_BUFFER_BIT_ANDROID)` on external/modifier 2D `RGBA`/`BGRA` images and unlinks `DRM_FORMAT_MODIFIER` create structs.
  - Returns safe `rowPitch = align16(width) * 4` in `vkGetImageSubresourceLayout(2)` to avoid a Mali `SIGSEGV` on `OPTIMAL` external AHB images.
  - Queries `vkGetAndroidHardwareBufferPropertiesANDROID` for real `allocationSize` and `memoryTypeIndex` (`0x2` on Mali-G68), applied after the `best_size` check.
  - Rewrites `PRESENT_SRC_KHR` barriers (`CmdPipelineBarrier(2)`) and emits per-attachment (`present_mask`) release barriers after `CmdEndRenderPass(2)` targeting core Vulkan 1.1 `VK_QUEUE_FAMILY_EXTERNAL` for AFBC flush.
- `patches/mesa/0001-venus-mali-ahb-wsi-1255-1256-1257.patch` —
  - Adds `export_ahb_socket` callback across `vn_renderer`, `vn_renderer_vtest`, `vn_wsi`, `wsi_device`, and `wsi_common_x11`.
  - Detects Termux:X11 modifiers (`1255`, `1256`, `1257`) and bridges a `socketpair()` to `xcb_dri3_pixmap_from_buffers()`.
- `poc/` — standalone PRoot glibc <-> Termux Bionic `socketpair` + `AHardwareBuffer_sendHandleToUnixSocket` verification programs.

## License

Original patches (`0100`, `0101`, `patches/mesa/0001`), scripts, workflows, and `poc/` programs in this repository are licensed under the [MIT License](LICENSE).

Third-party components and patches retain their upstream licenses:

- **Mesa 3D (`26.2.8`):** MIT (and compatible permissive licenses; see https://docs.mesa3d.org/license.html).
- **`virglrenderer` (`1.3.0`):** MIT.
- **`patches/virglrenderer-termux/`:** Pinned from `termux/termux-packages` `packages/virglrenderer` (`1.3.0-3`), licensed under MIT per `termux-packages` `LICENSE.md`.
  - `0008-impl-dxtn-s3tc-texture-decompression.patch` embeds `gl4es-decompress.c` (MIT; Copyright (C) 2009 Benjamin Dobell, Glass Echidna; Copyright (c) 2012 Matthäus G. "Anteru" Chajdas).
  - `0011-use-android-vulkan.patch` is derived from `xMeM/termux-packages`.
