# Contributing

To keep `main` always building and working, every change goes through a pull request.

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
   cmake --build build && ctest --test-dir build -C Debug --output-on-failure
   ```
4. Push the branch and open a pull request:
   ```bash
   git push -u origin my-change
   gh pr create
   ```
5. A pull request can be merged when
   - the **CI** check passes: it builds and tests on macOS, Windows **and** Linux,
     so a change that only works on your system is caught here, and
   - it has been **reviewed and approved**.

## First-time setup

```bash
git clone --recurse-submodules https://github.com/leonschuler/hrir-convolver.git
cd hrir-convolver
```

Then follow the build steps for your system (macOS, Windows or Linux) in the README.

## Rules of thumb

- Keep pull requests small: one task or fix per pull request.
- Never allocate memory, load files or wait on a lock inside `processBlock()`.
- New `.cpp` files must be added to `CMakeLists.txt`.
- New DSP code gets a test in `tests/`.
- Stick to JUCE and standard C++: no platform-specific code outside of `#if JUCE_MAC` / `JUCE_WINDOWS` / `JUCE_LINUX`.
