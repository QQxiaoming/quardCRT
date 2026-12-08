# Agent Guide

## Project conventions

- Use Qt 6.9 or newer and QMake (`quardCRT.pro`), not CMake.
- Keep this Qt Widgets application working on Windows, Linux, and macOS.
- The application uses C++17. Follow the surrounding code's naming, formatting, Qt signal/slot, and translation patterns.
- For UI changes, run `~/Qt/6.11.0/gcc_64/bin/lupdate-pro ./quardCRT.pro` from the repository root and complete missing translations at least for English and Chinese (`zh_CN` and `zh_HK`). In `quardCRT_en_US.ts`, remove the `unfinished` marker and leave the translation empty so the English source text is used.
- After updating translations, run `python3 generate_report.py` from the `lang/` directory to refresh the translation progress reports.
- Keep changes focused and preserve behavior on all supported platforms. Avoid platform-specific APIs unless guarded appropriately.
- See [DEVELOPNOTE.md](./DEVELOPNOTE.md) for dependency and packaging build details.

## Build and tests

- Build with a Qt 6.9+ QMake kit configured for the target platform. Use an out-of-source build directory so generated files do not pollute the source tree.
- Unit tests are standalone Qt Test applications under `unit_tests/`; each suite has its own `.pro` file and is built/run separately.
- For example, from the repository root, build and run the quick-connect tests with:

  ```sh
  mkdir -p build/unit_tests/quickconnectwindow
  cd build/unit_tests/quickconnectwindow
  qmake ../../../unit_tests/quickconnectwindow/quickconnectwindow_test.pro
  make
  QT_QPA_PLATFORM=offscreen ./tst_quickconnectwindow
  ```

- On Windows, use the make tool matching the selected QMake kit (for example, `mingw32-make`).
- For widget tests, use Qt Test's GUI-capable application main and run headlessly with the platform's offscreen plugin when available. Do not require a live SSH server or real credentials in unit tests.
