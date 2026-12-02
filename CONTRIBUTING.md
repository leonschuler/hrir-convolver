# Contributing

`main` is protected: nobody pushes to it directly. Every change goes through a pull request.

## Workflow

1. Get the latest `main`:
   ```bash
   git switch main && git pull
   ```
2. Create a branch for your change:
   ```bash
   git switch -c my-change
   ```
3. Build and run the tests locally before pushing:
   ```bash
   cmake --build build && ctest --test-dir build --output-on-failure
   ```
4. Push the branch and open a pull request:
   ```bash
   git push -u origin my-change
   gh pr create
   ```
5. A pull request can be merged when
   - the **CI** check (build + tests on macOS) passes, and
   - the project lead has **approved** it (see `.github/CODEOWNERS`).

## First-time setup

```bash
git clone --recurse-submodules https://github.com/leonschuler/hrir-convolver.git
cd hrir-convolver
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
```

See the README for the build, the test setup and the architecture map.

## Rules of thumb

- Keep pull requests small: one task or fix per pull request.
- Never allocate memory, load files or wait on a lock inside `processBlock()`.
- New `.cpp` files must be added to `CMakeLists.txt`.
- New DSP code gets a test in `tests/`.
