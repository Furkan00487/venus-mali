#!/data/data/com.termux/files/usr/bin/bash
set -euo pipefail

REPO="${VENUS_MALI_REPO:-Furkan00487/venus-mali}"
TAG="${VENUS_MALI_TAG:-latest}"
DEST="${VENUS_MALI_DIR:-$HOME/.local/share/venus-mali}"
TERMUX_PREFIX="${PREFIX:-/data/data/com.termux/files/usr}"
WRAPPER_ICD="${TERMUX_PREFIX}/share/vulkan/icd.d/wrapper_icd.aarch64.json"

missing=0
for tool in curl tar sha256sum; do
  if ! command -v "$tool" >/dev/null 2>&1; then
    echo "Missing required tool: $tool (install with: pkg install $tool)" >&2
    missing=1
  fi
done
if [ "$missing" -ne 0 ]; then
  exit 1
fi

if [ "$TAG" = "latest" ]; then
  BASE_URL="https://github.com/${REPO}/releases/latest/download"
else
  BASE_URL="https://github.com/${REPO}/releases/download/${TAG}"
fi

TMP_DIR="$(mktemp -d "${TMPDIR:-/data/data/com.termux/files/usr/tmp}/venus-mali.XXXXXX")"
trap 'rm -rf "$TMP_DIR"' EXIT

echo "Downloading venus-mali (${TAG}) from ${REPO}..."
curl -fL -o "${TMP_DIR}/sha256sums.txt" "${BASE_URL}/sha256sums.txt"
curl -fL -o "${TMP_DIR}/venus-mali-virgl-arm64.tar.gz" "${BASE_URL}/venus-mali-virgl-arm64.tar.gz"
curl -fL -o "${TMP_DIR}/venus-mali-virtio-arm64.tar.gz" "${BASE_URL}/venus-mali-virtio-arm64.tar.gz"

echo "Verifying SHA-256 checksums..."
(cd "$TMP_DIR" && sha256sum -c sha256sums.txt)

mkdir -p "$DEST"
rm -rf "${DEST}/install-virgl" "${DEST}/install-virtio"
tar -xzf "${TMP_DIR}/venus-mali-virgl-arm64.tar.gz" -C "$DEST"
tar -xzf "${TMP_DIR}/venus-mali-virtio-arm64.tar.gz" -C "$DEST"

chmod +x \
  "${DEST}/install-virgl/bin/virgl_test_server" \
  "${DEST}/install-virgl/libexec/virgl_render_server" \
  "${DEST}/install-virgl/libexec/virgl_render_server_wrapper.sh"

ICD_JSON="${DEST}/install-virtio/share/vulkan/icd.d/virtio_icd.aarch64.json"
VIRTIO_SO="${DEST}/install-virtio/lib/libvulkan_virtio.so"
mkdir -p "$(dirname "$ICD_JSON")"
cat > "$ICD_JSON" <<EOF
{
    "ICD": {
        "api_version": "1.3.0",
        "library_path": "${VIRTIO_SO}"
    },
    "file_format_version": "1.0.0"
}
EOF

echo ""
echo "Installed to: ${DEST}"
echo "Updated ICD:  ${ICD_JSON} -> ${VIRTIO_SO}"

if ! command -v termux-x11 >/dev/null 2>&1; then
  echo "Warning: termux-x11 not found (required: modern-termux-advanced with -glamor / -glamor-extra)." >&2
fi
if [ ! -f "$WRAPPER_ICD" ]; then
  echo "Warning: ${WRAPPER_ICD} not found (install vulkan-wrapper-android on Termux)." >&2
fi

cat <<EOF

Host (Termux) launch:
  termux-x11 :0 -glamor &
  LD_LIBRARY_PATH="${DEST}/install-virgl/lib" \\
  RENDER_SERVER_EXEC_PATH="${DEST}/install-virgl/libexec/virgl_render_server_wrapper.sh" \\
  "${DEST}/install-virgl/bin/virgl_test_server" \\
    --multi-clients --no-fork --socket-path "\${TMPDIR:-${TERMUX_PREFIX}/tmp}/.virgl_test" --venus --no-virgl &

Guest (PRoot) environment:
  export DISPLAY=:0
  export VTEST_SOCKET_NAME=/tmp/.virgl_test
  export VK_ICD_FILENAMES="${ICD_JSON}"
  export VK_DRIVER_FILES="${ICD_JSON}"
  export VN_PERF=no_fence_feedback,no_semaphore_feedback,no_event_feedback,no_query_feedback
EOF
