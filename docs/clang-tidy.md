# Running Clang-Tidy

* Add `"checkout_clang_tidy": True` to `.gclient` file in the `custom_vars`
  (or use `standalone-maximal.gclient` which includes this).

  ```py
  "custom_vars": {
    "checkout_clang_tidy": True,
  }
  ```
* `gclient sync`
* Set up a build directory for the configuration you want to run. It doesn't
  need to be built yet. This can be a native build or a cross-compiled build.
* Run `tools/run-tricium-clang-tidy.py --help` for instructions. Running the
  tool with `--default` takes about 12 minutes on a 10-core M1 Pro laptop.
* This will output a json file with the full findings, and a txt file with the
  output of the script (which is somewhat readable - search for `warning:`).

Tips:

* It's recommended to [set up clangd](./development-tips.md) and open a file
  in your IDE to see the errors in context (and to get an autofix button).
  In VSCode you can `less` the summary file to your terminal and then
  cmd-click/ctrl-click the lines to take you to the exact source line.
* You can use `clang-tidy` to process a single file like so:
  `third_party/llvm-build/Release+Asserts/bin/clang-tidy -p out/debug SOURCE_FILES...`
  * It may be possible to apply fixes using `--checks=-*,CHECKS,TO,FIX --fix`.
    However, this often corrupts files and it's not yet understood why.
    Possibly because Clang-Tidy is mishandling header files in isolation
    (when bypassing those errors using `--fix-errors`).

For additional info on running Clang-Tidy locally, see
[these instructions](https://chromium.googlesource.com/chromium/src/+/main/docs/clang_tidy.md).
