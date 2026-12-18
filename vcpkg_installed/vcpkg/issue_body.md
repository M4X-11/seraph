Package: pthread-stubs:x64-linux-compat@0.5#1

**Host Environment**

- Host: x64-linux
- Compiler: GNU 16.2.0
- CMake Version: 4.4.5
-    vcpkg-tool version: 2026-11-30-43a535d19973ad34883828ded8ccac274e6905ed
    vcpkg-scripts version: e2ed80c4ec 2026-12-17 (28 hours ago)

**To Reproduce**

`vcpkg install `

**Failure logs**

```
-- Using cached lib-pthread-stubs-libpthread-stubs-0.5.tar.gz
-- Cleaning sources at /home/kali/vcpkg/buildtrees/pthread-stubs/src/-stubs-0.5-7e5f48aab9.clean. Use --editable to skip cleaning for the packages you specify.
-- Extracting source /home/kali/vcpkg/downloads/lib-pthread-stubs-libpthread-stubs-0.5.tar.gz
-- Using source at /home/kali/vcpkg/buildtrees/pthread-stubs/src/-stubs-0.5-7e5f48aab9.clean
-- Getting CMake variables for x64-linux-compat
-- Loading CMake variables from /home/kali/vcpkg/buildtrees/pthread-stubs/cmake-get-vars_C_CXX-x64-linux-compat.cmake.log
CMake Error at /home/kali/Desktop/seraph/vcpkg_installed/x64-linux/share/vcpkg-make/vcpkg_make.cmake:108 (message):
  pthread-stubs currently requires the following programs from the system
  package manager:

      autoconf autoconf-archive automake libtoolize



      On Debian and Ubuntu derivatives:
          sudo apt install autoconf autoconf-archive automake libtool
      On recent Red Hat and Fedora derivatives:
          sudo dnf install autoconf autoconf-archive automake libtool
      On Arch Linux and derivatives:
          sudo pacman -S autoconf autoconf-archive automake libtool
      On Alpine:
          apk add autoconf autoconf-archive automake libtool
      On macOS:
          brew install autoconf autoconf-archive automake libtool

Call Stack (most recent call first):
  /home/kali/Desktop/seraph/vcpkg_installed/x64-linux/share/vcpkg-make/vcpkg_make_configure.cmake:66 (vcpkg_run_autoreconf)
  ports/pthread-stubs/portfile.cmake:11 (vcpkg_make_configure)
  scripts/ports.cmake:210 (include)



```

**Additional context**

<details><summary>vcpkg.json</summary>

```
{
  "name": "seraph",
  "version": "0.1.0",
  "dependencies": [
    "nlohmann-json",
    "joltphysics",
    "glfw3",
    "glad",
    "glm",
    {
      "name": "imgui",
      "features": [
        "glfw-binding",
        "opengl3-binding"
      ]
    }
  ]
}

```
</details>
