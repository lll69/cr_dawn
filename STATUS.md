# LiteRT-LM macOS Benchmark & Build Status

## 1. Goal
Run LiteRT-LM benchmarks on macOS Apple Silicon bots (`dawn-mac-arm64-apple-m2-rel`) by building the `litert_lm_advanced_main` target via Bazel from within GN/Ninja.

---

## 2. Issues Encountered & Root Cause Analysis

### A. Missing `install_name_tool` in GN Bot Environment
* **Symptom**: Bazel failed during repository rule fetching for `rules_python` (`@@python_3_13_aarch64-apple-darwin`) with:
  ```text
  rules_python:python_repository FAIL: repo.execute: python_repository.FixUpDyldIdPath:
  command: /usr/bin/install_name_tool -id @rpath/libpython3.13.dylib lib/libpython3.13.dylib
  xcode-select: note: No developer tools were found, requesting install.
  ```
* **Root Cause**: `rules_python` executes the hardcoded absolute path `/usr/bin/install_name_tool` to update dynamic library IDs on its downloaded hermetic CPython binaries. On macOS, `/usr/bin/*` developer tools are Apple shims that delegate to `xcrun`. Because bot runners do not have system Xcode installed or configured via `xcode-select`, the invocation failed.

### B. Recipe Discrepancy (`gn_v2.py` vs `dawn/bazel.py`)
* **`dawn/bazel.py` (Pure Bazel Recipe)**: Depends on the `depot_tools/osx_sdk` recipe module. The recipe downloads a full Xcode `.app` bundle into `cache/osx_sdk` and sets `DEVELOPER_DIR`. Because `DEVELOPER_DIR` points to a full Xcode installation with `usr/bin/xcrun`, `/usr/bin/install_name_tool` succeeds without manual intervention.
* **`gn_v2.py` (GN/Ninja Recipe)**: Does **not** download Xcode or use `osx_sdk`. Standard Chromium/Dawn GN builds use hermetic Clang (`third_party/llvm-build/Release+Asserts/bin`) and a minimal SDK sysroot slice (`build/mac_files/xcode_binaries`). GN passes explicit paths (`-isysroot`, `otoolpath`, `nmpath`) to compiler commands directly.
* **Hybrid Clash**: Because `litert-lm` is triggered as a GN action inside `gn_v2.py`, Bazel runs in the minimal GN environment without `osx_sdk` or a full Xcode installation.

### C. Secondary Failure When Pointing `DEVELOPER_DIR` to `xcode_binaries`
* **Symptom**: Setting `DEVELOPER_DIR` directly to `build/mac_files/xcode_binaries/Contents/Developer` failed with:
  ```text
  xcrun: error: invalid DEVELOPER_DIR path (...), missing xcrun at: .../Contents/Developer/usr/bin/xcrun
  ```
* **Root Cause**: Chromium's hermetic `xcode_binaries` is a stripped-down package containing only SDK headers and libraries, not `usr/bin/xcrun`. Apple's `/usr/bin/install_name_tool` wrapper strictly expects `$DEVELOPER_DIR/usr/bin/xcrun` to exist.

---

## 3. Solution Applied in `third_party/litert-lm/build_litert_lm.py`

`build_litert_lm.py` bridges the gap between GN's hermetic LLVM toolchain and Bazel without requiring changes to recipes or downloading full Xcode on the bots:

1. **Hermetic LLVM Tool Aliases (`.toolchain_bin`)**:
   * Creates symlinks mapping standard un-prefixed tool names to hermetic LLVM binaries in `third_party/llvm-build/Release+Asserts/bin` (e.g. `install_name_tool -> llvm-install-name-tool`, `otool -> llvm-otool`, `nm -> llvm-nm`, etc.).
   * Prepends `.toolchain_bin` and `llvm-build/.../bin` to `PATH`.

2. **Hermetic `DEVELOPER_DIR` with `xcrun` Shim (`.xcode_dev`)**:
   * Generates a lightweight `.xcode_dev/usr/bin/xcrun` Python shim.
   * Handles SDK queries (e.g. `--show-sdk-path` -> `build/mac_files/xcode_binaries/.../MacOSX.sdk`, `--show-sdk-version` -> `15.0`).
   * Intercepts calls from `/usr/bin/*` developer shims (like `/usr/bin/install_name_tool`) and delegates them directly to `llvm-install-name-tool` and other hermetic LLVM binaries.
   * Sets `DEVELOPER_DIR` and passes `--action_env=DEVELOPER_DIR` and `--repo_env=DEVELOPER_DIR` to Bazel.

3. **Cleanup**:
   * Ensures temporary directories (`.toolchain_bin` and `.xcode_dev`) are cleaned up in `finally:`.
