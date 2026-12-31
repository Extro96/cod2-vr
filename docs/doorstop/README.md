# Why the mod is the way it is

These documents record the choices behind this fork of Call of Duty 2 VR, so that they can be used again for another
game, and so that nobody undoes by accident something that was done on purpose.

| Document | What it says | Folder |
|---|---|---|
| **REQ** | The specification: what the mod shall do for the player, and why | [req](req) |
| **DES** | The software design: how the code does it, and what breaks if it is changed | [des](des) |
| **TST** | The tests: how to check it, and what was found when it was tried | [tst](tst) |

Each design item links up to the requirements it serves, and each test links up to the design it validates. They are
managed with [Doorstop](https://doorstop.readthedocs.io): one small text file for each item, readable on GitHub as it is.

## You want to change something

1. Look for the function or the setting you are about to touch: `grep -rn "ThrowStrength" docs/doorstop`.
2. Read the item, then follow its `links` up to the requirement. `origin: extro` means that Extro chose it. Look at
   **Keep** and **Avoid**: your idea may already have been tried in the headset.
3. If you still want to change it, say so in the pull request and update the item with the code.
4. Play the tests that link to the design item, and write what you got. A simulation never replaces a try in the
   headset: they are two separate results.

An item says what holds today and why. The path that led there (commits, earlier versions, corrected faults) stays in the
git history, unless it keeps somebody from making the same mistake: then **Avoid** says it in one sentence.

An item that is not here is not a license to change it: ask when in doubt.

## The tool

```
pip install doorstop
doorstop                                  # checks the links, the references to the code, and what changed
doorstop add REQ                          # a new item (REQ, DES or TST)
doorstop link TST052 DES012               # the test validates that design
doorstop review TST052                    # the text is as it should be
doorstop clear TST052                     # its links are still right after a change above it
doorstop publish all public               # the whole as web pages, with the traceability table
```

`doorstop` warns when an item was changed and not reviewed, when a requirement has no design or a design no test, and
reports an error when code named in an item is gone. Stamps are only a fingerprint of the text: the first ones were made
when these documents were written, and do not mean that Extro has approved each line.

Written from the code, the commits, and the project's messages between 23 and 30 December 2026.
