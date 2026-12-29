# Fixes to the original's code

`Source/` is the decompiled game and stays as the original has it, its bugs included. A fix to it goes here, as
`<file>.cpp.patch`: the build patches a copy of `Source/<file>.cpp` in the build folder (`patched/`) and compiles that.
One patch per source file; the lines above the diff say what was wrong. Headers cannot be patched this way.

To add or change one:

```sh
cp Source/Car.cpp /tmp/Car.cpp                                  # with a patch already there: patch -o /tmp/Car.cpp Source/Car.cpp port/patches/Car.cpp.patch
$EDITOR /tmp/Car.cpp
diff -u --label a/Source/Car.cpp --label b/Source/Car.cpp Source/Car.cpp /tmp/Car.cpp > port/patches/Car.cpp.patch
```

A patch that no longer fits stops the build: make it again from the new source. The build needs the `patch` program.
