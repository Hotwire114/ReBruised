# ReBruised 0.6.0: options in the game, faster fights, no more stretched pictures

The second release of ReBruised, a native PC recompilation of **Black & Bruised** (PS2, PAL). It's playable but still
early, so **expect some bugs**. When you hit one, the launcher's **REPORT A PROBLEM** page collects the logs we need;
please attach them to an issue.

**No game files are included.** You need your own **Black & Bruised (Europe)** disc image (`.iso`, SLES-51620).

## New in 0.6.0

- **PC options while you play:** press **F10**, or both sticks in on a controller. The game pauses, and display mode,
  resolution, widescreen, anti-aliasing, texture filtering, HUD, volume and button prompts change straight away. A new
  frame rate applies the next time you start the game.
- **Volume setting**, in the launcher too.
- **No more stretched pictures in widescreen:** the *Daily Bruise* page before a fight keeps its proper shape, and the
  boxers' portraits fill their frames. Some arena scenery that was drawn too wide is fixed as well.
- **Faster fights:** a fight takes noticeably less processor time. In our tests, with the 60 fps
  limit lifted, the same fight ran about 25% faster. The game still runs at 60 fps, so the gain is headroom for slower
  PCs.
- **Clearer help when OpenGL 3.3 can't start:** the message now says that antivirus software can be the cause. Some
  programs first run a new game in a sandbox without graphics.

## Updating from 0.5.0

Close the game and the launcher, then extract the zip over your ReBruised folder and let it replace the files. Your
settings and saves stay. The launcher then builds the game again from your disc, once.

## First install

1. Extract the whole zip to a folder you can write to, such as `Documents\ReBruised` (not Program Files).
2. Run `ReBruised.exe` and select your disc image.
3. Wait for **BUILDING THE GAME** to finish (a few minutes, up to 10 on slower PCs), then press **PLAY**.

Requirements: Windows 10 1903+ or 11 (64-bit), a CPU with SSE4.1, OpenGL 3.3 graphics with a current driver, and about
1 GB of free disk space.

## Known issues

- **Widescreen:** on the character select, some boxers' arms are cut off near the screen edges (the game skips
  drawing what it thinks is off its 4:3 screen). Widescreen is off by default.
- **Not tested much yet:** most of Boxer's Life, memory card saves, two-player matches, long play sessions, slower PCs,
  and AMD and Intel graphics. In the new options menu, exclusive fullscreen and keyboard control.
- **Antivirus:** the game is compiled on your PC, so a freshly built `BlackAndBruised.exe` has no reputation yet.
  Some antivirus programs may scan it slowly or flag it. Allow it if that happens.
- The very first movie (publisher logos) plays slightly below full speed.

## Checksums

`ReBruised-0.6.0.zip` SHA-256: `f2e0d80ea1415d4b00fef7e28e9bdc5aec8fe3ac3ff407af92a51a2027251410`
