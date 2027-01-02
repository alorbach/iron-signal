<p align="center">
  <a href="https://ironsignal.xcodez.de"><img src="docs/images/title.webp" alt="Iron Signal: a patched-up tank in front of a black fortress" width="100%"></a>
</p>

<h1 align="center">Iron Signal</h1>

<p align="center">
  <b>Build a base. Dig up ore. Roll out the tanks. On your PC, your tablet and your phone.</b>
</p>

<p align="center">
  <a href="https://ironsignal.xcodez.de"><b>▶ Play in the browser</b></a> &nbsp;·&nbsp;
  <a href="https://github.com/xcodez-games/iron-signal/releases/latest"><b>Android app</b></a> &nbsp;·&nbsp;
  <a href="docs/guide.md"><b>Player's guide</b></a> &nbsp;·&nbsp;
  <a href="docs/anleitung.md"><b>Spielanleitung (Deutsch)</b></a>
</p>

![A tank attack on a Schwarzkern base, with the building list at the right](docs/images/battle-pc.webp)

Iron Signal is a real-time strategy game in the style of the base builders of the late 90s and early 2000s. It is free of charge, without
advertising and without purchases. It speaks English and German.

## Why this exists

Do you remember? One construction vehicle, a bit of ore, a power plant, and then "just five more minutes" until three in the morning. That is
the feeling this project wants back: the classic way of building a base and rolling out tanks, but on the devices we use
today. The same game runs on the PC, on the tablet and on the smartphone, with controls made for a mouse and controls made for fingers.

The rules stay close to the classics. What is new is everything around them: a real 3D view with light, weather and smoke, sharp menus, zoom,
online matches between phone and PC.

And why now? Well, it was the end of the year, there were a whole lot of AI tokens left over, and I thought: why not?

## What is in it

- **Two campaigns with 14 missions each.** Lead the Eisenwacht, the last free people with their steam, brass and patched-up tanks, or the
  Schwarzkern, whose troops follow a machine.
- **A training** of about ten minutes that explains the controls step by step. You can skip it.
- **Skirmish** against one to seven computer players on 23 maps: meadows, snow, desert, autumn, ruins, volcano and cities by day and night.
- **Online matches** against people, one against one, in teams or everybody against everybody, with an invite code or a search for an opponent,
  and with a monthly ranking.
- **The same chances for everybody:** phone and PC show the same amount of ground, and every order has its button.

| On the tablet | On the phone |
| --- | --- |
| ![Battle on a volcano map on a tablet](docs/images/battle-tablet.webp) | ![Battle on a phone with round buttons for the thumbs](docs/images/battle-phone.webp) |

## Start playing

| Device | How |
| --- | --- |
| Computer | Open [ironsignal.xcodez.de](https://ironsignal.xcodez.de) in a current browser. Nothing to install. |
| iPhone, iPad | The same page in Safari 16.4 or newer. |
| Android | The same page in the browser, or the [app](https://github.com/xcodez-games/iron-signal/releases/latest) (Android 8 or newer, 64 bit). |

You only need an account to play online (from the age of 16) or to take your campaign progress to another device. Everything else works without
signing in. The [player's guide](docs/guide.md) explains the rest, with pictures.

Our own age rating: 12 and up, because of the war theme, violence against fantasy enemies and the online chat.

Something broken, or an idea? Please open an [issue](https://github.com/xcodez-games/iron-signal/issues) and name your device, your browser and the
version.

## For developers

| Document | Contents |
| --- | --- |
| [docs/building.md](docs/building.md) | building for Linux, the browser and Android, and what lies where |
| [RULE_CHANGES.md](RULE_CHANGES.md) | every difference to the rules of the original game, and how to switch it back |
| [ironsignal/lobby/README.md](ironsignal/lobby/README.md) | start page, sign-in, lobby |
| [ironsignal/android/README.md](ironsignal/android/README.md) | the Android app |

This repository holds the program: engine, 3D renderer, interface and build files. Maps, missions, models, pictures, sounds and music are works
of their own and not in here, and neither is the online server. To run what you build, you need game data, see
[docs/building.md](docs/building.md#game-data).

## Licence and origin

Iron Signal is a modified version of [Vanilla Conquer](https://github.com/TheAssemblyArmada/Vanilla-Conquer), which is based on the source code
that Electronic Arts released. The changes began on 25 December 2026.

**It is an independent project. It is not a product of Electronic Arts and is neither made, endorsed nor supported by Electronic Arts.**

The program is licensed under the GPLv3 with the additional terms of Electronic Arts, see [License.txt](License.txt). It comes without any
warranty. Parts of others keep the licence that stands in their files; the tools and libraries are named in the
[credits](ironsignal/lobby/credits.txt). The game data, and the pictures of the game in `docs/images`, are not under the GPL.
