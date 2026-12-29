#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
export UNA_ROOT="${UNA_ROOT:-$(cd .. && pwd -P)}"
export UNA_SDK="${UNA_SDK:-$UNA_ROOT/una-sdk}"
if [[ ! -f "$UNA_SDK/cmake/una-sdk.cmake" ]]; then
    echo "Set UNA_SDK to the UNA SDK checkout or clone it at $UNA_SDK." >&2
    exit 1
fi
for tools in "$UNA_ROOT/.venv/bin" "$UNA_ROOT/.tools/arm-gnu/bin"; do
    if [[ -d "$tools" ]]; then export PATH="$tools:$PATH"; fi
done
app="$PWD"
sim="$app/Software/Apps/LVGL-GUI/simulator"
runner="$sim/build/bin/WalkItInSimulator"
mkdir -p "$UNA_ROOT/.build"

build_simulator() {
    local args=(-S "$sim" -B "$sim/build" -G Ninja -DCMAKE_BUILD_TYPE=Debug)
    if [[ "$(uname -s)" == Darwin ]]; then
        args+=("-DCMAKE_OSX_ARCHITECTURES=$(uname -m)")
        if [[ -d /opt/homebrew ]]; then args+=(-DCMAKE_PREFIX_PATH=/opt/homebrew); fi
    fi
    cmake "${args[@]}"
    cmake --build "$sim/build" --parallel 6
}

test_journey() {
    local gtest="$UNA_ROOT/.tools/test/googletest-52eb8108c5bdec04579160ae17225d66034bd723"
    local args=(-S Tests -B build-tests -G Ninja -DCMAKE_BUILD_TYPE=Debug)
    if [[ -f "$gtest/CMakeLists.txt" ]]; then
        args+=("-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=$gtest")
    fi
    cmake "${args[@]}"
    cmake --build build-tests --parallel 6
    ctest --test-dir build-tests --output-on-failure
}

build_watch() {
    local tools="$UNA_SDK/Utilities/Scripts/app_packer"
    python3 "$tools/min_kernel_version.py" --check app-manifest.json
    python3 "$tools/validate_app_config.py" --check app-manifest.json
    cmake -S Software/Apps/WalkItIn-CMake -B build -G Ninja \
        -DUNA_PYTHON_EXECUTABLE="$(command -v python3)"
    cmake --build build --parallel 6
    arm-none-eabi-size Software/Apps/WalkItIn-CMake/build/*.elf
    python3 checks/package.py
    ls -lh Output/*.uapp
}

run_case() {
    local name="$1" save="$2/$1"
    local fs="${3:-$save/fs}"
    mkdir -p "$save" "$fs"
    cd "$sim/build/bin"
    SDL_AUDIODRIVER=dummy "$runner" --headless --script "$app/checks/$name.txt" \
        --out "$save" --fs-root "$fs" >"$save/console.log" 2>&1 || {
        local code=$?
        tail -25 "$save/console.log" >&2
        exit "$code"
    }
    echo "$name exited 0"
}

case "${1:-run}" in
    build) build_simulator ;;
    unit) test_journey ;;
    watch) build_watch ;;
    run|demo)
        if [[ ! -x "$runner" ]]; then build_simulator; fi
        save="$UNA_ROOT/.build/WalkItIn-desktop"
        mkdir -p "$save/fs"
        cd "$sim/build/bin"
        echo "Walk It In | 1 up, 2 down, 3 select or turn, 4 options or back, Esc quit"
        if [[ "${1:-run}" = demo ]]; then
            echo "The guided demo turns automatically. Press 3 to turn early."
            exec "$runner" --out "$save" --fs-root "$save/fs" --script "$app/checks/start-demo.txt"
        fi
        echo "On first use press 3 to dismiss the guide. Set a time, wait for GPS, then press 3 to start. For the demo press 4 then 3."
        exec "$runner" --out "$save" --fs-root "$save/fs"
        ;;
    check)
        test_journey
        build_simulator
        save="$(mktemp -d "$UNA_ROOT/.build/WalkItIn.XXXXXX")"
        echo "Running isolated GPS scenarios in $save"
        pids=()
        for scenario in demo live options detour turn plans hill fit manual discard drift pace gap guide walking; do
            run_case "$scenario" "$save" &
            pids+=("$!")
        done
        failed=0
        for pid in "${pids[@]}"; do wait "$pid" || failed=1; done
        if [[ "$failed" != 0 ]]; then exit 1; fi
        (run_case restore "$save" "$save/fit/fs")
        (run_case reopen "$save" "$save/guide/fs")
        python3 checks/verify.py "$save"
        ;;
    *) echo "Usage: $0 run|demo|build|unit|watch|check" >&2; exit 2 ;;
esac
