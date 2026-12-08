# Development Note

## Build Instructions

### Upstream Dependencies

Currently there are two types of upstream dependencies: one is direct source code dependency, located in the `lib` directory, these dependencies have been deeply modified to meet the needs of this project, and need to be manually merged when synchronizing with the upstream library, but no additional compilation steps are required during compilation; the other is a compilation dependency, located in the `depend` directory, these dependencies are basically extracted directly from the upstream library, and only need to be re-extracted when synchronizing with the upstream library, but need to be compiled into dynamic link libraries before compiling this project.

In addition to the above two types of dependencies, this project uses a dynamically linked Python interpreter to support script extension functionality, so you need to install Python 3.8 or later. On linux and macos, use `python3-config --cflags` and `python3-config --ldflags --embed` to obtain the compilation parameters of Python. If you use mingw to compile, you need to use the gendef and dlltool tools to generate the libpython.a file, and if you use msvc to compile, you can directly use the libpython.lib file provided by the official Python.

#### Dependencies under the `depend` directory

- fcitx-qt5-1.2.7.tar.gz

    Qt platform support library for the fcitx input method framework under linux, compiled using the `build_fcitx_qt6_linux.sh` script, and the `libfcitxplatforminputcontextplugin-qt6.so` is packaged in the `plugins/platforminputcontexts` directory after compilation. If fcitx support is not needed, no compilation is required. No compilation is required for non-linux platforms.

- openssl-3.1.4.tar.gz和libssh2-1.11.0.tar.gz

    Used for SSH sessions and in-process RSA key generation. Linux and macOS use `build_libssh2.sh`, Windows MinGW uses `build_libssh2_mingw.sh`, and Windows MSVC uses `build_libssh2_msvc.bat` (which requires Perl and MSVC build tools). Configure the installation directory as `LIBSSH2_DIR` in lib/qtssh/qtssh.pri before building. The matching OpenSSL crypto library must be included in the application package.

    The MSVC dependency build disables OpenSSL's own test programs (`no-tests`), which use a `#warning` directive unsupported by this compiler. Windows CI deploys the Qt test executables' runtime dependencies with `windeployqt` before running the public key tool suites.

    RSA private keys use the traditional PEM format for compatibility with the libssh2 WinCNG backend. Its encrypted form uses the legacy PEM key derivation scheme; use a strong passphrase and protect the private key file.

- winpty-0.4.3.tar.gz

    Used to support pseudo terminals under windows(Mingw), compiled using the `build_winpty_ms.sh` script under windows, after compilation, the installation directory needs to be configured to the WINPTY_DIR variable in lib/ptyqt/ptyqt.pri, and then compile this project. No compilation is required for MSVC environment and non-windows platforms.

### Compilation Steps

After completing the compilation of the upstream dependencies, you can compile this project.

To update translations, run `lupdate-pro ./quardCRT.pro` from the repository root using the selected Qt kit. The translation update includes the macOS Keychain source on every platform, without compiling it on non-Apple platforms.

Translation extraction and compiled catalogs can be checked with the standalone Qt Test project `unit_tests/translations/translations_test.pro`; build it out of source with the same Qt kit and run `tst_translations`.

Use `bash tools/check_ci.sh [commit]` to check GitHub Actions runs for a local commit (default: `HEAD`); this requires an authenticated `gh` CLI. It reports every run, including earlier runs for the same commit, and exits with 0 for all-success, 1 for any failure, or 2 for incomplete runs, no runs, or errors. For the latest fetched main-branch commit, use `bash tools/check_ci.sh origin/main`.

If you choose to open the `quardCRT.pro` file through Qt Creator, please first select Tools--External--Linguist--lrelease, generate the localized translation files required for compilation, and then click the build button to compile and debug.

You can also use the pre-set compilation scripts in the project to compile. Using the compilation scripts can directly compile and output the packaged installation package files.

- windows（mingw）

    Modify the values of the QT_DIR, QT_TOOLS_DIR, and INNO_SETUP_DIR variables in build_setup.bat, and then run the build_setup.bat script. The quardCRT_setup.exe installation package is output.

- windows（msvc）
    
    Modify the values of the QT_DIR, QT_TOOLS_DIR, and INNO_SETUP_DIR variables in build_setup_msvc.bat, and then run the build_setup.bat script. The quardCRT_setup.exe installation package is output.

- linux（deb）

    Modify the value of the QT_DIR variable in build_deb.sh, and then run the build_deb.sh script. The quardCRT.deb installation package is output.

- linux（AppImage）

    Modify the value of the QT_DIR variable in build_appimage.sh, and then run the build_appimage.sh script. The quardCRT.AppImage installation package is output.

- macos

    Modify the value of the QT_DIR variable in build_dmg.sh, and then run the build_dmg.sh script. The quardCRT.dmg installation package is output.

## QtSSH regression tests

Build the offline QtSSH suite with a Qt 6.9+ QMake kit:

```sh
mkdir -p build/unit_tests/qtssh
cd build/unit_tests/qtssh
qmake ../../../unit_tests/qtssh/qtssh_test.pro
make
./tst_qtssh
```

The offline suite injects libssh2 responses on Linux and needs no SSH server or credentials. It covers input queued before shell readiness, close/free retries without remote EOF, SCP completion acknowledgements, failed-download preservation, keepalive initialization, connection-loss cleanup and reconnection.

Real-server tests are a separate, opt-in project: build `unit_tests/qtssh/qtssh_integration_test.pro` in another out-of-source directory and run `tst_qtssh_integration`. Set `QTSSH_TEST_HOST`, `QTSSH_TEST_USER`, `QTSSH_TEST_PASSWORD` and `QTSSH_TEST_FINGERPRINT` in the process environment; do not put credentials in source files. The fingerprint must be the independently verified `SHA256:...` fingerprint of the negotiated host key. The test uses SSH port 22, requires shell/SFTP/SCP support and a writable `/tmp`, and creates only randomly named `/tmp/quardcrt-test-*` files. It removes its files during cleanup and simulates connection loss by aborting only its own client socket. Do not run it against production systems.
    