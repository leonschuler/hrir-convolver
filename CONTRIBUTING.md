# Contributing

To keep `main` always building and working, every change goes through a pull request
from your own fork.

## First-time setup

1. On GitHub, open https://github.com/leonschuler/hrir-convolver and click **Fork**.
   This creates your own copy: `https://github.com/<your-username>/hrir-convolver`.
2. Clone **your fork**, including JUCE:
   ```bash
   git clone --recurse-submodules https://github.com/<your-username>/hrir-convolver.git
   cd hrir-convolver
   ```
3. Connect it to the main repository, so you can fetch the latest changes:
   ```bash
   git remote add upstream https://github.com/leonschuler/hrir-convolver.git
   ```
4. Build it: follow the steps for your system (macOS, Windows or Linux) in the README.

## For every change

1. Start from the latest `main`:
   ```bash
   git fetch upstream
   git switch -c my-change upstream/main
   ```
2. Make your change. Build and run the tests before pushing:
   ```bash
   cmake --build build && ctest --test-dir build -C Debug --output-on-failure
   ```
3. Push the branch to your fork and open a pull request against `leonschuler/hrir-convolver`:
   ```bash
   git push -u origin my-change
   gh pr create --repo leonschuler/hrir-convolver
   ```
   (Or open the pull request on GitHub: it offers a "Compare & pull request" button after the push.)
4. A pull request can be merged when
   - the **CI** check passes: it builds and tests on macOS, Windows **and** Linux,
     so a change that only works on your system is caught here, and
   - it has been **reviewed and approved**.

   On your very first pull request, CI starts after a one-time approval on GitHub's side.

## Keeping your fork up to date

```bash
git fetch upstream
git switch main
git merge --ff-only upstream/main
git push origin main
```

## Rules of thumb

- Keep pull requests small: one task or fix per pull request.
- Never allocate memory, load files or wait on a lock inside `processBlock()`.
- New `.cpp` files must be added to `CMakeLists.txt`.
- New DSP code gets a test in `tests/`.
- Stick to JUCE and standard C++: no platform-specific code outside of `#if JUCE_MAC` / `JUCE_WINDOWS` / `JUCE_LINUX`.
