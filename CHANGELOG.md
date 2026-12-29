# Smart SC — update notes

10 December 2026

## What it does
- The game rolls a virtual safety car of 30 to 90 seconds.
- The game also keeps a length override: while it is above 0, the next VSC uses it as its length in seconds.
- Smart SC keeps that override set to the length you chose in the launcher, so every VSC is the length you want.

## Fixed in this build
- Added a guard at the top of the file, so Windows' own `min` and `max` macros cannot break the build.
- Checked against the current Swofty SDK headers.

## Known limits
- It only sets the length. It does not start or stop a safety car.
