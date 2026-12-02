## What does this change?

<!-- One or two sentences. Which task (e.g. 2c, 3b) or bug does it belong to? -->

## How did you test it?

<!-- e.g. "Loaded room_1s.wav in the Standalone app and listened", "added a test in tests/" -->

## Checklist

- [ ] It builds and `ctest` passes on my machine
- [ ] Nothing in `processBlock()` allocates memory, loads files or waits on a lock
- [ ] New `.cpp` files are listed in `CMakeLists.txt`
- [ ] New DSP code has a test in `tests/`
