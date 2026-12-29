# Smart SC

A Swofty addon for F1 25 (`crew8006.smartsc`). Version 0.2.

The game rolls a virtual safety car of 30 to 90 seconds. Smart SC sets the virtual safety car length to the value you choose in the launcher, so every VSC is the length you want. Set 0 to leave the game's own random length.

## Files

- `smartsc.cpp` - the addon source.
- `CHANGELOG.md` - update notes and known limits.

## Build

Needs the Swofty SDK headers in `native\include`. From the addon folder:

```
cl /nologo /LD /O2 /EHsc /std:c++latest /Zc:preprocessor /I"native\include" /Fe:"native\smartsc.dll" "smartsc.cpp"
```

## Licence

All rights reserved. Copyright (c) 2026 Crew8006.
