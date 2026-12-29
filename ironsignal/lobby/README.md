# Lobby

Start page, sign-in and online lobby. The same page runs in the browser (`ironsignal/web/build.sh` copies it next to the
engine) and in the Android app (`LobbyActivity`, a WebView). Plain HTML, CSS and JavaScript modules, no framework and no
build step. The server is a program of its own and not part of this repository.

| File | Contents |
| --- | --- |
| `js/protocol.js` | accounts, lobby connection, command line for the engine; no user interface |
| `js/platform.js` | differences between browser and app |
| `js/engine.js` | loads and starts the engine in the browser |
| `js/download.js` | goes on with a download after the connection broke or fell silent; `js/engine.js` uses it |
| `js/waiting.js` | what buttons and texts say until the game is loaded, and the new try after a failure |
| `js/main.js`, `js/ui.js`, `lobby.css` | pages and controls |
| `js/search.js` | search for an opponent, table of the ranking |
| `js/progress.js` | which missions are won, on the device and in the account |
| `js/changes.js`, `js/changelog.js` | what changed from version to version, and the sheet that shows it |
| `js/i18n.js` | all texts, German and English |
| `maps/`, `art/`, `backdrop.svg` | part of the game data, not in this repository (`ironsignal/data/unpack.py` puts them here); in `maps/maps.json`, `modes` says for which kinds of games a map is offered, `maps/missions.json` has the names of the missions |
| `js/update.js` | finds the Android app on the server |
| `js/mapview.js` | a map from close up, with zoom |
| `fonts/` | Barlow Condensed, SIL Open Font License |

## Download of the Android app and updates

`python3 ironsignal/web/app.py <apk> <site>` puts an app beside the page: `app/iron-signal.apk` and `app/version.json` with its
number (`versionCode` in `build.gradle`, has to grow with every version) and size. The page in the browser then offers it, and
an installed app with a lower number shows "new version" on its first page (`js/update.js`). It asks the address of
the files that it was built for when it starts and at most once an hour after that; without a connection nothing happens. The app
downloads the file and hands it to Android itself (`Updater.java`). The player allows it once to install apps; from Android 12 on there
is no further question, older versions ask every time. If it fails, the browser of the device can still do the download. Android only
accepts an update that is signed with the same key. The app has to come from the same sources and data as the page, otherwise the two cannot play together. iPhones do
not show the link. `app.py <apk> <site> <address>` leaves the app out and names a file of a release on GitHub instead.

## Changelog

The first page links to it. Every change that players notice gets a line in `js/changes.js`, in German and English, together with the
change itself: under `balance` what changes a battle (with the old and the new value), else under `added` or `fixed`. The entry of the
next version has no date, so the game does not show it yet. Whoever raises `versionCode` in `build.gradle` adds the day of the release;
`lobby_test.mjs` fails otherwise. `web/notes.mjs` turns the same entry into the text of the release on GitHub.

## Legal pages

`legal.py` writes them into `legal/`: licences and the way to the source code always, legal notice and privacy policy only from
`IRONSIGNAL_LEGAL=<folder>` (`web/build.sh`) or `-Pironsignal.legal=<folder>` (Android). That folder names a person, so it lies in no
repository. Its `values.json` fills the places of the texts, for example `{"NAME": "…", "ANSCHRIFT": "…\n…", "EMAIL": "…", "DATUM": "…"}`;
a missing one stops the build. `SOURCE` in it names another address of the source code than this repository. The licences also link to
the commit that a version was built from, if no file differs from it: push it before you give the version to anybody. The first page links to all of them and opens them in a sheet, in the app
without a connection too. `legal/privacy.html` and the others also work on their own, for example as the address that Google asks for.
The age rating (`rating` in `js/i18n.js`) is our own and always stands on the first page. A new library needs an entry in `PARTS`
of `legal.py` and in `credits.txt`.

## Signing in

Google only. The page asks the server for a login, sends the browser to Google and comes back with a code
(`/v1/auth/begin`, `/v1/auth/finish`). No script of Google runs in the page. In the app this happens in the browser of the
device, because Google refuses to sign people in inside a WebView; the way back is `ironsignal://auth`. The secret of the
login stays in the page, so another app that catches the address cannot use it.

The server needs these settings: `-returns https://HOST/,ironsignal://auth` (exactly the address of the page) and, if
`-origins` is set, `https://HOST,https://appassets.androidplatform.net`.

## Progress of the campaign

The engine reports every mission that was won (`Record_Victory` in `redalert/campaign.cpp`): in the browser to the page, in
the app through the file `progress.txt`, which the page collects with `takeWon`. The page keeps the list on the device and,
when somebody is signed in, exchanges it with `POST /v1/me/progress`. Both sides only merge, so nothing gets lost when a
device was offline. What was won before the first sign-in goes to that account; every other account has a list of its own.
A mission is open when the one before it is won. Saved games stay on the device: their format changes with the program.

## Server address

In the browser the page expects the server at its own address (`/v1/...`). When the page lies somewhere else, build it with
`IRONSIGNAL_SERVER=https://HOST ironsignal/web/build.sh ...` (`js/address.js`), and give the server the address of the page in
`-returns` and `-origins`. For the app set both while building: `-Pironsignal.server=https://HOST` and, for music, story and
`app/version.json`, `-Pironsignal.files=https://PAGE`. Players can enter another one on the sign-in page.

## A match

The server hands out a ticket for every player. `engineArguments` turns it into options of the engine
(`redalert/netauto.h`); the session never goes there. The engine only speaks `ws://`, so the app encrypts the connection
itself (`TlsTunnel.java`) and checks the certificate. In the browser the page is loaded again after a match, because the
engine cannot start twice in one page.

## Test

    node --test ironsignal/tests/lobby_test.mjs

For trying it out start the server with `-insecure -dev-login`; the sign-in page then offers a test sign-in.
